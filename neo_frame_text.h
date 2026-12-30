// neo_frame_text.h - plain-English text for RS-485 frames, for the ESP log, plus neo_note (the boot record). LOG TEXT ONLY:
// it changes no behaviour, so the calls can be removed without affecting entities or alarms. Protocol notes: docs/neo-protocol.md.
#pragma once
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>

struct NeoState {
  bool light, pump1_low, pump1_high, pump2_on, celsius;
  int pump2_panel_button;   // panel key code of pump 2 (substitution pump2_panel_button)
};

// Boot record: remember what the ESP32 did and saw in its first 3 minutes (at most 40 notes), so it can be printed again
// when a log client connects. The log capture needs 25-30 s to reconnect after a reboot and misses that time.
static void neo_note(std::vector<std::string> &notes, uint32_t ms, const std::string &text) {
  if (ms > 120000UL || notes.size() >= 120) return;
  char t[16];
  snprintf(t, sizeof(t), "+%.1fs ", ms / 1000.0);
  notes.push_back(std::string(t) + text);
}

// A frame without its constant ending, for the log: "$S3,0,5F,!,AA,55" -> "$S3,0,5F".
static std::string neo_short(const std::string &f) {
  size_t e = f.find(",!,");
  return e == std::string::npos ? f : f.substr(0, e);
}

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
    case 0x7E: return "WiFi module present";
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
    if (reg == 0x59) { snprintf(b, sizeof(b), "%d min", v); return b; }
    if (reg == 0x5D) return v == 0 ? "Normal" : v == 1 ? "Economy" : v == 2 ? "Vacation" : hex;
    if (reg == 0x73) return v ? "Celsius" : "Fahrenheit";
    if (reg == 0x86) return v == 0 ? "Off" : v == 1 ? "Panel" : v == 2 ? "Temp" : v == 3 ? "Menu" : hex;
    if (reg == 0x5C) return v ? "24-hour" : "12-hour";
    if (reg == 0x5E) {
      if (celsius) snprintf(b, sizeof(b), "%.1fC", v / 2.0f); else snprintf(b, sizeof(b), "%dF", v);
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

// setting name and value for the read-back lines ("Change confirmed: Energy interval = 45 min")
static std::string neo_setting_name(int reg) {
  const char *n = neo_reg_name(reg);
  char b[24];
  if (!n) { snprintf(b, sizeof(b), "Register 0x%02X", reg); return b; }
  std::string s = n;
  s[0] = (char) toupper((unsigned char) s[0]);
  return s;
}

static std::string neo_byte_text(int reg, int val, bool celsius) {
  char h[4];
  snprintf(h, sizeof(h), "%02X", val & 0xFF);
  return neo_value_text(reg, h, celsius);
}

// tx = we are sending it; st = current state (for "turning X on/off")
static std::string neo_frame_text(const std::string &frame, bool tx, const NeoState &st) {
  std::vector<std::string> f = neo_fields(frame);
  if (f.empty()) return "Frame";
  const std::string &t = f[0];
  char b[256];
  if (t == "$A0" && f.size() >= 3) {
    if (f[2] == "07") return tx ? (st.light ? "Turning light off" : "Turning light on") : "Light key pressed (app/panel)";
    if (f[2] == "00") {
      if (!tx) return "Jet 1 key pressed (app/panel)";
      return st.pump1_high ? "Turning Jet 1 off (high -> off)" : st.pump1_low ? "Jet 1 key (low -> high)" : "Jet 1 key (off -> low)";
    }
    if ((int) strtol(f[2].c_str(), NULL, 16) == st.pump2_panel_button)
      return tx ? (st.pump2_on ? "Turning Jet 2 off (pump 2 key)" : "Turning Jet 2 on (pump 2 key)") : "Jet 2 key pressed (app/panel)";
    if (f[2] == "08") return "Option key pressed (app/panel)";
    if (f[2] == "01") return "Jet 2 key pressed (not this tub's pump 2 key)";
    snprintf(b, sizeof(b), "Key %s pressed", f[2].c_str()); return b;
  }
  if (t == "$S3" && f.size() >= 3) {
    int v = (int) strtol(f[2].c_str(), NULL, 16);
    if (st.celsius) snprintf(b, sizeof(b), "%s temperature to %.1fC", tx ? "Setting" : "Request: set", v / 2.0f);
    else snprintf(b, sizeof(b), "%s temperature to %dF", tx ? "Setting" : "Request: set", v);
    return b;
  }
  if (t == "$S4" && f.size() >= 3) {
    int v = atoi(f[2].c_str());
    snprintf(b, sizeof(b), "%s heat mode to %s", tx ? "Setting" : "Request: set",
             v == 0 ? "Normal" : v == 1 ? "Economy" : "Vacation");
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
  if (t == "$A7" && f.size() >= 5) {
    // every $A7 announcement is one line: "Recd $A7 Announcement <meaning> (0xNN - 0xNN)"; a boot dump block has no meaning
    const int len = (int) strtol(f[2].c_str(), NULL, 16), reg = (int) strtol(f[3].c_str(), NULL, 16);
    if (len > 5) { snprintf(b, sizeof(b), "Recd $A7 Announcement: Boot dump (0x%02X - 0x%02X)", reg, reg + len - 1); return b; }
    std::string m;
    for (int i = 0; i < len && (size_t) (2 * i + 2) <= f[4].size(); i++) {
      const int addr = reg + i;
      const int v = (int) strtol(f[4].substr(2 * i, 2).c_str(), NULL, 16);
      if (i) m += ", ";
      if (addr == 0x7E) m += v ? "WiFi module present" : "WiFi module not present";
      else m += neo_setting_name(addr) + " = " + neo_byte_text(addr, v, st.celsius);
    }
    if (len > 1) snprintf(b, sizeof(b), "Recd $A7 Announcement: %s (0x%02X - 0x%02X)", m.c_str(), reg, reg + len - 1);
    else snprintf(b, sizeof(b), "Recd $A7 Announcement: %s (0x%02X)", m.c_str(), reg);
    return b;
  }
  if ((t == "$A9" || t == "$A7") && f.size() >= 5) {
    int len = (int) strtol(f[2].c_str(), NULL, 16), reg = (int) strtol(f[3].c_str(), NULL, 16);
    const char *n = neo_reg_name(reg);
    if (t == "$A7" && len > 5) { snprintf(b, sizeof(b), "Register Dump 0x%02X-0x%02X (%d bytes)", reg, reg + len - 1, len); return b; }
    char loc[24] = "";   // an unnamed register is already shown by its address
    if (n) snprintf(loc, sizeof(loc), " (reg 0x%02X)", reg);
    std::string rn = n ? n : ("register 0x" + f[3]);
    if (!rn.empty()) rn[0] = toupper((unsigned char) rn[0]);
    snprintf(b, sizeof(b), "%s %s = %s%s", t == "$A9" ? (tx ? "Writing" : "Request: write") : "Register update:",
             rn.c_str(), neo_value_text(reg, f[4], st.celsius).c_str(), loc);
    return b;
  }
  if (t == "$H6") return "ACK";
  if (t == "$G0") return f.size() > 2 ? "Status Update" : "Status Request";
  if (t == "$G1") return "Controller broadcast, purpose unknown";
  if (t == "$G2") return f.size() > 2 ? "Spa Clock" : "Clock Request";
  if (t == "$G7") return f.size() > 2 ? "Setpoint Reply" : "Getting setpoint";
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
