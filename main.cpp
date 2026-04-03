#include <openssl/ssl.h>

#include <fstream>
#include <iostream>
#include <vector>

#include "handler.h"

std::vector<uint8_t> readFile(const std::string& filepath) {
    std::ifstream file(filepath, std::ios::binary);
    std::vector<uint8_t> data;
    if (file.is_open()) {
        file.seekg(0, std::ios::end);
        std::streamsize size = file.tellg();
        file.seekg(0, std::ios::beg);
        data.resize(size);
        file.read(reinterpret_cast<char*>(data.data()), size);
        file.close();
    } else {
        std::cerr << "Couldn't open file: " << filepath << std::endl;
    }
    return data;
}

int main() {
    OPENSSL_init_ssl(0, nullptr);
    SSL_load_error_strings();

    taktok::Handler handler;
    std::string path = "/home/stuart.miller/Data/ATAK/stuart_device@skydio.takserver.tls2.sitx.io/";
    std::vector<uint8_t> cert = readFile(path + "stuart_device@skydio.takserver.tls2.sitx.io.p12");
    std::vector<uint8_t> caCert =
        readFile(path + "truststore-sitx-tls-2023-CA.pareteamconnect.com.p12");
    handler.addSslServerConnection("skydio.takserver.tls2.sitx.io", 8088, cert, "partcpartc",
                                   caCert, "partcpartc");

    while (true);
}