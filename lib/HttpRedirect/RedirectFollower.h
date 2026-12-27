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
    // True if a response that doesn't redirect was reached; then url is the
    // URL that gave it and status its code (which may still be an error such
    // as 404). False if the chain broke; then error says why.
    bool ok = false;
    std::string url;
    int status = 0;
    // How many redirects were followed.
    int redirects = 0;
    // Plain text, never a URL. Empty if ok.
    std::string error;
};

// Follows the redirects from url, one response head at a time, and returns
// the URL that finally answers without a redirect.
UrlResolution resolveFinalUrl(IResponseHeadSource &source, const std::string &url,
                              int maxRedirects = MAX_REDIRECTS);
