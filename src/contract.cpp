#include "telemetry/contract.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <stdexcept>
#include <vector>

namespace telemetry {
namespace {
void require(bool condition) {
    if (!condition) throw std::invalid_argument("invalid telemetry");
}

const Json& field(const Json& object, const char* key) {
    static const Json absent = nullptr;
    auto it = object.find(key);
    return it == object.end() ? absent : *it;
}

double number(const Json& value) {
    require(value.is_number());
    double result = value.get<double>();
    require(std::isfinite(result));
    return result;
}

int integer(const Json& value) {
    const double n = number(value);
    require(n >= std::numeric_limits<std::int32_t>::min() &&
            n <= std::numeric_limits<std::int32_t>::max() && std::trunc(n) == n);
    return static_cast<int>(n);
}

Millis timestamp(const Json& value) {
    require(value.is_number_integer());
    if (value.is_number_unsigned()) {
        require(value.get<std::uint64_t>() <= std::uint64_t(std::numeric_limits<Millis>::max()));
    }
    Millis t = value.get<Millis>();
    require(t > 0);
    return t;
}

bool equals_ascii(const Json& value, const std::string& expected) {
    if (!value.is_string()) return false;
    const auto& s = value.get_ref<const std::string&>();
    if (s.size() != expected.size()) return false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (c != expected[i]) return false;
    }
    return true;
}

void measurement(const Json& value) {
    const double v = number(value);
    require(std::abs(v) <= std::numeric_limits<float>::max());
    require(v == 0 || static_cast<float>(v) != 0);
}

void pfd(const Json& obj) {
    for (auto name : {"Pitch", "Roll", "Height", "Heading", "Attack_angle", "Airspeed"})
        measurement(field(obj, name));
    measurement(field(obj, obj.contains("Height_left") ? "Height_left" : "HeightLeft"));
    measurement(field(obj, obj.contains("Height_right") ? "Height_right" : "HeightRight"));
    integer(field(obj, "Error_code"));
    for (auto name : {"Speed", "wp1_distance", "wp2_distance"}) {
        if (!field(obj, name).is_null()) measurement(field(obj, name));
    }
    if (obj.contains("lat") || obj.contains("lng")) {
        require(std::abs(number(field(obj, "lat"))) <= 90);
        require(std::abs(number(field(obj, "lng"))) <= 180);
        auto& id = field(obj, "id");
        require(id.is_string() && field(obj, "isWaypoint").is_boolean());
        const auto& text = id.get_ref<const std::string&>();
        require(std::any_of(text.begin(), text.end(), [](unsigned char c) { return c > 32; }));
    }
}

void flag(const Json& value) {
    if (value.is_boolean()) return;
    int v = integer(value);
    require(v == 0 || v == 1);
}

template<class Check>
void vector_field(const Json& obj, const char* name, std::size_t count, bool mandatory, Check check) {
    const Json& v = field(obj, name);
    if (v.is_null() && !mandatory) return;
    require(v.is_array() && (v.size() == count || v.size() == 4));
    for (std::size_t i = 0; i < count; ++i) {
        if (mandatory || !v[i].is_null()) check(v[i]);
    }
}

void mfd(const Json& obj, Millis acquired) {
    if (obj.contains("connection_status"))
        require(equals_ascii(field(obj, "connection_status"), "connected"));
    if (obj.contains("group_time_ms")) {
        const auto& groups = field(obj, "group_time_ms");
        require(groups.is_object());
        for (auto key : {"motors", "electrical", "fuel", "doors", "alerts"})
            require(timestamp(field(groups, key)) <= acquired);
    }
    const int count = integer(field(obj, "motor_count"));
    require(count >= 1 && count <= 4);
    vector_field(obj, "motor_types", count, true, flag);
    vector_field(obj, "motors_rpm", count, true, [](const Json& v) { require(integer(v) >= 0); });
    for (auto key : {"motor_status", "rpm_errors"}) vector_field(obj, key, count, false, flag);
    vector_field(obj, "motors_error", count, false, integer);
    for (auto key : {"oil_press", "oil_temp", "motor_temp", "voltages"})
        vector_field(obj, key, count, false, number);
    if (!field(obj, "oil_press").is_null()) {
        auto& unit = field(obj, "oil_press_unit");
        require(equals_ascii(unit, "bar") || equals_ascii(unit, "psi"));
    }
    vector_field(obj, "doors", 4, false, flag);
    for (auto key : {"bat_volt", "net1_volt", "net2_volt", "bat_temp", "internal_temp",
                     "external_temp", "fuel_used", "fuel_rem", "helice_step"}) {
        if (!field(obj, key).is_null()) number(field(obj, key));
    }
    auto& codes = field(obj, "alerts");
    if (!codes.is_null()) {
        require(codes.is_array() && codes.size() <= 128);
        for (const auto& code : codes) integer(code);
    }
}
}  // namespace

Millis acquisition(const Json& object) {
    return timestamp(field(object, "sample_time_ms"));
}

Json decode(Display display, std::string_view line) {
    require(!line.empty() && line.size() <= max_frame && line.find('\0') == line.npos);
    require(line.find('\n') == line.npos && line.substr(0, 3) != "\xef\xbb\xbf");
    std::vector<std::set<std::string>> keys;
    auto guard = [&keys](int depth, Json::parse_event_t event, Json& node) {
        require(depth <= 8);
        using Event = Json::parse_event_t;
        if (event == Event::object_start) keys.emplace_back();
        if (event == Event::key) require(keys.back().insert(node.get<std::string>()).second);
        if (event == Event::object_end) keys.pop_back();
        if (event == Event::value && node.is_number_unsigned())
            require(node.get<std::uint64_t>() <= std::uint64_t(std::numeric_limits<Millis>::max()));
        return true;
    };
    try {
        Json object = Json::parse(line.begin(), line.end(), guard);
        require(object.is_object());
        auto t = acquisition(object);
        if (display == Display::pfd) pfd(object);
        else mfd(object, t);
        return object;
    } catch (const Json::exception&) {
        throw std::invalid_argument("invalid JSON");
    }
}
}  // namespace telemetry
