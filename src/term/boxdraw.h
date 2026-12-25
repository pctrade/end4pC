// The box drawing and block characters of the terminal, drawn as shapes so they meet the neighbouring cells without a gap (a font draws them a little
// short of the cell, which breaks every frame and table made of them). Included by ui.h, inside the anonymous namespace of terminal.cpp.
#pragma once

// U+2500..257F: the weight of the four arms of each character, two bits each (0 none, 1 light, 2 heavy, 3 double): left, right, up, down from the
// lowest bits. Made from the names in the Unicode data (tools/gen-boxdraw.py); the diagonals (2571 to 2573) are 0 and stay with the font.
constexpr uint8_t kBoxArms[128] = {
    0x05, 0x0A, 0x50, 0xA0, 0x05, 0x0A, 0x50, 0xA0, 0x05, 0x0A, 0x50, 0xA0, 0x44, 0x48, 0x84, 0x88,
    0x41, 0x42, 0x81, 0x82, 0x14, 0x18, 0x24, 0x28, 0x11, 0x12, 0x21, 0x22, 0x54, 0x58, 0x64, 0x94,
    0xA4, 0x68, 0x98, 0xA8, 0x51, 0x52, 0x61, 0x91, 0xA1, 0x62, 0x92, 0xA2, 0x45, 0x46, 0x49, 0x4A,
    0x85, 0x86, 0x89, 0x8A, 0x15, 0x16, 0x19, 0x1A, 0x25, 0x26, 0x29, 0x2A, 0x55, 0x56, 0x59, 0x5A,
    0x65, 0x95, 0xA5, 0x66, 0x69, 0x96, 0x99, 0x6A, 0x9A, 0xA6, 0xA9, 0xAA, 0x05, 0x0A, 0x50, 0xA0,
    0x0F, 0xF0, 0x4C, 0xC4, 0xCC, 0x43, 0xC1, 0xC3, 0x1C, 0x34, 0x3C, 0x13, 0x31, 0x33, 0x5C, 0xF4,
    0xFC, 0x53, 0xF1, 0xF3, 0x4F, 0xC5, 0xCF, 0x1F, 0x35, 0x3F, 0x5F, 0xF5, 0xFF, 0x44, 0x41, 0x11,
    0x14, 0x00, 0x00, 0x00, 0x01, 0x10, 0x04, 0x40, 0x02, 0x20, 0x08, 0x80, 0x09, 0x90, 0x06, 0x60,
};

// Draws the character if it is one of these. `lineW` is the thickness of a light line.
bool drawBoxChar(cairo_t* cr, uint32_t ch, double x, double y, double w, double h, double lineW, const Color& c) {
    if (ch >= 0x2580 && ch <= 0x259F) {  // blocks
        auto fill = [&](double fx, double fy, double fw, double fh, double alpha = 1) {
            src(cr, c, alpha);
            cairo_rectangle(cr, x + fx * w, y + fy * h, fw * w, fh * h);
            cairo_fill(cr);
        };
        if (ch == 0x2580) fill(0, 0, 1, 0.5);
        else if (ch <= 0x2588) fill(0, 1 - (ch - 0x2580) / 8.0, 1, (ch - 0x2580) / 8.0);
        else if (ch <= 0x258F) fill(0, 0, (0x2590 - ch) / 8.0, 1);
        else if (ch == 0x2590) fill(0.5, 0, 0.5, 1);
        else if (ch <= 0x2593) fill(0, 0, 1, 1, 0.25 * (ch - 0x2590));
        else if (ch == 0x2594) fill(0, 0, 1, 1 / 8.0);
        else if (ch == 0x2595) fill(7 / 8.0, 0, 1 / 8.0, 1);
        else {  // quadrants: bits for upper left, upper right, lower left, lower right
            static const uint8_t q[10] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14};  // 2596..259F
            const uint8_t m = q[ch - 0x2596];
            if (m & 1) fill(0, 0, 0.5, 0.5);
            if (m & 2) fill(0.5, 0, 0.5, 0.5);
            if (m & 4) fill(0, 0.5, 0.5, 0.5);
            if (m & 8) fill(0.5, 0.5, 0.5, 0.5);
        }
        return true;
    }
    if (ch < 0x2500 || ch > 0x257F || !kBoxArms[ch - 0x2500]) return false;
    const uint8_t v = kBoxArms[ch - 0x2500];
    const int arm[4] = {v & 3, (v >> 2) & 3, (v >> 4) & 3, (v >> 6) & 3};  // left right up down
    const double light = std::max(1.0, std::round(lineW)), heavy = light * 2, gap = light;  // (the two lines of a double are `gap` apart)
    const double cx = std::floor(x + w / 2), cy = std::floor(y + h / 2);
    auto thick = [&](int kind) { return kind == 2 ? heavy : light; };
    auto halfAcross = [&](int a, int b) {  // how far from the centre the lines of the arms a and b reach across
        double r = 0;
        for (int k : {arm[a], arm[b]}) r = std::max(r, k == 3 ? gap + light / 2 : k ? thick(k) / 2 : 0.0);
        return r;
    };
    src(cr, c);
    for (int i = 0; i < 4; i++) {
        if (!arm[i]) continue;
        const bool horizontal = i < 2;
        const bool towardsLow = i == 0 || i == 2;  // left, up
        const double reach = horizontal ? halfAcross(2, 3) : halfAcross(0, 1);  // the arms across meet this one at the centre: it reaches over them
        const double end = (horizontal ? cx : cy) + (towardsLow ? reach : -reach);
        const int kind = arm[i];
        const int count = kind == 3 ? 2 : 1;
        const double t = kind == 3 ? light : thick(kind);
        for (int k = 0; k < count; k++) {
            const double o = kind == 3 ? (k == 0 ? -gap : gap) : 0.0;
            if (horizontal) {
                const double from = towardsLow ? x : end, to = towardsLow ? end : x + w;
                cairo_rectangle(cr, from, cy + o - t / 2, to - from, t);
            } else {
                const double from = towardsLow ? y : end, to = towardsLow ? end : y + h;
                cairo_rectangle(cr, cx + o - t / 2, from, t, to - from);
            }
        }
    }
    cairo_fill(cr);
    return true;
}
