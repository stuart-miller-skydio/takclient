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

#include <chrono>
#include <cstdarg>
#include <cstring>

#include "commo.h"

namespace opencommo {

Connection::Connection(Commo* commo, const std::string& address, const uint16_t port)
    : _commo(commo), _address(address), _port(port) {
    _thread = new std::thread(&Connection::_run, this);
    _running = true;
    _state = INIT;
    _thread->detach();

    log("Adding connection %s:%u", address.c_str(), port);
    _setState(VALIDATE);
}

Connection::~Connection() {
    _running = false;
    std::unique_lock<std::mutex> lock(_stateMutex);
    _threadExited.wait(lock, [this] { return !_running; });
    delete _thread;
}

std::string Connection::id() const {
    return _address + ":" + std::to_string(_port);
}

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

bool Connection::_disconnected() {}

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

void Connection::_run() {
    while (_running) {
        // Wait
        std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
        _lastLoop = now;
        int sleepMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                          (_lastLoop - now) + std::chrono::milliseconds(_loopTime))
                          .count();
        usleep(sleepMs * 1000);
        // Run state
        switch (_state) {
            case INIT:
                break;
            case VALIDATE:
                _validate();
                break;
            case RESOLVE_HOST:
                _resolveHost();
                if (_state == RESOLVE_HOST) {
                    _setLoopTime(2000);
                } else {
                    _setLoopTime(10);
                }
                break;
            case CONNECTING:
                _connect();
                break;
            case CONNECTED:
                _connected();
                break;
            case ERROR:
                break;
            default:
                break;
        }
    }
    std::lock_guard<std::mutex> lock(_stateMutex);
    _threadExited.notify_one();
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
        return true;
    } else {
        log("Failed to resolve address %s", _address.c_str());
        return false;
    }
}

void Connection::_setState(const State state) {
    static const std::map<State, std::string> stateNames = {
        {INIT, "Init"},
        {VALIDATE, "Validate"},
        {RESOLVE_HOST, "Resolve host"},
        {CONNECTING, "Connecting"},
        {CONNECTED, "Connected"},
        {DISCONNECTED, "Disconnected"},
        {ERROR, "Error"},
    };
    if (_state != state) {
        std::lock_guard<std::mutex> lock(_stateMutex);
        log("State changed from %s to %s", stateNames.at(_state).c_str(),
            stateNames.at(state).c_str());
        _state = state;
    }
}

void Connection::_setLoopTime(const int loopTime) {
    _loopTime = loopTime;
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