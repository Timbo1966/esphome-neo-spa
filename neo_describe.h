// Human-readable descriptions of NEO bus frames, for the log.
// Protocol notes: docs/neo-protocol.md. Used by esphome-neo-spa.yaml.
#pragma once
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

struct NeoState {
  bool light, jet1_low, jet1_high, jet2, celsius;
};

static std::vector<std::string> neo_fields(const std::string &f) {
  std::vector<std::string> v;
  size_t s = 0;
  while (s <= f.size()) {
    size_t e = f.find(',', s);
    if (e == std::string::npos) e = f.size();
    std::string t = f.substr(s, e - s);
    if (t == "!") break;
    v.push_back(t);
    s = e + 1;
  }
  return v;
}

static const char *neo_reg_name(int r) {
  switch (r) {
    case 0x43: return "boot counter";
    case 0x46: case 0x47: case 0x48: case 0x49: return "timeouts";
    case 0x51: case 0x52: return "settings 51-52";
    case 0x53: return "Serenity minutes";
    case 0x54: return "Silent Time";
    case 0x59: return "energy interval";
    case 0x5C: return "24-hour clock";
    case 0x5D: return "heat mode";
    case 0x5E: return "setpoint";
    case 0x5F: return "filter 1 days";  case 0x60: return "filter 1 time";
    case 0x64: return "filter 2 days";  case 0x65: return "filter 2 time";
    case 0x69: return "filter 3 days";  case 0x6A: return "filter 3 time";
    case 0x6E: return "filter 4 days";  case 0x6F: return "filter 4 time";
    case 0x73: return "temperature units";
    case 0x74: return "rotate view";
    case 0x75: return "language";
    case 0x7E: return "WiFi module present (inferred)";
    case 0x86: return "panel lock";
    case 0x87: return "No Heat Time";
    case 0x95: return "register 0x95 (menu opened)";
    default: return nullptr;
  }
}

static std::string neo_value_text(int reg, const std::string &hex, bool celsius) {
  int v = (int) strtol(hex.substr(0, 2).c_str(), NULL, 16);
  char b[64];
  if (hex.size() == 2) {
    if (reg == 0x5D) return v == 0 ? "Normal" : v == 1 ? "Energy Saving" : v == 2 ? "Vacation" : hex;
    if (reg == 0x73) return v ? "Celsius" : "Fahrenheit";
    if (reg == 0x86) return v == 0 ? "Off" : v == 1 ? "Panel" : v == 2 ? "Temp" : v == 3 ? "Menu" : hex;
    if (reg == 0x5C) return v ? "24-hour" : "12-hour";
    if (reg == 0x5E) {
      if (celsius) snprintf(b, sizeof(b), "%.1f C", v / 2.0f); else snprintf(b, sizeof(b), "%d F", v);
      return b;
    }
  }
  // schedules: [days] hh mm dur_h dur_m, BCD
  if ((reg == 0x87 || reg == 0x54) && hex.size() == 10) {
    snprintf(b, sizeof(b), "days %s, %c%c:%c%c for %c%ch%c%cm", hex.substr(0, 2).c_str(),
             hex[2], hex[3], hex[4], hex[5], hex[6], hex[7], hex[8], hex[9]);
    return b;
  }
  if ((reg == 0x60 || reg == 0x65 || reg == 0x6A || reg == 0x6F) && hex.size() == 8) {
    snprintf(b, sizeof(b), "%c%c:%c%c for %c%ch%c%cm", hex[0], hex[1], hex[2], hex[3],
             hex[4], hex[5], hex[6], hex[7]);
    return b;
  }
  return hex;
}

