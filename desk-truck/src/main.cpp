// obd2-sensor desk "fake truck" - step 1 scaffold.
// The CAN responder that imitates the truck arrives in step 5.
#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("obd2-sensor desk-truck scaffold");
}

void loop() {
  delay(1000);
}
