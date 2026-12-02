// ============================================================
// Joystick driving: the distance the stick is pushed sets the speed and direction
// ============================================================

// Converts a raw stick reading (0-1023) into a signed speed (-255..255).
//   inside the dead zone   -> 0 (the stick is treated as centred)
//   above the centre       -> positive, from MIN_JOY_PWM up to MAX_JOY_PWM as the stick is pushed further
//   below the centre       -> negative
// The scale starts at MIN_JOY_PWM, not 0, because the motors do not move below about 50:
// otherwise the first part of the stick travel would do nothing.
int joystickAxisToSpeed(int raw) {
  int deviation = raw - JOY_CENTER;
  if (abs(deviation) < JOY_DEADZONE) return 0;

  if (deviation > 0) {
    return map(deviation, JOY_DEADZONE, JOY_MAX_DEV, MIN_JOY_PWM, MAX_JOY_PWM);
  }
  return map(deviation, -JOY_DEADZONE, -JOY_MAX_DEV, -MIN_JOY_PWM, -MAX_JOY_PWM);
}

// Reads the stick and drives both wheels. Called on every pass of loop() in joystick mode.
//   throttle (up / down)  moves both wheels the same way
//   turn (left / right)   speeds up one wheel and slows the other, like a tank
void runJoystickMode() {
  joyX = analogRead(JOY_X_PIN);
  joyY = analogRead(JOY_Y_PIN);

  int turn     = joystickAxisToSpeed(joyX);
  int throttle = joystickAxisToSpeed(joyY);
  if (JOY_INVERT_X) turn = -turn;
  if (JOY_INVERT_Y) throttle = -throttle;

  joyLeftSpeed  = constrain(throttle + turn, -MAX_JOY_PWM, MAX_JOY_PWM);
  joyRightSpeed = constrain(throttle - turn, -MAX_JOY_PWM, MAX_JOY_PWM);

  driveMotor(Motor_L_dir_pin, Motor_L_pwm_pin, joyLeftSpeed);
  driveMotor(Motor_R_dir_pin, Motor_R_pwm_pin, joyRightSpeed);
}
