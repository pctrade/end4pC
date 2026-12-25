// What T3rminal does and its Wayland window: the tabs and panes, the keys, the mouse, the clipboard, the loop.
// Included once by terminal.cpp, inside its anonymous namespace (after ui.h).
#pragma once

void say(const std::string& msg) { g.toast = msg; g.toastAt = Clock::now(); g.dirty = true; }

#include "../gui/proc.h"

void copyToClipboard(const std::string& text, bool primary = false) {
    if (text.empty()) return;
    g.clipboard = text;
    if (primary) runWrite({"wl-copy", "--primary"}, text);
    else runWrite({"wl-copy"}, text);
}
std::string pasteFromClipboard(bool primary = false) {
    bool ok = false;
    const std::string s = primary ? runCapture({"wl-paste", "--primary", "--no-newline"}, 800, ok) : runCapture({"wl-paste", "--no-newline"}, 800, ok);
    return ok ? s : g.clipboard;
}

// ---- the settings kept between runs ----------------------------------------------------------------------------------------------------
std::string settingsPath() { return dataDir() + "/t3rminal.txt"; }
void loadSettings() {
    std::ifstream f(settingsPath());
    std::string line;
    while (std::getline(f, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), v = line.substr(eq + 1);
        const int n = std::atoi(v.c_str());
        if (key == "font") g.baseFontPx = g.fontPx = std::clamp(n, kMinFont, kMaxFont);
        else if (key == "fontFamily") g.fontFamily = v;
        else if (key == "lineHeight") g.lineScale = std::clamp(n, 100, 180);
        else if (key == "shell") g.shell = v;
        else if (key == "cursor") g.cursorStyle = v == "block" ? VTERM_PROP_CURSORSHAPE_BLOCK : v == "underline" ? VTERM_PROP_CURSORSHAPE_UNDERLINE : VTERM_PROP_CURSORSHAPE_BAR_LEFT;
        else if (key == "blink") g.cursorBlink = n != 0;
        else if (key == "copyOnSelect") g.copyOnSelect = n != 0;
        else if (key == "theme") g.themeFromShell = v != "own";
        else if (key == "remember") g.rememberFolder = n != 0;
        else if (key == "lastFolder") g.lastFolder = v;
        else if (key == "scrollback") g.scrollbackLines = std::clamp(n, 0, 1000000);
        else if (key == "wheel") g.wheelLines = std::clamp(n, 1, 10);
        else if (key == "opacity") g.opacity = std::clamp(n, 30, 100);
        else if (key == "padding") g.padding = std::clamp(n, 4, 40);
    }
}
void saveSettings() {
    std::error_code ec;
    fs::create_directories(dataDir(), ec);
    std::ofstream f(settingsPath(), std::ios::trunc);
    f << "font=" << g.baseFontPx << "\nfontFamily=" << g.fontFamily << "\nlineHeight=" << g.lineScale << "\nshell=" << g.shell << "\n";
    f << "cursor=" << (g.cursorStyle == VTERM_PROP_CURSORSHAPE_BLOCK ? "block" : g.cursorStyle == VTERM_PROP_CURSORSHAPE_UNDERLINE ? "underline" : "beam") << "\n";
    f << "blink=" << g.cursorBlink << "\ncopyOnSelect=" << g.copyOnSelect << "\ntheme=" << (g.themeFromShell ? "shell" : "own") << "\nremember=" << g.rememberFolder << "\n";
    f << "lastFolder=" << g.lastFolder << "\nscrollback=" << g.scrollbackLines << "\nwheel=" << g.wheelLines << "\npadding=" << g.padding << "\nopacity=" << g.opacity << "\n";
}

bool inPath(const std::string& program) {
    const char* path = std::getenv("PATH");
    std::stringstream ss(path ? path : "");
    for (std::string dir; std::getline(ss, dir, ':');)
        if (!dir.empty() && access((dir + "/" + program).c_str(), X_OK) == 0) return true;
    return false;
}
// What a new terminal runs when no command was given: the shell of the settings, else fish when it is installed (as kitty is set up), else the shell
// of the user. The login shell of the user is never changed.
std::vector<std::string> defaultCommand() {
    if (!g.command.empty()) return g.command;
    if (!g.shell.empty()) return {g.shell};
    if (inPath(kDefaultShell)) return {kDefaultShell};
    return {};
}

// What the font and shell choices of the settings page offer: the monospace families fontconfig knows, and the usual shells that are installed.
void loadChoiceLists() {
    g.fonts.clear();
    bool ok = false;
    const std::string out = runCapture({"fc-list", ":spacing=mono", "family"}, 2000, ok);
    std::set<std::string> seen;
    std::stringstream ss(out);
    for (std::string line; std::getline(ss, line);) {
        std::string family = line.substr(0, line.find(','));
        while (!family.empty() && family.back() == ' ') family.pop_back();
        if (!family.empty() && seen.insert(family).second) g.fonts.push_back(family);
    }
    std::sort(g.fonts.begin(), g.fonts.end());
    g.shells.clear();
    for (const char* shell : {"fish", "bash", "zsh", "nu", "dash", "sh"}) if (inPath(shell)) g.shells.push_back(shell);
}

// A setting was changed on the page: it takes effect now, and is saved.
void changed(const std::string& key) {
    if (key == "theme") {
        buildPalette();
        for (Tab& t : g.tabs) for (auto& [id, p] : t.panes) p.session->setPalette(g.palette);
    } else if (key == "fontFamily" || key == "fontSize" || key == "lineHeight") {
        g.fontPx = g.baseFontPx = std::clamp(g.baseFontPx, kMinFont, kMaxFont);
        measureFont();
    } else if (key == "cursor") {
        for (Tab& t : g.tabs) for (auto& [id, p] : t.panes) p.session->setDefaultCursorShape(g.cursorStyle);
    } else if (key == "scrollback") {
        for (Tab& t : g.tabs) for (auto& [id, p] : t.panes) { p.session->setScrollbackLimit(g.scrollbackLines); p.viewOff = std::min(p.viewOff, p.session->scrollback()); }
    }
    g.caretReset = Clock::now();
    g.dirty = true;
    saveSettings();
}

// ---- tabs and panes ----------------------------------------------------------------------------------------------------------------------
void closeWindow() { g.running = false; }

// A new session with a size that will be corrected by the first layout.
Pane makePane(const std::string& cwd) {
    Pane p;
    p.session = std::make_unique<t3r::Session>(24, 80, defaultCommand(), cwd, g.palette);
    p.session->setDefaultCursorShape(g.cursorStyle);
    p.session->setScrollbackLimit(g.scrollbackLines);
    if (!p.session->ok()) say(i18n::tr("Could not start the shell"));
    return p;
}
std::string focusedCwd() {
    const Pane* p = focusedPane();
    return p ? p->session->cwd() : "";
}
void clearSelection() { g.sel.pane = -1; g.sel.dragging = false; g.dirty = true; }

