// What T3rminal draws: the rail with the tabs, the header, the panes with their text. Included once by terminal.cpp, inside its anonymous namespace.
#pragma once

bool hot(const Rect& r, int id, int arg = 0) {
    g.hits.push_back({r, id, arg});
    return g.hoverId == id && g.hoverArg == arg;
}

void discButton(cairo_t* cr, const Rect& r, int id, const char* ic, bool danger = false, int arg = 0, bool active = false) {
    const bool hov = hot(r, id, arg);
    Color bg = color(active ? "secondary_container" : "surface_container_high");
    const Color fg = danger && hov ? color("on_error_container") : color(active ? "on_secondary_container" : "on_surface");
    if (danger && hov) bg = color("error_container");
    src(cr, hov ? mix(fg, bg, 0.12) : bg);
    cairo_arc(cr, r.x + r.w / 2, r.y + r.h / 2, r.w / 2, 0, 2 * M_PI);
    cairo_fill(cr);
    icon(cr, ic, r.x + (r.w - 22) / 2, r.y + (r.h - 22) / 2, 22, fg);
}

// ---- the colours: the palette of the shell, and the 16 ANSI colours turned from it ----------------------------------------------------------
t3r::Rgb rgbOf(const Color& c) {
    auto byte = [](double v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255)); };
    return {false, byte(c.r), byte(c.g), byte(c.b)};
}
Color colorOf(const t3r::Rgb& c) { return {c.r / 255.0, c.g / 255.0, c.b / 255.0}; }

// The colours the shell writes for its terminals (kitty includes the same file): the 16 colours, the text, the background, the cursor, the selection,
// and the colours of the high part of the 256 palette that starship and other programs use. When the file is there it wins over what is derived below,
// so T3rminal looks like kitty does. Lines are `name  #rrggbb`.
std::string terminalThemePath() {
    const char* given = std::getenv("END4PC_KITTY_THEME");
    return given && *given ? given : envDir("XDG_STATE_HOME", homeDir() + "/.local/state") + "/quickshell/user/generated/terminal/kitty-theme.conf";
}
void loadTerminalTheme() {
    g.themeStamp = mtimeOf(terminalThemePath());
    std::ifstream f(terminalThemePath());
    std::string line;
    auto parse = [](const std::string& hex, t3r::Rgb& out) {
        if (hex.size() != 7 || hex[0] != '#') return false;
        const unsigned v = static_cast<unsigned>(std::strtoul(hex.c_str() + 1, nullptr, 16));
        out = {false, static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)};
        return true;
    };
    while (std::getline(f, line)) {
        std::stringstream ss(line);
        std::string key, value;
        ss >> key >> value;
        t3r::Rgb c;
        if (key.empty() || key[0] == '#' || !parse(value, c)) continue;
        if (key == "background") { g.palette.bg = c; g.paneBg = colorOf(c); }
        else if (key == "foreground") g.palette.fg = c;
        else if (key == "cursor") g.cursorColor = colorOf(c);
        else if (key == "selection_background") g.selBg = colorOf(c);
        else if (key == "selection_foreground") g.selFg = colorOf(c);
        else if (key.rfind("color", 0) == 0 && key.size() > 5 && std::all_of(key.begin() + 5, key.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)); })) {
            const int index = std::atoi(key.c_str() + 5);
            if (index < 16) g.palette.ansi[static_cast<size_t>(index)] = c;
            else if (index <= 255) g.palette.extra[index] = c;
        }
    }
}

// The terminal background is the lowest surface of the palette; the colours of the programs are fixed hues (green is green) at the lightness the
// palette uses for text, so they read on this background in both the light and the dark theme.
void buildPalette() {
    const Color bg = color("surface_container_lowest"), fg = color("on_surface");
    const bool dark = (0.2126 * bg.r + 0.7152 * bg.g + 0.0722 * bg.b) < 0.5;
    g.paneBg = bg;
    g.palette.fg = rgbOf(fg);
    g.palette.bg = rgbOf(bg);
    const double l = dark ? 0.68 : 0.36, lb = dark ? 0.78 : 0.28, s = 0.55;
    const double hues[6] = {0, 135, 48, 215, 295, 180};  // red green yellow blue magenta cyan
    auto& a = g.palette.ansi;
    a[0] = rgbOf(color("surface_container_highest"));
    a[8] = rgbOf(color("outline"));
    for (int i = 0; i < 6; i++) {
        a[static_cast<size_t>(1 + i)] = rgbOf(i == 0 ? mix(color("error"), fromHsl(0, s, l), 0.5) : fromHsl(hues[i], s, l));
        a[static_cast<size_t>(9 + i)] = rgbOf(fromHsl(hues[i], s, lb));
    }
    a[7] = rgbOf(color("on_surface_variant"));
    a[15] = rgbOf(fg);
    g.palette.extra.clear();
    g.cursorColor = color("primary");
    g.selBg = color("on_secondary_container");
    g.selFg = color("secondary_container");
    if (g.themeFromShell) loadTerminalTheme();
}

