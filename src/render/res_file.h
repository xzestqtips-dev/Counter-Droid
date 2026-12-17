#pragma once
// Based on code from ReGameDLL_CS / cs16-client (Valve, GPL licensed).

#include <SDL3/SDL.h>
#include "platform/gamefs.h"
#include <string>
#include <strings.h>
#include <vector>

namespace res {
struct Node {
    std::string key, value;
    std::vector<Node> kids;

    const Node *find(const char *k) const {
        for (const Node &n : kids) {
            if (!strcasecmp(n.key.c_str(), k)) {
                return &n;
            }
        }
        return nullptr;
    }

    std::string str(const char *k) const {
        const Node *n = find(k);
        return n ? n->value : std::string();
    }

    int num(const char *k) const {
        return SDL_atoi(str(k).c_str());
    }
};

inline int token(const char *&p, const char *e, std::string &out) {
    for (;;) {
        while (p < e && SDL_isspace((unsigned char)*p)) {
            ++p;
        }
        if (p + 1 < e && p[0] == '/' && p[1] == '/') {
            while (p < e && *p != '\n') {
                ++p;
            }
            continue;
        }
        if (p < e && *p == '[') {
            while (p < e && *p != ']' && *p != '\n') {
                ++p;
            }
            if (p < e) {
                ++p;
            }
            continue;
        }
        break;
    }
    if (p >= e) {
        return 0;
    }
    if (*p == '{') {
        ++p;
        return 2;
    }
    if (*p == '}') {
        ++p;
        return 3;
    }
    out.clear();
    if (*p == '"') {
        for (++p; p < e && *p != '"'; ++p) {
            out += *p;
        }
        if (p < e) {
            ++p;
        }
    } else {
        while (p < e && !SDL_isspace((unsigned char)*p) && *p != '{' && *p != '}' && *p != '"') {
            out += *p++;
        }
    }
    return 1;
}

inline void parse(const char *&p, const char *e, Node &into, int depth = 0) {
    std::string t;
    for (;;) {
        int k = token(p, e, t);
        if (k == 0 || k == 3) {
            return;
        }
        Node n;
        if (k == 1) {
            n.key = t;
            k = token(p, e, t);
        }
        if (k == 1) {
            n.value = t;
        } else if (k == 2 && depth < 16) {
            parse(p, e, n, depth + 1);
        } else {
            return;
        }
        into.kids.push_back(std::move(n));
    }
}

inline Node load(const std::string &path) {
    size_t n = 0;
    void *d = gfs::load(path.c_str(), &n);
    if (!d) {
        return {};
    }
    const char *p = static_cast<const char *>(d);
    Node root;
    parse(p, p + n, root);
    SDL_free(d);
    return root.kids.empty() ? Node{} : root.kids[0];
}
} // namespace res
