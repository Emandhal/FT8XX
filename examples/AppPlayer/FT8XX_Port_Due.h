/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Plug the shield into an Arduino Due: hardware SPI on the 6-pin SPI header (wired by the shield to D11-D13 too), chip select D10, PD D8.
 *    With -DFT8XX_DUE_SOFTWARE_SPI the software SPI uses D11 (MOSI), D12 (MISO), D13 (SCK).
 */
//=============================================================================

/*!*****************************************************************************
 * @file    FT8XX_Port_Due.h
 * @brief   Arduino Due port of the FT8XX driver: HARDWARE SPI on the 6-pin SPI header (or software SPI on D11-D13)
 * @details The hardware SPI of the Due (SPI object) is on the 6-pin SPI header, not on D11-D13. The Riverdi shield wires its SPI lines to D11-D13 AND to the pins of this
 *          header (measured: the FT812 answers on the hardware SPI of the Due), so the hardware SPI is used by default.
 *          Compile with -DFT8XX_DUE_SOFTWARE_SPI for the software SPI (bit-bang on D11-D13, Interfaces/SPI_Interface_Arduino.cpp, about 540 kHz). Do not mix the two:
 *          the same lines would be driven by two different pins of the microcontroller.
 *          The driver also needs a GPIO function for the PD pin and two time functions (see Port_Attach()). The functions are in FT8XX_Port_Due.cpp.
 ******************************************************************************/
#ifndef FT8XX_PORT_DUE_H_INC
#define FT8XX_PORT_DUE_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include "FT8XX_Riverdi_RVT50.h"
#include "SPI_Interface_Arduino.h"
//-----------------------------------------------------------------------------

#if defined(FT8XX_DUE_SOFTWARE_SPI)
#  define PORT_NAME  "Arduino Due (software SPI)"
#else
#  define PORT_NAME  "Arduino Due (hardware SPI, 6-pin header)"
#  if !defined(PORT_SPI_CLOCK_HZ)
#    define PORT_SPI_CLOCK_HZ  ( 8000000u ) //!< The FT81x accepts up to 30 MHz; 8 MHz is safe through the shield's level shifter
#  endif
#endif

//-----------------------------------------------------------------------------





//! Pins of the shield. Call it and Port_Attach() before Init_FT8XX()
void Port_Begin(bool audioAmplifierOn);

//! Give the functions of the board to the driver
void Port_Attach(FT8XX* pDev);

#endif /* FT8XX_PORT_DUE_H_INC */