void newTab() {
    Tab t;
    const int id = g.nextPane++;
    std::string cwd = focusedCwd();
    if (cwd.empty() && g.rememberFolder && !g.lastFolder.empty() && std::filesystem::is_directory(g.lastFolder)) cwd = g.lastFolder;  // the first tab of a window
    t.panes.emplace(id, makePane(cwd));
    t.root = t3r::leaf(id);
    t.focus = id;
    g.tabs.push_back(std::move(t));
    g.active = static_cast<int>(g.tabs.size()) - 1;
    clearSelection();
    g.dirty = true;
}
void splitFocused(bool sideBySide) {
    if (g.tabs.empty()) return;
    Tab& t = tab();
    const int id = g.nextPane++;
    t.panes.emplace(id, makePane(focusedCwd()));
    t3r::split(t.root.get(), t.focus, id, sideBySide);
    t.focus = id;
    clearSelection();
    g.dirty = true;
}
void closeTab(size_t index) {
    if (index >= g.tabs.size()) return;
    g.tabs.erase(g.tabs.begin() + static_cast<long>(index));  // (its shells get the hang-up)
    if (g.tabs.empty()) { closeWindow(); return; }
    if (g.active > static_cast<int>(index)) g.active--;
    g.active = std::clamp(g.active, 0, static_cast<int>(g.tabs.size()) - 1);
    clearSelection();
    g.dirty = true;
}
void closePane(size_t tabIndex, int paneId) {
    if (tabIndex >= g.tabs.size()) return;
    Tab& t = g.tabs[tabIndex];
    if (!t.panes.count(paneId)) return;
    if (g.sel.pane == paneId) clearSelection();
    if (t.panes.size() == 1) { closeTab(tabIndex); return; }  // the last pane: the tab goes, and with the last tab the window
    // the focus goes to the pane next to the one that closes (the one that takes its place)
    std::vector<int> order;
    t3r::ids(t.root.get(), order);
    const auto at = std::find(order.begin(), order.end(), paneId);
    const int next = order[static_cast<size_t>(at == order.begin() ? 1 : at - order.begin() - 1)];
    t3r::remove(t.root, paneId);
    t.panes.erase(paneId);
    if (t.focus == paneId) t.focus = next;
    g.dirty = true;
}
void focusPane(int id) {
    Tab& t = tab();
    if (t.focus == id || !t.panes.count(id)) return;
    if (Pane* old = focusedPane()) old->session->focusChanged(false);
    t.focus = id;
    t.panes.at(id).session->focusChanged(true);
    clearSelection();
    g.dirty = true;
}
// Moves the focus to the pane next to the focused one in a direction. False when there is none that way.
bool focusDirection(t3r::Dir dir) {
    Tab& t = tab();
    std::map<int, t3r::Box> boxes;
    for (const auto& [id, p] : t.panes) boxes[id] = {p.box.x, p.box.y, p.box.w, p.box.h};
    const int next = t3r::neighbour(boxes, t.focus, dir);
    if (next == t.focus || !t.panes.count(next)) return false;
    focusPane(next);
    return true;
}
void switchTab(int i) {
    if (i < 0 || i >= static_cast<int>(g.tabs.size()) || i == g.active) return;
    g.active = i;
    clearSelection();
    g.dirty = true;
}

void setFont(int px) {
    px = std::clamp(px, kMinFont, kMaxFont);
    if (px == g.fontPx) return;
    g.fontPx = px;  // only this window: the size of the settings is changed on their page
    measureFont();
    g.dirty = true;
}

// Looks at what each session did: the text that arrived keeps a scrolled view where it was, and a shell that ended closes its pane.
void afterOutput(Pane& p, int paneId) {
    t3r::Session& s = *p.session;
    const uint64_t pushed = s.scrollbackPushed(), dropped = s.scrollbackDropped();
    if (p.viewOff > 0) p.viewOff += static_cast<int>(pushed - p.seenPushed);
    p.viewOff = s.altScreen() ? 0 : std::clamp(p.viewOff, 0, s.scrollback());
    if (g.sel.pane == paneId && dropped != p.seenDropped) {  // the lines the selection was on moved up by the ones that were forgotten
        const int d = static_cast<int>(dropped - p.seenDropped);
        g.sel.l0 -= d;
        g.sel.l1 -= d;
        if (g.sel.l0 < 0 || g.sel.l1 < 0) clearSelection();
    }
    p.seenPushed = pushed;
    p.seenDropped = dropped;
}

// ---- keys --------------------------------------------------------------------------------------------------------------------------------
bool modActive(const char* name) { return g.xkbState && xkb_state_mod_name_is_active(g.xkbState, name, XKB_STATE_MODS_EFFECTIVE) > 0; }

// The text a key makes: with the dead keys and the compose key of the layout (so ´ then a is á). `consumed` is set when the key only
// started or continued a sequence.
std::string keyText(uint32_t key, xkb_keysym_t sym, bool& consumed) {
    consumed = false;
    if (g.composeState && !modActive(XKB_MOD_NAME_CTRL) && !modActive(XKB_MOD_NAME_ALT)) {
        xkb_compose_state_feed(g.composeState, sym);
        switch (xkb_compose_state_get_status(g.composeState)) {
            case XKB_COMPOSE_COMPOSING: consumed = true; return "";
            case XKB_COMPOSE_CANCELLED: xkb_compose_state_reset(g.composeState); consumed = true; return "";
            case XKB_COMPOSE_COMPOSED: {
                char buf[64];
                const int n = xkb_compose_state_get_utf8(g.composeState, buf, sizeof buf);
                xkb_compose_state_reset(g.composeState);
                return n > 0 ? std::string(buf, static_cast<size_t>(n)) : "";
            }
            default: break;
        }
    }
    char buf[16];
    const int n = xkb_state_key_get_utf8(g.xkbState, key + 8, buf, sizeof buf);
    if (n <= 0 || static_cast<unsigned char>(buf[0]) < 0x20 || buf[0] == 0x7f) return "";
    return std::string(buf, static_cast<size_t>(n));
}

