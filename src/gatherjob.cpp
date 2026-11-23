#include "gatherjob.h"

#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <sstream>

#include "engine.h"
#include "eventlog.h"
#include "file.h"
#include "filelist.h"
#include "filelistdata.h"
#include "globalcontext.h"
#include "site.h"
#include "sitelogic.h"
#include "sitelogicmanager.h"
#include "transferjob.h"

#define GATHER_POLL_INTERVAL_TICKS 5
// shortcut: no real free-slot count is exposed to gather, so each site gets a fixed cap minus in-flight downloads; upgrade to real per-site slot availability when SiteLogic exposes it
#define GATHER_SITE_SLOT_CAP 8

namespace {

bool endsWithName(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// shortcut: reads the whole file into memory for CRC, upgrade to chunked CRC for large release files
bool readLocalFile(const std::string& path, std::string& out) {
  std::ifstream f(path.c_str(), std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

}

GatherJob::GatherJob(unsigned int id, const std::string& release, const std::string& section,
    const std::list<std::string>& sources, const Path& dstpath) :
  id(id),
  release(release),
  section(section),
  sources(sources),
  dstpath(dstpath),
  reldst(dstpath / release),
  status(gatherdecision::Status::POLLING),
  ticks(0)
{
}

unsigned int GatherJob::getId() const {
  return id;
}

const std::string& GatherJob::getName() const {
  return release;
}

const std::string& GatherJob::getSection() const {
  return section;
}

const std::list<std::string>& GatherJob::getSources() const {
  return sources;
}

const Path& GatherJob::getDstPath() const {
  return dstpath;
}

const std::string& GatherJob::getFailedFile() const {
  return failedfile;
}

const std::map<std::string, GatherJob::FileState>& GatherJob::getFiles() const {
  return files;
}

const std::vector<gathersfv::SfvEntry>& GatherJob::getSfv() const {
  return sfv;
}

std::string GatherJob::getStatusString() const {
  switch (status) {
    case gatherdecision::Status::POLLING: return "polling";
    case gatherdecision::Status::DOWNLOADING: return "downloading";
    case gatherdecision::Status::DONE: return "done";
    case gatherdecision::Status::FAILED: return "failed";
    case gatherdecision::Status::ABORTED: return "aborted";
  }
  return "unknown";
}

bool GatherJob::isFinished() const {
  return gatherdecision::isTerminal(status);
}

bool GatherJob::canAbort() const {
  return gatherdecision::canAbort(status);
}

std::list<std::shared_ptr<TransferJob>> GatherJob::markAborted() {
  std::list<std::shared_ptr<TransferJob>> running;
  status = gatherdecision::Status::ABORTED;
  for (std::map<std::string, FileState>::iterator it = files.begin(); it != files.end(); ++it) {
    if (it->second.tj && !it->second.tj->isDone()) running.push_back(it->second.tj);
    it->second.tj.reset();
  }
  return running;
}

bool GatherJob::hasPendingRequests() const {
  return !pendingpolls.empty();
}

bool GatherJob::isLocallyComplete() const {
  DIR* dir = opendir(reldst.toString().c_str());
  if (!dir) return false;
  gatherdecision::Input in;
  in.nfo_present = false;
  std::string sfvname;  // lowest-named sfv, so the choice does not depend on readdir order
  struct dirent* dent;
  while ((dent = readdir(dir)) != nullptr) {
    const std::string name = dent->d_name;
    if (endsWithName(name, ".nfo")) in.nfo_present = true;
    if (endsWithName(name, ".sfv") && (sfvname.empty() || name < sfvname)) sfvname = name;
  }
  closedir(dir);
  if (sfvname.empty()) return false;
  std::string sfvdata;
  if (!readLocalFile((reldst / sfvname).toString(), sfvdata)) return false;
  in.sfv = gathersfv::parseSfv(sfvdata);
  for (const gathersfv::SfvEntry& e : in.sfv) {
    std::string data;
    bool valid = readLocalFile((reldst / e.name).toString(), data) && gathersfv::crc32(data) == e.crc;
    in.crc_results.push_back({e.name, "local", valid});
  }
  return gatherdecision::isComplete(in);
}

void GatherJob::markDone() {
  status = gatherdecision::Status::DONE;
}

void GatherJob::start() {
  pollSites();
}

void GatherJob::pollSites() {
  for (const std::string& site : sources) {
    if (deadsites.count(site)) continue;
    bool busy = false;
    for (const auto& p : pendingpolls) {
      if (p.second.site == site) busy = true;
    }
    if (busy) continue;
    std::shared_ptr<SiteLogic> sl = global->getSiteLogicManager()->getSiteLogic(site);
    if (!sl) continue;
    bool releasedir = views[site].release_present;
    Path path = sl->getSite()->getSectionPath(section);
    if (releasedir) {
      path = path / release;
    }
    int rid = sl->requestFileList(this, path);
    pendingpolls[std::make_pair(static_cast<void*>(sl.get()), rid)] = PendingPoll{site, releasedir};
  }
}

bool GatherJob::requestReady(void* service, int requestid) {
  std::map<std::pair<void*, int>, PendingPoll>::iterator it = pendingpolls.find(std::make_pair(service, requestid));
  if (it == pendingpolls.end()) return false;
  PendingPoll poll = it->second;
  pendingpolls.erase(it);
  SiteLogic* sl = static_cast<SiteLogic*>(service);
  FileListData* data = sl->getFileListData(requestid);
  if (!data || !data->getFileList()) {
    return false;  // failed listing, retried on a later poll
  }
  std::shared_ptr<FileList> fl = data->getFileList();
  PollView& view = views[poll.site];
  if (!poll.releasedir) {
    File* f = fl->getFile(release);
    if (f && f->isDirectory()) {
      view.release_present = true;
    }
  }
  else {
    view.files.clear();
    for (std::list<File*>::iterator fit = fl->begin(); fit != fl->end(); ++fit) {
      if (!(*fit)->isDirectory()) {
        view.files.insert((*fit)->getName());
      }
    }
    view.files_loaded = true;
  }
  return false;  // SiteLogic finishes the request
}

void GatherJob::tick(Engine& engine) {
  if (isFinished()) return;

  // settle finished transfers first so the decision sees fresh sfv and CRC state
  for (std::map<std::string, FileState>::iterator it = files.begin(); it != files.end();) {
    FileState& fs = it->second;
    if (!fs.tj || !fs.tj->isDone()) {
      ++it;
      continue;
    }
    bool ok = fs.tj->getStatus() == TRANSFERJOB_DONE;
    fs.tj.reset();
    if (!ok) {
      // source died or errored: drop its partial copy, skip the site, re-pick the file elsewhere
      std::remove((reldst / it->first).toString().c_str());
      lastfailedfile = it->first;
      deadsites.insert(fs.site);
      global->getEventLog()->log("Gather", "Source " + fs.site + " failed on " + it->first + ", skipping it: " + release);
      it = files.erase(it);
      continue;
    }
    fs.finished = true;
    const std::string name = it->first;
    const std::string local = (reldst / name).toString();
    bool keep = true;
    if (sfv.empty() && endsWithName(name, ".sfv")) {
      std::string data;
      if (readLocalFile(local, data)) {
        sfv = gathersfv::parseSfv(data);
        if (sfv.empty()) {
          status = gatherdecision::Status::FAILED;
          failedfile = name;
          global->getEventLog()->log("Gather", "Sfv has no usable entries, gather job failed: " + release);
          return;
        }
      }
      else {
        keep = false;
      }
    }
    for (const gathersfv::SfvEntry& e : sfv) {
      if (e.name != name) continue;
      std::string data;
      bool valid = readLocalFile(local, data) && gathersfv::crc32(data) == e.crc;
      crcresults.push_back({name, fs.site, valid});
      fs.verified = valid;
      if (!valid) {
        std::remove(local.c_str());
        keep = false;  // decision core excludes this site and picks another for the file
      }
      break;
    }
    if (keep) {
      ++it;
    }
    else {
      it = files.erase(it);
    }
  }

  gatherdecision::Input in;
  in.sfv = sfv;
  in.nfo_present = false;
  std::map<std::string, int> inflight;
  for (const auto& f : files) {
    if (f.second.finished && endsWithName(f.first, ".nfo")) in.nfo_present = true;
    if (f.second.tj) inflight[f.second.site]++;
  }
  for (const std::string& site : sources) {
    gatherdecision::SiteListing listing;
    listing.release_present = views[site].release_present;
    listing.files = views[site].files;
    listing.pending = views[site].release_present && !views[site].files_loaded;
    in.listings[site] = listing;
    in.free_slots[site] = GATHER_SITE_SLOT_CAP - inflight[site];
  }
  in.crc_results = crcresults;
  in.dead_sites = deadsites;
  in.last_failed_file = lastfailedfile;

  gatherdecision::Decision d = gatherdecision::decide(in);
  if (d.status == gatherdecision::Status::DONE) {
    status = d.status;
    global->getEventLog()->log("Gather", "Gather job done: " + release);
    return;
  }
  if (d.status == gatherdecision::Status::FAILED) {
    status = d.status;
    failedfile = d.failed_file;
    global->getEventLog()->log("Gather", "Gather job failed, no good copy of " + failedfile + ": " + release);
    return;
  }
  status = d.status;

  if (ticks++ % GATHER_POLL_INTERVAL_TICKS == 0) {
    pollSites();
  }

  for (const gatherdecision::Action& action : d.actions) {
    if (files.count(action.file)) continue;
    std::shared_ptr<SiteLogic> sl = global->getSiteLogicManager()->getSiteLogic(action.site);
    if (!sl) continue;
    const Path srcpath = sl->getSite()->getSectionPath(section) / release;
    // in-memory flag of the source is ignored: gather always writes to disk so the CRC check reads a real file
    JobStartResult r = engine.newTransferJobDownload(action.site, srcpath, "", action.file, reldst, action.file);
    if (r) {
      FileState fs;
      fs.site = action.site;
      fs.tj = engine.getTransferJob(r.id);
      files[action.file] = fs;
    }
  }
}
