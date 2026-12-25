// One terminal of T3rminal: a shell on a pty, and libvterm to understand what it writes. Nothing here draws or knows about windows, so it is tested alone
// (tests/term/test_term.cpp). The screen and the scrollback are read as lines of Cells; the keys go in through key() and unichar(), which make the right
// escape sequences for the mode the program is in (application cursor keys, bracketed paste, mouse reporting).
#pragma once

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vterm.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace t3r {

constexpr int kDefaultScrollback = 10000;   // how many lines that scrolled off the top are kept (unless the settings say otherwise)
constexpr size_t kReadPerPump = 256 * 1024;  // bytes taken from the child before the window gets to draw (a `cat` of a huge file must not freeze it)
constexpr uint32_t kNoGlyph = 0xFFFFFFFFu;   // the cell behind the left half of a wide character

// A colour as the window draws it: the default one of the theme, or a fixed RGB.
struct Rgb {
    bool isDefault = true;
    uint8_t r = 0, g = 0, b = 0;
};

enum CellFlag : uint16_t { Bold = 1, Italic = 2, Underline = 4, Reverse = 8, Strike = 16, Conceal = 32 };

struct Cell {
    uint32_t ch = ' ';
    uint32_t combining = 0;  // the first mark drawn over the character (an accent), 0 if none
    Rgb fg, bg;
    uint16_t flags = 0;
    uint8_t width = 1;
};

// The theme: what the default colours and the 16 ANSI colours are.
struct Palette {
    Rgb fg, bg;
    std::array<Rgb, 16> ansi;
    std::map<int, Rgb> extra;  // colours of the 256 palette above the 16 (the theme gives some of them to programs such as starship)
};

struct Cursor {
    int row = 0, col = 0;
    bool visible = true, blink = true;
    int shape = VTERM_PROP_CURSORSHAPE_BLOCK;
};

class Session {
public:
    // `argv` empty: the shell of the user. `cwd` empty: the folder this program runs in.
    Session(int rows, int cols, const std::vector<std::string>& argv, const std::string& cwd, const Palette& palette);
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool ok() const { return pid_ > 0; }
    bool exited() const { return exited_; }
    int exitCode() const { return exitCode_; }
    int fd() const { return fd_; }
    bool wantsWrite() const { return !out_.empty(); }
    int rows() const { return rows_; }
    int cols() const { return cols_; }

    // Reads what the child wrote (at most kReadPerPump bytes) and sends what is waiting to be written. True when something on screen may have changed.
    bool pump();
    void resize(int rows, int cols);
    void setPalette(const Palette& palette);

    void key(VTermKey key, int mods);
    void unichar(uint32_t cp, int mods);
    void paste(const std::string& text);
    void mouseMove(int row, int col, int mods) { vterm_mouse_move(vt_, row, col, static_cast<VTermModifier>(mods)); flushOutput(); }
    void mouseButton(int button, bool pressed, int mods) { vterm_mouse_button(vt_, button, pressed, static_cast<VTermModifier>(mods)); flushOutput(); }
    void focusChanged(bool focused);
    // The shape of the cursor until a program asks for another (VTERM_PROP_CURSORSHAPE_BLOCK, _UNDERLINE or _BAR_LEFT).
    void setDefaultCursorShape(int shape) { cursorShape_ = shape; }
    void setScrollbackLimit(int lines) {
        scrollLimit_ = std::max(0, lines);
        while (static_cast<int>(scroll_.size()) > scrollLimit_) { scroll_.pop_front(); dropped_++; }
    }

    // The lines: 0 is the oldest line of the scrollback, scrollback() + rows() - 1 the last line of the screen.
    int scrollback() const { return static_cast<int>(scroll_.size()); }
    int totalLines() const { return scrollback() + rows_; }
    Cell cell(int line, int col) const;
    std::string text(int line0, int col0, int line1, int col1) const;  // the text from one cell to another (both included), lines joined with \n
    std::string wordAt(int line, int col, int& start, int& end) const;
    Cursor cursor() const;

    bool altScreen() const { return altScreen_; }
    int mouseMode() const { return mouseMode_; }
    const std::string& title() const { return title_; }
    std::string cwd() const;
    uint64_t scrollbackPushed() const { return pushed_; }  // grows by one for every line that left the screen (the window keeps a scrolled view still)
    uint64_t scrollbackDropped() const { return dropped_; }  // lines that were forgotten because of the cap

    static void reapZombies();

private:
    static int onPushLine(int cols, const VTermScreenCell* cells, void* user);
    static int onPopLine(int cols, VTermScreenCell* cells, void* user);
    static int onClearScrollback(void* user);
    static int onProp(VTermProp prop, VTermValue* val, void* user);
    static void onOutput(const char* bytes, size_t len, void* user);
    Cell convert(const VTermScreenCell& vc) const;
    VTermColor toVTerm(const Rgb& c) const;
    void flushOutput();
    void applyPalette();

    VTerm* vt_ = nullptr;
    VTermScreen* screen_ = nullptr;
    VTermState* state_ = nullptr;
    pid_t pid_ = -1;
    int fd_ = -1;
    int rows_, cols_;
    bool exited_ = false, altScreen_ = false, cursorVisible_ = true, cursorBlink_ = true;
    int exitCode_ = 0, cursorShape_ = VTERM_PROP_CURSORSHAPE_BLOCK, mouseMode_ = VTERM_PROP_MOUSE_NONE;
    std::string title_, titlePart_, out_;
    Palette palette_;
    std::deque<std::vector<Cell>> scroll_;
    uint64_t pushed_ = 0, dropped_ = 0;
    int scrollLimit_ = kDefaultScrollback;
};

inline std::vector<pid_t>& zombiePids() {
    static std::vector<pid_t> v;
    return v;
}

inline Session::Session(int rows, int cols, const std::vector<std::string>& argv, const std::string& cwd, const Palette& palette)
    : rows_(std::max(1, rows)), cols_(std::max(1, cols)), palette_(palette) {
    vt_ = vterm_new(rows_, cols_);
    vterm_set_utf8(vt_, 1);
    vterm_output_set_callback(vt_, &Session::onOutput, this);
    screen_ = vterm_obtain_screen(vt_);
    state_ = vterm_obtain_state(vt_);
    static const VTermScreenCallbacks callbacks = {nullptr, nullptr, nullptr, &Session::onProp, nullptr, nullptr, &Session::onPushLine, &Session::onPopLine, &Session::onClearScrollback};
    vterm_screen_set_callbacks(screen_, &callbacks, this);
    vterm_screen_enable_altscreen(screen_, 1);
    applyPalette();
    vterm_screen_reset(screen_, 1);
    applyPalette();

    std::vector<std::string> args = argv;
    if (args.empty()) {
        const char* shell = std::getenv("SHELL");
        args.push_back(shell && *shell ? shell : "/bin/sh");
    }
    winsize ws{};
    ws.ws_row = static_cast<unsigned short>(rows_);
    ws.ws_col = static_cast<unsigned short>(cols_);
    std::vector<char*> raw;
    for (std::string& a : args) raw.push_back(a.data());
    raw.push_back(nullptr);
    pid_ = forkpty(&fd_, nullptr, nullptr, &ws);
    if (pid_ == 0) {  // the child: the signals go back to their default (an ignored one stays ignored through exec), then the program
        for (int s : {SIGPIPE, SIGTERM, SIGINT, SIGHUP, SIGCHLD}) std::signal(s, SIG_DFL);
        if (!cwd.empty() && chdir(cwd.c_str()) != 0) {}
        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);
        unsetenv("COLUMNS");
        unsetenv("LINES");
        execvp(raw[0], raw.data());
        std::fprintf(stderr, "end4pC-t3rminal: cannot run %s\n", raw[0]);
        _exit(127);
    }
    if (pid_ < 0) return;
    fcntl(fd_, F_SETFD, FD_CLOEXEC);
    fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
}

