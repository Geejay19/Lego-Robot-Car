// ============================================================
// Serial command handling (the commands arrive from the ESP, or from the Serial Monitor)
// ============================================================

// Called on every pass of loop(): handles a command as soon as a whole line has arrived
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
  if (end == s || *end != '\0') return false;     // ERROR handling: not a number
  value = v;
  return true;
}

// Decides which command a received line is and hands it to the right function
void handleCommand() {
  if (controlMode == MODE_JOYSTICK) {             // in joystick mode the web page cannot move the car
    Serial.print("Ignored in joystick mode: ");
    Serial.println(cmdBuf);
    return;
  }

  if (hasPrefix(cmdBuf, "move:")) {
    handleDist(cmdBuf + 5);                       // "Move:" is 5 characters
  } else if (hasPrefix(cmdBuf, "turn:")) {
    handleTurnRelative(cmdBuf + 5);               // "Turn:" is 5 characters
  } else if (hasPrefix(cmdBuf, "find:north")) {
    handleFind("North", 0);                       // the find commands have no argument to parse
  } else if (hasPrefix(cmdBuf, "find:east")) {
    handleFind("East", 90);
  } else if (hasPrefix(cmdBuf, "find:south")) {
    handleFind("South", 180);
  } else if (hasPrefix(cmdBuf, "find:west")) {
    handleFind("West", 270);
  } else if (hasPrefix(cmdBuf, "speed:")) {
    handleSpeed(cmdBuf + 6);                      // "Speed:" is 6 characters
  } else if (hasPrefix(cmdBuf, "calibrate")) {
    handleCalibrate();
  } else {
    rejectCommand("Unknown command");             // ERROR handling
  }
}

// ---- Move:<value> ---- drive that many cm, negative = backwards
void handleDist(const char* arg) {
  long v;
  if (!parseNumber(arg, v)) {                     // ERROR handling
    rejectCommand("Not a valid number");          // ERROR handling
    return;                                       // ERROR handling
  }
  if (v < -MAX_DIST_CM || v > MAX_DIST_CM) {      // ERROR handling: out of range
    rejectCommand("Use -50..50 cm");              // ERROR handling
    return;                                       // ERROR handling
  }
  if (v == 0) {                                   // ERROR handling
    rejectCommand("0 cm: nothing to do");         // ERROR handling
    return;                                       // ERROR handling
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

// ---- Turn:<value> ---- value is RELATIVE to the current heading.
// Positive = turn right that many degrees, negative = turn left.
// Reads the compass fresh at the moment the command arrives, so sending
// the same relative value repeatedly (e.g. "Turn:-90" five times) always
// turns another 90 deg left from wherever the car currently is - it
// never builds on a stale/remembered target.
void handleTurnRelative(const char* arg) {
  long v;
  if (!parseNumber(arg, v)) {                     // ERROR handling
    rejectCommand("Not a valid number");          // ERROR handling
    return;                                       // ERROR handling
  }
  if (v < -MAX_RELATIVE_TURN || v > MAX_RELATIVE_TURN) {   // ERROR handling: out of range
    rejectCommand("Use -180..180 deg");           // ERROR handling
    return;                                       // ERROR handling
  }

  int tenth = readHeadingTenths();
  if (tenth < 0) {                                // ERROR handling: no compass, so the turn cannot be planned
    rejectCommand("Compass not ready");           // ERROR handling
    return;                                       // ERROR handling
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

// ---- find:<direction> ---- one-shot turn to a compass heading (0 N, 90 E, 180 S, 270 W).
// Unlike Turn:, the car does not keep correcting its heading afterwards.
// 'name' is shown on the LCD when the turn is finished.
void handleFind(const char* name, int heading) {
  targetHeading = heading;
  cmdType = CMD_FIND_HEADING;
  snprintf(findStatus, sizeof(findStatus), "Facing %s", name);

  Serial.print("Command: ");
  Serial.println(cmdBuf);
  Serial.print("Finding ");
  Serial.print(name);
  Serial.print(" (one-shot, target ");
  Serial.print(heading);
  Serial.println(" deg)");

  acceptCommand();
}

// ---- calibrate ---- face the reference North first.
// Stops everything and stores a new compass offset.
void handleCalibrate() {
  stopMotors();                                   // motor current can disturb the compass
  runState = WAIT_COMMAND;                        // cancel any drive or turn in progress
  compassCalibrated = calibrateCompass();         // read the compass and set the offset
  showCalibrationMessage();                       // show the new offset on the LCD for a few seconds
  printPrompt();                                  // tell the user the car is ready
}

// ---- Speed:<value> ---- sets the driving speed (PWM) used by Move commands.
// The value must be a whole number between MIN_SPEED_PWM and MAX_SPEED_PWM.
void handleSpeed(const char* arg) {
  long v;
  if (!parseNumber(arg, v)) {                     // ERROR handling
    rejectCommand("Not a valid number");          // ERROR handling
    return;                                       // ERROR handling
  }
  if (v < MIN_SPEED_PWM || v > MAX_SPEED_PWM) {   // ERROR handling: out of range
    rejectCommand("Speed 100..255 only");         // ERROR handling: keep the text in step with the two limits
    return;                                       // ERROR handling
  }

  drivePwm = (int)v;                              // takes effect on the next drive
  Serial.print("Speed set to ");
  Serial.println(drivePwm);
}

// Common to Move, Turn and find: remember the command (the LCD shows it) and start at once
void acceptCommand() {
  strncpy(activeCmd, cmdBuf, CMD_BUF_SIZE);
  activeCmd[CMD_BUF_SIZE - 1] = '\0';

  stopMotors();                                   // cancel anything in progress
  runState = EXECUTING;
  lastLcdTime = 0;                                // show the new command on the LCD at once

  if (cmdType == CMD_DIST) startDrive();
  else startTurn();
}

// ERROR handling: a command that cannot be carried out. The reason goes to Serial and to the LCD.
void rejectCommand(const char* reason) {
  Serial.print("Rejected \"");                    // ERROR handling
  Serial.print(cmdBuf);                           // ERROR handling
  Serial.print("\": ");                           // ERROR handling
  Serial.println(reason);                         // ERROR handling

  showLcdMessage(reason, LCD_MESSAGE_MS);         // ERROR handling: the reason replaces LCD row 0 for a few seconds
}

// Reminds the user of the commands (Serial only)
void printPrompt() {
  Serial.println("Commands: Move:<-50..50> cm | Turn:<-180..180> deg | find:<North|East|South|West> | Speed:<100..255> | calibrate");
}