VTermKey mapKey(xkb_keysym_t sym) {
    switch (sym) {
        case XKB_KEY_Return: return VTERM_KEY_ENTER;
        case XKB_KEY_KP_Enter: return VTERM_KEY_KP_ENTER;
        case XKB_KEY_Tab: case XKB_KEY_ISO_Left_Tab: return VTERM_KEY_TAB;
        case XKB_KEY_BackSpace: return VTERM_KEY_BACKSPACE;
        case XKB_KEY_Escape: return VTERM_KEY_ESCAPE;
        case XKB_KEY_Up: return VTERM_KEY_UP;
        case XKB_KEY_Down: return VTERM_KEY_DOWN;
        case XKB_KEY_Left: return VTERM_KEY_LEFT;
        case XKB_KEY_Right: return VTERM_KEY_RIGHT;
        case XKB_KEY_Insert: return VTERM_KEY_INS;
        case XKB_KEY_Delete: return VTERM_KEY_DEL;
        case XKB_KEY_Home: return VTERM_KEY_HOME;
        case XKB_KEY_End: return VTERM_KEY_END;
        case XKB_KEY_Page_Up: return VTERM_KEY_PAGEUP;
        case XKB_KEY_Page_Down: return VTERM_KEY_PAGEDOWN;
        case XKB_KEY_KP_Multiply: return VTERM_KEY_KP_MULT;
        case XKB_KEY_KP_Add: return VTERM_KEY_KP_PLUS;
        case XKB_KEY_KP_Subtract: return VTERM_KEY_KP_MINUS;
        case XKB_KEY_KP_Decimal: return VTERM_KEY_KP_PERIOD;
        case XKB_KEY_KP_Divide: return VTERM_KEY_KP_DIVIDE;
        default: break;
    }
    if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12) return static_cast<VTermKey>(VTERM_KEY_FUNCTION(static_cast<int>(sym - XKB_KEY_F1) + 1));
    if (sym >= XKB_KEY_KP_0 && sym <= XKB_KEY_KP_9) return static_cast<VTermKey>(VTERM_KEY_KP_0 + static_cast<int>(sym - XKB_KEY_KP_0));
    return VTERM_KEY_NONE;
}

void scrollPane(Pane& p, int lines) {
    if (p.session->altScreen()) return;
    p.viewOff = std::clamp(p.viewOff + lines, 0, p.session->scrollback());
    p.scrolledAt = Clock::now();
    g.dirty = true;
}
void copySelection() {
    Pane* p = focusedPane();
    if (!p || g.sel.pane < 0) return;
    const std::string t = p->session->text(g.sel.l0, g.sel.c0, g.sel.l1, g.sel.c1);
    if (t.empty()) return;
    copyToClipboard(t);
    say(i18n::tr("Copied"));
}
void pasteIntoFocused(bool primary) {
    Pane* p = focusedPane();
    if (!p) return;
    const std::string t = pasteFromClipboard(primary);
    if (t.empty()) return;
    p->viewOff = 0;
    p->session->paste(t);
}

// The shortcuts of the terminal itself (all with Ctrl+Shift, so every key with Ctrl alone or Alt still goes to the program). True when it was one.
bool terminalShortcut(xkb_keysym_t sym, bool& repeat) {
    repeat = false;
    Pane* p = focusedPane();
    switch (sym) {
        case XKB_KEY_T: case XKB_KEY_t: newTab(); return true;
        case XKB_KEY_W: case XKB_KEY_w: closePane(static_cast<size_t>(g.active), tab().focus); return true;
        case XKB_KEY_D: case XKB_KEY_d: splitFocused(true); return true;
        case XKB_KEY_E: case XKB_KEY_e: splitFocused(false); return true;
        case XKB_KEY_B: case XKB_KEY_b: g.chrome = !g.chrome; g.settingsOpen = false; g.hoverId = None; g.dirty = true; return true;
        case XKB_KEY_C: case XKB_KEY_c: copySelection(); return true;
        case XKB_KEY_V: case XKB_KEY_v: pasteIntoFocused(false); return true;
        case XKB_KEY_Left: focusDirection(t3r::Dir::Left); return true;
        case XKB_KEY_Right: focusDirection(t3r::Dir::Right); return true;
        case XKB_KEY_Up: focusDirection(t3r::Dir::Up); return true;
        case XKB_KEY_Down: focusDirection(t3r::Dir::Down); return true;
        case XKB_KEY_Page_Up: if (p) scrollPane(*p, p->session->rows() - 1); repeat = true; return true;
        case XKB_KEY_Page_Down: if (p) scrollPane(*p, -(p->session->rows() - 1)); repeat = true; return true;
        case XKB_KEY_plus: case XKB_KEY_equal: case XKB_KEY_KP_Add: setFont(g.fontPx + 1); repeat = true; return true;
        case XKB_KEY_underscore: case XKB_KEY_minus: case XKB_KEY_KP_Subtract: setFont(g.fontPx - 1); repeat = true; return true;
        case XKB_KEY_parenright: case XKB_KEY_0: setFont(g.baseFontPx); return true;
        default: return false;
    }
}

// A key press (or a repeat of one). True when holding it should repeat.
bool handleKey(uint32_t key) {
    if (!g.xkbState || g.tabs.empty()) return false;
    const xkb_keysym_t sym = xkb_state_key_get_one_sym(g.xkbState, key + 8);
    const bool ctrl = modActive(XKB_MOD_NAME_CTRL), shift = modActive(XKB_MOD_NAME_SHIFT), alt = modActive(XKB_MOD_NAME_ALT);
    bool repeat = false;
    if (g.settingsOpen) {  // the page of settings has the keyboard: Esc goes back, the rest does not reach the shell
        if (sym == XKB_KEY_Escape) { g.settingsOpen = false; g.dirty = true; }
        else if (ctrl && shift && terminalShortcut(sym, repeat)) return repeat;
        return false;
    }
    if (ctrl && shift && terminalShortcut(sym, repeat)) return repeat;
    if (ctrl && !shift && !alt && tab().panes.size() > 1) {  // Ctrl+arrows go from pane to pane; at the edge they are the program's again
        const bool arrow = sym == XKB_KEY_Left || sym == XKB_KEY_Right || sym == XKB_KEY_Up || sym == XKB_KEY_Down;
        if (arrow && focusDirection(sym == XKB_KEY_Left ? t3r::Dir::Left : sym == XKB_KEY_Right ? t3r::Dir::Right : sym == XKB_KEY_Up ? t3r::Dir::Up : t3r::Dir::Down)) return false;
    }
    Pane* p = focusedPane();
    if (!p) return false;
    if (ctrl && !shift && !alt) {  // the size of the text, as in any terminal
        if (sym == XKB_KEY_equal || sym == XKB_KEY_plus || sym == XKB_KEY_KP_Add) { setFont(g.fontPx + 1); return true; }
        if (sym == XKB_KEY_minus || sym == XKB_KEY_KP_Subtract) { setFont(g.fontPx - 1); return true; }
        if (sym == XKB_KEY_0 || sym == XKB_KEY_KP_0) { setFont(g.baseFontPx); return false; }
    }
    if (ctrl && !shift && !alt && (sym == XKB_KEY_Page_Up || sym == XKB_KEY_Page_Down)) {  // the tabs
        const int n = static_cast<int>(g.tabs.size());
        switchTab((g.active + (sym == XKB_KEY_Page_Down ? 1 : n - 1)) % n);
        return false;
    }
    if (shift && !ctrl && !alt && (sym == XKB_KEY_Page_Up || sym == XKB_KEY_Page_Down) && !p->session->altScreen()) {
        scrollPane(*p, (sym == XKB_KEY_Page_Up ? 1 : -1) * (p->session->rows() - 1));
        return true;
    }
    if (shift && !ctrl && !alt && sym == XKB_KEY_Insert) { pasteIntoFocused(true); return false; }
    if (p->session->exited()) return false;
    const int mods = (shift ? VTERM_MOD_SHIFT : 0) | (alt ? VTERM_MOD_ALT : 0) | (ctrl ? VTERM_MOD_CTRL : 0);
    g.caretReset = Clock::now();
    g.caretOn = true;
    p->viewOff = 0;
    if (g.sel.pane >= 0) clearSelection();
    g.dirty = true;
    const VTermKey vk = mapKey(sym);
    if (vk != VTERM_KEY_NONE) { p->session->key(vk, mods); return true; }
    if (ctrl || alt) {  // Ctrl+letter, Alt+letter: libvterm makes the control character or the Escape prefix
        uint32_t cp = xkb_keysym_to_utf32(sym);
        if (!cp) return false;
        if (cp < 128 && std::isalpha(static_cast<int>(cp))) cp = static_cast<uint32_t>(std::tolower(static_cast<int>(cp)));
        p->session->unichar(cp, mods & ~VTERM_MOD_SHIFT);
        return true;
    }
    bool consumed;
    const std::string t = keyText(key, sym, consumed);
    if (t.empty()) return consumed;
    for (size_t i = 0; i < t.size();) {  // the UTF-8 of the key, one character at a time
        const unsigned char c = static_cast<unsigned char>(t[i]);
        const size_t len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        uint32_t cp = len == 1 ? c : c & (0xFF >> (len + 1));
        for (size_t k = 1; k < len && i + k < t.size(); k++) cp = (cp << 6) | (static_cast<unsigned char>(t[i + k]) & 0x3F);
        p->session->unichar(cp, 0);
        i += len;
    }
    return true;
}

