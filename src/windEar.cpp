// SPDX-License-Identifier: MIT
//
// fcitx5 addon: listens on a unix socket and commits text into the currently
// focused input context. This is the only reliable way to insert Chinese text
// on Wayland (virtual-keyboard tools can only type ASCII).

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/instance.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/eventloopinterface.h>
#include <fcitx-utils/log.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

std::string socketPath() {
    if (const char *env = std::getenv("WINDEAR_PLUGIN_SOCKET"); env && *env) {
        return env;
    }
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    std::string base = (runtime && *runtime) ? runtime : "/tmp";
    return base + "/windEar/plugin.sock";
}

bool makeDirs(const std::string &path) {
    if (path.empty()) {
        return false;
    }
    std::string current;
    for (size_t i = 0; i < path.size(); ++i) {
        current.push_back(path[i]);
        if (path[i] == '/' && i > 0) {
            if (::mkdir(current.c_str(), 0700) != 0 && errno != EEXIST) {
                return false;
            }
        }
    }
    return ::mkdir(path.c_str(), 0700) == 0 || errno == EEXIST;
}

class WindEarAddon final : public fcitx::AddonInstance {
public:
    explicit WindEarAddon(fcitx::AddonManager *manager) : manager_(manager) {
        path_ = socketPath();
        const auto slash = path_.find_last_of('/');
        const std::string dir = slash == std::string::npos ? "" : path_.substr(0, slash);
        if (!dir.empty() && !makeDirs(dir)) {
            FCITX_WARN() << "windEar: cannot create runtime dir " << dir;
            return;
        }

        listenFd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (listenFd_ < 0) {
            FCITX_WARN() << "windEar: socket() failed: " << std::strerror(errno);
            return;
        }

        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (path_.size() >= sizeof(addr.sun_path)) {
            FCITX_WARN() << "windEar: socket path too long: " << path_;
            ::close(listenFd_);
            listenFd_ = -1;
            return;
        }
        std::memcpy(addr.sun_path, path_.c_str(), path_.size() + 1);

        ::unlink(path_.c_str());
        if (::bind(listenFd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
            FCITX_WARN() << "windEar: bind(" << path_ << ") failed: "
                         << std::strerror(errno);
            ::close(listenFd_);
            listenFd_ = -1;
            return;
        }
        ::chmod(path_.c_str(), 0600);

        if (::listen(listenFd_, 8) < 0) {
            FCITX_WARN() << "windEar: listen() failed: " << std::strerror(errno);
            ::close(listenFd_);
            listenFd_ = -1;
            return;
        }

        io_ = manager_->instance()->eventLoop().addIOEvent(
            listenFd_, fcitx::IOEventFlag::In,
            [this](fcitx::EventSourceIO *, int, fcitx::IOEventFlags) {
                acceptAll();
                return true;
            });

        FCITX_INFO() << "windEar: listening on " << path_;
    }

    ~WindEarAddon() override {
        io_.reset();
        if (listenFd_ >= 0) {
            ::close(listenFd_);
        }
        if (!path_.empty()) {
            ::unlink(path_.c_str());
        }
    }

private:
    void acceptAll() {
        for (;;) {
            const int client = ::accept4(listenFd_, nullptr, nullptr, SOCK_CLOEXEC);
            if (client < 0) {
                return;
            }
            handleClient(client);
            ::close(client);
        }
    }

    void handleClient(int fd) {
        timeval timeout{0, 200000};
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        std::string buffer;
        char chunk[4096];
        while (buffer.size() < 65536) {
            const ssize_t n = ::recv(fd, chunk, sizeof(chunk), 0);
            if (n <= 0) {
                break;
            }
            buffer.append(chunk, static_cast<size_t>(n));
            if (buffer.find('\n') != std::string::npos) {
                break;
            }
        }

        const auto newline = buffer.find('\n');
        const std::string line =
            buffer.substr(0, newline == std::string::npos ? buffer.size() : newline);
        const std::string reply = dispatch(line);
        ::send(fd, reply.data(), reply.size(), MSG_NOSIGNAL);
    }

    std::string dispatch(const std::string &line) {
        if (line == "START") {
            fcitx::InputContext *ic = manager_->instance()->mostRecentInputContext();
            if (!ic || !ic->hasFocus()) {
                armed_ = false;
                return "FAIL no-focus\n";
            }
            armedUuid_ = ic->uuid();
            armed_ = true;
            return "OK\n";
        }
        if (line == "DISARM") {
            armed_ = false;
            return "OK\n";
        }
        if (line.rfind("COMMIT ", 0) == 0) {
            std::string text = line.substr(7);
            if (text.empty()) {
                return "FAIL empty\n";
            }
            fcitx::InputContext *ic = manager_->instance()->mostRecentInputContext();
            if (!ic) {
                armed_ = false;
                return "FAIL no-input-context\n";
            }
            if (!armed_) {
                return "FAIL not-armed\n";
            }
            if (!ic->hasFocus() || ic->uuid() != armedUuid_) {
                armed_ = false;
                return "FAIL focus-changed\n";
            }
            ic->commitString(text);
            // Keep the context armed so streaming mode can commit multiple
            // segments; DISARM or a focus change will clear it.
            return "OK\n";
        }
        if (line == "PING") {
            return "PONG\n";
        }
        if (line == "PROBE") {
            return manager_->instance()->mostRecentInputContext() ? "OK\n"
                                                                  : "FAIL no-input-context\n";
        }
        if (line.rfind("STATE ", 0) == 0) {
            return "OK\n";
        }
        return "ERR unknown\n";
    }

    fcitx::AddonManager *manager_;
    int listenFd_ = -1;
    std::string path_;
    std::unique_ptr<fcitx::EventSourceIO> io_;
    fcitx::ICUUID armedUuid_{};
    bool armed_ = false;
};

class WindEarFactory final : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance *create(fcitx::AddonManager *manager) override {
        return new WindEarAddon(manager);
    }
};

} // namespace

FCITX_ADDON_FACTORY(WindEarFactory);
