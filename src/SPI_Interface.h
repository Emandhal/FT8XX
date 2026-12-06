/*!*****************************************************************************
 * @file    SPI_Interface.h
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.1.1
 * @date    23/11/2026
 * @brief   SPI interface for drivers
 * @details This SPI interface definitions for all the https://github.com/Emandhal
 * drivers and developments
 ******************************************************************************/
 /* @page License
 *
 * Copyright (c) 2020-2024 Fabien MAILLY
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
 * 2.1.1    Add SPI_NO_CHIP_SELECT: a transfer that clocks the bus without driving the chip select (SD card: 74 clocks at power up and the 8 clocks that release the data out line after the
 *          chip select is deasserted). An implementation that does not know the flag drives the chip select as for any other transfer
 * 2.1.0    Arduino: the SPI_Interface structure is now plain C (no SPISettings object, no SPIClass reference): the C files of a driver can include this header
 *          Arduino: <Arduino.h> and <SPI.h> are not included here anymore, they are included by SPI_Interface_Arduino.cpp that implements the interface for Arduino
 *          Arduino: add the software SPI (bit-bang on any pins, modes 0 to 3, MSB or LSB first): Interface_SoftSPIinit() and Interface_SoftSPItransfer()
 *          Arduino: add SPI_Interface_Arduino.h, the C++ classes that build the interface (ArduinoHardwareSPI and ArduinoSoftwareSPI)
 *          Arduino: the SPI mode is mapped to the SPI_MODEx of the core (the values are not 0..3 on every core), the chip select is set by the init function
 *          <Main.h> (STM32 HAL) is not included when ARDUINO is defined (the Arduino GIGA core defines USE_HAL_DRIVER)
 * 2.0.2    Add braces to the SPI packet descriptors when compiled in C++ (Clang warning)
 *          Fix MISRA C:2012 rule 10.4 in SPI_CONTROL_ITEM_SIZE: the size is cast to size_t before the comparison with sizeof
 *          Fix the size control SPI_CONTROL_ITEM_SIZE that was not effective with MSVC (negative array size instead of a division by 0), and the enums with Clang using the MSVC ABI
 * 2.0.1    Decouple packed macros from language and improve compiler support (MSVC, IAR, GCC/Clang) [Thanks to ceckelman]
 * 2.0.0    Add data bit-length support
 * 1.1.1    Add specific for STM32cubeIDE
 * 1.1.0    Add specific for Arduino, change SPI_MODEs names to comply with Arduino library
 * 1.0.0    Release version
 *****************************************************************************/
