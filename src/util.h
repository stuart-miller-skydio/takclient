#pragma once

#include <chrono>
#include <string>

namespace takclient {
namespace util {

std::string printTime(std::chrono::system_clock::time_point time);

}  // namespace util
}  // namespace takclient