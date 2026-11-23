#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "gather_sfv.h"

// Pure gather decision core: source pick, required-file completion, and
// already-complete detection. No FTP, engine, or connection dependencies.

namespace gatherdecision {

struct SiteListing {
  bool release_present;
  std::set<std::string> files;
  bool pending = false;  // release shown but file list not loaded yet; may still serve files
};

struct CrcResult {
  std::string file;
  std::string site;  // site the copy came from; "local" for the destination
  bool valid;
};

struct Input {
  std::vector<gathersfv::SfvEntry> sfv;  // empty until the sfv has been downloaded
  bool nfo_present;
  std::map<std::string, SiteListing> listings;  // keyed by site name
  std::map<std::string, int> free_slots;        // free download slots per site
  std::vector<CrcResult> crc_results;           // latest result per file wins
  std::set<std::string> dead_sites;             // offline or erroring for this job; never used again
  std::string last_failed_file;                 // file whose transfer last failed; named when every source is dead
};

struct Action {
  std::string file;
  std::string site;
  bool required;  // false for extras, which never gate DONE
};

enum class Status { POLLING, DOWNLOADING, DONE, FAILED, ABORTED };

bool isTerminal(Status s);
bool canAbort(Status s);

struct Decision {
  Status status;
  std::vector<Action> actions;
  std::string failed_file;  // set when status is FAILED
};

// Returns the site holding the file that has the most free slots, skipping
// excluded sites. Returns "" when no eligible site lists the file.
std::string pickSource(const std::string& file,
                       const std::map<std::string, SiteListing>& listings,
                       const std::map<std::string, int>& free_slots,
                       const std::set<std::string>& excluded);

Decision decide(const Input& in);

// True when every sfv entry has a latest CRC result that is valid and nfo is present.
// An empty sfv is never complete.
bool isComplete(const Input& in);

}