#ifndef __SPI_INTERFACE_H_INC
#define __SPI_INTERFACE_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
//-----------------------------------------------------------------------------
#include "ErrorsDef.h"
//-----------------------------------------------------------------------------
// Arduino: <Arduino.h> and <SPI.h> are C++ only, they are included by SPI_Interface_Arduino.cpp (not here, the C files of the drivers include this header)
//-----------------------------------------------------------------------------
#if defined(USE_HAL_DRIVER) && !defined(ARDUINO) // STM32cubeIDE
#  include <Main.h>   // To get the MCU general defines
#endif
//-----------------------------------------------------------------------------
#ifdef __cplusplus
#  define SPI_MEMBER(name)
#  define SPI_CONFIG_VALUE(value)  { (uint16_t)(value) } // C++: the Config union is initialized with its first member inside braces
  extern "C" {
#else
#  define SPI_MEMBER(name)         .name =
#  define SPI_CONFIG_VALUE(value)  .Config.Value = (uint16_t)(value)
#endif
//-----------------------------------------------------------------------------





//********************************************************************************************************************
// SPI Interface definitions
//********************************************************************************************************************

//! SPI configuration structure
typedef union SPI_Conf
{
  uint16_t Value;
  struct
  {
    uint16_t UseDummyByte   : 1; //!<  0    - Use dummy byte for receiving: 'true' = use the DummyByte member for all bytes to receive ; 'false' = Use TxData for all bytes to receive
    uint16_t BlockInterrupts: 1; //!<  1    - Block the interrupts for this transfer: 'true' = disable all interrupts before CS low and enable all interrupts after CS high ; 'false' = no enable and/or disable of interrupts
    uint16_t NoChipSelect   : 1; //!<  2    - Do not drive the chip select for this transfer: 'true' = the bus is clocked with the chip select left as it is (the ChipSelect member is ignored) ; 'false' = the chip select is driven as usual
    uint16_t IsNonBlocking  : 1; //!<  3    - Non-blocking use for the SPI: '1' = The driver ask for a non-blocking transfer (with DMA or interrupt transfer) ; '0' = The driver ask for a blocking transfer
    uint16_t EndianResult   : 3; //!<  4- 6 - If the transfer changes the endianness, the peripheral that do the transfer will say it here
    uint16_t EndianTransform: 3; //!<  7- 9 - The driver that asks for the transfer needs an endian change from little to big-endian or big to little-endian
    uint16_t TransactionInc : 6; //!< 10-15 - Current the transaction number (managed by the SPI+DMA driver). When a new DMA transaction is initiate, set this value to '0', the SPI+DMA driver will return an incremental number. This is for knowing that the transaction has been accepted or the bus is busy with another transaction
  } Bits;
} SPI_Conf;

#define SPI_USE_DUMMYBYTE_FOR_RECEIVE     (0x1u << 0) //!< Use dummy byte for receiving
#define SPI_USE_TXDATA_FOR_RECEIVE        (0x0u << 0) //!< Use TxData for receiving
#define SPI_BLOCK_INTERRUPTS_ON_TRANSFER  (0x1u << 1) //!< Use enable and/or disable of interrupts
#define SPI_NO_CHIP_SELECT                (0x1u << 2) //!< Do not drive the chip select during this transfer
#define SPI_USE_NON_BLOCKING              (0x1u << 3) //!< Use a non-blocking transfer (with DMA or interrupt transfer)
#define SPI_BLOCKING                      (0x0u << 3) //!< Use a blocking transfer

//! Endianness transform enum
typedef enum
{
  SPI_NO_ENDIAN_CHANGE     = 0x0u, //!< Do not change endianness therefore read/write byte at the same order as received/sent
  SPI_SWITCH_ENDIAN_16BITS = 0x2u, //!< Switch endianness per read/write 16-bits data received/sent
  SPI_SWITCH_ENDIAN_24BITS = 0x3u, //!< Switch endianness per read/write 24-bits data received/sent
  SPI_SWITCH_ENDIAN_32BITS = 0x4u, //!< Switch endianness per read/write 32-bits data received/sent
} eSPI_EndianTransform;

#define SPI_ENDIAN_RESULT_Pos              4
#define SPI_ENDIAN_RESULT_Mask             (0x7u << SPI_ENDIAN_RESULT_Pos)
#define SPI_ENDIAN_RESULT_SET(value)       ((uint16_t)(((uint32_t)(value) << SPI_ENDIAN_RESULT_Pos) & SPI_ENDIAN_RESULT_Mask)) //!< Set endian result
#define SPI_ENDIAN_RESULT_GET(value)       (((uint16_t)(value) & SPI_ENDIAN_RESULT_Mask) >> SPI_ENDIAN_RESULT_Pos) //!< Get endian result
#define SPI_ENDIAN_TRANSFORM_Pos           7
#define SPI_ENDIAN_TRANSFORM_Mask          (0x7u << SPI_ENDIAN_TRANSFORM_Pos)
#define SPI_ENDIAN_TRANSFORM_SET(value)    ((uint16_t)(((uint32_t)(value) << SPI_ENDIAN_TRANSFORM_Pos) & SPI_ENDIAN_TRANSFORM_Mask)) //!< Set endian transform
#define SPI_ENDIAN_TRANSFORM_GET(value)    (((uint16_t)(value) & SPI_ENDIAN_TRANSFORM_Mask) >> SPI_ENDIAN_TRANSFORM_Pos) //!< Get endian transform
#define SPI_TRANSACTION_NUMBER_Pos         10
#define SPI_TRANSACTION_NUMBER_Mask        (0x3Fu)
#define SPI_TRANSACTION_NUMBER_SET(value)  ((uint16_t)(((uint32_t)(value) & SPI_TRANSACTION_NUMBER_Mask) << SPI_TRANSACTION_NUMBER_Pos)) //!< Set transaction number
#define SPI_TRANSACTION_NUMBER_GET(value)  ((uint16_t)(((uint32_t)(value) >> SPI_TRANSACTION_NUMBER_Pos) & SPI_TRANSACTION_NUMBER_Mask)) //!< Get transaction number

#define SPI_IS_BLOCK_INTERRUPTS_ON_TRANSFER(value)  (((value) & SPI_BLOCK_INTERRUPTS_ON_TRANSFER) > 0) //!< Is the value has the #SPI_BLOCK_INTERRUPTS_ON_TRANSFER bit defined?
#define SPI_IS_NO_CHIP_SELECT(value)                (((value) & SPI_NO_CHIP_SELECT) > 0)                //!< Is the value has the #SPI_NO_CHIP_SELECT bit defined?

//-----------------------------------------------------------------------------

//! @brief Description of the data transmission
typedef struct
{
  SPI_Conf Config;    //!< Configuration of the SPI transfer
  uint8_t ChipSelect; //!< Is the Chip Select index to use for the SPI/Dual-SPI/Quad-SPI transfer
  uint8_t DummyByte;  //!< Is the byte to use for receiving data (used with flag SPI_USE_DUMMYBYTE_FOR_RECEIVE in SPIInterface_Packet.Config when receiving data or SPIInterface_Packet.TxData is NULL)
  uint8_t *TxData;    //!< Is the data to send through the interface (used with flag SPI_USE_TXDATA_FOR_RECEIVE in SPIInterface_Packet.Config when receiving data)
  uint8_t *RxData;    //!< Is where the data received through the interface will be stored. This parameter can be nulled by the driver if no received data is expected
  size_t DataSize;    //!< Is the size of the data to send and receive through the interface
  bool Terminate;     //!< Ask to terminate the current transfer. If 'true', deassert the ChipSelect pin at the end of transfer else leave the pin asserted
} SPIInterface_Packet;

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Fill packet description helpers
//********************************************************************************************************************

//! Prepare SPI packet description to check the DMA status
#define SPI_INTERFACE_CHECK_DMA_DESC(transactionNumber)                                            \
  {                                                                                                \
    SPI_CONFIG_VALUE(SPI_USE_NON_BLOCKING | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE)  \
                   | SPI_TRANSACTION_NUMBER_SET(transactionNumber)),                        \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                                 \
    SPI_MEMBER(DummyByte   ) 0x00,                                                                 \
    SPI_MEMBER(TxData      ) NULL,                                                                 \
    SPI_MEMBER(RxData      ) NULL,                                                                 \
    SPI_MEMBER(DataSize    ) 0,                                                                    \
    SPI_MEMBER(Terminate   ) true,                                                                 \
  }

