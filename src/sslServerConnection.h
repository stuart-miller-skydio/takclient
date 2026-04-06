#pragma once

#include <string>
#include <vector>

#include "connection.h"
#include "handler.h"

// Forward declarations
struct evp_pkey_st;
typedef struct evp_pkey_st EVP_PKEY;
struct x509_st;
typedef struct x509_st X509;
struct stack_st_X509;
struct ssl_st;
typedef struct ssl_st SSL;
struct x509_store_st;
typedef struct x509_store_st X509_STORE;
struct x509_store_ctx_st;
typedef struct x509_store_ctx_st X509_STORE_CTX;

namespace takclient {

class SslServerConnection : public Connection {
  public:
    SslServerConnection(Handler* handler, const std::string& address, const uint16_t port,
                        const std::vector<uint8_t>& certData, const std::string& certPassword,
                        const std::vector<uint8_t>& caCertData, const std::string& caCertPassword);
    ~SslServerConnection();

  protected:
    bool _validate() override;
    bool _connect() override;
    bool _connected() override;
    bool _disconnected() override;

    bool _write(const std::vector<uint8_t>& data) override;
    bool _read() override;

  private:
    bool _parseCert(const std::vector<uint8_t>& data, const std::string& password);
    bool _parseTrustStore(const std::vector<uint8_t>& data, const std::string& password);
    bool _sendPing();

    SSL* _ssl = nullptr;
    EVP_PKEY* _key = nullptr;
    X509* _cert = nullptr;

    static constexpr int bufferSize = 10000;
    uint8_t buffer[bufferSize];

    bool _running = false;
    std::chrono::system_clock::time_point _lastRx;
    bool _pingSent = false;

    std::vector<uint8_t> _certData;
    const std::string _certPassword;
    std::vector<uint8_t> _caCertData;
    const std::string _caCertPassword;

    // Cert checker
    static X509_STORE* _store;
    static X509_STORE_CTX* _storeCtx;
};

}  // namespace takclient