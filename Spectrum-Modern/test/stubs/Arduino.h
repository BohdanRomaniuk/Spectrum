// Subset of the Arduino-ESP32 core API used by the firmware.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// The real core defines these as macros; keeping them as macros here makes
// any clash with a name in the firmware visible in the check.
#define HIGH 0x1
#define LOW 0x0
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09
#define FALLING 0x02
#define PI 3.1415926535897932384626433832795
#define DEC 10
#define HEX 16
#define BIN 2
#define DEFAULT 1
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#define sq(x) ((x) * (x))
#define bit(b) (1UL << (b))
#define digitalPinToInterrupt(p) (((p) < 49) ? (p) : -1)

unsigned long millis();
unsigned long micros();
void delay(uint32_t ms);
void pinMode(uint8_t pin, uint8_t mode);
int digitalRead(uint8_t pin);
void digitalWrite(uint8_t pin, uint8_t value);
void attachInterrupt(uint8_t pin, void (*handler)(void), int mode);

class HardwareSerial {
 public:
  void begin(unsigned long baud);
  size_t print(const char* text);
  size_t println(const char* text = "");
  size_t printf(const char* format, ...) __attribute__((format(printf, 2, 3)));
  int available();
  int read();
  void flush();
};
extern HardwareSerial Serial;

class EspClass {
 public:
  void restart();
  const char* getChipModel();
  uint32_t getCpuFreqMHz();
  uint32_t getFreeHeap();
};
extern EspClass ESP;
