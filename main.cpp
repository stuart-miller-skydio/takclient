#include <libxml/parser.h>
#include <openssl/ssl.h>
#include <unistd.h>

#include <chrono>
#include <ctime>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

#include "connectionState.h"
#include "handler.h"
#include "util.h"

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

std::vector<uint8_t> buildSampleMessage() {
    xmlDocPtr xml = xmlNewDoc(BAD_CAST "1.0");

    xmlNodePtr root = xmlNewNode(nullptr, BAD_CAST "event");
    xmlDocSetRootElement(xml, root);
    xmlSetProp(root, BAD_CAST "version", BAD_CAST "2.0");
    xmlSetProp(root, BAD_CAST "uid", BAD_CAST "test_uid_1234");
    xmlSetProp(root, BAD_CAST "how", BAD_CAST "h-e");
    auto now = std::chrono::system_clock::now();
    std::string time = takclient::util::printTime(now);
    std::string stale = takclient::util::printTime(now + std::chrono::seconds(60));
    xmlSetProp(root, BAD_CAST "time", BAD_CAST time.c_str());
    xmlSetProp(root, BAD_CAST "start", BAD_CAST time.c_str());
    xmlSetProp(root, BAD_CAST "stale", BAD_CAST stale.c_str());

    xmlSetProp(root, BAD_CAST "type", BAD_CAST "a-n-G");

    xmlNodePtr point = xmlNewChild(root, nullptr, BAD_CAST "point", nullptr);
    xmlSetProp(point, BAD_CAST "lat", BAD_CAST std::to_string(39.208773).c_str());
    xmlSetProp(point, BAD_CAST "lon", BAD_CAST std::to_string(-94.630987).c_str());
    xmlSetProp(point, BAD_CAST "hae", BAD_CAST std::to_string(50).c_str());
    xmlSetProp(point, BAD_CAST "ce", BAD_CAST "0");
    xmlSetProp(point, BAD_CAST "le", BAD_CAST "0");

    xmlNodePtr detail = xmlNewChild(root, nullptr, BAD_CAST "detail", nullptr);

    xmlNodePtr contact = xmlNewChild(detail, nullptr, BAD_CAST "contact", nullptr);
    xmlSetProp(contact, BAD_CAST "callsign", BAD_CAST "stuart_test_3");

    xmlNodePtr source = xmlNewChild(detail, nullptr, BAD_CAST "source", nullptr);
    xmlSetProp(source, BAD_CAST "app", BAD_CAST "stuarts_test_program");

    xmlChar* buffer = nullptr;
    int size = 0;
    xmlDocDumpMemory(xml, &buffer, &size);
    std::vector<uint8_t> data(buffer, buffer + size);
    xmlFree(buffer);
    xmlFreeDoc(xml);
    return data;
}

int main() {
    OPENSSL_init_ssl(0, nullptr);
    SSL_load_error_strings();

    takclient::Handler handler;
    handler.setReadCallback([&handler](const std::vector<uint8_t>& data) {
        handler.log("%s", std::string(data.begin(), data.end()).c_str());
    });
    handler.setLogCallback([](const std::string& message) { std::cout << message << std::endl; });
    handler.setStateCallback([&handler](const std::string& id, const takclient::State state) {});

    std::string path = "/home/stuart.miller/Data/ATAK/stuart_device@skydio.takserver.tls2.sitx.io/";
    std::vector<uint8_t> cert = readFile(path + "stuart_device@skydio.takserver.tls2.sitx.io.p12");
    std::vector<uint8_t> caCert =
        readFile(path + "truststore-sitx-tls-2023-CA.pareteamconnect.com.p12");
    std::string connection = handler.addSslServerConnection(
        "skydio.takserver.tls2.sitx.io", 8088, cert, "partcpartc", caCert, "partcpartc");

    int i = 0;
    while (true) {
        usleep(1000 * 1000);
        handler.broadcast(buildSampleMessage());
        i++;
        // if (i > 5) {
        //     handler.removeConnection(connection);
        //     break;
        // }
    }
}