// ---- the mouse ---------------------------------------------------------------------------------------------------------------------------
Pane* paneAt(double x, double y, int& id) {
    Tab& t = tab();
    for (auto& [pid, p] : t.panes)
        if (p.box.contains(x, y)) { id = pid; return &p; }
    return nullptr;
}
// The cell under a point of a pane: the line (counted from the oldest line) and the column.
void cellAt(const Pane& p, double x, double y, int& line, int& col) {
    const t3r::Session& s = *p.session;
    const int row = std::clamp(static_cast<int>(std::floor((y - p.inner.y) / g.lineH)), 0, s.rows() - 1);
    col = std::clamp(static_cast<int>(std::floor((x - p.inner.x) / g.charW)), 0, s.cols() - 1);
    line = s.totalLines() - s.rows() - p.viewOff + row;
}

void setHoverImpl() {
    int id = None, arg = 0;
    if (g.inside) for (auto it = g.hits.rbegin(); it != g.hits.rend(); ++it) if (it->r.contains(g.px, g.py)) { id = it->id; arg = it->arg; break; }
    if (id != g.hoverId || arg != g.hoverArg) { g.hoverId = id; g.hoverArg = arg; g.dirty = true; }
}
void updateCursor() {
    if (!g.cursorMgr || !g.pointer || !g.inside) return;
    if (!g.cursorDev) g.cursorDev = wp_cursor_shape_manager_v1_get_pointer(g.cursorMgr, g.pointer);
    int shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
    if (g.hoverId == PaneArea) shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
    else if (g.hoverId != None) shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
    if (shape == g.cursorShape) return;
    g.cursorShape = shape;
    wp_cursor_shape_device_v1_set_shape(g.cursorDev, g.enterSerial, shape);
}
void setHover() { setHoverImpl(); updateCursor(); }

int vtermMods() {
    return (modActive(XKB_MOD_NAME_SHIFT) ? VTERM_MOD_SHIFT : 0) | (modActive(XKB_MOD_NAME_ALT) ? VTERM_MOD_ALT : 0) | (modActive(XKB_MOD_NAME_CTRL) ? VTERM_MOD_CTRL : 0);
}
// Whether the program in the pane asked for the mouse (and Shift is not held, which always keeps it for selecting).
bool programHasMouse(const Pane& p) { return p.session->mouseMode() != VTERM_PROP_MOUSE_NONE && !modActive(XKB_MOD_NAME_SHIFT); }

// The value a slider gets from the pointer, snapped to its step.
void dragSliderTo(int rowIndex) {
    const auto track = g.sliderTracks.find(rowIndex);
    if (track == g.sliderTracks.end()) return;
    const SRow& row = settingRows()[static_cast<size_t>(rowIndex)];
    const double t = std::clamp((g.px - track->second.x) / track->second.w, 0.0, 1.0);
    const double v = std::clamp(std::round((row.min + t * (row.max - row.min)) / row.step) * row.step, row.min, row.max);
    const std::string text = std::to_string(static_cast<int>(v));
    if (text != row.get()) { row.set(text); g.dirty = true; }
}

void onMotion() {
    setHover();
    if (g.dragSlider >= 0) { dragSliderTo(g.dragSlider); return; }
    if (g.tabs.empty()) return;
    int id = -1;
    if (g.sel.dragging && g.sel.pane >= 0) {
        Tab& t = tab();
        if (const auto it = t.panes.find(g.sel.pane); it != t.panes.end()) {
            int line, col;
            cellAt(it->second, g.px, g.py, line, col);
            if (line != g.sel.l1 || col != g.sel.c1) { g.sel.l1 = line; g.sel.c1 = col; g.dirty = true; }
            if (g.py < it->second.inner.y) scrollPane(it->second, 1);
            else if (g.py > it->second.inner.y + it->second.session->rows() * g.lineH) scrollPane(it->second, -1);
        }
        return;
    }
    Pane* p = paneAt(g.px, g.py, id);
    if (p && id == tab().focus && programHasMouse(*p)) {
        int line, col;
        cellAt(*p, g.px, g.py, line, col);
        p->session->mouseMove(line - (p->session->totalLines() - p->session->rows() - p->viewOff), col, vtermMods());
    }
}

// A click on a control of the settings page: arg is the row (thousands) and the option of it.
void clickSetting(int id, int arg) {
    const int rowIndex = arg / 1000, opt = arg % 1000;
    if (rowIndex < 0 || rowIndex >= static_cast<int>(settingRows().size())) return;
    const SRow& row = settingRows()[static_cast<size_t>(rowIndex)];
    if (id == SetToggle) row.set(row.get() == "1" ? "0" : "1");
    else if (id == SetSegment) { if (opt < static_cast<int>(row.choices.size())) row.set(row.choices[static_cast<size_t>(opt)].first); }
    else if (id == SetChip) { const Choices c = chipChoices(row); if (opt < static_cast<int>(c.size())) row.set(c[static_cast<size_t>(opt)].first); }
    else if (id == SetSlider) { g.dragSlider = rowIndex; dragSliderTo(rowIndex); }
    g.dirty = true;
}

