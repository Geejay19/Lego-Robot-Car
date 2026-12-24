/*
############################################################
>>                Car Controller (Arduino Mega)
>>    
>>
>>  The car runs in one of two modes. The joystick button switches between them:
>>    ¤ ESP mode      - the web page sends commands through the ESP over the serial line
>>    ¤ Joystick mode - the joystick drives the car and web commands are ignored
>>
>>  Commands in ESP mode (115200 baud, line ending = Newline, not case sensitive):
>>    ¤ Move:<cm>      drive -50 ... 50 cm, a negative value drives backwards
>>    ¤ Turn:<deg>     turn by a RELATIVE amount from the CURRENT heading,
>>                   -180 ... 180, positive = right, negative = left
>>    ¤ find:<dir>     turn once to North, East, South or West (compass 0, 90, 180, 270)
>>    ¤ Speed:<pwm>    driving speed for Move commands, 100 ... 255
>>    ¤ calibrate      make the direction the car faces now count as North
>>  The car always turns the SHORTEST way. A new valid command stops the current one.
>>  The compass is calibrated at every start: face the car to North before a reset.
>>  Also added calibrate button to web interface which enable to calibrate the compass withour resetting
>>
>>  LCD (20x4), the same layout in both modes:
>>    row 0     the mode and the latest ESP command, or the joystick values
>>              (a message replaces it for a few seconds, for example during an error)
>>    row 1     compass heading and direction
>>    rows 2-3  left and right wheel: pulse count and distance in cm
>>  
>>  CODE QUALITY
>>  ¤ code quality was improved by spliting each functions to tabs according to their 
>>  Tabs: car_mega (settings, setup, loop), command, compass, display, drive,
>>        encoders, joystick, mode, motor, turn
>>  Lines marked "ERROR handling" belong to the error handling (stuck turn, stalled
>>  drive, compass failure, rejected commands).
############################################################
*/

#include <Wire.h>
#include <LiquidCrystal.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <math.h>

// ---- Motor pins ----
#define Motor_forward    1
#define Motor_return     0
#define Motor_R_dir_pin  7
#define Motor_L_dir_pin  8
#define Motor_R_pwm_pin  9
#define Motor_L_pwm_pin  10

// ---- Compass (CMPS14, I2C: SDA = 20, SCL = 21) ----
#define CMPS14_ADDRESS     0x60      // datasheet 0xC0 >> 1
#define BEARING_16BIT_REG  0x02      // high byte 0x02, low byte 0x03
int headingOffsetTenths = 0;         // added to every raw reading so the reference North reads 0
const byte CALIBRATION_ATTEMPTS = 5;          // how many times to try to read the compass when calibrating
const unsigned long CALIBRATION_RETRY_MS = 100;   // the wait between those tries
bool compassCalibrated = false;      // result of the last calibration

// ---- Control mode (the joystick button switches between ESP and joystick) ----
#define JOY_SW_PIN 19                         // joystick button, wired to ground when pressed (INPUT_PULLUP)
const unsigned long BUTTON_DEBOUNCE_MS = 50;  // a press must stay stable this long to count
enum ControlMode { MODE_ESP, MODE_JOYSTICK };
ControlMode controlMode = MODE_ESP;           // the car starts in ESP mode

// ---- Joystick driving (analog X on A9, analog Y on A8) ----
#define JOY_X_PIN A9                          // left / right
#define JOY_Y_PIN A8                          // up / down
const int  JOY_CENTER   = 512;                // resting reading (0-1023)
const int  JOY_DEADZONE = 10;                 // readings this close to the centre count as 0 (raise it if the car creeps)
const int  JOY_MAX_DEV  = 512;                // largest possible distance from the centre
const int  MAX_JOY_PWM  = 255;                // full motor power
const int  MIN_JOY_PWM  = 0;                  // the speed starts from this value outside the dead zone (60 made the car creep at rest)
const bool JOY_INVERT_X = true;               // true because of how the joystick is mounted: pushing right must turn the car right
const bool JOY_INVERT_Y = true;               // true because of how the joystick is mounted: pushing up must drive the car forward
int joyX = JOY_CENTER;                        // latest raw readings, shown on the LCD
int joyY = JOY_CENTER;

    

