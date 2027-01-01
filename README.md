# Embedded Systems Self-Study

A self-run course in embedded software, following *Making Embedded Systems*
(Elecia White, 2nd ed.) chapter by chapter. Each chapter gets a hands-on lab on
an ESP32-S3, written in C++ with ESP-IDF, and a lab report.

**Hardware:** ESP32-S3 N16R8 dev board (dual-core Xtensa LX7 at 240 MHz,
16 MB flash, 8 MB PSRAM), plus Adafruit STEMMA QT sensors on I2C.
**Toolchain:** ESP-IDF v6.1.1 on Fedora Linux.

## Labs

| # | Lab | Topic | Report |
|---|-----|-------|--------|
| 1 | [week01_constraints](week01_constraints/) | Cross-compiling, memory map, flash vs. RAM, stack overflow | [README](week01_constraints/README.md) |
| 1B | [week01b_sensor_watchdog](week01b_sensor_watchdog/) | Hidden sensor failures: error checks, plausibility and stuck detection, recovery, ring buffer ([handout](labs/Lab01B_Sensor_Watchdog.pdf)) | [README](week01b_sensor_watchdog/README.md) |

## Slides

- [Unit 1: What Is an Embedded System?](slides/Unit01_What_Is_an_Embedded_System.pdf)

## Building a lab

```bash
cd week01_constraints
idf.py set-target esp32s3
idf.py build flash monitor
```
