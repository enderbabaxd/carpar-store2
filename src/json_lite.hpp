#pragma once
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace json_lite {

struct Value;
using Object = std::map<std::string, Value>;
using Array = std::vector<Value>;

struct Value {
    using Variant = std::variant<std::nullptr_t, bool, double, std::string, Array, Object>;
    Variant data;

    Value() : data(nullptr) {}
    explicit Value(std::nullptr_t) : data(nullptr) {}
    explicit Value(bool b) : data(b) {}
    explicit Value(double d) : data(d) {}
    explicit Value(std::string s) : data(std::move(s)) {}
    explicit Value(Array a) : data(std::move(a)) {}
    explicit Value(Object o) : data(std::move(o)) {}

    bool isObject() const { return std::holds_alternative<Object>(data); }
    bool isArray() const { return std::holds_alternative<Array>(data); }
    bool isString() const { return std::holds_alternative<std::string>(data); }
    bool isNumber() const { return std::holds_alternative<double>(data); }

    std::string asString(const std::string& fallback = "") const {
        if (auto* p = std::get_if<std::string>(&data)) return *p;
        return fallback;
    }

    double asNumber(double fallback = 0.0) const {
        if (auto* p = std::get_if<double>(&data)) return *p;
        return fallback;
    }

    const Array& asArray() const {
        static const Array empty;
        if (auto* p = std::get_if<Array>(&data)) return *p;
        return empty;
    }

    const Object& asObject() const {
        static const Object empty;
        if (auto* p = std::get_if<Object>(&data)) return *p;
        return empty;
    }

    const Value& operator[](const std::string& key) const {
        static const Value nullVal;
        if (auto* p = std::get_if<Object>(&data)) {
            auto it = p->find(key);
            if (it != p->end()) return it->second;
        }
        return nullVal;
    }
};

class Parser {
    const std::string& src_;
    size_t pos_ = 0;

    void skipWs() {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
    }

    char peek() {
        skipWs();
        return pos_ < src_.size() ? src_[pos_] : '\0';
    }

    std::string parseString() {
        if (src_[pos_] != '"') throw std::runtime_error("Expected string");
        ++pos_;
        std::string out;
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return out;
            if (c == '\\' && pos_ < src_.size()) {
                char esc = src_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("Unterminated string");
    }

    Value parseNumber() {
        size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        while (pos_ < src_.size() && (std::isdigit(static_cast<unsigned char>(src_[pos_])) || src_[pos_] == '.')) {
            ++pos_;
        }
        return Value(std::stod(src_.substr(start, pos_ - start)));
    }

    Value parseArray() {
        ++pos_; // '['
        Array arr;
        if (peek() == ']') { ++pos_; return Value(std::move(arr)); }
        while (pos_ < src_.size()) {
            arr.push_back(parseValue());
            char next = peek();
            if (next == ',') { ++pos_; continue; }
            if (next == ']') { ++pos_; break; }
            throw std::runtime_error("Invalid array");
        }
        return Value(std::move(arr));
    }

    Value parseObject() {
        ++pos_; // '{'
        Object obj;
        if (peek() == '}') { ++pos_; return Value(std::move(obj)); }
        while (pos_ < src_.size()) {
            skipWs();
            std::string key = parseString();
            if (peek() != ':') throw std::runtime_error("Expected ':'");
            ++pos_;
            obj[std::move(key)] = parseValue();
            char next = peek();
            if (next == ',') { ++pos_; continue; }
            if (next == '}') { ++pos_; break; }
            throw std::runtime_error("Invalid object");
        }
        return Value(std::move(obj));
    }

public:
    explicit Parser(const std::string& src) : src_(src) {}

    Value parseValue() {
        char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return Value(parseString());
        if (c == 't' && src_.compare(pos_, 4, "true") == 0) { pos_ += 4; return Value(true); }
        if (c == 'f' && src_.compare(pos_, 5, "false") == 0) { pos_ += 5; return Value(false); }
        if (c == 'n' && src_.compare(pos_, 4, "null") == 0) { pos_ += 4; return Value(nullptr); }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber();
        throw std::runtime_error("Unexpected JSON token");
    }
};

inline Value parse(const std::string& text) {
    Parser p(text);
    return p.parseValue();
}

} // namespace json_lite
