/**
 * File: firmware/ads131m02_usb_packetizer.ino
 * Target: PJRC Teensy 4.0 (ARM Cortex-M7 @ 600 MHz, 3.3V Logic)
 * ADC: Texas Instruments ADS131M02 (24-bit Simultaneous-Sampling Delta-Sigma)
 * License: MIT License
 *
 * Description:
 * - Generates 8.192 MHz CLKIN on Pin 9 (FlexPWM).
 * - Configures ADS131M02 for 2,000 SPS (OSR=2048, High-Res) and PGA=32 (V_FS = ±37.5 mV).
 * - Captures 4-word SPI Mode 1 frames (STATUS, CH0, CH1, CRC) inside the nDRDY ISR.
 * - Streams 12-byte little-endian binary frames over 480 Mbps USB CDC:
 *     [0..1]  uint16 syncHeader    = 0xAA55 (wire bytes: 0x55, 0xAA)
 *     [2..3]  uint16 sampleCounter = rolling 0..65535 counter
 *     [4..7]  int32  ch0           = sign-extended Left Cuff raw counts
 *     [8..11] int32  ch1           = sign-extended Right Cuff raw counts
 * - Accepts single-character host commands over USB Serial to control pneumatics:
 *     'I' = Start Inflation (Close N.O. dump valve, start pump)
 *     'B' = Hold & Linear Bleed (Stop pump, PWM-bleed valve for ~2.5 mmHg/s deflation)
 *     'D' = Emergency/Fast Dump (Stop pump, de-energize N.O. dump valve to vent)
 */

#include <Arduino.h>
#include <SPI.h>

// ============================================================================
// Pin Definitions (Matches hardware/bom_and_pneumatic_notes.md)
// ============================================================================
const uint8_t PIN_DRDY   = 2;   // ADS131M02 nDRDY (Active-Low Data Ready IRQ)
const uint8_t PIN_RESET  = 3;   // ADS131M02 nSYNC/nRESET (Active-Low)
const uint8_t PIN_PUMP   = 4;   // KOGE KPM12E Air Pump PWM (via IRLML6344 MOSFET)
const uint8_t PIN_DUMP   = 5;   // KOGE KSV05A N.O. Dump Valve (HIGH = Closed/Energized)
const uint8_t PIN_BLEED  = 6;   // Slow-Bleed Valve PWM
const uint8_t PIN_CLKIN  = 9;   // Teensy 4.0 FlexPWM -> ADS131M02 CLKIN (8.192 MHz)
const uint8_t PIN_CS     = 10;  // SPI Chip Select (nCS)

// ============================================================================
// ADS131M02 Commands & Register Addresses
// ============================================================================
const uint16_t CMD_NULL   = 0x0000;
const uint16_t CMD_RESET  = 0x0011;
const uint8_t  REG_CLOCK  = 0x03;
const uint8_t  REG_GAIN1  = 0x04;

// SPI Mode 1 (CPOL = 0, CPHA = 1), 8 MHz SCLK
SPISettings adsSpiSettings(8000000, MSBFIRST, SPI_MODE1);

// ============================================================================
// 12-Byte USB CDC Packet Structure & Lock-Free Ring Buffer
// ============================================================================
struct __attribute__((packed)) UsbPacket {
  uint16_t syncHeader;    // 0xAA55
  uint16_t sampleCounter; // Rolling counter
  int32_t  ch0;           // Left Cuff (Channel 0)
  int32_t  ch1;           // Right Cuff (Channel 1)
};

#define RING_SIZE 512     // Power of 2 for fast bitmask wrap (256 ms buffer @ 2 kSPS)
#define RING_MASK (RING_SIZE - 1)

volatile UsbPacket ringBuffer[RING_SIZE];
volatile uint16_t  headIdx       = 0;
volatile uint16_t  tailIdx       = 0;
volatile uint16_t  globalCounter = 0;

// ============================================================================
// Helper Functions
// ============================================================================
inline uint32_t spiTransfer24(uint32_t txWord) {
  uint32_t rxWord = 0;
  rxWord |= ((uint32_t)SPI.transfer((txWord >> 16) & 0xFF)) << 16;
  rxWord |= ((uint32_t)SPI.transfer((txWord >> 8)  & 0xFF)) << 8;
  rxWord |= ((uint32_t)SPI.transfer(txWord & 0xFF));
  return rxWord;
}

inline int32_t signExtend24(uint32_t raw24) {
  if (raw24 & 0x00800000UL) {
    return (int32_t)(raw24 | 0xFF000000UL);
  }
  return (int32_t)(raw24 & 0x00FFFFFFUL);
}

void writeRegister(uint8_t regAddr, uint16_t regVal) {
  // WREG command format: 011a aaaa annn nnnn (n = 0 -> write 1 register)
  uint16_t cmd = 0x6000 | ((regAddr & 0x3F) << 7);

  SPI.beginTransaction(adsSpiSettings);
  digitalWriteFast(PIN_CS, LOW);

  spiTransfer24((uint32_t)cmd << 8);    // Word 1: WREG Command
  spiTransfer24((uint32_t)regVal << 8); // Word 2: Register Data
  spiTransfer24(0x000000);              // Word 3: Pad
  spiTransfer24(0x000000);              // Word 4: Pad

  digitalWriteFast(PIN_CS, HIGH);
  SPI.endTransaction();
}

