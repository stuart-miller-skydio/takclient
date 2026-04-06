#include "connection.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <memory.h>
#include <netdb.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstring>
#include <string>

#include "connectionBase.h"
#include "handler.h"

namespace takclient {

Connection::Connection(Handler* handler, const std::string& address, const uint16_t port)
    : ConnectionBase(handler), _address(address), _port(port) {
    _id = _address + ":" + std::to_string(_port);
    log("Adding connection %s:%u", address.c_str(), port);
    _setState(VALIDATE);
}

Connection::~Connection() {}

bool Connection::send(const std::vector<uint8_t>& data) {
    if (_writeQueue.size() >= 1000) {
        log("Write buffer full");
    } else {
        if (!data.empty() && state() == CONNECTED) {
            if (_writeQueueMutex.try_lock_for(std::chrono::milliseconds(loopTime()))) {
                _writeQueue.push(std::vector<uint8_t>(data));
                _writeQueueMutex.unlock();
                return true;
            }
        }
    }
    return false;
}

bool Connection::disconnect() {
    _running = false;
    _setState(DISCONNECTED);
}

bool Connection::_init() {}

bool Connection::_validate() {
    if (_address.empty()) {
        _setState(ERROR);
        return false;
    }
    struct sockaddr_in sa;
    if (inet_pton(AF_INET, _address.c_str(), &(sa.sin_addr)) == 1) {
        _setState(CONNECTING);
    } else {
        _setState(RESOLVE_HOST);
    }
    return true;
}

bool Connection::_resolveHost() {
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo* addrinfo;
    bool resolved = false;
    if (getaddrinfo(_address.c_str(), NULL, &hints, &addrinfo) == 0) {
        while (addrinfo) {
            if (addrinfo->ai_addr->sa_family == AF_INET) {  // Only IPv4 for now
                struct sockaddr_in* s = (struct sockaddr_in*)addrinfo->ai_addr;
                s->sin_port = htons(_port);
                memcpy(&_addrStorage, s, sizeof(sockaddr_in));

                char ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &(s->sin_addr), ip, INET_ADDRSTRLEN);
                log("Resolved %s to %s", _address.c_str(), ip);
                resolved = true;

                break;
            }
            addrinfo = addrinfo->ai_next;
        }
        freeaddrinfo(addrinfo);
    }
    if (resolved) {
        _setState(CONNECTING);
        _setLoopTime(10);
        return true;
    } else {
        log("Failed to resolve address %s", _address.c_str());
        _setLoopTime(2000);
        return false;
    }
}

bool Connection::_connect() {
    // Create socket
    _socketFd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP);
    if (_socketFd == -1) {
        log("Failed to create socket");
        return false;
    }
    int flags = fcntl(_socketFd, F_GETFL, 0);
    if (fcntl(_socketFd, F_SETFL, flags | O_NONBLOCK) == -1) {
        log("Failed to set socket flags");
        return false;
    }

    // Connect socket
    sockaddr* temp = (struct sockaddr*)(&_addrStorage);
    if (::connect(_socketFd, temp, sizeof(sockaddr_in)) < 0) {
        if (errno == EINPROGRESS) {
            // Might need to do SSL stuff later, hold on for now...
            log("Connection in progress");
        } else {
            log("Failed to connect socket (Error %u: %s)", errno, std::strerror(errno));
            return false;
        }
    } else {
        _setState(CONNECTED);
    }
    return true;
}

bool Connection::_connected() {}

bool Connection::_disconnected() {
    close(_socketFd);
}

bool Connection::_error() {}

bool Connection::_read() {}

bool Connection::_write(const std::vector<uint8_t>& data) {}

// bool Connection::read(std::vector<uint8_t>& data) {
//     // _waitForSocket(500, true, false);
//     data.clear();
//     int available = 0;
//     if (ioctl(_socketFd, FIONREAD, &available) != -1) {
//         constexpr int bufferSize = 1000;
//         uint8_t buffer[bufferSize];
//         data.reserve((int)available);
//         while (available > 0) {
//             ssize_t n = ::read(_socketFd, buffer, std::min(bufferSize, available));
//             if (n > 0) {
//                 std::vector<uint8_t> temp;
//                 temp.assign(buffer, buffer + (int)n);
//                 data.insert(data.end(), temp.begin(), temp.end());
//                 available -= n;
//             } else if (n < 0) {
//                 if (errno == EAGAIN || errno == EWOULDBLOCK) {
//                     return false;
//                 } else {
//                     log("read error: errno=%u (%s)", errno, std::strerror(errno));
//                     return false;
//                 }
//             } else {
//                 return false;
//             }
//         }
//     }
//     return data.size() > 0;
// }

bool Connection::_waitForSocket(int ms, bool read, bool write) {
    struct timeval timeout;
    timeout.tv_sec = (ms / 1000);
    timeout.tv_usec = (ms % 1000) * 1000;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(_socketFd, &set);
    int result =
        select(_socketFd + 1, read ? &set : nullptr, write ? &set : nullptr, nullptr, &timeout);
    return result > 0;
}

}  // namespace takclient