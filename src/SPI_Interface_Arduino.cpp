/*!*****************************************************************************
 * @file    SPI_Interface_Arduino.cpp
 * @author  Fabien 'Emandhal' MAILLY
 * @version 1.4.0
 * @date    29/11/2026
 * @brief   SPI interface implementation for Arduino (the cores that have the SPI library: Due, GIGA R1, AVR, ESP32...)
 * @details Implements Interface_SPIinit() and Interface_SPItransfer() of SPI_Interface.h for the Arduino SPI library (hardware SPI),
 *          and Interface_SoftSPIinit() and Interface_SoftSPItransfer() for a software SPI (bit-bang on any pins).
 *          A packet with SPI_USE_NON_BLOCKING is made with the DMA by Interface_SPItransfer() on the GIGA R1 (SPI and SPI1) and on the Due (SPI): see "Non-blocking transfers" below.
 *          This file is C++ because the Arduino SPI library is: keep it in the folder of the sketch (the Arduino core compiles .cpp files as C++ and .c files as C).
 *          SPI_Interface.c is the implementation for the other platforms and must NOT be in the same folder.
 *
 * Usage in a driver structure (C++ sketch), hardware SPI:
 * @code
 *   Dev.SPI.pSPIclass      = &SPI1;                 // The SPI object to use (&SPI, &SPI1...). NULL = SPI
 *   Dev.SPI.fnSPI_Init     = Interface_SPIinit;
 *   Dev.SPI.fnSPI_Transfer = Interface_SPItransfer;
 *   Dev.SPIchipSelect      = 10;                    // Arduino pin number of the chip select, it is driven by this file
 * Software SPI (any pins, e.g. the Riverdi shield on a Due on D11-D13: the hardware SPI of the Due is on its 6-pin header, and this shield also wires it there):
 *   Dev.SPI.SckPin = 13; Dev.SPI.MisoPin = 12; Dev.SPI.MosiPin = 11;      // SPI_PIN_NOT_USED for a pin that is not used
 *   Dev.SPI.fnSPI_Init     = Interface_SoftSPIinit;
 *   Dev.SPI.fnSPI_Transfer = Interface_SoftSPItransfer;
 * @endcode
 * The C++ classes of SPI_Interface_Arduino.h do this in one line: `Dev.SPI = ArduinoHardwareSPI(SPI1);`  `Dev.SPI = ArduinoSoftwareSPI(13, 12, 11);`
 *
 * Options (define them in the compiler flags):
 *   CHECK_NULL_PARAM                         Check the pointers parameters
 *   SPI_INTERFACE_ARDUINO_BLOCK_TRANSFER     Use SPIClass::transfer(void*, size_t) (in place, faster) instead of one call per byte.
 *                                            Automatically used on the mbed cores (GIGA R1). The cores of the Due and AVR work with the default byte transfer.
 *   SPI_INTERFACE_ARDUINO_NO_BLOCK_TRANSFER  Keep the byte transfer on the mbed cores (the block transfer is the default there)
 *   SPI_INTERFACE_ARDUINO_BLOCK_SIZE         Size in bytes of the block of the block transfer (default 64)
 *   SPI_INTERFACE_ARDUINO_SLEW_SPEED         GIGA R1 only: output speed of the SCK and MOSI pins of the hardware SPI1 and SPI, set after begin(): 0 low, 1 medium (default), 2 high, 3 very high (the value
 *                                            that the core gives, with edges so fast that the FT81x of the Riverdi shield got wrong bytes). 1 is good up to 60 MHz
 *   SPI_INTERFACE_ARDUINO_NO_SLEW_LIMIT      GIGA R1 only: do not change the output speed of the pins
 *   SPI_INTERFACE_ARDUINO_WAIT_LOOP(n)       Replace the wait loop of the software SPI (used by the host test)
 *   SPI_INTERFACE_ARDUINO_NO_DMA             No DMA: the non-blocking packets are made blocking (what the other boards and the software SPI always do)
 *   SPI_INTERFACE_ARDUINO_DMA_MIN_SIZE       Smallest count of bytes made with the DMA (default 32), a shorter non-blocking packet is made blocking
 *   SPI_INTERFACE_ARDUINO_DUE_DMA_TX_CHANNEL Due only: channels of the DMA controller (default 4 and 5, SPI_INTERFACE_ARDUINO_DUE_DMA_RX_CHANNEL)
 *   SPI_INTERFACE_ARDUINO_DUE_DMA_BLOCK      Due only: bytes of a block of the DMA (default 4092), the next block is started by the request of the state
 *
 * Non-blocking transfers (SPI_USE_NON_BLOCKING in the packet), as the drivers use them:
 *   - the transfer is started: ERR__SPI_BUSY, and its transaction number is written in the packet. The data shall stay valid and unused up to the end of the transfer
 *   - ERR__SPI_OTHER_BUSY: a transfer is in progress on this SPI, nothing is done (a blocking packet gets the same answer)
 *   - a packet without data (DataSize 0, TxData and RxData NULL) asks the state of a transaction: ERR__SPI_BUSY, then ERR_NONE or ERR__SPI_COMM_ERROR
 *   - ERR_NONE: the transfer has been made blocking (it is finished). It is the case without DMA, for a short packet, with SPI_BLOCK_INTERRUPTS_ON_TRANSFER, for a buffer
 *     that the DMA cannot access (GIGA: DTCM; Due: flash) or when the DMA channels are used by something else
 *   No interrupt is used: the end of a transfer, the next block of a long one and the release of the chip select (Terminate) are made by the next call of
 *   Interface_SPItransfer() for this SPI (request of the state, or any other packet). So ask the state until the end: until then the chip select stays active.
 *   Do not use the SPI object directly (or through another library) while a transfer is in progress.
 *   GIGA R1: DMA2, streams 4 and 5 for SPI, 6 and 7 for SPI1; the data cache is maintained: the first and last bytes of a buffer received that do not fill a line of
 *   32 bytes are exchanged by the processor
 *   The software SPI uses the direct access to the PIO registers on the SAM cores (Due) and digitalWrite()/digitalRead() on the other cores. Its clock is calibrated:
 *   Interface_SoftSPIinit() measures the time of one bit and the speed of the wait loop (with micros(), the first time for each SPI mode: the chip select is high and
 *   the clock and data pins toggle for about 0.3 ms), then the waits are computed so that the clock is the requested one. The fastest clock is what the code can do
 *   (about 540 kHz on a Due at 84 MHz): a higher request gives that (a request between 390 and 540 kHz on a Due gets a single wait per bit, or none). If micros() does not run when the interface is initialized (interrupts disabled), delayMicroseconds() is used
 *   Interrupts: SPI_BLOCK_INTERRUPTS_ON_TRANSFER in the packet disables them up to the packet that terminates the transfer, and the state they had before is restored (not
 *   simply enabled) on the Cortex-M (PRIMASK) and AVR (SREG) cores. The SysTick (millis()) loses ticks if the transfer lasts more than 1 ms: use it for short transfers
 ******************************************************************************/
 /* @page License
 *
 * Copyright (c) 2020-2026 Fabien MAILLY
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS,
 * IMPLIED OR STATUTORY, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO
 * EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES
 * OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *****************************************************************************/

