// T3rminal: the terminal of the shell. A window of its own (a separate program, like T3xt and Fil3s): a rail with the tabs on the left, the panes
// (split side by side or one over the other) on the right, in the colours of the shell. The shell and the escape sequences are libvterm and a pty
// (session.h); everything else here is the window.
//   end4pC-t3rminal                     opens the shell of the user
//   end4pC-t3rminal -e program args...  runs that program instead
#include <cairo.h>
#include <fcntl.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <librsvg/rsvg.h>
#include <locale.h>
#include <pango/pangocairo.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/xkbcommon.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "../bubble.h"
#include "../elastic.h"
#include "../hidpi.h"
#include "../i18n.h"
#include "../shellfont.h"
#include "cursor-shape-v1-client-protocol.h"
#include "ext-background-effect-v1-client-protocol.h"
#include "layout.h"
#include "session.h"
#include "xdg-shell-client-protocol.h"
#include "../gui/winctl.h"

namespace {
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;

#include "../gui/draw.h"

constexpr int kDefaultW = 1100, kDefaultH = 700, kMinW = 560, kMinH = 360;
constexpr double kPad = 16, kRailW = 80, kHeaderH = 44, kPaneGap = 12, kPaneRadius = 24;
constexpr int kMinFont = 9, kMaxFont = 40, kDefaultFont = 14;
constexpr const char* kDefaultShell = "fish";  // what a new terminal runs when it is installed (the same choice as the kitty of the shell)

enum Id { None, BtnNewTab, RailTab, RailTabClose, BtnSettings, BtnSplitRight, BtnSplitDown, BtnClosePane, BtnClose, BtnMinimize, BtnMaximize, PaneArea, SetTab, SetToggle, SetSegment, SetSlider, SetChip };
struct Hit { Rect r; int id, arg; };

struct Pane {
    std::unique_ptr<t3r::Session> session;
    int viewOff = 0;  // lines the view is scrolled back from the bottom
    uint64_t seenPushed = 0, seenDropped = 0;
    Rect box, inner;
    Clock::time_point scrolledAt{};
};
struct Tab {
    std::unique_ptr<t3r::Node> root;
    std::map<int, Pane> panes;
    int focus = 0;
};
struct Selection {
    int pane = -1;  // the pane of the active tab it is in, -1 none
    int l0 = 0, c0 = 0, l1 = 0, c1 = 0;
    bool dragging = false;
};

struct Buffer {
    hidpi::Frame frame;
    wl_buffer* buffer = nullptr;
    bool busy = false;
    void clear() {
        if (buffer) wl_buffer_destroy(buffer);
        hidpi::abandon(frame);
        buffer = nullptr;
        busy = false;
    }
};

struct App {
    wl_display* display = nullptr;
    wl_registry* registry = nullptr;
    wl_compositor* compositor = nullptr;
    wl_shm* shm = nullptr;
    wl_seat* seat = nullptr;
    wl_pointer* pointer = nullptr;
    wl_keyboard* keyboard = nullptr;
    xdg_wm_base* wm = nullptr;
    wp_viewporter* viewporter = nullptr;
    wp_fractional_scale_manager_v1* fscaleMgr = nullptr;
    wp_cursor_shape_manager_v1* cursorMgr = nullptr;
    wp_cursor_shape_device_v1* cursorDev = nullptr;
    uint32_t enterSerial = 0;
    int cursorShape = -1;
    wl_surface* surface = nullptr;
    xdg_surface* xsurface = nullptr;
    xdg_toplevel* toplevel = nullptr;
    wl_callback* frameCallback = nullptr;
    ext_background_effect_manager_v1* blurMgr = nullptr;  // the blur behind a translucent window (Hyprland blurs by itself; KWin and niri are asked)
    ext_background_effect_surface_v1* blurObj = nullptr;
    bool blurCapable = false;
    int blurW = 0, blurH = 0, blurFor = -1;               // what the region sent covers (size, opacity)
    int opacity = 80;                                     // how solid the background is, in percent (the text never is translucent)
    hidpi::SurfaceScale scale;
    Buffer buffers[3];
    int width = kDefaultW, height = kDefaultH;
    bool configured = false, running = true, dirty = true;

    xkb_context* xkbCtx = nullptr;
    xkb_keymap* xkbMap = nullptr;
    xkb_state* xkbState = nullptr;
    xkb_compose_table* composeTable = nullptr;
    xkb_compose_state* composeState = nullptr;
    int kbRate = 25, kbDelay = 500;
    uint32_t repeatKey = 0;
    Clock::time_point repeatAt;

    double px = 0, py = 0;
    bool inside = false;
    int hoverId = None, hoverArg = 0;
    std::vector<Hit> hits;

    std::vector<Tab> tabs;
    int active = 0, nextPane = 1;
    std::vector<std::string> command;  // -e: what a new terminal runs instead of the shell
    int fontPx = kDefaultFont;                // the size now (Ctrl+= and Ctrl+- change it for this window only)
    int baseFontPx = kDefaultFont;            // the size of the settings: what every new window starts with
    // The settings (Settings page; kept in t3rminal.txt)
    std::string fontFamily;                   // "" the usual monospace fonts
    int lineScale = 130;                      // line height, in percent of the size of the text
    bool cursorBlink = true, copyOnSelect = true, themeFromShell = true, rememberFolder = false;
    int scrollbackLines = t3r::kDefaultScrollback, wheelLines = 3, padding = 16;
    std::string lastFolder;                   // where the last window was (kept for "remember the folder")
    bool chrome = true;                       // the rail and the header (Ctrl+Shift+B hides them: only the space to work in)
    bool settingsOpen = false;
    int settingsPage = 0;
    double settingsScroll = 0, settingsMax = 0;
    int dragSlider = -1;
    std::map<int, Rect> sliderTracks;         // the track of each slider on the page, set while drawing
    std::vector<std::string> fonts, shells;   // what the font and shell choices offer (read when the page opens)
    Bubble bubble;
    bool bubbleMoving = false;
    double charW = 8, lineH = 18, textDy = 0;
    double railScroll = 0, railMax = 0;
    t3r::Palette palette;
    Color paneBg, cursorColor, selBg, selFg;  // the background of the panes, the cursor and the selection
    time_t themeStamp = 0;                    // the terminal theme of the shell (the file kitty reads too) as it was when it was read
    std::string shell;                        // what a new terminal runs when no command was given ("" the shell of the user)
    int cursorStyle = VTERM_PROP_CURSORSHAPE_BAR_LEFT;  // the cursor until a program asks for another
    Selection sel;
    double wheelAcc = 0;
    int clickCount = 0;
    Clock::time_point lastClick{};
    int lastClickLine = -1, lastClickCol = -1;
    bool caretOn = true;
    Clock::time_point caretReset = Clock::now();
    std::string toast, windowTitle;
    Clock::time_point toastAt{};
    std::string clipboard;
} g;

#include "ui.h"
#include "window.h"
}  // namespace

int main(int argc, char** argv) {
    setlocale(LC_ALL, "");
    return run(argc, argv);
}