// ---- the font ------------------------------------------------------------------------------------------------------------------------------
const char* kMonoFamily = "JetBrainsMono Nerd Font Mono,JetBrains Mono,Hack,Adwaita Mono,DejaVu Sans Mono,Monospace";
PangoFontDescription* monoFont(bool bold, bool italic) {
    PangoFontDescription* d = pango_font_description_new();
    pango_font_description_set_family(d, g.fontFamily.empty() ? kMonoFamily : (g.fontFamily + ",Monospace").c_str());
    pango_font_description_set_absolute_size(d, g.fontPx * PANGO_SCALE);
    if (bold) pango_font_description_set_weight(d, PANGO_WEIGHT_BOLD);
    if (italic) pango_font_description_set_style(d, PANGO_STYLE_ITALIC);
    return d;
}
void measureFont() {
    PangoFontDescription* d = monoFont(false, false);
    pango_layout_set_font_description(g_measure, d);
    pango_font_description_free(d);
    pango_layout_set_width(g_measure, -1);
    pango_layout_set_text(g_measure, "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM", -1);
    PangoRectangle ink, logical;
    pango_layout_get_extents(g_measure, &ink, &logical);
    g.charW = logical.width / 40.0 / PANGO_SCALE;
    g.lineH = std::ceil(g.fontPx * g.lineScale / 100.0);
    g.textDy = std::max(0.0, (g.lineH - logical.height / static_cast<double>(PANGO_SCALE)) / 2);
}

// ---- the text of one pane ------------------------------------------------------------------------------------------------------------------
bool selectedCell(const Pane& p, int paneId, int line, int col) {
    if (g.sel.pane != paneId) return false;
    int l0 = g.sel.l0, c0 = g.sel.c0, l1 = g.sel.l1, c1 = g.sel.c1;
    if (l1 < l0 || (l1 == l0 && c1 < c0)) { std::swap(l0, l1); std::swap(c0, c1); }
    (void)p;
    if (line < l0 || line > l1) return false;
    if (line == l0 && col < c0) return false;
    if (line == l1 && col > c1) return false;
    return true;
}

#include "boxdraw.h"

struct Run {
    std::string text;
    double x = 0;
    Color fg;
    bool bold = false, italic = false;
};

struct PaneDrawer {
    cairo_t* cr;
    PangoLayout* layout;
    PangoFontDescription* fonts[4];
    PaneDrawer(cairo_t* c) : cr(c), layout(pango_cairo_create_layout(c)) {
        for (int i = 0; i < 4; i++) fonts[i] = monoFont(i & 1, i & 2);
    }
    ~PaneDrawer() {
        for (auto* f : fonts) pango_font_description_free(f);
        g_object_unref(layout);
    }
    void flush(Run& r, double y) {
        if (r.text.empty()) return;
        pango_layout_set_font_description(layout, fonts[(r.bold ? 1 : 0) | (r.italic ? 2 : 0)]);
        pango_layout_set_text(layout, r.text.c_str(), -1);
        src(cr, r.fg);
        cairo_move_to(cr, r.x, y + g.textDy);
        pango_cairo_show_layout(cr, layout);
        r.text.clear();
    }
};

