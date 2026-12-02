# Garage Door Opener UART Component for ESPHome

Pure C99 binary serial protocol library (`garage_door_protocol.h` / `garage_door_protocol.c`) packaged as an ESPHome external component (`components/garage_door`).

Implements only the UART serial protocol (`0x23` / `0x40` framing) between the smart dongle and the garage door opener motor controller board — no BLE required.

## Supported Features

| Platform | Entity | Protocol Command / Source |
| :--- | :--- | :--- |
| `cover` | Garage Door (Open, Close, Stop, Position %, Operation) | `0x41` (`0x00`/`0x01`/`0x02`), `0x49`, `0x45` |
| `switch` | `courtesy_light` | `0x41` (`0xF0` ON / `0xF1` OFF), `0x49`, `0x45` |
| `switch` | `auto_close` | `0x52` (`0x14` ON / `0x10` OFF), `0x45` byte `0x0B` |
| `button` | `partial_open` | `0x41` (`0x03`) |
| `button` | `query_status` | `0x45` + `0x46` |
| `number` | `led_off_delay` (1–9 min) | `0x54` (`minutes * 10`), `0x45` byte `0x09` |
| `select` | `partial_open_preset` (`Off`, `8 cm`, `12 cm`) | `0x56` (`0x00`/`0x03`/`0x04`), `0x45` byte `0x0D` |
| `binary_sensor` | `pe_beam_installed` | `0x45` byte `0x0A` (`0x55` = installed, `0x00` = absent) |
| `sensor` | `cycles_completed`, `service_cycles_remaining`, `encoder_position`, `motor_load` | `0x49`, `0x45` |

## Using in ESPHome Builder

Copy `esphome/components/garage_door` into your ESPHome configuration folder (e.g. `/config/esphome/components/garage_door`) and reference it with `external_components:`:

```yaml
external_components:
  - source:
      type: local
      path: components
    components: [ garage_door ]
```

See `example.yaml` for a complete configuration. All entity platforms are optional — include only the ones you want in your YAML.

## Standalone C Library Usage

`components/garage_door/garage_door_protocol.h` and `garage_door_protocol.c` have zero ESPHome or dynamic memory dependencies and compile cleanly as strict C99 (`-std=c99 -Wall -Wextra -Werror -Wpedantic`).
