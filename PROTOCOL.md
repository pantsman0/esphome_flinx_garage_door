# Garage Door Opener & Smart Dongle UART Protocol Specification

This document details the serial communication protocol between the "smart" WiFi/BLE dongle (ESP32-C3) and the garage door opener unit (motor controller board). It was reverse-engineered from debug UART captures (`serial_log.txt` and subsequent feature test captures) and is designed to be extensible as additional features are tested.

---

## 1. System Overview & Bus Topology

* **Bus Architecture**: Point-to-point asynchronous serial UART between the dongle MCU (ESP32-C3) and the main motor controller.
* **Roles**:
  * **Master (Dongle)**: Issues commands (`0x41`, `0x52`, `0x54`, `0x56`) and polling queries (`0x45`, `0x46`).
  * **Slave (Opener)**: Acknowledges commands, responds to queries, and pushes unsolicited telemetry streams (`0x49`) during door movement and internal state events (e.g., courtesy light changes).
* **RF Remote Interaction**: Handheld RF remotes communicate directly with the opener's RF receiver; the opener then notifies the dongle via unsolicited telemetry packets (`0x49`) with origin code `0x02`.

```
[ Mobile App / Cloud ]
         |  (BLE / MQTT)
[ ESP32-C3 Dongle ] <==== (UART: 0x23 / 0x40 Binary Protocol) ====> [ Opener Controller ]
                                                                             ^
                                                                             | (433/868 MHz RF)
                                                                     [ Handheld Remote ]
```

---

## 2. Frame Structure & Physical Layer

### Frame Layout

Every packet conforms to the following framing structure:

```
+---------------+--------------+--------------+-------------------+----------------+--------------+
| Header (1B)   | Length (1B)  | Command (1B) | Payload (0..16 B) | Checksum (1B)  | Trailer (1B) |
+---------------+--------------+--------------+-------------------+----------------+--------------+
```

| Field | Size | Description |
| :--- | :---: | :--- |
| **Header** | 1 byte | `0x23` (`#` in ASCII): Master $\rightarrow$ Slave (Dongle to Opener)<br>`0x40` (`@` in ASCII): Slave $\rightarrow$ Master (Opener to Dongle) |
| **Length** | 1 byte | Total byte count of the entire frame (from Header to Trailer inclusive). |
| **Command** | 1 byte | ASCII uppercase character representing the command/message ID. |
| **Payload** | $N$ bytes | Command parameters, query arguments, or telemetry data ($N = \text{Length} - 5$). |
| **Checksum** | 1 byte | 8-bit sum modulo 256 of all preceding bytes in the frame. |
| **Trailer** | 1 byte | `0x0D` (`\r`, ASCII Carriage Return). |

### Checksum Algorithm

The checksum byte is located at index `Length - 2` (the second-to-last byte) and is calculated by summing all preceding bytes from byte index `0` up to `Length - 3`, masked to 8 bits:

$$\text{Checksum} = \left( \sum_{i=0}^{\text{Length} - 3} \text{Frame}[i] \right) \ \& \ \text{0xFF}$$

#### Python Checksum Calculation & Validation
```python
def calc_checksum(frame_bytes: bytes) -> int:
    """Calculates checksum for a frame up to length - 2."""
    return sum(frame_bytes) & 0xFF

def verify_frame(frame: bytes) -> bool:
    if len(frame) < 5:
        return False
    if frame[0] not in (0x23, 0x40):
        return False
    if frame[1] != len(frame):
        return False
    if frame[-1] != 0x0D:
        return False
    return frame[-2] == (sum(frame[:-2]) & 0xFF)

def build_command(cmd: int, payload: bytes = b'') -> bytes:
    """Builds a complete dongle-to-opener frame."""
    length = 1 + 1 + 1 + len(payload) + 1 + 1  # 5 + len(payload)
    partial = bytes([0x23, length, cmd]) + payload
    cs = sum(partial) & 0xFF
    return partial + bytes([cs, 0x0D])
```

---

