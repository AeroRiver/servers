#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace telemetry {
using Json = nlohmann::json;
using Millis = std::int64_t;
enum class Display { pfd, mfd };
inline constexpr std::size_t max_frame = 16384;

// Throws std::invalid_argument on invalid input, without echoing the payload.
Json decode(Display display, std::string_view line);
Millis acquisition(const Json& object);
}  // namespace telemetry
