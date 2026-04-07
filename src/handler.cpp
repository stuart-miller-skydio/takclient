
#include "handler.h"

#include <openssl/err.h>
#include <openssl/ssl.h>

#include <iostream>
#include <string>
#include <vector>

#include "connection.h"
#include "multicastConnection.h"
#include "readData.h"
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

Connection* Handler::connection(const std::string& id) {
    auto connection = _connections.find(id);
    if (connection != _connections.end()) {
        return connection->second.get();
    } else {
        return nullptr;
    }
}

std::function<void(const std::string&)> Handler::logCallback() {
    return _logCallback;
}

std::function<void(const ReadData&)> Handler::readCallback() {
    return _readCallback;
}

std::function<void(const std::string&, const State)> Handler::stateCallback() {
    return _stateCallback;
}

SSL_CTX* Handler::sslCtx() {
    return _sslCtx;
}

void Handler::setLogCallback(std::function<void(const std::string&)> logCallback) {
    _logCallback = logCallback;
}

void Handler::setReadCallback(std::function<void(const ReadData&)> readCallback) {
    _readCallback = readCallback;
}

void Handler::setStateCallback(
    std::function<void(const std::string& id, const State state)> stateCallback) {
    _stateCallback = stateCallback;
}

std::string Handler::addSslServerConnection(const std::string& address, const uint16_t port,
                                            const std::vector<uint8_t>& certData,
                                            const std::string& certPassword,
                                            const std::vector<uint8_t>& caCertData,
                                            const std::string& caCertPassword) {
    auto connection = std::make_shared<SslServerConnection>(this);
    std::dynamic_pointer_cast<SslServerConnection>(connection)
        ->connect(address, port, certData, certPassword, caCertData, caCertPassword);
    _connections[connection->id()] = connection;
    return connection->id();
}

std::string Handler::addMulticastConnection(const std::string& interface) {
    auto connection = std::make_shared<MulticastConnection>(this);
    std::dynamic_pointer_cast<MulticastConnection>(connection)->connect(interface);
    _connections[connection->id()] = connection;
    return connection->id();
}

std::string Handler::addConnection(const std::string& address, const uint16_t port) {
    auto connection = std::make_shared<Connection>(this);
    std::dynamic_pointer_cast<Connection>(connection)->connect(address, port);
    _connections[connection->id()] = connection;
    return connection->id();
}

bool Handler::removeConnection(const std::string& id) {
    auto connection = Handler::connection(id);
    if (connection) {
        connection->disconnect();
        connection->waitForThreadExit();
        _connections.erase(id);
        return true;
    } else {
        return false;
    }
}

bool Handler::broadcast(const std::vector<uint8_t>& data) {
    bool success = !_connections.empty();
    for (const auto& connection : _connections) {
        success &= connection.second->send(data);
    }
    return success;
}

bool Handler::send(const std::string& id, const std::vector<uint8_t>& data) {
    auto connection = Handler::connection(id);
    if (connection) {
        return connection->send(data);
    } else {
        return false;
    }
}

void Handler::_defaultLogCallback(const std::string& message) {
    std::cout << message << std::endl;
}

}  // namespace takclient