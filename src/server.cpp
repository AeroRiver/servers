#include "telemetry/server.hpp"
#include "telemetry/session.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <iostream>
#include <map>
#include <poll.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

namespace telemetry {
namespace {
using namespace std::chrono;

Time clock_now() {
    return {duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count(),
            duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count()};
}

class Socket {
    int fd_ = -1;
public:
    Socket() = default;
    explicit Socket(int fd) : fd_(fd) {}
    ~Socket() { if (fd_ >= 0) ::close(fd_); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
    Socket& operator=(Socket&& other) noexcept {
        std::swap(fd_, other.fd_);
        return *this;
    }
    int get() const { return fd_; }
    explicit operator bool() const { return fd_ >= 0; }
};

[[noreturn]] void fail(const char* message) {
    throw std::system_error(errno, std::generic_category(), message);
}

bool retry() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

Socket listen_at(const std::string& host, int port) {
    Socket fd(::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if (!fd) fail("socket");
    int yes = 1;
    if (setsockopt(fd.get(), SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) < 0) fail("reuseaddr");
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1)
        throw std::invalid_argument("IPv4 bind address");
    if (::bind(fd.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
    if (::listen(fd.get(), 32) < 0) fail("listen");
    return fd;
}

struct Reader {
    Socket socket;
    Outbox queue;
};

struct Counters {
    unsigned long accepted = 0, invalid = 0, repeated = 0, expired = 0;
    unsigned long replaced = 0, dropped = 0, sent = 0, refused = 0;
};

class Channel {
    const Config& cfg_;
    const ChannelConfig& spec_;
    Socket input_, output_, source_;
    std::map<int, Reader> readers_;
    Lines lines_;
    Window window_;
    Counters stats_;
    Millis activity_ = 0, report_ = 0;
    steady_clock::time_point next_{};
    const microseconds interval_;
    std::size_t first_ = 0;

    void report() const {
        std::cerr << spec_.name << " accepted=" << stats_.accepted << " invalid=" << stats_.invalid
                  << " repeated=" << stats_.repeated << " expired=" << stats_.expired
                  << " replaced=" << stats_.replaced << " dropped=" << stats_.dropped
                  << " sent=" << stats_.sent << " refused=" << stats_.refused << '\n';
    }

    void invalidate(const char* reason) {
        if (!readers_.empty() || window_.wire())
            std::cerr << spec_.name << " unavailable: " << reason << '\n';
        window_.clear();
        readers_.clear();  // EOF, never a status object masquerading as telemetry
    }

    void disconnect(const char* reason) {
        invalidate(reason);
        source_ = Socket{};
        lines_ = Lines{};
        std::cerr << spec_.name << " source disconnected\n";
    }

    void expire(Time now) {
        if (window_.expire(now)) {
            ++stats_.expired;
            invalidate("expired");
        }
    }

    void receive() {
        char buffer[8192];
        // Bound the work per pass so that a busy stream cannot starve the other channel.
        auto count = ::recv(source_.get(), buffer, sizeof(buffer), 0);
        if (count < 0 && retry()) return;
        if (count <= 0) {
            disconnect("source lost");
            return;
        }
        lines_.feed({buffer, static_cast<std::size_t>(count)}, [&](std::string_view raw) {
            Time now = clock_now();
            expire(now);
            const bool was_live = bool(window_.wire());
            switch (window_.submit(spec_.display, raw, now)) {
            case Window::Result::accepted:
                ++stats_.accepted;
                activity_ = now.steady;
                if (!was_live) {
                    next_ = steady_clock::now();
                    std::cerr << spec_.name << " live\n";
                }
                break;
            case Window::Result::duplicate:
                ++stats_.repeated;
                break;
            case Window::Result::invalid:
                ++stats_.invalid;
                invalidate("invalid or out of order");
                break;
            }
        });
    }

    void accept_connections(bool producers) {
        int listener = producers ? input_.get() : output_.get();
        for (int i = 0; i < 16; ++i) {
            Socket peer(::accept4(listener, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
            if (!peer) {
                if (retry() || errno == ECONNABORTED) return;
                fail("accept");
            }
            if (producers) {
                if (source_) { ++stats_.refused; continue; }
                source_ = std::move(peer);
                activity_ = clock_now().steady;
                std::cerr << spec_.name << " source connected\n";
            } else {
                if (static_cast<int>(readers_.size()) >= cfg_.clients) {
                    ++stats_.refused;
                    continue;
                }
                const int id = peer.get();
                int bytes = 32768;
                if (::setsockopt(id, SOL_SOCKET, SO_SNDBUF, &bytes, sizeof(bytes)) < 0) {
                    ++stats_.refused;
                    continue;
                }
                readers_.emplace(id, Reader{std::move(peer), {}});
            }
        }
    }

    bool flush(Reader& reader, Time now) {
        auto& queue = reader.queue;
        if (!queue.busy()) return true;
        if (queue.overdue(now, cfg_.write_timeout, cfg_.max_age)) return false;
        auto data = queue.remaining();
        auto n = ::send(reader.socket.get(), data.data(), data.size(), MSG_NOSIGNAL);
        if (n < 0) return retry();
        if (!n) return false;
        if (static_cast<std::size_t>(n) == data.size()) ++stats_.sent;
        queue.advance(static_cast<std::size_t>(n), now.steady);
        return true;
    }

public:
    Channel(const Config& cfg, const ChannelConfig& spec)
        : cfg_(cfg), spec_(spec), input_(listen_at(cfg.source_bind, spec.input)),
          output_(listen_at(cfg.display_bind, spec.output)), window_(cfg.max_age),
          interval_(1000000 / spec.hz) {
        std::cerr << spec_.name << " input=" << spec.input << " output=" << spec.output
                  << " hz=" << spec.hz << '\n';
    }

    ~Channel() { report(); }

    int prepare(std::vector<pollfd>& watch) {
        first_ = watch.size();
        watch.push_back({input_.get(), POLLIN, 0});
        watch.push_back({output_.get(), POLLIN, 0});
        watch.push_back({source_.get(), POLLIN, 0});
        for (const auto& [fd, reader] : readers_) {
            short events = POLLIN;
            if (reader.queue.busy()) events |= POLLOUT;
            watch.push_back({fd, events, 0});
        }
        if (!window_.wire()) return 10;
        const auto delay = ceil<milliseconds>(next_ - steady_clock::now()).count();
        return static_cast<int>(std::clamp<Millis>(delay, 0, 10));
    }

    void process(const std::vector<pollfd>& watch) {
        auto i = first_;
        const short in = watch[i++].revents;
        const short out = watch[i++].revents;
        const short source = watch[i++].revents;
        if ((in | out) & (POLLERR | POLLNVAL | POLLHUP))
            throw std::runtime_error("listening socket failed");
        for (auto it = readers_.begin(); it != readers_.end();) {
            const auto events = watch[i++].revents;
            // The display socket is receive-only. Never treat client bytes as input.
            if (events & (POLLERR | POLLNVAL | POLLHUP | POLLIN)) it = readers_.erase(it);
            else ++it;
        }
        if (out & POLLIN) accept_connections(false);
        if (source & (POLLERR | POLLNVAL | POLLHUP)) disconnect("socket closed");
        else if (source & POLLIN) receive();
        if (in & POLLIN) accept_connections(true);

        Time now = clock_now();
        if (source_ && now.steady - activity_ >= cfg_.idle) disconnect("source idle");
        expire(now);
        if (now.steady >= report_) {
            if (report_ != 0) report();
            report_ = now.steady + 60000;
        }
        if (!window_.wire()) return;
        auto tick = steady_clock::now();
        if (tick >= next_) {
            for (auto& item : readers_) {
                if (item.second.queue.enqueue(window_.wire(), now.steady, window_.stamp(), window_.deadline()))
                    ++stats_.replaced;
            }
            next_ += interval_;
            if (next_ <= tick) next_ = tick + interval_;
        }
        for (auto it = readers_.begin(); it != readers_.end();) {
            if (!flush(it->second, clock_now())) {
                ++stats_.dropped;
                it = readers_.erase(it);
            } else ++it;
        }
    }
};
}  // namespace

void serve(const Config& cfg, const volatile std::sig_atomic_t& stop) {
    Channel pfd(cfg, cfg.pfd), mfd(cfg, cfg.mfd);
    std::vector<pollfd> watch;
    while (!stop) {
        watch.clear();
        int timeout = pfd.prepare(watch);
        timeout = std::min(timeout, mfd.prepare(watch));
        const int result = ::poll(watch.data(), watch.size(), timeout);
        if (result < 0) {
            if (errno == EINTR) continue;
            fail("poll");
        }
        pfd.process(watch);
        mfd.process(watch);
    }
}
}  // namespace telemetry
