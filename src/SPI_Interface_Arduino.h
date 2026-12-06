/*!*****************************************************************************
 * @file    SPI_Interface_Arduino.h
 * @author  Fabien 'Emandhal' MAILLY
 * @version 1.0.0
 * @date    21/11/2026
 * @brief   C++ classes that build the SPI_Interface for Arduino (C++ sketches only)
 * @details SPI_Interface is a plain C structure so that the C files of the drivers can use it. In a C++ sketch these classes fill it for you:
 *
 *            Dev.SPI = ArduinoHardwareSPI(SPI1);          // Hardware SPI, SPI1 object (no argument = SPI)
 *            Dev.SPI = ArduinoSoftwareSPI(13, 12, 11);    // Software SPI: SCK, MISO, MOSI pins (SPI_PIN_NOT_USED for a pin that is not used)
 *
 *          With USE_DYNAMIC_INTERFACE the driver wants a pointer: the object shall live as long as the driver
 *
 *            static ArduinoHardwareSPI mySPI(SPI1);       // The class IS a SPI_Interface
 *            Dev.SPI = &mySPI;
 *
 *          ArduinoHardwareSPI and ArduinoSoftwareSPI derive from SPI_Interface and add no data member: slicing them into a SPI_Interface (Dev.SPI = ...) is exact.
 *          ArduinoSPI is the full class: it owns the SPI_Interface, has Init/Write/Read/WriteRead methods for the direct use in a sketch and gives its interface to the drivers
 *
 *            static ArduinoSPI spi(SPI1);                 // or ArduinoSPI spi(13, 12, 11) for the software SPI
 *            spi.Init(10, STD_SPI_MODE0, 8000000);
 *            Dev.SPI = spi.Interface();                   // or: Dev.SPI = &spi.Interface(); with USE_DYNAMIC_INTERFACE
 *
 *          In the C++ wrapper of a driver (like MCP251XFD_Component) the constructor that takes an Arduino SPI object initializes the SPI member of the driver structure with a copy:
 *
 *            MCP251XFD_Component(const uint8_t csPin, SPIClass& aSPI, ...) : Comp { ..., SPIchipSelect(csPin), SPI(ArduinoHardwareSPI(aSPI)), ... } { }
 *
 *          and the constructor of USE_DYNAMIC_INTERFACE takes the interface of an ArduinoSPI object: MCP251XFD_Component(csPin, spi.Interface(), ...)
 *
 *          The implementation is in SPI_Interface_Arduino.cpp, keep both files in the folder of the sketch. Its hardware SPI makes the non-blocking packets with the DMA
 *          on the GIGA R1 and the Due (see the head of the .cpp file); the methods of ArduinoSPI are blocking.
 *
 *          Only when a SD card shares its SPI bus with another device: a card which has not been initialized does not look at its chip select, and can hold MISO
 *          low after the traffic of the other device (whose reads then give 0). Before the first transfer to the other device, put the card in SPI mode: CMD0 with
 *          the chip select of the card low (clock the bus first if MISO is already held low). A SD card alone on its bus only needs its usual initialization.
 *          This interface does not do it.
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
 * 1.0.0    Release version
 *****************************************************************************/
#ifndef SPI_INTERFACE_ARDUINO_H_INC
#define SPI_INTERFACE_ARDUINO_H_INC

#if defined(ARDUINO) && defined(__cplusplus)
//-----------------------------------------------------------------------------
#include <Arduino.h>   // Before SPI_Interface.h (<stdbool.h>): the Due core redefines true and false
#include <SPI.h>
#include "SPI_Interface.h"
//-----------------------------------------------------------------------------

//! SPI interface of an Arduino SPI object (hardware SPI)
class ArduinoHardwareSPI : public SPI_Interface
{
public:
  //! @param[in] spiClass Is the Arduino SPI object to use (SPI, SPI1...)
  ArduinoHardwareSPI(SPIClass& spiClass = SPI)
  {
    memset(static_cast<SPI_Interface*>(this), 0, sizeof(SPI_Interface));
    pSPIclass      = &spiClass;
    SckPin = MisoPin = MosiPin = SPI_PIN_NOT_USED;
    fnSPI_Init     = Interface_SPIinit;
    fnSPI_Transfer = Interface_SPItransfer;
  }
  //! The Arduino SPI object used by the interface
  SPIClass& spiClass() const { return *static_cast<SPIClass*>(pSPIclass); }
};

//! SPI interface of a software SPI (bit-bang on any pins)
class ArduinoSoftwareSPI : public SPI_Interface
{
public:
  //! @param[in] sckPin Is the Arduino pin of SCK
  //! @param[in] misoPin Is the Arduino pin of MISO (SPI_PIN_NOT_USED if the data are only written)
  //! @param[in] mosiPin Is the Arduino pin of MOSI (SPI_PIN_NOT_USED if the data are only read)
  ArduinoSoftwareSPI(uint8_t sckPin, uint8_t misoPin, uint8_t mosiPin)
  {
    memset(static_cast<SPI_Interface*>(this), 0, sizeof(SPI_Interface));
    SckPin = sckPin; MisoPin = misoPin; MosiPin = mosiPin;
    fnSPI_Init     = Interface_SoftSPIinit;
    fnSPI_Transfer = Interface_SoftSPItransfer;
  }
};

//-----------------------------------------------------------------------------