/* Revision history:
 * 1.4.0    Non-blocking transfers with the DMA (SPI_USE_NON_BLOCKING) on the GIGA R1 (SPI and SPI1) and on the Due (SPI). A packet without data that asks the state of a transfer does not drive the chip select anymore
 * 1.3.0    GIGA R1: the slew rate of the SCK and MOSI pins of the hardware SPI is limited (medium instead of very high, set after each transfer because the core configures the pins at the first transfer): the very fast edges made the FT81x of the Riverdi shield return and
 *          store 0.2 to 1 % of wrong bytes (bursts of shifted bits). SPI_INTERFACE_ARDUINO_NO_SLEW_LIMIT and SPI_INTERFACE_ARDUINO_SLEW_SPEED. SPI_INTERFACE_ARDUINO_NO_BLOCK_TRANSFER
 * 1.2.0    SPI_NO_CHIP_SELECT: the transfer clocks the bus without driving the chip select
 * 1.1.0    Software SPI: calibrated clock (the time of one bit and the speed of the wait loop are measured at the initialization). SPI_BLOCK_INTERRUPTS_ON_TRANSFER: the state the interrupts
          had is restored at the end of the transfer. Hardware SPI: the chip select pin is configured after SPIClass::begin()
 * 1.0.0    Release version: completes the Arduino part of SPI_Interface.h/.c (SPI mode mapped to the core, chip select, dummy byte, TxData NULL, block transfer)
 *          Add the software SPI (modes 0 to 3, MSB or LSB first, direct PIO access on the Due)
 *****************************************************************************/
#ifdef ARDUINO
//-----------------------------------------------------------------------------
#include <Arduino.h>   // Before SPI_Interface.h (<stdbool.h>): the Due core redefines true and false
#include <SPI.h>
#include "SPI_Interface.h"
//-----------------------------------------------------------------------------
#if defined(ARDUINO_ARCH_MBED) && !defined(SPI_INTERFACE_ARDUINO_BLOCK_TRANSFER) && !defined(SPI_INTERFACE_ARDUINO_NO_BLOCK_TRANSFER)
#  define SPI_INTERFACE_ARDUINO_BLOCK_TRANSFER
#endif
#if defined(ARDUINO_GIGA) && !defined(SPI_INTERFACE_ARDUINO_NO_SLEW_LIMIT)
#  define SPI_INTERFACE_ARDUINO_SLEW_LIMIT
#  if !defined(SPI_INTERFACE_ARDUINO_SLEW_SPEED)
#    define SPI_INTERFACE_ARDUINO_SLEW_SPEED  1u
#  endif
#endif
#if !defined(SPI_INTERFACE_ARDUINO_BLOCK_SIZE)
#  define SPI_INTERFACE_ARDUINO_BLOCK_SIZE  64u
#endif
#if !defined(SPI_INTERFACE_ARDUINO_NO_DMA) && (defined(ARDUINO_GIGA) || (defined(ARDUINO_ARCH_SAM) && defined(__SAM3X8E__)) || defined(SPI_INTERFACE_ARDUINO_DMA_MOCK))
#  define SPI_INTERFACE_ARDUINO_DMA
#endif
#if !defined(SPI_INTERFACE_ARDUINO_DMA_MIN_SIZE)
#  define SPI_INTERFACE_ARDUINO_DMA_MIN_SIZE  32u
#endif
#if !defined(SPI_INTERFACE_ARDUINO_DUE_DMA_TX_CHANNEL)
#  define SPI_INTERFACE_ARDUINO_DUE_DMA_TX_CHANNEL  4u
#endif
#if !defined(SPI_INTERFACE_ARDUINO_DUE_DMA_RX_CHANNEL)
#  define SPI_INTERFACE_ARDUINO_DUE_DMA_RX_CHANNEL  5u
#endif
#if !defined(SPI_INTERFACE_ARDUINO_DUE_DMA_BLOCK)
#  define SPI_INTERFACE_ARDUINO_DUE_DMA_BLOCK  4092u
#endif
//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Helpers
//********************************************************************************************************************

#ifdef SPI_INTERFACE_ARDUINO_SLEW_LIMIT
//! Set the output speed (slew rate) of a pin of the GIGA R1 (STM32H7): the SPI peripheral sets it to very high
static void LimitPinSlew(const pin_size_t arduinoPin)
{
  const PinName Name = digitalPinToPinName(arduinoPin);
  GPIO_TypeDef* const Port = (GPIO_TypeDef*)(GPIOA_BASE + 0x400u * (uint32_t)STM_PORT(Name));
  const uint32_t Shift = 2u * (uint32_t)STM_PIN(Name);
  const uint32_t Speed = (Port->OSPEEDR >> Shift) & 3u;
  if (Speed != (uint32_t)SPI_INTERFACE_ARDUINO_SLEW_SPEED)
    Port->OSPEEDR = (Port->OSPEEDR & ~(3u << Shift)) | ((uint32_t)SPI_INTERFACE_ARDUINO_SLEW_SPEED << Shift);
}
//! Limit the slew rate of the SCK and MOSI pins of the SPI object. The core configures the pins at the first transfer (not at begin()), so this is called after each transfer: it reads the register and writes it only if needed
static void LimitSpiSlew(const SPIClass* const pSPI)
{
  if (pSPI == &SPI1)      { LimitPinSlew(PIN_SPI_SCK1); LimitPinSlew(PIN_SPI_MOSI1); }       // The pins of the SPI object (SCK and MOSI are outputs)
  else if (pSPI == &SPI)  { LimitPinSlew(PIN_SPI_SCK);  LimitPinSlew(PIN_SPI_MOSI);  }
}
#endif

//! The SPI object of the interface: the pointer set by the application, or the default SPI object
static inline SPIClass* SpiClassOf(const SPI_Interface *pIntDev)
{
  return (pIntDev->pSPIclass != NULL) ? static_cast<SPIClass*>(pIntDev->pSPIclass) : &SPI;
}

//! The SPI_MODE0..3 of the core: their values are not 0..3 on every core (on the Due SPI_MODE0 is 0x02, on AVR SPI_MODE1 is 0x04...), so the mode is mapped, never passed as is
static inline uint8_t CoreSpiMode(uint8_t mode)
{
  switch (mode)
  {
    case 1:  return SPI_MODE1;
    case 2:  return SPI_MODE2;
    case 3:  return SPI_MODE3;
    default: return SPI_MODE0;
  }
}

//-----------------------------------------------------------------------------
// Interrupts: the state they had is saved and restored (not simply re-enabled: the caller may have disabled them)
//-----------------------------------------------------------------------------
#if defined(ARDUINO_ARCH_ESP32)
typedef uint32_t IrqState;
static inline IrqState IrqSave(void) { taskDISABLE_INTERRUPTS(); return 0u; }
static inline void IrqRestore(IrqState) { taskENABLE_INTERRUPTS(); }
#elif defined(SPI_INTERFACE_ARDUINO_PRIMASK) || defined(ARDUINO_ARCH_SAM) || defined(ARDUINO_ARCH_SAMD) || defined(ARDUINO_ARCH_MBED) || defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ARCH_NRF52)
typedef uint32_t IrqState;                                                     // Cortex-M: PRIMASK (CMSIS)
static inline IrqState IrqSave(void) { const IrqState s = __get_PRIMASK(); __disable_irq(); return s; }
static inline void IrqRestore(IrqState s) { __set_PRIMASK(s); }
#elif defined(__AVR__)
typedef uint8_t IrqState;
static inline IrqState IrqSave(void) { const IrqState s = SREG; cli(); return s; }
static inline void IrqRestore(IrqState s) { SREG = s; }
#else
typedef uint8_t IrqState;                                                      // Unknown core: the previous state cannot be read, the interrupts are enabled at the end
static inline IrqState IrqSave(void) { noInterrupts(); return 0u; }
static inline void IrqRestore(IrqState) { interrupts(); }
#endif
static bool     IrqBlocked = false;   // The interrupts are disabled by this file (up to the packet that terminates the transfer)
static IrqState IrqSaved   = 0;       // State of the interrupts before they were disabled

