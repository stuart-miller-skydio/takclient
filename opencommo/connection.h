#pragma once

#include <netinet/in.h>
#include <sys/socket.h>

#include <string>

#include "commo.h"

namespace opencommo {

class Connection {
  public:
    Connection(Commo* commo);
    ~Connection();

    std::string id() const;

    bool connect(const std::string& address, const uint16_t port);
    bool disconnect();

    bool read(std::vector<uint8_t>& data);

  protected:
    bool _waitForSocket(int ms, bool read, bool write);
    template <typename... Args>
    void log(const char* fmt, Args&&... args) {
        _commo->log(fmt, std::forward<Args>(args)...);
    }

    std::string _address;
    uint16_t _port = 0;
    struct sockaddr_storage _addrStorage;
    Commo* _commo = nullptr;
    int _socketFd = -1;

  private:
};

}  // namespace opencommo