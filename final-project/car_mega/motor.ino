// ============================================================
// Motor helpers
// ============================================================

// Drives both wheels in the direction chosen by the Move command
void drive(int pwmL, int pwmR) {
  int dir = driveForwards ? Motor_forward : Motor_return;
  digitalWrite(Motor_L_dir_pin, dir);
  digitalWrite(Motor_R_dir_pin, dir);
  analogWrite(Motor_L_pwm_pin, pwmL);
  analogWrite(Motor_R_pwm_pin, pwmR);
}

// Spins the car on the spot
void spin(bool right, int pwm) {
  if (INVERT_TURN) right = !right;
  if (right) {                                  // clockwise: left wheel forward, right wheel back
    digitalWrite(Motor_L_dir_pin, Motor_forward);
    digitalWrite(Motor_R_dir_pin, Motor_return);
  } else {                                      // counter-clockwise
    digitalWrite(Motor_L_dir_pin, Motor_return);
    digitalWrite(Motor_R_dir_pin, Motor_forward);
  }
  analogWrite(Motor_L_pwm_pin, pwm);
  analogWrite(Motor_R_pwm_pin, pwm);
}

void stopMotors() {
  analogWrite(Motor_L_pwm_pin, 0);
  analogWrite(Motor_R_pwm_pin, 0);
}

// Drives ONE motor with a signed speed (-255..255): positive = forward, negative = backward.
// Used by the joystick, where each wheel gets its own speed.
void driveMotor(int dirPin, int pwmPin, int speed) {
  speed = constrain(speed, -255, 255);
  if (speed >= 0) {
    digitalWrite(dirPin, Motor_forward);
    analogWrite(pwmPin, speed);
  } else {
    digitalWrite(dirPin, Motor_return);
    analogWrite(pwmPin, -speed);              // the PWM value itself must be positive
  }
}