//-----------------------------------------------------------------------------
// Software SPI pins: direct PIO access on the SAM cores, digitalWrite()/digitalRead() on the others
//-----------------------------------------------------------------------------
#if defined(ARDUINO_ARCH_SAM)
struct SoftPin { Pio* Port; uint32_t Mask; };
static inline SoftPin SoftPinOf(uint8_t pin)
{
  SoftPin p;
  if (pin == SPI_PIN_NOT_USED) { p.Port = NULL; p.Mask = 0u; }
  else                         { p.Port = g_APinDescription[pin].pPort; p.Mask = g_APinDescription[pin].ulPin; }
  return p;
}
static inline void SoftPinSet(const SoftPin& p, bool high) { if (p.Port != NULL) { if (high) p.Port->PIO_SODR = p.Mask; else p.Port->PIO_CODR = p.Mask; } }
static inline bool SoftPinGet(const SoftPin& p) { return (p.Port != NULL) && ((p.Port->PIO_PDSR & p.Mask) != 0u); }
#else
struct SoftPin { uint8_t Pin; };
static inline SoftPin SoftPinOf(uint8_t pin) { SoftPin p; p.Pin = pin; return p; }
static inline void SoftPinSet(const SoftPin& p, bool high) { if (p.Pin != SPI_PIN_NOT_USED) digitalWrite(p.Pin, high ? HIGH : LOW); }
static inline bool SoftPinGet(const SoftPin& p) { return (p.Pin != SPI_PIN_NOT_USED) && (digitalRead(p.Pin) != LOW); }
#endif

//! Software SPI bus: the pins, the mode and the half period delay
struct SoftSpi
{
  SoftPin Sck, Miso, Mosi;
  bool IdleHigh;    // CPOL
  bool Cpha;        // CPHA
  bool Lsb;         // LSB first
  uint32_t HalfIter; // Wait at each clock edge, in iterations of the calibrated wait loop (0 = none)
  bool SingleWait;   // The wait is made once per bit (after the data), not twice: for the clocks between the two limits of the code (the wait has a fixed cost)
  uint32_t HalfUs;   // Wait at each clock edge, in microseconds, when the wait loop is not calibrated (0 = none)
};

//! Wait loop: its speed is measured by SoftCalibrateWait(). volatile: the compiler shall not remove it
static inline void SoftWaitLoop(uint32_t iterations)
{
#ifdef SPI_INTERFACE_ARDUINO_WAIT_LOOP
  SPI_INTERFACE_ARDUINO_WAIT_LOOP(iterations);
#else
  for (volatile uint32_t i = iterations; i != 0u; --i) { }
#endif
}
static inline void SoftDelay(const SoftSpi& s) { if (s.HalfIter != 0u) SoftWaitLoop(s.HalfIter); else if (s.HalfUs != 0u) delayMicroseconds(s.HalfUs); }

//! One byte. Leading edge = the edge that leaves the idle level of the clock. CPHA = 0: data set before the leading edge and sampled on it, CPHA = 1: data set on the leading edge and sampled on the trailing one
static uint8_t SoftSpiByte(const SoftSpi& s, uint8_t tx)
{
  uint8_t rx = 0;
  const bool WaitA = (s.HalfIter | s.HalfUs) != 0u;                   // At full speed the waits are skipped: they would slow the bits down
  const bool WaitB = WaitA && !s.SingleWait;
  for (uint8_t bit = 0; bit < 8; ++bit)
  {
    const bool out = s.Lsb ? ((tx & 0x01u) != 0u) : ((tx & 0x80u) != 0u);
    if (s.Lsb) tx = (uint8_t)(tx >> 1); else tx = (uint8_t)(tx << 1);
    bool in;
    if (!s.Cpha)
    {
      SoftPinSet(s.Mosi, out); if (WaitA) SoftDelay(s);
      SoftPinSet(s.Sck, !s.IdleHigh);                                 // Leading edge
      in = SoftPinGet(s.Miso); if (WaitB) SoftDelay(s);
      SoftPinSet(s.Sck, s.IdleHigh);                                  // Trailing edge
    }
    else
    {
      SoftPinSet(s.Sck, !s.IdleHigh);                                 // Leading edge
      SoftPinSet(s.Mosi, out); if (WaitA) SoftDelay(s);
      SoftPinSet(s.Sck, s.IdleHigh);                                  // Trailing edge
      in = SoftPinGet(s.Miso); if (WaitB) SoftDelay(s);
    }
    if (s.Lsb) rx = (uint8_t)(rx | ((in ? 1u : 0u) << bit)); else rx = (uint8_t)((rx << 1) | (in ? 1u : 0u));
  }
  return rx;
}

//-----------------------------------------------------------------------------
// Calibration of the clock of the software SPI
//-----------------------------------------------------------------------------
static uint32_t SoftIterX16 = 0u;                      //!< Iterations of the wait loop per microsecond x 16 (0 = not calibrated)
static uint32_t SoftOvhX16[4] = { 0u, 0u, 0u, 0u };    //!< Time of one bit on the path with 2 waits, without the time of the waits, in microseconds x 16, for each SPI mode (0 = not calibrated)
static uint32_t SoftOvh1X16[4] = { 0u, 0u, 0u, 0u };   //!< The same on the path with a single wait per bit

//! Measure the speed of the wait loop (the smallest of 3 measures: an interrupt only makes a measure longer)
static void SoftCalibrateWait(void)
{
  if (SoftIterX16 != 0u) return;
  const uint32_t Loops = 20000u;
  uint32_t Best = 0xFFFFFFFFu;
  for (uint8_t k = 0; k < 3u; ++k) { const uint32_t t0 = micros(); SoftWaitLoop(Loops); const uint32_t dt = micros() - t0; if (dt < Best) Best = dt; }
  if (Best >= 100u) SoftIterX16 = (uint32_t)(((uint64_t)Loops * 16u) / Best);
}

//! Measure the time of one bit of the mode, without the waits but on the path that has them (the time of a wait of one iteration is subtracted): 64 bits are clocked, with the
//! chip select high (the devices do not listen). The path with 2 waits per bit and the path with a single wait are measured. SoftCalibrateWait() must have been done
static uint32_t SoftMeasureBit(const SoftSpi& Bus, uint32_t waitsPerBit)
{
  SoftSpi Timed = Bus; Timed.HalfIter = 1u; Timed.HalfUs = 0u; Timed.SingleWait = (waitsPerBit == 1u);
  uint32_t Best = 0xFFFFFFFFu;
  for (uint8_t k = 0; k < 3u; ++k) { const uint32_t t0 = micros(); for (uint8_t b = 0; b < 8u; ++b) (void)SoftSpiByte(Timed, 0x00u); const uint32_t dt = micros() - t0; if (dt < Best) Best = dt; }
  if (Best < 50u) return 0u;
  const uint32_t BitX16 = (uint32_t)(((uint64_t)Best * 16u) / 64u);
  const uint32_t WaitsX16 = (waitsPerBit * 256u) / SoftIterX16;  // waitsPerBit waits of one iteration: waitsPerBit / (iterations per us), x 16
  return (BitX16 > WaitsX16) ? (BitX16 - WaitsX16) : BitX16;
}
static void SoftCalibrateBits(const SoftSpi& Bus, uint8_t mode)
{
  if ((SoftOvhX16[mode & 3u] != 0u) || (SoftIterX16 == 0u)) return;
  SoftOvh1X16[mode & 3u] = SoftMeasureBit(Bus, 1u);
  SoftOvhX16[mode & 3u]  = SoftMeasureBit(Bus, 2u);
}

#ifdef SPI_INTERFACE_ARDUINO_TEST
void SpiInterfaceArduino_ForgetCalibration(void) { SoftIterX16 = 0u; for (int i = 0; i < 4; ++i) SoftOvhX16[i] = SoftOvh1X16[i] = 0u; IrqBlocked = false; }   // Host test only
#endif

//! Wait of the bits so that they last 1/clockHz. Two waits per bit: (period - time of the bit) / 2 each. Between the two limits of the code (the wait has a fixed cost) a single wait
//! per bit: period - time of the bit. Returns the iterations of the wait loop (0 = as fast as the code can do, the clock may then be above the request: never below what is possible)
static uint32_t SoftHalfIterations(uint32_t clockHz, uint32_t bit2X16, uint32_t bit1X16, uint32_t iterX16, bool* pSingle)
{
  const uint32_t PeriodX16 = (uint32_t)(16000000ull / clockHz);
  *pSingle = false;
  if ((bit2X16 == 0u) || (bit1X16 == 0u) || (iterX16 == 0u)) return 0u;
  if (PeriodX16 > bit2X16) return (uint32_t)(((uint64_t)((PeriodX16 - bit2X16) / 2u) * iterX16) >> 8);
  if (PeriodX16 > bit1X16) { *pSingle = true; return (uint32_t)(((uint64_t)(PeriodX16 - bit1X16) * iterX16) >> 8); }
  return 0u;
}
//-----------------------------------------------------------------------------





