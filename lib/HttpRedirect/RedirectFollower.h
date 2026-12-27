#pragma once

#include <string>

#include "HttpRedirectDependencies.h"

// How many redirects are followed at most. GitHub's release download takes
// two (github.com, then release-assets.githubusercontent.com; 2026-12-27).
constexpr int MAX_REDIRECTS = 5;

// True for the status codes that redirect: 301, 302, 303, 307 and 308.
bool isRedirectStatus(int status);

struct UrlResolution
{
    // True if a response that doesn't redirect was reached, or a URL on a
    // host that isn't followed; then url is that URL and status the code it
    // answered with (which may still be an error such as 404), or 0 if it
    // wasn't requested. False if the chain broke; then error says why.
    bool ok = false;
    std::string url;
    int status = 0;
    // How many redirects were followed.
    int redirects = 0;
    // Plain text, never a URL. Empty if ok.
    std::string error;
};

// Follows the redirects from url, one response head at a time, and returns
// the URL that finally answers without a redirect. If followedHost isn't
// empty, only that host's responses are read (the host is compared without
// case); the first URL on another host is returned unrequested, with status
// 0, for the caller's HTTP client to request and to follow on from.
UrlResolution resolveFinalUrl(IResponseHeadSource &source, const std::string &url,
                              int maxRedirects = MAX_REDIRECTS, const std::string &followedHost = "");
