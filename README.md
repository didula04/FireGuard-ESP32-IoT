# Fire Guard — ESP32 IoT Fire Monitoring Prototype

![Platform](https://img.shields.io/badge/Platform-ESP32-blue)
![Language](https://img.shields.io/badge/Language-C%2B%2B-blue)
![IoT](https://img.shields.io/badge/IoT-Blynk-green)
![Status](https://img.shields.io/badge/Status-Academic%20Prototype-orange)

## Overview

Fire Guard is an academic hardware project (CHWP) that explores early fire-related condition monitoring using an ESP32, multiple environmental sensors and the Blynk IoT platform. The firmware combines smoke readings, ambient temperature and infrared thermal measurements to classify monitored conditions and provide local visual and audible alerts, alongside remote dashboard monitoring.

> **Safety notice:** This is an academic prototype, not a certified fire alarm or life-safety system. Its thresholds are experimental and must not be relied upon to protect people or property. Use certified fire detection equipment for actual fire protection. Evaluate the prototype using simulated sensor data rather than live fire or smoke exposure.

## Features

- MQ-2 raw analog smoke-level monitoring.
- BME280 ambient temperature monitoring.
- AMG8833 8 × 8 infrared thermal array with minimum, maximum and average temperature reporting.
- Multi-sensor, threshold-based condition classification.
- Blynk IoT dashboard telemetry and thermal-frame transmission.
- Local RGB status indication, buzzer and strobe LED outputs.
- FreeRTOS dual-core tasks and mutex-protected shared sensor data.
- Sensor validity checks, stale-data detection and serial diagnostics.
- Automatic Wi-Fi reconnection and periodic Blynk reconnection attempts.

## System Architecture

```mermaid
flowchart LR
    MQ[MQ-2] --> ESP[ESP32 / FreeRTOS]
    BME[BME280] --> ESP
    AMG[AMG8833] --> ESP
    ESP --> Logic[Condition classification]
    Logic --> Local[RGB / Buzzer / Strobe]
    ESP --> Cloud[Blynk Cloud]
    Cloud --> UI[Blynk Dashboard]
```

## Hardware Components

| Component | Purpose |
|---|---|
| ESP32 | Sensor processing, task scheduling and Wi-Fi communication |
| MQ-2 | Raw analog gas/smoke indication |
| BME280 | Ambient temperature measurement |
| AMG8833 | 64-pixel infrared temperature measurement |
| RGB LED | System status indication |
| Buzzer | Audible indication |
| Strobe LED | Visual alert indication |

## Software and Technologies

- Arduino framework / C++
- ESP32 FreeRTOS
- Blynk IoT (SSL client)
- Adafruit AMG88xx library
- Adafruit BME280 library
- Wi-Fi and I²C communication

## System States

| State | Meaning | RGB indicator |
|---|---|---|
| INITIALIZING | Waiting for initial sensor data | Blue |
| NORMAL | No configured limit exceeded; monitored temperature sensors valid | Green |
| ATTENTION | Elevated reading detected without the combined critical condition | Yellow |
| CRITICAL | Combined smoke and heat condition detected by prototype logic | Red |
| SENSOR FAULT | Temperature sensor validity or local data freshness check failed | Blue |

The critical state activates the buzzer and flashing strobe. In a sensor fault state, the firmware preserves the existing alarm output state. This is an implementation detail, not a validated fail-safe design.

## Blynk IoT Dashboard

The firmware publishes ambient temperature, raw smoke ADC readings, individual sensor status, overall system state, thermal minimum/maximum/average, fixed default and active threshold values, and diagnostic information. It also transmits all 64 thermal pixel readings as comma-separated values for a compatible dashboard visualization.

The live telemetry update interval is 10 seconds, and thermal frames and serial diagnostics are scheduled every 5 seconds. Dashboard visualization requires the corresponding Blynk widget configuration; the firmware alone does not establish that a widget has been configured or tested.

## Firmware Design

The sensor acquisition task runs on ESP32 core 0, while the local indicator task runs on core 1. A FreeRTOS mutex protects shared sensor snapshots. Network communication and scheduled dashboard updates are handled in the main loop, allowing local processing to operate independently of cloud connectivity during normal task operation.

## Configuration and Repository Notes

The supplied source uses placeholders for the Wi-Fi SSID, Wi-Fi password, Blynk template ID and authentication token. Keep real credentials private and out of public Git commits. The project uses fixed experimental thresholds; remote threshold editing is not implemented in the supplied firmware.

## Current Limitations

- Experimental threshold-based classification; no certified accuracy or response-time validation is established.
- MQ-2 readings are raw ADC values, not calibrated smoke concentration measurements.
- BME280 humidity and pressure readings are not used by this firmware.
- MQ-2 sensor fault detection is not independently implemented.
- The firmware does not implement Telegram, WhatsApp, or Blynk event/push notifications.
- Thermal visualization depends on dashboard configuration.
- No license, hardware test results, or deployment certification was supplied.

## Future Improvements

- Validation using controlled, simulated sensor inputs and documented test cases.
- Improved sensor diagnostics and fault handling.
- Dashboard usability and historical telemetry improvements.
- Documented hardware and software verification results.

## Project Status

Developed as an academic collaborative hardware project (CHWP) demonstrating embedded systems, IoT monitoring, multi-sensor processing and concurrent firmware design.

## License

No license has been specified in the supplied project materials.
