#pragma once

#include <string>
#include <string_view>

// The power profiles of power-profiles-daemon, remembered by power source:
// the last profile picked while plugged in, and the last one picked on battery.
namespace power_profile {

inline bool valid(std::string_view p) {
    return p == "power-saver" || p == "balanced" || p == "performance";
}

struct Memory {
    std::string ac;
    std::string battery;

    bool operator==(const Memory&) const = default;
};

inline std::string& slot(Memory& m, bool plugged) { return plugged ? m.ac : m.battery; }
inline const std::string& slot(const Memory& m, bool plugged) { return plugged ? m.ac : m.battery; }

// Returns true when the remembered profile changed.
inline bool set(Memory& m, bool plugged, const std::string& profile) {
    if (!valid(profile)) return false;
    std::string& s = slot(m, plugged);
    if (s == profile) return false;
    s = profile;
    return true;
}

inline std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}

inline Memory parse(const std::string& text) {
    Memory m;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(start, end - start);
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
            const std::string key = trim(line.substr(0, eq));
            const std::string value = trim(line.substr(eq + 1));
            if (valid(value)) {
                if (key == "ac") m.ac = value;
                else if (key == "battery") m.battery = value;
            }
        }
        if (end == text.size()) break;
        start = end + 1;
    }
    return m;
}

inline std::string serialize(const Memory& m) {
    std::string out;
    if (valid(m.ac)) out += "ac=" + m.ac + "\n";
    if (valid(m.battery)) out += "battery=" + m.battery + "\n";
    return out;
}

// At startup: keep the remembered profile of the current source; if none is saved yet, remember what is active.
inline std::string startupTarget(Memory& m, bool plugged, const std::string& active) {
    std::string& s = slot(m, plugged);
    if (!valid(s) && valid(active)) s = active;
    return valid(s) ? s : std::string{};
}

// The power source changed: remember what was active for the old source, then return what should be active for the new one.
inline std::string onSourceChange(Memory& m, bool pluggedNow, const std::string& active) {
    if (valid(active)) slot(m, !pluggedNow) = active;
    std::string& next = slot(m, pluggedNow);
    if (!valid(next) && valid(active)) next = active;
    return valid(next) ? next : std::string{};
}

}  // namespace power_profile