void drawPaneText(cairo_t* cr, Pane& p, int paneId, bool focused) {
    t3r::Session& s = *p.session;
    PaneDrawer pd(cr);
    const Color defFg = colorOf(g.palette.fg), defBg = g.paneBg;
    const int rows = s.rows(), cols = s.cols();
    const int base = s.totalLines() - rows - p.viewOff;
    const t3r::Cursor cur = s.cursor();
    const double x0 = p.inner.x, y0 = p.inner.y;
    cairo_save(cr);
    cairo_rectangle(cr, p.box.x + 4, p.inner.y, p.box.w - 8, rows * g.lineH);
    cairo_clip(cr);
    for (int r = 0; r < rows; r++) {
        const int line = base + r;
        const double y = y0 + r * g.lineH;
        Run run;
        bool haveRun = false;
        for (int c = 0; c < cols; c++) {
            const t3r::Cell ce = s.cell(line, c);
            if (ce.ch == t3r::kNoGlyph) continue;
            Color fg = ce.fg.isDefault ? defFg : colorOf(ce.fg), bg = ce.bg.isDefault ? defBg : colorOf(ce.bg);
            bool hasBg = !ce.bg.isDefault;
            if (ce.flags & t3r::Reverse) { std::swap(fg, bg); hasBg = true; }
            const bool isCursor = focused && g.caretOn && cur.visible && p.viewOff == 0 && line == base + cur.row && c == cur.col && cur.shape == VTERM_PROP_CURSORSHAPE_BLOCK && !s.exited();
            const bool isSel = selectedCell(p, paneId, line, c);
            if (isSel && !isCursor) { bg = g.selBg; fg = g.selFg; hasBg = true; }
            if (isCursor) { bg = g.cursorColor; fg = defBg; hasBg = true; }
            const double x = x0 + c * g.charW, w = ce.width * g.charW;
            if (hasBg) { src(cr, bg); cairo_rectangle(cr, x, y, w, g.lineH); cairo_fill(cr); }
            if (ce.flags & t3r::Conceal) continue;
            const bool plain = ce.ch == ' ' && !ce.combining;
            const bool ascii = ce.ch < 0x80 && ce.width == 1;
            if (!plain && ascii) {  // letters of one style go out as one run (the font is monospace); anything else is placed on its own cell
                if (haveRun && (run.bold != !!(ce.flags & t3r::Bold) || run.italic != !!(ce.flags & t3r::Italic) || run.fg.r != fg.r || run.fg.g != fg.g || run.fg.b != fg.b
                                || run.x + run.text.size() * g.charW > x + 0.5 || run.x + run.text.size() * g.charW < x - 0.5)) { pd.flush(run, y); haveRun = false; }
                if (!haveRun) { run.x = x; run.fg = fg; run.bold = ce.flags & t3r::Bold; run.italic = ce.flags & t3r::Italic; haveRun = true; }
                run.text.push_back(static_cast<char>(ce.ch));
            } else if (!plain) {
                pd.flush(run, y);
                haveRun = false;
                const double bx = std::round(x), by = std::round(y);  // (on whole pixels, so neighbours meet without a seam)
                if (drawBoxChar(cr, ce.ch, bx, by, std::round(x + w) - bx, std::round(y + g.lineH) - by, g.fontPx / 10.0, fg)) continue;
                Run one;
                one.x = x;
                one.fg = fg;
                one.bold = ce.flags & t3r::Bold;
                one.italic = ce.flags & t3r::Italic;
                t3r::appendUtf8(one.text, ce.ch);
                if (ce.combining) t3r::appendUtf8(one.text, ce.combining);
                pd.flush(one, y);
            } else if (haveRun) { pd.flush(run, y); haveRun = false; }
            if (ce.flags & t3r::Underline) { src(cr, fg); cairo_rectangle(cr, x, y + g.lineH - 3, w, 1); cairo_fill(cr); }
            if (ce.flags & t3r::Strike) { src(cr, fg); cairo_rectangle(cr, x, y + g.lineH / 2, w, 1); cairo_fill(cr); }
        }
        pd.flush(run, y);
    }
    // a cursor that is not the filled block: a bar or an underline, or the outline when the pane does not have the keyboard
    if (cur.visible && p.viewOff == 0 && cur.row < rows && !s.exited() && (g.caretOn || !focused)) {
        const double x = x0 + cur.col * g.charW, y = y0 + cur.row * g.lineH;
        src(cr, g.cursorColor);
        if (!focused) {
            cairo_set_line_width(cr, 1.5);
            cairo_rectangle(cr, x + 0.75, y + 0.75, g.charW - 1.5, g.lineH - 1.5);
            cairo_stroke(cr);
        } else if (cur.shape == VTERM_PROP_CURSORSHAPE_UNDERLINE) { cairo_rectangle(cr, x, y + g.lineH - 3, g.charW, 3); cairo_fill(cr); }
        else if (cur.shape != VTERM_PROP_CURSORSHAPE_BLOCK) { cairo_rectangle(cr, x, y, 2, g.lineH); cairo_fill(cr); }
    }
    cairo_restore(cr);
}

