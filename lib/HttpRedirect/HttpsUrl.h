#pragma once

#include <cstdint>
#include <string>

// The parts of an https URL that a request needs.
struct HttpsUrl
{
    std::string host;
    uint16_t port = 443;
    // Path and query, always starting with '/'; the fragment is dropped.
    std::string target;
};

// Splits an absolute https URL. False for any other scheme, an empty host,
// user info, an IPv6 literal or an invalid port.
bool parseHttpsUrl(const std::string &url, HttpsUrl &parts);

// The URL a redirect's Location points to, relative to the URL that was
// requested: an absolute https URL, a scheme-relative one ("//host/path") or
// an absolute path ("/path"). False for anything else, including http (the
// lamp never leaves TLS) and relative paths, which GitHub doesn't send.
bool resolveLocation(const std::string &requestedUrl, const std::string &location,
                     std::string &resolved);

// The host of an https URL, or "" if it isn't one. For log lines: the full
// URL may carry a signature and must never be logged.
std::string hostOf(const std::string &url);
