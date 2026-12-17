# cs_ui – real CS 1.6 menus from the original .res files

In Counter-Droid this folder lives at `src/cs_ui/`. To use it: `add_subdirectory(src/cs_ui)` and link `cs_ui` (it is not wired into the build yet).
Copy the real `resource/` folder into your assets as `cstrike/resource/`
(Android: call `csui::SetReadFn()` with an SDL_LoadFile wrapper, since assets are not plain files).

## Use
```cpp
csui::Context ctx;  ctx.Init("cstrike");                 // ClientScheme.res + cstrike_english.txt
csui::Page page;
page.Load(ctx, "Resource/UI/Teammenu.res");              // or MainBuyMenu.res, Classmenu_CT.res ...
page.Layout(screenW, screenH);                           // call again on resize
page.SetMoney(playerMoney);                              // greys unaffordable buy items
// each frame:   page.Draw(myRenderer);
// touch/mouse:  page.Pointer(x, y, isDown, onAction);   // fires on release
// number keys:  page.Key('1', onAction);
```
`onAction(Action)`:
- `OpenPanel` -> `page.Load(ctx, a.panel, team == CT ? "CT" : "TER")` (BuyRifles.res -> BuyRifles_CT.res)
- `Close` -> hide page (vguicancel)
- `Engine` -> send `a.cmd` to your console: `jointeam 1`, `joinclass 3`, `autobuy`, `rebuy`, `primammo`...
  buy items have `a.isBuyItem` + `a.cost`: run your buy logic for `a.cmd` ("famas", "m4a1", ...).

Implement `csui::Renderer` (4 calls: FillRect, StrokeRect, DrawText, DrawImage) on SDL3.
Images are referenced like `gfx/vgui/CS_logo` (load the .tga from your assets).

## New in this version
- Main menu draws the real background (`resource/BackgroundLayout.txt`, 20 tiles of `resource/background/bg_new-N.tga`, stretched
  like the original) and `resource/logo_game.tga`. `LoadGameMenu(ctx, inGame, single, uppercase)`.
- Buy menu hover shows the item panel in the page's own `ItemInfo` rect: picture, name, price, and the real description
  text for equipment. Pictures come from `gfx/vgui/*.tga` (command names are mapped: deagle -> deserteagle.tga, vesthelm -> kevlar_helmet.tga ...).
  Put your vgui folder at `cstrike/gfx/vgui/`. Optionally implement `Renderer::ImageSize` so the picture keeps its exact aspect
  (defaults: 256x64 weapons, 256x128 equipment). Missing images are simply not drawn.
- Team files win: `Load(ctx, "Resource/UI/BuyEquipment.res", "CT")` loads BuyEquipment_CT.res.
- Renderer image paths are relative to the game root and may or may not have an extension; try .tga then .bmp.
- `preview.cpp` + `preview.py` render a page to PNG on a PC for checking layouts (not needed in the game).

## Options and Create Server dialogs
CS 1.6 builds these in GameUI.dll (no .res files), so `cs_ui` builds them in code with the same look. Controls:
CheckButton, Slider (drag), ComboBox (tap to open, drag/wheel to scroll long lists), TextEntry, tabs.
```cpp
ctx.cvarGet = [](const std::string& name) { return myConsole.GetCvarString(name); };   // fills the controls
page.LoadOptions(ctx);                                         // Mouse / Audio / Video / Voice / Multiplayer
page.LoadCreateGame(ctx, {"de_dust2", "de_inferno"}, {{"Classic", "classic"}, {"Deathmatch", "dm"}});
page.Layout(w, h);
// touch: Pointer(x, y, true) on touch-down AND on every move, Pointer(x, y, false) on release
// text boxes: if (page.WantsText()) SDL_StartTextInput(...); on SDL_EVENT_TEXT_INPUT -> page.Text(utf8);
//             on Backspace -> page.Backspace(); on Enter -> page.Enter();  mouse wheel -> page.Wheel(n)
```
Buttons fire `Action::Submit` (`a.cmd` = `"apply"`, `"ok"` or `"start"`, `a.values` = cvar/value pairs). OK is followed by a
`Close` action. Options only sends cvars that changed; Create Server sends all of them:
`hostname map gamemode maxplayers sv_password bot_quota bot_difficulty bot_join_team bot_quota_mode bot_knives_only`
(`map` is `random` for "< Random Map >"; `gamemode` only exists if you pass modes). Send each pair with `cvar value`.
Cvar names and ranges are in `LoadOptions` / `LoadCreateGame` in `cs_ui.cpp`; change them there if your engine differs.
Multiplayer tab: `name` (31 chars), crosshair (`cl_crosshair_color`, `cl_crosshair_size`, `cl_crosshair_translucent`,
`cl_dynamiccrosshair`) and `_pw` (Admin/VIP password, masked). It replaces the old "Advanced" tab: in the real GameUI the
tab called Advanced/"Lock" is the content lock, so it is not built.
Not included: the Keyboard tab (touch device) and the Lock tab. Cvar names are best guesses: check them against your engine.
Synthetic test root (no real game files needed): `testdata/` (ClientScheme.res, GameMenu.res, strings). `test_dialogs` and `test_esc` run on it.
Test without the game: `g++ -std=c++17 cs_ui.cpp test_dialogs.cpp -o td && ./td <root>` (needs only ClientScheme.res + strings).
Preview: `preview <root> options|creategame <w> <h> [tab] [open]`.