// The scroll bar: hidden at rest, it shows while the view is scrolled and then fades.
void drawScrollMark(cairo_t* cr, const Pane& p) {
    const t3r::Session& s = *p.session;
    const double age = std::chrono::duration<double>(Clock::now() - p.scrolledAt).count();
    const double alpha = age < 0.9 ? 1.0 : std::max(0.0, 1.0 - (age - 0.9) / 0.5);
    if (alpha <= 0 || s.scrollback() == 0) return;
    const double track = s.rows() * g.lineH, total = s.totalLines();
    const double h = std::max(24.0, track * s.rows() / total);
    const double top = (track - h) * (total - s.rows() - p.viewOff) / std::max(1.0, total - s.rows());
    src(cr, color("on_surface_variant"), 0.55 * alpha);
    rrect(cr, p.box.x + p.box.w - 9, p.inner.y + top, 4, h, 2);
    cairo_fill(cr);
}

// A surface of the window that is translucent as a whole: it replaces what is under it (the window background) instead of stacking on it, so
// the see-through is the same everywhere, as in kitty.
void fillSolid(cairo_t* cr, const Color& c) {
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    src(cr, c, g.opacity / 100.0);
    cairo_fill(cr);
    cairo_restore(cr);
}

void drawPane(cairo_t* cr, int id, Pane& p, bool focused, bool multi) {
    const Rect& b = p.box;
    rrect(cr, b.x, b.y, b.w, b.h, kPaneRadius);
    fillSolid(cr, g.paneBg);
    hot(b, PaneArea, id);
    drawPaneText(cr, p, id, focused);
    drawScrollMark(cr, p);
    if (multi) {  // with more than one pane, the one that has the keyboard has the outline of the primary colour
        src(cr, color(focused ? "primary" : "outline_variant"));
        cairo_set_line_width(cr, focused ? 2 : 1);
        rrect(cr, b.x + 1, b.y + 1, b.w - 2, b.h - 2, kPaneRadius - 1);
        cairo_stroke(cr);
    }
}

// ---- the rail ----------------------------------------------------------------------------------------------------------------------------
std::string baseName(const std::string& path) {
    if (path.empty() || path == "/") return "/";
    const size_t e = path.find_last_not_of('/'), s = path.rfind('/', e);
    return path.substr(s == std::string::npos ? 0 : s + 1, e - (s == std::string::npos ? -1 : static_cast<int>(s)));
}
// The folder the shell is in (the name of a tab); the header and the title of the window prefer what the program says (the title it sets).
std::string paneFolder(const Pane& p) {
    const std::string cwd = p.session ? p.session->cwd() : "";
    return cwd.empty() ? std::string(i18n::tr("Terminal")) : (cwd == homeDir() ? "~" : baseName(cwd));
}
std::string paneLabel(const Pane& p) {
    if (p.session && !p.session->title().empty()) return p.session->title();
    return paneFolder(p);
}

