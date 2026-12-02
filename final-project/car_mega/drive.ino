// ============================================================
// DRIVE (Move command): encoder distance + straight-line control
// ============================================================
// Starts a Move drive: clears the pulse counts and starts both wheels slowly
void startDrive() {
  resetCounts();
  lastControlTime = millis();
  lastProgressTime = millis();
  runStartTime = millis();
  lastAvgPulses = 0;
  drivePhase = DRIVE_RUN;
  drive(START_PWM, START_PWM);

  Serial.println(driveForwards ? "Driving forwards..." : "Driving backwards...");
}

// One non-blocking step of the drive. Called on every pass of loop() while a Move is active:
// it counts the pulses, stops at the target, keeps the car straight and ramps the speed.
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

  // 2) ERROR handling: safety, the encoders are not advancing -> stop
  if (avg > lastAvgPulses) {
    lastAvgPulses = avg;
    lastProgressTime = now;
  } else if (now - lastProgressTime > STALL_TIMEOUT) {                                 // ERROR handling
    stopMotors();                                                                      // ERROR handling
    Serial.println("ERROR: no encoder progress - check encoder wiring (5V!) and motors.");   // ERROR handling
    showLcdMessage("Stalled / no pulses", LCD_ERROR_MS);                               // ERROR handling
    runState = WAIT_COMMAND;                                                           // ERROR handling
    printPrompt();                                                                     // ERROR handling
    return;                                                                            // ERROR handling
  }

  // 3) Pick base speed (slow down near the end, ramp up at the start)
  long remaining = targetPulses - (long)avg;
  int base = (remaining < slowdownPulses) ? min(SLOW_PWM,drivePwm) : drivePwm;

  unsigned long sinceStart = now - runStartTime;
  if (sinceStart < RAMP_TIME_MS) {
    int rampPwm = START_PWM + (long)(drivePwm - START_PWM) * sinceStart / RAMP_TIME_MS;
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

  runState = WAIT_COMMAND;
  printPrompt();
}
