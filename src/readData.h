#pragma once

#include <optional>
#include <vector>

#include <libxml/parser.h>

#include "cotevent.pb.h"

namespace takclient {

typedef struct {
  std::optional<std::vector<xmlChar>> xmlData;
  std::optional<atakmap::commoncommo::protobuf::v1::CotEvent> protoData;
} ReadData;

}  // namespace takclient
