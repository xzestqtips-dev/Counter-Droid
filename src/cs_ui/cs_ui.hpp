// cs_ui: loads the ORIGINAL CS 1.6 VGUI2 .res menu files (GameMenu.res, UI/*.res,
// ClientScheme.res, cstrike_english.txt) and turns them into a laid-out widget tree.
// Renderer-agnostic: you supply a Renderer (SDL3 / SDL_GPU / whatever) and a command callback.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace csui {

// ---------- KeyValues ----------
struct KV {
    std::string key, value;
    bool section = false;
    std::vector<KV> kids;
    const KV* find(const std::string& k) const;                // case-insensitive
    std::string str(const std::string& k, const std::string& def = "") const;
    int num(const std::string& k, int def = 0) const;
};
bool ParseKV(const std::string& text, KV& root);              // root.kids = top-level entries

// ---------- file access (override on Android to use SDL_LoadFile / AAssetManager) ----------
using ReadFn = std::function<bool(const std::string& path, std::string& out)>;
void SetReadFn(ReadFn fn);
bool ReadFile(const std::string& path, std::string& out);      // case-insensitive path resolve
std::string ResolvePath(const std::string& path);              // "" if not found

// ---------- scheme + localization ----------
struct Color { uint8_t r = 255, g = 255, b = 255, a = 255; };
struct Rect  { float x = 0, y = 0, w = 0, h = 0; };

class Scheme {
public:
    bool Load(const std::string& path);                        // resource/ClientScheme.res
    Color GetColor(const std::string& name, Color def = {}) const;
    int FontTall(const std::string& font, int screenH) const;  // picks the "yres" bucket
private:
    std::map<std::string, Color> colors_;
    KV fonts_;
};

class Localizer {
public:
    bool Load(const std::string& path);                        // resource/cstrike_english.txt (UTF-16LE ok)
    std::string Get(const std::string& token) const;           // "#Cstrike_Famas" or "Cstrike_Famas"
    std::string Resolve(const std::string& s) const;           // returns s unchanged if not a token
    void AddFallbacks();                                       // GameUI_* tokens (live in GameUI.dll, not cstrike_*.txt)
private:
    std::map<std::string, std::string> tokens_;
};

// ---------- widgets ----------
enum class Align { West, Center, East };

struct Widget {
    std::string type, name, text, command, font, image;
    int cost = 0;
    char hotkey = 0;                  // from '&1' mnemonic in labels (buy/team/class menus)
    bool visible = true, enabled = true, bright = false, hasCost = false;
    bool hover = false, down = false;
    Align align = Align::West;
    Rect local;                       // virtual 640x480 units, relative to parent origin
    Rect abs;                         // virtual units, absolute
    Rect screen;                      // pixels
    int fontPx = 14;
    std::vector<Widget> kids;

    // ---- interactive controls (Options / Create Game dialogs) ----
    // type: "CheckButton", "Slider", "ComboBox", "TextEntry", "TabButton"
    std::string cvar;                 // console variable this control edits ("" = none)
    std::string onVal = "1", offVal = "0";   // CheckButton values sent for checked / unchecked
    std::string entry, initial;       // TextEntry text; value when the dialog was loaded / last applied
    float val = 0, vmin = 0, vmax = 1, step = 0;   // Slider (step 0 = continuous)
    bool checked = false;             // CheckButton state; TabButton: is the active tab
    bool pct = false;                 // Slider shows 0..1 as 0..100%
    bool numeric = false, mask = false;   // TextEntry: digits only / show '*'
    bool focus = false, open = false, outline = false, gameui = false;   // gameui: drawn in the olive GameUI palette   // outline: draw a border on a Button
    int sel = 0, maxLen = 64, tab = -1;   // ComboBox selection; TextEntry limit; page tab this belongs to (-1 = all)
    std::vector<std::pair<std::string, std::string>> items;   // ComboBox: (label, value)

    bool Clickable() const { return enabled && visible && !command.empty() &&
                                    (type == "Button" || type == "MouseOverPanelButton"); }
    bool Interactive() const {
        return Clickable() || (enabled && visible && (type == "CheckButton" || type == "Slider" || type == "ComboBox" ||
                                                      type == "TextEntry" || type == "TabButton"));
    }
};

struct Action {
    // Submit: an Options / Create Game dialog button. cmd = "apply" | "ok" | "start", values = cvar/value pairs.
    //   Options: values holds only the cvars that changed since load / last Apply. Create Game: all of them.
    //   "ok" is followed by a Close action.
    enum Kind { Engine, OpenPanel, Close, Submit } kind = Engine;
    std::vector<std::pair<std::string, std::string>> values;
    std::string cmd;                  // raw command from the .res ("famas", "jointeam 1", "ResumeGame", ...)
    std::string panel;                // for OpenPanel: "Resource/UI/BuyRifles.res"
    int cost = 0;                     // >0 for buy items
    bool isBuyItem = false;
};