//********************************************************************************************************************
// SPI Interface initialization implementation
//********************************************************************************************************************

//! Common part of the initialization of the hardware and software SPI
static eERRORRESULT InitCommon(SPI_Interface *pIntDev, uint8_t chipSelect, eSPIInterface_Mode mode, const uint32_t sckFreq)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR__SPI_PARAMETER_ERROR;
#endif
  if (SPI_PIN_COUNT_GET(mode) != 1u) return ERR__NOT_SUPPORTED;  // Only the standard SPI (one MOSI and one MISO): no 3-wire, dual or quad
  if (sckFreq == 0u) return ERR__SPI_FREQUENCY_ERROR;

  pIntDev->ClockHz  = sckFreq;
  pIntDev->Mode     = (uint8_t)SPI_MODE_GET(mode);
  pIntDev->LsbFirst = SPI_IS_LSB_FIRST(mode);

  pinMode(chipSelect, OUTPUT);                                   // The chip select is a normal pin driven by the transfer function
  digitalWrite(chipSelect, HIGH);
  return ERR_NONE;
}

//=============================================================================
// Function for SPI driver initialization with Arduino
//=============================================================================
eERRORRESULT Interface_SPIinit(SPI_Interface *pIntDev, uint8_t chipSelect, eSPIInterface_Mode mode, const uint32_t sckFreq)
{
  const eERRORRESULT Error = InitCommon(pIntDev, chipSelect, mode, sckFreq);
  if (Error != ERR_NONE) return Error;
  SPIClass* const pSPI = SpiClassOf(pIntDev);
  pSPI->begin();
#ifdef SPI_INTERFACE_ARDUINO_SLEW_LIMIT
  LimitSpiSlew(pSPI);
#endif
  pinMode(chipSelect, OUTPUT);                                   // The chip select is a normal pin driven by the transfers. It is configured after begin(): the SPI library of the Due
  digitalWrite(chipSelect, HIGH);                                // gives the pin 10 (its default chip select) to the SPI controller when begin() is called
  return ERR_NONE;
}

//=============================================================================
// Function for software SPI driver initialization with Arduino
//=============================================================================
eERRORRESULT Interface_SoftSPIinit(SPI_Interface *pIntDev, uint8_t chipSelect, eSPIInterface_Mode mode, const uint32_t sckFreq)
{
  const eERRORRESULT Error = InitCommon(pIntDev, chipSelect, mode, sckFreq);
  if (Error != ERR_NONE) return Error;
  if (pIntDev->SckPin == SPI_PIN_NOT_USED) return ERR__SPI_PARAMETER_ERROR;     // The clock is needed

  pinMode(pIntDev->SckPin, OUTPUT); digitalWrite(pIntDev->SckPin, (pIntDev->Mode & 0x2u) ? HIGH : LOW);   // Idle level = CPOL
  if (pIntDev->MosiPin != SPI_PIN_NOT_USED) { pinMode(pIntDev->MosiPin, OUTPUT); digitalWrite(pIntDev->MosiPin, LOW); }
  if (pIntDev->MisoPin != SPI_PIN_NOT_USED) pinMode(pIntDev->MisoPin, INPUT);
  SoftCalibrateWait();                                                          // Calibration of the clock (the first time only): the chip select is high
  SoftSpi Bus;
  Bus.Sck = SoftPinOf(pIntDev->SckPin); Bus.Miso = SoftPinOf(pIntDev->MisoPin); Bus.Mosi = SoftPinOf(pIntDev->MosiPin);
  Bus.IdleHigh = (pIntDev->Mode & 0x2u) != 0u; Bus.Cpha = (pIntDev->Mode & 0x1u) != 0u; Bus.Lsb = pIntDev->LsbFirst; Bus.HalfIter = 0u; Bus.HalfUs = 0u; Bus.SingleWait = false;
  SoftCalibrateBits(Bus, pIntDev->Mode);
  return ERR_NONE;
}
//-----------------------------------------------------------------------------





//********************************************************************************************************************
// SPI Interface transfer implementation
//********************************************************************************************************************

//! Exchange bytes with the processor, with the hardware SPI object or the software SPI (pSoft if not NULL). pTx NULL: the dummy byte is sent. pRx NULL: nothing is stored
static void ExchangeBytes(SPIClass* pSPI, const SoftSpi* pSoft, const uint8_t* pTx, uint8_t* pRx, size_t size, uint8_t dummy)
{
  if (pSoft != NULL)
  {
    for (size_t zIdx = 0; zIdx < size; ++zIdx)
    {
      const uint8_t RxValue = SoftSpiByte(*pSoft, (pTx != NULL) ? pTx[zIdx] : dummy);
      if (pRx != NULL) pRx[zIdx] = RxValue;
    }
  }
  else
  {
#ifdef SPI_INTERFACE_ARDUINO_BLOCK_TRANSFER
    uint8_t Block[SPI_INTERFACE_ARDUINO_BLOCK_SIZE];              // SPIClass::transfer(buf, n) works in place: the bytes sent are replaced by the bytes received
    for (size_t Done = 0; Done < size; )
    {
      const size_t Count = ((size - Done) > sizeof(Block)) ? sizeof(Block) : (size - Done);
      for (size_t zIdx = 0; zIdx < Count; ++zIdx) Block[zIdx] = (pTx != NULL) ? pTx[Done + zIdx] : dummy;
      pSPI->transfer(Block, Count);
      if (pRx != NULL) memcpy(&pRx[Done], Block, Count);
      Done += Count;
    }
#else
    for (size_t zIdx = 0; zIdx < size; ++zIdx)
    {
      const uint8_t RxValue = pSPI->transfer((pTx != NULL) ? pTx[zIdx] : dummy);
      if (pRx != NULL) pRx[zIdx] = RxValue;
    }
#endif
  }
}

//********************************************************************************************************************
// Non-blocking transfers with the DMA
//********************************************************************************************************************
#ifdef SPI_INTERFACE_ARDUINO_DMA
/* The part common to the boards: state of the transfers, chip select, blocks, bytes that the DMA cannot receive. Each board gives six functions (the "port"):
 *   DmaPortIndex()   number of the DMA of a SPI object (-1: no DMA for it)
 *   DmaPortReady()   the DMA channels are not used by something else
 *   DmaPortReaches() the DMA can access a buffer
 *   DmaPortStart()   start a block (the SPI object is configured by beginTransaction() before)
 *   DmaPortState()   0 = in progress, 1 = finished, -1 = error
 *   DmaPortStop()    stop the block and give the SPI back as it was
 * and the constants DMA_PORT_COUNT (DMAs), DMA_PORT_BLOCK (bytes of a block at most) and DMA_PORT_RX_ALIGN (alignment of the buffers received by the DMA) */

//-----------------------------------------------------------------------------
#if defined(SPI_INTERFACE_ARDUINO_DMA_MOCK) // Host test: the port is given by the test
#  define DMA_PORT_COUNT     ( 2 )
#  define DMA_PORT_BLOCK     ( 64u )
#  define DMA_PORT_RX_ALIGN  ( 32u )
#  define DMA_PORT_LSB_FIRST ( true )
int  DmaPortIndex(const SPIClass* pSPI);
bool DmaPortReady(int port);
bool DmaPortReaches(const void* data, size_t size, bool isWrite);
void DmaPortStart(int port, const uint8_t* txData, uint8_t* rxData, uint8_t dummy, size_t size);
int  DmaPortState(int port);
void DmaPortStop(int port, uint8_t* rxData, size_t size);

