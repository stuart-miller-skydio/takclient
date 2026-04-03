#pragma once

#include <sys/socket.h>

#include <string>

#include "connectionBase.h"
#include "handler.h"

namespace taktok {

class Connection : public ConnectionBase {
  public:
    Connection(Handler* handler, const std::string& address, const uint16_t port);
    ~Connection();

    std::string id() const;

  protected:
    virtual bool _init() override;
    virtual bool _validate() override;
    virtual bool _resolveHost() override;
    virtual bool _connect() override;
    virtual bool _connected() override;
    virtual bool _disconnected() override;
    virtual bool _error() override;

    bool _waitForSocket(int ms, bool read, bool write);

    std::string _address;
    uint16_t _port = 0;
    struct sockaddr_storage _addrStorage;
    int _socketFd = -1;

  private:
};

}  // namespace taktok