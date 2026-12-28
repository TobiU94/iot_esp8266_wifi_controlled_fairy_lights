#include "HttpsUrl.h"

#include <cctype>
#include <cstddef>

namespace
{
    constexpr char SCHEME[] = "https://";
    constexpr std::size_t SCHEME_LENGTH = sizeof(SCHEME) - 1;
    constexpr uint16_t DEFAULT_PORT = 443;

    bool startsWithIgnoringCase(const std::string &text, const char *prefix, std::size_t length)
    {
        if (text.size() < length)
        {
            return false;
        }
        for (std::size_t i = 0; i < length; ++i)
        {
            if (std::tolower(static_cast<unsigned char>(text[i])) != prefix[i])
            {
                return false;
            }
        }
        return true;
    }

    // Spaces and control characters would break the request line ("GET
    // <target> HTTP/1.1"), so a URL that contains one is refused.
    bool hasSpaceOrControl(const std::string &text)
    {
        for (const char c : text)
        {
            const unsigned char u = static_cast<unsigned char>(c);
            if (u <= 0x20 || u == 0x7f)
            {
                return true;
            }
        }
        return false;
    }

    bool parsePort(const std::string &text, uint16_t &port)
    {
        if (text.empty() || text.size() > 5)
        {
            return false;
        }
        unsigned long value = 0;
        for (const char c : text)
        {
            if (c < '0' || c > '9')
            {
                return false;
            }
            value = value * 10 + static_cast<unsigned long>(c - '0');
        }
        if (value == 0 || value > 65535)
        {
            return false;
        }
        port = static_cast<uint16_t>(value);
        return true;
    }

    std::string originOf(const HttpsUrl &parts)
    {
        std::string origin = std::string(SCHEME) + parts.host;
        if (parts.port != DEFAULT_PORT)
        {
            origin += ":" + std::to_string(parts.port);
        }
        return origin;
    }
}

bool parseHttpsUrl(const std::string &url, HttpsUrl &parts)
{
    if (!startsWithIgnoringCase(url, SCHEME, SCHEME_LENGTH) || hasSpaceOrControl(url))
    {
        return false;
    }

    const std::string rest = url.substr(SCHEME_LENGTH);
    const std::size_t authorityEnd = rest.find_first_of("/?#");
    const std::string authority = rest.substr(0, authorityEnd);
    if (authority.empty() || authority.find('@') != std::string::npos || authority[0] == '[')
    {
        return false;
    }

    HttpsUrl result;
    const std::size_t colon = authority.find(':');
    result.host = authority.substr(0, colon);
    if (result.host.empty())
    {
        return false;
    }
    if (colon != std::string::npos && !parsePort(authority.substr(colon + 1), result.port))
    {
        return false;
    }

    if (authorityEnd != std::string::npos)
    {
        const std::size_t begin = SCHEME_LENGTH + authorityEnd;
        const std::size_t fragment = url.find('#', begin);
        result.targetBegin = begin;
        result.targetLength = (fragment == std::string::npos ? url.size() : fragment) - begin;
    }
    else
    {
        result.targetBegin = url.size();
    }
    result.targetNeedsSlash = result.targetLength == 0 || url[result.targetBegin] != '/';

    parts = result;
    return true;
}

std::string requestTarget(const std::string &url, const HttpsUrl &parts)
{
    return (parts.targetNeedsSlash ? "/" : "") + url.substr(parts.targetBegin, parts.targetLength);
}

bool resolveLocation(const std::string &requestedUrl, const std::string &location, std::string &resolved)
{
    std::string candidate;
    if (startsWithIgnoringCase(location, SCHEME, SCHEME_LENGTH))
    {
        candidate = location;
    }
    else if (location.compare(0, 2, "//") == 0)
    {
        candidate = "https:" + location;
    }
    else if (location.compare(0, 1, "/") == 0)
    {
        HttpsUrl requested;
        if (!parseHttpsUrl(requestedUrl, requested))
        {
            return false;
        }
        candidate = originOf(requested) + location;
    }
    else
    {
        return false; // http, other schemes, relative paths, empty
    }

    HttpsUrl parts;
    if (!parseHttpsUrl(candidate, parts))
    {
        return false;
    }
    resolved = candidate;
    return true;
}

std::string hostOf(const std::string &url)
{
    HttpsUrl parts;
    return parseHttpsUrl(url, parts) ? parts.host : std::string();
}
