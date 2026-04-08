#pragma once

#include <string>

#include "connection.h"
#include "handler.h"

namespace takclient {

class MulticastConnection : public Connection {
 public:
  MulticastConnection(Handler* handler);
  ~MulticastConnection() override;

  bool connect(const std::string& interface, const std::string& address = "239.2.3.1",
               const uint16_t port = 6969);
  bool disconnect() override;

 protected:
  bool _connect() override;
  bool _read() override;
  bool _write(const std::vector<uint8_t>& data) override;

 private:
  std::string _interface;
};

}  // namespace takclient
