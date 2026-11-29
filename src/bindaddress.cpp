#include "bindaddress.h"

#include <algorithm>

namespace bindaddress {

Result resolve(ListeningMode mode, const std::string& custom_ip, Core::AddressFamily family,
               const std::vector<std::string>& local_addresses) {
  bool ipv6 = family == Core::AddressFamily::IPV6;
  if (mode == ListeningMode::LOCALHOST) {
    return {Decision::BIND, ipv6 ? "::1" : "127.0.0.1"};
  }
  if (mode == ListeningMode::ALL) {
    return {Decision::BIND, ""};
  }
  if (custom_ip.empty()) {
    return {Decision::REFUSE, ""};
  }
  if (std::find(local_addresses.begin(), local_addresses.end(), custom_ip) == local_addresses.end()) {
    return {Decision::REFUSE, ""};
  }
  // IPv6 literals contain ':', IPv4 literals do not
  bool custom_is_ipv6 = custom_ip.find(':') != std::string::npos;
  if (custom_is_ipv6 != ipv6) {
    return {Decision::SKIP, ""};
  }
  return {Decision::BIND, custom_ip};
}

}