class Renderer {
public:
    virtual ~Renderer() {}
    virtual void FillRect(const Rect& px, Color c) = 0;
    virtual void StrokeRect(const Rect& px, Color c) = 0;
    virtual void DrawText(const std::string& utf8, const Rect& px, Align a, Color c, int fontPx) = 0;
    virtual void DrawImage(const std::string& path, const Rect& px) = 0;   // path like "gfx/vgui/famas.tga"
    virtual bool ImageSize(const std::string&, int&, int&) { return false; }  // optional: lets the info panel keep aspect
};

using CvarGetFn = std::function<std::string(const std::string& name)>;   // "" if the cvar is unknown

struct Context {
    Scheme scheme;
    Scheme gameui;                    // optional resource/SourceScheme.res (platform/resource): colors of the Options-style dialogs
    Localizer loc;
    std::string root = "cstrike/";    // folder that contains resource/
    bool classicWindows = false;      // false = olive CS 1.6 GameUI look (default); true = classic Windows window look
    float menuPitch = 15;             // main menu line spacing in 640x480 units (original ~13; raise to 26-30 for fat fingers)
    CvarGetFn cvarGet;                // optional: current cvar values, used to fill the Options / Create Game dialogs
    bool Init(const std::string& gameRoot, const std::string& language = "english");
};

class Page {
public:
    // resPath e.g. "Resource/UI/Teammenu.res". If the file is missing, tries _CT / _TER suffix using teamSuffix.
    bool Load(Context& ctx, const std::string& resPath, const std::string& teamSuffix = "");
    // Build the main menu from GameMenu.res (placement is ours; GameUI.dll hardcodes it).
    bool LoadGameMenu(Context& ctx, bool inGame, bool singlePlayer = false, bool uppercase = false);
    bool LoadBackground(Context& ctx);          // resource/BackgroundLayout.txt tile map (auto-called by LoadGameMenu)

    // ---- dialogs (not .res files in CS 1.6: GameUI.dll builds them in code, so we do too) ----
    // Options: tabs Mouse / Audio / Video / Voice / Advanced. Values come from ctx.cvarGet.
    bool LoadOptions(Context& ctx);
    // Create Server: tabs Game (name, map, [mode], max players, password) and Bots (count, difficulty, team, ...).
    // maps: map names. modes: optional (label, value) pairs, sent as cvar "gamemode". Map "< Random Map >" has value "random".
    bool LoadCreateGame(Context& ctx, const std::vector<std::string>& maps,
                        const std::vector<std::pair<std::string, std::string>>& modes = {});
    // text entry (on-screen keyboard / SDL_EVENT_TEXT_INPUT). All return false if no text box has focus.
    bool WantsText() const { return focus_ != nullptr; }   // start/stop SDL text input from this
    bool Text(const std::string& utf8);
    bool Backspace();
    bool Enter();                                // closes the keyboard focus
    void Wheel(int notches);                     // mouse wheel over an open dropdown (positive = up)
    void SetTab(int tab);
    int ActiveTab() const { return activeTab_; }
    // current control values; changedOnly = only cvars that differ from load / last Apply
    std::vector<std::pair<std::string, std::string>> Values(bool changedOnly = false) const;

    void Layout(int screenW, int screenH);       // 640x480 virtual space, scaled by height, centered
    void Draw(Renderer& r) const;                // background (main menu), widgets, buy ItemInfo panel
    void SetMoney(int money);                    // greys buy items you can't afford
    // pointer: returns true if consumed. onAction fires on release over a clickable widget.
    // Call it with pressed=true on touch-down AND on every move while the finger is down (sliders and
    // dropdown scrolling need the moves), then pressed=false on release.
    bool Pointer(float px, float py, bool pressed, const std::function<void(const Action&)>& onAction);

    bool Key(char c, const std::function<void(const Action&)>& onAction);   // '1'..'9','0' hotkeys
    const Widget& Root() const { return root_; }
private:
    void Reset();
    bool ComboPointer(float px, float py, bool pressed);
    void SetSliderFromX(Widget& w, float px);
    Rect ComboList(const Widget& c, int& visibleRows) const;
    void DrawComboList(Renderer& r) const;
    Context* ctx_ = nullptr;
    Widget root_;
    int activeTab_ = 0;
    bool isDown_ = false, changedOnly_ = false, dragging_ = false;
    float dragX_ = 0, dragY_ = 0;
    Widget* focus_ = nullptr;
    Widget* openCombo_ = nullptr;
    int comboTop_ = 0, comboHover_ = -1;
    bool comboDown_ = false, comboMoved_ = false, comboStartInside_ = false;
    float comboY_ = 0, comboAccum_ = 0, comboTravel_ = 0;
    int sw_ = 0, sh_ = 0;
    Widget* downOn_ = nullptr;
    bool menuMode_ = false;
    const Widget* hov_ = nullptr;      // hovered buy item -> shown in the ItemInfo panel
    struct Tile { std::string path; float x, y; };
    std::vector<Tile> bg_; float bgW_ = 1280, bgH_ = 1024;
};