## 3. Command Reference Summary

| Command ID | ASCII | Direction | Length (Req / Resp) | Description |
| :---: | :---: | :---: | :---: | :--- |
| `0x41` | `'A'` | Bidirectional | 7 B / 7 B | **Motion & Accessory Control**: Open, Stop/Pause, Close, Partial Open, Courtesy Light |
| `0x45` | `'E'` | Bidirectional | 6 B / 23 B | **Full Parameters Query**: Full status, PE beam, & settings dump |
| `0x46` | `'F'` | Bidirectional | 6 B / 10 B | **Device Identifiers**: Reads Area Code & Customer Code |
| `0x49` | `'I'` | Opener $\rightarrow$ Dongle | 17 B (Unsolicited) | **Telemetry Broadcast**: Periodic position, speed, & state |
| `0x52` | `'R'` | Bidirectional | 7 B / 7 B | **Auto-Close Setting**: Enable/disable automatic closing |
| `0x54` | `'T'` | Bidirectional | 7 B / 7 B | **Timer Setting**: Courtesy light auto-off duration |
| `0x56` | `'V'` | Bidirectional | 7 B / 7 B | **Ventilation Setting**: Partial open height preset |

---

## 4. Detailed Packet Specifications

### 4.1 Motion & Accessory Control: `0x41` (`'A'`)

Commands the door to move, pause, partially open, or directly control the courtesy light. The opener responds with an echo ACK within $\approx 100\text{ ms}$.

#### Request (Dongle $\rightarrow$ Opener)
```
23 07 41 <action> <origin> <checksum> 0D
```
* **Byte 3 (`action`)**:
  * `0x00`: **Open**
  * `0x01`: **Stop / Pause**
  * `0x02`: **Close** *(inferred from motor state enum)*
  * `0x03`: **Partial Open (Ventilation)** — opens door to the configured `0x56` height preset and stops automatically with origin `0xFF`.
  * `0xF0`: **Courtesy Light ON** — turns on the courtesy LED directly without moving the door; followed by a `0x45` poll and an unsolicited `0x49` update (`light = 0xF0`).
  * `0xF1`: **Courtesy Light OFF** *(inferred by symmetry with Light Status enum `0xF0`/`0xF1`)*
* **Byte 4 (`origin`)**: `0x01` (App / Dongle trigger)

#### Response (Opener $\rightarrow$ Dongle ACK)
```
40 07 41 <action> 01 <checksum> 0D
```
* **Byte 3 (`action`)**: Echoes requested action (`0x00`, `0x01`, `0x02`, `0x03`, `0xF0`, etc.).
* **Byte 4 (`status`)**: `0x01` = Acknowledged / Success.

---

### 4.2 Real-Time Telemetry & Status Broadcast: `0x49` (`'I'`)

Streamed automatically by the opener:
* **Every 900 ms** continuously while the door is moving.
* Once immediately upon stopping (at limit switch or paused).
* Once immediately upon internal state changes (e.g., courtesy light timing out).

#### Packet Layout (17 Bytes)
```
40 11 49 <state> <light> <rem_H> <rem_L> <done_H> <done_L> <enc_H> <enc_L> <spd_H> <spd_L> <pct> <origin> <cs> 0D
```