//! Prepare SPI packet description to transmit bytes
#define SPI_INTERFACE_TX_DATA_DESC(txData,size,terminate)                                   \
  {                                                                                         \
    SPI_CONFIG_VALUE(SPI_BLOCKING | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE)),         \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                          \
    SPI_MEMBER(DummyByte   ) 0x00,                                                          \
    SPI_MEMBER(TxData      ) (uint8_t*)txData,                                              \
    SPI_MEMBER(RxData      ) NULL,                                                          \
    SPI_MEMBER(DataSize    ) size,                                                          \
    SPI_MEMBER(Terminate   ) terminate,                                                     \
  }

//! Prepare SPI packet description to transmit bytes (TxData = RxData)
#define SPI_INTERFACE_RX_DATA_DESC(data,size,terminate)                                     \
  {                                                                                         \
    SPI_CONFIG_VALUE(SPI_BLOCKING | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE)),         \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                          \
    SPI_MEMBER(DummyByte   ) 0x00,                                                          \
    SPI_MEMBER(TxData      ) (uint8_t*)data,                                                \
    SPI_MEMBER(RxData      ) (uint8_t*)data,                                                \
    SPI_MEMBER(DataSize    ) size,                                                          \
    SPI_MEMBER(Terminate   ) terminate,                                                     \
  }