// ---- Encoders ----
#define ENCA_PIN 2                   // left
#define ENCB_PIN 3                   // right
volatile unsigned long pulseCountL = 0;
volatile unsigned long pulseCountR = 0;
volatile unsigned long lastPulseTimeL = 0;
volatile unsigned long lastPulseTimeR = 0;
const unsigned long pulseDebounceMicros = 500;

LiquidCrystal lcd(37, 36, 35, 34, 33, 32);

// ---- Drive tuning (Move command) ----
const float PULSES_PER_CM = 10.4;
const int   START_PWM = 70;
const unsigned long RAMP_TIME_MS = 800;
const int   BASE_PWM = 200;
const int   SLOW_PWM = 130;
const int   MIN_SPEED_PWM = 100;              // lowest speed the Speed: command accepts (confirm at the lab)
const int   MAX_SPEED_PWM = 255;              // highest speed: full motor power
int         drivePwm = BASE_PWM;              // current driving speed, changed by the Speed: command
const long  SLOWDOWN_PULSES = 150;            // maximum slow-down zone (~15 cm)
const long  STOP_EARLY_PULSES = 8;            // maximum early stop (coasting)
const float KP = 1.5;
const int   MAX_CORRECTION = 50;
const unsigned long DRIVE_CONTROL_INTERVAL = 20;
const unsigned long STALL_TIMEOUT = 1000;
const unsigned long DRIVE_SETTLE_MS = 300;    // wait for coasting to finish before the report
const int   MAX_DIST_CM = 50;                 // accepted range: -50 ... +50

// ---- Turn tuning (Turn command) ----
const int   HEADING_TOLERANCE = 4;            // aligned if within +/- this (86-94 for 90)
const int   RESTART_TOLERANCE = 6;            // once aligned, turn again only beyond this
const float COAST_ANGLE = 8.0;                // cut the motors this many degrees BEFORE the target
const float RAMP_ZONE = 60.0;                 // degrees over which the speed ramps max -> min
const float FLIP_GUARD_ANGLE = 170.0;         // near the opposite heading, keep the chosen direction
const int   MIN_TURN_PWM = 120;
const int   MAX_TURN_PWM = 200;
const unsigned long SETTLE_MS = 350;
const int   NUDGE_PWM = 140;
const unsigned long NUDGE_MS = 50;
const float BIG_ERROR = 25.0;
const bool  INVERT_TURN = false;              // set true if the car spins the wrong way
const unsigned long TURN_CONTROL_INTERVAL = 30;
const long  MAX_RELATIVE_TURN = 180;          // sanity cap on a single Turn:<value> request

// ---- Stuck-turn error handling ----
const unsigned long STUCK_TIMEOUT_MS = 1200;  // ERROR handling: no heading change for this long = the car is stuck
const float STUCK_MIN_CHANGE_DEG = 3.0;       // ERROR handling: a heading change below this counts as no progress
const unsigned long STUCK_REVERSE_MS = 1000;  // ERROR handling: how long to spin the other way on the second try
const int   STUCK_BOOST_PWM = 255;            // ERROR handling: full power for the "try harder" attempt

// ---- LCD ----
const unsigned long LCD_INTERVAL = 200;       // the screen is redrawn this often
const unsigned long LCD_MESSAGE_MS = 2500;    // how long a message replaces row 0
const unsigned long LCD_CALIBRATION_MS = 4000;// the calibration result is shown a little longer
const unsigned long LCD_ERROR_MS = 6000;      // ERROR handling: a final error stays on the LCD this long
char lcdMessage[21] = "";                     // the message currently shown on row 0
unsigned long lcdMessageUntil = 0;            // when that message disappears

