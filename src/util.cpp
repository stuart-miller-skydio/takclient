#include "util.h"

#include <chrono>
#include <iomanip>
#include <sstream>
#include <string>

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

std::chrono::system_clock::time_point parseTime(const uint64_t& time) {
  return std::chrono::system_clock::time_point(std::chrono::milliseconds(time));
}

std::chrono::system_clock::time_point parseTime(const std::string& timeStr) {
  std::istringstream ss(timeStr);
  struct std::tm tm = {};
  ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
  auto time = std::chrono::system_clock::from_time_t(std::mktime(&tm));
  if (ss.peek() == '.') {
    int milliseconds = 0;
    ss >> milliseconds;
    time += std::chrono::milliseconds(milliseconds);
  }
  return time;
}

}  // namespace util
}  // namespace takclient
