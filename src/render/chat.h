#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <string>
#include <vector>

class Chat {
public:
    enum class Key { None, Send, Close };

    bool isOpen() const {
        return open_;
    }

    void add(const std::string &text, SDL_Color c = {255, 255, 255, 255}) {
        lines_.push_back({text, c, 0.f});
        if (lines_.size() > 100) {
            lines_.erase(lines_.begin());
        }
    }

    void clear() {
        lines_.clear();
    }

    void openBox() {
        open_ = true;
        input_.clear();
        scroll_ = 0;
        hist_ = -1;
        justOpened_ = true;
    }

    void closeBox() {
        open_ = false;
        input_.clear();
    }

    void update(float dt) {
        for (Line &l : lines_) {
            l.age += dt;
        }
    }

    void onText(const char *t) {
        if (!open_ || !t) {
            return;
        }
        if (justOpened_) {
            justOpened_ = false;
            if ((t[0] == 't' || t[0] == 'T') && !t[1]) {
                return;
            }
        }
        for (; *t; ++t) {
            const unsigned char c = (unsigned char)*t;
            if (c >= 32 && c < 127 && input_.size() < 100) {
                input_ += char(c);
            }
        }
    }

    Key onKey(SDL_Scancode sc) {
        justOpened_ = false;
        if (sc == SDL_SCANCODE_ESCAPE) {
            closeBox();
            return Key::Close;
        }
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
            sent_ = input_;
            if (!input_.empty()) {
                if (history_.empty() || history_.back() != input_) {
                    history_.push_back(input_);
                }
                if (history_.size() > 50) {
                    history_.erase(history_.begin());
                }
            }
            closeBox();
            return Key::Send;
        }
        if (sc == SDL_SCANCODE_BACKSPACE && !input_.empty()) {
            input_.pop_back();
        } else if (sc == SDL_SCANCODE_UP && !history_.empty()) {
            hist_ = hist_ < 0 ? int(history_.size()) - 1 : std::max(0, hist_ - 1);
            input_ = history_[size_t(hist_)];
        } else if (sc == SDL_SCANCODE_DOWN && hist_ >= 0) {
            ++hist_;
            if (hist_ >= int(history_.size())) {
                hist_ = -1;
                input_.clear();
            } else {
                input_ = history_[size_t(hist_)];
            }
        } else if (sc == SDL_SCANCODE_PAGEUP) {
            scroll_ += 19;
        } else if (sc == SDL_SCANCODE_PAGEDOWN) {
            scroll_ = std::max(0, scroll_ - 19);
        }
        return Key::None;
    }

    void wheel(float dy) {
        scroll_ = std::max(0, scroll_ + int(dy * 3));
    }

    std::string takeSent() {
        std::string s;
        s.swap(sent_);
        return s;
    }

    bool hit(float x, float y) const {
        return x >= box_.x && x <= box_.x + box_.w && y >= box_.y && y <= box_.y + box_.h;
    }

    void draw(SDL_Renderer *r, int w, int h) {
        const int sc = std::clamp(h / 360, 1, 3);
        const float S = float(sc), lh = 9.f * S;
        const int cols = std::clamp(int((float(w) * .6f) / (8.f * S)), 20, 70);
        const float cw = float(cols) * 8.f * S + 4.f * S, x0 = 2.f * S;

        struct Row {
            std::string t;
            SDL_Color c;
            float age;
        };

        std::vector<Row> rows;
        for (const Line &l : lines_) {
            if (!open_ && l.age > 10.f) {
                continue;
            }
            size_t p = 0;
            do {
                size_t n = std::min<size_t>(size_t(cols), l.text.size() - p);
                if (p + n < l.text.size()) {
                    const size_t sp = l.text.rfind(' ', p + n);
                    if (sp != std::string::npos && sp > p) {
                        n = sp - p;
                    }
                }
                rows.push_back({l.text.substr(p, n), l.c, l.age});
                p += n;
                while (p < l.text.size() && l.text[p] == ' ') {
                    ++p;
                }
            } while (p < l.text.size());
        }
        const int maxRows = open_ ? 20 : 10, total = int(rows.size());
        scroll_ = std::min(scroll_, std::max(0, total - maxRows));
        const int last = total - scroll_, first = std::max(0, last - maxRows);
        const float bottom = float(h) - (open_ ? 16.f : 20.f) * S;
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        for (int i = first; i < last; ++i) {
            float a = 1.f;
            if (!open_) {
                a = std::clamp((10.f - rows[size_t(i)].age) / 1.f, 0.f, 1.f);
            }
            if (a <= 0.f) {
                continue;
            }
            const float y = bottom - float(last - i) * lh;
            put(r, rows[size_t(i)].t, x0 + 2.f * S, y + 0.5f * S, S, rows[size_t(i)].c, a);
        }
        const int shown = last - first;
        box_ = shown > 0 ? SDL_FRect{x0, bottom - float(shown) * lh, cw, float(shown) * lh}
                         : SDL_FRect{-1.f, -1.f, 0.f, 0.f};
        if (open_) {
            const float by = float(h) - 14.f * S;
            std::string shown = input_;
            const size_t cap = size_t(std::max(1.f, (float(w) - 12.f * S) / (8.f * S)) - 1);
            if (shown.size() > cap) {
                shown = shown.substr(shown.size() - cap);
            }
            blink_ = int(float(SDL_GetTicks()) / 300.f) & 1;
            put(r,
                shown + (blink_ ? "_" : ""),
                4.f * S,
                by + 2.f * S,
                S,
                {255, 255, 255, 255},
                1.f);
            box_.h = float(h) - box_.y;
        }
    }

private:
    struct Line {
        std::string text;
        SDL_Color c;
        float age;
    };

    static void
    put(SDL_Renderer *r, const std::string &s, float x, float y, float k, SDL_Color c, float a) {
        SDL_SetRenderScale(r, k, k);
        SDL_SetRenderDrawColor(r, 0, 0, 0, Uint8(200 * a));
        SDL_RenderDebugText(r, std::floor(x / k) + 1.f, std::floor(y / k) + 1.f, s.c_str());
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, Uint8(255 * a));
        SDL_RenderDebugText(r, std::floor(x / k), std::floor(y / k), s.c_str());
        SDL_SetRenderScale(r, 1.f, 1.f);
    }

    std::vector<Line> lines_;
    std::vector<std::string> history_;
    std::string input_, sent_;
    bool open_ = false, justOpened_ = false;
    int scroll_ = 0, hist_ = -1, blink_ = 0;
    SDL_FRect box_{0, 0, 0, 0};
};
