#pragma once

#include <chrono>
#include <string>

namespace takclient {
namespace util {

std::string printTime(std::chrono::system_clock::time_point time);

std::chrono::system_clock::time_point parseTime(const uint64_t& time);

std::chrono::system_clock::time_point parseTime(const std::string& timeStr);

}  // namespace util
}  // namespace takclient
