#include <cassert>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../src/gather_decision.h"
#include "../src/gather_sfv.h"

using namespace gatherdecision;

static SiteListing listing(bool release, std::set<std::string> files) {
  SiteListing l;
  l.release_present = release;
  l.files = files;
  return l;
}

static std::map<std::string, std::string> actionMap(const Decision& d) {
  std::map<std::string, std::string> m;
  for (const Action& a : d.actions) m[a.file] = a.site;
  return m;
}

static Input sfvInput() {
  Input in;
  in.sfv = gathersfv::parseSfv("a.r00 00000001\na.r01 00000002\n");
  in.nfo_present = false;
  return in;
}

int main() {
  // source pick: prefers holder with a free download slot
  {
    std::map<std::string, SiteListing> l = {
      {"s1", listing(true, {"a.r00"})},
      {"s2", listing(true, {"a.r00"})},
    };
    assert(pickSource("a.r00", l, {{"s1", 0}, {"s2", 1}}, {}) == "s2");
    assert(pickSource("a.r00", l, {{"s1", 1}, {"s2", 0}}, {}) == "s1");
    // excluded sites are never picked
    assert(pickSource("a.r00", l, {{"s1", 1}, {"s2", 0}}, {"s1"}) == "s2");
    // no holder at all
    assert(pickSource("a.r99", l, {}, {}) == "");
  }

  // polling: no site shows the release yet
  {
    Input in = sfvInput();
    in.listings = {{"s1", listing(false, {})}};
    Decision d = decide(in);
    assert(d.status == Status::POLLING);
    assert(d.actions.empty());
  }

  // before sfv is known: sfv (and nfo) fetched from a site that lists them
  {
    Input in;
    in.nfo_present = false;
    in.listings = {{"s1", listing(true, {"a.sfv", "a.nfo"})}};
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    assert(d.actions.size() == 2);
    assert(d.actions[0].file == "a.nfo" && d.actions[0].site == "s1" && d.actions[0].required);
    assert(d.actions[1].file == "a.sfv" && d.actions[1].site == "s1" && d.actions[1].required);
  }

  // missing files are served from holders, preferring free slots; nfo comes first
  {
    Input in = sfvInput();
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01", "a.nfo"})},
      {"s2", listing(true, {"a.r00", "a.r01", "a.nfo"})},
    };
    in.free_slots = {{"s1", 0}, {"s2", 2}};
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    assert(d.actions.size() == 3);
    assert(d.actions[0].file == "a.nfo" && d.actions[0].site == "s2");
    std::map<std::string, std::string> m = actionMap(d);
    assert(m["a.r00"] == "s2");
    assert(m["a.r01"] == "s2");
  }

  // already complete at destination: DONE with no download actions
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "local", true}, {"a.r01", "local", true}};
    Decision d = decide(in);
    assert(d.status == Status::DONE);
    assert(d.actions.empty());
  }

  // completion requires the nfo: all sfv valid but nfo missing keeps job going
  {
    Input in = sfvInput();
    in.crc_results = {{"a.r00", "s1", true}, {"a.r01", "s1", true}};
    in.listings = {{"s1", listing(true, {"a.nfo"})}};
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    assert(d.actions.size() == 1);
    assert(d.actions[0].file == "a.nfo" && d.actions[0].site == "s1");
  }

  // extras never gate DONE
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", true}, {"a.r01", "s1", true}};
    in.listings = {{"s1", listing(true, {"a.jpg"})}};
    Decision d = decide(in);
    assert(d.status == Status::DONE);
    assert(d.actions.empty());
  }

  // extras are tracked as non-required downloads while the job is still running
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", true}};
    in.listings = {{"s1", listing(true, {"a.r01", "a.jpg"})}};
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    bool sawExtraOptional = false;
    bool sawRequired = false;
    for (const Action& a : d.actions) {
      if (a.file == "a.jpg" && !a.required) sawExtraOptional = true;
      if (a.file == "a.r01" && a.required) sawRequired = true;
    }
    assert(sawExtraOptional);
    assert(sawRequired);
  }

  // CRC failure: file re-sourced from a different site
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", false}, {"a.r01", "s1", true}};
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01"})},
      {"s2", listing(true, {"a.r00"})},
    };
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    std::map<std::string, std::string> m = actionMap(d);
    assert(m.count("a.r00") == 1 && m["a.r00"] == "s2");
    assert(m.count("a.r01") == 0);
  }

  // CRC failure from every source that serves the file: FAILED naming the file
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", false}, {"a.r01", "s1", true}};
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01"})},
    };
    Decision d = decide(in);
    assert(d.status == Status::FAILED);
    assert(d.failed_file == "a.r00");
    assert(d.actions.empty());
  }

  // CRC failure while another site's file list is still loading: wait, do not FAIL yet
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", false}, {"a.r01", "s1", true}};
    SiteListing s2 = listing(true, {});
    s2.pending = true;
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01"})},
      {"s2", s2},
    };
    Decision d = decide(in);
    assert(d.status != Status::FAILED);
    assert(d.actions.empty());
    // once s2 has loaded its list without the file, the job fails naming it
    in.listings["s2"].pending = false;
    d = decide(in);
    assert(d.status == Status::FAILED);
    assert(d.failed_file == "a.r00");
  }

  // dead source is skipped: remaining sources serve the release
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.dead_sites = {"s1"};
    in.free_slots = {{"s1", 5}, {"s2", 0}};
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01"})},
      {"s2", listing(true, {"a.r00", "a.r01"})},
    };
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    std::map<std::string, std::string> m = actionMap(d);
    assert(m.size() == 2);
    assert(m["a.r00"] == "s2" && m["a.r01"] == "s2");
  }

  // partial file whose source died restarts from another source holding it
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", true}};
    in.dead_sites = {"s1"};
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01"})},
      {"s2", listing(true, {"a.r00", "a.r01"})},
    };
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    std::map<std::string, std::string> m = actionMap(d);
    assert(m.count("a.r00") == 0);
    assert(m.count("a.r01") == 1 && m["a.r01"] == "s2");
  }

  // all sources dead before completion: job FAILS
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.dead_sites = {"s1", "s2"};
    in.listings = {
      {"s1", listing(true, {"a.r00", "a.r01"})},
      {"s2", listing(true, {"a.r00", "a.r01"})},
    };
    Decision d = decide(in);
    assert(d.status == Status::FAILED);
    assert(d.actions.empty());
  }

  // all sources dead but already complete: still DONE
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "s1", true}, {"a.r01", "s1", true}};
    in.dead_sites = {"s1"};
    in.listings = {{"s1", listing(true, {"a.r00", "a.r01"})}};
    Decision d = decide(in);
    assert(d.status == Status::DONE);
  }

  // already-complete: all sfv CRCs valid and nfo present -> complete
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "local", true}, {"a.r01", "local", true}};
    assert(isComplete(in));
    Decision d = decide(in);
    assert(d.status == Status::DONE);
  }

  // partial local dir (CRC missing for one file) -> not complete, downloads missing files
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "local", true}};
    in.listings = {{"s1", listing(true, {"a.r00", "a.r01"})}};
    assert(!isComplete(in));
    Decision d = decide(in);
    assert(d.status == Status::DOWNLOADING);
    std::map<std::string, std::string> m = actionMap(d);
    assert(m.size() == 1 && m["a.r01"] == "s1");
  }

  // bad local CRC or missing nfo or missing sfv -> not complete
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.crc_results = {{"a.r00", "local", true}, {"a.r01", "local", false}};
    assert(!isComplete(in));
    in.crc_results = {{"a.r00", "local", true}, {"a.r01", "local", true}};
    in.nfo_present = false;
    assert(!isComplete(in));
    Input none;
    none.nfo_present = true;
    assert(!isComplete(none));
  }

  // all sources dead: failed file is the one whose transfer last failed
  {
    Input in = sfvInput();
    in.nfo_present = true;
    in.dead_sites = {"s1"};
    in.last_failed_file = "a.r01";
    in.listings = {{"s1", listing(true, {"a.r00", "a.r01"})}};
    Decision d = decide(in);
    assert(d.status == Status::FAILED);
    assert(d.failed_file == "a.r01");
  }

  // abort allowed only while the job is still running
  assert(canAbort(Status::POLLING));
  assert(canAbort(Status::DOWNLOADING));
  assert(!canAbort(Status::DONE));
  assert(!canAbort(Status::FAILED));
  assert(!canAbort(Status::ABORTED));
  assert(isTerminal(Status::ABORTED));
  assert(!isTerminal(Status::DOWNLOADING));

  return 0;
}
