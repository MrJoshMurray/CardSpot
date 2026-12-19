/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "curl_fetch.h"

#include <chrono>
#include <cstdlib>
#include <thread>

#ifndef _WIN32
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace hotspot {

int curl_fetch(const std::string& url, const std::vector<std::string>& headers, const std::string& body_path,
               const std::string& headers_path, int max_seconds, const std::atomic<bool>& stop) {
#ifdef _WIN32
    (void)url;
    (void)headers;
    (void)body_path;
    (void)headers_path;
    (void)max_seconds;
    (void)stop;
    return 0;
#else
    const std::string max_time = std::to_string(max_seconds);
    std::vector<const char*> argv = {"curl", "-sS", "-L", "--max-time", max_time.c_str(), "--connect-timeout", "10",
                                     "-o", body_path.c_str(), "-w", "%{http_code}"};
    if (!headers_path.empty()) {
        argv.push_back("-D");
        argv.push_back(headers_path.c_str());
    }
    for (const auto& header : headers) {
        argv.push_back("-H");
        argv.push_back(header.c_str());
    }
    argv.push_back(url.c_str());
    argv.push_back(nullptr);

    int out[2];
    if (pipe(out) != 0) return 0;
    const pid_t pid = fork();
    if (pid < 0) {
        close(out[0]);
        close(out[1]);
        return 0;
    }
    if (pid == 0) {
        dup2(out[1], STDOUT_FILENO);
        const int null = open("/dev/null", O_WRONLY);
        if (null >= 0) dup2(null, STDERR_FILENO);
        close(out[0]);
        close(out[1]);
        execvp("curl", const_cast<char* const*>(argv.data()));
        _exit(127);
    }
    close(out[1]);

    int status = 0;
    while (true) {
        const pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) break;
        if (done < 0) {
            status = -1;
            break;
        }
        if (stop) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            close(out[0]);
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    char code[16] = {};
    const ssize_t got = read(out[0], code, sizeof(code) - 1);
    close(out[0]);
    if (got <= 0 || status < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) return 0;
    return std::atoi(code);
#endif
}

} // namespace hotspot
