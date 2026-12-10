<h1 align="center">ESP32 RC Soccer Robot</h1>

<p align="center">
  <b>A fast, high-torque soccer robot driven by a FlySky RC transmitter. Built with an ESP32, two BTS7960 motor drivers and a 3S LiPo battery.</b>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/MCU-ESP32-E7352C?logo=espressif&logoColor=white" alt="ESP32">
  <img src="https://img.shields.io/badge/Firmware-Arduino%20C%2B%2B-00979D?logo=arduino&logoColor=white" alt="Arduino C++">
  <img src="https://img.shields.io/badge/Radio-FlySky%20FS--i6X%20%2B%20FS--iA10B%20(iBUS)-1565C0" alt="FlySky FS-i6X and FS-iA10B over iBUS">
  <img src="https://img.shields.io/badge/Drivers-2x%20BTS7960-2E7D32" alt="BTS7960">
  <img src="https://img.shields.io/badge/Battery-3S%20LiPo%2011.1V-F57C00" alt="3S LiPo">
  <img src="https://img.shields.io/badge/License-MIT-yellow" alt="MIT License">
</p>

<p align="center">
  <img src="assets/media/bot_demo9.gif" alt="Soccer bot in action" width="720">
</p>

> Our team-built robot for robot soccer competitions. This repository has the firmware, wiring details and reports from the events we have competed in.

> [!NOTE]
> **Looking for the Bluetooth phone-controlled version?** The earlier build, with its own wiring, app commands and firmware, is documented here: **[Bluetooth Version ➔](bluetooth-version/README.md)**

---

## Table of Contents

