#pragma once

#include <cstddef>
#include <string>

// Reads the head of an HTTP response byte by byte and keeps only what the
// redirect follower needs: the status code and the Location header. Every
// other header line is skipped as it streams by, without being stored, so a
// header of any length costs no memory. The ESP8266 core's HTTP client stores
// each header line whole, which fails on GitHub's 4 KB Content-Security-Policy
// header (.specify/bugs/ota-update-failure/assessment.md).
class ResponseHeadParser
{
public:
    // Longest Location value kept. GitHub's signed download URL is about
    // 900 characters (2026-12-27); a longer value fails the parse.
    static constexpr std::size_t MAX_LOCATION_LENGTH = 2048;

    void feed(char c);
    void feed(const char *data, std::size_t length);

    // True once the empty line that ends the head has been read.
    bool isComplete() const;
    // True if the head is malformed or the Location is too long; then error()
    // says why. Further input is ignored.
    bool failed() const;
    const std::string &error() const;

    // The status code, once the status line has been read; else 0.
    int statusCode() const;
    // True once a whole Location line has been read. Only the first Location
    // header counts.
    bool hasLocation() const;
    const std::string &location() const;

private:
    enum class Phase
    {
        StatusLine,
        LineStart,
        Name,
        Value,
        Skip,
        Complete,
        Failed
    };

    void fail(const char *reason);
    void endStatusLine();
    void endLocation();

    Phase _phase = Phase::StatusLine;
    std::string _statusLine;
    int _status = 0;
    std::size_t _nameLength = 0;
    bool _nameMatches = true;
    bool _hasLocation = false;
    std::string _location;
    std::string _error;
};
