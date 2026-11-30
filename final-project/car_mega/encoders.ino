// ============================================================
// Encoder counters (32-bit reads are NOT atomic on AVR)
// ============================================================
void readCounts(unsigned long &l, unsigned long &r) {
  noInterrupts();
  l = pulseCountL;
  r = pulseCountR;
  interrupts();
}

void resetCounts() {
  noInterrupts();
  pulseCountL = 0;
  pulseCountR = 0;
  interrupts();
}



// ============================================================
// ISRs (minimal)
// ============================================================
void encoderLeftISR() {
  unsigned long t = micros();
  if (t - lastPulseTimeL > pulseDebounceMicros) {
    pulseCountL++;
    lastPulseTimeL = t;
  }
}

void encoderRightISR() {
  unsigned long t = micros();
  if (t - lastPulseTimeR > pulseDebounceMicros) {
    pulseCountR++;
    lastPulseTimeR = t;
  }
}
