/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <atomic>
#include <string>
#include <vector>

namespace hotspot {

// Downloads `url` into `body_path` with curl (run without a shell, so nothing in a header is interpreted), saving
// the response headers in `headers_path` when it is not empty. Gives up after `max_seconds`, and returns early,
// killing curl, once `stop` is set. Returns the HTTP status, or 0 if curl failed or was stopped.
int curl_fetch(const std::string& url, const std::vector<std::string>& headers, const std::string& body_path,
               const std::string& headers_path, int max_seconds, const std::atomic<bool>& stop);

} // namespace hotspot