void onClick(uint32_t button) {
    if (g.tabs.empty()) return;
    const bool left = button == 0x110, right = button == 0x111, middle = button == 0x112;
    switch (g.hoverId) {
        case BtnNewTab: if (left) newTab(); return;
        case RailTab: if (left) switchTab(g.hoverArg); else if (middle && g.tabs.size() > 1) closePane(static_cast<size_t>(g.hoverArg), g.tabs[static_cast<size_t>(g.hoverArg)].focus); return;
        case RailTabClose: if (left) closeTab(static_cast<size_t>(g.hoverArg)); return;
        case BtnSplitRight: if (left) splitFocused(true); return;
        case BtnSplitDown: if (left) splitFocused(false); return;
        case BtnClosePane: if (left) closePane(static_cast<size_t>(g.active), tab().focus); return;
        case BtnClose: if (left) closeWindow(); return;
        case BtnSettings: if (left) { g.settingsOpen = !g.settingsOpen; if (g.settingsOpen) loadChoiceLists(); g.dirty = true; } return;
        case SetTab: if (left) { g.settingsPage = g.hoverArg; g.settingsScroll = 0; g.dirty = true; } return;
        case SetToggle: case SetSegment: case SetChip: case SetSlider:
            if (left) clickSetting(g.hoverId, g.hoverArg);
            return;
        case BtnMinimize: if (left) winctl::minimize(g.toplevel); return;
        case BtnMaximize: if (left) winctl::toggleMaximize(g.toplevel); return;
        case PaneArea: break;
        default: return;
    }
    const int id = g.hoverArg;
    Tab& t = tab();
    auto it = t.panes.find(id);
    if (it == t.panes.end()) return;
    Pane& p = it->second;
    focusPane(id);
    int line, col;
    cellAt(p, g.px, g.py, line, col);
    if (programHasMouse(p)) {
        const int row = line - (p.session->totalLines() - p.session->rows() - p.viewOff);
        p.session->mouseMove(row, col, vtermMods());
        p.session->mouseButton(left ? 1 : middle ? 2 : 3, true, vtermMods());
        return;
    }
    if (middle) { pasteIntoFocused(true); return; }
    if (right) { pasteIntoFocused(false); return; }
    if (!left) return;
    const auto now = Clock::now();
    const bool again = std::chrono::duration_cast<std::chrono::milliseconds>(now - g.lastClick).count() < 400 && line == g.lastClickLine && col == g.lastClickCol;
    g.clickCount = again ? g.clickCount % 3 + 1 : 1;
    g.lastClick = now;
    g.lastClickLine = line;
    g.lastClickCol = col;
    g.sel = {id, line, col, line, col, true};
    if (g.clickCount == 2) {  // a double click selects the word, a triple click the line
        int a, b;
        if (!p.session->wordAt(line, col, a, b).empty()) { g.sel.c0 = a; g.sel.c1 = b; }
    } else if (g.clickCount == 3) { g.sel.c0 = 0; g.sel.c1 = p.session->cols() - 1; }
    g.dirty = true;
}

void onRelease(uint32_t button) {
    if (g.dragSlider >= 0) { g.dragSlider = -1; saveSettings(); g.dirty = true; return; }
    if (g.tabs.empty()) return;
    Tab& t = tab();
    if (g.sel.dragging) {
        g.sel.dragging = false;
        if (g.sel.l0 == g.sel.l1 && g.sel.c0 == g.sel.c1 && g.clickCount == 1) { clearSelection(); return; }  // a click, not a selection
        if (const auto it = t.panes.find(g.sel.pane); it != t.panes.end())
        {
            const std::string picked = it->second.session->text(g.sel.l0, g.sel.c0, g.sel.l1, g.sel.c1);
            copyToClipboard(picked, true);  // what is selected can be pasted with the middle button
            if (g.copyOnSelect) copyToClipboard(picked);
        }
        return;
    }
    int id = -1;
    Pane* p = paneAt(g.px, g.py, id);
    if (p && id == t.focus && programHasMouse(*p)) {
        p->session->mouseButton(button == 0x110 ? 1 : button == 0x112 ? 2 : 3, false, vtermMods());
    }
}

void onWheel(double v) {
    if (g.tabs.empty()) return;
    if (g.settingsOpen) { g.settingsScroll = std::clamp(g.settingsScroll + v * 3, 0.0, g.settingsMax); g.dirty = true; return; }
    if (g.chrome && g.px < kPad + kRailW + 8) { g.railScroll = std::clamp(g.railScroll + v * 3, 0.0, g.railMax); g.dirty = true; return; }
    if (modActive(XKB_MOD_NAME_CTRL)) { setFont(g.fontPx + (v < 0 ? 1 : -1)); return; }
    int id = -1;
    Pane* p = paneAt(g.px, g.py, id);
    if (!p) return;
    g.wheelAcc += v / 10.0 * g.wheelLines;  // the lines of a notch (a notch is 10)
    const int lines = static_cast<int>(g.wheelAcc);
    if (lines == 0) return;
    g.wheelAcc -= lines;
    if (programHasMouse(*p)) {
        for (int i = 0; i < std::abs(lines); i++) { p->session->mouseButton(lines < 0 ? 4 : 5, true, vtermMods()); }
        return;
    }
    if (p->session->altScreen()) {  // a pager or an editor without the mouse: the wheel is the arrow keys
        for (int i = 0; i < std::abs(lines); i++) p->session->key(lines < 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN, 0);
        return;
    }
    scrollPane(*p, -lines);
}

// ---- Wayland -----------------------------------------------------------------------------------------------------------------------------
void onFrameDone(void*, wl_callback* cb, uint32_t) { wl_callback_destroy(cb); g.frameCallback = nullptr; }
const wl_callback_listener kFrameListener = {onFrameDone};
void onBufferRelease(void* data, wl_buffer*) { static_cast<Buffer*>(data)->busy = false; }
const wl_buffer_listener kBufferListener = {onBufferRelease};

