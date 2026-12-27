// neo_schedule.h - schedule and date helpers. AFFECTS BEHAVIOUR: feeds the Silent Time / No Heat Time sensors, the Filter Cycle Failure alarm and Filter Change Required.
#pragma once
#include <cstdint>

// True while a weekly schedule stored in the spa's registers is running.
//   regs = the register copy (id(regs)); reg = first register of the schedule (0x87 No Heat Time,
//   0x54 Silent Time, 0x5F/0x64/0x69/0x6E Filter Cycles 1-4); now = an ESPHome time, here always
//   id(ha_time).now() (Home Assistant's clock, not the spa's).
// The schedule is 5 bytes: day mask (bit 0 = Sunday), start hour, start minute, length hours, length
// minutes (hh and mm as BCD). Returns false if the clock is not valid, the length is 0, or the day bit is not set.
// A run that starts late in the day and carries past midnight is found by a second check: yesterday's
// day bit is set and now is before (start + length - 24 h).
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

// Same test from saved values (day mask, start and length in minutes), for when the register copy is not read yet.
// Used by "No communication from spa" in Listen Only Mode (the schedule is saved in flash).
template <typename T>
static bool neo_sched_active_vals(int days, int start, int len, const T &now) {
  if (!now.is_valid() || len <= 0) return false;
  int dow = now.day_of_week - 1;            // ESPHome: 1 = Sunday
  int mins = now.hour * 60 + now.minute;
  if ((days >> dow) & 1 && mins >= start && mins < start + len) return true;
  int yday = (dow + 6) % 7;
  if ((days >> yday) & 1 && start + len > 1440 && mins < start + len - 1440) return true;
  return false;
}

// Days since 1970-01-01 for a calendar date (civil calendar, no time zone). Used by Filter Change Required.
static int neo_days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
