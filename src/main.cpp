// projectMM — entry point
// Phase 1: proves the toolchain works end-to-end on PC and ESP32.
// No Modules yet. See docs/iterations.md for the phased plan.

#ifdef ARDUINO
#include <Arduino.h>

void setup() {
    Serial.begin(115200);
    Serial.println("projectMM hello");
}

void loop() {}

#else

#include <cstdio>

int main() {
    printf("projectMM hello\n");
    return 0;
}

#endif
