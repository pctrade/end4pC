// The settings of T3rminal as a page of the window (the gear in the header): groups of rows with a switch, a segmented button, a slider or chips,
// no file to edit. Included by ui.h, inside the anonymous namespace of terminal.cpp. The window part (what a change does, the keys) is in window.h.
#pragma once

void changed(const std::string& key);  // window.h: applies a setting that was just changed and saves them

enum class SKind { Toggle, Segment, Slider, Chips };
using Choices = std::vector<std::pair<std::string, std::string>>;  // value, label

struct SRow {
    SKind kind;
    int page;
    const char* key;
    const char* title;
    const char* desc;
    Choices choices;  // segmented buttons (chips take theirs from chipChoices)
    double min = 0, max = 0, step = 1;
    const char* unit = "";
    std::function<std::string()> get;
    std::function<void(const std::string&)> set;
};

constexpr const char* kSettingsPages[] = {"Appearance", "Text", "Cursor", "Shell", "Behaviour"};

Choices chipChoices(const SRow& r) {
    Choices out = {{"", "Automatic"}};
    for (const std::string& v : std::string(r.key) == "fontFamily" ? g.fonts : g.shells) out.push_back({v, v});
    return out;
}

const std::vector<SRow>& settingRows() {
    auto num = [](int& field) { return [&field] { return std::to_string(field); }; };
    auto toggle = [](bool& field, const char* key) {
        return std::pair<std::function<std::string()>, std::function<void(const std::string&)>>{
            [&field] { return std::string(field ? "1" : "0"); }, [&field, key](const std::string& v) { field = v == "1"; changed(key); }};
    };
    auto setNum = [](int& field, const char* key) { return [&field, key](const std::string& v) { field = std::atoi(v.c_str()); changed(key); }; };
    static const std::vector<SRow> rows = [&] {
        std::vector<SRow> r;
        auto themeT = toggle(g.themeFromShell, "theme");
        r.push_back({SKind::Segment, 0, "theme", "Colours", "The colours the shell writes for its terminals (the wallpaper and the theme), or the ones derived from its palette.",
                     {{"1", "Shell theme"}, {"0", "Derived"}}, 0, 0, 1, "", themeT.first, themeT.second});
        r.push_back({SKind::Slider, 0, "opacity", "Background opacity", "How solid the background is. Less than 100 % lets the wallpaper show through, blurred when the desktop does it. The text stays solid.", {}, 30, 100, 5, "%", num(g.opacity), setNum(g.opacity, "opacity")});
        r.push_back({SKind::Slider, 0, "padding", "Padding", "The space between the text and the edge of a pane.", {}, 4, 40, 2, "px", num(g.padding), setNum(g.padding, "padding")});

        r.push_back({SKind::Chips, 1, "fontFamily", "Font", "A monospace font of this computer. A Nerd Font gives starship and eza their icons.", {}, 0, 0, 1, "",
                     [] { return g.fontFamily; }, [](const std::string& v) { g.fontFamily = v; changed("fontFamily"); }});
        r.push_back({SKind::Slider, 1, "fontSize", "Size", "The size of the text of every new window (Ctrl+plus and Ctrl+minus change it only in this one).", {}, kMinFont, kMaxFont, 1, "px", num(g.baseFontPx), setNum(g.baseFontPx, "fontSize")});
        r.push_back({SKind::Slider, 1, "lineHeight", "Line height", "The height of a line, as a share of the size of the text.", {}, 100, 180, 5, "%", num(g.lineScale), setNum(g.lineScale, "lineHeight")});

        r.push_back({SKind::Segment, 2, "cursor", "Shape", "The cursor until a program asks for another one (a text editor does).",
                     {{"beam", "Beam"}, {"block", "Block"}, {"underline", "Underline"}}, 0, 0, 1, "",
                     [] { return std::string(g.cursorStyle == VTERM_PROP_CURSORSHAPE_BLOCK ? "block" : g.cursorStyle == VTERM_PROP_CURSORSHAPE_UNDERLINE ? "underline" : "beam"); },
                     [](const std::string& v) { g.cursorStyle = v == "block" ? VTERM_PROP_CURSORSHAPE_BLOCK : v == "underline" ? VTERM_PROP_CURSORSHAPE_UNDERLINE : VTERM_PROP_CURSORSHAPE_BAR_LEFT; changed("cursor"); }});
        auto blinkT = toggle(g.cursorBlink, "blink");
        r.push_back({SKind::Toggle, 2, "blink", "Blink", "The cursor goes on and off while the pane has the keyboard.", {}, 0, 0, 1, "", blinkT.first, blinkT.second});

        r.push_back({SKind::Chips, 3, "shell", "Shell", "What a new tab or pane runs. Your login shell is not changed. Automatic is fish when it is installed, else your own shell.", {}, 0, 0, 1, "",
                     [] { return g.shell; }, [](const std::string& v) { g.shell = v; changed("shell"); }});
        auto rememberT = toggle(g.rememberFolder, "remember");
        r.push_back({SKind::Toggle, 3, "remember", "Open where I left off", "A new window starts in the folder the last one was in.", {}, 0, 0, 1, "", rememberT.first, rememberT.second});

        auto copyT = toggle(g.copyOnSelect, "copyOnSelect");
        r.push_back({SKind::Toggle, 4, "copyOnSelect", "Copy on select", "What you select is also copied to the clipboard (it always goes to the middle button).", {}, 0, 0, 1, "", copyT.first, copyT.second});
        r.push_back({SKind::Segment, 4, "scrollback", "History", "The lines that stay to scroll back to in each pane.",
                     {{"1000", "1 000"}, {"10000", "10 000"}, {"50000", "50 000"}, {"100000", "100 000"}}, 0, 0, 1, "", num(g.scrollbackLines), setNum(g.scrollbackLines, "scrollback")});
        r.push_back({SKind::Slider, 4, "wheel", "Wheel speed", "The lines the history moves for each notch of the wheel.", {}, 1, 10, 1, "lines", num(g.wheelLines), setNum(g.wheelLines, "wheel")});
        return r;
    }();
    return rows;
}

