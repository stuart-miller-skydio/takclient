#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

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

    bool addSslServerConnection(const std::string& address, const uint16_t port,
                                const std::vector<uint8_t>& certData,
                                const std::string& certPassword,
                                const std::vector<uint8_t>& caCertData,
                                const std::string& caCertPassword);

    bool broadcast(const std::vector<uint8_t>& data);
    bool send(const std::string& connection, const std::vector<uint8_t>& data);

    template <typename... Args>
    void log(const char* fmt, Args... args) {
        char buffer[4096];
        snprintf(buffer, sizeof(buffer), fmt, args...);
        std::printf("[takclient] %s\n", buffer);
    }

    SSL_CTX* sslCtx();

  private:
    SSL_CTX* _sslCtx = nullptr;
    std::map<std::string, std::shared_ptr<Connection>> _connections;
};
};  // namespace takclient