// Main menu + modal dialogs. NEW GAME / CREATE SERVER (OpenCreateMultiplayerGameDialog) and OPTIONS (OpenOptionsDialog)
// open the dialogs by themselves; everything else is passed to your onAction (Engine commands like "Quit",
// Submit from the dialogs with the cvar values, ...). Close from a dialog just closes it and is not forwarded.
class MainMenu {
public:
    bool Init(Context& ctx, bool inGame = false, bool singlePlayer = false, bool uppercase = false);
    void SetMaps(std::vector<std::string> maps) { maps_ = std::move(maps); }
    void SetModes(std::vector<std::pair<std::string, std::string>> modes) { modes_ = std::move(modes); }
    void Layout(int w, int h);
    void Draw(Renderer& r) const;
    bool Pointer(float x, float y, bool pressed, const std::function<void(const Action&)>& onAction);
    bool DialogOpen() const { return dialog_ != nullptr; }
    void CloseDialog() { dialog_.reset(); }
    // ESC / back button: closes the open dialog and returns true. false = no dialog was open, so the host decides
    // (in-game: hide the ESC menu = resume; main menu: usually nothing).
    bool Back();
    bool InGame() const { return inGame_; }
    // text input / wheel go to the open dialog
    bool WantsText() const { return dialog_ && dialog_->WantsText(); }
    bool Text(const std::string& s) { return dialog_ && dialog_->Text(s); }
    bool Backspace() { return dialog_ && dialog_->Backspace(); }
    bool Enter() { return dialog_ && dialog_->Enter(); }
    void Wheel(int n) { if (dialog_) dialog_->Wheel(n); }
    Page& Main() { return main_; }
private:
    Context* ctx_ = nullptr;
    Page main_;
    std::unique_ptr<Page> dialog_;
    std::vector<std::string> maps_;
    std::vector<std::pair<std::string, std::string>> modes_;
    int sw_ = 0, sh_ = 0;
    bool inGame_ = false;
};

// In-game VGUI menus: team menu -> class menu, and the buy menu (MainBuyMenu -> BuyRifles... ), from the real .res files.
// Handles page navigation, team suffixes (_CT / _TER), money, number hotkeys and the original close rules; your onAction
// only receives engine commands: "jointeam N", "joinclass N", buy items (a.isBuyItem, a.cmd = "famas"...), "autobuy", "rebuy"...
//   jointeam 1/2 -> class menu opens by itself;  jointeam 5/6 (auto / spectate), joinclass, buying an item, autobuy/rebuy -> menu closes.
class InGameMenus {
public:
    bool Init(Context& ctx) { ctx_ = &ctx; stack_.clear(); return true; }
    void SetTeam(int team) { team_ = team; }          // 1 = Terrorist, 2 = Counter-Terrorist (others: no team suffix)
    void SetMoney(int money);                         // greys items you can't afford (also applied to pages opened later)
    bool ShowTeamMenu() { return Open("Resource/UI/Teammenu.res"); }
    bool ShowClassMenu() { return Open("Resource/UI/Classmenu.res"); }   // loads Classmenu_CT / Classmenu_TER for the current team
    bool ShowBuyMenu() { return Open("Resource/UI/MainBuyMenu.res"); }
    void Close() { stack_.clear(); }
    bool IsOpen() const { return !stack_.empty(); }
    bool Back();                                      // ESC / back button: one level up, closes at the top. false if nothing was open
    void Layout(int w, int h);
    void Draw(Renderer& r) const { if (!stack_.empty()) stack_.back()->Draw(r); }
    // While open these consume all input (return true) so the game doesn't also shoot / look.
    bool Pointer(float x, float y, bool pressed, const std::function<void(const Action&)>& onAction);
    bool Key(char c, const std::function<void(const Action&)>& onAction);   // '1'..'9','0' hotkeys
private:
    bool Open(const std::string& res);
    bool Push(const std::string& res);
    void Handle(const std::vector<Action>& acts, const std::function<void(const Action&)>& onAction);
    Context* ctx_ = nullptr;
    std::vector<std::unique_ptr<Page>> stack_;
    int team_ = 0, money_ = 0, sw_ = 1280, sh_ = 720;
};

} // namespace csui
