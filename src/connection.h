#pragma once

#include <sys/socket.h>

#include <functional>
#include <mutex>
#include <queue>
#include <string>

#include "connectionBase.h"
#include "handler.h"
#include "readData.h"

namespace takclient {

class Connection : public ConnectionBase {
  public:
    Connection(Handler* handler);
    ~Connection();

    bool connect(const std::string& address, const uint16_t port);

    bool send(const std::vector<uint8_t>& data);
    bool disconnect();

  protected:
    virtual bool _init() override;
    virtual bool _validate() override;
    virtual bool _resolveHost() override;
    virtual bool _connect() override;
    virtual bool _connected() override;
    virtual bool _disconnected() override;
    virtual bool _error() override;

    virtual bool _write(const std::vector<uint8_t>& data) override;
    virtual bool _read() override;

    bool _waitForSocket(int ms, bool read, bool write);
    bool _parseMessage(int bytesRead);

    std::string _address;
    uint16_t _port = 0;
    struct sockaddr_storage _addrStorage;
    int _socketFd = -1;

    std::queue<std::vector<std::uint8_t>> _writeQueue;
    std::timed_mutex _writeQueueMutex;

    static constexpr int readBufferSize = 10000;
    uint8_t readBuffer[readBufferSize];
    std::timed_mutex _readQueueMutex;
    std::function<void(const ReadData&)> _readCallback = nullptr;

  private:
};

}  // namespace takclient