inline Session::~Session() {
    if (fd_ >= 0) close(fd_);  // the shell gets the hang-up
    if (pid_ > 0 && !exited_) {
        kill(pid_, SIGHUP);
        int status = 0;
        if (waitpid(pid_, &status, WNOHANG) == 0) zombiePids().push_back(pid_);
    }
    if (vt_) vterm_free(vt_);
}

inline void Session::reapZombies() {
    auto& z = zombiePids();
    z.erase(std::remove_if(z.begin(), z.end(), [](pid_t p) {
        int status = 0;
        const pid_t r = waitpid(p, &status, WNOHANG);
        if (r == 0) { kill(p, SIGKILL); return false; }  // still there after the hang-up: it does not get another round
        return true;
    }), z.end());
}

inline bool Session::pump() {
    bool changed = false;
    if (fd_ < 0) return false;
    flushOutput();
    char buf[16384];
    size_t total = 0;
    while (total < kReadPerPump) {
        const ssize_t n = read(fd_, buf, sizeof buf);
        if (n > 0) {
            vterm_input_write(vt_, buf, static_cast<size_t>(n));
            total += static_cast<size_t>(n);
            changed = true;
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
        if (!exited_) {  // end of file or EIO: the shell is gone
            exited_ = true;
            int status = 0;
            if (waitpid(pid_, &status, 0) == pid_) exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
            changed = true;
        }
        break;
    }
    flushOutput();
    return changed;
}

inline void Session::resize(int rows, int cols) {
    rows = std::max(1, rows);
    cols = std::max(1, cols);
    if (rows == rows_ && cols == cols_) return;
    rows_ = rows;
    cols_ = cols;
    vterm_set_size(vt_, rows_, cols_);
    winsize ws{};
    ws.ws_row = static_cast<unsigned short>(rows_);
    ws.ws_col = static_cast<unsigned short>(cols_);
    if (fd_ >= 0) ioctl(fd_, TIOCSWINSZ, &ws);
}

inline VTermColor Session::toVTerm(const Rgb& c) const {
    VTermColor out;
    vterm_color_rgb(&out, c.r, c.g, c.b);
    return out;
}

inline void Session::applyPalette() {
    const VTermColor fg = toVTerm(palette_.fg), bg = toVTerm(palette_.bg);
    vterm_state_set_default_colors(state_, &fg, &bg);
    for (size_t i = 0; i < palette_.ansi.size(); i++) {
        const VTermColor c = toVTerm(palette_.ansi[i]);
        vterm_state_set_palette_color(state_, static_cast<int>(i), &c);
    }
}

inline void Session::setPalette(const Palette& palette) {
    palette_ = palette;
    applyPalette();
}

inline void Session::flushOutput() {
    while (!out_.empty() && fd_ >= 0) {
        const ssize_t n = write(fd_, out_.data(), out_.size());
        if (n > 0) out_.erase(0, static_cast<size_t>(n));
        else break;  // EAGAIN: the rest goes when the pty can take it (wantsWrite)
    }
}

inline void Session::onOutput(const char* bytes, size_t len, void* user) {
    auto* s = static_cast<Session*>(user);
    s->out_.append(bytes, len);
}

inline void Session::key(VTermKey k, int mods) { vterm_keyboard_key(vt_, k, static_cast<VTermModifier>(mods)); flushOutput(); }
inline void Session::unichar(uint32_t cp, int mods) { vterm_keyboard_unichar(vt_, cp, static_cast<VTermModifier>(mods)); flushOutput(); }
inline void Session::paste(const std::string& text) {
    vterm_keyboard_start_paste(vt_);  // (a program that asked for bracketed paste gets the markers; the others get the plain text)
    // The text goes through as it is: sending it as keys would turn each tab into completion. A newline is what Enter sends, a carriage return.
    for (const char ch : text) out_.push_back(ch == '\n' ? '\r' : ch);
    vterm_keyboard_end_paste(vt_);
    flushOutput();
}
inline void Session::focusChanged(bool focused) {
    if (focused) vterm_state_focus_in(state_);
    else vterm_state_focus_out(state_);
    flushOutput();
}

inline Cell Session::convert(const VTermScreenCell& vc) const {
    Cell c;
    c.ch = vc.chars[0] ? vc.chars[0] : ' ';
    c.combining = vc.chars[0] && vc.chars[1] && vc.chars[0] != kNoGlyph ? vc.chars[1] : 0;
    c.width = static_cast<uint8_t>(vc.width > 0 ? vc.width : 1);
    auto resolve = [&](VTermColor col, bool isFg) {
        Rgb out;
        if (isFg ? VTERM_COLOR_IS_DEFAULT_FG(&col) : VTERM_COLOR_IS_DEFAULT_BG(&col)) return out;
        if (VTERM_COLOR_IS_INDEXED(&col) && col.indexed.idx >= 16) {  // libvterm keeps only the first 16 colours of the palette: the theme's own come from here
            const auto it = palette_.extra.find(col.indexed.idx);
            if (it != palette_.extra.end()) return it->second;
        }
        vterm_screen_convert_color_to_rgb(screen_, &col);
        out.isDefault = false;
        out.r = col.rgb.red;
        out.g = col.rgb.green;
        out.b = col.rgb.blue;
        return out;
    };
    c.fg = resolve(vc.fg, true);
    c.bg = resolve(vc.bg, false);
    if (vc.attrs.bold) c.flags |= Bold;
    if (vc.attrs.italic) c.flags |= Italic;
    if (vc.attrs.underline) c.flags |= Underline;
    if (vc.attrs.reverse) c.flags |= Reverse;
    if (vc.attrs.strike) c.flags |= Strike;
    if (vc.attrs.conceal) c.flags |= Conceal;
    return c;
}

inline int Session::onPushLine(int cols, const VTermScreenCell* cells, void* user) {
    auto* s = static_cast<Session*>(user);
    std::vector<Cell> line;
    line.reserve(static_cast<size_t>(cols));
    for (int i = 0; i < cols; i++) line.push_back(s->convert(cells[i]));
    while (!line.empty() && line.back().ch == ' ' && line.back().bg.isDefault && !(line.back().flags & Reverse)) line.pop_back();  // (the empty end of a line costs nothing)
    s->scroll_.push_back(std::move(line));
    s->pushed_++;
    if (static_cast<int>(s->scroll_.size()) > s->scrollLimit_) { s->scroll_.pop_front(); s->dropped_++; }
    return 1;
}

inline int Session::onPopLine(int cols, VTermScreenCell* cells, void* user) {
    auto* s = static_cast<Session*>(user);
    if (s->scroll_.empty()) return 0;
    const std::vector<Cell> line = std::move(s->scroll_.back());
    s->scroll_.pop_back();
    for (int i = 0; i < cols; i++) {
        VTermScreenCell vc{};
        const Cell c = static_cast<size_t>(i) < line.size() ? line[static_cast<size_t>(i)] : Cell{};
        vc.chars[0] = c.ch == ' ' && static_cast<size_t>(i) >= line.size() ? 0 : c.ch;
        vc.width = static_cast<char>(c.width);
        vc.attrs.bold = (c.flags & Bold) ? 1 : 0;
        vc.attrs.italic = (c.flags & Italic) ? 1 : 0;
        vc.attrs.underline = (c.flags & Underline) ? 1 : 0;
        vc.attrs.reverse = (c.flags & Reverse) ? 1 : 0;
        vc.attrs.strike = (c.flags & Strike) ? 1 : 0;
        if (c.fg.isDefault) { vc.fg.type = VTERM_COLOR_DEFAULT_FG; } else vterm_color_rgb(&vc.fg, c.fg.r, c.fg.g, c.fg.b);
        if (c.bg.isDefault) { vc.bg.type = VTERM_COLOR_DEFAULT_BG; } else vterm_color_rgb(&vc.bg, c.bg.r, c.bg.g, c.bg.b);
        cells[i] = vc;
    }
    return 1;
}

inline int Session::onClearScrollback(void* user) {
    auto* s = static_cast<Session*>(user);
    s->dropped_ += s->scroll_.size();
    s->scroll_.clear();
    return 1;
}

inline int Session::onProp(VTermProp prop, VTermValue* val, void* user) {
    auto* s = static_cast<Session*>(user);
    switch (prop) {
        case VTERM_PROP_TITLE:
            if (val->string.initial) s->titlePart_.clear();
            s->titlePart_.append(val->string.str, val->string.len);
            if (val->string.final) s->title_ = s->titlePart_;
            break;
        case VTERM_PROP_ALTSCREEN: s->altScreen_ = val->boolean; break;
        case VTERM_PROP_CURSORVISIBLE: s->cursorVisible_ = val->boolean; break;
        case VTERM_PROP_CURSORBLINK: s->cursorBlink_ = val->boolean; break;
        case VTERM_PROP_CURSORSHAPE: s->cursorShape_ = val->number; break;
        case VTERM_PROP_MOUSE: s->mouseMode_ = val->number; break;
        default: break;
    }
    return 1;
}

inline Cell Session::cell(int line, int col) const {
    if (line < 0 || col < 0) return {};
    if (line < scrollback()) {
        const auto& l = scroll_[static_cast<size_t>(line)];
        return static_cast<size_t>(col) < l.size() ? l[static_cast<size_t>(col)] : Cell{};
    }
    const int row = line - scrollback();
    if (row >= rows_ || col >= cols_) return {};
    VTermScreenCell vc;
    vterm_screen_get_cell(screen_, {row, col}, &vc);
    return convert(vc);
}

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
}