//-----------------------------------------------------------------------------
#elif defined(ARDUINO_GIGA) // STM32H747: DMA2, one pair of streams per SPI. SPI = SPI1 of the STM32 (ICSP header), SPI1 = SPI5 of the STM32 (D11 to D13)
#  define DMA_PORT_COUNT     ( 2 )
#  define DMA_PORT_BLOCK     ( 65504u )   // The counters of the SPI and of the DMA are 16 bits, a multiple of 32 keeps the blocks on the lines of the cache
#  define DMA_PORT_RX_ALIGN  ( 32u )      // Line of the data cache of the Cortex-M7
#  define DMA_PORT_LSB_FIRST ( true )     // The bit order is the one of the SPI registers, as for the blocking transfers
#  define DMA_PORT_SPI_FLAGS ( SPI_IFCR_EOTC | SPI_IFCR_TXTFC | SPI_IFCR_UDRC | SPI_IFCR_OVRC | SPI_IFCR_CRCEC | SPI_IFCR_TIFREC | SPI_IFCR_MODFC | SPI_IFCR_SUSPC )

struct DmaPortHardware
{
  uint32_t SpiBase;
  DMA_Stream_TypeDef* TxStream; DMA_Stream_TypeDef* RxStream;
  DMAMUX_Channel_TypeDef* TxMux; DMAMUX_Channel_TypeDef* RxMux;
  uint32_t TxRequest, RxRequest;
  uint8_t TxShift, RxShift;               // Position of the flags of the streams 4 to 7 in DMA2->HISR and HIFCR
};

static const DmaPortHardware DmaHardware[DMA_PORT_COUNT] =
{
  { SPI1_BASE, DMA2_Stream4, DMA2_Stream5, DMAMUX1_Channel12, DMAMUX1_Channel13, DMA_REQUEST_SPI1_TX, DMA_REQUEST_SPI1_RX,  0u,  6u }, // Arduino SPI
  { SPI5_BASE, DMA2_Stream6, DMA2_Stream7, DMAMUX1_Channel14, DMAMUX1_Channel15, DMA_REQUEST_SPI5_TX, DMA_REQUEST_SPI5_RX, 16u, 22u }, // Arduino SPI1
};
static struct { uint32_t CR1, CR2, CFG1, CFG2; } DmaSavedSpi[DMA_PORT_COUNT];
static uint8_t DmaDummyByte[DMA_PORT_COUNT][32] __attribute__((aligned(32))); // Byte sent by a read: alone on its line of the cache
static uint8_t DmaSinkByte[DMA_PORT_COUNT][32] __attribute__((aligned(32)));  // Where the bytes received during a write go

//! Data cache of the Cortex-M7 (nothing on the Cortex-M4): the lines that hold the buffer
static inline void DmaCache(const void* data, size_t size, bool invalidate)
{
#if defined(__DCACHE_PRESENT) && (__DCACHE_PRESENT == 1U)
  const uint32_t Start = (uint32_t)data & ~31u;
  const int32_t Length = (int32_t)(((uint32_t)data + size) - Start);
  if (invalidate) SCB_CleanInvalidateDCache_by_Addr((uint32_t*)Start, Length); else SCB_CleanDCache_by_Addr((uint32_t*)Start, Length);
#else
  (void)data; (void)size; (void)invalidate;
#endif
}

static int DmaPortIndex(const SPIClass* pSPI)
{
  if (pSPI == &SPI)  return 0;
  if (pSPI == &SPI1) return 1;
  return -1;
}

//! A stream is free if it is stopped and if its request multiplexer has not been given to another peripheral (by another library)
static bool DmaStreamFree(const DMA_Stream_TypeDef* stream, const DMAMUX_Channel_TypeDef* mux, uint32_t request)
{
  const uint32_t Request = mux->CCR & DMAMUX_CxCR_DMAREQ_ID;
  return ((stream->CR & DMA_SxCR_EN) == 0u) && ((Request == 0u) || (Request == request));
}

static bool DmaPortReady(int port)
{
  const DmaPortHardware& Hw = DmaHardware[port];
  RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
  (void)RCC->AHB1ENR;
  return DmaStreamFree(Hw.TxStream, Hw.TxMux, Hw.TxRequest) && DmaStreamFree(Hw.RxStream, Hw.RxMux, Hw.RxRequest);
}

static bool DmaPortReaches(const void* data, size_t size, bool isWrite)
{
  const uint32_t Start = (uint32_t)data, End = Start + (uint32_t)size;
  if (Start < 0x00010000u) return false;                                       // ITCM
  if ((Start < 0x20020000u) && (End > 0x20000000u)) return false;              // DTCM: the DMA1 and DMA2 cannot access it
  if (isWrite && (Start >= 0x08000000u) && (Start < 0x08200000u)) return false; // Nothing can be received in the flash
  return true;
}

//! Stop the SPI: a master transfer in progress (the library lets it run) is suspended first
static void DmaSpiDisable(SPI_TypeDef* spi)
{
  if ((spi->CR1 & SPI_CR1_SPE) == 0u) return;
  if ((spi->CR1 & SPI_CR1_CSTART) != 0u)
  {
    spi->CR1 |= SPI_CR1_CSUSP;
    const uint32_t Start = millis();
    while (((spi->CR1 & SPI_CR1_CSTART) != 0u) && ((millis() - Start) < 10u)) { }
  }
  spi->CR1 &= ~SPI_CR1_SPE;
}

static void DmaStreamSet(DMA_Stream_TypeDef* stream, DMAMUX_Channel_TypeDef* mux, uint32_t request, uint32_t flagsShift, uint32_t peripheral, uint32_t memory, size_t size, uint32_t config)
{
  stream->CR = 0u;
  while ((stream->CR & DMA_SxCR_EN) != 0u) { }
  DMA2->HIFCR = 0x3Du << flagsShift;
  mux->CCR     = request;
  stream->PAR  = peripheral;
  stream->M0AR = memory;
  stream->NDTR = (uint32_t)size;
  stream->FCR  = 0u;                                                           // Direct mode, bytes
  stream->CR   = config;
}

static void DmaPortStart(int port, const uint8_t* txData, uint8_t* rxData, uint8_t dummy, size_t size)
{
  const DmaPortHardware& Hw = DmaHardware[port];
  SPI_TypeDef* const Spi = (SPI_TypeDef*)Hw.SpiBase;
  DmaDummyByte[port][0] = dummy;
  if (txData == NULL) DmaCache(&DmaDummyByte[port][0], 1u, false); else DmaCache(txData, size, false); // The DMA reads the memory
  if (rxData != NULL) DmaCache(rxData, size, true);                            // No line of the buffer shall be written back over the data received

  DmaSavedSpi[port].CR1 = Spi->CR1; DmaSavedSpi[port].CR2 = Spi->CR2; DmaSavedSpi[port].CFG1 = Spi->CFG1; DmaSavedSpi[port].CFG2 = Spi->CFG2;
  DmaSpiDisable(Spi);
  Spi->IFCR = DMA_PORT_SPI_FLAGS;
  DmaStreamSet(Hw.RxStream, Hw.RxMux, Hw.RxRequest, Hw.RxShift, (uint32_t)&Spi->RXDR, (uint32_t)((rxData != NULL) ? rxData : &DmaSinkByte[port][0]), size,
               DMA_SxCR_PL | ((rxData != NULL) ? DMA_SxCR_MINC : 0u));         // Reception first (very high priority)
  DmaStreamSet(Hw.TxStream, Hw.TxMux, Hw.TxRequest, Hw.TxShift, (uint32_t)&Spi->TXDR, (uint32_t)((txData != NULL) ? txData : &DmaDummyByte[port][0]), size,
               DMA_SxCR_PL_1 | DMA_SxCR_DIR_0 | ((txData != NULL) ? DMA_SxCR_MINC : 0u));

  // Sequence of the reference manual (RM0399): reception request, streams, transmission request, SPI enabled, master started
  Spi->CFG2 = (DmaSavedSpi[port].CFG2 & ~SPI_CFG2_COMM) | SPI_CFG2_AFCNTR;     // Full duplex. AFCNTR: the pins stay driven while the SPI is disabled
  Spi->CR2  = (uint32_t)size;
  Spi->CFG1 = (DmaSavedSpi[port].CFG1 & ~SPI_CFG1_TXDMAEN) | SPI_CFG1_RXDMAEN;
  __DSB();
  Hw.RxStream->CR |= DMA_SxCR_EN;
  Hw.TxStream->CR |= DMA_SxCR_EN;
  Spi->CFG1 |= SPI_CFG1_TXDMAEN;
  Spi->CR1 = (DmaSavedSpi[port].CR1 & ~(SPI_CR1_CSTART | SPI_CR1_CSUSP)) | SPI_CR1_SPE;
  Spi->CR1 |= SPI_CR1_CSTART;
}

