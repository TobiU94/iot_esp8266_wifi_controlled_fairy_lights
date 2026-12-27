#include "RedirectFollower.h"

#include <cctype>

#include "HttpsUrl.h"

namespace
{
    UrlResolution failure(const std::string &error, int redirects)
    {
        UrlResolution resolution;
        resolution.error = error;
        resolution.redirects = redirects;
        return resolution;
    }

    std::string withStatus(const char *reason, int status)
    {
        return std::string(reason) + " (HTTP " + std::to_string(status) + ")";
    }

    bool sameHost(const std::string &a, const std::string &b)
    {
        if (a.size() != b.size())
        {
            return false;
        }
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            {
                return false;
            }
        }
        return true;
    }
}

bool isRedirectStatus(int status)
{
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

UrlResolution resolveFinalUrl(IResponseHeadSource &source, const std::string &url, int maxRedirects,
                              const std::string &followedHost)
{
    HttpsUrl parts;
    if (!parseHttpsUrl(url, parts))
    {
        return failure("unsupported URL", 0);
    }

    std::string current = url;
    int redirects = 0;
    while (true)
    {
        if (!followedHost.empty() && !sameHost(hostOf(current), followedHost))
        {
            UrlResolution resolution;
            resolution.ok = true;
            resolution.url = current;
            resolution.redirects = redirects;
            return resolution;
        }

        const ResponseHead head = source.fetchHead(current);
        if (!head.ok)
        {
            return failure(head.error, redirects);
        }

        if (!isRedirectStatus(head.status))
        {
            UrlResolution resolution;
            resolution.ok = true;
            resolution.url = current;
            resolution.status = head.status;
            resolution.redirects = redirects;
            return resolution;
        }

        // Errors name the status, never the URL: it may carry a signature.
        if (head.location.empty())
        {
            return failure(withStatus("redirect without Location", head.status), redirects);
        }
        std::string next;
        if (!resolveLocation(current, head.location, next))
        {
            return failure(withStatus("unsupported redirect target", head.status), redirects);
        }
        if (redirects == maxRedirects)
        {
            return failure("too many redirects (" + std::to_string(maxRedirects) + ")", redirects);
        }

        current = next;
        ++redirects;
    }
}
