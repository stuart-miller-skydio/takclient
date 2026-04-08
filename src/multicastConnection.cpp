#include "multicastConnection.h"

#include <algorithm>
#include <arpa/inet.h>
#include <cstring>
#include <fcntl.h>
#include <net/if.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "connection.h"
#include "handler.h"

namespace takclient {
MulticastConnection::MulticastConnection(Handler* handler) : Connection(handler) {}

MulticastConnection::~MulticastConnection() {
  disconnect();
}

bool MulticastConnection::connect(const std::string& interface, const std::string& address,
                                  const uint16_t port) {
  _interface = interface;
  bool success = Connection::connect(address, port);
  _id = "multicast:" + _interface + ":" + _address + ":" + std::to_string(_port);
  return success;
}

bool MulticastConnection::disconnect() {
  return Connection::disconnect();
}

bool MulticastConnection::_connect() {
  // Create socket
  _socketFd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, IPPROTO_UDP);
  if (_socketFd == -1) {
    log("Failed to create socket");
    return false;
  }
  int flags = fcntl(_socketFd, F_GETFL, 0);
  if (fcntl(_socketFd, F_SETFL, flags | O_NONBLOCK) == -1) {
    log("Failed to set socket flags");
    return false;
  }
  int reuse = 1;
  if (setsockopt(_socketFd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
    log("Failed to set SO_REUSEADDR (Error %u: %s)", errno, std::strerror(errno));
    return false;
  }

  // Bind to the multicast port
  struct sockaddr_in addr = {0, 0, {0}, {0}};
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(_port);
  if (bind(_socketFd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
    log("Failed to bind socket (Error %u: %s)", errno, std::strerror(errno));
    return false;
  }

  // Join multicast group
  struct ip_mreq mreq = {{0}, {0}};
  mreq.imr_multiaddr.s_addr = inet_addr(_address.c_str());
  if (_interface.empty()) {
    mreq.imr_interface.s_addr = htonl(INADDR_ANY);
  } else {
    struct ifreq ifr = {{0}, {{0, {0}}}};
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, _interface.c_str(), IFNAMSIZ - 1);
    if (ioctl(_socketFd, SIOCGIFADDR, &ifr) < 0) {
      log("Failed to get interface address for %s (Error %u: %s)", _interface.c_str(), errno,
          std::strerror(errno));
      return false;
    }
    mreq.imr_interface.s_addr =
        reinterpret_cast<struct sockaddr_in*>(&ifr.ifr_addr)->sin_addr.s_addr;
  }
  if (setsockopt(_socketFd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
    log("Failed to join multicast group (Error %u: %s)", errno, std::strerror(errno));
    return false;
  }

  if (setsockopt(_socketFd, IPPROTO_IP, IP_MULTICAST_IF, &mreq.imr_interface,
                 sizeof(mreq.imr_interface)) < 0) {
    log("Failed to set multicast interface (Error %u: %s)", errno, std::strerror(errno));
    return false;
  }

  int loop = 0;
  if (setsockopt(_socketFd, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, sizeof(loop)) < 0) {
    log("Failed to disable multicast loopback (Error %u: %s)", errno, std::strerror(errno));
    return false;
  }

  _setState(CONNECTED);
  return true;
}

bool MulticastConnection::_read() {
  if (!_waitForSocket(loopTime(), true, false)) {
    return true;
  }

  struct sockaddr_in srcAddr = {0, 0, {0}, {0}};
  socklen_t srcAddrLen = sizeof(srcAddr);
  ssize_t n = recvfrom(_socketFd, readBuffer, readBufferSize, 0,
                       reinterpret_cast<struct sockaddr*>(&srcAddr), &srcAddrLen);
  if (n > 0) {
    return _parseMessage(n);
  } else if (n == 0) {
    return true;
  } else {
    log("Read error %u: %s", errno, std::strerror(errno));
    return false;
  }
}

bool MulticastConnection::_write(const std::vector<uint8_t>& data) {
  if (data.empty()) {
    return true;
  }
  if (!_waitForSocket(loopTime(), false, true)) {
    log("Socket not writable");
    return false;
  }
  struct sockaddr_in addr = {0, 0, {0}, {0}};
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = inet_addr(_address.c_str());
  addr.sin_port = htons(_port);
  ssize_t n = sendto(_socketFd, data.data(), data.size(), 0,
                     reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr));
  if (n > 0) {
    log("Wrote %i bytes", n);
    return true;
  } else {
    log("Write error %u: %s", errno, std::strerror(errno));
    return false;
  }
}

}  // namespace takclient
