#include "Json.h"

#include <cmath>
#include <cstdio>
#include <sstream>

namespace json {

Value Value::boolean(bool b)
{
    Value v;
    v.k_ = Kind::Bool;
    v.b_ = b;
    return v;
}
Value Value::number(double n)
{
    Value v;
    v.k_ = Kind::Number;
    v.n_ = n;
    return v;
}
Value Value::integer(long long n)
{
    Value v = number(double(n));
    v.isInt_ = true;
    return v;
}
Value Value::string(std::string s)
{
    Value v;
    v.k_ = Kind::String;
    v.s_ = std::move(s);
    return v;
}
Value Value::array()
{
    Value v;
    v.k_ = Kind::Array;
    return v;
}
Value Value::object()
{
    Value v;
    v.k_ = Kind::Object;
    return v;
}

Value& Value::push(Value v)
{
    arr_.push_back(std::move(v));
    return *this;
}

Value& Value::set(const std::string& key, Value v)
{
    for (auto& kv : obj_) {
        if (kv.first == key) {
            kv.second = std::move(v);
            return *this;
        }
    }
    obj_.emplace_back(key, std::move(v));
    return *this;
}

bool Value::has(const std::string& key) const
{
    for (const auto& kv : obj_)
        if (kv.first == key) return true;
    return false;
}

static std::string quote(const std::string& s)
{
    std::string o = "\"";
    for (unsigned char ch : s) {
        switch (ch) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (ch < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", ch);
                o += buf;
            } else {
                o += char(ch); // UTF-8 passes through
            }
        }
    }
    return o + "\"";
}

std::string Value::dump(int indent) const
{
    const std::string pad(std::size_t(indent) * 2, ' ');
    const std::string pad2(std::size_t(indent + 1) * 2, ' ');
    switch (k_) {
    case Kind::Null: return "null";
    case Kind::Bool: return b_ ? "true" : "false";
    case Kind::Number: {
        if (isInt_ || std::fabs(n_ - std::round(n_)) < 1e-9) {
            std::ostringstream o;
            o << static_cast<long long>(std::llround(n_));
            return o.str();
        }
        std::ostringstream o;
        o.setf(std::ios::fixed);
        o.precision(4);
        o << n_;
        std::string s = o.str();
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s;
    }
    case Kind::String: return quote(s_);
    case Kind::Array: {
        if (arr_.empty()) return "[]";
        std::string o = "[\n";
        for (std::size_t i = 0; i < arr_.size(); ++i)
            o += pad2 + arr_[i].dump(indent + 1) + (i + 1 < arr_.size() ? ",\n" : "\n");
        return o + pad + "]";
    }
    case Kind::Object: {
        if (obj_.empty()) return "{}";
        std::string o = "{\n";
        for (std::size_t i = 0; i < obj_.size(); ++i)
            o += pad2 + quote(obj_[i].first) + ": " + obj_[i].second.dump(indent + 1)
               + (i + 1 < obj_.size() ? ",\n" : "\n");
        return o + pad + "}";
    }
    }
    return "null";
}

Value strOrNull(const std::string& s) { return s.empty() ? Value::null() : Value::string(s); }

} // namespace json
