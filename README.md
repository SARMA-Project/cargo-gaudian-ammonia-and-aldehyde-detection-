# CARGO GUARDIAN: Ammonia / Aldehyde Response Monitor

Low-cost Arduino Nano prototype for monitoring the atmosphere inside a food export container, using an **MQ-135** and an **MQ-3** gas sensor, an NTC temperature sensor, a 16x2 I2C LCD, a fan relay, a buzzer and two status LEDs.

> **Research prototype, not a certified gas-safety instrument.**

## What it can and cannot do

MQ-135 and MQ-3 are heated SnO2 sensors. They respond to many reducing gases, not to one gas.

| Sensor | Treated as | Limitation |
|---|---|---|
| MQ-135 | Ammonia-type response | Also responds to other gases (NOx, alcohol, benzene, smoke) |
| MQ-3 | Alcohol / aldehyde-type response | Not selective for acetaldehyde; ethanol triggers it too |

The LCD labels **"AMMONIA REF HIGH"** and **"ACETALDEHYDE REF"** are *response-pattern* labels. They are not confirmed gas identification. Confirming discrimination needs lab testing with certified reference gases, with whole runs held out for validation.

## Features

- Clean-air baseline at start-up, with a warm-up progress bar
- Horizontal bars **and** numeric values (rise above baseline, in ADC counts), plus NTC temperature and raw readings
- Green = safe (fan off, short chirp every 5 s). Red = alarm (fan on, emergency triple beep)
- Separate on/off thresholds, confirmation delays and a minimum fan-on time to avoid relay chatter
- Per-sensor fault detection (reading stuck near 0 or 1023); the system keeps running on the remaining sensor
- LCD driven by software I2C on D4/D5, **no LCD library needed**
- CSV log over Serial at 9600 baud

## Hardware

Arduino Nano (CH340), MQ-135 module, MQ-3 module, NTC 10k module, 1602 I2C LCD, 5 V relay module, 12 V fan, 5 V buzzer, red and green 5 mm LEDs with 330 ohm resistors, buck converter (5.0 V), boost converter, 2S charger module, 2x 3.7 V Li-ion cells, small solar panel.

## Pin map

| Nano pin | Connection |
|---|---|
| A0 | MQ-135 AO |
| A1 | MQ-3 AO |
| A2 | NTC AO |
| D4 / D5 | LCD SDA / SCL (software I2C, address 0x27) |
| D7 | Relay IN1 (fan) |
| D9 | Buzzer |
| D10 | Red LED (via 330 ohm) |
| D11 | Green LED (via 330 ohm) |
| D2 | Optional: to GND at power-up to skip warm-up (bench only) |

## Power

Solar panel, boost converter, 2S charger module, battery, buck converter (set to **5.0 V** with a multimeter) for the Nano, sensors, LCD and relay. The fan runs from the battery (about 7.4 V) through the relay. **All grounds must be common.** Set converter voltages before connecting loads.

## Usage

1. Install the Arduino IDE. Select **Arduino Nano**, the right COM port, and **ATmega328P (Old Bootloader)** if uploads fail with "not in sync".
2. Open `firmware/gas_monitor_final/gas_monitor_final.ino` and upload.
3. Power on **in clean air**. The baseline is taken at the end of warm-up.
4. Tune the settings at the top of the sketch:

| Setting | Meaning |
|---|---|
| `WARMUP_MS` | 30 s for bench tests. Use 180000UL or more for real runs |
| `ON_135`, `ON_3`, `OFF_RISE` | Alarm on/off thresholds, in ADC counts above baseline. **Test values, not ppm** |
| `BAR_FULL` | Rise that fills the bar |
| `RELAY_ON/OFF`, `BUZ_ON/OFF` | Swap if your relay or buzzer logic is inverted |

Brand-new MQ sensors need about 24 hours of burn-in before their readings are meaningful.

## Test sketches (`tests/`)

Run these one at a time when bringing up the hardware.

| Sketch | Tests |
|---|---|
| `i2c_scan_d4d5` | Whether the LCD backpack responds on D4/D5 |
| `lcd_welcome_d4d5` | LCD display |
| `lcd_led_buzzer_test` | LCD, LEDs and buzzer together |
| `output_test` | Fan relay, buzzer and LEDs (Serial prints each step) |
| `sensor_test_d4d5` | MQ-135, MQ-3 and NTC readings on LCD and Serial |
| `mq_relay_test` | Gas sensors driving the fan relay |

`archive/` holds earlier versions that used hardware I2C on A4/A5 and a library-based LCD.

## Known limitations

- No humidity sensor, and temperature is displayed but **not** used for compensation. Humidity and temperature shift MQ baselines.
- The baseline is taken once at start-up; there is no drift correction.
- Calibration does not transfer between sensor units.
- Thresholds are provisional and must be tuned from logged data.

## Status

Individually tested on hardware: LCD (D4/D5), LEDs, buzzer, NTC. The complete `gas_monitor_final` sketch has passed a syntax check only and still needs full hardware verification. The MQ-135 unit had a reported problem under investigation.

## Roadmap

1. Verify the final sketch on hardware and tune thresholds from logs.
2. Log runs in clean air, sanitizer (ethanol) and other vapours, then compare the sensor ratio patterns.
3. Add a DHT11 for humidity, then apply compensation fitted to your own data.
4. Lab validation with certified reference gases and held-out test runs.
