#pragma once

#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gather_decision.h"
#include "gather_sfv.h"
#include "path.h"
#include "requestcallback.h"

class Engine;
class TransferJob;

// Engine-owned gather job: polls its source sites for one release, downloads sfv
// and nfo first, then the remaining release files, verifying each sfv file by CRC.
class GatherJob : public RequestCallback {
public:
  struct FileState {
    std::string site;
    std::shared_ptr<TransferJob> tj;  // set while the download is running
    bool finished = false;
    bool verified = false;
  };

  GatherJob(unsigned int id, const std::string& release, const std::string& section,
      const std::list<std::string>& sources, const Path& dstpath);
  unsigned int getId() const;
  const std::string& getName() const;
  const std::string& getSection() const;
  const std::list<std::string>& getSources() const;
  const Path& getDstPath() const;
  const std::string& getFailedFile() const;
  const std::map<std::string, FileState>& getFiles() const;
  const std::vector<gathersfv::SfvEntry>& getSfv() const;
  std::string getStatusString() const;
  bool isFinished() const;
  bool hasPendingRequests() const;
  // true when the local release dir passes the decision core's DONE rule (sfv CRCs and nfo)
  bool isLocallyComplete() const;
  void markDone();
  bool canAbort() const;
  // sets ABORTED, clears file transfer refs, returns the still-running transfers to cancel
  std::list<std::shared_ptr<TransferJob>> markAborted();
  void start();
  void tick(Engine& engine);
  bool requestReady(void* service, int requestid) override;

private:
  struct PollView {
    bool release_present = false;
    bool files_loaded = false;
    std::set<std::string> files;
  };
  struct PendingPoll {
    std::string site;
    bool releasedir;
  };
  void pollSites();

  unsigned int id;
  std::string release;
  std::string section;
  std::list<std::string> sources;
  Path dstpath;
  Path reldst;  // dstpath + release folder, where the files land
  gatherdecision::Status status;
  std::string failedfile;
  std::string lastfailedfile;  // file whose transfer most recently failed
  std::vector<gathersfv::SfvEntry> sfv;
  std::vector<gatherdecision::CrcResult> crcresults;
  std::map<std::string, FileState> files;
  std::map<std::string, PollView> views;
  std::set<std::string> deadsites;  // sites that failed a transfer; skipped for the rest of the job
  std::map<std::pair<void*, int>, PendingPoll> pendingpolls;
  unsigned int ticks;
};