//! Prepare SPI packet description to receive data using dummy byte
#define SPI_INTERFACE_RX_DATA_WITH_DUMMYBYTE_DESC(dummyByte,rxData,size,terminate)                                          \
  {                                                                                                                         \
    SPI_CONFIG_VALUE(SPI_BLOCKING | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE) | SPI_USE_DUMMYBYTE_FOR_RECEIVE),        \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                                                          \
    SPI_MEMBER(DummyByte   ) dummyByte,                                                                                     \
    SPI_MEMBER(TxData      ) NULL,                                                                                          \
    SPI_MEMBER(RxData      ) (uint8_t*)rxData,                                                                              \
    SPI_MEMBER(DataSize    ) size,                                                                                          \
    SPI_MEMBER(Terminate   ) terminate,                                                                                     \
  }

//! Prepare SPI packet description to transmit bytes with DMA
#define SPI_INTERFACE_TX_DATA_DMA_DESC(txData,useDMA,size,terminate)                        \
  {                                                                                         \
    SPI_CONFIG_VALUE((useDMA ? SPI_USE_NON_BLOCKING : SPI_BLOCKING)                         \
                   | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE)),               \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                          \
    SPI_MEMBER(DummyByte   ) 0x00,                                                          \
    SPI_MEMBER(TxData      ) (uint8_t*)txData,                                              \
    SPI_MEMBER(RxData      ) NULL,                                                          \
    SPI_MEMBER(DataSize    ) size,                                                          \
    SPI_MEMBER(Terminate   ) terminate,                                                     \
  }

//! Prepare SPI packet description to transmit bytes (TxData = RxData) with DMA
#define SPI_INTERFACE_RX_DATA_DMA_DESC(data,useDMA,size,terminate)                          \
  {                                                                                         \
    SPI_CONFIG_VALUE((useDMA ? SPI_USE_NON_BLOCKING : SPI_BLOCKING)                         \
                   | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE)),               \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                          \
    SPI_MEMBER(DummyByte   ) 0x00,                                                          \
    SPI_MEMBER(TxData      ) (uint8_t*)data,                                                \
    SPI_MEMBER(RxData      ) (uint8_t*)data,                                                \
    SPI_MEMBER(DataSize    ) size,                                                          \
    SPI_MEMBER(Terminate   ) terminate,                                                     \
  }

//! Prepare SPI packet description to receive data using dummy byte with DMA
#define SPI_INTERFACE_RX_DATA_DMA_WITH_DUMMYBYTE_DESC(dummyByte,rxData,useDMA,size,terminate)                \
  {                                                                                                          \
    SPI_CONFIG_VALUE((useDMA ? SPI_USE_NON_BLOCKING : SPI_BLOCKING)                          \
                   | SPI_ENDIAN_TRANSFORM_SET(SPI_NO_ENDIAN_CHANGE) | SPI_USE_DUMMYBYTE_FOR_RECEIVE),       \
    SPI_MEMBER(ChipSelect  ) pComp->SPIchipSelect,                                                           \
    SPI_MEMBER(DummyByte   ) dummyByte,                                                                      \
    SPI_MEMBER(TxData      ) NULL,                                                                           \
    SPI_MEMBER(RxData      ) (uint8_t*)rxData,                                                               \
    SPI_MEMBER(DataSize    ) size,                                                                           \
    SPI_MEMBER(Terminate   ) terminate,                                                                      \
  }

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// SPI Interface functions definitions
//********************************************************************************************************************

