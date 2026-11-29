#include "httpserver.h"

#include <ifaddrs.h>
#include <netdb.h>
#include <vector>

#include "bindaddress.h"
#include "core/iomanager.h"
#include "core/types.h"
#include "eventlog.h"
#include "globalcontext.h"
#include "httpconn.h"
#include "remotecommandhandler.h"

// Numeric addresses of all local interfaces, IPv6 in compact form
static std::vector<std::string> getLocalAddresses() {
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
      addresses.push_back(Core::IOManager::compactIPv6Address(host));
    }
  }
  freeifaddrs(ifaddr);
  return addresses;
}

HTTPServer::HTTPServer() : enabled(false), port(DEFAULT_API_PORT), sockid4(-1), sockid6(-1) {

}

HTTPServer::~HTTPServer() {
  close();
}

bool HTTPServer::getEnabled() const {
  return enabled;
}

int HTTPServer::getPort() const {
  return port;
}

void HTTPServer::setEnabled(bool enabled) {
  if (port != -1 && enabled && !this->enabled) {
    bindListen();
  }
  else if (port != -1 && !enabled && this->enabled) {
    close();
  }
  this->enabled = enabled;
}

void HTTPServer::setPort(int port) {
  if (this->port == port) {
    return;
  }
  this->port = port;
  if (port <= 0 || !enabled) {
    return;
  }
  close();
  bindListen();
}

void HTTPServer::bindListen() {
  RemoteCommandHandler* rch = global->getRemoteCommandHandler();
  bool listenall = rch->getListenAll();
  std::string customip = rch->getListenCustomIP();
  if (!listenall && !customip.empty()) {
    // Custom IP mode: resolve per family, refuse to start if the address is not local
    customip = Core::IOManager::compactIPv6Address(customip);
    std::vector<std::string> locals = getLocalAddresses();
    bindaddress::Result r4 = bindaddress::resolve(ListeningMode::CUSTOM_IP, customip, Core::AddressFamily::IPV4, locals);
    bindaddress::Result r6 = bindaddress::resolve(ListeningMode::CUSTOM_IP, customip, Core::AddressFamily::IPV6, locals);
    if (r4.decision == bindaddress::Decision::REFUSE) {
      global->getEventLog()->log("HTTPServer", "Custom IP " + customip + " is not a local interface address, API not started");
      return;
    }
    if (r4.decision == bindaddress::Decision::BIND) {
      sockid4 = global->getIOManager()->registerTCPServerSocket(this, port, Core::AddressFamily::IPV4, false, r4.address);
    }
    if (r6.decision == bindaddress::Decision::BIND && Core::IOManager::ipv6Enabled()) {
      sockid6 = global->getIOManager()->registerTCPServerSocket(this, port, Core::AddressFamily::IPV6, false, r6.address);
    }
    global->getEventLog()->log("HTTPServer", "Listening on " + customip + " TCP port " + std::to_string(port));
    return;
  }
  sockid4 = global->getIOManager()->registerTCPServerSocket(this, port, Core::AddressFamily::IPV4, !listenall);
  if (Core::IOManager::ipv6Enabled()) {
    sockid6 = global->getIOManager()->registerTCPServerSocket(this, port, Core::AddressFamily::IPV6, !listenall);
  }
  std::string listeninterface = listenall ? "all interfaces" : "localhost";
  global->getEventLog()->log("HTTPServer", "Listening on " + listeninterface + " TCP port " + std::to_string(port));
}

void HTTPServer::close() {
  if (sockid4 != -1) {
    global->getIOManager()->closeSocket(sockid4);
    sockid4 = -1;
  }
  if (sockid6 != -1) {
    global->getIOManager()->closeSocket(sockid6);
    sockid6 = -1;
  }
  global->getEventLog()->log("HTTPServer", "Closing TCP sockets.");
}

void HTTPServer::FDNew(int sockid, int newsockid) {
  Core::AddressFamily addrfam = (sockid == sockid4) ? Core::AddressFamily::IPV4 : Core::AddressFamily::IPV6;
  for (HTTPConn& conn : conns) {
    if (conn.activate(newsockid, addrfam, true)) {
      return;
    }
  }
  conns.emplace_back();
  conns.back().activate(newsockid, addrfam, true);
}

void HTTPServer::FDFail(int sockid, const std::string& err) {
  global->getEventLog()->log("HTTPServer",
      "Failed to listen on TCP port " + std::to_string(port) + ": " + err, Core::LogLevel::WARNING);
}
