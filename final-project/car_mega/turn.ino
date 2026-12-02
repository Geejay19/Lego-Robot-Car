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

// priints the turn plan
void startTurn() {
  lastControlTime = millis();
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

// One non-blocking step of the heading controller
// Control the actual turn comparing the current heading with the target
void find_heading(int given_degree) {
  unsigned long now = millis();
  if (now - lastControlTime < TURN_CONTROL_INTERVAL) return;
  lastControlTime = now;

  int target = normalizeHeading(given_degree);

  int tenth = readHeadingTenths();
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
