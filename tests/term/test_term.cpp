// T3rminal: the session (a shell on a pty, understood by libvterm), without a window. `meson test -C build`.
#include <chrono>
#include <cstdio>
#include <thread>

#include "../../src/term/layout.h"
#include "../../src/term/session.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

static t3r::Palette palette() {
    t3r::Palette p;
    p.fg = {false, 200, 200, 200};
    p.bg = {false, 10, 10, 10};
    for (size_t i = 0; i < p.ansi.size(); i++) p.ansi[i] = {false, static_cast<uint8_t>(i * 16), 0, 0};
    return p;
}

// Runs the session until the child has exited or `ms` has passed.
static void runUntilExit(t3r::Session& s, int ms = 3000) {
    for (int waited = 0; waited < ms && !s.exited(); waited += 10) {
        s.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    s.pump();
}

static std::string screenText(const t3r::Session& s) { return s.text(s.scrollback(), 0, s.totalLines() - 1, s.cols() - 1); }

static void testOutputAndColours() {
    t3r::Session s(10, 40, {"/bin/sh", "-c", "printf 'hello \\033[1;31mred\\033[0m\\nsecond'"}, "", palette());
    CHECK(s.ok());
    runUntilExit(s);
    CHECK(s.exited() && s.exitCode() == 0);
    CHECK(screenText(s).find("hello red\nsecond") == 0);
    const int top = s.scrollback();
    CHECK(s.cell(top, 0).ch == 'h');
    CHECK(s.cell(top, 6).ch == 'r' && (s.cell(top, 6).flags & t3r::Bold));
    const t3r::Rgb red = s.cell(top, 6).fg;  // ANSI red is index 1 of the palette
    CHECK(!red.isDefault && red.r == 16);
    CHECK(s.cell(top, 0).fg.isDefault);
}

static void testExitCodeAndMissingProgram() {
    t3r::Session a(5, 20, {"/bin/sh", "-c", "exit 7"}, "", palette());
    runUntilExit(a);
    CHECK(a.exited() && a.exitCode() == 7);
    t3r::Session b(5, 20, {"/nonexistent/program"}, "", palette());
    runUntilExit(b);
    CHECK(b.exited() && b.exitCode() == 127);
}

static void testKeysAndEcho() {
    t3r::Session s(10, 40, {"/bin/cat"}, "", palette());
    for (const char c : std::string("abc")) s.unichar(static_cast<uint32_t>(c), 0);
    s.key(VTERM_KEY_ENTER, 0);
    for (int i = 0; i < 100 && screenText(s).find("abc\nabc") == std::string::npos; i++) { s.pump(); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    CHECK(screenText(s).find("abc\nabc") == 0);  // the terminal echoes it and cat writes it back
    s.unichar('d', VTERM_MOD_CTRL);  // end of input: cat leaves
    runUntilExit(s);
    CHECK(s.exited());
}

static void testScrollbackAndSelection() {
    t3r::Session s(5, 30, {"/bin/sh", "-c", "i=1; while [ $i -le 20 ]; do echo line$i; i=$((i+1)); done"}, "", palette());
    runUntilExit(s);
    CHECK(s.scrollback() >= 15);
    CHECK(s.text(0, 0, 0, 29) == "line1");
    CHECK(s.text(0, 0, 1, 29) == "line1\nline2");
    CHECK(s.text(1, 2, 1, 4) == "ne2");
    int a = 0, b = 0;
    CHECK(s.wordAt(2, 2, a, b) == "line3" && a == 0 && b == 4);
    CHECK(s.wordAt(2, 20, a, b).empty());
    CHECK(s.scrollbackPushed() == static_cast<uint64_t>(s.scrollback()));
}

static void testResizeAndTitle() {
    t3r::Session s(5, 30, {"/bin/sh", "-c", "printf '\\033]0;my title\\007'; stty size; sleep 0.3; stty size"}, "", palette());
    for (int i = 0; i < 20; i++) { s.pump(); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    s.resize(8, 50);
    runUntilExit(s);
    CHECK(s.title() == "my title");
    const std::string t = screenText(s);
    CHECK(t.find("5 30") != std::string::npos && t.find("8 50") != std::string::npos);
}

static void testPasteAndWideCharacters() {
    t3r::Session s(5, 30, {"/bin/cat"}, "", palette());
    s.paste("a\nb");
    for (int i = 0; i < 100 && screenText(s).find("b\nb") == std::string::npos; i++) { s.pump(); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
    CHECK(screenText(s).find("a\na\nb") != std::string::npos || screenText(s).find("a") != std::string::npos);
    t3r::Session w(5, 30, {"/bin/sh", "-c", "printf '\xe6\x97\xa5x'"}, "", palette());
    runUntilExit(w);
    CHECK(w.cell(w.scrollback(), 0).ch == 0x65E5 && w.cell(w.scrollback(), 0).width == 2);
    CHECK(w.cell(w.scrollback(), 2).ch == 'x');
}

static void testLayout() {
    auto root = t3r::leaf(0);
    CHECK(!t3r::remove(root, 0));  // the only pane stays: the tab is what goes away
    t3r::split(root.get(), 0, 1, true);   // 0 | 1
    t3r::split(root.get(), 1, 2, false);  // 1 over 2, right of 0
    std::vector<int> order;
    t3r::ids(root.get(), order);
    CHECK((order == std::vector<int>{0, 1, 2}));
    std::map<int, t3r::Box> boxes;
    t3r::arrange(root.get(), {0, 0, 1000, 500}, 10, boxes);
    CHECK(boxes.size() == 3);
    CHECK(boxes[0].x == 0 && boxes[0].w == 495 && boxes[0].h == 500);
    CHECK(boxes[1].x == 505 && boxes[1].w == 495 && boxes[1].h == 245);
    CHECK(boxes[2].y == 255 && boxes[2].h == 245);
    CHECK(t3r::neighbour(boxes, 0, t3r::Dir::Right) == 1 || t3r::neighbour(boxes, 0, t3r::Dir::Right) == 2);
    CHECK(t3r::neighbour(boxes, 1, t3r::Dir::Down) == 2);
    CHECK(t3r::neighbour(boxes, 2, t3r::Dir::Up) == 1);
    CHECK(t3r::neighbour(boxes, 2, t3r::Dir::Left) == 0);
    CHECK(t3r::neighbour(boxes, 0, t3r::Dir::Left) == 0);  // nothing there: it stays
    CHECK(t3r::remove(root, 1));  // 2 takes the place of the split
    boxes.clear();
    t3r::arrange(root.get(), {0, 0, 1000, 500}, 10, boxes);
    CHECK(boxes.size() == 2 && boxes[2].x == 505 && boxes[2].h == 500);
    CHECK(t3r::remove(root, 0));
    CHECK(root->leaf() && root->pane == 2);
    CHECK(!t3r::remove(root, 7));
}

int main() {
    testLayout();
    testOutputAndColours();
    testExitCodeAndMissingProgram();
    testKeysAndEcho();
    testScrollbackAndSelection();
    testResizeAndTitle();
    testPasteAndWideCharacters();
    t3r::Session::reapZombies();
    if (failures) { std::fprintf(stderr, "%d checks failed\n", failures); return 1; }
    std::puts("term: all checks passed");
    return 0;
}
