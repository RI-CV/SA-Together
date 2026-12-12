#pragma once
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace launcher::json {

// A parsed JSON value: enough for GitHub's list of releases.
struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool boolean = false;
    double number = 0;
    std::string string;  // UTF-8
    std::vector<Value> items;
    std::vector<std::pair<std::string, Value>> members;

    const Value& operator[](std::string_view key) const;  // a null value when missing
    std::string Str(std::string_view key) const;          // a member's string, or ""
    double Num(std::string_view key) const;
    bool Flag(std::string_view key) const;
};

bool Parse(std::string_view text, Value& out);

}  // namespace launcher::json