/*! @brief SPI object for Arduino: owns a SPI_Interface (hardware or software SPI) and gives it to the drivers
 *
 * Same principle as the wrapper classes of the drivers (MCP251XFD_Component...): the C structure is a member (composition), the constructor fills it,
 * the methods call the C functions, no copy. All the state the C code needs stays in the C structure, so the driver can take either a pointer to it
 * (USE_DYNAMIC_INTERFACE) or a copy of it (Dev.SPI = spi.Interface();).
 *
 *   static ArduinoSPI spi(SPI1);                          // Hardware SPI1. ArduinoSPI spi(13, 12, 11) is the software SPI (SCK, MISO, MOSI)
 *   spi.Init(10, STD_SPI_MODE0, 8000000);                 // Chip select pin 10, mode 0, 8 MHz (chip select is driven by the transfers)
 *   spi.Write(data, size);  spi.Read(buffer, size);       // Direct use in the sketch, without a driver
 *   Dev.SPI = spi.Interface();                            // Or hand it to a driver (the driver calls the init function itself)
 */
class ArduinoSPI
{
protected:
  struct SPI_Interface Iface; //!< The SPI interface container (all the state)
  uint8_t CS;                 //!< Chip select pin given to Init()

public:
  //! Hardware SPI
  //! @param[in] spiClass Is the Arduino SPI object to use (SPI, SPI1...)
  ArduinoSPI(SPIClass& spiClass = SPI) : CS(0xFFu) { Iface = ArduinoHardwareSPI(spiClass); }

  //! Software SPI (bit-bang on any pins)
  //! @param[in] sckPin Is the Arduino pin of SCK
  //! @param[in] misoPin Is the Arduino pin of MISO (SPI_PIN_NOT_USED if the data are only written)
  //! @param[in] mosiPin Is the Arduino pin of MOSI (SPI_PIN_NOT_USED if the data are only read)
  ArduinoSPI(uint8_t sckPin, uint8_t misoPin, uint8_t mosiPin) : CS(0xFFu) { Iface = ArduinoSoftwareSPI(sckPin, misoPin, mosiPin); }

  ~ArduinoSPI() { }                                                 //!< Do nothing: the SPI object is shared with the rest of the sketch, it is not ended here

private:
  ArduinoSPI(const ArduinoSPI&) = delete;                           //!< No copy
  ArduinoSPI& operator = (const ArduinoSPI&) = delete;              //!< No copy

public:
  //! The SPI interface container to give to a driver (a pointer for USE_DYNAMIC_INTERFACE, or a copy: Dev.SPI = spi.Interface();)
  SPI_Interface& Interface(void) { return Iface; }
  const SPI_Interface& Interface(void) const { return Iface; }

  //! Initialize the SPI (the drivers call the init function themselves: this is for the direct use in the sketch)
  //! @param[in] chipSelect Is the Arduino pin of the chip select, driven by the transfers
  //! @param[in] mode Is the SPI mode (standard SPI only: STD_SPI_MODE0... or STD_SPI_MODE0_LSB_FIRST...)
  //! @param[in] clockHz Is the SCK frequency in Hz
  eERRORRESULT Init(uint8_t chipSelect, eSPIInterface_Mode mode, uint32_t clockHz)
  {
    const eERRORRESULT Error = Iface.fnSPI_Init(&Iface, chipSelect, mode, clockHz);
    if (Error == ERR_NONE) CS = chipSelect;
    return Error;
  }
  uint8_t  ChipSelect(void) const { return CS; }                    //!< Chip select pin given to Init() (0xFF before)
  uint32_t ClockHz(void) const { return Iface.ClockHz; }            //!< SCK frequency given to Init() (0 before)
  bool     IsSoftware(void) const { return Iface.fnSPI_Transfer == Interface_SoftSPItransfer; }

  //! Transfer a packet (what the drivers do)
  eERRORRESULT Transfer(SPIInterface_Packet& packet) { return Iface.fnSPI_Transfer(&Iface, &packet); }

  //! Write bytes. If terminate is false the chip select stays low for the next call
  eERRORRESULT Write(const uint8_t* data, size_t size, bool terminate = true) { return Exchange(data, NULL, size, terminate, false, 0x00); }
  //! Read bytes (the dummy byte is sent). If terminate is false the chip select stays low for the next call
  eERRORRESULT Read(uint8_t* data, size_t size, bool terminate = true, uint8_t dummyByte = 0x00) { return Exchange(NULL, data, size, terminate, true, dummyByte); }
  //! Write and read at the same time (tx and rx can be the same buffer)
  eERRORRESULT WriteRead(const uint8_t* tx, uint8_t* rx, size_t size, bool terminate = true) { return Exchange(tx, rx, size, terminate, false, 0x00); }
  //! One byte, write and read
  eERRORRESULT TransferByte(uint8_t tx, uint8_t& rx, bool terminate = true) { return Exchange(&tx, &rx, 1u, terminate, false, 0x00); }

private:
  eERRORRESULT Exchange(const uint8_t* tx, uint8_t* rx, size_t size, bool terminate, bool useDummy, uint8_t dummyByte)
  {
    if (CS == 0xFFu) return ERR__SPI_CONFIG_ERROR;                  // Init() has not been called
    SPIInterface_Packet Packet;
    memset(&Packet, 0, sizeof(Packet));
    Packet.Config.Value = useDummy ? (uint16_t)SPI_USE_DUMMYBYTE_FOR_RECEIVE : (uint16_t)0u;
    Packet.ChipSelect = CS;
    Packet.DummyByte  = dummyByte;
    Packet.TxData     = const_cast<uint8_t*>(tx);
    Packet.RxData     = rx;
    Packet.DataSize   = size;
    Packet.Terminate  = terminate;
    return Iface.fnSPI_Transfer(&Iface, &Packet);
  }
};

//-----------------------------------------------------------------------------
#endif // defined(ARDUINO) && defined(__cplusplus)
#endif /* SPI_INTERFACE_ARDUINO_H_INC */
