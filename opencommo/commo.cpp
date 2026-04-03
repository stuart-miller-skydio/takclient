
#include "commo.h"

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <unistd.h>

#include <string>
#include <string_view>
#include <vector>

#include "connection.h"
#include "sslServerConnection.h"

namespace opencommo {

Commo::Commo() {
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

Commo::~Commo() {}

SSL_CTX* Commo::sslCtx() {
    return _sslCtx;
}

bool Commo::addSslServerConnection(const std::string& address, const uint16_t port,
                                   const std::vector<uint8_t>& certData,
                                   const std::string& certPassword,
                                   const std::vector<uint8_t>& caCertData,
                                   const std::string& caCertPassword) {
    std::shared_ptr<SslServerConnection> connection = std::make_shared<SslServerConnection>(this);
    if (connection->connect(address, port, certData, certPassword, caCertData, caCertPassword)) {
        _connections[connection->id()] = connection;
    }

    std::vector<uint8_t> data;
    connection->read(data);
    // while (true) {
    //     usleep(500 * 1000);
    //     std::vector<uint8_t> data;
    //     if (connection->read(data)) {
    //         // data.push_back('\0');
    //         // log("%i", data.size());
    //         // char* ptr = ;
    //         log("%s", reinterpret_cast<char*>(data.data()));
    //         // std::string_view sv(reinterpret_cast<const char*>(data.data()), data.size());
    //         // log("%s", std::string(sv));
    //     }
    // }

    return true;
}

}  // namespace opencommo