static int DmaPortState(int port)
{
  const DmaPortHardware& Hw = DmaHardware[port];
  const SPI_TypeDef* const Spi = (const SPI_TypeDef*)Hw.SpiBase;
  const uint32_t Status = Spi->SR;
  const uint32_t Flags = DMA2->HISR;
  if ((((Flags >> Hw.TxShift) | (Flags >> Hw.RxShift)) & 0x0Cu) != 0u) return -1; // Transfer error or direct mode error of a stream
  if ((Status & (SPI_SR_OVR | SPI_SR_MODF)) != 0u) return -1;
  return (((Status & SPI_SR_EOT) != 0u) && (Hw.RxStream->NDTR == 0u)) ? 1 : 0;
}

static void DmaPortStop(int port, uint8_t* rxData, size_t size)
{
  const DmaPortHardware& Hw = DmaHardware[port];
  SPI_TypeDef* const Spi = (SPI_TypeDef*)Hw.SpiBase;
  Hw.TxStream->CR &= ~DMA_SxCR_EN;
  Hw.RxStream->CR &= ~DMA_SxCR_EN;
  while (((Hw.TxStream->CR | Hw.RxStream->CR) & DMA_SxCR_EN) != 0u) { }
  DMA2->HIFCR = (0x3Du << Hw.TxShift) | (0x3Du << Hw.RxShift);
  DmaSpiDisable(Spi);
  Spi->IFCR = DMA_PORT_SPI_FLAGS;
  Spi->CFG1 = DmaSavedSpi[port].CFG1;
  Spi->CFG2 = DmaSavedSpi[port].CFG2 | SPI_CFG2_AFCNTR;
  Spi->CR2  = DmaSavedSpi[port].CR2;
  Spi->CR1  = DmaSavedSpi[port].CR1 & ~(SPI_CR1_CSTART | SPI_CR1_CSUSP | SPI_CR1_SPE);
  if ((DmaSavedSpi[port].CR1 & SPI_CR1_SPE) != 0u)
  {
    Spi->CR1 |= SPI_CR1_SPE;
    if ((DmaSavedSpi[port].CR1 & SPI_CR1_CSTART) != 0u) Spi->CR1 |= SPI_CR1_CSTART;
  }
  if (rxData != NULL) DmaCache(rxData, size, true);                            // The processor reads the memory again
}

//-----------------------------------------------------------------------------
#else // Arduino Due: SPI0 with two channels of the DMA controller (DMAC) of the SAM3X
#  define DMA_PORT_COUNT     ( 1 )
#  define DMA_PORT_BLOCK     ( SPI_INTERFACE_ARDUINO_DUE_DMA_BLOCK )
#  define DMA_PORT_RX_ALIGN  ( 1u )       // No data cache
#  define DMA_PORT_LSB_FIRST ( false )    // The library reverses the bits by software: a LSB first transfer is made blocking
#  define DMA_PORT_SPI_TX_ID ( 1u )       // Hardware handshaking interfaces of the SPI0
#  define DMA_PORT_SPI_RX_ID ( 2u )
#  define DMA_PORT_TX        ( SPI_INTERFACE_ARDUINO_DUE_DMA_TX_CHANNEL )
#  define DMA_PORT_RX        ( SPI_INTERFACE_ARDUINO_DUE_DMA_RX_CHANNEL )
#  define DMA_PORT_CHANNELS  ( (DMAC_CHSR_ENA0 << DMA_PORT_TX) | (DMAC_CHSR_ENA0 << DMA_PORT_RX) )

static uint32_t DmaSavedMR;
static volatile uint8_t DmaDummyByte, DmaSinkByte;

static int DmaPortIndex(const SPIClass* pSPI) { return (pSPI == &SPI) ? 0 : -1; }

static bool DmaPortReady(int)
{
  pmc_enable_periph_clk(ID_DMAC);
  DMAC->DMAC_EN = DMAC_EN_ENABLE;
  return (DMAC->DMAC_CHSR & DMA_PORT_CHANNELS) == 0u;
}

static bool DmaPortReaches(const void* data, size_t, bool) { return (uint32_t)data >= 0x20000000u; } // SRAM only: a source in the flash is sent blocking

static void DmaPortStart(int, const uint8_t* txData, uint8_t* rxData, uint8_t dummy, size_t size)
{
  while ((SPI0->SPI_SR & SPI_SR_TXEMPTY) == 0u) { }
  (void)SPI0->SPI_RDR; (void)SPI0->SPI_SR;                                     // No byte left from before
  // The library selects the peripheral in each data written (variable peripheral select): the DMA writes bytes, so the peripheral is fixed during the transfer
  DmaSavedMR = SPI0->SPI_MR;
  SPI0->SPI_MR = (DmaSavedMR & ~(SPI_MR_PS | SPI_MR_PCS_Msk)) | SPI_PCS(BOARD_PIN_TO_SPI_CHANNEL(BOARD_SPI_DEFAULT_SS));
  DmaDummyByte = dummy;
  DMAC->DMAC_CHDR = (DMAC_CHDR_DIS0 << DMA_PORT_TX) | (DMAC_CHDR_DIS0 << DMA_PORT_RX);

  DmacCh_num* const Rx = &DMAC->DMAC_CH_NUM[DMA_PORT_RX];
  Rx->DMAC_SADDR = (uint32_t)&SPI0->SPI_RDR;
  Rx->DMAC_DADDR = (rxData != NULL) ? (uint32_t)rxData : (uint32_t)&DmaSinkByte;
  Rx->DMAC_DSCR  = 0u;
  Rx->DMAC_CTRLA = (uint32_t)size | DMAC_CTRLA_SRC_WIDTH_BYTE | DMAC_CTRLA_DST_WIDTH_BYTE;
  Rx->DMAC_CTRLB = DMAC_CTRLB_SRC_DSCR | DMAC_CTRLB_DST_DSCR | DMAC_CTRLB_FC_PER2MEM_DMA_FC | DMAC_CTRLB_SRC_INCR_FIXED | ((rxData != NULL) ? DMAC_CTRLB_DST_INCR_INCREMENTING : DMAC_CTRLB_DST_INCR_FIXED);
  Rx->DMAC_CFG   = DMAC_CFG_SRC_PER(DMA_PORT_SPI_RX_ID) | DMAC_CFG_SRC_H2SEL | DMAC_CFG_SOD | DMAC_CFG_FIFOCFG_ASAP_CFG;

  DmacCh_num* const Tx = &DMAC->DMAC_CH_NUM[DMA_PORT_TX];
  Tx->DMAC_SADDR = (txData != NULL) ? (uint32_t)txData : (uint32_t)&DmaDummyByte;
  Tx->DMAC_DADDR = (uint32_t)&SPI0->SPI_TDR;
  Tx->DMAC_DSCR  = 0u;
  Tx->DMAC_CTRLA = (uint32_t)size | DMAC_CTRLA_SRC_WIDTH_BYTE | DMAC_CTRLA_DST_WIDTH_BYTE;
  Tx->DMAC_CTRLB = DMAC_CTRLB_SRC_DSCR | DMAC_CTRLB_DST_DSCR | DMAC_CTRLB_FC_MEM2PER_DMA_FC | ((txData != NULL) ? DMAC_CTRLB_SRC_INCR_INCREMENTING : DMAC_CTRLB_SRC_INCR_FIXED) | DMAC_CTRLB_DST_INCR_FIXED;
  Tx->DMAC_CFG   = DMAC_CFG_DST_PER(DMA_PORT_SPI_TX_ID) | DMAC_CFG_DST_H2SEL | DMAC_CFG_SOD | DMAC_CFG_FIFOCFG_ALAP_CFG;
  __DSB();
  DMAC->DMAC_CHER = DMAC_CHER_ENA0 << DMA_PORT_RX;                             // Reception first
  DMAC->DMAC_CHER = DMAC_CHER_ENA0 << DMA_PORT_TX;
}