Buffer* acquireBuffer(int width, int height, double scale) {
    Buffer* spare = nullptr;
    for (auto& slot : g.buffers) {
        if (slot.busy) continue;
        if (slot.buffer && slot.frame.lw == width && slot.frame.lh == height && slot.frame.scale == scale) return &slot;
        if (!spare) spare = &slot;
    }
    if (!spare) return nullptr;
    spare->clear();
    auto& frame = spare->frame;
    if (!hidpi::begin(frame, width, height, scale, "end4pC-t3rminal")) return nullptr;
    wl_shm_pool* pool = wl_shm_create_pool(g.shm, frame.fd, static_cast<int32_t>(frame.size));
    if (pool) {
        spare->buffer = wl_shm_pool_create_buffer(pool, 0, frame.pw, frame.ph, frame.stride, WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
    }
    close(frame.fd);
    frame.fd = -1;
    if (!spare->buffer) { spare->clear(); return nullptr; }
    wl_buffer_add_listener(spare->buffer, &kBufferListener, spare);
    return spare;
}

// The blur behind the window when it is translucent: the compositor is asked for the shape of the window (Hyprland blurs translucent windows by
// itself, in the shape of its rounding). Where the window rounds its own corners (KDE), the region is the rounded rectangle, row by row.
void updateBlur() {
    if (!g.blurMgr || !g.blurCapable || !g.surface) return;
    const int radius = static_cast<int>(winctl::wanted() ? winctl::cornerRadius(winctl::kCorner) : 0);
    const int key = g.opacity * 100 + radius;
    if (g.blurW == g.width && g.blurH == g.height && g.blurFor == key) return;
    g.blurW = g.width;
    g.blurH = g.height;
    g.blurFor = key;
    if (!g.blurObj) g.blurObj = ext_background_effect_manager_v1_get_background_effect(g.blurMgr, g.surface);
    if (!g.blurObj) return;
    if (g.opacity >= 100) { ext_background_effect_surface_v1_set_blur_region(g.blurObj, nullptr); return; }
    wl_region* region = wl_compositor_create_region(g.compositor);
    const int r = std::min(radius, std::min(g.width, g.height) / 2);
    for (int row = 0; row < r; row++) {  // the rows of the two curved ends: each as wide as the curve lets it be
        const double dy = r - row - 0.5;
        const int inset = static_cast<int>(std::ceil(r - std::sqrt(std::max(0.0, double(r) * r - dy * dy))));
        wl_region_add(region, inset, row, g.width - 2 * inset, 1);
        wl_region_add(region, inset, g.height - 1 - row, g.width - 2 * inset, 1);
    }
    wl_region_add(region, 0, r, g.width, g.height - 2 * r);
    ext_background_effect_surface_v1_set_blur_region(g.blurObj, region);
    wl_region_destroy(region);
}

void render() {
    if (!g.configured || !g.surface || g.frameCallback || g.tabs.empty()) return;
    Buffer* slot = acquireBuffer(g.width, g.height, g.scale.factor());
    if (!slot) return;
    g_scale = g.scale.factor();
    hidpi::Frame& f = slot->frame;
    cairo_t* cr = mkcr(f.surface);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    drawWindow(cr, g.width, g.height);
    updateBlur();
    cairo_destroy(cr);
    cairo_surface_flush(f.surface);
    g.frameCallback = wl_surface_frame(g.surface);
    if (g.frameCallback) wl_callback_add_listener(g.frameCallback, &kFrameListener, nullptr);
    slot->busy = true;
    hidpi::present(g.surface, slot->buffer, f, g.scale);
    g.dirty = false;
    setHover();
    if (const Pane* p = focusedPane()) {  // the title of the window follows the program in the pane that has the keyboard
        const std::string title = paneLabel(*p) + " - T3rminal";
        if (title != g.windowTitle) { g.windowTitle = title; xdg_toplevel_set_title(g.toplevel, title.c_str()); }
    }
}

void onWmPing(void*, xdg_wm_base* wm, uint32_t serial) { xdg_wm_base_pong(wm, serial); }
const xdg_wm_base_listener kWmListener = {onWmPing};
void onXdgConfigure(void*, xdg_surface* s, uint32_t serial) { xdg_surface_ack_configure(s, serial); g.configured = true; g.dirty = true; }
const xdg_surface_listener kXdgSurfaceListener = {onXdgConfigure};
void onTopConfigure(void*, xdg_toplevel*, int32_t w, int32_t h, wl_array* states) {
    winctl::track(states);
    if (w > 0 && h > 0) { g.width = std::max(kMinW, w); g.height = std::max(kMinH, h); }
    g.dirty = true;
}
void onTopClose(void*, xdg_toplevel*) { closeWindow(); }
const xdg_toplevel_listener kToplevelListener = {onTopConfigure, onTopClose, nullptr, nullptr};

void onPEnter(void*, wl_pointer*, uint32_t serial, wl_surface*, wl_fixed_t x, wl_fixed_t y) { g.enterSerial = serial; g.cursorShape = -1; g.inside = true; g.px = wl_fixed_to_double(x); g.py = wl_fixed_to_double(y); setHover(); }
void onPLeave(void*, wl_pointer*, uint32_t, wl_surface*) { g.inside = false; setHover(); }
void onPMotion(void*, wl_pointer*, uint32_t, wl_fixed_t x, wl_fixed_t y) { g.px = wl_fixed_to_double(x); g.py = wl_fixed_to_double(y); onMotion(); }
void onPButton(void*, wl_pointer*, uint32_t, uint32_t, uint32_t button, uint32_t state) { if (state == WL_POINTER_BUTTON_STATE_PRESSED) onClick(button); else onRelease(button); }
void onPAxis(void*, wl_pointer*, uint32_t, uint32_t axis, wl_fixed_t value) { if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) onWheel(wl_fixed_to_double(value)); }
const wl_pointer_listener kPointerListener = {onPEnter, onPLeave, onPMotion, onPButton, onPAxis, [](void*, wl_pointer*) {}, [](void*, wl_pointer*, uint32_t) {},
                                              [](void*, wl_pointer*, uint32_t, uint32_t) {}, [](void*, wl_pointer*, uint32_t, int32_t) {}, nullptr, nullptr, nullptr};

void onKKeymap(void*, wl_keyboard*, uint32_t format, int32_t fd, uint32_t size) {
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        void* map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            if (!g.xkbCtx) g.xkbCtx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
            xkb_keymap* km = xkb_keymap_new_from_string(g.xkbCtx, static_cast<const char*>(map), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
            munmap(map, size);
            if (km) {
                if (g.xkbState) xkb_state_unref(g.xkbState);
                if (g.xkbMap) xkb_keymap_unref(g.xkbMap);
                g.xkbMap = km;
                g.xkbState = xkb_state_new(km);
            }
        }
    }
    close(fd);
}
void onKKey(void*, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state) {
    if (state == WL_KEYBOARD_KEY_STATE_RELEASED) { if (key == g.repeatKey) g.repeatKey = 0; return; }
    if (handleKey(key) && g.kbRate > 0) { g.repeatKey = key; g.repeatAt = Clock::now() + std::chrono::milliseconds(g.kbDelay); }
    else g.repeatKey = 0;
}
void onKMods(void*, wl_keyboard*, uint32_t, uint32_t dep, uint32_t lat, uint32_t lock, uint32_t group) { if (g.xkbState) xkb_state_update_mask(g.xkbState, dep, lat, lock, 0, 0, group); }
void onKRepeat(void*, wl_keyboard*, int32_t rate, int32_t delay) { g.kbRate = rate; g.kbDelay = delay; }
void onKEnter(void*, wl_keyboard*, uint32_t, wl_surface*, wl_array*) { if (Pane* p = focusedPane()) p->session->focusChanged(true); }
void onKLeave(void*, wl_keyboard*, uint32_t, wl_surface*) { g.repeatKey = 0; if (Pane* p = focusedPane()) p->session->focusChanged(false); }
const wl_keyboard_listener kKeyboardListener = {onKKeymap, onKEnter, onKLeave, onKKey, onKMods, onKRepeat};