// ---- Serial command ----
const byte CMD_BUF_SIZE = 24;
char cmdBuf[CMD_BUF_SIZE];                    // command being received
char activeCmd[CMD_BUF_SIZE];                 // last valid command (shown on the LCD)
byte cmdLen = 0;
unsigned long lastRxTime = 0;
const unsigned long CMD_IDLE_MS = 200;        // silence that marks the end of a command

// ---- Overall program state ----
enum RunState { WAIT_COMMAND, EXECUTING };
RunState runState = WAIT_COMMAND;

enum CmdType { CMD_NONE, CMD_DIST, CMD_DEGREE, CMD_FIND_HEADING };
CmdType cmdType = CMD_NONE;
char findStatus[21] = ""; // LCD text when a find command finishes, e.g. "Facing East"

unsigned long lastControlTime = 0;
unsigned long lastLcdTime = 0;

// ---- Drive state ----
enum DrivePhase { DRIVE_RUN, DRIVE_SETTLE };
DrivePhase drivePhase = DRIVE_RUN;
int   distValue = 0;                          // value read from "Move:<value>" (signed)
bool  driveForwards = true;
float targetCm = 0;
long  targetPulses = 0;
long  slowdownPulses = SLOWDOWN_PULSES;       // per-run values (scaled for short runs)
long  stopEarlyPulses = STOP_EARLY_PULSES;
unsigned long runStartTime = 0;
unsigned long lastProgressTime = 0;
unsigned long lastAvgPulses = 0;
unsigned long driveSettleStart = 0;

// ---- Turn state ----
enum TurnState { TURNING, SETTLING, NUDGING, ALIGNED };
TurnState turnState = TURNING;
int  targetHeading = 0;                       // ABSOLUTE heading computed from "Turn:<value>"
unsigned long stateStart = 0;
bool nudgeRight = true;
bool turnRight = true;                        // direction of the current turn
bool directionLocked = false;
bool compassErrorReported = false;
byte stuckAttempts = 0;                       // ERROR handling: 0 = normal, 1 = tried harder, 2 = tried the other way
bool turnBoost = false;                       // ERROR handling: true = spin at full power
unsigned long reverseUntil = 0;               // ERROR handling: spin the other way until this time
bool progressReset = true;                    // ERROR handling: start measuring progress again
float turnProgressHeading = 0;                // ERROR handling: the heading when progress was last seen
unsigned long turnProgressTime = 0;           // ERROR handling: the time when progress was last seen


// ============================================================
// setup / loop
// ============================================================
void setup() {
  Serial.begin(115200);
  
  Wire.begin();

  pinMode(Motor_L_dir_pin, OUTPUT);
  pinMode(Motor_R_dir_pin, OUTPUT);
  pinMode(Motor_L_pwm_pin, OUTPUT);
  pinMode(Motor_R_pwm_pin, OUTPUT);
  stopMotors();

  pinMode(ENCA_PIN, INPUT);
  pinMode(ENCB_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(ENCA_PIN), encoderLeftISR, FALLING);
  attachInterrupt(digitalPinToInterrupt(ENCB_PIN), encoderRightISR, FALLING);

  pinMode(JOY_SW_PIN, INPUT_PULLUP);          // reads HIGH when not pressed, LOW when pressed

  lcd.begin(20, 4);
  printPrompt();

  compassCalibrated = calibrateCompass(); // face the reference North before every reset!
  showCalibrationMessage();               // show the offset on the LCD for a few seconds
}

void loop() {
  checkModeButton();                          // the joystick button switches ESP / joystick mode
  checkSerialCommand();                       // a new command can arrive in any state
  updateLcd();                                // one screen layout for both modes

  if (controlMode == MODE_JOYSTICK) {
    runJoystickMode();                        // drive the car from the joystick
    return;                                   // skip the ESP command handling below
  }

  switch (runState) {

    case WAIT_COMMAND:
      break;                                  // nothing to do until a valid command arrives

    case EXECUTING:
      if (cmdType == CMD_DIST) runDrive();
      else                     find_heading(targetHeading);
      break;
  }
}
