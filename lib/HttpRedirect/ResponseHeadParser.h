#pragma once

#include <cstddef>
#include <string>

// Reads the head of an HTTP response byte by byte and keeps only what the
// redirect follower needs: the status code and the Location header. Every
// other header line is skipped as it streams by, without being stored, so a
// header of any length costs no memory. The ESP8266 core's HTTP client stores
// each header line whole, which fails on GitHub's 4 KB Content-Security-Policy
// header (.specify/bugs/ota-update-failure/assessment.md).
//
// The parser allocates nothing: the Location goes into a buffer the caller
// provides. On the lamp, a TLS session holds most of the heap while the head
// is read, and an allocation there once failed and aborted (2026-12-27).
class ResponseHeadParser
{
public:
    // locationBuffer must outlive the parser; locationCapacity is the longest
    // Location accepted (a longer one fails the parse).
    ResponseHeadParser(char *locationBuffer, std::size_t locationCapacity);

    void feed(char c);
    void feed(const char *data, std::size_t length);

    // True once the empty line that ends the head has been read.
    bool isComplete() const;
    // True if the head is malformed or the Location is too long; then error()
    // says why (a fixed text). Further input is ignored.
    bool failed() const;
    const char *error() const;

    // The status code, once the status line has been read; else 0.
    int statusCode() const;
    // True once a whole Location line has been read. Only the first Location
    // header counts.
    bool hasLocation() const;
    // A copy of the Location if hasLocation(), else "". Allocates: call it
    // after the connection is closed.
    std::string location() const;

private:
    // The status line is kept only up to this length: the code ends at
    // character 12 ("HTTP/1.1 302"); a long reason phrase is cut off.
    static constexpr std::size_t STATUS_LINE_KEPT = 32;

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
    char _statusLine[STATUS_LINE_KEPT] = {};
    std::size_t _statusLength = 0;
    int _status = 0;
    std::size_t _nameLength = 0;
    bool _nameMatches = true;
    char *_locationBuffer;
    std::size_t _locationCapacity;
    std::size_t _locationLength = 0;
    bool _hasLocation = false;
    const char *_error = "";
};