| Offset | Type | Field Name | Description |
| :---: | :---: | :--- | :--- |
| `0x00` | `uint8` | Header | `0x40` (`@`) |
| `0x01` | `uint8` | Length | `0x11` (17 bytes) |
| `0x02` | `uint8` | Command | `0x49` (`'I'`) |
| `0x03` | `uint8` | **Motor State** | `0x00`: Opening (moving upward)<br>`0x01`: Stopped / Idle<br>`0x02`: Closing (moving downward) |
| `0x04` | `uint8` | **Light Status** | `0xF0`: Courtesy LED is **ON**<br>`0xF1`: Courtesy LED is **OFF** |
| `0x05..0x06` | `uint16_BE` | **Service Cycles Remaining** | Decrements by 1 every time the door completes a closing cycle (e.g. `0x066B` = 1643). |
| `0x07..0x08` | `uint16_BE` | **Cycles Completed** | Total door cycles executed. Increments by 1 on every close completion (e.g. `0x0165` = 357).<br>*Note*: $\text{Remaining} + \text{Completed} = 2000$ (total service interval). |
| `0x09..0x0A` | `uint16_BE` | **Encoder Position** | Absolute Hall/encoder count ticks:<br>$\approx \text{0x6AE6}$ (27,366) = Fully Closed<br>$\approx \text{0x6FFF}$ (28,671) = Fully Open<br>Total travel $\approx 1,305$ pulses. |
| `0x0B..0x0C` | `uint16_BE` | **Instantaneous Speed / Current** | Motor load or speed indicator. Reads `0x0000` when stopped, non-zero during movement. |
| `0x0D` | `uint8` | **Position Percentage** | Door position percentage from `0x00` (0%, fully closed) to `0x64` (100%, fully open). |
| `0x0E` | `uint8` | **Trigger Origin** | Identifies what caused the movement or stop:<br>`0x01`: App / Dongle command<br>`0x02`: RF Remote Control button press<br>`0xFF`: End-of-travel limit / partial-open target reached (also reported on stationary light-change telemetry) |
| `0x0F` | `uint8` | Checksum | Sum of bytes `0x00` to `0x0E` mod 256. |
| `0x10` | `uint8` | Trailer | `0x0D` (`\r`) |

---

### 4.3 Full Parameters & Status Query: `0x45` (`'E'`)

Polled by the dongle during boot initialization and after applying configuration changes (typically followed immediately by a `0x46` query).

#### Request (Dongle $\rightarrow$ Opener)
```
23 06 45 A5 13 0D
```
* **Byte 3**: `0xA5` (magic query byte).

#### Response (Opener $\rightarrow$ Dongle, 23 Bytes)
```
40 17 45 <rem_H> <rem_L> <done_H> <done_L> <unk0> <unk1> <led_timer> <pe_beam> <autoclose> <unk4> <partial_open> <pct> <state> <unk5> <unk6> <unk7> <unk8> <light> <cs> 0D
```

| Offset | Type | Field Name | Description |
| :---: | :---: | :--- | :--- |
| `0x00` | `uint8` | Header | `0x40` |
| `0x01` | `uint8` | Length | `0x17` (23 bytes) |
| `0x02` | `uint8` | Command | `0x45` (`'E'`) |
| `0x03..0x04` | `uint16_BE` | Service Cycles Remaining | Matches `0x49` byte 5..6 (e.g. `0x066B` = 1643, `0x0647` = 1607) |
| `0x05..0x06` | `uint16_BE` | Cycles Completed | Matches `0x49` byte 7..8 (e.g. `0x0165` = 357, `0x0189` = 393) |
| `0x07` | `uint8` | Unknown 0 | Observed: `0x01` |
| `0x08` | `uint8` | Unknown 1 | Observed: `0x03` |
| `0x09` | `uint8` | **LED Auto-Off Timeout** | Timeout in units of 0.1 minutes (6 seconds), i.e., `minutes × 10`:<br>`0x0A` = 1.0 min, `0x1E` = 3.0 min, `0x32` = 5.0 min, `0x3C` = 6.0 min, `0x46` = 7.0 min, `0x50` = 8.0 min, `0x5A` = 9.0 min |
| `0x0A` | `uint8` | **PE Safety Beam Status** | Photo-electric safety beam presence / status:<br>`0x00`: Not installed / disabled *(observed in `serial_log.txt` prior to PE beam installation)*<br>`0x55`: Installed / active *(observed in all captures after PE beam installation)* |
| `0x0B` | `uint8` | **Auto-Close Setting** | Auto-close mode state (mirrors low nibble of `0x52` byte 3):<br>`0x00`: Auto-close **OFF** (Disabled)<br>`0x04`: Auto-close **ON** (Enabled) |
| `0x0C` | `uint8` | Unknown 4 | Observed: `0x01` |
| `0x0D` | `uint8` | **Partial Open Preset** | Configured partial opening preset level:<br>`0x00` = Disabled / OFF<br>`0x03` = 8 cm<br>`0x04` = 12 cm |
| `0x0E` | `uint8` | **Position Percentage** | Current position (`0x00` = 0% closed, `0x64` = 100% open) |
| `0x0F` | `uint8` | **Motor State** | `0x01` = Stopped / Idle |
| `0x10` | `uint8` | Unknown 5 | Observed: `0x09` |
| `0x11` | `uint8` | Unknown 6 | Observed: `0x06` |
| `0x12` | `uint8` | Unknown 7 | Observed: `0x11` |
| `0x13` | `uint8` | Unknown 8 | Observed: `0x02` |
| `0x14` | `uint8` | **Light Status** | `0xF1`: Courtesy light OFF<br>`0xF0`: Courtesy light ON |
| `0x15` | `uint8` | Checksum | Sum of bytes `0x00` to `0x14` mod 256. |
| `0x16` | `uint8` | Trailer | `0x0D` (`\r`) |