/*! @brief SPI Interface structure specification
 * @details When configuring SPI controller, the controller specification is be defined
 * It is coded like this "..bbbbbb_ohfccccc", where:
 * - 'c' is the pin count of the SPI (1 for 3-wire MOSI/MISO on the same pin, 1 for separate MOSI and MISO, 2 for Dual-SPI, 4 for Quad-SPI, 8 for Octal-SPI, etc.)
 * - 'f' is for the LSB/MSB first of the data ('0' is for MSB first and '1' is for LSB first)
 * - 'h' is the clock phase (CPHA)
 * - 'o' is the clock polarity (CPOL/CKP)
 * - 'b' is for the data bit count (0 = 8-bits data, 1 = 1-bit data, ..., 32 = 32-bits data)
 */

//-----------------------------------------------------------------------------

typedef struct SPI_Interface SPI_Interface; //!< Typedef of SPI_Interface device object structure

//-----------------------------------------------------------------------------

#define SPI_PIN_COUNT_Pos         0
#define SPI_PIN_COUNT_Mask        (0x1Fu << SPI_PIN_COUNT_Pos)
#define SPI_PIN_COUNT_SET(value)  (((uint16_t)(value) << SPI_PIN_COUNT_Pos) & SPI_PIN_COUNT_Mask) //!< Set data pin count of the SPI communication
#define SPI_PIN_COUNT_GET(value)  (((uint16_t)(value) & SPI_PIN_COUNT_Mask) >> SPI_PIN_COUNT_Pos) //!< Get data pin count of the SPI communication

#define SPI_LSB_FIRST        ( 1u << 5 ) //!< SPI send with LSB first
#define SPI_MSB_FIRST        ( 0u << 5 ) //!< SPI send with MSB first

#define SPI_CPHA_Pos         6
#define SPI_CPHA_Mask        (0x1u << SPI_CPHA_Pos)
#define SPI_CPHA_SET(value)  (((uint16_t)(value) << SPI_CPHA_Pos) & SPI_CPHA_Mask) //!< Set clock phase
#define SPI_CPHA_GET(value)  (((uint16_t)(value) & SPI_CPHA_Mask) >> SPI_CPHA_Pos) //!< Get clock phase
#define SPI_CPOL_Pos         7
#define SPI_CPOL_Mask        (0x1u << SPI_CPOL_Pos)
#define SPI_CPOL_SET(value)  (((uint16_t)(value) << SPI_CPOL_Pos) & SPI_CPOL_Mask) //!< Set clock polarity
#define SPI_CPOL_GET(value)  (((uint16_t)(value) & SPI_CPOL_Mask) >> SPI_CPOL_Pos) //!< Get clock polarity

#define SPI_COMM_MODE_Mask   ( SPI_CPOL_Mask | SPI_CPHA_Mask )
#define SPI_COMM_MODE0       ( SPI_CPOL_SET(0) | SPI_CPHA_SET(0) ) //!< SPI mode 0: Clock polarity (CPOL/CKP) = 0 ; Clock phase (CPHA) = 0 ; Clock edge (CKE/NCPHA) = 1
#define SPI_COMM_MODE1       ( SPI_CPOL_SET(0) | SPI_CPHA_SET(1) ) //!< SPI mode 0: Clock polarity (CPOL/CKP) = 0 ; Clock phase (CPHA) = 1 ; Clock edge (CKE/NCPHA) = 0
#define SPI_COMM_MODE2       ( SPI_CPOL_SET(1) | SPI_CPHA_SET(0) ) //!< SPI mode 0: Clock polarity (CPOL/CKP) = 1 ; Clock phase (CPHA) = 0 ; Clock edge (CKE/NCPHA) = 1
#define SPI_COMM_MODE3       ( SPI_CPOL_SET(1) | SPI_CPHA_SET(1) ) //!< SPI mode 0: Clock polarity (CPOL/CKP) = 1 ; Clock phase (CPHA) = 1 ; Clock edge (CKE/NCPHA) = 0

