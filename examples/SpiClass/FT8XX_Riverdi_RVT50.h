/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch, no crystal) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into the board: SPI on D11-D13, chip select D10, INT D9, PD D8, MODE D7, SD card detect D6, SD card chip select D5, audio amplifier D4.
 * 4) Optional: speaker (8 ohms, 1 W) on CN1; audio output (PWM) on pin 10 of CN2.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    FT8XX_Riverdi_RVT50.h
 * @brief   Pins of the Riverdi Arduino TFT shield and driver configuration of the RVT50AQFFWR00 display (FT812, 800x480)
 * @details Used by the Due and the GIGA R1 ports. Pins from the datasheet "Arduino Riverdi TFT shield" Rev 1.2 (same on V1.3).
 *          The configuration of the display (timings, offsets, touch, backlight) is in FT8XX_Riverdi_RVT50.cpp.
 *          The micro-SD slot of the shield shares SCK, MOSI and MISO with the display. A card which is not in SPI mode does not look at its chip select: it can take the bytes sent to the
 *          display as commands and then hold MISO low, the display seems dead (every register reads 0). Riverdi_PinsInit() puts the card in SPI mode, where it ignores the bus while its
 *          chip select is high. Nothing is read from nor written in the card.
 ******************************************************************************/
#ifndef FT8XX_RIVERDI_RVT50_H_INC
#define FT8XX_RIVERDI_RVT50_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include <Arduino.h>
#include <string.h>
#include "FT8XX.h"
//-----------------------------------------------------------------------------

//#define FT8XX_RIVERDI_CAPACITIVE_TOUCH  //!< Capacitive module (FT801, FT811 or FT813 chip) instead of the resistive panel (or -DFT8XX_RIVERDI_CAPACITIVE_TOUCH)

//********************************************************************************************************************
// Arduino pins used by the shield
//********************************************************************************************************************
#define RIVERDI_PIN_MOSI        ( 11 ) //!< SPI data to the FT81x (through the NVT2008 level shifter)
#define RIVERDI_PIN_MISO        ( 12 ) //!< SPI data from the FT81x (shared with the micro-SD slot)
#define RIVERDI_PIN_SCK         ( 13 ) //!< SPI clock
#define RIVERDI_PIN_CS          ( 10 ) //!< FT81x chip select
#define RIVERDI_PIN_INT         ( 9 )  //!< FT81x interrupt (active low)
#define RIVERDI_PIN_PD          ( 8 )  //!< FT81x power-down (active low)
#define RIVERDI_PIN_MODE        ( 7 )  //!< FT81x MODE (left as input)
#define RIVERDI_PIN_SD_CD       ( 6 )  //!< micro-SD card detect
#define RIVERDI_PIN_SD_CS       ( 5 )  //!< micro-SD chip select (high except during Riverdi_SDcardRelease(): the SD shares MISO)
#define RIVERDI_PIN_AUDIO_SHDN  ( 4 )  //!< Audio amplifier (TPA6205A1) shutdown: HIGH = amplifier ON, LOW = muted (pulled down on the shield)

//-----------------------------------------------------------------------------





//! Put the pins of the shield in a known state and the micro-SD card in SPI mode, before talking to the chip
void Riverdi_PinsInit(bool audioAmplifierOn);

//! Put the micro-SD card of the shield in SPI mode. Returns 'true' if a card answered. Call it before the SPI is started: the SPI pins are left as inputs
bool Riverdi_SDcardRelease(void);

//! Driver configuration of the RVT50AQFFWR00 display
FT8XX_Config Riverdi_RVT50_Config(void);

#endif /* FT8XX_RIVERDI_RVT50_H_INC */
