#include "sslServerConnection.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <libxml/parser.h>
#include <memory.h>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/pkcs12.h>
#include <openssl/ssl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "handler.h"
#include "util.h"

namespace takclient {

X509_STORE* SslServerConnection::_store = nullptr;
X509_STORE_CTX* SslServerConnection::_storeCtx = nullptr;

SslServerConnection::SslServerConnection(Handler* handler, const std::string& address,
                                         const uint16_t port, const std::vector<uint8_t>& certData,
                                         const std::string& certPassword,
                                         const std::vector<uint8_t>& caCertData,
                                         const std::string& caCertPassword)
    : Connection(handler, address, port),
      _certData(certData),
      _certPassword(certPassword),
      _caCertData(caCertData),
      _caCertPassword(caCertPassword) {
    if (!_store) {
        _store = X509_STORE_new();
        if (!_store) {
            log("Unable to create certificate store");
        }
    }
    if (!_storeCtx) {
        _storeCtx = X509_STORE_CTX_new();
        if (!_storeCtx && _store) {
            X509_STORE_free(_store);
            log("unable to create certificate verification context");
        }
    }
}

SslServerConnection::~SslServerConnection() {}

bool SslServerConnection::_validate() {
    // Parse cert
    if (!_parseCert(_certData, _certPassword)) {
        return false;
    }

    // Parse trust store
    EVP_PKEY* caKey = nullptr;
    STACK_OF(X509)* caCerts = nullptr;
    if (!_parseTrustStore(_caCertData, _caCertPassword)) {
        return false;
    }
    SSL_CTX_set_cert_store(_handler->sslCtx(), _store);

    // Validate base
    return Connection::_validate();
}

bool SslServerConnection::_connect() {
    if (!_handler->sslCtx()) {
        log("SSL not initialized");
        return false;
    }

    // Set up SSL
    if (!_ssl) {
        // Do base connection
        if (!Connection::_connect()) {
            return false;
        }
        _ssl = SSL_new(_handler->sslCtx());
        if (SSL_use_certificate(_ssl, _cert) != 1) {
            log("Failed to load cert into SSL");
            return false;
        }
        if (SSL_use_PrivateKey(_ssl, _key) != 1) {
            log("Failed to load private key into SSL");
            return false;
        }
        if (SSL_set_fd(_ssl, _socketFd) != 1) {
            log("associating fd with ssl context failed");
            return false;
        }
    }

    ERR_clear_error();
    int result = SSL_connect(_ssl);

    if (result == SSL_CLIENT_HELLO_ERROR) {
        log("SSL handshake error");
        return false;
    } else if (result == SSL_CLIENT_HELLO_RETRY) {
        int error = SSL_get_error(_ssl, result);
        if (error == SSL_ERROR_WANT_WRITE) {
            _waitForSocket(500, false, true);
        } else if (error == SSL_ERROR_WANT_READ) {
            _waitForSocket(500, true, false);
        } else if (error == SSL_ERROR_SYSCALL) {
            log("SSL connect system error %u: %s", errno, std::strerror(errno));
            return false;
        } else {
            unsigned long sslErr = ERR_get_error();
            log("SSL connect error type %i, OpenSSL error: %lu", error, sslErr);
            if (sslErr != 0) {
                log("Error string: %s", ERR_error_string(sslErr, nullptr));
            }
            return false;
        }
    } else if (result == SSL_CLIENT_HELLO_SUCCESS) {
        log("SSL handshake successful!");
        X509* cert = SSL_get_peer_certificate(_ssl);
        if (!cert) {
            log("server did not provide a certificate");
            return false;
        }
        X509_STORE_CTX_init(_storeCtx, _store, cert, NULL);
        if (X509_verify_cert(_storeCtx) <= 0) {
            int error = X509_STORE_CTX_get_error(_storeCtx);
            log("SSL cert store error: %u", error);
            return false;
        } else {
            log("SSL cert verified");
        }
        X509_STORE_CTX_cleanup(_storeCtx);
        _setState(CONNECTED);
        _lastRx = std::chrono::system_clock::now();
        _setLoopTime(10);
    }

    return true;
}

bool SslServerConnection::_connected() {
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
    // Check connection
    auto now = std::chrono::system_clock::now();
    if (success && ((now - _lastRx) > std::chrono::milliseconds(15000))) {
        if (!_pingSent) {
            log("No traffic from server in a while, sending ping");
            success &= _sendPing();
        } else if (((now - _lastRx) > std::chrono::milliseconds(20000))) {
            success = false;
        }
    }

    if (!success) {
        _setState(DISCONNECTED);
    }
}

bool SslServerConnection::_disconnected() {
    _setLoopTime(1000);
    if (_ssl) {
        int ret = SSL_shutdown(_ssl);
        if (ret == 0) {
            SSL_shutdown(_ssl);
        }
    }
    SSL_free(_ssl);
    _ssl = nullptr;
    Connection::_disconnected();
    if (_running) {
        _setState(CONNECTING);
    }
}

bool SslServerConnection::_write(const std::vector<uint8_t>& data) {
    if (!_waitForSocket(500, false, true)) {
        log("Socket not writable");
        return false;
    }
    ERR_clear_error();
    int n;
    try {
        n = SSL_write(_ssl, data.data(), data.size());
    } catch (std::exception& ex) {
        log("SSL write error (Error %u: %s)", errno, std::strerror(errno));
        return false;
    }
    log("Wrote %i bytes", n);
    if (n <= 0) {
        int error = SSL_get_error(_ssl, n);
        if (error == SSL_ERROR_WANT_WRITE) {
            _waitForSocket(500, false, true);
        } else if (error == SSL_ERROR_WANT_READ) {
            _waitForSocket(500, true, false);
        } else if (error == SSL_ERROR_SYSCALL) {
            log("SSL write system error %u: %s", errno, std::strerror(errno));
            return false;
        } else {
            unsigned long sslErr = ERR_get_error();
            log("SSL write error type %i, OpenSSL error: %lu", error, sslErr);
            if (sslErr != 0) {
                log("Error string: %s", ERR_error_string(sslErr, nullptr));
            }
            return false;
        }
    }
    return true;
}

bool SslServerConnection::_read() {
    ERR_clear_error();
    int n = SSL_read(_ssl, buffer, bufferSize);
    if (n > 0) {
        _lastRx = std::chrono::system_clock::now();
        _pingSent = false;
        _setState(CONNECTED);
        static const char* messageEnd = "</event>";
        auto it =
            std::search(buffer, buffer + bufferSize, messageEnd, messageEnd + sizeof(messageEnd));
        std::vector<uint8_t> data;
        if (it == buffer + bufferSize) {
            data = std::vector<uint8_t>(buffer, buffer + n / sizeof(buffer[0]));
        } else {
            data = std::vector<uint8_t>(buffer, it + sizeof(messageEnd));
        }
        auto readCallback = _handler->readCallback();
        if (readCallback) {
            if (!_readQueueMutex.try_lock_for(std::chrono::milliseconds(loopTime()))) {
                log("Couldn't acquire read mutex");
                return false;
            }
            readCallback(data);
            _readQueueMutex.unlock();
        }
    } else if (n <= 0) {
        int error = SSL_get_error(_ssl, n);
        if (error == SSL_ERROR_WANT_WRITE) {
            _waitForSocket(500, false, true);
        } else if (error == SSL_ERROR_WANT_READ) {
            _waitForSocket(500, true, false);
        } else if (error == SSL_ERROR_SYSCALL) {
            if (errno == 0) {
                log("SSL read system error: peer closed connection");
                return false;
            }
            log("SSL read system error %u: %s", errno, std::strerror(errno));
            return false;
        } else {
            unsigned long sslErr = ERR_get_error();
            log("SSL read error type %i, OpenSSL error: %lu", error, sslErr);
            if (sslErr != 0) {
                log("Error string: %s", ERR_error_string(sslErr, nullptr));
            }
            return false;
        }
    }
    return true;
}

bool SslServerConnection::_parseCert(const std::vector<uint8_t>& data,
                                     const std::string& password) {
    bool success = true;

    BIO* bio = BIO_new_mem_buf(data.data(), data.size());
    if (!bio) {
        log("Failed to create BIO");
        return false;
    }

    PKCS12* pkcs12 = d2i_PKCS12_bio(bio, nullptr);
    BIO_free(bio);
    if (!pkcs12) {
        log("Failed to parse PKCS12 data");
        return false;
    }

    int result = PKCS12_parse(pkcs12, password.c_str(), &_key, &_cert, nullptr);
    PKCS12_free(pkcs12);

    if (result != 1) {
        log("Failed to parse certificate: %lu", ERR_get_error());
        return false;
    }

    if (!_cert) {
        log("No certificate found in PKCS12");
        return false;
    }

    if (!_key) {
        log("No private key found in PKCS12");
        X509_free(_cert);
        return false;
    }

    log("Successfully read in certificate");
    return success;
}

bool SslServerConnection::_parseTrustStore(const std::vector<uint8_t>& data,
                                           const std::string& password) {
    BIO* bio = BIO_new_mem_buf(data.data(), data.size());
    if (!bio) {
        printf("Failed to create BIO for trust store\n");
        return false;
    }
    PKCS12* pkcs12 = d2i_PKCS12_bio(bio, NULL);
    BIO_free(bio);

    if (!pkcs12) {
        log("Failed to parse trust store PKCS12 data");
        return false;
    }

    EVP_PKEY* key = NULL;
    X509* cert = NULL;
    STACK_OF(X509)* certs = NULL;

    int result = PKCS12_parse(pkcs12, password.c_str(), &key, &cert, &certs);
    PKCS12_free(pkcs12);

    if (result != 1) {
        log("Failed to parse trust store: %lu", ERR_get_error());
        return false;
    }

    if (key) {
        EVP_PKEY_free(key);
    }
    if (cert) {
        X509_free(cert);
    }

    if (!certs || sk_X509_num(certs) == 0) {
        log("No certificates found in trust store");
        if (certs) {
            sk_X509_pop_free(certs, X509_free);
        }
        return false;
    }

    int numCerts = sk_X509_num(certs);
    for (int i = 0; i < numCerts; ++i) {
        X509* trustCert = sk_X509_value(certs, i);
        if (X509_STORE_add_cert(_store, trustCert) != 1) {
            log("Failed to add certificate to trust store");
            sk_X509_pop_free(certs, X509_free);
            return false;
        } else {
        }
    }

    log("Successfully read in trust store");
    return true;
}

bool SslServerConnection::_sendPing() {
    xmlDocPtr xml = xmlNewDoc(BAD_CAST "1.0");

    xmlNodePtr root = xmlNewNode(nullptr, BAD_CAST "event");
    xmlDocSetRootElement(xml, root);
    xmlSetProp(root, BAD_CAST "version", BAD_CAST "2.0");
    xmlSetProp(root, BAD_CAST "uid", BAD_CAST "takPing");
    xmlSetProp(root, BAD_CAST "how", BAD_CAST "h-e");
    auto now = std::chrono::system_clock::now();
    std::string time = util::printTime(now);
    std::string stale = util::printTime(now + std::chrono::seconds(60));
    xmlSetProp(root, BAD_CAST "time", BAD_CAST time.c_str());
    xmlSetProp(root, BAD_CAST "start", BAD_CAST time.c_str());
    xmlSetProp(root, BAD_CAST "stale", BAD_CAST stale.c_str());

    xmlSetProp(root, BAD_CAST "type", BAD_CAST "t-x-c-t");

    xmlChar* buffer = nullptr;
    int size = 0;
    xmlDocDumpMemory(xml, &buffer, &size);
    std::vector<uint8_t> data(buffer, buffer + size);
    xmlFree(buffer);
    xmlFreeDoc(xml);

    bool success = send(data);
    _pingSent = success;
    return success;
}

}  // namespace takclient