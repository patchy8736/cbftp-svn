#include <cassert>

#include "../src/bindaddress.h"

using bindaddress::Decision;
using Core::AddressFamily;

int main() {
  std::vector<std::string> local = {"127.0.0.1", "::1", "192.168.1.10", "fd00::10"};

  // Localhost and All interfaces unchanged, regardless of custom IP or local addresses
  assert(bindaddress::resolve(ListeningMode::LOCALHOST, "", AddressFamily::IPV4, local).decision == Decision::BIND);
  assert(bindaddress::resolve(ListeningMode::LOCALHOST, "", AddressFamily::IPV4, local).address == "127.0.0.1");
  assert(bindaddress::resolve(ListeningMode::LOCALHOST, "", AddressFamily::IPV6, local).address == "::1");
  assert(bindaddress::resolve(ListeningMode::ALL, "", AddressFamily::IPV4, local).decision == Decision::BIND);
  assert(bindaddress::resolve(ListeningMode::ALL, "", AddressFamily::IPV4, local).address == "");
  assert(bindaddress::resolve(ListeningMode::ALL, "", AddressFamily::IPV6, local).address == "");
  assert(bindaddress::resolve(ListeningMode::ALL, "10.0.0.1", AddressFamily::IPV4, {}).decision == Decision::BIND);

  // Custom IP on a local IPv4 address: bind to it on the IPv4 socket
  auto v4 = bindaddress::resolve(ListeningMode::CUSTOM_IP, "192.168.1.10", AddressFamily::IPV4, local);
  assert(v4.decision == Decision::BIND);
  assert(v4.address == "192.168.1.10");

  // Custom IP on a local IPv6 address: bind to it on the IPv6 socket
  auto v6 = bindaddress::resolve(ListeningMode::CUSTOM_IP, "fd00::10", AddressFamily::IPV6, local);
  assert(v6.decision == Decision::BIND);
  assert(v6.address == "fd00::10");

  // IPv4 custom IP with IPv6 family: skip, do not open the IPv6 socket
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "192.168.1.10", AddressFamily::IPV6, local).decision == Decision::SKIP);
  // IPv6 custom IP with IPv4 family: skip
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "fd00::10", AddressFamily::IPV4, local).decision == Decision::SKIP);

  // Custom IP not on any local interface: refuse
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "10.9.9.9", AddressFamily::IPV4, local).decision == Decision::REFUSE);
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "fd00::99", AddressFamily::IPV6, local).decision == Decision::REFUSE);
  // Not-local check happens before family check: a non-local IPv6 with IPv4 family still refuses
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "fd00::99", AddressFamily::IPV4, local).decision == Decision::REFUSE);

  // Empty custom IP: refuse
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "", AddressFamily::IPV4, local).decision == Decision::REFUSE);
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "", AddressFamily::IPV6, local).decision == Decision::REFUSE);

  // No local addresses at all: custom IP cannot be local, refuse
  assert(bindaddress::resolve(ListeningMode::CUSTOM_IP, "192.168.1.10", AddressFamily::IPV4, {}).decision == Decision::REFUSE);

  return 0;
}
