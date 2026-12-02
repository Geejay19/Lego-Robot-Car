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
