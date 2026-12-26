#pragma once
// A very small JSON reader and string escaper, enough for talking to Ollama: objects, arrays,
// strings (with \uXXXX escapes), numbers, true, false, null. No external library.
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Value> arr;
    std::map<std::string, Value> obj;

    bool isNull() const { return type == Type::Null; }
    bool isString() const { return type == Type::String; }
    bool isNumber() const { return type == Type::Number; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }
    // a member of an object, or a Null value if there is none
    const Value& operator[](const std::string& key) const {
        static const Value none;
        if (type != Type::Object) return none;
        auto it = obj.find(key);
        return it == obj.end() ? none : it->second;
    }
};

// "a\"b" -> "\"a\\\"b\"" (quotes included)
inline std::string quote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    static const char* hex = "0123456789abcdef";
                    o += "\\u00";
                    o += hex[c >> 4];
                    o += hex[c & 15];
                } else {
                    o += (char)c;
                }
        }
    }
    return o + "\"";
}

namespace detail {
struct Parser {
    const std::string& s;
    size_t i = 0;
    bool ok = true;

    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i; }
    bool eat(char c) { ws(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    bool word(const char* w) {
        size_t n = 0;
        while (w[n]) ++n;
        if (s.compare(i, n, w) != 0) return false;
        i += n;
        return true;
    }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
        else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    }
    unsigned hex4() {
        if (i + 4 > s.size()) { ok = false; return 0; }
        unsigned v = (unsigned)std::strtoul(s.substr(i, 4).c_str(), nullptr, 16);
        i += 4;
        return v;
    }
    std::string string() {
        std::string o;
        if (!eat('"')) { ok = false; return o; }
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) break;
            char e = s[i++];
            switch (e) {
                case 'n': o += '\n'; break;
                case 't': o += '\t'; break;
                case 'r': o += '\r'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        const unsigned lo = hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(o, cp);
                    break;
                }
                default: o += e;  // \" \\ \/
            }
        }
        if (i >= s.size()) { ok = false; return o; }
        ++i;  // closing quote
        return o;
    }
    Value value(int depth) {
        Value v;
        ws();
        if (depth > 64 || i >= s.size()) { ok = false; return v; }
        const char c = s[i];
        if (c == '{') {
            ++i;
            v.type = Value::Type::Object;
            if (eat('}')) return v;
            do {
                ws();
                const std::string k = string();
                if (!ok || !eat(':')) { ok = false; return v; }
                v.obj[k] = value(depth + 1);
                if (!ok) return v;
            } while (eat(','));
            if (!eat('}')) ok = false;
        } else if (c == '[') {
            ++i;
            v.type = Value::Type::Array;
            if (eat(']')) return v;
            do {
                v.arr.push_back(value(depth + 1));
                if (!ok) return v;
            } while (eat(','));
            if (!eat(']')) ok = false;
        } else if (c == '"') {
            v.type = Value::Type::String;
            v.str = string();
        } else if (word("true")) { v.type = Value::Type::Bool; v.b = true; }
        else if (word("false")) { v.type = Value::Type::Bool; }
        else if (word("null")) {}
        else {
            char* end = nullptr;
            v.num = std::strtod(s.c_str() + i, &end);
            if (end == s.c_str() + i) { ok = false; return v; }
            v.type = Value::Type::Number;
            i = end - s.c_str();
        }
        return v;
    }
};
}  // namespace detail

// false if the text is not valid JSON (trailing text after the value is allowed)
inline bool parse(const std::string& text, Value& out) {
    detail::Parser p{text};
    out = p.value(0);
    return p.ok;
}

}  // namespace json
