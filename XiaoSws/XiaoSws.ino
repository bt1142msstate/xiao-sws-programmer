#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <errno.h>
#include "sws.h"

// USB serial programmer. D2 is SWS and D3 is optional RESET.
static bool attached = false;
static bool armed = false;
static uint32_t armedAt = 0;
static char line[160];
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
  errno = 0;
  unsigned long parsed = strtoul(text, &end, 0);
  if (errno || !end || *end) return false;
  value = static_cast<uint32_t>(parsed);
  return true;
}

static int hexDigit(char character) {
  if (character >= '0' && character <= '9') return character - '0';
  if (character >= 'a' && character <= 'f') return character - 'a' + 10;
  if (character >= 'A' && character <= 'F') return character - 'A' + 10;
  return -1;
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
    Serial.println("OK XiaoSws-programmer-v1 D2=SWS D3=optional_RESET GND=GND target_power=external writes=armed-only");
    return;
  }

  if (!strcmp(command, "release") && !arg1) {
    pinMode(2, INPUT);
    pinMode(3, INPUT);
    attached = false;
    armed = false;
    capacity = 0;
    Serial.println("OK released");
    return;
  }

  if (!strcmp(command, "run") && !arg1) {
    if (attached) sws_cpu_run();
    pinMode(2, INPUT);
    pinMode(3, INPUT);
    attached = false;
    armed = false;
    capacity = 0;
    Serial.println("OK run_requested");
    return;
  }

  if (!strcmp(command, "attach") && (!arg1 || !strcmp(arg1, "reset")) && !arg2) {
    attached = false;
    armed = false;
    capacity = 0;
    sws_pin_idle();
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

  if (!strcmp(command, "arm") && arg1 && !strcmp(arg1, "ALLOW_FLASH_CHANGES") &&
      !arg2 && attached) {
    armed = sws_flash_writable();
    armedAt = millis();
    Serial.println(armed ? "OK armed" : "ERR flash_protected_or_unavailable");
    return;
  }

  const bool erase = !strcmp(command, "erase");
  if (erase || !strcmp(command, "program")) {
    const bool authorized = armed && millis() - armedAt < 5000;
    armed = false; // One mutation per explicit arm, including malformed attempts.
    if (!attached || !authorized || !parseNumber(arg1, address) || address >= capacity) {
      Serial.println("ERR write_guard");
      return;
    }
    if (erase && !arg2 && !(address & 4095) && capacity - address >= 4096) {
      Serial.println(sws_flash_erase_sector(address) ? "OK erased" : "ERR erase_failed");
      return;
    }
    if (!erase && arg2 && !extra && strlen(arg2) == sizeof(data) * 2 &&
        !(address & 63) && capacity - address >= sizeof(data)) {
      for (size_t i = 0; i < sizeof(data); ++i) {
        int high = hexDigit(arg2[2 * i]), low = hexDigit(arg2[2 * i + 1]);
        if (high < 0 || low < 0) {
          Serial.println("ERR invalid_hex");
          return;
        }
        data[i] = (high << 4) | low;
      }
      uint8_t check[sizeof(data)];
      if (sws_flash_read(address, check, sizeof(check)) != sizeof(check)) {
        Serial.println("ERR prewrite_read");
        return;
      }
      for (size_t i = 0; i < sizeof(data); ++i) {
        if ((check[i] & data[i]) != data[i]) {
          Serial.println("ERR erase_required");
          return;
        }
      }
      bool verified = sws_flash_program(address, data, sizeof(data)) &&
          sws_flash_read(address, check, sizeof(check)) == sizeof(check) &&
          !memcmp(data, check, sizeof(data));
      Serial.println(verified ? "OK programmed" : "ERR program_or_verify_failed");
      return;
    }
    Serial.println("ERR write_range_or_arguments");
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