//! SPI bit width and mode enumerator
PACKENUM(eSPIInterface_Mode, uint16_t)
{
  SPI_3WIRE_MODE0           = SPI_MSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 0) and data MSB first
  SPI_3WIRE_MODE1           = SPI_MSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 1) and data MSB first
  SPI_3WIRE_MODE2           = SPI_MSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 2) and data MSB first
  SPI_3WIRE_MODE3           = SPI_MSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 3) and data MSB first
  STD_SPI_MODE0             = SPI_MSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 0) and data MSB first
  STD_SPI_MODE1             = SPI_MSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 1) and data MSB first
  STD_SPI_MODE2             = SPI_MSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 2) and data MSB first
  STD_SPI_MODE3             = SPI_MSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 3) and data MSB first
  DUAL_SPI_MODE0            = SPI_MSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 0) and data MSB first
  DUAL_SPI_MODE1            = SPI_MSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 1) and data MSB first
  DUAL_SPI_MODE2            = SPI_MSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 2) and data MSB first
  DUAL_SPI_MODE3            = SPI_MSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 3) and data MSB first
  QUAD_SPI_MODE0            = SPI_MSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 0) and data MSB first
  QUAD_SPI_MODE1            = SPI_MSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 1) and data MSB first
  QUAD_SPI_MODE2            = SPI_MSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 2) and data MSB first
  QUAD_SPI_MODE3            = SPI_MSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 3) and data MSB first
  SPI_3WIRE_MODE0_LSB_FIRST = SPI_LSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 0) and data LSB first
  SPI_3WIRE_MODE1_LSB_FIRST = SPI_LSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 1) and data LSB first
  SPI_3WIRE_MODE2_LSB_FIRST = SPI_LSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 2) and data LSB first
  SPI_3WIRE_MODE3_LSB_FIRST = SPI_LSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(0), //!< Communication with device using 1 bit per clock (3-wire SPI (SDI and SDO are on the same pin) mode 3) and data LSB first
  STD_SPI_MODE0_LSB_FIRST   = SPI_LSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 0) and data LSB first
  STD_SPI_MODE1_LSB_FIRST   = SPI_LSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 1) and data LSB first
  STD_SPI_MODE2_LSB_FIRST   = SPI_LSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 2) and data LSB first
  STD_SPI_MODE3_LSB_FIRST   = SPI_LSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(1), //!< Communication with device using 1 bit per clock (Standard SPI mode 3) and data LSB first
  DUAL_SPI_MODE0_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 0) and data LSB first
  DUAL_SPI_MODE1_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 1) and data LSB first
  DUAL_SPI_MODE2_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 2) and data LSB first
  DUAL_SPI_MODE3_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(2), //!< Communication with device using 2 bits per clock (Dual-SPI mode 3) and data LSB first
  QUAD_SPI_MODE0_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 0) and data LSB first
  QUAD_SPI_MODE1_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE1 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 1) and data LSB first
  QUAD_SPI_MODE2_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE2 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 2) and data LSB first
  QUAD_SPI_MODE3_LSB_FIRST  = SPI_LSB_FIRST | SPI_COMM_MODE3 | SPI_PIN_COUNT_SET(4), //!< Communication with device using 4 bits per clock (Quad-SPI mode 3) and data LSB first
  __SPIMODE_FORCE_16bits    = 0xFFFFu                                                //!< DO NOT USE, here to force 16-bits enum size
} UNPACKENUM(eSPIInterface_Mode);
#if !defined(ENUM_NOT_PACKED) // An enum is 4 bytes in C with MSVC (it can not be packed)
CONTROL_ITEM_SIZE(eSPIInterface_Mode, 2);
#endif

#define SPI_IS_LSB_FIRST(value)  (((value) & SPI_LSB_FIRST) > 0)                  //!< Is the value has the #SPI_LSB_FIRST bit defined?
#define SPI_MODE_GET(value)      (((value) & SPI_COMM_MODE_Mask) >> SPI_CPHA_Pos) //!< Get the SPI mode value

