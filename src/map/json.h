#pragma once
// Tiny JSON reader for glTF headers: full JSON grammar, depth-limited, no exceptions.
#include <string>
#include <utility>
#include <vector>

namespace json {
struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    double num = 0; bool b = false; std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;
    const Value* get(const char* key) const;                 // object member or nullptr
    const Value* at(size_t i) const { return type == Array && i < arr.size() ? &arr[i] : nullptr; }
    size_t size() const { return type == Array ? arr.size() : type == Object ? obj.size() : 0; }
    double number(double def = 0) const { return type == Number ? num : def; }
    int integer(int def = -1) const { return type == Number ? int(num) : def; }
    const std::string& string() const { return str; }
    // Convenience: member lookups with defaults.
    double num_(const char* k, double d = 0) const { const Value* v = get(k); return v ? v->number(d) : d; }
    int int_(const char* k, int d = -1) const { const Value* v = get(k); return v ? v->integer(d) : d; }
    std::string str_(const char* k) const { const Value* v = get(k); return v && v->type == String ? v->str : std::string(); }
};
bool parse(const char* text, size_t len, Value& out, std::string* err = nullptr);
}