---

### 4.4 Hardware Identifiers Query: `0x46` (`'F'`)

Retrieves opener pairing / manufacturer codes.

#### Request (Dongle $\rightarrow$ Opener)
```
23 06 46 FF 6E 0D
```
* **Byte 3**: `0xFF` (read all identifiers).

#### Response (Opener $\rightarrow$ Dongle, 10 Bytes)
```
40 0A 46 <area_code_H> <area_code_L> <cust_code_H> <cust_code_L> 00 <cs> 0D
```
* **Bytes 3..4**: `Area Code` (`uint16_BE`, e.g., `0x0001`).
* **Bytes 5..6**: `Customer Code` (`uint16_BE`, e.g., `0x0092`).
* **Byte 7**: Reserved / subtype (`0x00`).

---

### 4.5 Set LED Auto-Off Timer: `0x54` (`'T'`)

Configures the courtesy light shutoff delay after motion stops or manual light activation.

#### Request (Dongle $\rightarrow$ Opener)
```
23 07 54 <timeout> 00 <checksum> 0D
```
* **Byte 3 (`timeout`)**: Timeout in 0.1-minute increments (`minutes × 10`). Empirically verified values:

| App Setting | Byte 3 (Hex) | Decimal (0.1 min) | Complete Request Frame |
| :---: | :---: | :---: | :--- |
| 1 min | `0x0A` | 10 | `23 07 54 0a 00 88 0d` |
| 3 min | `0x1E` | 30 | `23 07 54 1e 00 9c 0d` |
| 5 min | `0x32` | 50 | `23 07 54 32 00 b0 0d` |
| 6 min | `0x3C` | 60 | `23 07 54 3c 00 ba 0d` |
| 7 min | `0x46` | 70 | `23 07 54 46 00 c4 0d` |
| 8 min | `0x50` | 80 | *(observed in `0x45` initial state)* |
| 9 min | `0x5A` | 90 | `23 07 54 5a 00 d8 0d` |

* **Byte 4**: `0x00`.

#### Response (Opener $\rightarrow$ Dongle ACK)
```
40 07 54 <timeout> 00 <checksum> 0D
```
Echoes the request with Header `0x40`.

---

### 4.6 Set Partial Open Height: `0x56` (`'V'`)

Configures the ventilation / pet partial open level (triggered via `0x41` with `action = 0x03`).

#### Request (Dongle $\rightarrow$ Opener)
```
23 07 56 <setting> 00 <checksum> 0D
```
* **Byte 3 (`setting`)**: Preset level:
  * `0x00`: **Disabled / OFF** (`23 07 56 00 00 80 0d`)
  * `0x03`: **8 cm** (`23 07 56 03 00 83 0d`)
  * `0x04`: **12 cm** (`23 07 56 04 00 84 0d`)
* **Byte 4**: `0x00`.

