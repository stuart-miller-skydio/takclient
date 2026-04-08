#pragma once

#include <functional>
#include <mutex>
#include <queue>
#include <string>
#include <sys/socket.h>

#include "connectionBase.h"
#include "handler.h"
#include "readData.h"

namespace takclient {

class Connection : public ConnectionBase {
 public:
  Connection(Handler* handler);
  ~Connection() override;

  bool connect(const std::string& address, const uint16_t port);
  bool disconnect() override;

  bool send(const std::vector<uint8_t>& data);

 protected:
  bool _init() override;
  bool _validate() override;
  bool _resolveHost() override;
  bool _connect() override;
  bool _connected() override;
  bool _disconnected() override;
  bool _error() override;

  bool _write(const std::vector<uint8_t>& data) override;
  bool _read() override;

  bool _waitForSocket(int ms, bool read, bool write);
  bool _parseMessage(int bytesRead);

  std::string _address;
  uint16_t _port = 0;
  struct sockaddr_storage _addrStorage = {0, {0}, 0};
  int _socketFd = -1;

  std::queue<std::vector<std::uint8_t>> _writeQueue;
  std::timed_mutex _writeQueueMutex;

  static constexpr int readBufferSize = 10000;
  uint8_t readBuffer[readBufferSize] = {0};
  std::timed_mutex _readQueueMutex;
  std::function<void(const ReadData&)> _readCallback = nullptr;

 private:
};

}  // namespace takclient
