/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "bridge_console.h"

#include <chrono>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace hotspot {
namespace {

// 115200 8N1, raw. (Not 1200 baud: that is the bridge's "reboot into the ROM bootloader" request, and not even
// parity, which puts it in the modem flashing mode.)
int open_port(const std::string& port) {
    const int fd = ::open(port.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;
    termios tio{};
    if (::tcgetattr(fd, &tio) != 0) {
        ::close(fd);
        return -1;
    }
    ::cfmakeraw(&tio);
    tio.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
    tio.c_cflag |= CS8 | CLOCAL | CREAD;
    ::cfsetispeed(&tio, B115200);
    ::cfsetospeed(&tio, B115200);
    if (::tcsetattr(fd, TCSANOW, &tio) != 0) {
        ::close(fd);
        return -1;
    }
    ::tcflush(fd, TCIOFLUSH);
    return fd;
}

// Sends one console line and returns the first reply line that starts with one of the prefixes, or "" on a
// timeout. The console echoes what is typed, so the echo is skipped.
std::string exchange(int fd, const std::string& command, const std::string& prefix_a, const std::string& prefix_b,
                     int timeout_ms) {
    const std::string line = command + "\r";
    if (::write(fd, line.data(), line.size()) != static_cast<ssize_t>(line.size())) return {};

    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    std::string current;
    for (;;) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
        if (left <= 0) return {};
        pollfd p{fd, POLLIN, 0};
        if (::poll(&p, 1, static_cast<int>(left)) <= 0) continue;
        char buffer[128];
        const ssize_t n = ::read(fd, buffer, sizeof(buffer));
        if (n <= 0) continue;
        for (ssize_t i = 0; i < n; ++i) {
            const char c = buffer[i];
            if (c == '\r' || c == '\n') {
                if (current.rfind(prefix_a, 0) == 0 || (!prefix_b.empty() && current.rfind(prefix_b, 0) == 0)) {
                    return current;
                }
                current.clear();
            } else if (current.size() < 200) {
                current += c;
            }
        }
    }
}

bool get_on(int fd, const std::string& key, std::string& value, int timeout_ms) {
    const std::string answer = exchange(fd, "get " + key, key + "=", "error", timeout_ms);
    if (answer.rfind(key + "=", 0) != 0) return false;
    value = answer.substr(key.size() + 1);
    return true;
}

} // namespace

bool bridge_get(const std::string& port, const std::string& key, std::string& value, int timeout_ms) {
    const int fd = open_port(port);
    if (fd < 0) return false;
    const bool ok = get_on(fd, key, value, timeout_ms);
    ::close(fd);
    return ok;
}

std::string bridge_set(const std::string& port, const std::string& key, const std::string& value) {
    const int fd = open_port(port);
    if (fd < 0) return "cannot open " + port;

    std::string error;
    std::string current;
    if (!get_on(fd, key, current, 600)) {
        error = "no answer (not the bridge, or its firmware has no " + key + " setting)";
    } else if (current != value) {
        const std::string answer = exchange(fd, "set " + key + " " + value, "ok", "error", 1000);
        if (answer.empty()) error = "no answer from the bridge";
        else if (answer.rfind("error", 0) == 0) error = answer;
    }
    ::close(fd);
    return error;
}

} // namespace hotspot