inline std::string Session::text(int line0, int col0, int line1, int col1) const {
    if (line1 < line0 || (line1 == line0 && col1 < col0)) { std::swap(line0, line1); std::swap(col0, col1); }
    line0 = std::max(0, line0);
    line1 = std::min(line1, totalLines() - 1);
    std::string out;
    for (int l = line0; l <= line1; l++) {
        const int from = l == line0 ? col0 : 0, to = l == line1 ? col1 : cols_ - 1;
        std::string row;
        for (int c = from; c <= to && c < cols_; c++) {
            const Cell ce = cell(l, c);
            if (ce.ch == kNoGlyph) continue;
            appendUtf8(row, ce.ch);
            if (ce.combining) appendUtf8(row, ce.combining);
        }
        while (!row.empty() && row.back() == ' ') row.pop_back();  // (the empty end of a line is not part of what was selected)
        out += row;
        if (l < line1) out += '\n';
    }
    return out;
}

// The word under a cell (letters, digits and the characters that are usually part of a path or an address), as its first and last column.
inline std::string Session::wordAt(int line, int col, int& start, int& end) const {
    auto part = [&](int c) {
        const uint32_t ch = cell(line, c).ch;
        return ch > ' ' && ch != kNoGlyph && !std::strchr("\"'`()[]{}<>|;,", ch < 128 ? static_cast<int>(ch) : 'a');
    };
    start = end = std::clamp(col, 0, cols_ - 1);
    if (!part(start)) return "";
    while (start > 0 && part(start - 1)) start--;
    while (end < cols_ - 1 && part(end + 1)) end++;
    return text(line, start, line, end);
}

inline Cursor Session::cursor() const {
    VTermPos p;
    vterm_state_get_cursorpos(state_, &p);
    Cursor c;
    c.row = p.row;
    c.col = p.col;
    c.visible = cursorVisible_;
    c.blink = cursorBlink_;
    c.shape = cursorShape_;
    return c;
}

inline std::string Session::cwd() const {
    if (pid_ <= 0) return "";
    char buf[4096];
    const ssize_t n = readlink(("/proc/" + std::to_string(pid_) + "/cwd").c_str(), buf, sizeof buf - 1);
    return n > 0 ? std::string(buf, static_cast<size_t>(n)) : "";
}

}  // namespace t3r
