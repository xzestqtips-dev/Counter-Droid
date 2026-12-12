#include "render/retro_ui.h"
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

namespace retro {
namespace {
struct Entry { const char* name; SDL_Color* c; SDL_Color def; };
std::vector<Entry>& table() {
    static std::vector<Entry> t;
    if (t.empty()) {
        for (const Entry& e : std::initializer_list<Entry>{
            {"win", &kWin, kWin}, {"win_light", &kWinLite, kWinLite}, {"win_dark", &kWinDark, kWinDark}, {"well", &kWell, kWell},
            {"bar", &kBar, kBar}, {"select", &kSel, kSel}, {"text", &kOrange, kOrange}, {"text_bright", &kBright, kBright},
            {"text_dim", &kDim, kDim}, {"red", &kRed, kRed}, {"green", &kGreen, kGreen}, {"blue", &kBlue, kBlue},
            {"shade", &kShade, kShade}, {"outline", &kOutline, kOutline}, {"inset", &kInset, kInset}, {"disabled", &kDisabled, kDisabled},
            {"well_dark", &kWellDark, kWellDark}, {"rule", &kRule, kRule}, {"cell", &kCell, kCell}, {"tooltip", &kTip, kTip}})
            t.push_back(e);
    }
    return t;
}
bool parseColor(const std::vector<std::string>& v, SDL_Color& out) {
    auto clamp = [](long x) { return (unsigned char)(x < 0 ? 0 : x > 255 ? 255 : x); };
    if (v.size() == 1 && v[0].size() >= 7 && v[0][0] == '#') {                       // #RRGGBB or #RRGGBBAA
        const std::string h = v[0].substr(1);
        if ((h.size() != 6 && h.size() != 8) || h.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
        auto b = [&](size_t i) { return (unsigned char)std::strtol(h.substr(i, 2).c_str(), nullptr, 16); };
        out = SDL_Color{b(0), b(2), b(4), h.size() == 8 ? b(6) : out.a};
        return true;
    }
    if (v.size() != 3 && v.size() != 4) return false;
    long n[4] = {0, 0, 0, out.a};
    for (size_t i = 0; i < v.size(); ++i) { char* end = nullptr; n[i] = std::strtol(v[i].c_str(), &end, 10); if (end == v[i].c_str() || *end) return false; }
    out = SDL_Color{clamp(n[0]), clamp(n[1]), clamp(n[2]), clamp(n[3])};
    return true;
}
}  // namespace

void resetTheme() { for (const Entry& e : table()) *e.c = e.def; }

int loadTheme(const std::string& text) {
    int set = 0; std::istringstream in(text); std::string line;
    while (std::getline(in, line)) {
        const size_t st = line.find_first_not_of(" \t\r");
        if (st == std::string::npos || line[st] == '#' || line.compare(st, 2, "//") == 0) continue;
        // CS 1.6 cfg style:  name "R G B A"   // comment   (quotes optional, '#' and '//' comments both work)
        std::string body = line.substr(st);
        bool inq = false; size_t cut = std::string::npos;
        for (size_t i = 0; i < body.size(); ++i) {
            if (body[i] == '"') inq = !inq;
            else if (!inq && (body[i] == '#' ? i > 0 : (body[i] == '/' && i + 1 < body.size() && body[i + 1] == '/'))) { cut = i; break; }
        }
        if (cut != std::string::npos) body.resize(cut);
        for (char& ch : body) if (ch == '"' || ch == ';') ch = ' ';
        std::istringstream ls(body); std::string name, tok; std::vector<std::string> v;
        ls >> name; while (ls >> tok) v.push_back(tok);
        for (char& ch : name) ch = char(std::tolower((unsigned char)ch));
        for (const Entry& e : table()) if (name == e.name) { SDL_Color c = *e.c; if (parseColor(v, c)) { *e.c = c; ++set; } break; }
    }
    return set;
}
}  // namespace retro
