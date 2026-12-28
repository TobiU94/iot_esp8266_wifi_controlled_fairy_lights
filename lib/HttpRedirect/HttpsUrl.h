#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// The parts of an https URL that a request needs.
struct HttpsUrl
{
    std::string host;
    uint16_t port = 443;
    // Where the request target (path and query, without the fragment) sits in
    // the parsed URL. It isn't copied: GitHub's signed URLs are about 900
    // characters, and the lamp has no heap to spare while a TLS session is
    // open (.specify/bugs/ota-update-failure).
    std::size_t targetBegin = 0;
    std::size_t targetLength = 0;
    // True if the URL has no path ("https://host" or "https://host?q"): then
    // the request target is "/" followed by the part above.
    bool targetNeedsSlash = false;
};

// Splits an absolute https URL. False for any other scheme, an empty host,
// user info, an IPv6 literal or an invalid port.
bool parseHttpsUrl(const std::string &url, HttpsUrl &parts);

// The request target of url as one string: path and query, starting with
// '/'. Allocates; the adapter sends the parts in place instead.
std::string requestTarget(const std::string &url, const HttpsUrl &parts);

// The URL a redirect's Location points to, relative to the URL that was
// requested: an absolute https URL, a scheme-relative one ("//host/path") or
// an absolute path ("/path"). False for anything else, including http (the
// lamp never leaves TLS) and relative paths, which GitHub doesn't send.
bool resolveLocation(const std::string &requestedUrl, const std::string &location,
                     std::string &resolved);

// The host of an https URL, or "" if it isn't one. For log lines: the full
// URL may carry a signature and must never be logged.
std::string hostOf(const std::string &url);