#### Response (Opener $\rightarrow$ Dongle ACK)
```
40 07 56 <setting> 00 <checksum> 0D
```
Echoes the request with Header `0x40`.

---

### 4.7 Set Auto-Close Mode: `0x52` (`'R'`)

Enables or disables automatic door closing (requires PE safety beam installed).

#### Request (Dongle $\rightarrow$ Opener)
```
23 07 52 <mode> 00 <checksum> 0D
```
* **Byte 3 (`mode`)**:
  * `0x10`: **Auto-Close OFF (Disabled)** (`23 07 52 10 00 8c 0d`)
  * `0x14`: **Auto-Close ON (Enabled)** (`23 07 52 14 00 90 0d`)
  * *Bit Structure Note*: Bit 4 (`0x10`) is set in the `0x52` write payload, whereas the opener's `0x45` parameter dump (byte `0x0B`) reports only the low nibble (`mode & 0x0F`, i.e., `0x00` for OFF and `0x04` for ON).
* **Byte 4**: `0x00`.

#### Response (Opener $\rightarrow$ Dongle ACK)
```
40 07 52 <mode> 00 <checksum> 0D
```
Echoes the request with Header `0x40` (e.g. `40 07 52 10 00 a9 0d` or `40 07 52 14 00 ad 0d`). Immediately after ACK, the dongle queries `0x45` and `0x46` to confirm the updated state.

---

## 5. BLE / Cloud TLV Mapping Reference

The dongle mirrors the internal UART telemetry into a BLE GATT characteristic and MQTT payload using a TLV (Tag-Length-Value) format prefixed with tag ID `0x27`. Use this table to correlate app actions with UART bytes:

| BLE Tag | UART Source Packet | Field | Decoded Meaning |
| :---: | :---: | :--- | :--- |
| `27 02` | `0x46` bytes 3..4 | Area Code | e.g. `00 01` |
| `27 03` | `0x46` bytes 5..6 | Customer Code | e.g. `00 92` |
| `27 11` | `0x45` byte 13 / `0x56` byte 3 | Partial Open Setting | `00` = Disabled, `03` = 8 cm, `04` = 12 cm |
| `27 12` | `0x45` byte 11 / `0x52` byte 3 | Auto-Close Setting | App writes `10` (OFF) / `14` (ON); `0x45` status reports `00` (OFF) / `04` (ON) |
| `27 13` | `0x45` byte 9 / `0x54` byte 3 | LED Auto-Off Timer | App writes whole minutes (`01`..`09`); UART & BLE status use 0.1-min units (`0A`=1 min, `1E`=3 min, `32`=5 min, `3C`=6 min, `46`=7 min, `50`=8 min, `5A`=9 min) |
| `27 15` | `0x49` byte 3 / `0x45` byte 15 | Motor Motion State | `00` = Opening, `01` = Stopped, `02` = Closing |
| `27 16` | `0x49` bytes 7..8 | Total Cycles Done | e.g. `01 65` (357 cycles), `01 89` (393 cycles) |
| `27 1A` | `0x49` bytes 5..6 | Cycles Remaining | e.g. `06 6B` (1643 cycles), `06 47` (1607 cycles) |
| `27 1B` | `0x45` byte 10 | PE Safety Beam Status | `00` = Not installed / disabled, `55` = Installed / active |
| `27 1C` | `0x49` byte 13 | Door Position % | `00` (0%, closed) to `64` (100%, open) |
| `27 1D` | `0x49` byte 4 | Courtesy Light State | `F0` = Light ON, `F1` = Light OFF |

### BLE Action Commands (`0x41` Triggers)

In addition to `0x27` configuration TLVs, direct action commands arrive from the app as `03 06 <seq> 00 05 10 <op>` and translate to UART `0x41` frames:

| BLE Action Code | UART `0x41` Frame | Decoded Action |
| :---: | :--- | :--- |
| `10 01` | `23 07 41 00 01 6c 0d` | Open |
| `10 03` | `23 07 41 01 01 6d 0d` | Stop / Pause |
| `10 04` | `23 07 41 03 01 6f 0d` | Partial Open (Ventilation) |
| `10 05` | `23 07 41 f0 01 5c 0d` | Courtesy Light ON |

---

## 6. Empirical Verification Timeline

### Capture 1: Initial Motion, Settings & Remote Baseline (`serial_log.txt`, 2026-10-20 — No PE Beam)

Summary of events from `serial_log.txt` demonstrating initial protocol exchanges (prior to PE safety beam installation, `0x45` byte `0x0A` = `0x00`):

| Log Time | Test Action | Exact UART Frame(s) | Decoded State Changes |
| :--- | :--- | :--- | :--- |
| **14:33:04** | Dongle Boot & Init | `23 06 45 a5 13 0d`<br>`23 06 46 ff 6e 0d` | Opener reports: Door Closed (0%), LED off (`F1`), PE beam `00`, Auto-close `00`, 357 cycles done, Area `0001`, Cust `0092`. |
| **14:35:04** | App Open & Pause | `23 07 41 00 01 6c 0d`<br>(Pause at 14:35:10):<br>`23 07 41 01 01 6d 0d` | `40 11 49` telemetry updates position from 1% to 31% (`0x1F`). Opener pauses with Origin: `01` (App). |
| **14:36:25** | App Open (Complete) | `23 07 41 00 01 6c 0d` | Position ramps 35% $\rightarrow$ 100% (`0x64`). Stops automatically with Origin: `FF` (Limit switch). |
| **14:37:31** | Set 8 cm Partial Open | `23 07 56 03 00 83 0d` | Opener ACKs `40 07 56 03 00 a0 0d`. Subsequent `0x45` inquiry shows byte 13 updated to `0x03`. |
| **14:38:05** | Set 5 min LED Timer | `23 07 54 32 00 b0 0d` | Opener ACKs `40 07 54 32 00 cd 0d`. Subsequent `0x45` inquiry shows byte 9 updated to `0x32`. |
| **14:39:38** | Auto Light Timeout | *Unsolicited* `40 11 49 01 f1 ...` | Exactly 180s (3 min prior default) after door stopped opening at 14:36:38, light turns off (`F0` $\rightarrow$ `F1`). |
| **14:42:38** | Remote Shut | *Unsolicited* `40 11 49` stream | State: `02` (Closing), Origin: `02` (Remote). Upon reaching closed limit (0%), cycle counter increments to 358 (`01 66`). |
| **14:43:08** | Remote Open, Cancel, Close | *Unsolicited* `40 11 49` stream | Opens to 33% (`0x21`), pauses on remote button press (Origin `02`), then closes completely. Cycles increment to 359 (`01 67`). |
| **14:45:39** | Disconnect | `E BOD: Brownout` | Dongle power removed. |

### Capture 2: Light, Auto-Close, Partial Open & PE Beam Verification (2026-12-02 — PE Beam Installed)

Summary of events from the `filtered_*.txt` captures after PE safety beam installation (`0x45` byte `0x0A` = `0x55`, BLE tag `27 1B` = `55`):

