/*
 * Copyright 2026 Avijit Sur
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0.
 * You may not use this file except in compliance with the License.
 * You may obtain a copy of the License at:
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 */


#include "adas_server.hpp"

namespace adas {
// Refer Fig 1: Hardware connection diagram of the  ADAS prototype.png
// RP1 GPIO MMIO mapping. GPIO17=TRIG, GPIO27=ECHO, GPIO23=BLUE,
// GPIO24=RED, GPIO25=GREEN. LEDs are active-high.
constexpr uintptr_t RP1_GPIO_PHYS_BASE = 0x1f000d0000ULL;
constexpr size_t RP1_GPIO_MAP_SIZE = 0x2c000U;
constexpr uintptr_t IO_BANK0_OFFSET = 0x00000U;
constexpr uintptr_t SYS_RIO_BANK0_OFFSET = 0x10000U;
constexpr uintptr_t PADS_BANK0_OFFSET = 0x20000U;

constexpr uintptr_t GPIO_CTRL_OFFSET(unsigned pin) {
  return ((static_cast<uintptr_t>(pin) * 2U) + 1U) * sizeof(uint32_t);
}

constexpr uintptr_t GPIO_PAD_OFFSET(unsigned pin) {
  return sizeof(uint32_t) + static_cast<uintptr_t>(pin) * sizeof(uint32_t);
}

constexpr uintptr_t RIO_OUT_OFFSET = 0x00U;
constexpr uintptr_t RIO_OE_OFFSET = 0x04U;
constexpr uintptr_t RIO_SYNC_IN_OFFSET = 0x08U;
constexpr uintptr_t REG_SET_ALIAS = 0x2000U;
constexpr uintptr_t REG_CLR_ALIAS = 0x3000U;
constexpr uint32_t GPIO_FSEL_MASK = 0x1fU;
constexpr uint32_t GPIO_FSEL_SYS_RIO = 5U;
constexpr uint32_t PADS_IE = (1U << 6);
constexpr uint32_t PADS_OD = (1U << 7);
constexpr uint32_t PADS_PUE = (1U << 3);
constexpr uint32_t PADS_PDE = (1U << 2);
constexpr unsigned PIN_ECHO = 27;
constexpr unsigned PIN_BLUE = 23;
constexpr unsigned PIN_RED = 24;
constexpr unsigned PIN_GREEN = 25;
constexpr uint64_t HC_TRIGGER_LOW_US = 2;
constexpr uint64_t HC_TRIGGER_HIGH_US = 10;
constexpr uint64_t HC_ECHO_RISE_TIMEOUT_US = 30000;
constexpr uint64_t HC_ECHO_HIGH_TIMEOUT_US = 25000;
constexpr uint64_t HC_ECHO_STUCK_HIGH_TIMEOUT_US = 5000;
constexpr double HC_CM_PER_US_DIVISOR = 58.0;


inline uintptr_t gpioReg(uintptr_t block, uintptr_t offset) {
  return g_gpioBase + block + offset;
}

inline uint64_t cyclesForUs(uint64_t us) {
  return (g_cyclesPerSecond * us) / 1000000ULL;
}

void busyWaitUs(uint64_t us) {
  const uint64_t start = ClockCycles();
  const uint64_t wait = cyclesForUs(us);
  while ((ClockCycles() - start) < wait) {}
}
void setGpioLevel(unsigned pin, bool high) {
  const uintptr_t alias = high ? REG_SET_ALIAS : REG_CLR_ALIAS;
  out32(gpioReg(SYS_RIO_BANK0_OFFSET, RIO_OUT_OFFSET + alias), 1U << pin);
}

bool readGpioLevel(unsigned pin) {
  return (in32(gpioReg(SYS_RIO_BANK0_OFFSET, RIO_SYNC_IN_OFFSET)) & 
          (1U << pin)) != 0U;
}

void configureGpio(unsigned pin, 
                   bool     output, 
                   bool     initialHigh = false) {

  if (output) setGpioLevel(pin, initialHigh);
  const uintptr_t padAddr = gpioReg(PADS_BANK0_OFFSET, GPIO_PAD_OFFSET(pin));
  uint32_t pad = in32(padAddr);
  pad &= ~(PADS_PUE | PADS_PDE | PADS_OD);
  pad |= PADS_IE;
  out32(padAddr, pad);
  const uintptr_t ctrlAddr = gpioReg(IO_BANK0_OFFSET, GPIO_CTRL_OFFSET(pin));
  uint32_t ctrl = in32(ctrlAddr);
  ctrl = (ctrl & ~GPIO_FSEL_MASK) | GPIO_FSEL_SYS_RIO;
  out32(ctrlAddr, ctrl);
  const uintptr_t alias = output ? REG_SET_ALIAS : REG_CLR_ALIAS;
  out32(gpioReg(SYS_RIO_BANK0_OFFSET, RIO_OE_OFFSET + alias), 1U << pin);
}

void setLeds(bool green, bool blue, bool red) {
  setGpioLevel(PIN_GREEN, green);
  setGpioLevel(PIN_BLUE, blue);
  setGpioLevel(PIN_RED, red);
}

bool initializeGpio() {

  void* mapped = mmap_device_memory(nullptr, RP1_GPIO_MAP_SIZE,
      PROT_NOCACHE | PROT_READ | PROT_WRITE, 0, RP1_GPIO_PHYS_BASE);
  if (mapped == MAP_FAILED) {
    std::perror("[GPIO] mmap_device_memory");
    return false;
  }
  g_gpioBase = reinterpret_cast<uintptr_t>(mapped);
  g_cyclesPerSecond = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
  if (g_cyclesPerSecond == 0) {
    std::cerr << "[GPIO] Invalid ClockCycles frequency." << std::endl;
    return false;
  }
  configureGpio(PIN_TRIG, true, false);
  configureGpio(PIN_ECHO, false);
  configureGpio(PIN_BLUE, true, false);
  configureGpio(PIN_RED, true, false);
  configureGpio(PIN_GREEN, true, false);
  setLeds(false, false, false);
  return true;
}

HcMeasurement measureHcSr04() {
  if (readGpioLevel(PIN_ECHO)) {
    const uint64_t start = ClockCycles();
    while (readGpioLevel(PIN_ECHO)) {
      if ((ClockCycles() - start) >= cyclesForUs(HC_ECHO_STUCK_HIGH_TIMEOUT_US))
        return {HcMeasureStatus::STUCK_HIGH, 0.0, 0.0};
    }
  }
  
  setGpioLevel(PIN_TRIG, false);
  busyWaitUs(HC_TRIGGER_LOW_US);
  setGpioLevel(PIN_TRIG, true);
  busyWaitUs(HC_TRIGGER_HIGH_US);
  setGpioLevel(PIN_TRIG, false);

  const uint64_t riseStart = ClockCycles();
  while (!readGpioLevel(PIN_ECHO)) {
    if ((ClockCycles() - riseStart) >= cyclesForUs(HC_ECHO_RISE_TIMEOUT_US))
      return {HcMeasureStatus::NO_RISE, 0.0, 0.0};
  }
  
  const uint64_t pulseStart = ClockCycles();
  while (readGpioLevel(PIN_ECHO)) {
    if ((ClockCycles() - pulseStart) >= cyclesForUs(HC_ECHO_HIGH_TIMEOUT_US))
      return {HcMeasureStatus::PULSE_TIMEOUT, 0.0, 0.0};
  }
  const uint64_t pulseCycles = ClockCycles() - pulseStart;
  const double echoUs = static_cast<double>(pulseCycles) * 1000000.0 /
                        static_cast<double>(g_cyclesPerSecond);
  const double distance = echoUs / HC_CM_PER_US_DIVISOR;
  
  if (distance < 2.0 || distance > 400.0){
    return {HcMeasureStatus::OUT_OF_RANGE, distance, echoUs};
  }
  
  return {HcMeasureStatus::OK, distance, echoUs};
}

uint8_t hcStatusCode(HcMeasureStatus status) {
  
  switch (status) {
    case HcMeasureStatus::OK: 
        return 0;
    case HcMeasureStatus::NO_RISE:
    case HcMeasureStatus::PULSE_TIMEOUT: 
        return 2;
    default: 
        return 1;
  }
}


// QNX I2C helpers. The shared platform mutex serializes complete transactions

} // namespace adas
