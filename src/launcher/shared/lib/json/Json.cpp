#include "shared/lib/json/Json.h"

#include <cstdlib>

namespace launcher::json {

namespace {

struct Parser {
    std::string_view s;
    size_t i = 0;
    int depth = 0;

    void Space() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    }
    bool Literal(std::string_view word) {
        if (s.substr(i, word.size()) != word) return false;
        i += word.size();
        return true;
    }
    static void Utf8(std::string& out, uint32_t c) {
        if (c < 0x80) {
            out += (char)c;
        } else if (c < 0x800) {
            out += (char)(0xC0 | c >> 6);
            out += (char)(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += (char)(0xE0 | c >> 12);
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        } else {
            out += (char)(0xF0 | c >> 18);
            out += (char)(0x80 | ((c >> 12) & 0x3F));
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        }
    }
    bool Hex4(uint32_t& v) {
        if (i + 4 > s.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool String(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        ++i;
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i >= s.size()) return false;
            char e = s[i++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t c1;
                    if (!Hex4(c1)) return false;
                    if (c1 >= 0xD800 && c1 < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        uint32_t c2;
                        if (!Hex4(c2)) return false;
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    Utf8(out, c1);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool Parse(Value& v) {
        if (++depth > 64) return false;
        Space();
        if (i >= s.size()) return false;
        char c = s[i];
        bool ok = true;
        if (c == '{') {
            v.type = Value::Object;
            ++i;
            Space();
            if (i < s.size() && s[i] == '}') {
                ++i;
            } else {
                for (;;) {
                    Space();
                    std::string key;
                    if (!String(key)) return false;
                    Space();
                    if (i >= s.size() || s[i++] != ':') return false;
                    Value item;
                    if (!Parse(item)) return false;
                    v.members.emplace_back(std::move(key), std::move(item));
                    Space();
                    if (i < s.size() && s[i] == ',') {
                        ++i;
                        continue;
                    }
                    if (i < s.size() && s[i] == '}') {
                        ++i;
                        break;
                    }
                    return false;
                }
            }
        } else if (c == '[') {
            v.type = Value::Array;
            ++i;
            Space();
            if (i < s.size() && s[i] == ']') {
                ++i;
            } else {
                for (;;) {
                    Value item;
                    if (!Parse(item)) return false;
                    v.items.push_back(std::move(item));
                    Space();
                    if (i < s.size() && s[i] == ',') {
                        ++i;
                        continue;
                    }
                    if (i < s.size() && s[i] == ']') {
                        ++i;
                        break;
                    }
                    return false;
                }
            }
        } else if (c == '"') {
            v.type = Value::String;
            ok = String(v.string);
        } else if (Literal("true")) {
            v.type = Value::Bool;
            v.boolean = true;
        } else if (Literal("false")) {
            v.type = Value::Bool;
        } else if (Literal("null")) {
            v.type = Value::Null;
        } else {
            size_t start = i;
            while (i < s.size() && (strchr("+-.eE", s[i]) || (s[i] >= '0' && s[i] <= '9'))) ++i;
            if (i == start) return false;
            v.type = Value::Number;
            v.number = strtod(std::string(s.substr(start, i - start)).c_str(), nullptr);
        }
        --depth;
        return ok;
    }
};

const Value& NullValue() {
    static const Value v;
    return v;
}

}  // namespace

const Value& Value::operator[](std::string_view key) const {
    for (auto& [k, v] : members)
        if (k == key) return v;
    return NullValue();
}

std::string Value::Str(std::string_view key) const {
    const Value& v = (*this)[key];
    return v.type == String ? v.string : std::string();
}

double Value::Num(std::string_view key) const {
    const Value& v = (*this)[key];
    return v.type == Number ? v.number : 0;
}

bool Value::Flag(std::string_view key) const {
    const Value& v = (*this)[key];
    return v.type == Bool && v.boolean;
}

bool Parse(std::string_view text, Value& out) {
    Parser p{text};
    out = Value{};
    if (!p.Parse(out)) return false;
    p.Space();
    return p.i == text.size();
}

}  // namespace launcher::json
