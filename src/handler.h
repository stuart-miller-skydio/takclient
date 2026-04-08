#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "connectionState.h"
#include "readData.h"

// Forward declarations
struct ssl_ctx_st;
typedef struct ssl_ctx_st SSL_CTX;
namespace takclient {
class Connection;
}

namespace takclient {

class Handler {
 public:
  Handler();
  ~Handler();

  std::string addSslServerConnection(const std::string& address, const uint16_t port,
                                     const std::vector<uint8_t>& certData,
                                     const std::string& certPassword,
                                     const std::vector<uint8_t>& caCertData,
                                     const std::string& caCertPassword);
  std::string addMulticastConnection(const std::string& interface);
  std::string addConnection(const std::string& address, const uint16_t port);
  bool removeConnection(const std::string& id);

  Connection* connection(const std::string& id);
  std::function<void(const std::string&)> logCallback();
  std::function<void(const ReadData&)> readCallback();
  std::function<void(const std::string&, const State)> stateCallback();
  SSL_CTX* sslCtx();

  void setLogCallback(std::function<void(const std::string&)> logCallback);
  void setReadCallback(std::function<void(const ReadData&)> readCallback);
  void setStateCallback(std::function<void(const std::string&, const State)> stateCallback);

  bool broadcast(const std::vector<uint8_t>& data);
  bool send(const std::string& id, const std::vector<uint8_t>& data);

  template <typename... Args>
  void log(const char* fmt, Args... args) {
    char buffer[256];
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-security"
    snprintf(buffer, sizeof(buffer), fmt, args...);
#pragma GCC diagnostic pop
    if (_logCallback) {
      _logCallback(std::string(buffer));
    } else {
      _defaultLogCallback(std::string(buffer));
    }
  }

 private:
  void _defaultLogCallback(const std::string& message);

  SSL_CTX* _sslCtx = nullptr;
  std::map<std::string, std::shared_ptr<Connection>> _connections;
  std::function<void(const ReadData&)> _readCallback = nullptr;
  std::function<void(const std::string&, const State)> _stateCallback = nullptr;
  std::function<void(const std::string&)> _logCallback =
      std::bind(&Handler::_defaultLogCallback, this, std::placeholders::_1);
};
};  // namespace takclient