void onSeatCaps(void*, wl_seat* seat, uint32_t caps) {
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !g.pointer) { g.pointer = wl_seat_get_pointer(seat); wl_pointer_add_listener(g.pointer, &kPointerListener, nullptr); }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !g.keyboard) { g.keyboard = wl_seat_get_keyboard(seat); wl_keyboard_add_listener(g.keyboard, &kKeyboardListener, nullptr); }
}
const wl_seat_listener kSeatListener = {onSeatCaps, [](void*, wl_seat*, const char*) {}};

void onGlobal(void*, wl_registry* reg, uint32_t name, const char* iface, uint32_t version) {
    if (!std::strcmp(iface, wl_compositor_interface.name)) g.compositor = static_cast<wl_compositor*>(wl_registry_bind(reg, name, &wl_compositor_interface, std::min(version, 4u)));
    else if (!std::strcmp(iface, wl_shm_interface.name)) g.shm = static_cast<wl_shm*>(wl_registry_bind(reg, name, &wl_shm_interface, 1));
    else if (!std::strcmp(iface, wp_viewporter_interface.name) && !hidpi::disabled()) g.viewporter = static_cast<wp_viewporter*>(wl_registry_bind(reg, name, &wp_viewporter_interface, 1));
    else if (!std::strcmp(iface, wp_fractional_scale_manager_v1_interface.name) && !hidpi::disabled())
        g.fscaleMgr = static_cast<wp_fractional_scale_manager_v1*>(wl_registry_bind(reg, name, &wp_fractional_scale_manager_v1_interface, 1));
    else if (!std::strcmp(iface, ext_background_effect_manager_v1_interface.name)) {
        g.blurMgr = static_cast<ext_background_effect_manager_v1*>(wl_registry_bind(reg, name, &ext_background_effect_manager_v1_interface, 1));
        static const ext_background_effect_manager_v1_listener listener = {[](void*, ext_background_effect_manager_v1*, uint32_t flags) { g.blurCapable = (flags & EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR) != 0; }};
        ext_background_effect_manager_v1_add_listener(g.blurMgr, &listener, nullptr);
    } else if (!std::strcmp(iface, wp_cursor_shape_manager_v1_interface.name)) g.cursorMgr = static_cast<wp_cursor_shape_manager_v1*>(wl_registry_bind(reg, name, &wp_cursor_shape_manager_v1_interface, 1));
    else if (!std::strcmp(iface, wl_seat_interface.name)) {
        g.seat = static_cast<wl_seat*>(wl_registry_bind(reg, name, &wl_seat_interface, std::min(version, 5u)));
        wl_seat_add_listener(g.seat, &kSeatListener, nullptr);
    } else if (!std::strcmp(iface, xdg_wm_base_interface.name)) {
        g.wm = static_cast<xdg_wm_base*>(wl_registry_bind(reg, name, &xdg_wm_base_interface, 1));
        xdg_wm_base_add_listener(g.wm, &kWmListener, nullptr);
    }
}
const wl_registry_listener kRegistryListener = {onGlobal, [](void*, wl_registry*, uint32_t) {}};

bool connectWayland() {
    g.display = wl_display_connect(nullptr);
    if (!g.display) { std::fprintf(stderr, "end4pC-t3rminal: no Wayland display\n"); return false; }
    g.registry = wl_display_get_registry(g.display);
    wl_registry_add_listener(g.registry, &kRegistryListener, nullptr);
    if (wl_display_roundtrip(g.display) < 0 || !g.compositor || !g.shm || !g.wm) { std::fprintf(stderr, "end4pC-t3rminal: missing Wayland globals\n"); return false; }
    wl_display_roundtrip(g.display);
    g.surface = wl_compositor_create_surface(g.compositor);
    hidpi::attach(g.scale, g.surface, g.viewporter, g.fscaleMgr, [] { g.dirty = true; });
    g.xsurface = xdg_wm_base_get_xdg_surface(g.wm, g.surface);
    xdg_surface_add_listener(g.xsurface, &kXdgSurfaceListener, nullptr);
    g.toplevel = xdg_surface_get_toplevel(g.xsurface);
    xdg_toplevel_add_listener(g.toplevel, &kToplevelListener, nullptr);
    xdg_toplevel_set_title(g.toplevel, "T3rminal");
    xdg_toplevel_set_app_id(g.toplevel, "end4pC-t3rminal");
    xdg_toplevel_set_min_size(g.toplevel, kMinW, kMinH);
    wl_surface_commit(g.surface);
    return true;
}

void tick() {
    const auto now = Clock::now();
    if (g.repeatKey && now >= g.repeatAt) {
        if (!handleKey(g.repeatKey)) g.repeatKey = 0;
        g.repeatAt = now + std::chrono::milliseconds(std::max(1, 1000 / std::max(1, g.kbRate)));
    }
    if (mtimeOf(colorsPath()) != g_colorsStamp || mtimeOf(terminalThemePath()) != g.themeStamp) {
        loadColors();
        buildPalette();
        for (Tab& t : g.tabs) for (auto& [id, p] : t.panes) p.session->setPalette(g.palette);
        g.dirty = true;
    }
    t3r::Session::reapZombies();
    static Clock::time_point lastLook;
    if (g.rememberFolder && now - lastLook > std::chrono::seconds(1)) {  // the folder is kept while the shells are alive: at the end they are gone
        lastLook = now;
        const std::string cwd = focusedCwd();
        if (!cwd.empty() && cwd != g.lastFolder) { g.lastFolder = cwd; saveSettings(); }
    }
    if (!g.toast.empty() || g.bubbleMoving) g.dirty = true;
    if (!g.tabs.empty()) {
        for (auto& [id, p] : tab().panes) if (p.viewOff > 0 && std::chrono::duration<double>(now - p.scrolledAt).count() < 1.5) g.dirty = true;  // the scroll mark fades
        const bool blink = g.cursorBlink && focusedPane() && focusedPane()->session->cursor().blink;
        const bool on = !blink || std::chrono::duration_cast<std::chrono::milliseconds>(now - g.caretReset).count() / 530 % 2 == 0;
        if (on != g.caretOn) { g.caretOn = on; g.dirty = true; }
    }
}

