
#include "handler.h"

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <unistd.h>

#include <string>
#include <string_view>
#include <vector>

#include "connection.h"
#include "sslServerConnection.h"

namespace takclient {

Handler::Handler() {
    log("Initializing");
    ERR_clear_error();
    _sslCtx = SSL_CTX_new(SSLv23_client_method());
    if (_sslCtx) {
        SSL_CTX_set_verify(_sslCtx, SSL_VERIFY_NONE, NULL);
        log("Created SSL context");
    } else {
        log("Error creating SSL context: %lu", ERR_get_error());
    }
}

Handler::~Handler() {}

SSL_CTX* Handler::sslCtx() {
    return _sslCtx;
}

bool Handler::addSslServerConnection(const std::string& address, const uint16_t port,
                                     const std::vector<uint8_t>& certData,
                                     const std::string& certPassword,
                                     const std::vector<uint8_t>& caCertData,
                                     const std::string& caCertPassword) {
    std::shared_ptr<SslServerConnection> connection = std::make_shared<SslServerConnection>(
        this, address, port, certData, certPassword, caCertData, caCertPassword);
    _connections[connection->id()] = connection;
    return true;
}

bool Handler::broadcast(const std::vector<uint8_t>& data) {
    bool success = !_connections.empty();
    for (const auto& connection : _connections) {
        success &= connection.second->send(data);
    }
    return success;
}

bool Handler::send(const std::string& connectionId, const std::vector<uint8_t>& data) {
    auto connection = _connections.find(connectionId);
    if (connection != _connections.end()) {
        return connection->second->send(data);
    } else {
        return false;
    }
}

}  // namespace takclient