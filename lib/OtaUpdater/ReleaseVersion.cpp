#include "ReleaseVersion.h"

namespace
{
    // Parses one numeric part starting at `pos`, up to the next '.' or the end.
    // Advances `pos` past the digits. Rejects empty parts, non-digits, leading
    // zeros and values that do not fit a uint32_t.
    bool parsePart(const std::string &text, std::size_t &pos, uint32_t &value)
    {
        const std::size_t start = pos;
        uint64_t result = 0;

        while (pos < text.size() && text[pos] != '.')
        {
            const char c = text[pos];
            if (c < '0' || c > '9')
            {
                return false;
            }

            result = result * 10 + static_cast<uint64_t>(c - '0');
            if (result > UINT32_MAX)
            {
                return false;
            }
            ++pos;
        }

        const std::size_t length = pos - start;
        if (length == 0 || (length > 1 && text[start] == '0'))
        {
            return false;
        }

        value = static_cast<uint32_t>(result);
        return true;
    }
}

bool ReleaseVersion::parse(const std::string &text, ReleaseVersion &version)
{
    if (text.empty() || text.size() > MAX_LENGTH)
    {
        return false;
    }

    ReleaseVersion parsed;
    std::size_t pos = 0;
    uint32_t *const parts[] = {&parsed.major, &parsed.minor, &parsed.patch};

    for (std::size_t i = 0; i < 3; ++i)
    {
        if (i > 0)
        {
            if (pos >= text.size() || text[pos] != '.')
            {
                return false;
            }
            ++pos;
        }

        if (!parsePart(text, pos, *parts[i]))
        {
            return false;
        }
    }

    if (pos != text.size())
    {
        return false; // a fourth part, or anything else after PATCH
    }

    version = parsed;
    return true;
}

bool ReleaseVersion::isNewerThan(const ReleaseVersion &other) const
{
    if (major != other.major)
    {
        return major > other.major;
    }
    if (minor != other.minor)
    {
        return minor > other.minor;
    }
    return patch > other.patch;
}
