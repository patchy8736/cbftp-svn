#include "bindaddress.h"

#include <algorithm>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>

namespace bindaddress {

// Address without "%scope" suffix, for comparison only
static std::string stripScope(const std::string& address) {
  return address.substr(0, address.find('%'));
}

std::string normalizeAddress(const std::string& address) {
  size_t pct = address.find('%');
  std::string host = stripScope(address);
  std::string scope = pct == std::string::npos ? "" : address.substr(pct);
  struct in6_addr addr;
  if (inet_pton(AF_INET6, host.c_str(), &addr) != 1) {
    return address;
  }
  char buf[INET6_ADDRSTRLEN];
  if (!inet_ntop(AF_INET6, &addr, buf, INET6_ADDRSTRLEN)) {
    return address;
  }
  return std::string(buf) + scope;
}

std::vector<std::string> getLocalAddresses() {
  std::vector<std::string> addresses;
  struct ifaddrs *ifaddr, *ifa;
  if (getifaddrs(&ifaddr) == -1) {
    return addresses;
  }
  for (ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
    if (ifa->ifa_addr == nullptr) {
      continue;
    }
    int family = ifa->ifa_addr->sa_family;
    if (family != AF_INET && family != AF_INET6) {
      continue;
    }
    socklen_t len = family == AF_INET ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
    char host[NI_MAXHOST];
    if (getnameinfo(ifa->ifa_addr, len, host, NI_MAXHOST, nullptr, 0, NI_NUMERICHOST) == 0) {
      addresses.push_back(normalizeAddress(host));
    }
  }
  freeifaddrs(ifaddr);
  return addresses;
}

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
  std::string ip = normalizeAddress(custom_ip);
  std::string key = stripScope(ip);
  auto isLocal = [&key](const std::string& local) { return stripScope(normalizeAddress(local)) == key; };
  if (std::none_of(local_addresses.begin(), local_addresses.end(), isLocal)) {
    return {Decision::REFUSE, ""};
  }
  // IPv6 literals contain ':', IPv4 literals do not
  bool custom_is_ipv6 = key.find(':') != std::string::npos;
  if (custom_is_ipv6 != ipv6) {
    return {Decision::SKIP, ""};
  }
  return {Decision::BIND, ip};
}

}
