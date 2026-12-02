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
  lcdLine(1, "Move:<-50..50>");
  lcdLine(2, "Turn:<-180..180>");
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

// Screen shown after calibration, until the next command is accepted.
// Shows the live heading, so car by hand and check E, S and W.
void showCompassScreen() {
  unsigned long now = millis();
  if (now - lastLcdTime < LCD_INTERVAL) return;   // redraw only every LCD_INTERVAL ms
  lastLcdTime = now;

  lcdLine(0, compassCalibrated ? "Compass calibrated" : "Compass NOT set!");

  lcd.setCursor(0, 1);
  lcd.print("Offset: ");
  lcd.print(headingOffsetTenths / 10.0, 1);
  lcd.print((char)223);                           // degree symbol
  lcd.print("      ");                            // clears leftover characters

  lcd.setCursor(0, 2);
  lcd.print("Heading: ");
  int tenth = readHeadingTenths();                // corrected heading, -1 if the compass fails
  if (tenth >= 0) {
    lcd.print(tenth / 10.0, 1);
    lcd.print((char)223);
    lcd.print(' ');
    lcd.print(directionName(tenth / 10.0));
  } else {
    lcd.print("---");
  }
  lcd.print("  ");

  lcdLine(3, "Face North + reset");
}

// Screen shown in joystick mode: the raw stick values and the resulting wheel speeds.
void showJoystickScreen() {
  unsigned long now = millis();
  if (now - lastLcdTime < LCD_INTERVAL) return;   // redraw only every LCD_INTERVAL ms
  lastLcdTime = now;

  lcdLine(0, "Mode: JOYSTICK");

  lcd.setCursor(0, 1);
  lcd.print("X:");
  lcd.print(joyX);
  lcd.print(" Y:");
  lcd.print(joyY);
  lcd.print("      ");                            // clears leftover characters

  lcd.setCursor(0, 2);
  lcd.print("L:");
  lcd.print(joyLeftSpeed);
  lcd.print(" R:");
  lcd.print(joyRightSpeed);
  lcd.print("      ");

  lcdLine(3, "Button: ESP mode");
}
