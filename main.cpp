#include <chrono>
#include <ctime>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <net/if.h>
#include <set>
#include <sstream>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

#include <ifaddrs.h>
#include <libxml/parser.h>
#include <openssl/ssl.h>

#include "connectionState.h"
#include "contact.pb.h"
#include "cotevent.pb.h"
#include "detail.pb.h"
#include "handler.h"
#include "readData.h"
#include "takmessage.pb.h"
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

std::vector<uint8_t> buildSampleMessageCot() {
  atakmap::commoncommo::protobuf::v1::TakMessage message;
  atakmap::commoncommo::protobuf::v1::TakControl* control = message.mutable_takcontrol();
  atakmap::commoncommo::protobuf::v1::CotEvent* event = message.mutable_cotevent();

  control->set_contactuid("test_uid_1234");
  control->set_minprotoversion(1);
  control->set_maxprotoversion(1);

  auto now = std::chrono::system_clock::now();
  uint64_t timeMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
  uint64_t staleMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                         (now + std::chrono::seconds(60)).time_since_epoch())
                         .count();

  event->set_type("a-n-G");
  event->set_uid("test_uid_1234");
  event->set_how("h-e");
  event->set_sendtime(timeMs);
  event->set_starttime(timeMs);
  event->set_staletime(staleMs);

  event->set_lat(39.208773);
  event->set_lon(-94.630987);
  event->set_hae(50);
  event->set_ce(0);
  event->set_le(0);

  auto* detail = event->mutable_detail();
  auto* contact = detail->mutable_contact();
  contact->set_callsign("stuart_test_3");

  static const std::vector<uint8_t> takProtoHeader = {0xbf, 0x01, 0xbf};
  std::vector<uint8_t> data(message.ByteSizeLong() + takProtoHeader.size());
  message.SerializeToArray(data.data() + takProtoHeader.size(), message.ByteSizeLong());
  std::copy(takProtoHeader.begin(), takProtoHeader.end(), data.begin());

  return data;
}

std::vector<uint8_t> buildSampleMessageXml() {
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
  // Init
  OPENSSL_init_ssl(0, nullptr);
  SSL_load_error_strings();

  // Set up handler
  takclient::Handler handler;
  handler.setReadCallback([&handler](const takclient::ReadData& data) {
    if (data.xmlData) {
      handler.log("XML: %s", std::string(data.xmlData->begin(), data.xmlData->end()).c_str());
    } else if (data.protoData) {
      atakmap::commoncommo::protobuf::v1::CotEvent event = data.protoData.value();
      handler.log("CoT: %s", event.uid().c_str());
      if (event.has_detail()) {
        atakmap::commoncommo::protobuf::v1::Detail detail = event.detail();
        if (!detail.xmldetail().empty()) {
          // Yes, TAK actually does this by encoding a fragment of XML as a protobuf string
          std::string xmlDetail = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><detail>" +
                                  detail.xmldetail() + "</detail>";
          handler.log("details %s", xmlDetail.c_str());
          xmlDocPtr xml = xmlParseDoc(BAD_CAST xmlDetail.data());
          if (xml) {
            xmlNodePtr root = xmlDocGetRootElement(xml);
            if (root) {
              xmlNodePtr node = root->children;
              while (node) {
                if (node->type == XML_ELEMENT_NODE) {
                  if (xmlStrEqual(node->name, BAD_CAST "creator")) {
                    xmlChar* creatorUidProp = xmlGetProp(node, BAD_CAST "uid");
                    handler.log("creator uid: %s", reinterpret_cast<const char*>(creatorUidProp));
                    xmlFree(creatorUidProp);
                    xmlChar* creatorProp = xmlGetProp(node, BAD_CAST "callsign");
                    handler.log("creator: %s", reinterpret_cast<const char*>(creatorProp));
                    xmlFree(creatorProp);
                  }
                }
                node = node->next;
              }
            }
            xmlFreeDoc(xml);
          }
        }
      }
    }
  });
  handler.setLogCallback([](const std::string& message) { std::cout << message << std::endl; });
  handler.setStateCallback([&handler](const std::string& id, const takclient::State state) {
    (void)id;
    (void)state;
  });

  // Add TAK server
  std::string path = "/home/stuart.miller/Data/ATAK/stuart_device@skydio.takserver.tls2.sitx.io/";
  std::vector<uint8_t> cert = readFile(path + "stuart_device@skydio.takserver.tls2.sitx.io.p12");
  std::vector<uint8_t> caCert =
      readFile(path + "truststore-sitx-tls-2023-CA.pareteamconnect.com.p12");
  std::string connection = handler.addSslServerConnection("skydio.takserver.tls2.sitx.io", 8088,
                                                          cert, "partcpartc", caCert, "partcpartc");

  // Add multicast
  std::set<std::string> ifaces;
  struct ifaddrs* ifaddr = nullptr;
  if (getifaddrs(&ifaddr) >= 0) {
    for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
      if (ifa->ifa_name && !(ifa->ifa_flags & IFF_LOOPBACK)) {
        ifaces.insert(std::string(ifa->ifa_name));
      }
    }
    freeifaddrs(ifaddr);
  }
  for (const std::string& iface : ifaces) {
    // if (iface.compare(0, 3, "wlp") == 0) {
    handler.log("Adding multicast interface %s", iface.c_str());
    std::string connection = handler.addMulticastConnection(iface);
    // }
  }

  // Run
  int i = 0;
  while (true) {
    usleep(1000 * 1000);
    handler.broadcast(buildSampleMessageXml());
    i++;
    if (i > 5) {
      handler.removeConnection(connection);
      break;
    }
  }
}