// ============================================================================
// Hardware Interrupt Service Routine (Triggered on nDRDY Falling Edge @ 2 kHz)
// ============================================================================
void onDrdyISR() {
  uint16_t nextHead = (headIdx + 1) & RING_MASK;
  if (nextHead == tailIdx) {
    // Host stalled; drop sample safely rather than corrupting ring pointers
    return;
  }

  SPI.beginTransaction(adsSpiSettings);
  digitalWriteFast(PIN_CS, LOW);

  uint32_t statusWord = spiTransfer24(CMD_NULL); // Word 1: STATUS
  uint32_t rawCh0     = spiTransfer24(CMD_NULL); // Word 2: Channel 0 (Left)
  uint32_t rawCh1     = spiTransfer24(CMD_NULL); // Word 3: Channel 1 (Right)
  uint32_t crcWord    = spiTransfer24(CMD_NULL); // Word 4: Output CRC

  digitalWriteFast(PIN_CS, HIGH);
  SPI.endTransaction();

  (void)statusWord;
  (void)crcWord;

  ringBuffer[headIdx].syncHeader    = 0xAA55;
  ringBuffer[headIdx].sampleCounter = globalCounter++;
  ringBuffer[headIdx].ch0           = signExtend24(rawCh0);
  ringBuffer[headIdx].ch1           = signExtend24(rawCh1);

  headIdx = nextHead;
}

// ============================================================================
// Pneumatic Actuator State Helpers
// ============================================================================
void pneumaticDumpSafe() {
  analogWrite(PIN_PUMP, 0);
  analogWrite(PIN_BLEED, 0);
  digitalWriteFast(PIN_DUMP, LOW); // De-energize Normally-Open valve -> vents cuffs
}

void pneumaticInflate() {
  digitalWriteFast(PIN_DUMP, HIGH); // Close Normally-Open dump valve
  analogWrite(PIN_BLEED, 0);        // Close slow-bleed valve
  analogWrite(PIN_PUMP, 220);       // Run pump (~86% duty; hardware comparator caps at 295 mmHg)
}

void pneumaticBleedMeasure() {
  analogWrite(PIN_PUMP, 0);         // Stop pump
  digitalWriteFast(PIN_DUMP, HIGH); // Keep fast-dump valve closed
  analogWrite(PIN_BLEED, 115);      // Tune duty cycle for ~2.5 mmHg/s linear deflation
}

// ============================================================================
// Setup & Main Loop
// ============================================================================
void setup() {
  // Configure pneumatic control pins in fail-safe state first
  pinMode(PIN_PUMP, OUTPUT);
  pinMode(PIN_DUMP, OUTPUT);
  pinMode(PIN_BLEED, OUTPUT);
  pneumaticDumpSafe();

  // Configure SPI and ADC control pins
  pinMode(PIN_CS, OUTPUT);
  digitalWriteFast(PIN_CS, HIGH);
  pinMode(PIN_RESET, OUTPUT);
  digitalWriteFast(PIN_RESET, HIGH);
  pinMode(PIN_DRDY, INPUT);

  // Start 8.192 MHz CLKIN on Pin 9 (Teensy 4.0 FlexPWM)
  analogWriteResolution(8);
  analogWriteFrequency(PIN_CLKIN, 8192000);
  analogWrite(PIN_CLKIN, 128); // 50% duty cycle
  delay(5);

  // Hardware reset pulse on ADS131M02 nSYNC/nRESET
  digitalWriteFast(PIN_RESET, LOW);
  delay(5);
  digitalWriteFast(PIN_RESET, HIGH);
  delay(5);

  Serial.begin(2000000); // Native 480 Mbps USB CDC
  SPI.begin();

  // Software Reset command
  SPI.beginTransaction(adsSpiSettings);
  digitalWriteFast(PIN_CS, LOW);
  spiTransfer24((uint32_t)CMD_RESET << 8);
  spiTransfer24(0); spiTransfer24(0); spiTransfer24(0);
  digitalWriteFast(PIN_CS, HIGH);
  SPI.endTransaction();
  delay(5);

  // CLOCK Register (0x03):
  // CH1_EN=1, CH0_EN=1 (0x0300), OSR=2048 -> bits[4:2]=100 (0x0010), High-Res PWR=10 (0x0002)
  // 8.192 MHz / (2 * 2048) = 2,000 SPS per channel
  writeRegister(REG_CLOCK, 0x0312);

  // GAIN1 Register (0x04):
  // PGAGAIN1[2:0] = 101 (Gain = 32), PGAGAIN0[2:0] = 101 (Gain = 32) -> V_FS = ±37.5 mV
  writeRegister(REG_GAIN1, 0x0055);

  // Attach nDRDY falling-edge interrupt
  SPI.usingInterrupt(digitalPinToInterrupt(PIN_DRDY));
  attachInterrupt(digitalPinToInterrupt(PIN_DRDY), onDrdyISR, FALLING);
}

void loop() {
  // 1. Drain ring buffer to USB CDC in contiguous chunks
  while (tailIdx != headIdx) {
    Serial.write((const uint8_t*)&ringBuffer[tailIdx], sizeof(UsbPacket));
    tailIdx = (tailIdx + 1) & RING_MASK;
  }

  // 2. Check for single-character pneumatic control commands from host
  while (Serial.available() > 0) {
    char cmd = (char)Serial.read();
    if (cmd == 'I') {
      pneumaticInflate();
    } else if (cmd == 'B') {
      pneumaticBleedMeasure();
    } else if (cmd == 'D') {
      pneumaticDumpSafe();
    }
  }
}