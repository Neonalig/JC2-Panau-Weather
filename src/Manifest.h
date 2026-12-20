#pragma once

#include <string>
#include <string_view>

namespace tour {

/// <summary>Returns text as a quoted JSON string.</summary>
inline std::string JsonString(std::string_view text)
{
    std::string out = "\"";
    for (const char c : text)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        if (static_cast<unsigned char>(c) < 0x20)
            out += ' ';
        else
            out += c;
    }
    return out + "\"";
}

/// <summary>Returns the first string value stored under a key in JSON text, or an empty string.</summary>
/// <remarks>Reads flat text without parsing, so the first occurrence of the key at any depth wins.</remarks>
inline std::string FirstString(std::string_view json, std::string_view key)
{
    const std::string quoted = "\"" + std::string(key) + "\"";
    auto at = json.find(quoted);
    if (at == std::string_view::npos)
        return {};
    at = json.find_first_not_of(" \t\r\n", at + quoted.size());
    if (at == std::string_view::npos || json[at] != ':')
        return {};
    at = json.find_first_not_of(" \t\r\n", at + 1);
    if (at == std::string_view::npos || json[at] != '"')
        return {};
    std::string value;
    for (++at; at < json.size() && json[at] != '"'; ++at)
    {
        if (json[at] == '\\' && at + 1 < json.size())
            ++at;
        value += json[at];
    }
    return value;
}
}
