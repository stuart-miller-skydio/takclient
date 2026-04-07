#include "util.h"

#include <libxml/parser.h>

#include <chrono>
#include <iomanip>
#include <sstream>
#include <string>

#include "takmessage.pb.h"

namespace takclient {
namespace util {

std::string printTime(std::chrono::system_clock::time_point time) {
    const std::time_t t = std::chrono::system_clock::to_time_t(time);
    struct std::tm tm = {};
    gmtime_r(&t, &tm);
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()) % 1000;
    std::ostringstream ss;
    ss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S") << '.' << std::setfill('0') << std::setw(3)
       << ms.count() << 'Z';
    return ss.str();
}

}  // namespace util
}  // namespace takclient