// ---- drawing -----------------------------------------------------------------------------------------------------------------------------
constexpr double kSetPad = 28, kSetControlGap = 32, kSliderW = 200, kSetRowMin = 72;

bool hitClipped(const Rect& r, const Rect& view, int id, int arg) {  // the part of a row that is inside the visible area is what can be clicked
    const double x0 = std::max(r.x, view.x), y0 = std::max(r.y, view.y), x1 = std::min(r.x + r.w, view.x + view.w), y1 = std::min(r.y + r.h, view.y + view.h);
    if (x1 <= x0 || y1 <= y0) return false;
    return hot({x0, y0, x1 - x0, y1 - y0}, id, arg);
}

double segmentWidth(const std::string& label) { return std::max(72.0, textWidth(i18n::tr(label.c_str()), 14, true) + 32); }
double controlWidth(const SRow& r) {
    switch (r.kind) {
        case SKind::Toggle: return 52;
        case SKind::Slider: return kSliderW + 12 + 64;
        case SKind::Segment: { double w = 0; for (const auto& c : r.choices) w += segmentWidth(c.second); return w; }
        default: return 0;
    }
}

// The chips of a row, wrapped to `width`: their rectangles (relative to the top left) and the height they take.
double layoutChips(const Choices& choices, double width, std::vector<Rect>& out) {
    out.clear();
    double x = 0, y = 0;
    for (const auto& c : choices) {
        const double w = textWidth(i18n::tr(c.second.c_str()), 14, false) + 32;
        if (x > 0 && x + w > width) { x = 0; y += 40; }
        out.push_back({x, y, w, 32});
        x += w + 8;
    }
    return y + 32;
}

