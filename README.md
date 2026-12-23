# ESPHome for the Xiaomi / Mi heater `zhimi.heater.mc2a`

Replaces the stock firmware on the heater's own ESP32-WROOM-32U. Touch keys, panel lights,
buzzer, room thermostat, off timer, child lock and heating protection live in a component,
so your YAML stays short: see [example.yaml](example.yaml).

> **Status: works on one heater, testing not finished.** Do not leave it heating unattended. This device
> switches 2200 W of mains power.

## What has been tested

On one heater, 22 and 23 December 2026:

| Test | Result |
|---|---|
| Boot, Wi-Fi, updates over Wi-Fi, Home Assistant | Works |
| Touch keys, panel lights, buzzer, temperature sensor | Work |
| Both relay outputs on a 12 V bench supply | 3.3 V at the 2200 W setting, 0 V after a fault |
| Fault when the feedback signal is missing (12 V) | Heating locked out after about 31 s |
| 220 V, heating off | Steady feedback signal, no heating |
| 220 V at 2200 W for 4 minutes, then 1300 W and 900 W | House load rose by about 2150 W, plug and cable stayed cool, no fault |
| 220 V, thermostat | Stopped by itself above 24.5 °C at a 24 °C target, restarted below 23.5 °C |
| 220 V, long run | **In progress** |
| Regulating on a room sensor (`room_sensor`, below) | **Not tested on the heater** |
| Losing the feedback signal while heating on 220 V | **Not tested** |

## Before flashing

- **Back up the full 4 MB flash first** (`esptool read_flash 0 0x400000 backup.bin`), and take a new
  backup if the stock firmware has updated itself since your last one. It is the only way back.
  It contains the device token and keys, so never publish it.
- Unplug the heater from mains. Flash and test the board alone from an isolated 12 V supply. Never
  have a USB-UART adapter and mains connected together.
- Leave the thermal cutoffs in place. Software is not a substitute for them.

## Chip

The module carries a **single-core** ESP32 (revision 1.0), so the build sets `CONFIG_FREERTOS_UNICORE`.
A default dual-core build does not boot on it.

The factory MAC in its eFuse fails the CRC check, so the build also sets `ignore_efuse_mac_crc`. Without
it the heater restarts in a loop as soon as Wi-Fi starts.

## Pins

Read from the stock firmware built in May 2022. The December 2026 build uses the same pins, except
that it no longer reads GPIO15. All the pins in use have since worked on the heater, but which of the two
relay pins carries 900 W and which 1300 W has not been measured:

| GPIO | Function |
|---|---|
| 2 | Relay, 900 W |
| 4 | Relay, 1300 W (both on = 2200 W) |
| 15 | Feedback signal from the power board |
| 36 | NTC, 5 kΩ at 25 °C, 5.1 kΩ to 3.3 V |
| 5 | Buzzer, 3100 Hz |
| 18 / 19 | TM1650 LED driver, data / clock |
| 14 / 26 + 12 | CSK05T touch, data / clock (stock drives both clock pins, and so does this) |
| 27 / 13 | CSK05T reset / interrupt (interrupt unused here) |
| 22 / 23 | EEPROM SDA / SCL (unused here) |

The power board connector is marked `1`, `2`, `T`, `GND`, `12V`. `1` and `2` are the relay outputs. The `T`
wire drives GPIO15 through an inverting stage (checked on the bench). The signal stayed at about 5950 edges a minute during a short 1300 W run on 50 Hz mains.

## Protection

Heating stops when:

- the temperature sensor is open, shorted, out of range, or silent for 30 s
- the room reaches 40 °C
- the power board's feedback signal is missing for 30 s while the heater is on. This locks heating out
  until **Reset fault** is pressed or the board reboots. The signal is the mains frequency (6000 edges
  a minute at 50 Hz, measured); anything outside 5000 to 8200 is treated as noise. The
  stock firmware had a similar check up to its July 2025 build, but dropped it in December 2026, for a
  reason we do not know. Set `feedback_timeout` (10 to 180 s) to change the delay
- an update over Wi-Fi starts

The heater always boots switched off, and no relay closes until the feedback signal is seen. On a 12 V
bench supply there is no such signal, so no relay output turns on and a fault about 30 s after switching on
is expected. The check cannot tell the real signal from 50/60 Hz hum picked up by a loose wire.

The rules are in [heater_logic.h](components/mi_heater_mc2a/heater_logic.h), with tests in
[tests/test_logic.cpp](tests/test_logic.cpp).

## Changing a setting

```yaml
climate:
  - id: !extend mi_heater
    feedback_timeout: 60s
```

### Regulate on a sensor elsewhere in the room

The heater warms its own sensor: next to a separate room sensor it read the same when cold, and 2 to 3 °C
too high while heating. To use a sensor from Home Assistant instead:

```yaml
sensor:
  - platform: homeassistant
    id: room_sensor
    entity_id: sensor.your_room_temperature

climate:
  - id: !extend mi_heater
    room_sensor: room_sensor
```

The heater goes back to its own sensor when the room sensor is unavailable, or when Home Assistant has been
gone for 5 minutes. Its own sensor must still work and still enforces the 40 °C limit. A room sensor that reads more
than 5 °C below the heater's own is treated as 5 °C below, in case it is stuck at an old value.

### Correct the heater's own sensor

If the temperature reads wrong next to a thermometer you trust while the heater is cold, correct it:

```yaml
sensor:
  - id: !extend room_temperature
    filters:
      - offset: 1.0
```
