#include "connection.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <limits.h>
#include <memory.h>
#include <netdb.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstdarg>
#include <cstring>

#include "commo.h"

namespace opencommo {

Connection::Connection(Commo* commo) : _commo(commo) {}

Connection::~Connection() {}

std::string Connection::id() const {
    return _address + ":" + std::to_string(_port);
}

bool Connection::connect(const std::string& address, const uint16_t port) {
    log("Connecting to %s:%u", address.c_str(), port);

    bool resolved = false;

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo* addrinfo;
    if (getaddrinfo(address.c_str(), NULL, &hints, &addrinfo) == 0) {
        while (addrinfo) {
            if (addrinfo->ai_addr->sa_family == AF_INET) {  // Only IPv4 for now
                struct sockaddr_in* s = (struct sockaddr_in*)addrinfo->ai_addr;
                s->sin_port = htons(port);
                memcpy(&_addrStorage, s, sizeof(sockaddr_in));

                char ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &(s->sin_addr), ip, INET_ADDRSTRLEN);
                log("Resolved to: %s", ip);
                resolved = true;

                break;
            }
            addrinfo = addrinfo->ai_next;
        }
        freeaddrinfo(addrinfo);
    }
    if (resolved) {
    } else {
        log("Failed to resolve address %s", address.c_str());
        return false;
    }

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
    }

    // Done
    _address = address;
    _port = port;
    return true;
}

bool Connection::disconnect() {
    fclose((FILE*)_socketFd);
    return true;
}

bool Connection::read(std::vector<uint8_t>& data) {
    // _waitForSocket(500, true, false);
    data.clear();
    int available = 0;
    if (ioctl(_socketFd, FIONREAD, &available) != -1) {
        constexpr int bufferSize = 1000;
        uint8_t buffer[bufferSize];
        data.reserve((int)available);
        while (available > 0) {
            ssize_t n = ::read(_socketFd, buffer, std::min(bufferSize, available));
            if (n > 0) {
                std::vector<uint8_t> temp;
                temp.assign(buffer, buffer + (int)n);
                data.insert(data.end(), temp.begin(), temp.end());
                available -= n;
            } else if (n < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    return false;
                } else {
                    log("read error: errno=%u (%s)", errno, std::strerror(errno));
                    return false;
                }
            } else {
                return false;
            }
        }
    }
    return data.size() > 0;
}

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
    // if (result < 0) {
    //     log("write error");
    //     return false;
    // } else if (result > 0) {
    //     log("success");
    //     // break;
    // } else {
    //     log("waiting");
    // }
    // // }
}

}  // namespace opencommo