// ============================================================
// Compass (CMPS14): heading in tenths of a degree (0-3599), -1 on failure
//
// The sensor reports its own idea of North. calibrateCompass() stores an offset so that
// the direction the car faces when it is called reads 0 degrees (North). Every heading
// used by the car goes through readHeadingTenths(), which applies that offset.
// ============================================================

// The raw reading from the sensor (no offset), or -1 if the compass did not answer
int readBearing16bit() {
  Wire.beginTransmission(CMPS14_ADDRESS);
  Wire.write(BEARING_16BIT_REG);
  if (Wire.endTransmission() != 0) return -1;     // ERROR handling: no answer from the compass

  Wire.requestFrom((uint8_t)CMPS14_ADDRESS, (uint8_t)2);
  if (Wire.available() < 2) return -1;            // ERROR handling: incomplete answer

  int high = Wire.read();
  int low  = Wire.read();
  return (high << 8) | low;
}

// The heading with the calibration offset applied, in tenths of a degree (0-3599).
// Returns -1 if the compass could not be read.
int readHeadingTenths() {
  int raw = readBearing16bit();
  if (raw < 0) return -1;                         // ERROR handling: keep the "compass failed" signal
  return (raw + headingOffsetTenths) % 3600;      // the % wraps the result back into 0-3599
}

// Stores the offset so that the direction the car faces NOW reads 0 degrees (North).
// Returns true on success. If the compass cannot be read, the old offset is kept.
bool calibrateCompass() {
  for (byte attempt = 0; attempt < CALIBRATION_ATTEMPTS; attempt++) {
    int raw = readBearing16bit();
    if (raw >= 0) {
      headingOffsetTenths = (3600 - raw) % 3600;  // raw + offset wraps to exactly 0
      Serial.print("Compass calibrated: raw ");
      Serial.print(raw / 10.0, 1);
      Serial.print(" deg, offset ");
      Serial.print(headingOffsetTenths / 10.0, 1);
      Serial.println(" deg");
      return true;
    }
    delay(CALIBRATION_RETRY_MS);                  // ERROR handling: the compass is not ready, wait and try again
  }
  Serial.println("ERROR: compass calibration failed - old offset kept");   // ERROR handling
  return false;                                                           // ERROR handling
}

// Converts a heading in degrees (0-359.9) into one of eight direction names.
const char* directionName(float degrees) {
  static const char* const names[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int sector = (int)((degrees + 22.5) / 45.0) % 8;   // each name covers a 45 degree sector, centred on its direction
  return names[sector];
}
