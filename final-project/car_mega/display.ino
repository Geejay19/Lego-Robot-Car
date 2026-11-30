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