// tx = we are sending it; st = current state (for "turning X on/off")
static std::string neo_describe(const std::string &frame, bool tx, const NeoState &st) {
  std::vector<std::string> f = neo_fields(frame);
  if (f.empty()) return "Frame";
  const std::string &t = f[0];
  char b[160];
  if (t == "$A0" && f.size() >= 3) {
    if (f[2] == "07") return tx ? (st.light ? "Turning light off" : "Turning light on") : "Light key pressed (app/panel)";
    if (f[2] == "00") {
      if (!tx) return "Jet 1 key pressed (app/panel)";
      return st.jet1_high ? "Turning Jet 1 off (high -> off)" : st.jet1_low ? "Jet 1 key (low -> high)" : "Jet 1 key (off -> low)";
    }
    if (f[2] == "08") return tx ? (st.jet2 ? "Turning Jet 2 off (Option key)" : "Turning Jet 2 on (Option key)") : "Option key pressed (app/panel)";
    if (f[2] == "01") return "Jet 2 key (does nothing on this tub)";
    snprintf(b, sizeof(b), "Key %s pressed", f[2].c_str()); return b;
  }
  if (t == "$S3" && f.size() >= 3) {
    int v = (int) strtol(f[2].c_str(), NULL, 16);
    if (st.celsius) snprintf(b, sizeof(b), "%s temperature to %.1f C", tx ? "Setting" : "Request: set", v / 2.0f);
    else snprintf(b, sizeof(b), "%s temperature to %d F", tx ? "Setting" : "Request: set", v);
    return b;
  }
  if (t == "$S4" && f.size() >= 3) {
    int v = atoi(f[2].c_str());
    snprintf(b, sizeof(b), "%s heat mode to %s", tx ? "Setting" : "Request: set",
             v == 0 ? "Normal" : v == 1 ? "Energy Saving" : "Vacation");
    return b;
  }
  if (t == "$S5" && f.size() >= 9) {
    snprintf(b, sizeof(b), "%s filter cycle %s to %s:%s for %sh%sm", tx ? "Setting" : "Request: set",
             f[2].c_str() + 1, f[4].c_str(), f[5].c_str(), f[7].c_str(), f[8].c_str());
    return b;
  }
  if (t == "$S6") return tx ? "Setting spa clock and date" : "Request: set spa clock and date";
  if (t == "$S8" && f.size() >= 3) return f[2] == "01" ? "Set 24-hour clock" : "Set 12-hour clock";
  if (t == "$T9") return "Set filter cycle days";
  if (t == "$T7" && f.size() >= 3) {
    snprintf(b, sizeof(b), "%s Serenity for %d min", tx ? "Starting" : "Request: start",
             (int) strtol(f[2].c_str(), NULL, 16));
    return b;
  }
  if ((t == "$A9" || t == "$A7") && f.size() >= 5) {
    int len = (int) strtol(f[2].c_str(), NULL, 16), reg = (int) strtol(f[3].c_str(), NULL, 16);
    const char *n = neo_reg_name(reg);
    if (t == "$A7" && len > 5) { snprintf(b, sizeof(b), "Register Dump 0x%02X-0x%02X (%d bytes)", reg, reg + len - 1, len); return b; }
    snprintf(b, sizeof(b), "%s %s = %s", t == "$A9" ? (tx ? "Writing" : "Request: write") : "Register Update:",
             n ? n : ("register 0x" + f[3]).c_str(), neo_value_text(reg, f[4], st.celsius).c_str());
    return b;
  }
  if (t == "$H6") return "ACK";
  if (t == "$G0") return f.size() > 2 ? "Status Update" : "Status Request";
  if (t == "$G1") return "Controller Info";
  if (t == "$G2") return f.size() > 2 ? "Spa Clock" : "Clock Request";
  if (t == "$G7") return f.size() > 2 ? "Setpoint Reply" : "Setpoint Request";
  if (t == "$S1" && f.size() >= 3) return f[2] == "01" ? "Setting units to Celsius" : "Setting units to Fahrenheit";
  if (t == "$G8") return f.size() > 2 ? "Heat Mode Reply" : "Heat Mode Request";
  if (t == "$G3" || t == "$G5") return f.size() > 2 ? "Poll Reply" : "Poll from WiFi module";
  if (t == "$G9") return f.size() > 3 ? "Filter Cycles Reply" : "Filter Cycles Request";
  if (t == "$A4") return f.size() == 4 ? "Register Read Request" : "Register Read Reply";
  if (t == "$F2") return f.size() > 2 ? "WiFi module answer" : "Controller asks: WiFi module there?";
  if (t == "$F1") return "F1 (seen around WiFi pairing)";
  if (t == "$H3") return "H3 (Unknown; seen before a status burst)";
  return "Unrecognised frame";
}

// True while a 5-byte schedule (days mask, start hh mm, length hh mm; BCD) is running.
// Day mask bit 0 = Sunday. A run that starts late in the day can carry past midnight.
template <typename T>
static bool neo_sched_active(const uint8_t *regs, int reg, const T &now) {
  if (!now.is_valid()) return false;
  auto bcd = [](uint8_t b) { return (b >> 4) * 10 + (b & 0x0F); };
  int days = regs[reg], start = bcd(regs[reg + 1]) * 60 + bcd(regs[reg + 2]);
  int len = bcd(regs[reg + 3]) * 60 + bcd(regs[reg + 4]);
  if (len <= 0) return false;
  int dow = now.day_of_week - 1;            // ESPHome: 1 = Sunday
  int mins = now.hour * 60 + now.minute;
  if ((days >> dow) & 1 && mins >= start && mins < start + len) return true;
  int yday = (dow + 6) % 7;                 // yesterday's run carrying past midnight
  if ((days >> yday) & 1 && start + len > 1440 && mins < start + len - 1440) return true;
  return false;
}