void drawSwitch(cairo_t* cr, const Rect& r, bool on, bool hov) {
    if (on) { src(cr, color("primary")); rrect(cr, r.x, r.y, r.w, r.h, r.h / 2); cairo_fill(cr); }
    else {
        src(cr, color("surface_container_highest"));
        rrect(cr, r.x, r.y, r.w, r.h, r.h / 2);
        cairo_fill(cr);
        src(cr, color("outline"));
        cairo_set_line_width(cr, 2);
        rrect(cr, r.x + 1, r.y + 1, r.w - 2, r.h - 2, r.h / 2 - 1);
        cairo_stroke(cr);
    }
    const double d = on ? 24 : 16, cx = on ? r.x + r.w - 4 - 12 : r.x + 8 + 8, cy = r.y + r.h / 2;
    if (hov) { src(cr, color(on ? "primary" : "on_surface"), 0.12); cairo_arc(cr, cx, cy, 20, 0, 2 * M_PI); cairo_fill(cr); }
    src(cr, color(on ? "on_primary" : "outline"));
    cairo_arc(cr, cx, cy, d / 2, 0, 2 * M_PI);
    cairo_fill(cr);
}

void drawSegments(cairo_t* cr, const SRow& row, int rowIndex, double x, double y, const Rect& view) {
    const std::string value = row.get();
    double w = 0;
    for (const auto& c : row.choices) w += segmentWidth(c.second);
    src(cr, color("outline"));
    cairo_set_line_width(cr, 1);
    rrect(cr, x + 0.5, y + 0.5, w - 1, 39, 19.5);
    cairo_stroke(cr);
    double sx = x;
    for (size_t i = 0; i < row.choices.size(); i++) {
        const double sw = segmentWidth(row.choices[i].second);
        const bool on = row.choices[i].first == value, hov = hitClipped({sx, y, sw, 40}, view, SetSegment, rowIndex * 1000 + static_cast<int>(i));
        cairo_save(cr);
        rrect(cr, x, y, w, 40, 20);
        cairo_clip(cr);
        if (on) { src(cr, color("secondary_container")); cairo_rectangle(cr, sx, y, sw, 40); cairo_fill(cr); }
        else if (hov) { src(cr, color("on_surface"), 0.08); cairo_rectangle(cr, sx, y, sw, 40); cairo_fill(cr); }
        cairo_restore(cr);
        if (i > 0) { src(cr, color("outline")); cairo_rectangle(cr, sx, y, 1, 40); cairo_fill(cr); }
        text(cr, i18n::tr(row.choices[i].second.c_str()), sx, y + 10, 14, true, color(on ? "on_secondary_container" : "on_surface"), 1, sw, 1);
        sx += sw;
    }
}

void drawSlider(cairo_t* cr, const SRow& row, int rowIndex, double x, double cy, const Rect& view) {
    const double value = std::atof(row.get().c_str());
    const double t = std::clamp((value - row.min) / (row.max - row.min), 0.0, 1.0);
    const Rect track{x, cy - 12, kSliderW, 24};
    g.sliderTracks[rowIndex] = track;
    const bool hov = hitClipped(track, view, SetSlider, rowIndex * 1000) || g.dragSlider == rowIndex;
    const double hx = x + t * kSliderW;
    src(cr, color("secondary_container"));
    rrect(cr, hx + 6, cy - 3, std::max(0.0, x + kSliderW - hx - 6), 6, 3);
    cairo_fill(cr);
    src(cr, color("primary"));
    rrect(cr, x, cy - 3, std::max(0.0, hx - 6 - x), 6, 3);
    cairo_fill(cr);
    const double hw = hov ? 3 : 4, hh = hov ? 28 : 24;
    src(cr, color("primary"));
    rrect(cr, hx - hw / 2, cy - hh / 2, hw, hh, hw / 2);
    cairo_fill(cr);
    const std::string label = row.get() + (row.unit[0] ? " " + std::string(i18n::tr(row.unit)) : "");
    text(cr, label, x + kSliderW + 12, cy - 10, 14, false, color("on_surface_variant"), 1, 64);
}

