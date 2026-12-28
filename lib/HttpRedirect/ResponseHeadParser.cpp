#include "ResponseHeadParser.h"

#include <cctype>

namespace
{
    constexpr char LOCATION_NAME[] = "location";
    constexpr std::size_t LOCATION_NAME_LENGTH = sizeof(LOCATION_NAME) - 1;

    bool isDigit(char c)
    {
        return c >= '0' && c <= '9';
    }
}

ResponseHeadParser::ResponseHeadParser(char *locationBuffer, std::size_t locationCapacity)
    : _locationBuffer(locationBuffer), _locationCapacity(locationCapacity)
{
}

void ResponseHeadParser::feed(char c)
{
    // Line ends are '\n', with or without '\r' before it; a '\r' is never
    // part of what is kept.
    if (c == '\r')
    {
        return;
    }

    switch (_phase)
    {
    case Phase::Complete:
    case Phase::Failed:
        return;

    case Phase::StatusLine:
        if (c == '\n')
        {
            endStatusLine();
        }
        else if (_statusLength < STATUS_LINE_KEPT)
        {
            _statusLine[_statusLength++] = c;
        }
        return;

    case Phase::LineStart:
        if (c == '\n')
        {
            _phase = Phase::Complete; // the empty line ends the head
            return;
        }
        _nameLength = 0;
        _nameMatches = true;
        _phase = Phase::Name;
        break; // c is the name's first character

    case Phase::Name:
        break;

    case Phase::Value:
        if (c == '\n')
        {
            endLocation();
            _phase = Phase::LineStart;
        }
        else if (_locationLength == 0 && (c == ' ' || c == '\t'))
        {
            // spaces after the colon aren't part of the value
        }
        else if (_locationLength == _locationCapacity)
        {
            fail("Location too long");
        }
        else
        {
            _locationBuffer[_locationLength++] = c;
        }
        return;

    case Phase::Skip:
        // Any other header: nothing of it is stored.
        if (c == '\n')
        {
            _phase = Phase::LineStart;
        }
        return;
    }

    // Phase::Name: compare the name with "location" as it streams by.
    if (c == '\n')
    {
        _phase = Phase::LineStart; // a line without a colon carries nothing
    }
    else if (c == ':')
    {
        const bool isLocation = _nameMatches && _nameLength == LOCATION_NAME_LENGTH && !_hasLocation;
        _phase = isLocation ? Phase::Value : Phase::Skip;
    }
    else
    {
        const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (_nameLength >= LOCATION_NAME_LENGTH || lower != LOCATION_NAME[_nameLength])
        {
            _nameMatches = false;
        }
        if (_nameLength <= LOCATION_NAME_LENGTH)
        {
            ++_nameLength; // stops counting once longer than "location"
        }
    }
}

void ResponseHeadParser::feed(const char *data, std::size_t length)
{
    for (std::size_t i = 0; i < length; ++i)
    {
        feed(data[i]);
    }
}

bool ResponseHeadParser::isComplete() const
{
    return _phase == Phase::Complete;
}

bool ResponseHeadParser::failed() const
{
    return _phase == Phase::Failed;
}

const char *ResponseHeadParser::error() const
{
    return _error;
}

int ResponseHeadParser::statusCode() const
{
    return _status;
}

bool ResponseHeadParser::hasLocation() const
{
    return _hasLocation;
}

std::string ResponseHeadParser::location() const
{
    return _hasLocation ? std::string(_locationBuffer, _locationLength) : std::string();
}

void ResponseHeadParser::fail(const char *reason)
{
    _phase = Phase::Failed;
    _error = reason;
    _hasLocation = false;
    _locationLength = 0;
}

// "HTTP/<version> <three digits>", then the end or a space and a reason.
void ResponseHeadParser::endStatusLine()
{
    const char *line = _statusLine;
    const std::size_t length = _statusLength;

    std::size_t space = 0;
    while (space < length && line[space] != ' ')
    {
        ++space;
    }
    const bool valid = length >= 5 && line[0] == 'H' && line[1] == 'T' && line[2] == 'T' && line[3] == 'P' &&
                       line[4] == '/' && space < length && length >= space + 4 && isDigit(line[space + 1]) &&
                       isDigit(line[space + 2]) && isDigit(line[space + 3]) &&
                       (length == space + 4 || line[space + 4] == ' ');
    if (!valid)
    {
        fail("malformed status line");
        return;
    }

    _status = (line[space + 1] - '0') * 100 + (line[space + 2] - '0') * 10 + (line[space + 3] - '0');
    _phase = Phase::LineStart;
}

void ResponseHeadParser::endLocation()
{
    while (_locationLength > 0 &&
           (_locationBuffer[_locationLength - 1] == ' ' || _locationBuffer[_locationLength - 1] == '\t'))
    {
        --_locationLength;
    }
    _hasLocation = true;
}