| Log Time | Capture File | Test Action | Exact UART Frame(s) | Decoded State Changes |
| :--- | :--- | :--- | :--- | :--- |
| **13:29:04** | `filtered_led_set_on_7_6_9min.txt` | Turn Light ON | `23 07 41 f0 01 5c 0d` | Opener ACKs `40 07 41 f0 01 79 0d`. `0x45` shows light ON (`F0`), PE beam `55`, LED timer `50` (8 min). Unsolicited `0x49` confirms `light = F0` at 0% closed. |
| **13:29:10–17** | `filtered_led_set_on_7_6_9min.txt` | Set LED Timer 7 $\rightarrow$ 6 $\rightarrow$ 9 min | `23 07 54 46 00 c4 0d`<br>`23 07 54 3c 00 ba 0d`<br>`23 07 54 5a 00 d8 0d` | `0x45` byte `0x09` updates `0x46` (70) $\rightarrow$ `0x3C` (60) $\rightarrow$ `0x5A` (90). |
| **13:30:00–12** | `filtered_autoclose_on_off.txt` | Auto-Close OFF $\rightarrow$ ON $\rightarrow$ OFF | `23 07 52 10 00 8c 0d`<br>`23 07 52 14 00 90 0d`<br>`23 07 52 10 00 8c 0d` | Opener ACKs with Header `0x40`. `0x45` byte `0x0B` transitions `0x00` $\rightarrow$ `0x04` $\rightarrow$ `0x00` (and BLE `27 12` follows `00` $\rightarrow$ `04` $\rightarrow$ `00`). |
| **13:31:14–22** | `filtered_partial_open_8_12cm_off.txt` | Partial Open 8 cm $\rightarrow$ 12 cm $\rightarrow$ OFF | `23 07 56 03 00 83 0d`<br>`23 07 56 04 00 84 0d`<br>`23 07 56 00 00 80 0d` | `0x45` byte `0x0D` transitions `0x03` (8 cm) $\rightarrow$ `0x04` (12 cm) $\rightarrow$ `0x00` (OFF). |
| **13:33:14–23** | `filtered_led_off_delay_5_3_1_9min.txt` | Set LED Timer 5 $\rightarrow$ 3 $\rightarrow$ 1 $\rightarrow$ 9 min | `23 07 54 32 00 b0 0d`<br>`23 07 54 1e 00 9c 0d`<br>`23 07 54 0a 00 88 0d`<br>`23 07 54 5a 00 d8 0d` | `0x45` byte `0x09` updates `0x32` (50) $\rightarrow$ `0x1E` (30) $\rightarrow$ `0x0A` (10) $\rightarrow$ `0x5A` (90). |
| **13:33:52–54** | `filtered_do_partial_open.txt` | Trigger Partial Open | `23 07 41 03 01 6f 0d` | Opener ACKs `40 07 41 03 01 8c 0d`. `0x49` reports Opening (`00`, Origin `01`) to 2%, then Stopped (`01`, Origin `FF`) at 4% (`0x6B1D`, +55 encoder ticks from closed `0x6AE6`). |

---

## 7. Future Testing & Extension Roadmap

When capturing additional debug logs, test and verify the following hypotheses:

- [x] **Direct Light ON Command**: Confirmed as `0x41` with `action = 0xF0` (`23 07 41 f0 01 5c 0d`).
- [x] **Ventilation / Partial Open Trigger**: Confirmed as `0x41` with `action = 0x03` (`23 07 41 03 01 6f 0d`).
- [ ] **Direct Light OFF Command**: Test turning the courtesy LED off from the app to confirm whether it sends `23 07 41 f1 01 5d 0d`.
- [ ] **Close Command Verification**: Test sending explicit app close command to confirm whether `23 07 41 02 01 6e 0d` directly triggers closing.
- [ ] **PE Safety Beam Obstruction / Fault State**: Test obstructing or disconnecting the PE safety beam (both idle and during closing) to observe whether `0x45` byte `0x0A` (`0x55`) changes or whether `0x49` emits a specific fault/reversal state or origin code.
- [ ] **Auto-Close Timer & Trigger Behavior**: Test whether auto-close supports multiple delay durations (checking `0x52` byte 3/4 and `0x45` bytes `0x0B..0x0C`) and capture an automatic close event in `0x49` to identify its Trigger Origin code.
- [ ] **Remaining Partial Open Presets**: Test if intermediate or larger partial open presets (`0x01`, `0x02`, `0x05+`) are supported on `0x56`.
- [ ] **Buzzer / Warning Beeper**: Test if pre-close alarm settings exist in the protocol.
- [ ] **Force & Speed Profiles**: Inspect remaining unused bytes in `0x45` (offsets `0x07`, `0x08`, `0x0C`, `0x10..0x13`) against any sensitivity/force settings in the mobile app.