void drawSettingRow(cairo_t* cr, const SRow& row, int rowIndex, double x0, double x1, double& y, const Rect& view) {
    const double controlW = row.kind == SKind::Chips ? 0 : controlWidth(row);
    const double textW = x1 - x0 - (controlW > 0 ? controlW + kSetControlGap : 0);
    const std::string title = i18n::tr(row.title), desc = i18n::tr(row.desc);
    const double descH = textHeight(desc, 13, false, textW);
    double h = std::max(kSetRowMin, 20 + 22 + 4 + descH + 20);
    std::vector<Rect> chips;
    Choices choices;
    if (row.kind == SKind::Chips) { choices = chipChoices(row); h += 12 + layoutChips(choices, x1 - x0, chips) - 8; }
    text(cr, title, x0, y + 20, 16, true, color("on_surface"), 1, textW);
    text(cr, desc, x0, y + 20 + 22 + 4, 13, false, color("on_surface_variant"), 1, textW, 0, true);
    const double cx = x1 - controlW, cy = y + (row.kind == SKind::Chips ? 36 : h / 2);
    switch (row.kind) {
        case SKind::Toggle: {
            const Rect r{cx, cy - 16, 52, 32};
            drawSwitch(cr, r, row.get() == "1", hitClipped(r, view, SetToggle, rowIndex * 1000));
            break;
        }
        case SKind::Segment: drawSegments(cr, row, rowIndex, cx, cy - 20, view); break;
        case SKind::Slider: drawSlider(cr, row, rowIndex, cx, cy, view); break;
        case SKind::Chips: {
            const std::string value = row.get();
            const double top = y + 20 + 22 + 4 + descH + 12;
            for (size_t i = 0; i < chips.size(); i++) {
                const Rect c{x0 + chips[i].x, top + chips[i].y, chips[i].w, 32};
                const bool on = choices[i].first == value, hov = hitClipped(c, view, SetChip, rowIndex * 1000 + static_cast<int>(i));
                if (on) { src(cr, color("secondary_container")); rrect(cr, c.x, c.y, c.w, c.h, 8); cairo_fill(cr); }
                else { src(cr, color("outline")); cairo_set_line_width(cr, 1); rrect(cr, c.x + 0.5, c.y + 0.5, c.w - 1, c.h - 1, 7.5); cairo_stroke(cr); }
                if (hov) { src(cr, color("on_surface"), 0.08); rrect(cr, c.x, c.y, c.w, c.h, 8); cairo_fill(cr); }
                text(cr, i18n::tr(choices[i].second.c_str()), c.x, c.y + 6, 14, on, color(on ? "on_secondary_container" : "on_surface_variant"), 1, c.w, 1);
            }
            break;
        }
    }
    y += h;
    src(cr, color("outline_variant"), 0.6);
    cairo_rectangle(cr, x0, y, x1 - x0, 1);
    cairo_fill(cr);
}

void drawSettings(cairo_t* cr, const Rect& area) {
    rrect(cr, area.x, area.y, area.w, area.h, 28);
    fillSolid(cr, color("surface_container"));
    // the pages of the settings: pills in a row
    double x = area.x + kSetPad;
    const double tabY = area.y + 20;
    for (int i = 0; i < 5; i++) {
        const std::string label = i18n::tr(kSettingsPages[i]);
        const double w = textWidth(label, 14, true) + 40;
        const Rect r{x, tabY, w, 40};
        const bool on = i == g.settingsPage, hov = hot(r, SetTab, i);
        if (on) { src(cr, color("secondary_container")); rrect(cr, r.x, r.y, r.w, r.h, 20); cairo_fill(cr); }
        else if (hov) { src(cr, color("on_surface"), 0.08); rrect(cr, r.x, r.y, r.w, r.h, 20); cairo_fill(cr); }
        text(cr, label, r.x, r.y + 10, 14, true, color(on ? "on_secondary_container" : "on_surface_variant"), 1, r.w, 1);
        x += w + 8;
    }
    const Rect view{area.x, tabY + 40 + 8, area.w, area.y + area.h - (tabY + 40 + 8) - 12};
    const double x0 = area.x + kSetPad, x1 = area.x + area.w - kSetPad;
    g.sliderTracks.clear();
    cairo_save(cr);
    cairo_rectangle(cr, view.x, view.y, view.w, view.h);
    cairo_clip(cr);
    double y = view.y - g.settingsScroll;
    const double startY = y;
    const auto& rows = settingRows();
    for (size_t i = 0; i < rows.size(); i++)
        if (rows[i].page == g.settingsPage) drawSettingRow(cr, rows[i], static_cast<int>(i), x0, x1, y, view);
    g.settingsMax = std::max(0.0, (y - startY) - view.h);
    g.settingsScroll = std::clamp(g.settingsScroll, 0.0, g.settingsMax);
    cairo_restore(cr);
}
