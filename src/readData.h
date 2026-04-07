#pragma once

#include <libxml/parser.h>

#include <optional>
#include <vector>

#include "cotevent.pb.h"

namespace takclient {

typedef struct {
    std::optional<std::vector<xmlChar>> xmlData;
    std::optional<atakmap::commoncommo::protobuf::v1::CotEvent> cotData;
} ReadData;

}  // namespace takclient