#define SPI_DATA_BITCOUNT_Pos         8
#define SPI_DATA_BITCOUNT_Mask        (0x3Fu << SPI_DATA_BITCOUNT_Pos)
#define SPI_DATA_BITCOUNT_SET(value)  (((uint16_t)(value) << SPI_DATA_BITCOUNT_Pos) & SPI_DATA_BITCOUNT_Mask) //!< Set the data bit count of the SPI communication
#define SPI_DATA_BITCOUNT_GET(value)  (((uint16_t)(value) & SPI_DATA_BITCOUNT_Mask) >> SPI_DATA_BITCOUNT_Pos) //!< Get the data bit count of the SPI communication

//-----------------------------------------------------------------------------

/*! @brief Interface function for SPI peripheral initialization
 *
 * This function will be called at driver initialization to configure the interface driver
 * @param[in] *pIntDev Is the SPI interface container structure used for the interface initialization
 * @param[in] chipSelect Is the Chip Select index to use for the SPI/Dual-SPI/Quad-SPI initialization
 * @param[in] mode Is the mode of the SPI to configure
 * @param[in] sckFreq Is the SCK frequency in Hz to set at the interface initialization
 * @return Returns an #eERRORRESULT value enum
 */
typedef eERRORRESULT (*SPIInit_Func)(SPI_Interface *pIntDev, uint8_t chipSelect, eSPIInterface_Mode mode, const uint32_t sckFreq);

/*! @brief Interface packet function for SPI peripheral transfer
 *
 * This function will be called when the driver needs to transfer data over the SPI communication with the device
 * @note Concerning the endianness change, at the #SPITransferPacket_Func call, the driver ask for a transform if possible. If the SPI/DMA drivers can perform this in the interface function, it need to set the transform result at the same transform value.
 * If it can't perform the transformation, set the endian result to SPI_NO_ENDIAN_CHANGE and the driver will do it. This can discharge the driver and CPU to perform the transformation. Some DMA can perform it with data/block stride.
 * @warning A SPIInit_Func() must be called before using this function
 * @param[in] *pIntDev Is the SPI interface container structure used for the communication
 * @param[in] *pPacketDesc Is the packet description to transfer through SPI
 * @return Returns an #eERRORRESULT value enum
 */
typedef eERRORRESULT (*SPITransferPacket_Func)(SPI_Interface *pIntDev, SPIInterface_Packet* const pPacketDesc);

//-----------------------------------------------------------------------------

#ifdef ARDUINO
#define SPI_PIN_NOT_USED  0xFFu //!< Value of SckPin/MisoPin/MosiPin of the software SPI for a pin that is not used

//! @brief Arduino SPI interface container structure (plain C: usable by the C files of the drivers, implemented by SPI_Interface_Arduino.cpp)
struct SPI_Interface
{
  void *pSPIclass;                       //!< Pointer to the Arduino SPI object to use (&SPI, &SPI1...). NULL = the default SPI object. Set it before the call of the init function
  uint32_t ClockHz;                      //!< SCK frequency in Hz (set by the init function from the sckFreq parameter)
  uint8_t Mode;                          //!< SPI mode 0..3 = (CPOL << 1) | CPHA (set by the init function from the mode parameter)
  bool LsbFirst;                         //!< 'true' if the data are sent LSB first (set by the init function from the mode parameter)
  uint8_t SckPin;                        //!< Software SPI only (Interface_SoftSPIinit): Arduino pin of SCK
  uint8_t MisoPin;                       //!< Software SPI only: Arduino pin of MISO, #SPI_PIN_NOT_USED if the data are only written
  uint8_t MosiPin;                       //!< Software SPI only: Arduino pin of MOSI, #SPI_PIN_NOT_USED if the data are only read
  SPIInit_Func fnSPI_Init;               //!< This function will be called at driver initialization to configure the interface driver (set it to Interface_SPIinit)
  SPITransferPacket_Func fnSPI_Transfer; //!< This function will be called at driver read/write data from/to the interface driver SPI (set it to Interface_SPItransfer)
};

