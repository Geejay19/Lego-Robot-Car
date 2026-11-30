/*
############################################################
>>  UART Exercise: drive and turn, starts immediately
>>
>>  Commands (Serial Monitor, 9600 baud, line ending = Newline):
>>    Move:<value>   value -20 ... 20 (cm), negative = backwards
>>    Turn:<value>   value can be negative or positive, a RELATIVE
>>                   turn amount in degrees from the CURRENT heading.
>>                   Positive = turn right, negative = turn left.
>>    find:North     turns the car to face North ONCE. Unlike Turn:,
>>                   it does not keep re-correcting afterwards.
>>
>>  The car starts moving as soon as a valid command is received.
>>  The car always turns the SHORTEST way to the wanted heading.
>>
>>  A new valid command can be sent at any time. It stops whatever
>>  the car is doing and starts the new command immediately.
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
const long  SLOWDOWN_PULSES = 150;            // maximum slow-down zone (~15 cm)
const long  STOP_EARLY_PULSES = 8;            // maximum early stop (coasting)
const float KP = 1.5;
const int   MAX_CORRECTION = 50;
const unsigned long DRIVE_CONTROL_INTERVAL = 20;
const unsigned long STALL_TIMEOUT = 1000;
const unsigned long DRIVE_SETTLE_MS = 300;    // wait for coasting to finish before the report
const int   MAX_DIST_CM = 20;                 // accepted range: -20 ... +20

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
const long  MAX_RELATIVE_TURN = 360;          // sanity cap on a single Turn:<value> request

const unsigned long LCD_INTERVAL = 200;

// ---- Serial command ----
const byte CMD_BUF_SIZE = 24;
char cmdBuf[CMD_BUF_SIZE];                    // command being received
char activeCmd[CMD_BUF_SIZE];                 // last valid command (shown on the LCD)
byte cmdLen = 0;
unsigned long lastRxTime = 0;
const unsigned long CMD_IDLE_MS = 200;        // silence that marks the end of a command

const char* rejectMsg = "";
unsigned long rejectUntil = 0;
const unsigned long REJECT_SHOW_MS = 2000;

// ---- Overall program state ----
enum RunState { WAIT_COMMAND, EXECUTING };
RunState runState = WAIT_COMMAND;

enum CmdType { CMD_NONE, CMD_DIST, CMD_DEGREE, CMD_FIND_NORTH };
CmdType cmdType = CMD_NONE;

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

  lcd.begin(20, 4);
  showPrompt("");
  printPrompt();
}

void loop() {
  checkSerialCommand();                       // a new command can arrive in any state

  switch (runState) {

    case WAIT_COMMAND:
      break;                                  // nothing to do until a valid command arrives

    case EXECUTING:
      if (cmdType == CMD_DIST) runDrive();
      else                     find_heading(targetHeading);
      break;
  }
}


// ============================================================
// Serial command handling
// ============================================================
void checkSerialCommand() {
  if (readCommandLine()) {
    handleCommand();
  }
}

// Collects characters without blocking. A line is complete on Enter or
// after 200 ms of silence (so "No line ending" also works).
bool readCommandLine() {
  while (Serial.available() > 0) {
    char c = Serial.read();
    lastRxTime = millis();

    if (c == '\n' || c == '\r') {
      if (cmdLen > 0) {
        cmdBuf[cmdLen] = '\0';
        cmdLen = 0;
        return true;
      }
    } else if (cmdLen < CMD_BUF_SIZE - 1) {
      cmdBuf[cmdLen++] = c;
    }
    // characters beyond the buffer size are dropped
  }

  if (cmdLen > 0 && millis() - lastRxTime >= CMD_IDLE_MS) {
    cmdBuf[cmdLen] = '\0';
    cmdLen = 0;
    return true;
  }
  return false;
}

// True if the text starts with 'prefix'. 'prefix' MUST be lowercase:
// this lowercases each character of the incoming text before comparing,
// so the command itself can arrive in any case ("Move:", "MOVE:", "move:"...).
bool hasPrefix(const char* s, const char* prefix) {
  while (*prefix) {
    if (tolower((unsigned char)*s) != *prefix) return false;
    s++;
    prefix++;
  }
  return true;
}

// Converts the text to a number. False if it is not purely a number
// (a '+' or '-' sign and trailing spaces are allowed).
bool parseNumber(const char* s, long &value) {
  char* end;
  long v = strtol(s, &end, 10);
  while (*end == ' ') end++;
  if (end == s || *end != '\0') return false;
  value = v;
  return true;
}

void handleCommand() {
  if (hasPrefix(cmdBuf, "move:")) {
    handleDist(cmdBuf + 5);                   // "Move:" is 5 characters
  } else if (hasPrefix(cmdBuf, "turn:")) {
    handleTurnRelative(cmdBuf + 5);           // "Turn:" is 5 characters
  } else if (hasPrefix(cmdBuf, "find:north")) {
    handleFindNorth();                        // exact command, no argument to parse
  } else {
    rejectCommand("Use Move:, Turn: or find:North");
  }
}

// ---- Move:<value> ----
void handleDist(const char* arg) {
  long v;
  if (!parseNumber(arg, v)) {
    rejectCommand("Not a valid number");
    return;
  }
  if (v < -MAX_DIST_CM || v > MAX_DIST_CM) {
    rejectCommand("Value must be -20..20");
    return;
  }
  if (v == 0) {
    rejectCommand("0 cm: nothing to do");
    return;
  }

  distValue = (int)v;
  driveForwards = (distValue > 0);
  targetCm = abs(distValue);
  targetPulses = (long)(targetCm * PULSES_PER_CM);

  // Scale the slow-down zone and early stop for short runs
  slowdownPulses  = min(SLOWDOWN_PULSES,  targetPulses / 2);
  stopEarlyPulses = min(STOP_EARLY_PULSES, targetPulses / 4);

  cmdType = CMD_DIST;

  Serial.print("Command: ");
  Serial.println(cmdBuf);
  Serial.print("Drive ");
  Serial.print(driveForwards ? "forwards " : "backwards ");
  Serial.print((int)targetCm);
  Serial.println(" cm");

  acceptCommand();
}

// ---- Turn:<value> ----  value is RELATIVE to the current heading.
// Positive = turn right that many degrees, negative = turn left.
// Reads the compass fresh at the moment the command arrives, so sending
// the same relative value repeatedly (e.g. "Turn:-90" five times) always
// turns another 90 deg left from wherever the car currently is - it
// never builds on a stale/remembered target.
void handleTurnRelative(const char* arg) {
  long v;
  if (!parseNumber(arg, v)) {
    rejectCommand("Not a valid number");
    return;
  }
  if (v < -MAX_RELATIVE_TURN || v > MAX_RELATIVE_TURN) {
    rejectCommand("Value must be -360..360");
    return;
  }

  int tenth = readBearing16bit();
  if (tenth < 0) {
    rejectCommand("Compass not responding");
    return;
  }
  float current = tenth / 10.0;

  targetHeading = normalizeHeading((int)round(current) + (int)v);
  cmdType = CMD_DEGREE;

  Serial.print("Command: ");
  Serial.println(cmdBuf);
  Serial.print("Relative turn ");
  Serial.print(v);
  Serial.print(" deg from ");
  Serial.print(current, 1);
  Serial.print(" deg -> new target ");
  Serial.print(targetHeading);
  Serial.println(" deg");

  acceptCommand();
}

// ---- find:North ----  one-shot turn to compass heading 0 (North).
// Reuses the same turning machinery as Turn:, but is flagged with its
// own CmdType so the ALIGNED state (further down) knows to stop watching
// once it's done, instead of continuously re-correcting like Turn: does.
void handleFindNorth() {
  targetHeading = 0;                          // North
  cmdType = CMD_FIND_NORTH;

  Serial.print("Command: ");
  Serial.println(cmdBuf);
  Serial.println("Finding North (one-shot, target 0 deg)");

  acceptCommand();
}

// Common to both commands: remember it and start immediately
void acceptCommand() {
  strncpy(activeCmd, cmdBuf, CMD_BUF_SIZE);
  activeCmd[CMD_BUF_SIZE - 1] = '\0';
  rejectUntil = 0;

  stopMotors();                               // cancel anything in progress
  runState = EXECUTING;

  lcd.clear();
  lastLcdTime = 0;

  if (cmdType == CMD_DIST) startDrive();
  else                     startTurn();
}

void rejectCommand(const char* reason) {
  Serial.print("Rejected \"");
  Serial.print(cmdBuf);
  Serial.print("\": ");
  Serial.println(reason);

  switch (runState) {
    case WAIT_COMMAND: lcdLine(3, reason);      break;
    case EXECUTING:                                   // keep the display running,
      rejectMsg = reason;                             // show the error on row 3 for 2 s
      rejectUntil = millis() + REJECT_SHOW_MS;
      break;
  }
}

void printPrompt() {
  Serial.println("Enter a command:  Move:<-20..20> (drive, cm)   or   Turn:<-360..360> (relative turn, deg)");
}


// ============================================================
// DRIVE (Move command): encoder distance + straight-line control
// ============================================================
void startDrive() {
  resetCounts();
  lastControlTime = millis();
  lastProgressTime = millis();
  runStartTime = millis();
  lastAvgPulses = 0;
  drivePhase = DRIVE_RUN;
  drive(START_PWM, START_PWM);

  lcdLine(0, driveForwards ? "Driving forwards" : "Driving backwards");
  Serial.println(driveForwards ? "Driving forwards..." : "Driving backwards...");
}

void runDrive() {
  unsigned long now = millis();

  // After the target is reached: wait for coasting to finish, then report
  if (drivePhase == DRIVE_SETTLE) {
    if (now - driveSettleStart >= DRIVE_SETTLE_MS) finishDrive();
    return;
  }

  if (now - lastControlTime < DRIVE_CONTROL_INTERVAL) return;
  lastControlTime = now;

  unsigned long l, r;
  readCounts(l, r);
  unsigned long avg = (l + r) / 2;

  // 1) Reached the target? stop.
  if ((long)avg + stopEarlyPulses >= targetPulses) {
    stopMotors();
    drivePhase = DRIVE_SETTLE;
    driveSettleStart = now;
    return;
  }

  // 2) Safety: encoders not advancing -> stop
  if (avg > lastAvgPulses) {
    lastAvgPulses = avg;
    lastProgressTime = now;
  } else if (now - lastProgressTime > STALL_TIMEOUT) {
    stopMotors();
    Serial.println("ERROR: no encoder progress - check encoder wiring (5V!) and motors.");
    lcd.clear();
    lcdLine(0, "Stalled / no pulses");
    lcdLine(3, "Send next command");
    runState = WAIT_COMMAND;
    printPrompt();
    return;
  }

  // 3) Pick base speed (slow down near the end, ramp up at the start)
  long remaining = targetPulses - (long)avg;
  int base = (remaining < slowdownPulses) ? SLOW_PWM : BASE_PWM;

  unsigned long sinceStart = now - runStartTime;
  if (sinceStart < RAMP_TIME_MS) {
    int rampPwm = START_PWM + (long)(BASE_PWM - START_PWM) * sinceStart / RAMP_TIME_MS;
    base = min(base, rampPwm);
  }

  // 4) Straight-line correction from the cumulative pulse difference.
  //    Works in both directions: a wheel that is ahead always gets less PWM.
  long diff = (long)l - (long)r;                // > 0: left is ahead
  int correction = (int)(KP * diff);
  correction = constrain(correction, -MAX_CORRECTION, MAX_CORRECTION);

  int pwmL = constrain(base - correction, 0, 255);
  int pwmR = constrain(base + correction, 0, 255);
  drive(pwmL, pwmR);

  // 5) LCD progress (throttled)
  if (now - lastLcdTime >= LCD_INTERVAL) {
    lastLcdTime = now;
    lcd.setCursor(0, 1);
    lcd.print("L:");
    lcd.print(l);
    lcd.print(" R:");
    lcd.print(r);
    lcd.print("    ");
    lcd.setCursor(0, 2);
    lcd.print("Move: ");
    lcd.print(avg / PULSES_PER_CM, 1);
    lcd.print(" / ");
    lcd.print((int)targetCm);
    lcd.print(" cm  ");
    lcdLine(3, (now < rejectUntil) ? rejectMsg : "");
  }
}

// Printed ONCE when the drive is complete
void finishDrive() {
  unsigned long l, r;
  readCounts(l, r);
  float avg = (l + r) / 2.0;

  Serial.println();
  Serial.println("--- Drive finished ---");
  Serial.print("Command: ");         Serial.println(activeCmd);
  Serial.print("Direction: ");       Serial.println(driveForwards ? "forwards" : "backwards");
  Serial.print("Left pulses: ");     Serial.println(l);
  Serial.print("Right pulses: ");    Serial.println(r);
  Serial.print("L-R difference: ");  Serial.println((long)l - (long)r);
  Serial.print("Estimated distance: ");
  Serial.print(avg / PULSES_PER_CM, 1);
  Serial.println(" cm");

  lcd.clear();
  lcdLine(0, activeCmd);
  lcd.setCursor(0, 1);
  lcd.print("L:");
  lcd.print(l);
  lcd.print(" R:");
  lcd.print(r);
  lcd.setCursor(0, 2);
  lcd.print("Est: ");
  lcd.print(avg / PULSES_PER_CM, 1);
  lcd.print(" cm");
  lcdLine(3, "Send next command");

  runState = WAIT_COMMAND;
  printPrompt();
}


// ============================================================
// TURN (Turn command): compass, shortest path
// ============================================================

// Heading 0..359 (360 -> 0, negative values wrap)
int normalizeHeading(int deg) {
  return ((deg % 360) + 360) % 360;
}

// Signed angle from 'current' to 'target' along the SHORTEST way round:
//   result is always in -180 .. +180
//   positive = target is clockwise (turn right), negative = turn left
float shortestAngle(float target, float current) {
  float e = fmod(target - current, 360.0);      // -360 .. +360
  if (e > 180)       e -= 360;
  else if (e < -180) e += 360;
  return e;
}

void startTurn() {
  lastControlTime = millis();
  enterState(TURNING);

  // Show the plan once, so the shortest-path choice can be checked
  int tenth = readBearing16bit();
  if (tenth >= 0) {
    int target = normalizeHeading(targetHeading);
    float cur = tenth / 10.0;
    float err = shortestAngle(target, cur);
    Serial.print("Turn plan: now ");
    Serial.print(cur, 1);
    Serial.print(" deg, target ");
    Serial.print(target);
    Serial.print(" deg -> rotate ");
    Serial.print(err > 0 ? "RIGHT " : "LEFT ");
    Serial.print(fabs(err), 1);
    Serial.println(" deg (shortest path)");
  }
}

// One non-blocking step of the heading controller
void find_heading(int given_degree) {
  unsigned long now = millis();
  if (now - lastControlTime < TURN_CONTROL_INTERVAL) return;
  lastControlTime = now;

  int target = normalizeHeading(given_degree);

  int tenth = readBearing16bit();
  if (tenth < 0) {
    stopMotors();
    if (!compassErrorReported) {                // report the error only once
      Serial.println("ERROR: compass not responding - check wiring");
      compassErrorReported = true;
    }
    showStatus(-1, 0, "Compass error!");
    return;
  }
  compassErrorReported = false;
  float current = tenth / 10.0;

  float error = shortestAngle(target, current);   // -180 .. +180
  float absError = fabs(error);

  switch (turnState) {

    case TURNING:
      if (absError <= COAST_ANGLE) {
        stopMotors();                           // coasting finishes the turn
        enterState(SETTLING);
      } else {
        // Direction = sign of the shortest-path error. Close to the opposite
        // heading (about 180 deg) that sign could flip because of compass noise,
        // so there the direction chosen at the start of the turn is kept.
        if (!directionLocked) {
          turnRight = (error > 0);
          directionLocked = true;
        } else if (absError < FLIP_GUARD_ANGLE) {
          turnRight = (error > 0);
        }

        // Speed ramps down linearly from MAX to MIN as the target gets closer
        float span = constrain(absError - COAST_ANGLE, 0, RAMP_ZONE);
        int pwm = MIN_TURN_PWM + (int)((MAX_TURN_PWM - MIN_TURN_PWM) * span / RAMP_ZONE);
        spin(turnRight, pwm);
      }
      showStatus(current, error, "Turning");
      break;

    case SETTLING:
      stopMotors();
      if (now - stateStart >= SETTLE_MS) {
        // The car is stationary now: decide using a reliable reading
        if (absError <= HEADING_TOLERANCE) {
          printFinalState(target, current, error);   // the ONLY place that prints the result
          enterState(ALIGNED);
        } else if (absError > BIG_ERROR) {
          enterState(TURNING);
        } else {
          nudgeRight = (error > 0);
          enterState(NUDGING);
        }
      }
      showStatus(current, error, "Settling");
      break;

    case NUDGING:
      if (now - stateStart < NUDGE_MS) {
        spin(nudgeRight, NUDGE_PWM);
      } else {
        stopMotors();
        enterState(SETTLING);
      }
      showStatus(current, error, "Nudging");
      break;

    case ALIGNED:
      stopMotors();
      if (cmdType == CMD_FIND_NORTH) {
        // One-shot: done facing North. Go idle instead of continuing to
        // watch the heading and re-correct if the car gets bumped later -
        // that's the difference from the regular Turn: command below.
        showStatus(current, error, "Facing North");
        runState = WAIT_COMMAND;
        printPrompt();
      } else if (absError > RESTART_TOLERANCE) {  // car was turned by hand
        enterState(TURNING);
        showStatus(current, error, "Aligned");     // LCD only, nothing on Serial
      } else {
        showStatus(current, error, "Aligned");     // LCD only, nothing on Serial
      }
      break;
  }
}

void enterState(TurnState s) {
  turnState = s;
  stateStart = millis();
  if (s == TURNING) directionLocked = false;    // choose the direction again for a new turn
}

// Printed ONCE, when the car has become aligned
void printFinalState(int target, float current, float error) {
  Serial.println();
  Serial.println("--- Car aligned ---");
  Serial.print("Target heading:  "); Serial.print(target);     Serial.println(" deg");
  Serial.print("Current heading: "); Serial.print(current, 1); Serial.println(" deg");
  Serial.print("Error:           "); Serial.print(error, 1);   Serial.println(" deg");
  printPrompt();
}


// ============================================================
// Motor helpers
// ============================================================

// Drives both wheels in the direction chosen by the Move command
void drive(int pwmL, int pwmR) {
  int dir = driveForwards ? Motor_forward : Motor_return;
  digitalWrite(Motor_L_dir_pin, dir);
  digitalWrite(Motor_R_dir_pin, dir);
  analogWrite(Motor_L_pwm_pin, pwmL);
  analogWrite(Motor_R_pwm_pin, pwmR);
}

// Spins the car on the spot
void spin(bool right, int pwm) {
  if (INVERT_TURN) right = !right;
  if (right) {                                  // clockwise: left wheel forward, right wheel back
    digitalWrite(Motor_L_dir_pin, Motor_forward);
    digitalWrite(Motor_R_dir_pin, Motor_return);
  } else {                                      // counter-clockwise
    digitalWrite(Motor_L_dir_pin, Motor_return);
    digitalWrite(Motor_R_dir_pin, Motor_forward);
  }
  analogWrite(Motor_L_pwm_pin, pwm);
  analogWrite(Motor_R_pwm_pin, pwm);
}

void stopMotors() {
  analogWrite(Motor_L_pwm_pin, 0);
  analogWrite(Motor_R_pwm_pin, 0);
}


// ============================================================
// Encoder counters (32-bit reads are NOT atomic on AVR)
// ============================================================
void readCounts(unsigned long &l, unsigned long &r) {
  noInterrupts();
  l = pulseCountL;
  r = pulseCountR;
  interrupts();
}

void resetCounts() {
  noInterrupts();
  pulseCountL = 0;
  pulseCountR = 0;
  interrupts();
}


// ============================================================
// Compass: heading in tenths of a degree (0-3599), -1 on failure
// ============================================================
int readBearing16bit() {
  Wire.beginTransmission(CMPS14_ADDRESS);
  Wire.write(BEARING_16BIT_REG);
  if (Wire.endTransmission() != 0) return -1;

  Wire.requestFrom((uint8_t)CMPS14_ADDRESS, (uint8_t)2);
  if (Wire.available() < 2) return -1;

  int high = Wire.read();
  int low  = Wire.read();
  return (high << 8) | low;
}


// ============================================================
// LCD (no Serial output here)
// ============================================================

// Prints text on one row, cut or padded to exactly 20 characters
void lcdLine(byte row, const char* text) {
  lcd.setCursor(0, row);
  bool ended = false;
  for (byte i = 0; i < 20; i++) {
    if (!ended && text[i] == '\0') ended = true;
    lcd.print(ended ? ' ' : text[i]);
  }
}

// Screen shown until the first command
void showPrompt(const char* msg) {
  lcdLine(0, "Send in Serial:");
  lcdLine(1, "Move:<-20..20>");
  lcdLine(2, "Turn:<-360..360>");
  lcdLine(3, msg);
}

// Status screen while turning or holding the heading
void showStatus(float current, float error, const char* state) {
  unsigned long now = millis();
  if (now - lastLcdTime < LCD_INTERVAL) return;
  lastLcdTime = now;

  lcdLine(0, activeCmd);

  lcd.setCursor(0, 1);
  lcd.print("Now:    ");
  if (current >= 0) lcd.print(current, 1); else lcd.print("---");
  lcd.print((char)223);
  lcd.print("      ");

  lcd.setCursor(0, 2);
  lcd.print("Error:  ");
  lcd.print(error, 1);
  lcd.print("      ");

  if (now < rejectUntil) lcdLine(3, rejectMsg);
  else                   lcdLine(3, state);
}


// ============================================================
// ISRs (minimal)
// ============================================================
void encoderLeftISR() {
  unsigned long t = micros();
  if (t - lastPulseTimeL > pulseDebounceMicros) {
    pulseCountL++;
    lastPulseTimeL = t;
  }
}

void encoderRightISR() {
  unsigned long t = micros();
  if (t - lastPulseTimeR > pulseDebounceMicros) {
    pulseCountR++;
    lastPulseTimeR = t;
  }
}
