# Smart Construction Site Coordination System
Arduino Uno prototype for COMP6100001 Software Engineering Final Project

A conveyor delivers a package to a destination zone. The main safety rule (FR-01) is that **the conveyor never starts if the destination zone is occupied or the ultrasonic reading is invalid**. An IR sensor detects the package at the end of the conveyor and updates the stock count automatically.

**Authors:** Catherine Isabelle Ong (2802501035) and Darrus Loamayer (2802460230)
**Lecturer:** Raymond Bahana, ST., M.Sc

## Features

- Delivery button starts the conveyor only if the end sensor is clear and the zone is clear.
- Zone distance is the median of 5 ultrasonic readings (valid range 2-400 cm, occupied below 15 cm). Too few valid readings counts as invalid and the conveyor does not start.
- While running, the zone is rechecked every 500 ms.
- If the zone becomes blocked, the conveyor stops (red LED and beep), waits 5 seconds, shows `RECHECKING...` and checks again. If clear, the green LED turns on and the conveyor resumes. If still blocked, the red LED and buzzer signal again and it rechecks every 5 seconds until the zone is clear.
- The IR sensor detects the package: the conveyor stops, the stock increases by 1 (maximum 99) and the LCD shows `DELIVERED`.
- 10-second timeout if no package arrives.
- Remove button decreases the stock by 1 (never below 0).
- Status and stock are shown on a 16x2 I2C LCD, with LEDs and a buzzer for feedback.

## Hardware

| Component | Arduino pin |
|---|---|
| Delivery button | D2 (INPUT_PULLUP) |
| Remove button | D3 (INPUT_PULLUP) |
| HC-SR04 ultrasonic sensor | TRIG D4, ECHO D5 |
| IR obstacle sensor | OUT D6 (LOW = object detected) |
| Red LED | D7 |
| Green LED | D8 |
| Buzzer module (active-low) | D9 |
| L9110 motor driver | A-1A D10 (PWM), A-1B D11 |
| 16x2 I2C LCD | SDA A4, SCL A5 |

- The DC motor is powered by a separate 3 x AA battery pack connected to the L9110 only. The battery negative, the L9110 GND and the Arduino GND share one common ground.
- Power the Arduino first, then connect the motor battery. This keeps the driver inputs from floating and stops the motor from running on its own.

## Software

- Arduino IDE
- Libraries: `Wire` (built in) and `LiquidCrystal I2C` by Frank de Brabander
- The sketch finds the LCD address (0x27 or 0x3F) automatically.

## How to run

1. Wire the hardware as in the table above.
2. Install the `LiquidCrystal I2C` library in the Arduino IDE.
3. Open `Software Engineering FP Code - Catherine & Darrus.ino`, select Arduino Uno and the correct port, then upload.
4. Open the Serial Monitor at 9600 baud to see distances and status messages.
5. Connect the motor battery after the Arduino is powered. The LCD shows `READY`.

## LCD messages

| Message | Meaning |
|---|---|
| `READY` | Waiting for a button press |
| `RUNNING` | Conveyor is moving |
| `END NOT CLEAR` | IR sensor detects an object, delivery refused |
| `ZONE OCCUPIED` | Zone is occupied, delivery refused |
| `SENSOR INVALID` | Ultrasonic reading invalid, delivery refused |
| `ZONE BLOCKED` | Zone became blocked while running, conveyor stopped |
| `RECHECKING...` | Checking the zone again after 5 seconds |
| `CLEAR - RUNNING` | Zone is clear, conveyor resumed |
| `STILL BLOCKED` | Zone still blocked, will recheck in 5 seconds |
| `DELIVERED` | Package detected, stock increased by 1 |
| `TIMEOUT` | No package within 10 seconds |
| `STOCK REMOVED` / `STOCK EMPTY` | Result of the Remove button |

## Settings

Constants at the top of the sketch: `OCCUPIED_BELOW_CM` (15), `MOTOR_SPEED` (180), `MOTOR_TIMEOUT_MS` (10000), `HOLD_TIME_MS` (2000), `ZONE_RECHECK_MS` (500), `BLOCK_WAIT_MS` (5000), `DEBOUNCE_MS` (50), `MAX_STOCK` (99).

## Limitations

- One conveyor, one zone and one package at a time.
- The stock count is kept in memory and resets when the Arduino loses power.
- The 5-second recheck uses the ultrasonic sensor only. The IR sensor is used to detect the package at the end.
- Scaled prototype, not a site-ready industrial system.