- [Overview](#overview)
- [Key Features](#key-features)
- [Hardware](#hardware)
- [System Architecture](#system-architecture)
- [Wiring and Pin Map](#wiring-and-pin-map)
- [Controls](#controls)
- [Firmware](#firmware)
- [Safety System](#safety-system)
- [Getting Started](#getting-started)
- [Gallery](#gallery)
- [Competitions](#competitions)
- [License](#license)
- [Team](#team)

---

## Overview

This is a two-motor, tank-style robot made for robot soccer. In this game, strong pushing power and quick direction changes matter more than top speed.

A **FlySky FS-i6X** transmitter sends commands over 2.4 GHz to an **FS-iA10B** receiver on the robot. The receiver passes every channel to the **ESP32** on a single **iBUS** wire. The ESP32 mixes the stick positions into PWM signals for two **BTS7960** motor drivers. The motors run directly from an **11.1 V 3S LiPo** battery, and a separate **XL4015** buck converter gives the ESP32 and the receiver a stable 5 V supply.

The power system is protected by a battery fuse and decoupling capacitors, and the firmware will not move the motors until the robot is deliberately armed.

---

## Key Features

- **Strong drive:** the BTS7960 drivers (43 A peak each) are powered straight from the battery for high torque and fast response.
- **Proportional control:** stick movement maps smoothly to motor speed, so you can dribble gently or sprint at full power.
- **Variable top speed:** a knob on the transmitter sets the maximum speed on the fly.
- **Arm / disarm switch:** motors stay off until a switch is turned on with the sticks centered.
- **Straight-line calibration:** a built-in routine trims the left/right motor balance from the transmitter and saves it to flash memory.
- **Signal-loss failsafe:** the motors stop within 120 ms if iBUS frames stop arriving, and the robot must be re-armed afterwards.
- **Smooth drive:** acceleration and deceleration are ramped, which reduces current spikes.
- **Reversal protection:** a short pause when changing direction protects the drivers and motors.
- **Watchdog timer:** the ESP32 resets itself if the control loop ever hangs.
- **Frame validation:** every iBUS frame is checksum-checked and range-checked before it is used.
- **Low-noise motors:** 20 kHz PWM keeps the motors free from audible whine.
- **Works on both ESP32 cores:** the code builds on Arduino core 2.x and 3.x with no extra libraries.
- **Protected power:** a 25 A battery fuse and decoupling capacitors on the drivers and the logic supply.

---

## Hardware

| Component | Specification | Role |
|:--|:--|:--|
| **Microcontroller** | ESP32 (WROOM-32), Wi-Fi + Bluetooth | Reads the iBUS data and creates PWM signals |
| **Motor drivers** | 2x BTS7960 (43 A peak) | Control motor speed and direction |
| **Motors** | 2x 37GB 800 RPM metal gear motors | Drive and pushing power |
| **Battery** | 11.1 V 3S LiPo, 2200 mAh (high C-rating) | Main power source |
| **Regulator** | XL4015 step-down buck module | Converts 11.1 V to 5 V for the ESP32 and receiver |
| **Transmitter** | FlySky FS-i6X (2.4 GHz) | Hand-held RC controller |
| **Receiver** | FlySky FS-iA10B (10 channels, iBUS output) | Sends all channels to the ESP32 on one wire |
| **Fuse** | 25 A, on the battery positive line | Protects the battery and wiring from a short |
| **Driver capacitors** | 1000 µF across the power terminals of each BTS7960 | Absorb motor current spikes and voltage ripple |
| **Logic capacitors** | 470 µF and 0.1 µF across ESP32 VIN and GND | Stabilise the 5 V logic supply and filter noise |

<p align="center">
  <img src="assets/hardware/soccer_robot.jpg" alt="Assembled soccer bot" width="560">
</p>

---

## System Architecture

<p align="center">
  <img src="assets/diagrams/system_architecture_flysky.png" alt="System architecture diagram" width="800">
</p>

### Circuit Diagram

<p align="center">
  <img src="assets/hardware/Circuit_diagram_flysky.png" alt="Circuit diagram" width="760">
</p>

---

## Wiring and Pin Map

### Motor drivers

| Signal | ESP32 GPIO | Driver | Function |
|:--|:--:|:--|:--|
| `L_RPWM` | 21 | Left BTS7960 | Forward |
| `L_LPWM` | 19 | Left BTS7960 | Backward |
| `R_RPWM` | 23 | Right BTS7960 | Forward |
| `R_LPWM` | 22 | Right BTS7960 | Backward |

- `VCC`, `R_EN` and `L_EN` of both driver modules are connected to the ESP32 **3V3** pin. Because of this, no enable pins are used in the code.

### FlySky receiver (i-BUS SERVO port)

| Receiver pin | Connects to | Function |
|:--|:--|:--|
| `SERVO SIG (iBUS)` | ESP32 **GPIO 16** (RX2) | iBUS data into UART2 |
| `SERVO VCC (+5V)` | ESP32 **VIN** (XL4015 5 V output) | Receiver power |
| `SERVO GND (-)` | ESP32 **GND** (common) | Common ground |

- The receiver's **SENS** port is not used.
- Connect all grounds together: battery, buck converter, ESP32, receiver and both drivers.

### Protection components

| Component | Where it connects |
|:--|:--|
| 25 A fuse | In series with the battery positive line |
| 1000 µF capacitor (x2) | Across the power terminals (B+ and B-) of each BTS7960, one per driver |
| 470 µF capacitor | Across ESP32 VIN and GND |
| 0.1 µF capacitor | Across ESP32 VIN and GND, next to the 470 µF |

> [!WARNING]
> This robot draws a very high current from a LiPo battery. Use wires with the right rating, keep the fuse and a power switch on the battery line, and never leave a charged battery connected to a circuit you have not tested.

> [!IMPORTANT]
> A common ground is required. Without it, the iBUS data will be unreliable and the robot may behave unpredictably. Also confirm that the iBUS signal level is safe for the ESP32 (3.3 V) before connecting it to GPIO 16.

> [!TIP]
> Electrolytic capacitors are polarised, so check the + and - markings before connecting them. Choose a voltage rating above the 12.6 V of a full 3S battery, such as 16 V or 25 V.

> [!TIP]
> If a motor spins the wrong way, swap its two wires on the ESP32:
> - **Left motor:** swap GPIO **21** and GPIO **19**
> - **Right motor:** swap GPIO **23** and GPIO **22**
>
> You can also flip the matching `REVERSE_*` setting in the firmware instead.

---

## Controls

### Transmitter mapping (FS-i6X)

| Channel | Control | Function |
|:--:|:--|:--|
| **CH1** | Right stick X | Steering while driving |
| **CH2** | Right stick Y | Forward / reverse |
| **CH4** | Left stick X | Spin in place |
| **CH5** | VRA knob | Left/right balance trim (used only during calibration) |
| **CH6** | VRB knob | Maximum speed |
| **CH7** | SWA switch | Arm / disarm the motors |
| **CH8** | SWB switch | Middle position = calibration mode, upper or lower = normal driving |

### Speed knob

VRB sets the top PWM value the motors can reach, from **70** (knob fully down) to **255** (knob fully up). Stick movement is scaled inside that limit, so the same stick throw gives gentler or harder driving depending on the knob.

### Arming sequence

1. Switch on the transmitter, with **SWA off** and the sticks centered.
2. Power the robot. The ESP32 waits for valid iBUS frames and for SWA to be off.
3. Turn **SWA on** with the sticks centered. The motors are now armed.
4. Turn **SWA off** at any time to stop the motors immediately.

### Straight-line calibration

If the robot drifts to one side when driving straight, trim it from the transmitter:

1. Arm the robot, put **SWB in the upper or lower position**, and center all sticks.
2. Move **SWB to the middle**. The current VRA position becomes zero and calibration starts.
3. Drive forward and adjust **VRA** until the robot goes straight.
   - VRA right: the right motor becomes relatively stronger.
   - VRA left: the left motor becomes relatively stronger.
4. Move **SWB back to the upper or lower position** to save the setting permanently.

The correction is limited to ±12 % and affects forward and backward driving only. It is stored in flash memory, so it survives power cycles. Turning SWA off during calibration cancels it without saving.

---

## Firmware

The firmware is one Arduino sketch: [`soccer_bot_flysky.ino`](soccer_bot_flysky/soccer_bot_flysky.ino).

<p align="center">
  <img src="assets/diagrams/firmware_flow_flysky.png" alt="Firmware flowchart" width="820">
</p>

### How it works

1. The ESP32 reads iBUS frames on **Serial2 (GPIO 16) at 115200 baud**.
2. Each 32-byte frame is checked with its checksum, and the channels the robot uses must be inside a valid range (900 to 2100 µs).
3. The sticks are passed through a deadband and converted to values from -1 to +1.
4. Drive, steering and spin are mixed into a left and a right motor value.
5. The VRB knob sets the speed limit, and a minimum drive PWM keeps the motors from stalling at very small stick movements.
6. The ramp stage limits how quickly each motor changes speed and pauses briefly when a motor reverses.
7. The result is sent to the BTS7960 drivers as 20 kHz PWM.

### Motor mixing

| Command | Left motor | Right motor |
|:--|:--:|:--:|
| Forward (CH2) | +F | +F |
| Steering (CH1) | +T | -T |
| Spin (CH4) | +P | -P |

*F, T and P are the stick values after deadband and gain. Steering uses a 0.75 gain and spin uses a 1.0 gain. If either motor value goes above full scale, both are scaled down together so the turning direction is preserved.*

### Tuning settings

All of these are constants at the top of the sketch.

| Setting | Default | Purpose |
|:--|:--:|:--|
| `IBUS_TIMEOUT_MS` | 120 ms | Time without a valid frame before the failsafe triggers |
| `STICK_DEADBAND` | 0.06 | Ignored stick movement around the center |
| `STEERING_GAIN` | 0.75 | Strength of steering while driving |
| `SPIN_GAIN` | 1.00 | Strength of spinning in place |
| `SPEED_MIN_PWM` | 70 | Top speed with the VRB knob fully down |
| `MIN_DRIVE_PWM` | 35 | Smallest PWM sent to a motor when it is driven |
| `MAX_BALANCE_CORRECTION` | 0.12 | Largest left/right trim from calibration |
| `ACCEL_STEP` / `DECEL_STEP` | 12 / 24 | PWM change per ramp step when speeding up / slowing down |
| `REVERSAL_PAUSE_MS` | 60 ms | Pause when a motor changes direction |
| `REVERSE_STEER`, `REVERSE_FORWARD`, `REVERSE_SPIN` | false | Flip a stick direction without rewiring |

---

## Safety System

| Protection | What it does |
|:--|:--|
| **Disarmed at boot** | Motors stay off until valid iBUS frames arrive, SWA is off, and then SWA is turned on with the sticks centered. |
| **Signal timeout** | If no valid frame arrives for 120 ms, the motors stop at once. |
| **Latched failsafe** | After a signal loss, SWA must be turned off and on again before the robot can move. It will not restart by itself. |
| **Arm switch** | SWA off stops the motors immediately and cancels calibration. |
| **Centered sticks to arm** | The robot cannot be armed while a stick is held away from center. |
| **Frame validation** | Frames with a bad checksum or out-of-range channel values are ignored. |
| **Reversal pause** | Motors stop briefly before reversing, which protects the drivers. |
| **Watchdog** | A 1 second watchdog resets the ESP32 if the main loop stops responding. |
| **25 A fuse** | Protects the battery and wiring from a short circuit. |

> [!IMPORTANT]
> Set the **receiver failsafe** on the FS-i6X so that **CH7 (SWA) goes to its off position** when the signal is lost. Together with the ESP32 timeout, this makes sure the motors are disarmed even if the receiver keeps sending frames.

---

## Getting Started

**What you need**

- Arduino IDE with the **ESP32 board package** by Espressif (core 2.x or 3.x). No extra libraries are needed.
- A **FlySky FS-i6X** transmitter and an **FS-iA10B** receiver.

**Transmitter setup**

1. Bind the FS-i6X to the FS-iA10B using the receiver's bind button.
2. Set the receiver output mode to **iBUS**.
3. Make sure at least **8 channels** are enabled and that CH5 to CH8 are assigned to VRA, VRB, SWA and SWB as in the [mapping table](#transmitter-mapping-fs-i6x).
4. Configure the receiver **failsafe** so that CH7 (SWA) goes to its off position.

**Robot setup**

1. Wire the robot as shown in [Wiring and Pin Map](#wiring-and-pin-map), including the fuse and capacitors. Do not connect the battery yet.
2. Download [`soccer_bot_flysky.ino`](soccer_bot_flysky/soccer_bot_flysky.ino) and open it in the Arduino IDE.
3. Choose **ESP32 Dev Module** as the board, select your COM port and upload.
4. Switch on the transmitter with **SWA off** and the sticks centered, then connect the battery.
5. Open the serial monitor at 115200 baud. When you see `Failsafe cleared. Turn SWA ON to arm.`, turn SWA on.
6. Test with the wheels off the ground, check that each motor turns the right way, then calibrate straight driving.

The serial monitor prints all channel values together with the arm, calibration and balance state twice a second, which helps with debugging.

---

## Gallery

<p align="center">
  <img src="assets/hardware/soccer-bot.jpg" alt="Soccer bot showcase" width="640">
</p>

---

## Competitions

Reports from the events this robot has taken part in.

| Event | Organiser | Report |
|:--|:--|:--|
| ROBO LEAGUE 2026 | Robotics Club of BRAC University (ROBU) | [Read the report](competitions/ROBO-LEAGUE-2026/README.md) |
| 6th International Robo Tech Olympiad 2026 | Robo Tech Valley (hosted by Daffodil International University) | [Read the report](competitions/ROBO-TECH-OLYMPIAD-2026/README.md) |

---

## Team

<p align="center">
  <img src="assets/media/Team%20Work.jpg" alt="Team" width="640">
</p>

Designed and built by our robotics team.

| Member | Role |
|:--|:--|
| **Farhan Shahriar Shihab** ([@iamfarhan99](https://github.com/iamfarhan99)) | Firmware, Wiring Design & Documentation |
| **Ashraful Islam Shuvo** ([@iamashrafulshuvo](https://github.com/iamashrafulshuvo)) | Hardware & Assembly |
| **Tasnimul Hasan** | Testing & Driving |
| **Sadia Tanjim Joya** | Support |

> Ashraful Islam Shuvo maintains his own version of this project: [Soccer-bot](https://github.com/iamashrafulshuvo/Soccer-bot)

---

## License

This project is licensed under the [MIT License](LICENSE).
