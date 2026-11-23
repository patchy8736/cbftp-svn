#include "gather_decision.h"

namespace gatherdecision {

namespace {

bool endsWith(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}

std::string pickSource(const std::string& file,
                       const std::map<std::string, SiteListing>& listings,
                       const std::map<std::string, int>& free_slots,
                       const std::set<std::string>& excluded) {
  std::string best;
  int best_slots = -1;
  for (const auto& entry : listings) {
    const std::string& site = entry.first;
    if (excluded.count(site) || !entry.second.files.count(file)) continue;
    auto slot = free_slots.find(site);
    int slots = slot == free_slots.end() ? 0 : slot->second;
    if (slots > best_slots) {
      best = site;
      best_slots = slots;
    }
  }
  return best;
}

bool isComplete(const Input& in) {
  if (in.sfv.empty() || !in.nfo_present) return false;
  std::map<std::string, bool> last_valid;  // latest CRC result per file wins
  for (const CrcResult& r : in.crc_results) last_valid[r.file] = r.valid;
  for (const gathersfv::SfvEntry& e : in.sfv) {
    auto it = last_valid.find(e.name);
    if (it == last_valid.end() || !it->second) return false;
  }
  return true;
}

Decision decide(const Input& raw) {
  Decision d;

  // dead sources are dropped from the listings, so they are never picked again
  Input in = raw;
  in.listings.clear();
  for (const auto& entry : raw.listings) {
    if (!raw.dead_sites.count(entry.first)) in.listings[entry.first] = entry.second;
  }

  // latest CRC result per file decides validity; bad copies exclude their site
  std::map<std::string, bool> last_valid;
  std::map<std::string, std::set<std::string>> bad_sites;
  for (const CrcResult& r : in.crc_results) {
    last_valid[r.file] = r.valid;
    if (!r.valid) bad_sites[r.file].insert(r.site);
  }
  auto verified = [&](const std::string& file) {
    auto it = last_valid.find(file);
    return it != last_valid.end() && it->second;
  };

  std::set<std::string> sfv_names;
  for (const gathersfv::SfvEntry& e : in.sfv) sfv_names.insert(e.name);
  if (isComplete(raw)) {
    d.status = Status::DONE;
    return d;
  }

  // every configured source dead and job not complete: nothing left to download from
  if (!raw.listings.empty() && in.listings.empty()) {
    d.status = Status::FAILED;
    if (!in.last_failed_file.empty()) {
      d.failed_file = in.last_failed_file;
    }
    else {
      d.failed_file = in.sfv.empty() ? "" : in.sfv.front().name;
    }
    return d;
  }

  bool release_seen = false;
  std::set<std::string> all_files;
  for (const auto& entry : in.listings) {
    if (entry.second.release_present) release_seen = true;
    all_files.insert(entry.second.files.begin(), entry.second.files.end());
  }
  if (!release_seen) {
    d.status = Status::POLLING;
    return d;
  }

  // nfo and sfv come first, from whichever source holds them
  std::set<std::string> none;
  if (!in.nfo_present) {
    for (const std::string& file : all_files) {
      if (!endsWith(file, ".nfo")) continue;
      std::string site = pickSource(file, in.listings, in.free_slots, none);
      if (!site.empty()) {
        d.actions.push_back({file, site, true});
        break;
      }
    }
  }
  if (in.sfv.empty()) {
    for (const std::string& file : all_files) {
      if (!endsWith(file, ".sfv")) continue;
      std::string site = pickSource(file, in.listings, in.free_slots, none);
      if (!site.empty()) {
        d.actions.push_back({file, site, true});
        break;
      }
    }
  }

  // required sfv files not yet valid, from a source that has not produced a bad copy
  for (const gathersfv::SfvEntry& e : in.sfv) {
    if (verified(e.name)) continue;
    const std::set<std::string>& bad = bad_sites[e.name];
    std::string site = pickSource(e.name, in.listings, in.free_slots, bad);
    if (site.empty()) {
      bool maybe_more = false;  // a pending site may still serve a replacement copy
      for (const auto& entry : in.listings) {
        if (entry.second.pending && !bad.count(entry.first)) maybe_more = true;
      }
      if (!bad.empty() && !maybe_more) {
        d.status = Status::FAILED;
        d.failed_file = e.name;
        d.actions.clear();
        return d;
      }
      continue;  // not visible on any source yet
    }
    d.actions.push_back({e.name, site, true});
  }

  // extras: tracked and downloaded, but never gate DONE
  if (!in.sfv.empty()) {
    for (const std::string& file : all_files) {
      if (sfv_names.count(file) || endsWith(file, ".nfo") || endsWith(file, ".sfv")) continue;
      std::string site = pickSource(file, in.listings, in.free_slots, none);
      if (!site.empty()) d.actions.push_back({file, site, false});
    }
  }

  d.status = d.actions.empty() ? Status::POLLING : Status::DOWNLOADING;
  return d;
}

bool isTerminal(Status s) {
  return s == Status::DONE || s == Status::FAILED || s == Status::ABORTED;
}

bool canAbort(Status s) {
  return !isTerminal(s);
}

}
