#include "telemetry/server.hpp"

#include <arpa/inet.h>
#include <charconv>
#include <cstdlib>
#include <set>
#include <stdexcept>

namespace telemetry {
namespace {
int setting(const char* key, int fallback, int minimum, int maximum) {
    const char* raw = std::getenv(key);
    if (!raw) return fallback;
    const std::string value(raw);
    const char* end = value.data() + value.size();
    int result = 0;
    auto parsed = std::from_chars(value.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result < minimum || result > maximum)
        throw std::invalid_argument(key);
    return result;
}

std::string address(const char* key) {
    const char* raw = std::getenv(key);
    if (!raw) return "127.0.0.1";
    in_addr addr{};
    if (inet_pton(AF_INET, raw, &addr) != 1) throw std::invalid_argument(key);
    return raw;
}
}  // namespace

Config configuration() {
    Config config{
        address("SOURCE_BIND"), address("DISPLAY_BIND"),
        {Display::pfd, "PFD", setting("PFD_IN_PORT", 12355, 1, 65535),
         setting("PFD_OUT_PORT", 12345, 1, 65535), setting("PFD_HZ", 120, 1, 500)},
        {Display::mfd, "MFD", setting("MFD_IN_PORT", 12356, 1, 65535),
         setting("MFD_OUT_PORT", 12346, 1, 65535), setting("MFD_HZ", 50, 1, 500)},
        setting("MAX_AGE_MS", 5000, 1, 5000), setting("SOURCE_IDLE_MS", 10000, 100, 600000),
        setting("WRITE_TIMEOUT_MS", 500, 10, 10000), setting("MAX_CLIENTS", 16, 1, 128)
    };
    const std::set<int> ports{config.pfd.input, config.pfd.output, config.mfd.input, config.mfd.output};
    if (ports.size() != 4) throw std::invalid_argument("four distinct ports required");
    return config;
}
}  // namespace telemetry