void drawRail(cairo_t* cr, const Rect& rail) {
    rrect(cr, rail.x, rail.y, rail.w, rail.h, 28);
    fillSolid(cr, color("surface_container"));
    const double cx = rail.x + rail.w / 2;
    // the button for a new tab: the floating button of the rail
    const Rect add{cx - 28, rail.y + 16, 56, 56};
    const bool addHov = hot(add, BtnNewTab);
    src(cr, color("primary_container"));
    rrect(cr, add.x, add.y, add.w, add.h, 16);
    cairo_fill(cr);
    if (addHov) { src(cr, color("on_primary_container"), 0.08); rrect(cr, add.x, add.y, add.w, add.h, 16); cairo_fill(cr); }
    icon(cr, "add-circle", add.x + 16, add.y + 16, 24, color("on_primary_container"));

    const double listTop = add.y + add.h + 16, listH = rail.y + rail.h - 16 - listTop, pitch = 68;
    g.railMax = std::max(0.0, g.tabs.size() * pitch - listH);
    g.railScroll = std::clamp(g.railScroll, 0.0, g.railMax);
    cairo_save(cr);
    cairo_rectangle(cr, rail.x, listTop, rail.w, listH);
    cairo_clip(cr);
    const Rect visible{rail.x, listTop, rail.w, listH};
    for (size_t i = 0; i < g.tabs.size(); i++) {
        const double y = listTop + static_cast<double>(i) * pitch - g.railScroll;
        if (y + pitch < listTop || y > listTop + listH) continue;
        const bool on = static_cast<int>(i) == g.active;
        const Rect item{rail.x + 4, y, rail.w - 8, pitch - 4};
        const Rect pill{cx - 28, y + 2, 56, 32};
        const Rect clipped{item.x, std::max(item.y, visible.y), item.w, std::min(item.y + item.h, visible.y + visible.h) - std::max(item.y, visible.y)};
        const bool hov = clipped.h > 0 && hot(clipped, RailTab, static_cast<int>(i));
        if (on) { src(cr, color("secondary_container")); rrect(cr, pill.x, pill.y, pill.w, pill.h, 16); cairo_fill(cr); }
        else if (hov) { src(cr, color("on_surface"), 0.08); rrect(cr, pill.x, pill.y, pill.w, pill.h, 16); cairo_fill(cr); }
        icon(cr, "code-square", cx - 12, pill.y + 4, 24, color(on ? "on_secondary_container" : "on_surface_variant"));
        const Tab& t = g.tabs[i];
        const auto fp = t.panes.find(t.focus);
        const std::string label = fp == t.panes.end() ? "" : paneFolder(fp->second);
        text(cr, label, item.x, y + 38, 12, on, color(on ? "on_surface" : "on_surface_variant"), 1, item.w, 1);
        if (hov && g.tabs.size() > 1) {  // the small cross to close it
            const Rect x{pill.x + pill.w - 14, pill.y - 4, 20, 20};
            const bool xh = hot(x, RailTabClose, static_cast<int>(i));
            src(cr, xh ? color("error_container") : color("surface_container_highest"));
            cairo_arc(cr, x.x + 10, x.y + 10, 10, 0, 2 * M_PI);
            cairo_fill(cr);
            icon(cr, "close-circle", x.x + 3, x.y + 3, 14, color(xh ? "on_error_container" : "on_surface"));
        }
    }
    cairo_restore(cr);
}

// ---- the window --------------------------------------------------------------------------------------------------------------------------
void drawToast(cairo_t* cr, int W, int H) {
    if (g.toast.empty()) return;
    if (std::chrono::duration<double>(Clock::now() - g.toastAt).count() > 2.5) { g.toast.clear(); return; }
    const double w = std::min(W - 48.0, textWidth(g.toast, 15, false) + 48), x = (W - w) / 2, y = H - kPad - 64;
    src(cr, color("inverse_surface"));
    rrect(cr, x, y, w, 48, 14);
    cairo_fill(cr);
    text(cr, g.toast, x + 24, y + 14, 15, false, color("inverse_on_surface"), 1, w - 48);
}

Tab& tab() { return g.tabs[static_cast<size_t>(g.active)]; }
Pane* focusedPane() {
    if (g.tabs.empty()) return nullptr;
    Tab& t = tab();
    const auto it = t.panes.find(t.focus);
    return it == t.panes.end() ? nullptr : &it->second;
}

// The boxes of the panes of the active tab, and the size in cells each session is told (the programs get SIGWINCH only when it changes).
void layoutPanes(const Rect& area) {
    Tab& t = tab();
    std::map<int, t3r::Box> boxes;
    t3r::arrange(t.root.get(), {area.x, area.y, area.w, area.h}, kPaneGap, boxes);
    for (auto& [id, pane] : t.panes) {
        const t3r::Box& b = boxes[id];
        pane.box = {b.x, b.y, b.w, b.h};
        const double padX = g.padding, padY = g.padding * 0.75;
        pane.inner = {b.x + padX, b.y + padY, std::max(g.charW, b.w - 2 * padX), std::max(g.lineH, b.h - 2 * padY)};
        pane.session->resize(std::max(1, static_cast<int>(pane.inner.h / g.lineH)), std::max(2, static_cast<int>(pane.inner.w / g.charW)));
    }
}

