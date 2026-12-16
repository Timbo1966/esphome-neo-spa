# Removed 2026-12-14: the hourly recirculation test

Removed from the firmware on 2026-12-14 because the spa's own Energy Interval (probable register 0x59) will do the
temperature check, and the ESP's 30 s run was too short to start the heater (it needs about 35 s). It was added in
the 2026-12-12 17:40 build as a pump self-test: on the hour from 08:00 to 19:59 it pressed Jet 1 (low) for 30 s and
raised the `Hourly Recirculation Failure` alarm if no pump flag appeared within 10 s.

Entities removed: `binary_sensor.outside_hot_tub_hourly_recirculation_failure` (name "Hourly Recirculation Failure").
Used the existing `neo_key` script and `neo_sched_active()`; nothing else depended on it.

Original code, as removed:

## globals hourly_fail / hourly_hour

```yaml
  - id: hourly_fail        # the last hourly recirculation test saw no pump flag
    type: bool
    restore_value: no
    initial_value: 'false'
  - id: hourly_hour        # hour of day of the last hourly test (-1 = none), so it runs once per hour
    type: int
    restore_value: no
    initial_value: '-1'
```

## script hourly_recirc (the test: Jet 1 low 30 s, check the pump flag after 10 s)

```yaml
  # Hourly recirculation test: Jet 1 low for 30 s, then back off, and check the pump flag came on.
  - id: hourly_recirc
    mode: single
    then:
      - lambda: |-
          ESP_LOGI("spa", "Hourly recirculation: starting Jet 1 low for 30 s");
      - script.execute:
          id: neo_key
          key: 0
      - delay: 10s
      - lambda: |-
          bool seen = id(pump_recirc) || id(pump1);
          id(hourly_fail) = !seen;
          if (seen) ESP_LOGI("spa", "Hourly recirculation: pump running as expected");
          else ESP_LOGW("spa", "Hourly recirculation: NO pump flag 10 s after the Jet 1 key");
      - delay: 20s
      - lambda: |-
          // Jet 1 steps Off -> Low -> High -> Off: from low that is two presses, from high one
          if (id(pump1)) id(neo_key)->execute(0x00);
          else if (id(pump_recirc)) { id(neo_key)->execute(0x00); id(neo_key)->execute(0x00); }
```

## interval lambda (08:00-19:59 on the hour, skip rules)

```yaml
  # Hourly recirculation: on the hour from 8 AM to 7 PM (so it is over by 8 PM), 30 s of Jet 1 low.
  # Skipped when anything else is going on (a pump is running, priming, a filter cycle running or
  # starting within 2 minutes, Silent Time, Serenity) or when control is disabled.
  - interval: 1s
    then:
      - lambda: |-
          auto now = id(ha_time).now();
          if (!now.is_valid() || now.minute != 0 || now.hour < 8 || now.hour > 19) return;
          if (id(hourly_hour) == now.hour) return;
          id(hourly_hour) = now.hour;
          if (!id(bus_ok) || !id(control_on) || !id(regs_valid)) { ESP_LOGI("spa", "Hourly recirculation skipped: no bus or control off"); return; }
          if (id(pump_recirc) || id(pump1) || id(pump2) || id(filter_cycle) > 0 || id(mand_recirc) ||
              id(priming) || id(serenity)) { ESP_LOGI("spa", "Hourly recirculation skipped: spa is busy"); return; }
          auto soon = ESPTime::from_epoch_local(now.timestamp + 120);
          for (int base : {0x5F, 0x64, 0x69, 0x6E})
            if (neo_sched_active(id(regs), base, now) || neo_sched_active(id(regs), base, soon)) {
              ESP_LOGI("spa", "Hourly recirculation skipped: filter cycle active or starting"); return;
            }
          if (neo_sched_active(id(regs), 0x54, now)) { ESP_LOGI("spa", "Hourly recirculation skipped: Silent Time"); return; }
          id(hourly_recirc)->execute();
```

## binary sensor Hourly Recirculation Failure

```yaml
  - platform: template
    name: "Hourly Recirculation Failure"   # the hourly Jet 1 test saw no pump flag
    id: bs_hourly_fail
    device_class: problem
    lambda: return id(hourly_fail);
```
