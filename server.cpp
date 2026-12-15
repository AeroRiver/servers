#include "telemetry/server.hpp"

#include <exception>
#include <iostream>

namespace {
volatile std::sig_atomic_t stopping = 0;

void request_stop(int) { stopping = 1; }
}  // namespace

int main() {
    std::signal(SIGINT, request_stop);
    std::signal(SIGTERM, request_stop);
    try {
        telemetry::serve(telemetry::configuration(), stopping);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Relay startup or service error: " << error.what() << '\n';
        return 1;
    }
}
