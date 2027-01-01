# LAB 1B: Sensor Watchdog

Purpose: <!-- one sentence: what this lab makes happen on purpose, and why (Making Embedded Systems, ch.1 review) -->

Hardware: ESP32-S3 N16R8, BME280 (Adafruit #2652) over STEMMA QT, I2C on SDA = GPIO 8, SCL = GPIO 9.

## Part A: Check everything (the baseline)
<!-- What sensor_task does: read rate, which esp_err_t values are checked, what the counters track. -->

Normal output:
```
I (845) app: Temperature: 72.8 F | Humidity: 90.80 %
| Pressure: 629.8 hPa (ok 1 err 0)
I (1845) app: heartbeat 1
I (1845) app: Temperature: 67.7 F | Humidity: 70.96 
 | Pressure: 1004.1 hPa (ok 2 err 0)
I (2845) app: heartbeat 2
I (2845) app: Temperature: 67.7 F | Humidity: 70.98 
 | Pressure: 1004.2 hPa (ok 3 err 0)
I (3845) app: heartbeat 3
```

## Part B: Unplug it while running
- **B1.** Error name printed by `esp_err_to_name`: `ESP_ERR_INVALID_RESPONSE`
- **B2.** Did the program keep running or crash? <!-- and why: what in your code made that happen --> Program kept running, because the while loop isn't exited from an error, it keeps trying to get a good reading
```
W (3845) app: Read failed: ESP_ERR_INVALID_RESPONSE (ok 3 err 1)
```

## Part C: Plug it back in (the hidden failure)
- **C1. Prediction** (before plugging back in):
  <!-- what you expected, and why --> I think it will keep saying invalid response when the sensor is plugged back in, because the sensor will have to be reconfigured and the code isn't setup to do this.
- **C2. What actually happened:**
  <!-- what read() returned, what the values did, and how that compared with your prediction -->
- **Why:** <!-- what happens to the BME280's registers when it loses power (datasheet section and page) --> It gave readings when plugged it back in, but all of these readings where the sensors default (fallback) values, not legit readings from the sensor. From Section 3.2, page 14: The BME280 resets the logic part when VDD reaches the minimum level (unplugged in this case, so no power) and enteres sleep mode when plugged backed.

### Making the failure visible
Plausible ranges (BME280 datasheet, operating range):

| Quantity | Min | Max | Source (table, page) |
|---|---|---|---|
| Temperature | -40 | 85 | Key features pg. 2 |
| Humidity | 0 | 100 | Key features pg. 2 |
| Pressure | 300 | 1100 | Key features pg. 2 |

Inclusive or exclusive limits, and why: <!-- hint: what the driver does to humidity -->
Includisve for all ranges because. The driver never returns an invalid reading, it clamps the invalid reading to the min or max.

Stuck detection: `STUCK_LIMIT = 4` identical readings in a row.
Looking at the montior, temperature pretty much always changes every reading but there was sometimes 2 readings that were identical so 4 felt like a good middle ground that wasn't too sensitive.

### Recovery
<!-- what happens when stuck or implausible readings are detected: what gets called, how errors from it are handled, what gets reset -->

- **C3.** Why not call `begin()` again to recover?
  <!-- what begin() does to the bus before it talks to the chip -->
Because begin has already been ran once when the program was started, so doing config() works best because you just need to get the sensor out of sleep mode.

## Full test log
Normal → unplugged → errors → replugged → stuck detected → recovered → normal, with no RST press:
```
I (4845) app: Temperature: 68.2 F | Humidity: 73.49 % | Pressure: 1003.7 hPa (ok 5 err 0)
I (5845) app: heartbeat 5
W (5845) app: Read failed: ESP_ERR_INVALID_RESPONSE (ok 5 err 1)
I (6845) app: heartbeat 6
W (6845) app: Read failed: ESP_ERR_INVALID_RESPONSE (ok 5 err 2)
I (7845) app: heartbeat 7
W (7845) app: Read failed: ESP_ERR_INVALID_RESPONSE (ok 5 err 3)
I (8845) app: heartbeat 8
I (8845) app: Temperature: 72.8 F | Humidity: 90.80 % | Pressure: 629.8 hPa (ok 6 err 3)
I (9845) app: heartbeat 9
I (9845) app: Temperature: 72.8 F | Humidity: 90.80 % | Pressure: 629.8 hPa (ok 7 err 3)
I (10845) app: heartbeat 10
I (10845) app: Temperature: 72.8 F | Humidity: 90.80 % | Pressure: 629.8 hPa (ok 8 err 3)
I (11845) app: heartbeat 11
I (11845) app: Temperature: 72.8 F | Humidity: 90.80 % | Pressure: 629.8 hPa (ok 9 err 3)
I (12845) app: heartbeat 12
I (12845) app: Temperature: 72.8 F | Humidity: 90.80 % | Pressure: 629.8 hPa (ok 10 err 3)
W (12845) app: Pass 4 readings have been the same, reading is stuck. Trying to reconfigure sensor.
I (12845) app: Successfully reconfigured.
I (13845) app: heartbeat 13
I (13845) app: Temperature: 74.7 F | Humidity: 87.53 % | Pressure: 1003.6 hPa (ok 11 err 3)
```

## Part D: Statistics and memory
Ring buffer: <!-- size, what gets stored, how the index wraps -->

```
I (9845) app: Last 10: min: 68.5 F | max 72.8 F | avg: 68.9 F
```

- **D1.** Ring buffer address `0x3fc95090`. Region: Internal SRAN, bus: Data, `.data` or `.bss`: .bss because it is the array is initally all zeros <!-- and why -->
- **D2.** Stack size given to `sensor_task`: 4096 bytes. High-water mark: 2869 bytes unused. Margin: <!-- enough? too much? --> The task is given more than it needs with over 2000 bytes left unused

## Stretch (optional)
<!-- RGB LED status, outage timing with esp_timer_get_time(), or delete this section -->

## What I learned
1. The sensor isn't fully resetted when unplugged, it is just put back into sleep when plugged back in. Doing `config()` gets it back in working order because the sensor has already been initalized in the program but needs to be taken out of sleep mode.
2. The sensor in sleep mode (plugged back in during operation) has default values it givens to the temp, humidity, and pressure.
3. The sensor's humidity operation ranges will never give a reading that is out of range, it will always give that out of range reading to the closest operating range; it clamps readings to the possible operating ranges.