static int DmaPortState(int) { return ((DMAC->DMAC_CHSR & DMA_PORT_CHANNELS) == 0u) ? 1 : 0; } // A channel disables itself at the end of its buffer

static void DmaPortStop(int, uint8_t*, size_t)
{
  DMAC->DMAC_CHDR = (DMAC_CHDR_DIS0 << DMA_PORT_TX) | (DMAC_CHDR_DIS0 << DMA_PORT_RX);
  const uint32_t Start = millis();
  while (((SPI0->SPI_SR & SPI_SR_TXEMPTY) == 0u) && ((millis() - Start) < 10u)) { }
  (void)SPI0->SPI_RDR; (void)SPI0->SPI_SR;
  SPI0->SPI_MR = DmaSavedMR;
  __DSB();
}
#endif

//-----------------------------------------------------------------------------
//! State of the DMA of a SPI object
struct DmaTransferState
{
  bool Busy;                    //!< A transfer is in progress
  bool Terminate;               //!< Release the chip select at its end
  bool DriveChipSelect;
  uint8_t ChipSelect;
  uint8_t Dummy;
  uint8_t Number;               //!< Transaction number of the transfer in progress, or of the last one
  eERRORRESULT Result;          //!< Result of the last transfer
  SPIClass* pSPI;
  uint32_t ClockHz; bool LsbFirst; uint8_t DataMode;
  const uint8_t* Tx;            //!< Block in progress: data to send (NULL: the dummy byte)
  uint8_t* Rx;                  //!< Block in progress: where the data are received (NULL: nowhere)
  size_t Block, Remain;         //!< Bytes of the block in progress, bytes after it
  size_t Tail;                  //!< Bytes after the last block, exchanged by the processor (end of a read that does not fill a line of the cache)
  uint32_t StartMs, TimeoutMs;  //!< Of the block in progress
};
static DmaTransferState DmaStates[DMA_PORT_COUNT];
static uint8_t DmaLastNumber = 0; // Numbers 1 to 63, common to all the DMAs

static void DmaStartBlock(int port)
{
  DmaTransferState& S = DmaStates[port];
  S.TimeoutMs = 200u + (uint32_t)(((uint64_t)S.Block * 32000u) / S.ClockHz);  // 4 times the time of the bytes, plus 200 ms
  S.StartMs = millis();
  DmaPortStart(port, S.Tx, S.Rx, S.Dummy, S.Block);
}

//! State of the transfer in progress of a DMA: start the next block, or end the transfer
static eERRORRESULT DmaPoll(int port)
{
  DmaTransferState& S = DmaStates[port];
  if (!S.Busy) return S.Result;
  const int State = DmaPortState(port);
  if ((State == 0) && ((millis() - S.StartMs) <= S.TimeoutMs)) return ERR__SPI_BUSY;
  DmaPortStop(port, S.Rx, S.Block);
  S.Result = (State > 0) ? ERR_NONE : ERR__SPI_COMM_ERROR;
  if ((S.Result == ERR_NONE) && (S.Remain > 0u))                                // Next block, the chip select stays active
  {
    if (S.Tx != NULL) S.Tx += S.Block;
    if (S.Rx != NULL) S.Rx += S.Block;
    S.Block   = (S.Remain > DMA_PORT_BLOCK) ? DMA_PORT_BLOCK : S.Remain;
    S.Remain -= S.Block;
    DmaStartBlock(port);
    return ERR__SPI_BUSY;
  }
  if ((S.Result == ERR_NONE) && (S.Tail > 0u))                                  // The last bytes, with the settings of this transfer
  {
    S.pSPI->beginTransaction(SPISettings(S.ClockHz, (S.LsbFirst ? LSBFIRST : MSBFIRST), S.DataMode));
    ExchangeBytes(S.pSPI, NULL, (S.Tx != NULL) ? (S.Tx + S.Block) : NULL, (S.Rx != NULL) ? (S.Rx + S.Block) : NULL, S.Tail, S.Dummy);
    S.pSPI->endTransaction();
  }
  S.Busy = false;
  if (S.Terminate && S.DriveChipSelect) digitalWrite(S.ChipSelect, HIGH);
  return S.Result;
}

//! Start a transfer with the DMA. 'false' if it cannot be done with the DMA: nothing is done, the transfer is then made blocking
static bool DmaStart(const SPI_Interface *pIntDev, SPIClass* pSPI, int port, SPIInterface_Packet* const pPacketDesc)
{
  const uint16_t Config = pPacketDesc->Config.Value;
  const size_t Size = pPacketDesc->DataSize;
  const bool UseDummyByte = (SPI_USE_DUMMYBYTE_FOR_RECEIVE & Config) != 0u;
  const uint8_t* const pTx = UseDummyByte ? NULL : pPacketDesc->TxData;
  uint8_t* const pRx = pPacketDesc->RxData;
  if ((Size < SPI_INTERFACE_ARDUINO_DMA_MIN_SIZE) || SPI_IS_BLOCK_INTERRUPTS_ON_TRANSFER(Config) || IrqBlocked) return false;
  if (pIntDev->LsbFirst && !DMA_PORT_LSB_FIRST) return false;
  // A buffer received by the DMA shall start and end on a line of the cache: the bytes before and after are exchanged by the processor
  size_t Head = 0, Tail = 0;
  if (pRx != NULL)
  {
    Head = (size_t)((DMA_PORT_RX_ALIGN - ((uintptr_t)pRx % DMA_PORT_RX_ALIGN)) % DMA_PORT_RX_ALIGN);
    if (Head >= Size) return false;
    Tail = (Size - Head) % DMA_PORT_RX_ALIGN;
  }
  const size_t Middle = Size - Head - Tail;
  if (Middle == 0u) return false;
  if ((pTx != NULL) && !DmaPortReaches(pTx + Head, Middle, false)) return false;
  if ((pRx != NULL) && !DmaPortReaches(pRx + Head, Middle, true)) return false;
  if (!DmaPortReady(port)) return false;

  DmaTransferState& S = DmaStates[port];
  S.pSPI = pSPI;
  S.ClockHz = pIntDev->ClockHz;
  S.LsbFirst = pIntDev->LsbFirst;
  S.DataMode = CoreSpiMode(pIntDev->Mode);
  S.Terminate = pPacketDesc->Terminate;
  S.DriveChipSelect = !SPI_IS_NO_CHIP_SELECT(Config);
  S.ChipSelect = pPacketDesc->ChipSelect;
  S.Dummy = pPacketDesc->DummyByte;
  S.Tx = (pTx != NULL) ? (pTx + Head) : NULL;
  S.Rx = (pRx != NULL) ? (pRx + Head) : NULL;
  S.Block  = (Middle > DMA_PORT_BLOCK) ? DMA_PORT_BLOCK : Middle;
  S.Remain = Middle - S.Block;
  S.Tail = Tail;
  S.Result = ERR_NONE;
  S.Busy = true;
  DmaLastNumber = (uint8_t)((DmaLastNumber % SPI_TRANSACTION_NUMBER_Mask) + 1u);
  S.Number = DmaLastNumber;

  pSPI->beginTransaction(SPISettings(S.ClockHz, (S.LsbFirst ? LSBFIRST : MSBFIRST), S.DataMode));
#ifdef SPI_INTERFACE_ARDUINO_BLOCK_TRANSFER
  { uint8_t Nothing = 0; pSPI->transfer(&Nothing, 0); }                        // mbed: the peripheral and its pins are configured by the first transfer, even empty
#endif
#ifdef SPI_INTERFACE_ARDUINO_SLEW_LIMIT
  LimitSpiSlew(pSPI);
#endif
  if (S.DriveChipSelect) digitalWrite(S.ChipSelect, LOW);
  if (Head > 0u) ExchangeBytes(pSPI, NULL, pTx, pRx, Head, S.Dummy);
  DmaStartBlock(port);
  pSPI->endTransaction();
  pPacketDesc->Config.Value = (uint16_t)((Config & ~(SPI_TRANSACTION_NUMBER_Mask << SPI_TRANSACTION_NUMBER_Pos)) | SPI_TRANSACTION_NUMBER_SET(S.Number));
  return true;
}
#endif // #ifdef SPI_INTERFACE_ARDUINO_DMA

