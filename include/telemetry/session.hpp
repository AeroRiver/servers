#pragma once

#include "telemetry/contract.hpp"

#include <algorithm>
#include <memory>
#include <utility>

namespace telemetry {
struct Time {
    Millis utc;
    Millis steady;
};

class Lines {
    std::string buffer_;
    bool discard_ = false;
public:
    template<class Handle>
    void feed(std::string_view block, Handle handle) {
        for (char c : block) {
            if (c == '\n') {
                if (!discard_) handle(std::string_view(buffer_));
                buffer_.clear();
                discard_ = false;
            } else if (!discard_) {
                if (buffer_.size() == max_frame) {
                    buffer_.clear();
                    discard_ = true;
                    handle(std::string_view{});  // fail immediately, resync only at LF
                } else {
                    buffer_.push_back(c);
                }
            }
        }
    }
};

// A disconnect clears the sample but keeps the last acquisition for replay detection.
class Window {
    Millis limit_, last_ = 0, deadline_ = 0;
    Json data_;
    std::shared_ptr<const std::string> wire_;
public:
    enum class Result { accepted, duplicate, invalid };
    explicit Window(Millis limit) : limit_(limit) {}
    const auto& wire() const { return wire_; }
    Millis deadline() const { return deadline_; }
    Millis stamp() const { return last_; }
    void clear() { wire_.reset(); data_ = nullptr; }

    bool expire(Time now) {
        if (!wire_) return false;
        const Millis age = now.utc - last_;
        if (age < 0 || age >= limit_ || now.steady >= deadline_) {
            clear();
            return true;
        }
        deadline_ = std::min(deadline_, now.steady + (limit_ - age));
        return false;
    }

    Result submit(Display display, std::string_view raw, Time now) {
        expire(now);
        try {
            Json parsed = decode(display, raw);
            const Millis stamp = acquisition(parsed);
            if (stamp == last_ && wire_ && data_ == parsed) return Result::duplicate;
            if (stamp > last_ && stamp <= now.utc && now.utc - stamp < limit_) {
                last_ = stamp;
                deadline_ = now.steady + (limit_ - (now.utc - stamp));
                data_ = std::move(parsed);
                wire_ = std::make_shared<const std::string>(std::string(raw) + '\n');
                return Result::accepted;
            }
        } catch (const std::invalid_argument&) {
            // Do not log source bytes, measurements or parser exception strings.
        }
        clear();
        return Result::invalid;
    }
};

// Never splice a newer line into a partial write. Only the next complete line is replaceable.
class Outbox {
    struct Pending {
        std::shared_ptr<const std::string> line;
        Millis stamp = 0, expires = 0;
    };
    Pending current_, next_;
    std::size_t offset_ = 0;
    Millis started_ = 0;
public:
    bool busy() const { return current_.line != nullptr; }
    bool overdue(Time now, Millis timeout, Millis age_limit) const {
        return busy() && (now.steady - started_ >= timeout || now.steady >= current_.expires ||
                          now.utc < current_.stamp || now.utc - current_.stamp >= age_limit);
    }
    bool enqueue(const std::shared_ptr<const std::string>& line, Millis now, Millis stamp, Millis expiry) {
        if (!busy()) {
            current_ = {line, stamp, expiry};
            started_ = now;
            return false;
        }
        const bool replaced = next_.line != nullptr;
        next_ = {line, stamp, expiry};
        return replaced;
    }
    std::string_view remaining() const { return std::string_view(*current_.line).substr(offset_); }
    void advance(std::size_t count, Millis now) {
        offset_ += count;
        if (offset_ == current_.line->size()) {
            current_ = std::move(next_);
            offset_ = 0;
            started_ = now;
        }
    }
};
}  // namespace telemetry
