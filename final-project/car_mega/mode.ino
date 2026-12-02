// ============================================================
// Control mode: ESP (web page) or joystick, switched by the joystick button
// ============================================================

// Reads the joystick button with debounce. One press switches the mode once.
// A real button "bounces": one press can give several quick on/off readings, so a
// change only counts after it has stayed the same for BUTTON_DEBOUNCE_MS.
void checkModeButton() {
  static bool lastReading = HIGH;             // the previous raw reading
  static bool stableState = HIGH;             // the debounced state (HIGH = not pressed)
  static unsigned long lastChangeTime = 0;    // when the raw reading last changed

  bool reading = digitalRead(JOY_SW_PIN);
  if (reading != lastReading) {               // the raw reading changed: restart the timer
    lastChangeTime = millis();
    lastReading = reading;
  }

  if (millis() - lastChangeTime >= BUTTON_DEBOUNCE_MS && reading != stableState) {
    stableState = reading;                    // the new state has been stable long enough
    if (stableState == LOW) {                 // LOW = the button has just been pressed
      setControlMode(controlMode == MODE_ESP ? MODE_JOYSTICK : MODE_ESP);
    }
  }
}

// Switches mode safely: the car always stops first, and anything in progress is cancelled.
void setControlMode(ControlMode newMode) {
  stopMotors();                               // never keep moving across a mode switch
  runState = WAIT_COMMAND;                    // cancel any drive or turn in progress
  controlMode = newMode;
  lcd.clear();
  lastLcdTime = 0;                            // redraw the new screen at once

  if (newMode == MODE_JOYSTICK) {
    showHeadingScreen = false;                // the joystick screen takes over the LCD
    Serial.println("Mode: JOYSTICK");
  } else {
    showHeadingScreen = true;                 // back to ESP mode: show the compass screen
    Serial.println("Mode: ESP");
    printPrompt();
  }
}
