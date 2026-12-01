#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include "sws.h"

// XIAO nRF52840 USB-only Telink SWS reader. No BLE, filesystem, radio writes,
// or access to unrelated XIAO pins. D2 is the SWS wire; D3 is optional RESET.
static bool attached = false;
static char line[128];
static size_t used = 0;
static bool overflow = false;
static uint32_t capacity = 0;

static void printHex(const uint8_t *data, size_t length) {
  static const char digits[] = "0123456789abcdef";
  for (size_t i = 0; i < length; ++i) {
    Serial.write(digits[data[i] >> 4]);
    Serial.write(digits[data[i] & 0x0f]);
  }
  Serial.println();
}

static bool parseNumber(const char *text, uint32_t &value) {
  if (!text || !*text || *text == '-') return false;
  char *end = nullptr;
  unsigned long parsed = strtoul(text, &end, 0);
  if (!end || *end) return false;
  value = static_cast<uint32_t>(parsed);
  return true;
}

static void handle(char *input) {
  char *save = nullptr;
  char *command = strtok_r(input, " ", &save);
  char *arg1 = strtok_r(nullptr, " ", &save);
  char *arg2 = strtok_r(nullptr, " ", &save);
  char *extra = strtok_r(nullptr, " ", &save);
  if (!command) return;

  uint32_t address = 0, count = 0;
  uint8_t data[64];

  if (!strcmp(command, "info") && !arg1) {
    Serial.println("OK XiaoSws-reader D2=SWS D3=optional_RESET GND=GND target_power=external writes=disabled");
    return;
  }

  if (!strcmp(command, "release") && !arg1) {
    sws_pin_idle();
    pinMode(3, INPUT);
    attached = false;
    capacity = 0;
    Serial.println("OK released");
    return;
  }

  if (!strcmp(command, "run") && !arg1) {
    if (attached) sws_cpu_run();
    sws_pin_idle();
    pinMode(3, INPUT);
    attached = false;
    capacity = 0;
    Serial.println("OK run_requested");
    return;
  }

  if (!strcmp(command, "attach") && (!arg1 || !strcmp(arg1, "reset")) && !arg2) {
    attached = false;
    capacity = 0;
    if (arg1) {
      // Open-drain style reset: pull low briefly, then release; never drive high.
      digitalWrite(3, LOW);
      pinMode(3, OUTPUT);
      delay(30);
      pinMode(3, INPUT);
    }

    uint32_t started = millis();
    do {
      sws_cpu_stop();
    } while (millis() - started < 150);

    // A slower target reply divider was required for reliable sampling on the
    // tested TLSR8258 board. This is a volatile register write, not flash.
    sws_write_u8(0x00b2, 0x40);

    uint8_t firstId[2], secondId[2], jedec[3];
    if (sws_read(0x007e, firstId, sizeof(firstId)) != sizeof(firstId) ||
        sws_read(0x007e, secondId, sizeof(secondId)) != sizeof(secondId) ||
        memcmp(firstId, secondId, sizeof(firstId)) ||
        firstId[0] != 0x62 || firstId[1] != 0x55) {
      sws_pin_idle();
      Serial.println("ERR chip_identity_unverified");
      return;
    }
    if (!sws_flash_jedec(jedec) || memcmp(jedec, "\xc8\x60\x13", sizeof(jedec))) {
      sws_pin_idle();
      Serial.println("ERR flash_identity_unverified");
      return;
    }

    capacity = 0x80000; // Tested combination: 512 KiB SPI flash (JEDEC C8:60:13).
    attached = true;
    Serial.print("OK attached chip=5562 jedec=");
    static const char digits[] = "0123456789abcdef";
    for (uint8_t value : jedec) {
      Serial.write(digits[value >> 4]);
      Serial.write(digits[value & 0x0f]);
    }
    Serial.println();
    return;
  }

  if (!strcmp(command, "read") && parseNumber(arg1, address) &&
      parseNumber(arg2, count) && !extra && attached && count > 0 && count <= sizeof(data) &&
      address < capacity && count <= capacity - address) {
    if (sws_flash_read(address, data, count) != count) {
      Serial.println("ERR read_timeout");
      return;
    }
    Serial.print("DATA ");
    printHex(data, count);
    return;
  }

  Serial.println("ERR command_or_guard");
}

void setup() {
  // Keep every external pin high-impedance until an explicit SWS command.
  for (unsigned pin = 0; pin <= 10; ++pin) pinMode(pin, INPUT);
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  Serial.begin(115200);
}

void loop() {
  while (Serial.available()) {
    int incoming = Serial.read();
    if (incoming == '\r') continue;
    if (incoming == '\n') {
      if (overflow) Serial.println("ERR line_too_long");
      else {
        line[used] = '\0';
        handle(line);
      }
      used = 0;
      overflow = false;
    } else if (used + 1 < sizeof(line) && !overflow) {
      line[used++] = static_cast<char>(incoming);
    } else {
      overflow = true;
    }
  }
  delay(1);
}
