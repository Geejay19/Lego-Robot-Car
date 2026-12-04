# Diagram sources (Mermaid)

The README shows the diagrams as images (`docs/diagrams/*.png`, with editable `*.svg` files next to them).
This file has the same diagrams as [Mermaid](https://mermaid.js.org) text, which is easy to edit and which
GitHub, GitLab, VS Code (Markdown preview with a Mermaid extension) and many other tools draw directly.
You can also paste any block into <https://mermaid.live> or import it into draw.io (Arrange, Insert, Advanced, Mermaid).

## System block diagram

```mermaid
flowchart LR
  B["Phone or PC browser<br/>index.html, script.js, style.css"] -->|"HTTP over Wi-Fi"| E["ESP8266 (esp_web.ino)<br/>web server, SPIFFS, URL handlers"]
  E -.->|"200 OK"| B
  E -->|"UART 115200 baud<br/>text commands"| M["Arduino Mega 2560 (car_mega)<br/>command, drive, turn, compass,<br/>joystick, mode, LCD, motor, encoders"]
  M -->|"PWM + DIR<br/>pins 9, 10, 7, 8"| MOT["Motor driver + 2 DC motors"]
  ENC["Wheel encoders<br/>pins 2 and 3"] -->|"pulses"| M
  M <-->|"I2C, SDA 20, SCL 21"| CMP["CMPS14 compass"]
  M -->|"pins 32 to 37"| LCD["LCD 20x4"]
  JOY["Joystick<br/>X = A9, Y = A8, button = 19"] -->|"analog + button"| M
```

## Main program: setup() and loop()

```mermaid
flowchart TD
  A([Power on or reset]) --> S["setup(): Serial, I2C, motors off, encoder interrupts,<br/>joystick pull-up, LCD, calibrateCompass()"]
  S --> L1["checkModeButton()"]
  L1 --> L2["checkSerialCommand()"]
  L2 --> L3["updateLcd()"]
  L3 --> D1{"Joystick mode?"}
  D1 -->|yes| J["runJoystickMode()"]
  J --> L1
  D1 -->|no| D2{"A command is being carried out?"}
  D2 -->|no| L1
  D2 -->|yes| D3{"Move command?"}
  D3 -->|yes| R["runDrive()"]
  R --> L1
  D3 -->|no| T["find_heading()"]
  T --> L1
```

## What happens when you press FORWARDS 50cm

```mermaid
sequenceDiagram
  participant B as Browser
  participant E as ESP8266
  participant M as Mega
  participant H as Motors, encoders, LCD
  B->>E: GET /forwards50
  E->>M: serial line Move:50
  E-->>B: 200 OK
  M->>M: handleDist() sets targetPulses = 50 x 10.4 = 520
  M->>H: startDrive(), then runDrive() every 20 ms (PWM + DIR)
  H-->>M: encoder pulses (counted by interrupts)
  M->>H: motors off when the average reaches 512 pulses
  M->>H: updateLcd() every 200 ms
```

## Turn controller states

```mermaid
stateDiagram-v2
  [*] --> TURNING: startTurn()
  TURNING --> SETTLING: error within 8 deg, motors off
  SETTLING --> ALIGNED: after 350 ms, error within 4 deg
  SETTLING --> NUDGING: after 350 ms, error 4 to 25 deg
  NUDGING --> SETTLING: after 50 ms
  SETTLING --> TURNING: after 350 ms, error more than 25 deg
  ALIGNED --> TURNING: Turn command only, error more than 6 deg
  ALIGNED --> [*]: find command is one shot, back to idle
```

## Stuck-turn error handling

```mermaid
flowchart TD
  A["find_heading(): state TURNING"] --> B["checkTurnStuck(current)"]
  B --> C{"Heading changed by 3 deg or more<br/>since the last check?"}
  C -->|yes| N1["Not stuck: remember heading and time"]
  C -->|no| D{"Less than 1.2 s since progress<br/>was last seen?"}
  D -->|yes| N2["Not stuck yet: keep turning"]
  D -->|no| E["stuckAttempts++"]
  E --> F{"stuckAttempts"}
  F -->|1| G["Try harder: full power 255<br/>LCD: Turn stuck: harder"]
  F -->|2| H["Try the other way: spin opposite for 1 s<br/>LCD: Turn stuck: reverse"]
  F -->|3| I["Give up: motors off, turn cancelled<br/>LCD: TURN STUCK - STOP"]
```

## Drive controller (one step of runDrive())

```mermaid
flowchart TD
  A(["runDrive(): one step per loop() pass"]) --> B{"Settling after the target was reached?"}
  B -->|yes| B1["wait 300 ms, then finishDrive() and go idle"]
  B -->|no| C{"20 ms since the last control step?"}
  C -->|no| C1["return, try again on the next loop()"]
  C -->|yes| D["readCounts(l, r); avg = (l + r) / 2"]
  D --> E{"avg + 8 reaches the target pulses?"}
  E -->|yes| E1["stopMotors(); phase = SETTLE"]
  E -->|no| F{"No new pulses for more than 1 s?"}
  F -->|yes| F1["ERROR: stalled, motors off, back to idle"]
  F -->|no| G["Base speed: drivePwm, slow down near the end,<br/>ramp up from 70 in the first 800 ms"]
  G --> H["Keep straight: correction = 1.5 x (l - r), limited to 50"]
  H --> I["drive(base - correction, base + correction)"]
```

## Switching between ESP mode and joystick mode

```mermaid
stateDiagram-v2
  [*] --> ESP_mode: reset
  ESP_mode --> Joystick_mode: joystick button pressed
  Joystick_mode --> ESP_mode: joystick button pressed
  note right of ESP_mode: web page controls the car, LCD row 0 shows ESP and the latest command
  note right of Joystick_mode: web commands are ignored, LCD row 0 shows JOY X and Y
```

## ESP8266 request handling

```mermaid
flowchart TD
  A["loop(): server.handleClient()"] --> B(["A browser request arrives"])
  B --> C{"URL is a page file?"}
  C -->|yes| C1["send the file from SPIFFS"]
  C -->|no| D{"URL is a known route?"}
  D -->|no| D1["404 Not Found"]
  D -->|yes| E["run the handler: handleMove, handleCompass,<br/>handleFind, handleSpeed or handleCalibrate"]
  E --> F["Serial.println(command) to the Mega"]
  F --> G["server.send(200)"]
  G --> A
```
