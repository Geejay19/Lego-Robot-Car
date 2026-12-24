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

// ERROR handling: detects a turn that is stuck (the heading does not change although the
// motors are spinning the car) and answers in three stages:
//   1st time: try harder (full power)
//   2nd time: try the other way for a moment
//   3rd time: give up, stop the motors and show the error on the LCD
// Returns true if the turn was abandoned and the car has stopped.
bool checkTurnStuck(float current) {
  unsigned long now = millis();                                         // ERROR handling

  if (progressReset || now < reverseUntil) {                            // ERROR handling
    turnProgressHeading = current;                                      // ERROR handling
    turnProgressTime = now;                                             // ERROR handling
    progressReset = false;                                              // ERROR handling
    return false;                                                       // ERROR handling
  }

  if (fabs(shortestAngle(current, turnProgressHeading)) >= STUCK_MIN_CHANGE_DEG) {   // ERROR handling
    turnProgressHeading = current;                                      // ERROR handling: the car is turning
    turnProgressTime = now;                                             // ERROR handling
    return false;                                                       // ERROR handling
  }

  if (now - turnProgressTime < STUCK_TIMEOUT_MS) return false;          // ERROR handling: not stuck for long enough yet

  turnProgressTime = now;                                               // ERROR handling: start timing the next attempt
  stuckAttempts++;                                                      // ERROR handling

  if (stuckAttempts == 1) {                                             // ERROR handling: first try, full power
    turnBoost = true;                                                   // ERROR handling
    Serial.println("ERROR: turn stuck - trying harder (full power)");   // ERROR handling
    showLcdMessage("Turn stuck: harder", LCD_MESSAGE_MS);               // ERROR handling
  } else if (stuckAttempts == 2) {                                      // ERROR handling: second try, the other way
    reverseUntil = now + STUCK_REVERSE_MS;                              // ERROR handling
    Serial.println("ERROR: turn stuck - trying the other way");         // ERROR handling
    showLcdMessage("Turn stuck: reverse", LCD_MESSAGE_MS);              // ERROR handling
  } else {                                                              // ERROR handling: third time, give up
    stopMotors();                                                       // ERROR handling
    runState = WAIT_COMMAND;                                            // ERROR handling: cancel the turn
    Serial.println("ERROR: turn stuck - gave up, motors stopped");      // ERROR handling
    showLcdMessage("TURN STUCK - STOP", LCD_ERROR_MS);                  // ERROR handling
    printPrompt();                                                      // ERROR handling
    return true;                                                        // ERROR handling
  }
  return false;                                                         // ERROR handling
}

// Starts a new turn: resets the error handling and prints the plan on Serial
void startTurn() {
  lastControlTime = millis();
  stuckAttempts = 0;                            // ERROR handling: a new turn starts with a clean slate
  turnBoost = false;                            // ERROR handling
  reverseUntil = 0;                             // ERROR handling
  enterState(TURNING);

  // Show the plan once, so the shortest-path choice can be checked
  int tenth = readHeadingTenths();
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

// One non-blocking step of the heading controller. Called on every pass of loop() while
// a turn is active; it compares the current heading with the target and spins the car.
// The turn goes through the stages TURNING -> SETTLING -> (NUDGING) -> ALIGNED.
void find_heading(int given_degree) {
  unsigned long now = millis();
  if (now - lastControlTime < TURN_CONTROL_INTERVAL) return;
  lastControlTime = now;

  int target = normalizeHeading(given_degree);

  int tenth = readHeadingTenths();
  if (tenth < 0) {                                              // ERROR handling: the compass did not answer
    stopMotors();                                               // ERROR handling
    if (!compassErrorReported) {                                // ERROR handling: report the error only once
      Serial.println("ERROR: compass not responding - check wiring");   // ERROR handling
      showLcdMessage("Compass error!", LCD_ERROR_MS);           // ERROR handling
      compassErrorReported = true;                              // ERROR handling
    }
    return;                                                     // ERROR handling
  }
  compassErrorReported = false;                                 // ERROR handling
  float current = tenth / 10.0;

  float error = shortestAngle(target, current);   // -180 .. +180
  float absError = fabs(error);

  switch (turnState) {

    case TURNING:
      if (absError <= COAST_ANGLE) {
        stopMotors();                           // coasting finishes the turn
        enterState(SETTLING);
      } else {
        if (checkTurnStuck(current)) return;    // ERROR handling: the turn was abandoned, the car has stopped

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
        if (turnBoost) pwm = STUCK_BOOST_PWM;   // ERROR handling: stuck before, so use full power
        bool spinRight = turnRight;
        if (now < reverseUntil) spinRight = !turnRight;   // ERROR handling: stuck twice, spin the other way for a moment
        spin(spinRight, pwm);
      }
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
      break;

    case NUDGING:
      if (now - stateStart < NUDGE_MS) {
        spin(nudgeRight, NUDGE_PWM);
      } else {
        stopMotors();
        enterState(SETTLING);
      }
      break;

    case ALIGNED:
      stopMotors();
      if (cmdType == CMD_FIND_HEADING) {
        // One-shot: done facing North. Go idle instead of continuing to
        // watch the heading and re-correct if the car gets bumped later -
        // that's the difference from the regular Turn: command below.
        showLcdMessage(findStatus, LCD_MESSAGE_MS);   // for example "Facing East"
        runState = WAIT_COMMAND;
        printPrompt();
      } else if (absError > RESTART_TOLERANCE) {  // car was turned by hand
        enterState(TURNING);
      }
      break;
  }
}

void enterState(TurnState s) {
  turnState = s;
  stateStart = millis();
  if (s == TURNING) {
    directionLocked = false;                    // choose the direction again for a new turn
    progressReset = true;                       // ERROR handling: measure the turn progress from here
  }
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
