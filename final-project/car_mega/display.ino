// ============================================================
// LCD: one layout for both modes (no Serial output here)
//
//   row 0: mode and the latest ESP command (ESP mode)
//          or the joystick values (joystick mode)
//          - replaced for a few seconds by a message (error, calibration result)
//   row 1: compass heading in degrees and its direction (N, NE, E ...)
//   row 2: left wheel: pulse count and distance in cm
//   row 3: right wheel: pulse count and distance in cm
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

// Shows a short message on row 0 for 'durationMs' milliseconds.
// Used for errors, rejected commands and the calibration result.
void showLcdMessage(const char* text, unsigned long durationMs) {
  strncpy(lcdMessage, text, sizeof(lcdMessage) - 1);
  lcdMessage[sizeof(lcdMessage) - 1] = '\0';
  lcdMessageUntil = millis() + durationMs;
  lastLcdTime = 0;                              // redraw at once
}

// Tells the user the result of a calibration: the offset, or that it failed
void showCalibrationMessage() {
  char text[21];
  if (compassCalibrated) {
    snprintf(text, sizeof(text), "Offset %d.%d deg", headingOffsetTenths / 10, headingOffsetTenths % 10);
  } else {
    snprintf(text, sizeof(text), "Compass NOT set!");
  }
  showLcdMessage(text, LCD_CALIBRATION_MS);
}

// One wheel's row: pulse count and distance, for example "L:518 49.8cm"
void lcdWheelLine(byte row, char label, unsigned long pulses) {
  unsigned long cmTenths = (unsigned long)(pulses * 10.0 / PULSES_PER_CM);   // distance in 0.1 cm units
  char text[21];
  snprintf(text, sizeof(text), "%c:%lu %lu.%lucm", label, pulses, cmTenths / 10, cmTenths % 10);
  lcdLine(row, text);
}

// Redraws the whole screen every LCD_INTERVAL milliseconds. Called on every pass of loop().
void updateLcd() {
  unsigned long now = millis();
  if (now - lastLcdTime < LCD_INTERVAL) return;
  lastLcdTime = now;

  // Row 0: a message, or the mode with the ESP command or the joystick values
  char text[21];
  if (now < lcdMessageUntil) {
    lcdLine(0, lcdMessage);
  } else if (controlMode == MODE_JOYSTICK) {
    snprintf(text, sizeof(text), "JOY X:%d Y:%d", joyX, joyY);
    lcdLine(0, text);
  } else {
    snprintf(text, sizeof(text), "ESP %s", activeCmd);
    lcdLine(0, text);
  }

  // Row 1: compass heading and direction, read with the calibration offset applied
  int tenth = readHeadingTenths();
  if (tenth >= 0) {
    snprintf(text, sizeof(text), "H:%d.%d\xDF %s", tenth / 10, tenth % 10, directionName(tenth / 10.0));
  } else {
    snprintf(text, sizeof(text), "H:--- no compass");
  }
  lcdLine(1, text);

  // Rows 2 and 3: both wheels. The encoders count pulses without a direction, so the
  // distance always grows, also when driving backwards.
  unsigned long leftPulses, rightPulses;
  readCounts(leftPulses, rightPulses);
  lcdWheelLine(2, 'L', leftPulses);
  lcdWheelLine(3, 'R', rightPulses);
}
