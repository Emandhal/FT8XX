/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Plug the shield into an Arduino GIGA R1: SPI1 on D11 (MOSI), D12 (MISO), D13 (SCK), chip select D10, PD D8.
 *    SPI of the GIGA (not SPI1) is on its 6-pin header: it is not used.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    FT8XX_Port_Giga.h
 * @brief   Arduino GIGA R1 port of the FT8XX driver: HARDWARE SPI1
 * @details The chip select (D10) is a normal GPIO. The SPI functions come from Interfaces/SPI_Interface_Arduino.cpp (Interface_SPIinit and Interface_SPItransfer: SPI mode, clock, chip
 *          select, dummy byte). The driver also needs a GPIO function for the PD pin and two time functions (see Port_Attach()). The functions are in FT8XX_Port_Giga.cpp.
 ******************************************************************************/
#ifndef FT8XX_PORT_GIGA_H_INC
#define FT8XX_PORT_GIGA_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include "FT8XX_Riverdi_RVT50.h"
#include <SPI.h>
#include "SPI_Interface_Arduino.h"
//-----------------------------------------------------------------------------

#define PORT_NAME  "Arduino GIGA R1 (hardware SPI1)"

#if !defined(PORT_SPI_CLOCK_HZ)
#  define PORT_SPI_CLOCK_HZ  ( 8000000u ) //!< The FT81x accepts up to 30 MHz; 8 MHz is safe through the shield's level shifter and jumper wires
#endif

//-----------------------------------------------------------------------------





//! Pins of the shield. Call it and Port_Attach() before Init_FT8XX()
void Port_Begin(bool audioAmplifierOn);

//! Give the functions of the board to the driver
void Port_Attach(FT8XX* pDev);

#endif /* FT8XX_PORT_GIGA_H_INC */
