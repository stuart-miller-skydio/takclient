#include "connection.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <memory.h>
#include <netdb.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "connectionBase.h"
#include "handler.h"
#include "readData.h"
#include "takmessage.pb.h"
#include "util.h"

namespace takclient {

Connection::Connection(Handler* handler) : ConnectionBase(handler) {}

Connection::~Connection() {}

bool Connection::connect(const std::string& address, const uint16_t port) {
    _address = address;
    _port = port;
    _id = _address + ":" + std::to_string(_port);
    log("Adding connection %s:%u", address.c_str(), port);
    return ConnectionBase::connect();
}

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
    return true;
}

bool Connection::_init() {
    return true;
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

bool Connection::_connected() {
    bool success = true;
    success &= _read();
    while (success && _running && !_writeQueue.empty()) {
        if (!_writeQueueMutex.try_lock_for(std::chrono::milliseconds(loopTime()))) {
            log("Couldn't acquire write mutex");
            break;
        }
        success &= _write(_writeQueue.front());
        _writeQueue.pop();
        _writeQueueMutex.unlock();
    }
    if (!success) {
        _setState(DISCONNECTED);
    }
    return success;
}

bool Connection::_disconnected() {
    close(_socketFd);
    return true;
}

bool Connection::_error() {
    return true;
}

bool Connection::_read() {
    if (!_waitForSocket(loopTime(), true, false)) {
        log("Socket not readable");
        return false;
    }
    ssize_t n = ::read(_socketFd, readBuffer, readBufferSize);
    if (n > 0) {
        return _parseMessage(n);
    } else {
        log("Write error %u: %s", errno, std::strerror(errno));
        return false;
    }
}

bool Connection::_write(const std::vector<uint8_t>& data) {
    if (data.empty()) {
        return true;
    }
    if (!_waitForSocket(loopTime(), false, true)) {
        log("Socket not writable");
        return false;
    }
    ssize_t n = ::send(_socketFd, data.data(), data.size(), 0);
    if (n > 0) {
        log("Wrote %i bytes", n);
        return true;
    } else {
        log("Write error %u: %s", errno, std::strerror(errno));
        return false;
    }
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
}

uint64_t varintDecode(const uint8_t* buf, size_t* len) {
    size_t i = 0;
    uint64_t v = 0;
    int shiftBits = 0;
    bool complete = false;
    while (!complete && i < *len && shiftBits < (64 - 7)) {
        int x = buf[i] & 0x7F;
        v |= (x << shiftBits);
        shiftBits += 7;
        if ((buf[i++] & 0x80) == 0) {
            complete = true;
        }
    }
    if (!complete) {
        throw std::invalid_argument("Could not decode varint");
    }
    *len = i;
    return v;
}
#define TAKPROTO_MAGIC 0xbf
size_t isTAKProtoHeader(const uint8_t* d, size_t len) {
    if (len < 1 || d[0] != TAKPROTO_MAGIC) return 0;

    d++;
    len--;

    uint64_t v;
    size_t i = len;

    try {
        v = varintDecode(d, &i);
        len -= i;
    } catch (std::invalid_argument&) {
        return 0;
    }

    if (len < 1 || v < 1 || v > 1 || d[i] != TAKPROTO_MAGIC) return 0;

    return i + 2;
}

bool Connection::_parseMessage(int bytesRead) {
    if (bytesRead <= 0) {
        return false;
    }
    ReadData data;
    // Try to read protobuf
    static const std::vector<uint8_t> takProtoHeader = {0xbf, 0x01, 0xbf};
    if (std::equal(takProtoHeader.begin(), takProtoHeader.end(), readBuffer)) {
        atakmap::commoncommo::protobuf::v1::TakMessage takMessage;
        if (takMessage.ParseFromArray(readBuffer + takProtoHeader.size(),
                                      bytesRead - takProtoHeader.size())) {
            if (takMessage.has_cotevent()) {
                data.cotData = takMessage.cotevent();
            } else {
                // some other kind of tak message, ignore for now
            }
        }
    }
    // Try to read XML
    else {
        static const char* messageEnd = "</event>";
        auto it = std::search(readBuffer, readBuffer + readBufferSize, messageEnd,
                              messageEnd + sizeof(messageEnd));
        if (it != readBuffer + readBufferSize) {
            data.xmlData = std::vector<xmlChar>(readBuffer, it + sizeof(messageEnd));
        } else {
            data.xmlData =
                std::vector<xmlChar>(readBuffer, readBuffer + bytesRead / sizeof(readBuffer[0]));
        }
    }
    // Send data to handler
    auto readCallback = _handler->readCallback();
    if (readCallback) {
        if (!_readQueueMutex.try_lock_for(std::chrono::milliseconds(loopTime()))) {
            log("Couldn't acquire read mutex");
            return false;
        }
        readCallback(data);
        _readQueueMutex.unlock();
    }
    return true;
}

}  // namespace takclient