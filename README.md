# Automotive ECU – Virtual Vehicle Monitoring, Diagnostics & Safety Control System

An ESP32-based virtual automotive Electronic Control Unit (ECU) developed using Embedded C, ESP-IDF and FreeRTOS. The system monitors simulated vehicle parameters, detects abnormal operating conditions, generates diagnostic trouble codes (DTCs), and implements software-based fail-safe behaviour.

## Features

- Real-time monitoring of simulated engine temperature, RPM and battery voltage.
- ADC-based sensor acquisition using the ESP32 ADC oneshot driver.
- FreeRTOS-based multitasking for sensor acquisition and ECU monitoring.
- Queue-based communication between FreeRTOS tasks.
- Configurable warning and critical operating thresholds.
- Diagnostic trouble code generation for detected faults.
- Three ECU operating states: NORMAL, WARNING and FAIL-SAFE.
- GPIO-controlled status LEDs.
- Queue timeout-based software supervision.
- Serial diagnostic logging for monitoring sensor values and ECU behaviour.

## System Architecture

The application follows a task-based architecture:

1. **Sensor Acquisition Task:** Periodically reads the three ADC inputs and converts raw ADC readings into simulated engineering values.
2. **Data Queue:** Transfers the latest sensor sample from the acquisition task to the monitoring task.
3. **ECU Monitoring Task:** Evaluates sensor readings against configured warning and critical thresholds.
4. **Fault Detection:** Generates diagnostic trouble codes when operating limits are exceeded.
5. **Status Control:** Updates the ECU operating state and corresponding LEDs.
6. **Software Supervision:** Detects missing sensor updates using a queue timeout mechanism.

## Hardware and Software

| Component | Technology |
|---|---|
| Microcontroller | ESP32 |
| Programming Language | Embedded C |
| Framework | ESP-IDF 5.4.2 |
| RTOS | FreeRTOS |
| Simulation | Wokwi |
| Build System | CMake |
| Version Control | Git and GitHub |

## Simulated Sensor Inputs

Three potentiometers are used as adjustable sensor emulators.

| Parameter | ESP32 GPIO | ADC Channel | Engineering Range |
|---|---|---|---|
| Engine Temperature | GPIO34 | ADC1_CH6 | 20–130 °C |
| Engine RPM | GPIO35 | ADC1_CH7 | 0–6000 RPM |
| Battery Voltage | GPIO32 | ADC1_CH4 | 9–15 V |

These values are software-mapped representations of simulated inputs, not measurements from calibrated physical automotive sensors.

## ECU Status Indicators

| ECU State | Description | LED |
|---|---|---|
| NORMAL | All monitored parameters are within normal limits | Green |
| WARNING | At least one parameter has exceeded its warning threshold | Yellow |
| FAIL-SAFE | At least one critical operating condition is detected | Red |

Critical conditions take priority over warning conditions.

## Diagnostic Trouble Codes

| DTC | Description | Trigger Condition |
|---|---|---|
| P0217 | Engine Over Temperature | Temperature ≥ 105 °C |
| P0219 | Engine Overspeed | RPM ≥ 5500 |
| P0562 | System Voltage Low | Battery Voltage ≤ 11.5 V |

Warning thresholds:

- Engine temperature ≥ 95 °C.
- Engine RPM ≥ 4500.
- Battery voltage ≤ 12.0 V.

## Pin Configuration

| Signal | ESP32 GPIO |
|---|---|
| Temperature potentiometer | GPIO34 |
| RPM potentiometer | GPIO35 |
| Battery potentiometer | GPIO32 |
| Green LED | GPIO25 |
| Yellow LED | GPIO26 |
| Red LED | GPIO27 |

## Project Structure

```text
Automotive_MCU/
├── main/
│   ├── main.c
│   └── CMakeLists.txt
├── CMakeLists.txt
├── sdkconfig.defaults
├── diagram.json
├── wokwi.toml
├── README.md
└── .gitignore
```

## Build Instructions

Requirements:

- ESP-IDF 5.4.2
- ESP32 target support
- VS Code with the Espressif IDF extension (optional)

From the project directory, activate ESP-IDF and build:

```bash
. ~/esp/esp-idf/export.sh
idf.py set-target esp32
idf.py build
```

## Running the Simulation

1. Open the project in VS Code.
2. Ensure the Wokwi Simulator extension is installed.
3. Build the firmware using ESP-IDF.
4. Start the Wokwi simulation using the VS Code command palette:
   `F1 → Wokwi: Start Simulator`
5. Open the serial monitor to observe sensor readings, ECU states and diagnostic messages.
6. Adjust the potentiometers to simulate different vehicle operating conditions.

The root `wokwi.toml` file specifies the firmware and ELF paths used by the simulator.

## Test Scenarios

| Test | Input Condition | Expected Result |
|---|---|---|
| Normal operation | All parameters within normal limits | NORMAL state, green LED |
| Temperature warning | Temperature ≥ 95 °C and < 105 °C | WARNING state, yellow LED |
| Temperature critical | Temperature ≥ 105 °C | FAIL-SAFE, red LED, P0217 |
| RPM warning | RPM ≥ 4500 and < 5500 | WARNING state, yellow LED |
| RPM critical | RPM ≥ 5500 | FAIL-SAFE, red LED, P0219 |
| Low battery warning | Battery ≤ 12.0 V and > 11.5 V | WARNING state, yellow LED |
| Low battery critical | Battery ≤ 11.5 V | FAIL-SAFE, red LED, P0562 |

## Limitations

This is a simulator-based educational and portfolio project. It is not production-ready automotive firmware.

- No physical automotive sensors are implemented.
- No physical CAN transceiver or vehicle communication network is implemented.
- No AUTOSAR integration is included.
- The project is not ISO 26262 certified or safety-qualified.
- The queue timeout demonstrates software supervision, not a certified hardware watchdog.
- Fail-safe behaviour is demonstrated through software state handling and LED indications; it does not perform actual engine shutdown.

**Safety note:** The battery voltage is a software-scaled representation. Never connect a real 12 V automotive battery directly to an ESP32 ADC input.

## Purpose

This project demonstrates practical concepts in Embedded C, ESP32 peripheral programming, FreeRTOS multitasking, inter-task communication, ADC interfacing, diagnostic fault detection and embedded software supervision.

