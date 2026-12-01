#include "sws.h"

// SWS byte framing follows the published TLSRPGM protocol description.
// Timing and direct GPIO access are implemented specifically for the
// 64 MHz XIAO nRF52840 Sense. See README for source references and limits.

static constexpr uint32_t CPU_MHZ = 64;
static constexpr uint32_t SWS_MASK = 1UL << 28; // nRF52840 P0.28, XIAO D2
static uint32_t unitCycles = 128;                // 2 us at 64 MHz
static SwsRxDebug lastRx{};
static volatile uint32_t lastOkayTick = 0;
static volatile uint32_t lastFailureTick = 0;

static inline uint32_t cycles() { return DWT->CYCCNT; }
static inline void waitUntil(uint32_t deadline) {
  while (static_cast<int32_t>(DWT->CYCCNT - deadline) < 0) {}
}
static inline void driveLow() { NRF_P0->OUTCLR = SWS_MASK; }
static inline void driveHigh() { NRF_P0->OUTSET = SWS_MASK; }
static inline void outputMode() { NRF_P0->DIRSET = SWS_MASK; }
static inline void inputMode() { NRF_P0->DIRCLR = SWS_MASK; }
static inline bool sampleLine() { return (NRF_P0->IN & SWS_MASK) != 0; }

static inline void criticalBegin(uint32_t &state) {
  state = __get_PRIMASK();
  __disable_irq();
}
static inline void criticalEnd(uint32_t state) { __set_PRIMASK(state); }

static void sendBit(bool one, uint32_t &deadline) {
  driveLow();
  deadline += (one ? 4U : 1U) * unitCycles;
  waitUntil(deadline);
  driveHigh();
  deadline += (one ? 1U : 4U) * unitCycles;
  waitUntil(deadline);
}

static void sendByte(uint8_t value, bool commandByte) {
  uint32_t irqState;
  criticalBegin(irqState);
  uint32_t deadline = cycles();
  sendBit(commandByte, deadline);
  for (int bit = 7; bit >= 0; --bit) sendBit((value >> bit) & 1U, deadline);
  driveLow();
  deadline += unitCycles;
  waitUntil(deadline);
  driveHigh();
  deadline += unitCycles;
  waitUntil(deadline);
  criticalEnd(irqState);
}

static void beginBus() {
  uint32_t irqState;
  criticalBegin(irqState);
  driveHigh();
  outputMode();
  criticalEnd(irqState);
}

static void endBus() {
  uint32_t irqState;
  criticalBegin(irqState);
  driveHigh();
  inputMode();
  criticalEnd(irqState);
}

static bool receiveByte(uint8_t &value) {
  uint32_t falls[9], rises[9];
  uint8_t edgeCount = 0;
  bool success = false;
  uint32_t irqState;
  criticalBegin(irqState);

  uint32_t requestEnd = cycles() + unitCycles;
  driveLow();
  waitUntil(requestEnd);
  driveHigh();
  waitUntil(requestEnd + CPU_MHZ / 4);
  inputMode();

  const uint32_t start = cycles();
  uint32_t lastEdge = start;
  constexpr uint32_t FIRST_EDGE_TIMEOUT = 400U * CPU_MHZ;
  constexpr uint32_t EDGE_TIMEOUT = 200U * CPU_MHZ;

  // Ignore the trailing low portion of our request pulse before listening.
  while (!sampleLine()) {
    if (cycles() - start > FIRST_EDGE_TIMEOUT) goto finished;
  }
  lastEdge = start;

  for (edgeCount = 0; edgeCount < 9; ++edgeCount) {
    uint32_t timeout = edgeCount == 0 ? FIRST_EDGE_TIMEOUT : EDGE_TIMEOUT;
    while (sampleLine()) {
      if (cycles() - lastEdge > timeout) goto finished;
    }
    falls[edgeCount] = cycles();
    lastEdge = falls[edgeCount];
    while (!sampleLine()) {
      if (cycles() - lastEdge > EDGE_TIMEOUT) goto finished;
    }
    rises[edgeCount] = cycles();
    lastEdge = rises[edgeCount];
  }
  success = true;

finished:
  driveHigh();
  outputMode();
  criticalEnd(irqState);

  lastRx.edges = edgeCount;
  lastRx.valid = success;
  for (uint8_t i = 0; i < edgeCount && i < 9; ++i) {
    lastRx.fall[i] = falls[i] - start;
    lastRx.rise[i] = rises[i] - start;
  }
  if (!success) return false;

  uint8_t decoded = 0;
  for (int bit = 0; bit < 8; ++bit) {
    uint32_t lowWidth = rises[bit] - falls[bit];
    uint32_t period = falls[bit + 1] - falls[bit];
    decoded = static_cast<uint8_t>((decoded << 1) | ((lowWidth * 2U > period) ? 1U : 0U));
  }
  value = decoded;
  return true;
}

static void sendHeader(uint32_t address, uint8_t rw) {
  sendByte(0x5a, true);
  sendByte((address >> 16) & 0xff, false);
  sendByte((address >> 8) & 0xff, false);
  sendByte(address & 0xff, false);
  sendByte(rw, false);
}

void sws_set_unit_ns(uint32_t ns) {
  unitCycles = (ns * CPU_MHZ) / 1000;
  if (unitCycles < 8) unitCycles = 8;
}
uint32_t sws_get_unit_ns() { return (unitCycles * 1000) / CPU_MHZ; }
void sws_pin_idle() { pinMode(2, INPUT_PULLUP); }