Dialogs use the olive CS 1.6 look and can be dragged by the strip at the top of the window. If `cstrike/resource/SourceScheme.res` exists (copy it from `platform/resource/`), its colors are used instead of the built-in ones. `ctx.classicWindows = true` gives a classic Windows look instead.

## MainMenu: menu + dialogs wired together
```cpp
csui::MainMenu menu;  menu.Init(ctx);  menu.SetMaps({"de_dust2", "de_inferno"});  menu.Layout(w, h);
// each frame: menu.Draw(renderer);   input: menu.Pointer(x, y, down, onAction), menu.Text/Backspace/Enter/Wheel
```
NEW GAME and OPTIONS open the Create Server and Options dialogs (modal, menu dimmed behind). Cancel / OK closes them.
Your `onAction` only sees what the menu can't handle: Engine commands (`Quit`, `OpenServerBrowser`...) and
`Submit` from the dialogs (`cmd` apply/ok/start + cvar values). Test: `g++ -std=c++17 cs_ui.cpp test_menu.cpp -o tm && ./tm <root>`.

## In-game ESC menu (MainMenu with `inGame = true`)
```cpp
csui::MainMenu esc;  esc.Init(ctx, /*inGame=*/true);  esc.SetMaps(maps);  esc.Layout(w, h);
// while the ESC menu is visible: esc.Draw(r) over the running game; input like the main menu
// ESC pressed:  if (!esc.Back()) hideEscMenu();      // Back() closes an open dialog first, then you resume
```
Same GameMenu.res as the main menu, but the `OnlyInGame` items (RESUME GAME, DISCONNECT, PLAYER LIST) are shown, there is no
tiled background (the game stays visible, dimmed a little) and the dialogs work as before. `RESUME GAME` reaches your `onAction`
as `Action::Close` (`cmd == "ResumeGame"`): hide the menu. `Disconnect`, `OpenPlayerListDialog`, `Quit`, `OpenServerBrowser`...
arrive as normal `Engine` actions. Test: `g++ -std=c++17 cs_ui.cpp test_esc.cpp -o te && ./te testdata`.

## InGameMenus: team, class and buy menus
```cpp
csui::InGameMenus ig;  ig.Init(ctx);  ig.Layout(w, h);
ig.SetTeam(2);  ig.SetMoney(playerMoney);          // 1 = T, 2 = CT: picks BuyRifles_CT.res / Classmenu_TER.res ...
ig.ShowTeamMenu();  /  ig.ShowBuyMenu();  /  ig.ShowClassMenu();
// each frame: ig.Draw(renderer);   input: ig.Pointer(x, y, down, onAction), ig.Key('1', onAction), ESC -> ig.Back()
```
While a menu is open, `Pointer`/`Key` return true: don't also send that input to the game. `onAction` only gets engine commands:
`jointeam N`, `joinclass N`, buy items (`a.isBuyItem`, `a.cmd` = `famas`, `a.cost`), `autobuy`, `rebuy`...
`jointeam 1/2` opens the class menu itself; auto/spectate, `joinclass`, buying an item and autobuy/rebuy close the menu.
Test: `g++ -std=c++17 cs_ui.cpp test_ingame.cpp -o ti && ./ti <root>` (the test uses small synthetic .res files, not the real ones).

## Notes
- Layout is the original 640x480 virtual space, scaled by screen height, centered; fonts use the real
  ClientScheme "yres" buckets. xpos/ypos `r80` / `c-260` and wide/tall `f10` prefixes are handled.
- Prices and item lists come straight from the .res files (`cost`), no hand-copied tables.
- Not done yet: HTML (MOTD), ScoreBoard custom control. They are parsed and laid out; add drawing per `ControlName`.
- Main menu: GameMenu.res only lists items/commands. Placement lives in GameUI.dll, so `LoadGameMenu` positions them itself.
  Its commands (NewGame -> OpenCreateMultiplayerGameDialog, Options -> OpenOptionsDialog, Quit...) map to your own screens.
- GameUI_* strings are not in cstrike_english.txt; built-in fallbacks are used, or drop `gameui_english.txt` into resource/.

Test: `g++ -std=c++17 cs_ui.cpp test_cs_ui.cpp -o t && ./t /path/containing/resource_parent`
