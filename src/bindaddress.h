#pragma once

#include <string>
#include <vector>

#include "core/types.h"
#include "remotecommandhandler.h"

// Pure bind-address resolver for the API listening mode. No sockets.
// Local addresses are passed in by the caller, or obtained with getLocalAddresses().

namespace bindaddress {

// Canonical numeric form of an address: IPv6 compacted, "%scope" suffix kept.
// Non-IPv6 input is returned unchanged.
std::string normalizeAddress(const std::string& address);

// Numeric addresses of all local interfaces, normalized
std::vector<std::string> getLocalAddresses();

enum class Decision {
  BIND,   // bind the socket of the given family to Result::address
  SKIP,   // do not open a socket for this family
  REFUSE  // API must not start
};

struct Result {
  Decision decision;
  std::string address; // empty with BIND means all interfaces
};

Result resolve(ListeningMode mode, const std::string& custom_ip, Core::AddressFamily family,
               const std::vector<std::string>& local_addresses);

}