// ---- the tooltips: the bubbles of the shell (the same as the screenshot tool), at the same quick pace -----------------------------------------
const char* tooltipFor(int id, int arg) {
    (void)arg;
    switch (id) {
        case BtnNewTab: return "New tab  (Ctrl+Shift+T)";
        case RailTabClose: return "Close the tab";
        case BtnSettings: return g.settingsOpen ? "Back to the terminal  (Esc)" : "Settings";
        case BtnSplitRight: return "Split side by side  (Ctrl+Shift+D)";
        case BtnSplitDown: return "Split one over the other  (Ctrl+Shift+E)";
        case BtnClosePane: return "Close the pane  (Ctrl+Shift+W)";
        case BtnClose: return "Close the window";
        case BtnMinimize: return "Minimize";
        case BtnMaximize: return winctl::maximized ? "Restore" : "Maximize";
        default: return nullptr;
    }
}
void drawTooltip(cairo_t* cr, int W, int H) {
    const char* tip = g.inside ? tooltipFor(g.hoverId, g.hoverArg) : nullptr;
    const Hit* hit = nullptr;
    if (tip) for (auto it = g.hits.rbegin(); it != g.hits.rend(); ++it) if (it->id == g.hoverId && it->arg == g.hoverArg) { hit = &*it; break; }
    if (tip && hit) bubbleShow(g.bubble, std::to_string(g.hoverId) + ":" + std::to_string(g.hoverArg), i18n::tr(tip), hit->r.x, hit->r.y, hit->r.w, hit->r.h, W, H);
    else bubbleHide(g.bubble);
    const Color bg = color("inverse_surface"), fg = color("inverse_on_surface");
    g.bubbleMoving = bubbleDraw(cr, g.bubble, {bg.r, bg.g, bg.b}, {fg.r, fg.g, fg.b}, nullptr, 0.18);
}

#include "settings_page.h"

// The rail and the header; gives back the space that is left for the panes.
Rect drawChrome(cairo_t* cr, int W, int H) {
    const double railTop = kPad + kHeaderH + kPaneGap;  // the rail and the panes start at the same height, under the header
    const Rect rail{kPad, railTop, kRailW, H - kPad - railTop};
    drawRail(cr, rail);
    const double left = rail.x + rail.w + kPaneGap, right = W - kPad;
    // the header: the title of the pane that has the keyboard, the split buttons and the buttons of the window
    const double y = kPad, h = kHeaderH;
    const double closeX = right - h;
    double rx = closeX - 6 - h;
    winctl::buttons(rx, h, BtnMinimize, BtnMaximize, [&](double bx, int id, const char* ic) { discButton(cr, {bx, y, h, h}, id, ic); });
    discButton(cr, {closeX, y, h, h}, BtnClose, "close-circle", true);
    discButton(cr, {rx, y, h, h}, BtnClosePane, "close-square");
    rx -= h + 6;
    discButton(cr, {rx, y, h, h}, BtnSplitDown, "square-top-down");
    rx -= h + 6;
    discButton(cr, {rx, y, h, h}, BtnSplitRight, "sidebar-minimalistic");
    rx -= h + 6;
    discButton(cr, {rx, y, h, h}, BtnSettings, "settings-minimalistic", false, 0, g.settingsOpen);
    const Pane* fp = focusedPane();
    const std::string title = g.settingsOpen ? std::string(i18n::tr("Settings")) : fp ? paneLabel(*fp) : "";
    {  // the mark of the program (the shape, as in the sidebar of Fil3s) and its name, then the title
        const double mark = 40, markX = static_cast<double>(kPad), markY = y + (h - mark) / 2, nameX = markX + mark + 12;
        shapePath(cr, "Cookie12Sided", markX, markY, mark);
        src(cr, color("primary_container"));
        cairo_fill(cr);
        icon(cr, "code-square", markX + 10, markY + 10, 20, color("on_primary_container"));
        text(cr, "T3rminal", nameX, y + (h - textHeight("T3rminal", 20, true)) / 2, 20, true, color("on_surface"));
        const double titleX = nameX + textWidth("T3rminal", 20, true) + 20;
        if (!title.empty() && rx - 24 > titleX + 40) text(cr, title, titleX, y + (h - 24) / 2, 18, false, color("on_surface_variant"), 1, rx - titleX - 24);
    }
    const double top = y + h + kPaneGap;
    return {left, top, right - left, H - kPad - top};
}

void drawWindow(cairo_t* cr, int W, int H) {
    g.hits.clear();
    winctl::windowPath(cr, W, H);
    src(cr, color("background"), g.opacity / 100.0);
    cairo_fill(cr);
    Rect area{kPad, kPad, W - 2.0 * kPad, H - 2.0 * kPad};  // without the chrome (Ctrl+Shift+B): only the space to work in
    if (g.chrome) area = drawChrome(cr, W, H);
    if (g.settingsOpen) drawSettings(cr, area);
    else {
        layoutPanes(area);
        Tab& t = tab();
        const bool multi = t.panes.size() > 1;
        for (auto& [id, pane] : t.panes) drawPane(cr, id, pane, id == t.focus, multi);
    }
    drawToast(cr, W, H);
    drawTooltip(cr, W, H);
}