#elif defined(USE_HAL_DRIVER) //#ifdef STM32cubeIDE
//! @brief STM32 HAL SPI interface container structure
struct SPI_Interface
{
  SPI_HandleTypeDef* pHSPI;              //!< Pointer to SPI handle Structure definition
  SPIInit_Func fnSPI_Init;               //!< This function will be called at driver initialization to configure the interface driver
  SPITransferPacket_Func fnSPI_Transfer; //!< This function will be called at driver read/write data from/to the interface driver SPI
  GPIO_TypeDef* pGPIOx;                  //!< Pointer to General Purpose I/O register
  uint16_t GPIOpin;                      //!< General Purpose I/O pin number
  uint32_t SPItimeout;                   //!< SPI timeout
};

#else
//! @brief Generic SPI interface container structure
struct SPI_Interface
{
  void *InterfaceDevice;                 //!< This is the pointer that will be in the first parameter of all interface call functions
  uint32_t UniqueID;                     //!< This is a protection for the #InterfaceDevice pointer. This value will be check when using the struct SPI_Interface in the driver which use the generic SPI interface
  SPIInit_Func fnSPI_Init;               //!< This function will be called at driver initialization to configure the interface driver
  SPITransferPacket_Func fnSPI_Transfer; //!< This function will be called when the driver needs to transfer data over the SPI communication with the device
  uint8_t Channel;                       //!< SPI channel of the interface device in case of multiple virtual SPI channels (This is not the ChipSelect)
};
#endif //#ifdef ARDUINO && USE_HAL_DRIVER

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// SPI Interface functions prototypes
//********************************************************************************************************************

/*! @brief Function for interface SPI initialization
 *
 * This function will be called at driver initialization to configure the interface driver
 * @param[in] *pIntDev Is the SPI interface container structure used for the interface initialization
 * @param[in] chipSelect Is the Chip Select index to use for the SPI/Dual-SPI/Quad-SPI initialization
 * @param[in] mode Is the mode of the SPI to configure
 * @param[in] sckFreq Is the SCK frequency in Hz to set at the interface initialization
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT Interface_SPIinit(SPI_Interface *pIntDev, uint8_t chipSelect, eSPIInterface_Mode mode, const uint32_t sckFreq);

/*! @brief Function interface for SPI transfer
 *
 * This function will be called at driver read/write data from/to the interface driver
 * @param[in] *pIntDev Is the SPI interface container structure used for the communication
 * @param[in] *pPacketDesc Is the packet description to transfer through SPI
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT Interface_SPItransfer(SPI_Interface *pIntDev, SPIInterface_Packet* const pPacketDesc);

#ifdef ARDUINO
/*! @brief Function for software SPI initialization (Arduino only, bit-bang on the pins SckPin, MisoPin and MosiPin of the interface structure)
 *
 * The software SPI works on any pins, in the 4 modes, MSB or LSB first. Its clock is the speed of the pins access (about 2 MHz on a Due, much less with digitalWrite()):
 * sckFreq below 400 kHz slows the clock down with delayMicroseconds(), above it the clock is not limited
 * @param[in] *pIntDev Is the SPI interface container structure used for the interface initialization. SckPin, MisoPin and MosiPin shall be set
 * @param[in] chipSelect Is the Chip Select index (Arduino pin) to use
 * @param[in] mode Is the mode of the SPI to configure (standard SPI only)
 * @param[in] sckFreq Is the SCK frequency in Hz to set at the interface initialization
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT Interface_SoftSPIinit(SPI_Interface *pIntDev, uint8_t chipSelect, eSPIInterface_Mode mode, const uint32_t sckFreq);

/*! @brief Function interface for software SPI transfer (Arduino only)
 *
 * @param[in] *pIntDev Is the SPI interface container structure used for the communication
 * @param[in] *pPacketDesc Is the packet description to transfer through SPI
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT Interface_SoftSPItransfer(SPI_Interface *pIntDev, SPIInterface_Packet* const pPacketDesc);
#endif

//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
#endif /* __SPI_INTERFACE_H_INC */