//! Is the packet a request of the state of a transfer (non-blocking, without data)?
static inline bool IsStateRequest(const SPIInterface_Packet* const pPacketDesc)
{
  return ((pPacketDesc->Config.Value & SPI_USE_NON_BLOCKING) != 0u) && (pPacketDesc->DataSize == 0u) && (pPacketDesc->TxData == NULL) && (pPacketDesc->RxData == NULL);
}
//-----------------------------------------------------------------------------




//! Common part of the transfers: chip select, interrupts, dummy byte. The bytes are exchanged by the hardware SPI object or by the software SPI (pSoft if not NULL)
static eERRORRESULT TransferCommon(SPI_Interface *pIntDev, SPIInterface_Packet* const pPacketDesc, const SoftSpi* pSoft)
{
#ifdef CHECK_NULL_PARAM
  if ((pIntDev == NULL) || (pPacketDesc == NULL)) return ERR__SPI_PARAMETER_ERROR;
#endif
  if (pIntDev->ClockHz == 0u) return ERR__SPI_CONFIG_ERROR;       // The init function has not been called
  if (IsStateRequest(pPacketDesc)) return ERR_NONE;               // Without DMA every transfer is finished when it returns
  SPIClass* const pSPI = SpiClassOf(pIntDev);
  const bool UseDummyByte = (SPI_USE_DUMMYBYTE_FOR_RECEIVE & pPacketDesc->Config.Value) != 0u;   // Receive: send the dummy byte. Else TxData holds the bytes to send
  const bool BlockInterrupts = SPI_IS_BLOCK_INTERRUPTS_ON_TRANSFER(pPacketDesc->Config.Value);
  const bool DriveChipSelect = !SPI_IS_NO_CHIP_SELECT(pPacketDesc->Config.Value);                // SPI_NO_CHIP_SELECT: the bus is clocked, the chip select is left as it is
  const uint8_t* const pTx = (UseDummyByte || (pPacketDesc->TxData == NULL)) ? NULL : pPacketDesc->TxData;

  if (pSoft == NULL) pSPI->beginTransaction(SPISettings(pIntDev->ClockHz, (pIntDev->LsbFirst ? LSBFIRST : MSBFIRST), CoreSpiMode(pIntDev->Mode)));
  //--- Disable interrupts: they stay disabled up to the packet that terminates the transfer (the previous state is saved) ---
  if (BlockInterrupts && !IrqBlocked) { IrqSaved = IrqSave(); IrqBlocked = true; }
  //--- SPI transfer ---
  if (DriveChipSelect) digitalWrite(pPacketDesc->ChipSelect, LOW); // Set CS at low level
  ExchangeBytes(pSPI, pSoft, pTx, pPacketDesc->RxData, pPacketDesc->DataSize, pPacketDesc->DummyByte);
  if (pPacketDesc->Terminate)
  {
    if (DriveChipSelect) digitalWrite(pPacketDesc->ChipSelect, HIGH); // Set CS at high level
    //--- Restore the interrupts to the state they had ---
    if (BlockInterrupts && IrqBlocked) { IrqBlocked = false; IrqRestore(IrqSaved); }
  }
  if (pSoft == NULL)
  {
    pSPI->endTransaction();
#ifdef SPI_INTERFACE_ARDUINO_SLEW_LIMIT
    LimitSpiSlew(pSPI);
#endif
  }
  return ERR_NONE;
}

//=============================================================================
// Function for SPI transfer with Arduino
//=============================================================================
eERRORRESULT Interface_SPItransfer(SPI_Interface *pIntDev, SPIInterface_Packet* const pPacketDesc)
{
#ifdef CHECK_NULL_PARAM
  if ((pIntDev == NULL) || (pPacketDesc == NULL)) return ERR__SPI_PARAMETER_ERROR;
#endif
#ifdef SPI_INTERFACE_ARDUINO_DMA
  SPIClass* const pSPI = SpiClassOf(pIntDev);
  const int Port = DmaPortIndex(pSPI);
  if (Port >= 0)
  {
    DmaTransferState& State = DmaStates[Port];
    if (IsStateRequest(pPacketDesc))                                          // State of a transaction. An older one than the last is finished
    {
      if (SPI_TRANSACTION_NUMBER_GET(pPacketDesc->Config.Value) != State.Number) return ERR_NONE;
      return DmaPoll(Port);
    }
    if (State.Busy)                                                           // The end of the transfer may not have been seen yet
    {
      (void)DmaPoll(Port);
      if (State.Busy) return ERR__SPI_OTHER_BUSY;
    }
    if (((pPacketDesc->Config.Value & SPI_USE_NON_BLOCKING) != 0u) && (pIntDev->ClockHz != 0u) && DmaStart(pIntDev, pSPI, Port, pPacketDesc)) return ERR__SPI_BUSY;
  }
#endif
  return TransferCommon(pIntDev, pPacketDesc, NULL);
}

//=============================================================================
// Function for software SPI transfer with Arduino
//=============================================================================
eERRORRESULT Interface_SoftSPItransfer(SPI_Interface *pIntDev, SPIInterface_Packet* const pPacketDesc)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR__SPI_PARAMETER_ERROR;
#endif
  SoftSpi Bus;
  Bus.Sck = SoftPinOf(pIntDev->SckPin); Bus.Miso = SoftPinOf(pIntDev->MisoPin); Bus.Mosi = SoftPinOf(pIntDev->MosiPin);
  Bus.IdleHigh = (pIntDev->Mode & 0x2u) != 0u;
  Bus.Cpha     = (pIntDev->Mode & 0x1u) != 0u;
  Bus.Lsb      = pIntDev->LsbFirst;
  Bus.HalfIter = 0u;
  Bus.HalfUs   = 0u;
  Bus.SingleWait = false;
  if (pIntDev->ClockHz != 0u)
  {
    const uint32_t Bit2X16 = SoftOvhX16[pIntDev->Mode & 3u], Bit1X16 = SoftOvh1X16[pIntDev->Mode & 3u];
    if ((SoftIterX16 != 0u) && (Bit2X16 != 0u) && (Bit1X16 != 0u))    // Calibrated: the waits make the bits last 1/ClockHz (the fastest clock is what the code can do)
      Bus.HalfIter = SoftHalfIterations(pIntDev->ClockHz, Bit2X16, Bit1X16, SoftIterX16, &Bus.SingleWait);
    else if (pIntDev->ClockHz < 400000u)                          // Not calibrated (micros() was not running at init): delayMicroseconds(), above 400 kHz as fast as possible
    {
      Bus.HalfUs = 500000u / pIntDev->ClockHz;
      if (Bus.HalfUs == 0u) Bus.HalfUs = 1u;
    }
  }
  return TransferCommon(pIntDev, pPacketDesc, &Bus);
}

#endif // #ifdef ARDUINO
