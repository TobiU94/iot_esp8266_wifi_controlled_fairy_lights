#include "ResponseHeadParser.h"

// Stub: the implementation follows once the tests fail for the intended
// reason (constitution Principle VI).

void ResponseHeadParser::feed(char)
{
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

const std::string &ResponseHeadParser::error() const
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

const std::string &ResponseHeadParser::location() const
{
    return _location;
}

void ResponseHeadParser::fail(const char *reason)
{
    _phase = Phase::Failed;
    _error = reason;
}

void ResponseHeadParser::endStatusLine()
{
}

void ResponseHeadParser::endLocation()
{
}