void sws_write(uint32_t address, const uint8_t *data, size_t length) {
  beginBus();
  sendHeader(address, 0x00);
  for (size_t i = 0; i < length; ++i) sendByte(data[i], false);
  sendByte(0xff, true);
  endBus();
}
void sws_write_u8(uint32_t address, uint8_t value) { sws_write(address, &value, 1); }

size_t sws_read(uint32_t address, uint8_t *data, size_t length) {
  beginBus();
  sendHeader(address, 0x80);
  size_t received = 0;
  for (; received < length; ++received) {
    if (!receiveByte(data[received])) break;
  }
  sendByte(0xff, true);
  endBus();
  if (length) {
    if (received == length) lastOkayTick = millis();
    else lastFailureTick = millis();
  }
  return received;
}

const SwsRxDebug *sws_last_rx_debug() { return &lastRx; }
void sws_link_ticks(uint32_t *last_ok, uint32_t *last_fail) {
  if (last_ok) *last_ok = lastOkayTick;
  if (last_fail) *last_fail = lastFailureTick;
}

void sws_cpu_stop() { sws_write_u8(0x0602, 0x05); }
void sws_cpu_run() { sws_write_u8(0x0602, 0x88); }

static constexpr uint32_t REG_SPI_DATA = 0x000c;
static constexpr uint32_t REG_SPI_CTRL = 0x000d;
static constexpr uint8_t SPI_CS = 0x01;
static constexpr uint8_t SPI_SDO = 0x02;
static constexpr uint8_t SPI_RD = 0x08;

static void spiCommandAddress(uint8_t command, uint32_t address) {
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  sws_write_u8(REG_SPI_CTRL, 0x00);
  sws_write_u8(REG_SPI_DATA, command);
  sws_write_u8(REG_SPI_DATA, (address >> 16) & 0xff);
  sws_write_u8(REG_SPI_DATA, (address >> 8) & 0xff);
  sws_write_u8(REG_SPI_DATA, address & 0xff);
}

static void spiAutoRead() {
  const uint8_t config[] = {0x00, SPI_RD | SPI_SDO};
  sws_write(REG_SPI_DATA, config, sizeof(config));
}

size_t sws_flash_read(uint32_t flashAddress, uint8_t *buffer, size_t length) {
  // The target CPU must be halted before this SPI access sequence.
  spiCommandAddress(0x03, flashAddress);
  spiAutoRead();
  sws_write_u8(0x00b3, 0x80);
  size_t read = sws_read(REG_SPI_DATA, buffer, length);
  sws_write_u8(0x00b3, 0x00);
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  return read;
}

bool sws_flash_jedec(uint8_t id[3]) {
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  sws_write_u8(REG_SPI_CTRL, 0x00);
  sws_write_u8(REG_SPI_DATA, 0x9f);
  spiAutoRead();
  sws_write_u8(0x00b3, 0x80);
  size_t read = sws_read(REG_SPI_DATA, id, 3);
  sws_write_u8(0x00b3, 0x00);
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  return read == 3;
}

static bool readFlashStatus(uint8_t command, uint8_t &status) {
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  sws_write_u8(REG_SPI_CTRL, 0x00);
  sws_write_u8(REG_SPI_DATA, command);
  spiAutoRead();
  sws_write_u8(0x00b3, 0x80);
  size_t read = sws_read(REG_SPI_DATA, &status, 1);
  sws_write_u8(0x00b3, 0x00);
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  return read == 1;
}

bool sws_flash_writable() {
  uint8_t first, second;
  // Require an idle flash with no block protection or complement protection.
  return readFlashStatus(0x05, first) && !(first & 0x7d) &&
         readFlashStatus(0x35, second) && !(second & 0x40);
}

static void flashCommand(uint8_t command) {
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  sws_write_u8(REG_SPI_CTRL, 0);
  sws_write_u8(REG_SPI_DATA, command);
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
}

static bool enableFlashWrite() {
  if (!sws_flash_writable()) return false;
  flashCommand(0x06);
  uint8_t status;
  if (readFlashStatus(0x05, status) && (status & 3) == 2) return true;
  flashCommand(0x04);
  return false;
}

static bool finishFlashWrite(uint32_t timeout) {
  uint32_t started = millis();
  delayMicroseconds(300);
  do {
    uint8_t status;
    if (!readFlashStatus(0x05, status)) return false;
    if (!(status & 1)) {
      flashCommand(0x04);
      return !(status & 2); // An accepted operation clears WEL.
    }
  } while (millis() - started < timeout);
  return false;
}

bool sws_flash_erase_sector(uint32_t address) {
  if ((address & 4095) || !enableFlashWrite()) return false;
  spiCommandAddress(0x20, address);
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  return finishFlashWrite(5000);
}

bool sws_flash_program(uint32_t address, const uint8_t *data, size_t length) {
  if (!length || length > 256 - (address & 255) || !enableFlashWrite()) return false;
  spiCommandAddress(0x02, address);
  sws_write_u8(0x00b3, 0x80);
  sws_write(REG_SPI_DATA, data, length);
  sws_write_u8(0x00b3, 0);
  sws_write_u8(REG_SPI_CTRL, SPI_CS);
  return finishFlashWrite(100);
}
