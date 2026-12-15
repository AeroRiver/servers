#pragma once

#include "telemetry/contract.hpp"
#include <csignal>

namespace telemetry {
struct ChannelConfig {
    Display display;
    std::string name;
    int input, output, hz;
};
struct Config {
    std::string source_bind, display_bind;
    ChannelConfig pfd, mfd;
    Millis max_age, idle, write_timeout;
    int clients;
};

Config configuration();
void serve(const Config& config, const volatile std::sig_atomic_t& stop);
}  // namespace telemetry
