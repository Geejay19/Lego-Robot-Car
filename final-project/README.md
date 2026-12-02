# Embedded Project 1: remote controlled car

An Arduino Mega drives the car. An ESP8266 serves a web page and passes the commands to the Mega over the serial line. The car can also be driven with a joystick.

## Folders

| Folder | Board | Contents |
|---|---|---|
| `car_mega/` | Arduino Mega | The car controller, one sketch split into tabs |
| `esp_web/` | ESP8266 | The web server, and the web page in `data/` |

### Mega tabs (`car_mega/`)

| Tab | Purpose |
|---|---|
| `car_mega.ino` | Settings, shared variables, `setup()` and `loop()` |
| `command.ino` | Reads and checks the commands |
| `drive.ino` | Driving a set distance with encoder feedback |
| `turn.ino` | Turning to a compass heading, and the stuck-turn error handling |
| `compass.ino` | Compass reading, start-up calibration and direction names |
| `motor.ino` | Direct motor control |
| `encoders.ino` | Pulse counting |
| `joystick.ino` | Driving with the joystick |
| `mode.ino` | Switching between ESP mode and joystick mode with the joystick button |
| `display.ino` | The LCD layout |

## Using the car

1. Put the car on the floor and point its front (the RJ45 port end) at the direction you want to call North.
2. Reset the Mega. It calibrates the compass at start-up, so that direction reads 0 degrees.
3. Open the web page at the ESP's IP address (shown on the ESP's serial monitor at 115200 baud).

### Web page

| Control | Action |
|---|---|
| FORWARDS / BACKWARDS 10 cm and 50 cm | Drive that distance |
| Speed box and Set | Driving speed for the distance buttons, 100 to 255 (checked before it is sent) |
| Slider | Turn by -180 to 180 degrees from the current heading |
| Find North, East, South, West | Turn once to that compass direction |
| Calibrate North | Make the direction the car faces now count as North |

### Joystick

The joystick button switches between ESP mode and joystick mode. The car stops at every switch. In joystick mode the stick drives the car (the further it is pushed, the faster) and web commands are ignored.

### Commands on the serial line

Not case sensitive, 115200 baud, ending with a new line.

| Command | Meaning |
|---|---|
| `Move:<cm>` | Drive -50 to 50 cm, negative is backwards |
| `Turn:<deg>` | Relative turn, -180 to 180, positive is right |
| `find:North` / `East` / `South` / `West` | Turn once to that direction |
| `Speed:<pwm>` | Driving speed, 100 to 255 |
| `calibrate` | Calibrate the compass here and now |

### LCD

The same four rows in both modes:

```text
ESP Move:50          mode and the latest ESP command (joystick mode: JOY X:512 Y:512)
H:359.9° N           compass heading and direction
L:518 49.8cm         left wheel: pulses and distance
R:518 49.8cm         right wheel: pulses and distance
```

Messages, such as errors and the calibration offset, replace the first row for a few seconds.

## Error handling

If a turn is requested but the car is stuck (the heading does not change for 1.2 seconds), the car tries again at full power, then spins the other way for a moment, and finally stops and shows `TURN STUCK - STOP` on the LCD. The lines belonging to the error handling are marked with the comment `ERROR handling`.

## Building

1. Open `car_mega/car_mega.ino` in the Arduino IDE, select the Arduino Mega board and upload.
2. In `esp_web/`, copy `secrets.example.h` to `secrets.h` and enter your Wi-Fi name and password.
3. Open `esp_web/esp_web.ino`, select the ESP8266 board and upload the sketch.
4. Upload the web files with the ESP8266 Sketch Data Upload tool, which uploads the `data/` folder.

While uploading to the Mega, disconnect the wire from the ESP to the Mega's RX0 pin, because USB uses the same pin.
