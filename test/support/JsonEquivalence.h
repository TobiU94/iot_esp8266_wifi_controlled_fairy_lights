#pragma once

#include <string>

#include <ArduinoJson.h>
#include <gtest/gtest.h>

// Compares JSON texts by content (specs/005-arduinojson-formatters research R7).
//
// Both texts are parsed and written back compactly, so the comparison covers
// keys, key order, values, types and null, but not whitespace or line endings.
// That is what "the same information as before" means for the status bodies,
// whose layout changed with feature 005.
//
// Reading JSON here is test code only; the firmware still reads no JSON
// (FR-015 of the same spec).

// Returns the compact form of `json`. On a parse error it reports a GoogleTest
// failure that names the error and returns "".
inline std::string compactJson(const std::string &json)
{
    JsonDocument doc;
    const DeserializationError error = deserializeJson(doc, json);
    if (error)
    {
        ADD_FAILURE() << "not valid JSON (" << error.c_str() << "): " << json;
        return "";
    }

    std::string compact;
    serializeJson(doc, compact);
    return compact;
}

// Expects `actual` to hold the same JSON value as `expected`.
inline void expectSameJson(const std::string &expected, const std::string &actual)
{
    EXPECT_EQ(compactJson(expected), compactJson(actual));
}
