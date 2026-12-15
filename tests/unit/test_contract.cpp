#include "telemetry/session.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace telemetry;

static void check(bool condition) {
    if (!condition) throw std::runtime_error("unexpected result");
}

static Json fixture(const std::string& name) {
    std::ifstream in("tests/fixtures/" + name + ".json");
    auto obj = Json::parse(in);
    obj["sample_time_ms"] = 10000;
    return obj;
}

static void reject(Display channel, const std::string& raw) {
    try {
        decode(channel, raw);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("unexpected acceptance");
}

static void pfd_contract() {
    const auto channel = Display::pfd;
    auto data = fixture("pfd");
    check(decode(channel, data.dump()) == data);
    for (auto key : {"Pitch", "Roll", "Height", "Heading", "Attack_angle", "Airspeed", "Height_left",
                     "Height_right", "Error_code", "lat", "lng", "id", "isWaypoint", "sample_time_ms"}) {
        auto bad = data;
        bad.erase(key);
        reject(channel, bad.dump());
        bad[key] = nullptr;
        reject(channel, bad.dump());
    }
    for (const auto& changes : Json::parse(R"([{"Speed":"0"},{"Pitch":1e40},{"Height":1e-60},
        {"Error_code":1.1},{"Error_code":2147483648},{"sample_time_ms":"10000"},{"sample_time_ms":12.0},
        {"sample_time_ms":0},{"sample_time_ms":-1},{"id":"  "},{"isWaypoint":0},{"lat":91},
        {"lng":-181},{"Roll":false},{"wp1_distance":"1"},{"wp2_distance":[]},
        {"Height_left":null,"HeightLeft":2}])")) {
        auto bad = data;
        bad.update(changes);
        reject(channel, bad.dump());
    }
    for (auto key : {"lat", "lng", "isWaypoint", "id"}) data.erase(key);
    data["Speed"] = nullptr;
    data["wp1_distance"] = 0;
    data["HeightLeft"] = data["Height_left"];
    data["HeightRight"] = data["Height_right"];
    data.erase("Height_left");
    data.erase("Height_right");
    check(decode(channel, data.dump()) == data);
    reject(Display::mfd, data.dump());
}

static void mfd_contract() {
    auto data = fixture("mfd");
    check(decode(Display::mfd, data.dump()) == data);
    for (const auto& changes : Json::parse(R"([{"motor_count":0},{"motor_count":5},{"motor_count":"2"},
        {"motor_count":2.5},{"motor_types":[1,2]},{"motors_rpm":[1]},{"motors_rpm":[1,null]},
        {"motors_rpm":[0,-1]},{"motor_status":[0,3]},{"motors_error":[true,false]},
        {"rpm_errors":[0,3]},{"oil_press_unit":null},{"oil_press_unit":"Pa"},{"motor_temp":[0]},
        {"alerts":[1.5]},{"doors":[0,1]},{"doors":[0,1,0,4]},{"group_time_ms":{"motors":1}},
        {"group_time_ms":{"motors":10001,"electrical":1,"fuel":1,"doors":1,"alerts":1}},
        {"connection_status":"offline"},{"bat_temp":"42"},{"voltages":[1,"1"]}])")) {
        auto bad = data;
        bad.update(changes);
        reject(Display::mfd, bad.dump());
    }
    data["motors_rpm"] = {0, 800, 0, 0};
    data["group_time_ms"] = {{"motors", 10000}, {"electrical", 1}, {"fuel", 7500},
                             {"doors", 10000}, {"alerts", 10000}};
    data["oil_press_unit"] = "PSI";
    data["connection_status"] = "CONNECTED";
    data["alerts"] = nullptr;
    check(decode(Display::mfd, data.dump()) == data);
    reject(Display::pfd, data.dump());
    data["alerts"] = std::vector<int>(129, 1);
    reject(Display::mfd, data.dump());
}

static void framing() {
    auto raw = fixture("pfd").dump();
    reject(Display::pfd, raw + "{}");
    reject(Display::pfd, raw + std::string(1, '\0'));
    reject(Display::pfd, "{\"Pitch\":42," + raw.substr(1));
    reject(Display::pfd, "{\"x\":[[[[[[[[1]]]]]]]]," + raw.substr(1));
    reject(Display::pfd, std::string(max_frame + 1, ' '));
    for (std::size_t cut = 0; cut <= raw.size(); ++cut) {
        Lines stream;
        std::vector<std::string> delivered;
        auto record = [&](std::string_view s) { delivered.emplace_back(s); };
        stream.feed(raw.substr(0, cut), record);
        check(delivered.empty());
        stream.feed(raw.substr(cut) + "\n" + raw + "\r\n", record);
        check(delivered.size() == 2 && delivered[0] == raw && delivered[1] == raw + "\r");
        stream.feed(std::string(max_frame + 1, 'x') + raw + "\n" + raw + "\n", record);
        check(delivered.size() == 4 && delivered[2].empty() && delivered[3] == raw);
    }
}

static void validity() {
    using R = Window::Result;
    auto data = fixture("pfd");
    Window window(5000);
    auto add = [&](Millis stamp, Millis wall, Millis elapsed) {
        data["sample_time_ms"] = stamp;
        return window.submit(Display::pfd, data.dump(), {wall, elapsed});
    };
    check(add(10000, 10500, 50) == R::accepted);
    check(add(10000, 11500, 150) == R::duplicate);
    check(!window.expire({11000, 300}));
    check(window.expire({11500, 3650}));  // keep the earlier deadline even after UTC rolls back
    check(add(10000, 11500, 3651) == R::invalid);
    check(add(10500, 11500, 3652) == R::accepted);
    window.clear();
    check(add(10500, 11501, 3653) == R::invalid);
    check(add(10501, 11502, 3654) == R::accepted);
    check(add(10500, 11503, 3655) == R::invalid);
    check(add(50000, 11504, 3656) == R::invalid);
    check(add(11000, 16000, 4000) == R::invalid);
    check(add(16000, 16000, 4001) == R::accepted);
    data["Pitch"] = 13;
    check(add(16000, 16001, 4002) == R::invalid);
    check(!window.wire());
    check(add(16001, 16002, 4003) == R::accepted);
    check(window.expire({15999, 4004}));
}

static void backpressure() {
    Outbox queue;
    auto a = std::make_shared<const std::string>("first\n");
    auto b = std::make_shared<const std::string>("second\n");
    auto c = std::make_shared<const std::string>("last\n");
    check(!queue.enqueue(a, 100, 10000, 4100));
    queue.advance(2, 101);
    check(!queue.enqueue(b, 102, 10000, 4100));
    check(queue.enqueue(c, 103, 10000, 4100));
    check(queue.remaining() == "rst\n");
    check(queue.overdue({10100, 600}, 500, 5000));
    check(queue.overdue({10100, 4100}, 5000, 5000));  // original line expired mid-write
    check(queue.overdue({15000, 140}, 500, 5000));    // UTC advanced before steady clock
    check(!queue.overdue({10003, 103}, 500, 5000));
    queue.advance(4, 104);
    check(queue.remaining() == "last\n");
    queue.advance(5, 105);
    check(!queue.busy());
}

int main() {
    pfd_contract();
    mfd_contract();
    framing();
    validity();
    backpressure();
    std::cout << "5 C++ suites passed\n";
}
