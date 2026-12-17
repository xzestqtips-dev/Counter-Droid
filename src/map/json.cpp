#include "map/json.h"
#include <cstdlib>
#include <cstring>

namespace json {
const Value *Value::get(const char *key) const {
    if (type != Object) {
        return nullptr;
    }
    for (const auto &kv : obj) {
        if (kv.first == key) {
            return &kv.second;
        }
    }
    return nullptr;
}

namespace {
struct P {
    const char *s;
    const char *e;
    std::string err;

    void ws() {
        while (s < e && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) {
            ++s;
        }
    }

    bool fail(const char *m) {
        if (err.empty()) {
            err = m;
        }
        return false;
    }

    static void utf8(std::string &o, unsigned c) {
        if (c < 0x80) {
            o += char(c);
        } else if (c < 0x800) {
            o += char(0xC0 | (c >> 6));
            o += char(0x80 | (c & 63));
        } else if (c < 0x10000) {
            o += char(0xE0 | (c >> 12));
            o += char(0x80 | ((c >> 6) & 63));
            o += char(0x80 | (c & 63));
        } else {
            o += char(0xF0 | (c >> 18));
            o += char(0x80 | ((c >> 12) & 63));
            o += char(0x80 | ((c >> 6) & 63));
            o += char(0x80 | (c & 63));
        }
    }

    bool hex4(unsigned &c) {
        if (e - s < 4) {
            return fail("bad \\u escape");
        }
        c = 0;
        for (int i = 0; i < 4; ++i) {
            char h = *s++;
            c <<= 4;
            if (h >= '0' && h <= '9') {
                c |= h - '0';
            } else if (h >= 'a' && h <= 'f') {
                c |= h - 'a' + 10;
            } else if (h >= 'A' && h <= 'F') {
                c |= h - 'A' + 10;
            } else {
                return fail("bad \\u escape");
            }
        }
        return true;
    }

    bool str(std::string &o) {
        ++s;
        while (s < e && *s != '"') {
            char c = *s++;
            if (c != '\\') {
                o += c;
                continue;
            }
            if (s >= e) {
                return fail("bad escape");
            }
            char x = *s++;
            switch (x) {
            case '"':
                o += '"';
                break;
            case '\\':
                o += '\\';
                break;
            case '/':
                o += '/';
                break;
            case 'b':
                o += '\b';
                break;
            case 'f':
                o += '\f';
                break;
            case 'n':
                o += '\n';
                break;
            case 'r':
                o += '\r';
                break;
            case 't':
                o += '\t';
                break;
            case 'u': {
                unsigned c1;
                if (!hex4(c1)) {
                    return false;
                }
                if (c1 >= 0xD800 && c1 < 0xDC00 && e - s >= 6 && s[0] == '\\' && s[1] == 'u') {
                    s += 2;
                    unsigned c2;
                    if (!hex4(c2)) {
                        return false;
                    }
                    c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                }
                utf8(o, c1);
                break;
            }
            default:
                return fail("bad escape");
            }
        }
        if (s >= e) {
            return fail("unterminated string");
        }
        ++s;
        return true;
    }

    bool value(Value &v, int depth) {
        if (depth > 64) {
            return fail("nesting too deep");
        }
        ws();
        if (s >= e) {
            return fail("unexpected end");
        }
        char c = *s;
        if (c == '{') {
            v.type = Value::Object;
            ++s;
            ws();
            if (s < e && *s == '}') {
                ++s;
                return true;
            }
            for (;;) {
                ws();
                if (s >= e || *s != '"') {
                    return fail("expected key");
                }
                std::string k;
                if (!str(k)) {
                    return false;
                }
                ws();
                if (s >= e || *s != ':') {
                    return fail("expected ':'");
                }
                ++s;
                v.obj.emplace_back(std::move(k), Value());
                if (!value(v.obj.back().second, depth + 1)) {
                    return false;
                }
                ws();
                if (s < e && *s == ',') {
                    ++s;
                    continue;
                }
                if (s < e && *s == '}') {
                    ++s;
                    return true;
                }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            v.type = Value::Array;
            ++s;
            ws();
            if (s < e && *s == ']') {
                ++s;
                return true;
            }
            for (;;) {
                v.arr.emplace_back();
                if (!value(v.arr.back(), depth + 1)) {
                    return false;
                }
                ws();
                if (s < e && *s == ',') {
                    ++s;
                    continue;
                }
                if (s < e && *s == ']') {
                    ++s;
                    return true;
                }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            v.type = Value::String;
            return str(v.str);
        }
        auto lit = [&](const char *w) {
            size_t n = std::strlen(w);
            if (size_t(e - s) >= n && !std::memcmp(s, w, n)) {
                s += n;
                return true;
            }
            return false;
        };
        if (lit("true")) {
            v.type = Value::Bool;
            v.b = true;
            return true;
        }
        if (lit("false")) {
            v.type = Value::Bool;
            v.b = false;
            return true;
        }
        if (lit("null")) {
            v.type = Value::Null;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            char buf[64];
            size_t n = 0;
            while (s < e && n < 63 && (std::strchr("+-.eE", *s) || (*s >= '0' && *s <= '9'))) {
                buf[n++] = *s++;
            }
            buf[n] = 0;
            char *end = nullptr;
            v.num = std::strtod(buf, &end);
            if (end != buf + n) {
                return fail("bad number");
            }
            v.type = Value::Number;
            return true;
        }
        return fail("unexpected character");
    }
};
} // namespace

bool parse(const char *text, size_t len, Value &out, std::string *err) {
    P p{text, text + len, {}};
    out = Value();
    bool ok = p.value(out, 0);
    if (ok) {
        p.ws();
        if (p.s != p.e) {
            ok = p.fail("trailing data");
        }
    }
    if (!ok && err) {
        *err = "json: " + p.err;
    }
    return ok;
}
} // namespace json