// The shells that ended: a pane closes when its program is gone (the window with the last one).
void collectExited() {
    for (size_t ti = 0; ti < g.tabs.size();) {
        int gone = -1;
        for (auto& [id, p] : g.tabs[ti].panes) if (p.session->exited()) { gone = id; break; }
        if (gone < 0) { ti++; continue; }
        const size_t before = g.tabs.size();
        closePane(ti, gone);
        if (g.tabs.size() == before) continue;  // a pane went, the tab is still there: look at it again
    }
}

int pollTimeout() {
    int t = 140;
    if (g.bubbleMoving) t = 16;
    else if (!g.toast.empty() || (!g.tabs.empty() && focusedPane() && focusedPane()->viewOff > 0)) t = 100;
    if (g.repeatKey) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(g.repeatAt - Clock::now()).count();
        t = std::min<int>(t, static_cast<int>(std::max<long long>(1, left)));
    }
    return t;
}

void teardown() {
    g.tabs.clear();  // the shells get the hang-up
    t3r::Session::reapZombies();
    if (g.blurObj) ext_background_effect_surface_v1_destroy(g.blurObj);
    if (g.cursorDev) wp_cursor_shape_device_v1_destroy(g.cursorDev);
    if (g.frameCallback) wl_callback_destroy(g.frameCallback);
    if (g.toplevel) xdg_toplevel_destroy(g.toplevel);
    if (g.xsurface) xdg_surface_destroy(g.xsurface);
    hidpi::detach(g.scale);
    if (g.surface) wl_surface_destroy(g.surface);
    for (auto& b : g.buffers) b.clear();
    if (g.display) { wl_display_flush(g.display); wl_display_disconnect(g.display); }
    if (g.composeState) xkb_compose_state_unref(g.composeState);
    if (g.composeTable) xkb_compose_table_unref(g.composeTable);
    if (g.xkbState) xkb_state_unref(g.xkbState);
    if (g.xkbMap) xkb_keymap_unref(g.xkbMap);
    if (g.xkbCtx) xkb_context_unref(g.xkbCtx);
}

volatile sig_atomic_t g_term = 0;
void onTermSignal(int) { g_term = 1; }

int run(int argc, char** argv) {
    for (int i = 1; i < argc; i++)
        if (!std::strcmp(argv[i], "-e") || !std::strcmp(argv[i], "--")) { g.command.assign(argv + i + 1, argv + argc); break; }
    std::string lang;
    const std::string cfg = readFile(configPath());
    jsonValue(cfg, "language", lang);
    std::string mat, style, scale;
    matsym::assetsDir() = assetsDir();
    matsym::enabled() = jsonValue(cfg, "materialIcons", mat) && mat == "1";
    if (jsonValue(cfg, "iconScale", scale) && !scale.empty()) g_iconScale = std::clamp(std::atoi(scale.c_str()), 60, 150);
    if (jsonValue(cfg, "iconStyle", style) && !style.empty()) g_iconStyle = style;
    i18n::load(lang, assetsDir(), dataDir() + "/i18n");
    applyShellFont(fontFamilyFromConfig(dataDir() + "/config.json"), fontWeightFromConfig(dataDir() + "/config.json", "fontWeightText", 450), fontWeightFromConfig(dataDir() + "/config.json", "fontWeightTitle", 550));
    loadColors();
    buildPalette();
    loadSettings();
    if (!connectWayland()) return 1;
    g.xkbCtx = g.xkbCtx ? g.xkbCtx : xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    {  // dead keys and compose sequences, from the locale of the session
        const char* loc = std::getenv("LC_ALL");
        if (!loc || !*loc) loc = std::getenv("LC_CTYPE");
        if (!loc || !*loc) loc = std::getenv("LANG");
        g.composeTable = xkb_compose_table_new_from_locale(g.xkbCtx, loc && *loc ? loc : "C", XKB_COMPOSE_COMPILE_NO_FLAGS);
        if (g.composeTable) g.composeState = xkb_compose_state_new(g.composeTable, XKB_COMPOSE_STATE_NO_FLAGS);
    }
    cairo_surface_t* dummy = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    cairo_t* dcr = mkcr(dummy);
    g_measure = pango_cairo_create_layout(dcr);
    measureFont();
    newTab();

    std::signal(SIGTERM, onTermSignal);
    std::signal(SIGINT, onTermSignal);
    std::signal(SIGHUP, onTermSignal);
    std::signal(SIGPIPE, SIG_IGN);
    while (g.running && !g_term) {
        while (wl_display_prepare_read(g.display) != 0) wl_display_dispatch_pending(g.display);
        wl_display_flush(g.display);
        std::vector<pollfd> fds = {{wl_display_get_fd(g.display), POLLIN, 0}};
        std::vector<std::pair<int, int>> owners;  // (tab index, pane id) of each fd after the first
        for (size_t ti = 0; ti < g.tabs.size(); ti++)
            for (auto& [id, p] : g.tabs[ti].panes) {
                if (p.session->fd() < 0) continue;
                fds.push_back({p.session->fd(), static_cast<short>(POLLIN | (p.session->wantsWrite() ? POLLOUT : 0)), 0});
                owners.push_back({static_cast<int>(ti), id});
            }
        if (poll(fds.data(), static_cast<nfds_t>(fds.size()), pollTimeout()) < 0 && errno != EINTR) { wl_display_cancel_read(g.display); break; }
        if (fds[0].revents & POLLIN) wl_display_read_events(g.display);
        else wl_display_cancel_read(g.display);
        wl_display_dispatch_pending(g.display);
        if (fds[0].revents & (POLLERR | POLLHUP)) break;
        for (size_t i = 1; i < fds.size(); i++) {
            if (!(fds[i].revents & (POLLIN | POLLOUT | POLLHUP | POLLERR))) continue;
            const auto [ti, id] = owners[i - 1];
            if (static_cast<size_t>(ti) >= g.tabs.size()) continue;
            auto it = g.tabs[static_cast<size_t>(ti)].panes.find(id);
            if (it == g.tabs[static_cast<size_t>(ti)].panes.end()) continue;
            if (it->second.session->pump()) { afterOutput(it->second, id); if (ti == g.active) g.dirty = true; }
        }
        collectExited();
        tick();
        if (g.dirty) render();
    }
    if (!g.tabs.empty()) { const std::string cwd = focusedCwd(); if (!cwd.empty()) g.lastFolder = cwd; }
    saveSettings();
    teardown();
    g_object_unref(g_measure);
    cairo_destroy(dcr);
    cairo_surface_destroy(dummy);
    return 0;
}
