#include "sslServerConnection.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <memory.h>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/pkcs12.h>
#include <openssl/ssl.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>

#include "handler.h"
#include "openssl/err.h"
#include "openssl/pkcs12.h"
#include "openssl/ssl.h"

namespace taktok {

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

    // if (!_waitForSocket(500, false, true)) {
    //     log("Couldn't open socket");
    // }

    int result;
    // int iteration = 0;
    // do {
    // iteration++;
    // log("SSL handshake iteration %d", iteration);

    // int err = 0;
    // socklen_t len = sizeof(err);
    // int rc = getsockopt(_socketFd, SOL_SOCKET, SO_ERROR, &err, &len);
    // // log("getsockopt: rc=%i err=%i", rc, err);
    // if (rc != 0 || err != 0) {
    //     log("Socket error: rc=%i err=%i (%s)", rc, err, std::strerror(err));
    //     return false;
    // }

    ERR_clear_error();
    // log("Calling SSL_connect...");
    result = SSL_connect(_ssl);
    // log("SSL_connect returned: %i", result);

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
            log("SSL system error %u: %s", errno, std::strerror(errno));
            return false;
        } else {
            unsigned long sslErr = ERR_get_error();
            log("SSL error type %i, OpenSSL error: %lu", error, sslErr);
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
        _setLoopTime(10);
    }

    return true;
}

bool SslServerConnection::_connected() {
    _read();
    _write();
}

bool SslServerConnection::_disconnected() {
    if (_read()) {
        _setState(CONNECTED);
    }
}

bool SslServerConnection::_write() {
    const std::string test =
        "<?xml version=\"1.0\"?><event version=\"2.0\" uid=\"stuart_test\" type=\"a-f-A-M-H-Q\" "
        "how=\"m-g\" "
        "time=\"2026-04-03T19:21:01.414Z\" start=\"2026-04-03T19:21:01.414Z\" "
        "stale=\"2027-04-03T20:22:01.414Z\"><point lat=\"39.208773\" lon=\"-94.630987\" "
        "hae=\"323.991576\" ce=\"0\" le=\"0\" /><detail><contact callsign=\"stuart_test\" "
        "/></detail></event>";
    ERR_clear_error();
    int n = SSL_write(_ssl, test.c_str(), test.size());
    log("write: %i", n);
    if (n <= 0) {
        int error = SSL_get_error(_ssl, n);
        if (error == SSL_ERROR_WANT_WRITE) {
            _waitForSocket(500, false, true);
        } else if (error == SSL_ERROR_WANT_READ) {
            _waitForSocket(500, true, false);
        } else {
            log("SSL read error: %i", error);
            return false;
        }
    }
    return true;
}

bool SslServerConnection::_read() {
    ERR_clear_error();
    int n = SSL_read(_ssl, buffer, bufferSize);
    if (n > 0) {
        log("%s", buffer);
    } else if (n < 0) {
        int error = SSL_get_error(_ssl, n);
        if (error == SSL_ERROR_WANT_WRITE) {
            _waitForSocket(500, false, true);
        } else if (error == SSL_ERROR_WANT_READ) {
            _waitForSocket(500, true, false);
        } else {
            log("SSL read error: %i", error);
            return false;
        }
    } else {
        _setState(DISCONNECTED);
        return false;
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
            // log("added trust store cert");
        }
    }

    log("Successfully read in trust store");
    return true;
}

}  // namespace taktok