# Lego Remote controlled car

This project was built during the Embedded Project 1 course. The course guided it week by week: each week added one part of the car, and the final version brings all those parts together.

This repository contains the final Arduino and ESP8266 code, the documentation, and photos and videos of the car. The final demonstration was concluded successfully. The code was well tested and works for this particular project setup (the motors, wheel encoders, compass, joystick, LCD and wiring described in this document). A different setup may need changed settings.

A small car that can be driven in two ways: from a web page (through an ESP8266 Wi-Fi board) or with a joystick. An Arduino Mega runs the car: it counts wheel pulses to drive exact distances, uses a compass to turn to exact headings, and shows its state on a 20x4 LCD.

This document describes the whole final code: what the system does, how its parts are connected, and what every function does. Diagrams are included as images (`docs/diagrams/`) and as editable Mermaid text ([docs/diagrams-mermaid.md](docs/diagrams-mermaid.md)).

## Contents

1. [What the system does](#1-what-the-system-does)
2. [System overview and block diagram](#2-system-overview-and-block-diagram)
3. [Software architecture](#3-software-architecture)
4. [Communication between the parts](#4-communication-between-the-parts)
5. [Arduino Mega firmware](#5-arduino-mega-firmware)
6. [ESP8266 firmware](#6-esp8266-firmware)
7. [The web page](#7-the-web-page)
8. [The LCD](#8-the-lcd)
9. [Building and using the car](#9-building-and-using-the-car)
10. [Test results](#10-test-results)
11. [Limits and notes](#11-limits-and-notes)
12. [Folder structure](#12-folder-structure)
13. [Photos and videos](#13-photos-and-videos)

---

## 1. What the system does

| Function | How it works for the user |
|---|---|
| Drive a distance | Web buttons FORWARDS and BACKWARDS, 10 cm or 50 cm. The car counts wheel pulses and stops at the distance, keeping both wheels in step so it drives straight. |
| Turn by an angle | A slider from -180 to 180 degrees. The car turns by that amount from where it points now, by the shortest way, using the compass. |
| Turn to a direction | Buttons Find North, East, South and West. The car turns once to that compass direction. |
| Set the speed | A text box (100 to 255). The value is checked on the page and again on the Mega before it is used. |
| Calibrate the compass | At every start, and with the Calibrate North button at any time: the direction the car faces now counts as North. |
| Drive with the joystick | The further the stick is pushed, the faster the car goes; left and right steer. |
| Switch the mode | The joystick button switches between ESP mode (web page) and joystick mode. The car stops at every switch. |
| Show the state | The LCD shows the mode, the latest command, the compass heading and the pulses and distance of both wheels. |
| Handle errors | A stuck turn is retried and then abandoned, a stalled drive is stopped, a failing compass is reported, and bad commands are rejected. Errors appear on the LCD and on Serial. |

### Where the final demonstration requirements are implemented

| Requirement | Implemented in |
|---|---|
| Compass calibration with an offset | `calibrateCompass()` and `readHeadingTenths()` in `compass.ino` |
| Speed text box with a warning | `setSpeed()` in `script.js`, `handleSpeed()` in `command.ino` |
| Distances 10 cm and 50 cm | the four URL handlers in `esp_web.ino`, `handleDist()` in `command.ino` |
| Find North, East, South, West | `handleFind()` in `command.ino`, the Find buttons on the page |
| Driving with the joystick | `joystick.ino` |
| Driving from the web page | `drive.ino`, `turn.ino`, `esp_web.ino` |
| Switching between joystick and ESP mode | `mode.ino` |
| LCD: mode, compass, pulses and distances, joystick values, latest ESP command | `display.ino` |
| Error handling | `checkTurnStuck()` in `turn.ino`; all its lines are marked `ERROR handling` |
| Code divided into functions with comments | the tab structure described in section 3 |

---

## 2. System overview and block diagram

![System block diagram](docs/diagrams/01-system-block-diagram.png)

The diagram as an editable file: [01-system-block-diagram.svg](docs/diagrams/01-system-block-diagram.svg).

There are three programmable parts and five pieces of hardware attached to the Mega:

* The browser (a phone or a PC) shows the web page and sends requests.
* The ESP8266 joins the Wi-Fi network, serves the web page and turns each request into one line of text, which it prints on its serial port.
* The Arduino Mega reads those lines and controls the car. It also reads the joystick directly.

### Pins and connections

| Part | Mega pins | Notes |
|---|---|---|
| Motor driver, direction | 7 (right), 8 (left) | `Motor_forward` = 1, `Motor_return` = 0; the front of the car is the end with the RJ45 port |
| Motor driver, speed (PWM) | 9 (right), 10 (left) | `analogWrite`, 0 to 255 |
| Wheel encoders | 2 (left), 3 (right) | external interrupts, counted on a falling edge |
| CMPS14 compass | SDA 20, SCL 21 | I2C address 0x60, 16-bit bearing in register 0x02 |
| LCD 20x4 | 37, 36, 35, 34, 33, 32 | RS, E, D4, D5, D6, D7 (4-bit mode) |
| Joystick | A9 (X), A8 (Y), 19 (button) | the button uses the internal pull-up, so it reads LOW when pressed |
| ESP8266 | RX0 (pin 0) | the ESP transmit line goes to the Mega's RX0; uploading over USB uses the same pin |

---

## 3. Software architecture

![Software architecture](docs/diagrams/02-software-architecture.png)

The Mega program is one Arduino sketch split into tabs (files). The Arduino IDE joins the tabs into one program, so all of them share the variables declared in `car_mega.ino`.

| Tab | Responsibility |
|---|---|
| `car_mega.ino` | Pin definitions, all settings and shared variables, `setup()` and `loop()` |
| `command.ino` | Reading lines from the serial port, deciding which command a line is, checking its value |
| `drive.ino` | Driving a distance with encoder feedback and straight-line control |
| `turn.ino` | Turning to a compass heading, and the stuck-turn error handling |
| `compass.ino` | Reading the compass, the calibration offset, direction names |
| `motor.ino` | Setting the direction and speed of the motors |
| `encoders.ino` | Counting the encoder pulses in interrupt routines |
| `joystick.ino` | Reading the stick and driving the wheels from it |
| `mode.ino` | The mode button (with debounce) and switching between the modes |
| `display.ino` | Everything that is drawn on the LCD |

Design rules used throughout:

* **No blocking waits in the control code.** Every function does a small step and returns, so `loop()` keeps checking the button, the serial port and the LCD while the car drives or turns. This is why a new command, or a press of the mode button, can stop the car at any moment. (The only waits are the short delays while the compass is being calibrated.)
* **One layer per job.** The behaviour tabs (`drive`, `turn`, `joystick`) call the service tabs (`motor`, `encoders`, `compass`); they never touch the pins directly.
* **Times come from `millis()`.** Every timed action stores the time it started and compares it with `millis()`.

---

## 4. Communication between the parts

### 4.1 The command protocol

The ESP sends one text line per command on its serial port (115200 baud, ending with a new line). The Mega reads it on its own serial port. Commands are not case sensitive.

| Command | Meaning | Allowed values |
|---|---|---|
| `Move:<cm>` | Drive that many centimetres, negative = backwards | -50 to 50, not 0 |
| `Turn:<deg>` | Turn by a relative amount from the current heading, positive = right | -180 to 180 |
| `find:North`, `find:East`, `find:South`, `find:West` | Turn once to that compass direction (0, 90, 180, 270 degrees) | none |
| `Speed:<pwm>` | Set the driving speed used by `Move` | 100 to 255 |
| `calibrate` | Make the direction the car faces now count as North | none |

A new valid command always stops what the car is doing and starts at once. In joystick mode all commands are ignored (a note is printed on Serial).

The Mega also prints status text on its serial port. It goes to the ESP, which ignores it.

### 4.2 What happens when a button is pressed

![Command sequence](docs/diagrams/04-command-sequence.png)

The same sequence applies to every control: the page asks the ESP for a URL, the ESP prints a command, and the Mega carries it out. The answer to the browser (`200 OK`) only says that the ESP has passed the command on, not that the car has finished.

---

## 5. Arduino Mega firmware

### 5.1 Start-up and the main loop

![Main loop](docs/diagrams/03-main-loop.png)

**`setup()`** runs once after a reset:

1. Starts the serial port at 115200 baud and the I2C bus for the compass.
2. Sets the four motor pins as outputs and switches the motors off.
3. Attaches the two encoder interrupt routines to pins 2 and 3 (falling edge).
4. Sets the joystick button pin as an input with the internal pull-up.
5. Starts the LCD (20 columns, 4 rows) and prints the command list on Serial.
6. Calibrates the compass and shows the offset on the LCD for 4 seconds. **The car must face North before a reset.**

**`loop()`** repeats forever and always does these three things first, in every mode:

1. `checkModeButton()` looks at the joystick button.
2. `checkSerialCommand()` reads and handles a command line if a whole one has arrived.
3. `updateLcd()` redraws the screen if 200 ms have passed.

Then it does the work of the current mode:

* **Joystick mode:** `runJoystickMode()` reads the stick and drives the wheels.
* **ESP mode:** if a command is being carried out, `runDrive()` (for `Move`) or `find_heading()` (for `Turn` and `find`) does one step.

### 5.2 The state variables

| Variable | Type | Values and meaning |
|---|---|---|
| `controlMode` | `ControlMode` | `MODE_ESP` or `MODE_JOYSTICK` |
| `runState` | `RunState` | `WAIT_COMMAND` (idle) or `EXECUTING` (a drive or turn is active) |
| `cmdType` | `CmdType` | `CMD_DIST` (Move), `CMD_DEGREE` (Turn), `CMD_FIND_HEADING` (find), `CMD_NONE` |
| `drivePhase` | `DrivePhase` | `DRIVE_RUN` (driving) or `DRIVE_SETTLE` (stopped, waiting for the car to coast to a halt) |
| `turnState` | `TurnState` | `TURNING`, `SETTLING`, `NUDGING`, `ALIGNED` |
| `headingOffsetTenths` | int | The calibration offset in tenths of a degree, added to every raw compass reading |
| `drivePwm` | int | The driving speed, set by `Speed:`; starts at 200 and returns to 200 after a reset |
| `targetPulses`, `targetHeading` | long, int | The goal of the current drive or turn |
| `activeCmd` | text | The latest accepted command, shown on LCD row 0 in ESP mode |

### 5.3 Function reference

All times are in milliseconds, all headings in degrees, and compass values inside the code are in tenths of a degree (0 to 3599) so that no decimals are needed.

#### car_mega.ino

| Function | What it does |
|---|---|
| `setup()` | Prepares the hardware once, see section 5.1. |
| `loop()` | The main loop, see section 5.1. It returns early in joystick mode, so the ESP command handling is skipped. |

#### command.ino: reading and handling commands

| Function | What it does and how it works |
|---|---|
| `checkSerialCommand()` | Called from `loop()`. If `readCommandLine()` reports a complete line, it calls `handleCommand()`. |
| `readCommandLine()` | Collects characters from the serial port without waiting. A line is complete when a new line (or carriage return) arrives, or when 200 ms pass without a new character, so a terminal set to "no line ending" also works. The buffer holds 23 characters; longer input is cut. Returns true when a line is ready in `cmdBuf`. |
| `hasPrefix(s, prefix)` | Tells whether the text starts with the prefix, ignoring upper and lower case. The prefix must be written in lowercase (it is compared with the lowercased text). Used to recognise `move:`, `turn:` and so on. |
| `parseNumber(s, value)` | Converts text to a whole number with `strtol`. Accepts a leading plus or minus sign and trailing spaces, and returns false for anything else (for example `12x`, an empty text or `abc`). |
| `handleCommand()` | Decides what the line in `cmdBuf` is. In joystick mode it only prints that the command was ignored. Otherwise it checks the prefixes in this order: `move:`, `turn:`, `find:north`, `find:east`, `find:south`, `find:west`, `speed:`, `calibrate`, and calls the matching handler. Anything else is rejected as an unknown command. |
| `handleDist(arg)` | Handles `Move:<cm>`. Rejects a value that is not a number, outside -50 to 50, or 0. Otherwise it stores the direction (`driveForwards`), the distance, and the target in pulses (`targetPulses` = cm x 10.4). For short drives it also scales the slow-down zone (half of the target, at most 150 pulses) and the early-stop margin (a quarter of the target, at most 8 pulses). Then it calls `acceptCommand()`. |
| `handleTurnRelative(arg)` | Handles `Turn:<deg>`. Rejects a value that is not a number or outside -180 to 180. Reads the compass right now (so the same command repeated always turns again from where the car is), adds the requested angle to the current heading and stores the result as `targetHeading` (wrapped into 0 to 359). Rejects the command if the compass does not answer. Then it calls `acceptCommand()`. |
| `handleFind(name, heading)` | Handles the four find commands. Stores the target heading (0, 90, 180 or 270), prepares the LCD text "Facing <name>" and calls `acceptCommand()`. The turn is a one-shot: the car does not keep correcting its heading afterwards. |
| `handleCalibrate()` | Handles `calibrate`. Stops the motors and cancels any drive or turn, calls `calibrateCompass()`, shows the offset on the LCD and prints the prompt. |
| `handleSpeed(arg)` | Handles `Speed:<pwm>`. Rejects a value that is not a number or outside 100 to 255 (this is the second check, after the one on the web page). Otherwise it stores it in `drivePwm`, which takes effect on the next drive. |
| `acceptCommand()` | Common to Move, Turn and find. Copies the line to `activeCmd` for the LCD, stops the motors, sets `runState` to `EXECUTING`, forces an LCD redraw and starts the drive (`startDrive()`) or the turn (`startTurn()`). Because it first stops the motors, a new command always replaces the old one. |
| `rejectCommand(reason)` | Used for every command that cannot be carried out. Prints the command and the reason on Serial and shows the reason on LCD row 0 for 2.5 seconds. |
| `printPrompt()` | Prints the list of commands on Serial. |

#### compass.ino: heading and calibration

| Function | What it does and how it works |
|---|---|
| `readBearing16bit()` | Reads the raw bearing from the CMPS14 over I2C: it writes the register number 0x02, asks for two bytes and joins them (high byte x 256 + low byte), giving 0 to 3599 for 0.0 to 359.9 degrees. Returns -1 if the compass does not answer or sends fewer than two bytes. |
| `readHeadingTenths()` | The heading the rest of the program uses: the raw bearing plus `headingOffsetTenths`, wrapped into 0 to 3599 with `% 3600`. Passes on -1 if the compass failed. |
| `calibrateCompass()` | Makes the direction the car faces now read 0 degrees. It reads the raw bearing (up to 5 tries, 100 ms apart, because the first reading after power-up can fail) and stores the offset `(3600 - raw) % 3600`. It prints the raw value and the offset on Serial and returns true; if every try fails it keeps the old offset, prints an error and returns false. |
| `directionName(degrees)` | Converts a heading into N, NE, E, SE, S, SW, W or NW. Each name covers a 45 degree sector centred on its direction, so the heading is shifted by 22.5 degrees and divided by 45: for example 350 degrees gives sector (350 + 22.5) / 45 = 8, which wraps to sector 0, North. |

**Example.** If the car faces the reference North and the raw bearing is 74.0 degrees (740), the offset is 3600 - 740 = 2860. Later, a raw bearing of 540 gives (540 + 2860) % 3600 = 3400, which is 340.0 degrees (20 degrees anticlockwise of North).

#### drive.ino: driving a distance

![Drive controller](docs/diagrams/07-drive-controller.png)

| Function | What it does and how it works |
|---|---|
| `startDrive()` | Resets the pulse counters and the timers, sets the phase to `DRIVE_RUN` and starts both wheels slowly at `START_PWM` (70). Prints the direction on Serial. |
| `runDrive()` | One step of the drive, called on every pass of `loop()` while a Move is active. See the steps below. |
| `finishDrive()` | Prints the result on Serial (command, direction, pulses per wheel, the difference between the wheels and the estimated distance), sets `runState` to `WAIT_COMMAND` and prints the prompt. |

`runDrive()` works in this order:

1. **Settling.** If the target has been reached (`DRIVE_SETTLE`), wait 300 ms for the car to coast to a halt, then call `finishDrive()`.
2. **Pace.** Do nothing until 20 ms have passed since the last step.
3. **Distance.** Read both pulse counts and take the average. If `average + stopEarlyPulses` has reached `targetPulses`, stop the motors and enter the settling phase. The small early-stop margin (at most 8 pulses) makes up for the distance the car coasts after the motors are switched off. For 50 cm the target is 520 pulses, so the motors stop at 512.
4. **Stall check (error handling).** If the average has not increased for more than 1 second, the car is stuck or an encoder has failed: stop, show "Stalled / no pulses" for 6 seconds and go idle.
5. **Base speed.** The speed is `drivePwm`. In the last part of the drive (the slow-down zone, at most 150 pulses, which is about 14 cm) it is limited to `min(130, drivePwm)` so the car stops smoothly. In the first 800 ms it ramps up from 70 to `drivePwm` so the car does not jerk or slip.
6. **Straight line.** `diff = left pulses - right pulses`. A positive value means the left wheel is ahead, so `correction = 1.5 x diff` (limited to plus or minus 50) is taken from the left wheel and added to the right wheel. This is a proportional controller on the total pulse difference, and it works in both driving directions.
7. **Output.** `drive(base - correction, base + correction)` sets the two PWM values.

**Example.** If `diff` is 4, the correction is 6: the left wheel gets `base - 6` and the right wheel gets `base + 6`.

#### turn.ino: turning to a heading

![Turn states](docs/diagrams/05-turn-states.png)

| Function | What it does and how it works |
|---|---|
| `normalizeHeading(deg)` | Wraps any whole number of degrees into 0 to 359: `((deg % 360) + 360) % 360`. For example -90 becomes 270 and 370 becomes 10. |
| `shortestAngle(target, current)` | Returns the signed angle from the current heading to the target along the shortest way, in the range -180 to +180. Positive means turn right (clockwise), negative means left. For example from 350 to 10 degrees the result is +20, not -340. |
| `startTurn()` | Starts a new turn: resets the error-handling counters, enters the `TURNING` state and prints the plan on Serial (current heading, target, direction, angle). |
| `find_heading(given_degree)` | One step of the heading controller, called on every pass of `loop()` while a turn is active; see the states below. |
| `enterState(s)` | Switches to a new turn state and records the time. When entering `TURNING` it also lets the direction be chosen again and restarts the stuck-turn timing. |
| `printFinalState(...)` | Prints the target, the reached heading and the error on Serial once, when the car is aligned. |
| `checkTurnStuck(current)` | The error handling for a stuck turn, see section 5.5. |

`find_heading()` runs every 30 ms. Each time it reads the heading (if the compass does not answer, it stops the motors and reports "Compass error!" once) and works out `error`, the shortest angle to the target. Then it acts according to the state:

* **TURNING.** If the error is within `COAST_ANGLE` (8 degrees), stop the motors and go to `SETTLING`, because the car keeps turning a little after the power is cut. Otherwise run the stuck check, choose the direction from the sign of the error (it is chosen once at the start and only re-evaluated when the error is below 170 degrees, so compass noise near 180 degrees cannot flip it), and spin on the spot. The speed ramps down from 200 to 120 as the error shrinks over the last 60 degrees, so the car arrives gently.
* **SETTLING.** Motors off. After 350 ms the car is standing still, so the reading is reliable. If the error is within 4 degrees (`HEADING_TOLERANCE`) the car is `ALIGNED`. If it is more than 25 degrees the car turns again (`TURNING`). Otherwise it goes to `NUDGING`.
* **NUDGING.** A short 50 ms push at 140 toward the target, then back to `SETTLING` to measure again. This fine-tunes the last few degrees.
* **ALIGNED.** Motors off. For a `find` command this is the end: the LCD shows "Facing <direction>" and the car goes idle. For a `Turn` command the car keeps watching its heading, and if it is moved by hand by more than 6 degrees it turns back.

#### motor.ino: driving the motors

| Function | What it does |
|---|---|
| `drive(pwmL, pwmR)` | Sets both direction pins from `driveForwards` (forward or backward) and gives each wheel its own PWM value. Used by `Move`, where the two wheels run at slightly different speeds to keep the car straight. |
| `spin(right, pwm)` | Turns the car on the spot: for clockwise the left wheel goes forward and the right wheel backward, for anticlockwise the opposite. Both wheels get the same PWM. `INVERT_TURN` can flip the direction if the car spins the wrong way. |
| `stopMotors()` | Sets both PWM outputs to 0. |
| `driveMotor(dirPin, pwmPin, speed)` | Drives one motor with a signed speed from -255 to 255: positive uses the forward direction, negative the reverse direction with the speed made positive. Used by the joystick, where each wheel gets its own speed. |

#### encoders.ino: counting wheel pulses

| Function | What it does and how it works |
|---|---|
| `readCounts(l, r)` | Copies both pulse counts. The counts are 32-bit values and the AVR processor reads them in several steps, so interrupts are switched off during the copy; otherwise a pulse arriving in the middle could give a wrong value. |
| `resetCounts()` | Sets both counts to zero, also with interrupts off. |
| `encoderLeftISR()`, `encoderRightISR()` | Interrupt routines called on every falling edge of an encoder signal. Each ignores pulses that come less than 500 microseconds after the previous one (contact noise), and otherwise adds one to its count. They are kept as short as possible. |

There is one signal per wheel, so the encoders count pulses but cannot tell the direction. The distance is `pulses / 10.4` centimetres (10.4 pulses per centimetre).

#### joystick.ino: driving with the stick

| Function | What it does and how it works |
|---|---|
| `joystickAxisToSpeed(raw)` | Converts a reading from 0 to 1023 into a signed speed from -255 to 255. The stick rests near 512. Readings within 10 of the centre (the dead zone) give 0, so a stick that does not rest exactly in the middle does not make the car creep. Outside the dead zone the speed grows in proportion to the distance from the centre, from 0 at the edge of the dead zone to 255 at the end of the travel. |
| `runJoystickMode()` | Reads the two axes. The up and down axis gives the throttle and the left and right axis gives the turn; each can be inverted with `JOY_INVERT_Y` and `JOY_INVERT_X` to match how the joystick is mounted. The wheel speeds are mixed like a tank: `left = throttle + turn` and `right = throttle - turn`, each limited to plus or minus 255, and sent with `driveMotor()`. Pushing straight up drives both wheels forward, pushing sideways spins the car, and a diagonal gives a curve. |

**Example.** A raw reading of 700 is 188 above the centre, so the speed is (188 - 10) x 255 / (512 - 10) = 90.

#### mode.ino: switching between ESP mode and joystick mode

![Mode switch](docs/diagrams/08-mode-switch.png)

| Function | What it does and how it works |
|---|---|
| `checkModeButton()` | Reads the joystick button with debounce. A real button "bounces", giving several quick on and off readings from one press, so a change only counts once the reading has stayed the same for 50 ms. The pin is HIGH when not pressed and LOW when pressed; one press (a change to LOW) calls `setControlMode()` with the other mode. |
| `setControlMode(newMode)` | Stops the motors and cancels any drive or turn, so the car never keeps moving across a switch, then stores the new mode and forces an LCD redraw. When entering joystick mode it resets the pulse counts, so the LCD shows the distance driven with the joystick. It prints the new mode on Serial. |

#### display.ino: the LCD

| Function | What it does and how it works |
|---|---|
| `lcdLine(row, text)` | Writes a text on one row, cut or padded with spaces to exactly 20 characters. Because every row is fully overwritten, the screen never needs to be cleared, so it does not flicker. |
| `showLcdMessage(text, ms)` | Stores a message and the time it should disappear. While it is active it replaces LCD row 0. Used for errors, rejected commands and the calibration result. |
| `showCalibrationMessage()` | Builds the text "Offset 286.0 deg" (or "Compass NOT set!" if the calibration failed) and shows it for 4 seconds. |
| `lcdWheelLine(row, label, pulses)` | Draws one wheel row, for example `L:518 49.8cm`. The distance is calculated with whole numbers (tenths of a centimetre), because the Arduino cannot format decimals with `snprintf`. |
| `updateLcd()` | Called on every pass of `loop()`, but redraws only every 200 ms. Row 0 is the active message, or `JOY X:.. Y:..` in joystick mode, or `ESP <latest command>` in ESP mode. Row 1 is the heading and direction. Rows 2 and 3 are the two wheels. See section 8. |

### 5.4 Settings

All settings are at the top of `car_mega.ino` so they can be tuned in one place.

| Setting | Value | Meaning |
|---|---|---|
| `PULSES_PER_CM` | 10.4 | Encoder pulses per centimetre of travel |
| `START_PWM`, `RAMP_TIME_MS` | 70, 800 | Start speed and the time over which the drive speed ramps up |
| `BASE_PWM` | 200 | The default driving speed |
| `SLOW_PWM` | 130 | The speed limit in the slow-down zone at the end of a drive |
| `MIN_SPEED_PWM`, `MAX_SPEED_PWM` | 100, 255 | The range accepted by `Speed:` |
| `SLOWDOWN_PULSES` | 150 | Largest slow-down zone (about 14 cm); smaller for short drives |
| `STOP_EARLY_PULSES` | 8 | Largest early-stop margin to allow for coasting |
| `KP`, `MAX_CORRECTION` | 1.5, 50 | Gain and limit of the straight-line correction |
| `DRIVE_CONTROL_INTERVAL` | 20 | Time between drive control steps |
| `STALL_TIMEOUT` | 1000 | Time without pulses that counts as a stall |
| `DRIVE_SETTLE_MS` | 300 | Time to wait after stopping before the result is printed |
| `MAX_DIST_CM` | 50 | Largest distance accepted by `Move:` |
| `HEADING_TOLERANCE` | 4 | A turn is finished when the error is this small (degrees) |
| `RESTART_TOLERANCE` | 6 | A `Turn` that is moved by hand turns again beyond this error |
| `COAST_ANGLE` | 8 | The motors are cut this many degrees before the target |
| `RAMP_ZONE` | 60 | The angle over which the turn speed ramps down |
| `FLIP_GUARD_ANGLE` | 170 | Above this error the turn direction is kept, to avoid flipping near 180 degrees |
| `MIN_TURN_PWM`, `MAX_TURN_PWM` | 120, 200 | Turn speed range |
| `SETTLE_MS`, `NUDGE_PWM`, `NUDGE_MS` | 350, 140, 50 | Settling time and the strength and length of a nudge |
| `BIG_ERROR` | 25 | After settling, an error above this starts a new turn instead of a nudge |
| `TURN_CONTROL_INTERVAL` | 30 | Time between turn control steps |
| `MAX_RELATIVE_TURN` | 180 | Largest angle accepted by `Turn:` |
| `STUCK_TIMEOUT_MS` | 1200 | No heading change for this long means the turn is stuck |
| `STUCK_MIN_CHANGE_DEG` | 3.0 | A heading change smaller than this counts as no progress |
| `STUCK_REVERSE_MS`, `STUCK_BOOST_PWM` | 1000, 255 | Length of the reverse attempt, and the full power of the harder attempt |
| `JOY_CENTER`, `JOY_DEADZONE`, `JOY_MAX_DEV` | 512, 10, 512 | Joystick centre, dead zone and travel |
| `JOY_INVERT_X`, `JOY_INVERT_Y` | true, true | Axis directions, to match how the joystick is mounted |
| `BUTTON_DEBOUNCE_MS` | 50 | Debounce time of the mode button |
| `LCD_INTERVAL` | 200 | Time between LCD redraws |
| `LCD_MESSAGE_MS`, `LCD_CALIBRATION_MS`, `LCD_ERROR_MS` | 2500, 4000, 6000 | How long a message, the calibration result and a final error stay on the LCD |
| `CMD_IDLE_MS` | 200 | Silence that ends a command line |
| `CALIBRATION_ATTEMPTS`, `CALIBRATION_RETRY_MS` | 5, 100 | Tries when reading the compass for calibration, and the wait between them |

### 5.5 Error handling

![Stuck turn](docs/diagrams/06-stuck-turn.png)

The chosen error-handling option is the one in the guidelines for a turn command given while the car is stuck: **try harder, try the other way, then stop trying**. Every line that belongs to the error handling is marked with the comment `ERROR handling`.

`checkTurnStuck(current)` is called on every control step while the car is turning:

1. It remembers the heading and the time at which the car last made progress (a heading change of at least 3 degrees).
2. If there has been no progress for 1.2 seconds, the car is stuck, and the attempt counter goes up:
   * **First time:** try harder. The turn speed is set to full power (255). LCD: "Turn stuck: harder".
   * **Second time:** try the other way. The car spins in the opposite direction for 1 second, which can free a wheel that is blocked on one side. LCD: "Turn stuck: reverse".
   * **Third time:** give up. The motors stop, the turn is cancelled and the car goes idle. LCD: "TURN STUCK - STOP" for 6 seconds.
3. A new turn command resets the counter, so each turn starts with a clean slate. A turn that is only blocked for a moment recovers after the first or second step.

Other errors that are handled:

| Error | How it is detected | What happens |
|---|---|---|
| Stalled drive | No new pulses for more than 1 second during a Move | Motors off, LCD "Stalled / no pulses", back to idle |
| Compass does not answer | `readBearing16bit()` returns -1 | During a turn: motors off, LCD "Compass error!". A Turn command is rejected ("Compass not ready"). The heading row shows "no compass". |
| Calibration fails | Five failed reads | The old offset is kept, LCD "Compass NOT set!" |
| Bad command value | Not a number, outside the range, or a zero distance | The command is rejected, the reason is shown on the LCD and printed on Serial |
| Unknown command | No known prefix | Rejected as "Unknown command" |
| Bad speed typed on the page | Not 3 digits in the range 100 to 255 | A warning appears next to the box and nothing is sent |

---

## 6. ESP8266 firmware

![ESP flow](docs/diagrams/10-esp-flow.png)

The ESP sketch is `esp_web/esp_web.ino`. It does three things: it connects to Wi-Fi, it serves the web page files stored in its flash memory, and it turns each button press into a text command for the Mega. It does not know anything about the car; the Mega decides what a command means.

The Wi-Fi name and password are in `secrets.h`, which is kept out of version control. `secrets.example.h` shows the format.

### 6.1 `setup()`

1. Starts the serial port at 115200 baud.
2. Mounts the SPIFFS file system. If this fails it prints an error and stops.
3. Sets the Wi-Fi mode to station (a normal client that joins an existing network), disconnects any old connection and calls `WiFi.begin(ssid, password)`.
4. Waits up to 40 times, 0.5 seconds each, for the connection, printing a dot each time. If it does not connect it prints the status code.
5. Prints the IP address. **This is the address to open in the browser.**
6. Registers the page files: `/` is `index.html`, plus `/style.css`, `/script.js` and `/favicon.ico`.
7. Registers one handler for each URL (the table below) and a handler for unknown URLs.
8. Starts the web server on port 80.

### 6.2 `loop()`

`server.handleClient()` checks whether a browser request has arrived and runs the matching handler. It is called continuously.

### 6.3 URLs and handlers

| URL | Handler | Prints on the serial port | Sent by |
|---|---|---|---|
| `/forwards10`, `/forwards50` | `handleMove(10)`, `handleMove(50)` | `Move:10`, `Move:50` | FORWARDS buttons |
| `/backwards10`, `/backwards50` | `handleMove(-10)`, `handleMove(-50)` | `Move:-10`, `Move:-50` | BACKWARDS buttons |
| `/compass?value=<deg>` | `handleCompass()` | `Turn:<deg>` | the slider |
| `/speed?value=<pwm>` | `handleSpeed()` | `Speed:<pwm>` | the speed box |
| `/findnorth`, `/findeast`, `/findsouth`, `/findwest` | `handleFind(direction)` | `find:North` and so on | the Find buttons |
| `/calibrate` | `handleCalibrate()` | `calibrate` | the Calibrate button |
| anything else | `handleNotFound()` | nothing | none |

### 6.4 Function reference

| Function | What it does |
|---|---|
| `setup()` | Described in section 6.1. |
| `loop()` | Calls `server.handleClient()`. |
| `handleNotFound()` | Replies "404: Not Found" for a URL that has no handler. |
| `handleMove(distance)` | Prints `Move:<distance>` (a negative distance drives backwards) and replies 200. The four distance URLs are small functions that call it with 10, 50, -10 or -50. |
| `handleCompass()` | Takes the `value` argument of the URL and prints `Turn:<value>`; replies 200. The value is checked later by the Mega. |
| `handleFind(direction)` | Prints `find:` followed by the direction text (North, East, South or West) and replies 200. One function serves all four Find URLs. |
| `handleSpeed()` | If the URL has a `value` argument, prints `Speed:<value>` and replies 200; otherwise replies 400 "Missing value". The ESP does not check the range; the page and the Mega do. |
| `handleCalibrate()` | Prints `calibrate` and replies 200. The Mega reads its own compass; no value is sent. |

---

## 7. The web page

The page is served from `esp_web/data/` and is made of three files. The `data/` folder is uploaded to the ESP with the ESP8266 Sketch Data Upload tool.

| File | Purpose |
|---|---|
| `index.html` | The structure: the four distance buttons, the speed box, the slider, the Find buttons and the Calibrate button. Each control calls a function in `script.js` through its `onclick` (or `onchange`) attribute. |
| `script.js` | The behaviour: it sends requests to the ESP with `fetch()`. |
| `style.css` | The look: green and grey buttons, round buttons, the slider, and the speed row with its red warning style. |

### 7.1 Functions in script.js

| Function | What it does |
|---|---|
| (start-up code) | When the page loads it sets the slider to 0 and shows "0°". |
| `updateCompass(pos)` | Shows the slider value next to the slider while it is being dragged. Nothing is sent yet. |
| `sendCompassValue(pos)` | Called when the slider is released: requests `/compass?value=<pos>`. |
| `forwards10()`, `forwards50()`, `backwards10()`, `backwards50()` | The four distance buttons; each calls `move()`. |
| `move(dir, dis)` | Builds the URL from the direction and the distance (for example `/forwards50`) and requests it. |
| `findNorth()`, `findEast()`, `findSouth()`, `findWest()` | Request `/findnorth`, `/findeast`, `/findsouth` and `/findwest`. |
| `calibrateCompass()` | Asks "Is the car stopped and facing the reference North?"; only if the user confirms, it requests `/calibrate`. The confirmation prevents an accidental press from changing the North of the car. |
| `setSpeed()` | Validates the speed box and, only if the value is valid, requests `/speed?value=<n>`. See below. |

### 7.2 Checking the speed

`setSpeed()` runs when the **Set** button is pressed or the Enter key is pressed in the box:

1. It reads the text and removes spaces at the ends.
2. It accepts the text only if it consists of digits (a regular expression `^[0-9]+$`) **and** the number is between 100 and 255. Text such as `abc`, `12x`, `1.5`, `-5`, `50`, `300` and an empty box are all invalid.
3. If the value is invalid, the box gets a red outline, a warning such as "⚠ 100-255" appears next to it, and **nothing is sent**.
4. If the value is valid, the warning is cleared and the speed is sent to the ESP.

The limits (100 and 255) are written in `script.js` and in `car_mega.ino` and must be changed together.

---

## 8. The LCD

![LCD layout](docs/diagrams/09-lcd-layout.png)

| Row | Content |
|---|---|
| 0 | ESP mode: `ESP ` and the latest command (for example `ESP Move:50`). Joystick mode: `JOY X:512 Y:491`. A message replaces this row for a few seconds. |
| 1 | The compass heading with the calibration offset applied, and its direction: `H:359.9° N` |
| 2 | Left wheel: pulse count and distance, for example `L:518 49.8cm` |
| 3 | Right wheel, for example `R:518 49.8cm` |

The wheel rows count pulses since the last drive started (ESP mode) or since joystick mode was entered. The encoders have no direction signal, so the distance also grows when the car drives backwards.

Messages shown on row 0: `Offset 286.0 deg` (4 s after a calibration), `Turn stuck: harder`, `Turn stuck: reverse`, `TURN STUCK - STOP` (6 s), `Stalled / no pulses`, `Compass error!`, `Facing North` (and the other directions) when a find turn is finished, and the reason for a rejected command (2.5 s).

---

## 9. Building and using the car

### 9.1 Building

1. Open `car_mega/car_mega.ino` in the Arduino IDE, select the board **Arduino Mega or Mega 2560** and upload. Selecting the wrong board gives errors such as "A9 was not declared".
2. In `esp_web/`, copy `secrets.example.h` to `secrets.h` and enter the Wi-Fi name and password.
3. Open `esp_web/esp_web.ino`, select the ESP8266 board and upload the sketch.
4. Upload the web files with the ESP8266 Sketch Data Upload tool, which uploads the `data/` folder.

While uploading to the Mega, disconnect the wire from the ESP to the Mega's RX0 pin and reconnect it afterwards, because USB uses the same pin.

### 9.2 Using

1. Place the car so that its front (the RJ45 port end) points toward the direction you want to call North. Reset the Mega; it calibrates and shows the offset on the LCD.
2. Open the IP address that the ESP printed on its serial monitor in a browser.
3. Use the buttons, the slider and the speed box. Press **Calibrate North** after moving the car to a new place, with the car facing the North of that place.
4. Press the joystick button to drive with the stick. Press it again to return to the web page.

---

## 10. Test results

Measured at the lab during development. Each step was tested on the car before it was added to the final code.

| Test | Result |
|---|---|
| Compass offset | After a reset facing the reference North the heading read 0.0 degrees; East, South and West read 90, 180 and 270 by hand |
| Distance accuracy | 10 cm and 50 cm, forwards and backwards, were within 0.2 cm of the target measured with a tape measure, with no visible sideways drift |
| Turn accuracy | Relative turns of +-45, +-90 and +-135 degrees ended within 3.6 degrees of the target |
| Find buttons | North, East, South and West ended within 3.3 degrees; the shortest way is used |
| Speed box | Invalid values (50, 300, abc, empty) show the warning and send nothing; speeds 100, 150 and 255 keep the distances accurate |
| Mode switching | One press switches once; web commands are ignored in joystick mode; a press during a drive stops the car |
| Joystick | Direction and speed follow the stick; the car stays still at rest; diagonals curve |
| LCD | All rows show the right values in both modes; the latest ESP command and the joystick values appear in their own modes |
| Stuck turn | Holding the wheels gave the three stages in order and then the stop with the error on the LCD; releasing the car after two seconds let it finish the turn |

---

## 11. Limits and notes

* The encoders have one signal per wheel, so the pulse count and the distance on the LCD always grow, also when driving backwards.
* The calibration offset and the speed set with `Speed:` are kept only in RAM, so a reset returns the speed to 200 and calibrates the compass again.
* The compass measures the local magnetic field. Metal, motors and wiring change its error, so calibrate in the place where the car is used.
* A turn that is only slightly stuck recovers; a car that is held completely still goes through all three stages and then gives up.
* The joystick rests slightly off centre (between about 491 and 507 on the Y axis); the dead zone of 10 absorbs this. A joystick that is not plugged in would give floating readings and could move the car in joystick mode.
* The page checks the speed before sending, and the Mega checks every command again, so a wrong value cannot get through from another source.

---

## 12. Folder structure

```text
./                         repository root
  README.md                this document
  datasheets/              the CMPS14 compass datasheet
  docs/
    diagrams/              the diagrams as .png images and editable .svg files
    diagrams-mermaid.md    the same diagrams as Mermaid text
  media/
    images/                photos of the car and the control board
    videos/                short demonstration videos
  car_mega/                Arduino Mega sketch
    car_mega.ino           settings, setup(), loop()
    command.ino            serial commands
    compass.ino            compass and calibration
    display.ino            LCD
    drive.ino              driving a distance
    encoders.ino           pulse counting
    joystick.ino           joystick driving
    mode.ino               mode switching
    motor.ino              motor control
    turn.ino               turning and the stuck-turn handling
  esp_web/                 ESP8266 sketch
    esp_web.ino            Wi-Fi, web server, URL handlers
    secrets.example.h      format of the Wi-Fi settings (secrets.h is not shared)
    data/                  files uploaded to the ESP
      index.html           the page
      script.js            the page's functions
      style.css            the page's style
```

---

## 13. Photos and videos

### The car

The car is built from LEGO. The two motors drive the wheels, the CMPS14 compass sits on top, and the green adapter board connects the compass and the LCD to the cable that goes to the control board.

| | |
|---|---|
| ![The car from one end](media/images/car-end-view-1.jpg) | ![The car from the side](media/images/car-side-view-1.jpg) |
| The car seen from one end | The car from the side |

![The car from above, with the compass and adapter board](media/images/car-top-view.jpg)

The car from above: the CMPS14 compass (blue) and the adapter board with the compass, lidar and LCD connections (green).

More shots: [car-end-view-2.jpg](media/images/car-end-view-2.jpg), [car-side-view-2.jpg](media/images/car-side-view-2.jpg).

### The control board

The Arduino Mega, the ESP8266, the 20x4 LCD and the joystick are on one wooden board.

| | | |
|---|---|---|
| ![LCD in ESP mode](media/images/board-esp-mode.jpg) | ![LCD in joystick mode](media/images/board-joystick-idle.jpg) | ![LCD after driving with the joystick](media/images/board-joystick-after-drive.jpg) |
| ESP mode, car at rest | Joystick mode, stick centred | Joystick mode after driving: heading 23.2 degrees NE, 31.1 cm and 51.2 cm |

### Videos

The videos are compressed copies of the lab recordings. They have no sound; a caption at the bottom of the picture describes what is shown. GitHub does not play them inside this page; open a link to watch or download the file.

| Video | Length | What it shows |
|---|---|---|
| [demo-joystick-driving.mp4](media/videos/demo-joystick-driving.mp4) | 14 s | Driving the car with the joystick |
| [demo-full-walkthrough.mp4](media/videos/demo-full-walkthrough.mp4) | 1 min 51 s | Walkthrough: reset and compass calibration to North, switching modes with the joystick button, driving with the joystick, then the web page with the Find North and Find East buttons, the slider at 0 degrees and the 10 cm drives |
| [demo-stuck-turn-car-held.mp4](media/videos/demo-stuck-turn-car-held.mp4) | 28 s | The stuck-turn test: the car is held while it tries to turn |
| [demo-stuck-turn-lcd-and-web.mp4](media/videos/demo-stuck-turn-lcd-and-web.mp4) | 23 s | The web page with the compass slider, and the LCD showing `Turn stuck: harder` and then `ESP Turn:130` |
