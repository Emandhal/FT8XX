/*!*****************************************************************************
 * @file    FT81X.h
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.6.0
 * @date    29/11/2026
 * @brief   FT810-FT813 specific functions of the FT8XX driver (private, called by FT8XX.c)
 * @details Clock (CLKSEL), pin drive strength, ROMs power down, SPI width, capacitive touch controllers (Goodix, Focaltech FT6xx6, touch host mode)
 * Follow datasheet RT_000002 Rev 1.4 (June 2017)
 * Follow FT810 Series Programmer Guide Rev 1.2 (Oct 2018)
 ******************************************************************************/

#ifndef FT81X_H_INC
#define FT81X_H_INC
//-----------------------------------------------------------------------------
#include "FT8XX.h"
//-----------------------------------------------------------------------------
#ifdef __cplusplus
extern "C" {
#endif
//-----------------------------------------------------------------------------
#if !defined(FT8XX_ONLY_FT80X)

#define FT81X_CHIP_ID0_VALUE      ( 0x08 )       //!< Default CHIP_ID[0] value
#define FT81X_CHIP_ID1_VALUE_MIN  ( 0x10 )       //!< Default CHIP_ID[1] min value
#define FT81X_CHIP_ID1_VALUE_MAX  ( 0x13 )       //!< Default CHIP_ID[1] max value
#define FT81X_CHIP_ID2_VALUE      ( 0x01 )       //!< Default CHIP_ID[2] value
#define FT81X_CHIP_ID3_VALUE      ( 0x00 )       //!< Default CHIP_ID[3] value
#define FT81X_CHIP_ID_Mask32      ( 0xFFFFFCFF ) //!< 32-bit mask of the value
#define FT81X_CHIP_ID_Val32       ( (FT81X_CHIP_ID3_VALUE << 24) | (FT81X_CHIP_ID2_VALUE << 16) | (FT81X_CHIP_ID1_VALUE_MIN << 8) | (FT81X_CHIP_ID0_VALUE) ) //!< 32-bit mask of the value
#define FT81X_QUADSPICLOCK_MAX    ( 25000000u )  //!< Max Quad-SPI clock frequency for FT8XX

/* These functions are private to the driver: they are called by FT8XX_Init() through FT8XX_FAMILY_CALL() when the device is a FT810, FT811, FT812 or FT813 */
eERRORRESULT _FT81X_CheckConfig(FT8XX *pComp, const FT8XX_Config *pConf);           //!< Check the SPI clock (30 MHz, 25 MHz in quad SPI)
eERRORRESULT _FT81X_StartClock(FT8XX *pComp, const FT8XX_Config *pConf);            //!< Oscillator source, CLKSEL then ACTIVE
eERRORRESULT _FT81X_IdentifyDevice(FT8XX *pComp, const uint32_t chipID);            //!< Check the chip ID (FT810 to FT813) and save the device in the internal config
uint32_t _FT81X_FclkFrequency(const FT8XX_Config *pConf);                           //!< Frequency of the system clock (12 MHz x PLL multiplier)
eERRORRESULT _FT81X_ConfigurePinsStrength(FT8XX *pComp, const FT8XX_Config *pConf); //!< PINDRIVE and PIN_PD_STATE commands
eERRORRESULT _FT81X_ConfigureTouch(FT8XX *pComp, const FT8XX_Config *pConf);        //!< Touch screen configuration and configuration code of the touch controller
eERRORRESULT _FT81X_AfterPCLK(FT8XX *pComp, const FT8XX_Config *pConf);             //!< Nothing to do after REG_PCLK on the FT81X
eERRORRESULT _FT81X_ConfigureROMsAndSPI(FT8XX *pComp, const FT8XX_Config *pConf);   //!< PD_ROMS command and REG_SPI_WIDTH

#endif // #if !defined(FT8XX_ONLY_FT80X)
//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
#endif /* FT81X_H_INC */
