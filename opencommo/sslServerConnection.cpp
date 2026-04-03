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

#include "commo.h"
#include "openssl/err.h"
#include "openssl/pkcs12.h"
#include "openssl/ssl.h"

namespace opencommo {

X509_STORE* SslServerConnection::_store = nullptr;
X509_STORE_CTX* SslServerConnection::_storeCtx = nullptr;

SslServerConnection::SslServerConnection(Commo* commo) : Connection(commo) {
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

bool SslServerConnection::connect(const std::string& address, const uint16_t port,
                                  const std::vector<uint8_t>& certData,
                                  const std::string& certPassword,
                                  const std::vector<uint8_t>& caCertData,
                                  const std::string& caCertPassword) {
    if (!_commo->sslCtx()) {
        log("SSL not initialized");
        return false;
    }

    // Parse cert
    if (!_parseCert(certData, certPassword)) {
        return false;
    }

    // Parse trust store
    EVP_PKEY* caKey = nullptr;
    STACK_OF(X509)* caCerts = nullptr;
    if (!_parseTrustStore(caCertData, caCertPassword)) {
        return false;
    }
    SSL_CTX_set_cert_store(_commo->sslCtx(), _store);

    // Do base connection
    if (!Connection::connect(address, port)) {
        return false;
    }

    if (!_waitForSocket(500, false, true)) {
        log("Couldn't open socket");
    }

    // Set up SSL
    _ssl = SSL_new(_commo->sslCtx());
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

    int result;
    int iteration = 0;
    do {
        iteration++;
        log("SSL handshake iteration %d", iteration);

        int err = 0;
        socklen_t len = sizeof(err);
        int rc = getsockopt(_socketFd, SOL_SOCKET, SO_ERROR, &err, &len);
        log("getsockopt: rc=%i err=%i", rc, err);
        if (rc != 0 || err != 0) {
            log("Socket error: rc=%i err=%i (%s)", rc, err, std::strerror(err));
            return false;
        }

        ERR_clear_error();
        log("Calling SSL_connect...");
        result = SSL_connect(_ssl);
        log("SSL_connect returned: %i", result);

        if (result == SSL_CLIENT_HELLO_ERROR) {
            log("SSL handshake error (result == 0)");
            break;
        } else if (result == SSL_CLIENT_HELLO_RETRY) {
            int error = SSL_get_error(_ssl, result);
            log("SSL_get_error returned: %i", error);

            if (error == SSL_ERROR_WANT_WRITE) {
                log("SSL_ERROR_WANT_WRITE - waiting for socket to be writable");
                bool wait_result = _waitForSocket(500, false, true);
                log("waitForSocket returned: %s", wait_result ? "true" : "false");
            } else if (error == SSL_ERROR_WANT_READ) {
                log("SSL_ERROR_WANT_READ - waiting for socket to be readable");
                bool wait_result = _waitForSocket(500, true, false);
                log("waitForSocket returned: %s", wait_result ? "true" : "false");
            } else if (error == SSL_ERROR_SYSCALL) {
                log("SSL_ERROR_SYSCALL: errno=%u (%s)", errno, std::strerror(errno));
                unsigned long sslErr = ERR_get_error();
                if (sslErr != 0) {
                    log("OpenSSL error queue: %lu (%s)", sslErr, ERR_error_string(sslErr, nullptr));
                }
                break;
            } else {
                unsigned long sslErr = ERR_get_error();
                log("SSL error type %i, OpenSSL error: %lu", error, sslErr);
                if (sslErr != 0) {
                    log("Error string: %s", ERR_error_string(sslErr, nullptr));
                }
                break;
            }
        } else if (result == SSL_CLIENT_HELLO_SUCCESS) {
            log("SSL handshake successful!");
        }
    } while (result != 1);

    if (result == 1) {
        // Do we need this part?
        X509* cert = SSL_get_peer_certificate(_ssl);
        if (!cert) {
            log("server did not provide a certificate");
            return false;
        }
        X509_STORE_CTX_init(_storeCtx, _store, cert, NULL);
        if (X509_verify_cert(_storeCtx) <= 0) {
            int error = X509_STORE_CTX_get_error(_storeCtx);
            log("SSL cert store error: %u", error);
        } else {
            log("SSL cert verified");
        }
        X509_STORE_CTX_cleanup(_storeCtx);
    }

    return true;
}

bool SslServerConnection::write(const std::vector<uint8_t>& data) {
    ERR_clear_error();
    SSL* a;
    // int n = SSL_write(_commo->_sslCtx->ssl->ssl, data.data(), data.size());
    return false;
}

bool SslServerConnection::read(std::vector<uint8_t>& data) {
    while (true) {
        ERR_clear_error();
        int n = SSL_read(_ssl, buffer, bufferSize);
        if (n > 0) {
            log("ssl read %i", n);
            log("%s", buffer);
            // std::vector<uint8_t> temp;
            // temp.assign(buffer, buffer + (int)n);
            // data.insert(data.end(), temp.begin(), temp.end());
            // available -= n;
        } else if (n < 0) {
            int error = SSL_get_error(_ssl, n);
            if (error == SSL_ERROR_WANT_WRITE) {
                // log("SSL_ERROR_WANT_WRITE - waiting for socket to be writable");
                bool wait_result = _waitForSocket(500, false, true);
                // log("waitForSocket returned: %s", wait_result ? "true" : "false");

            } else if (error == SSL_ERROR_WANT_READ) {
                // log("SSL_ERROR_WANT_READ - waiting for socket to be readable");
                bool wait_result = _waitForSocket(500, true, false);
                // log("waitForSocket returned: %s", wait_result ? "true" : "false");
            } else {
                log("SSL read: %i", error);
            }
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

    log("Successfully read in cert");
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
            log("added trust store cert");
        }
    }

    log("Successfully read in trust store");
    return true;
}

}  // namespace opencommo