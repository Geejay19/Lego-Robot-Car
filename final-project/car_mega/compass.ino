// ============================================================
// Compass: heading in tenths of a degree (0-3599), -1 on failure
// ============================================================
int readBearing16bit() {
  Wire.beginTransmission(CMPS14_ADDRESS);
  Wire.write(BEARING_16BIT_REG);
  if (Wire.endTransmission() != 0) return -1;

  Wire.requestFrom((uint8_t)CMPS14_ADDRESS, (uint8_t)2);
  if (Wire.available() < 2) return -1;

  int high = Wire.read();
  int low  = Wire.read();
  return (high << 8) | low;
}
