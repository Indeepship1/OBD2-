// obd2-sensor main firmware - step 1 scaffold.
// Proves the toolchain builds for the target board. Display, CAN, GPS,
// logging and power management arrive in steps 3-5 of docs/plan.md.
#include <Arduino.h>

static const char *FW_VERSION = "0.0.1-scaffold";

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.printf("obd2-sensor %s\n", FW_VERSION);
  Serial.printf("PSRAM: %u bytes\n", (unsigned)ESP.getPsramSize());
  Serial.printf("Flash: %u bytes\n", (unsigned)ESP.getFlashChipSize());
}

void loop() {
  delay(1000);
}
