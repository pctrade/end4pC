// The remembered power profile per power source (src/power_profile.h).
#include "../../src/power_profile.h"

#include <cstdio>

static int g_fail = 0, g_run = 0;
#define CHECK(c) do { g_run++; if (!(c)) { g_fail++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

using namespace power_profile;

static void persistence() {
    Memory empty = parse("");
    CHECK(empty.ac.empty() && empty.battery.empty());
    CHECK(serialize(empty).empty());

    Memory m = parse("ac=performance\nbattery=power-saver\n");
    CHECK(m.ac == "performance" && m.battery == "power-saver");
    CHECK(parse(serialize(m)) == m);

    Memory messy = parse(" ac = balanced \r\nunknown=performance\nbattery=bogus\nac=performance\n");
    CHECK(messy.ac == "performance");  // last valid wins, spaces and \r ignored
    CHECK(messy.battery.empty());      // unknown profile ignored

    Memory injected = parse("ac=performance; rm -rf /\nbattery=balanced\n");
    CHECK(injected.ac.empty() && injected.battery == "balanced");
    CHECK(serialize(Memory{"nonsense", "balanced"}) == "battery=balanced\n");
}

static void setAndSlots() {
    Memory m;
    CHECK(!set(m, true, "bogus"));
    CHECK(set(m, true, "performance") && m.ac == "performance" && m.battery.empty());
    CHECK(!set(m, true, "performance"));
    CHECK(set(m, false, "power-saver") && m.battery == "power-saver" && m.ac == "performance");
}

static void scenario() {
    Memory m;
    // Fresh startup on battery: remember what is active for battery.
    CHECK(startupTarget(m, false, "balanced") == "balanced");
    CHECK(m.battery == "balanced" && m.ac.empty());
    // User picks power-saver on battery.
    CHECK(set(m, false, "power-saver"));
    // Unplugged -> plugged in: old profile remembered for battery, AC has none yet so the current one carries over.
    CHECK(onSourceChange(m, true, "power-saver") == "power-saver");
    CHECK(m.battery == "power-saver" && m.ac == "power-saver");
    // User picks performance while plugged in.
    CHECK(set(m, true, "performance"));
    // Unplug: switch back to the remembered battery profile.
    CHECK(onSourceChange(m, false, "performance") == "power-saver");
    CHECK(m.ac == "performance" && m.battery == "power-saver");
    // Plug in again: switch back to performance.
    CHECK(onSourceChange(m, true, "power-saver") == "performance");
    CHECK(m.ac == "performance" && m.battery == "power-saver");
    // Restart while plugged in: startup applies the remembered AC profile.
    CHECK(startupTarget(m, true, "balanced") == "performance");
    CHECK(startupTarget(m, false, "balanced") == "power-saver");
}

static void missingOrUnknown() {
    Memory m;
    CHECK(startupTarget(m, true, "") == "");
    CHECK(onSourceChange(m, false, "") == "");
    // No saved entry for the old source yet: record active there, and use it for the new one.
    CHECK(onSourceChange(m, true, "balanced") == "balanced");
    CHECK(m.battery == "balanced" && m.ac == "balanced");
    // Invalid active does not overwrite a remembered profile.
    CHECK(onSourceChange(m, false, "bad") == "balanced");
    CHECK(m.ac == "balanced" && m.battery == "balanced");
}

int main() {
    persistence();
    setAndSlots();
    scenario();
    missingOrUnknown();
    std::printf("%d checks, %d failed\n", g_run, g_fail);
    return g_fail ? 1 : 0;
}
