// A 120-line JSON writer. Enough to emit spec/ui-spec.json and
// spec/tokens.json deterministically, and not one feature more -- the app reads
// these with QJsonDocument, so nothing here needs to parse.
#ifndef PAGEDESIGNER_JSON_H
#define PAGEDESIGNER_JSON_H

#include <string>
#include <utility>
#include <vector>

namespace json {

class Value {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Value() = default;
    static Value null() { return Value(); }
    static Value boolean(bool b);
    static Value number(double n);
    static Value integer(long long n);
    static Value string(std::string s);
    static Value array();
    static Value object();

    // Arrays and objects are built by appending; key order is insertion order,
    // so a diff of the emitted file tracks a diff of the markdown.
    Value& push(Value v);
    Value& set(const std::string& key, Value v);
    bool has(const std::string& key) const;

    Kind kind() const { return k_; }
    std::string dump(int indent = 0) const;

private:
    Kind k_ = Kind::Null;
    bool b_ = false;
    double n_ = 0;
    bool isInt_ = false;
    std::string s_;
    std::vector<Value> arr_;
    std::vector<std::pair<std::string, Value>> obj_;
};

// Convenience: a JSON string, or null when the input is empty.
Value strOrNull(const std::string& s);

} // namespace json

#endif
