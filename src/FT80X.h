/*!*****************************************************************************
 * @file    FT80X.h
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.7.0
 * @date    29/11/2026
 * @brief   FT800/FT801 specific functions of the FT8XX driver (private, called by FT8XX.c)
 * @details Needs FT8XX_USE_FT80X. Memory map and registers of the FT80X, clock, GPIO on 8 bits, rotation, touch host mode of the FT801
 * Follow datasheet RT_000002 Rev 1.4 (June 2017)
 * Follow FT810 Series Programmer Guide Rev 1.2 (Oct 2018)
 ******************************************************************************/

#ifndef FT80X_H_INC
#define FT80X_H_INC
//-----------------------------------------------------------------------------
#include "FT8XX.h"
//-----------------------------------------------------------------------------
#ifdef __cplusplus
extern "C" {
#endif
//-----------------------------------------------------------------------------
#ifdef FT8XX_USE_FT80X

#define FT80X_CHIP_ID_Mask32         ( 0xFFFFFEFF ) //!< 32-bit mask of the FT800/FT801 chip ID (the bit 8 is the device)
#define FT80X_CHIP_ID_Val32          ( 0x00010008 ) //!< FT800 (bit 8 = 0) or FT801 (bit 8 = 1) chip ID

/* These functions are private to the driver: they are called by FT8XX_Init() through FT8XX_FAMILY_CALL() when the device is a FT800 or a FT801 */
bool _FT80X_DeviceAddress(uint32_t* const address);                                            //!< Translate an address of the FT8XX memory map (FT81X layout) into the FT80X one. 'false' if it does not exist on the FT80X
eERRORRESULT _FT80X_CheckConfig(FT8XX *pComp, const FT8XX_Config *pConf);                      //!< Refuse what the FT80X cannot do (quad SPI, pin drive, ROM power down, RAM_G FIFO, push-pull INT_N, 60 MHz, size above 512)
eERRORRESULT _FT80X_StartClock(FT8XX *pComp, const FT8XX_Config *pConf);                       //!< ACTIVE then CLKEXT (internal oscillator by default)
eERRORRESULT _FT80X_IdentifyDevice(FT8XX *pComp, const uint32_t chipID);                       //!< Check the chip ID (FT800 or FT801) and save the device in the internal config
uint32_t _FT80X_FclkFrequency(const FT8XX_Config *pConf);                                      //!< Frequency of the system clock (48 or 36 MHz)
eERRORRESULT _FT80X_ConfigurePinsStrength(FT8XX *pComp, const FT8XX_Config *pConf);            //!< Nothing to do (no PINDRIVE on the FT80X)
eERRORRESULT _FT80X_ConfigureTouch(FT8XX *pComp, const FT8XX_Config *pConf);                   //!< Touch screen configuration and host mode code of the FT801
eERRORRESULT _FT80X_AfterPCLK(FT8XX *pComp, const FT8XX_Config *pConf);                        //!< CLK36M if the 36 MHz clock is wanted
eERRORRESULT _FT80X_ConfigureROMsAndSPI(FT8XX *pComp, const FT8XX_Config *pConf);              //!< Nothing to do (no PD_ROMS and no REG_SPI_WIDTH on the FT80X)
eERRORRESULT _FT80X_WriteGPIO(FT8XX *pComp, const eFT8XX_Registers reg, const uint16_t image); //!< Write REG_GPIO_DIR or REG_GPIO (8 bits) from the image of the FT8XX (16 bits, DISP in bit 15)
eERRORRESULT _FT80X_ScreenRotate(FT8XX *pComp, const eFT8XX_ScreenRotation rotation);          //!< REG_ROTATE: normal or rotated by 180 degrees


#ifdef FT8XX_I2C_DEFINED
/* I2C host interface (only the FT800 and FT801 have it). They are the I2C versions of the bus layer of FT8XX.c, called by it when the device uses the I2C */
eERRORRESULT _FT80X_I2C_BusInit(FT8XX *pComp, const bool safeClock);                                                       //!< Check the address and the clock, initialize the I2C interface (once: 'safeClock' is the first initialization)
eERRORRESULT _FT80X_I2C_BusWrite(FT8XX *pComp, const uint8_t* data, const size_t size, const bool first, const bool stop); //!< Write bytes: 'first' starts the transaction, 'stop' ends it (no data: only the stop condition)
eERRORRESULT _FT80X_I2C_BusRead(FT8XX *pComp, uint8_t* buffer, const size_t dummyCount, const size_t dataSize);            //!< Address (no stop), restart and read of the data, without dummy byte. The data is at buffer[3 + dummyCount]
eERRORRESULT _FT80X_I2C_BusWriteDMA(FT8XX *pComp, const uint8_t* data, const size_t size, const bool stop, uint16_t* const transactionNumber); //!< Same as the write without 'first', with a non-blocking transfer
eERRORRESULT _FT80X_I2C_BusReadDMA(FT8XX *pComp, uint8_t* address, uint8_t* data, const size_t size, uint16_t* const transactionNumber);        //!< Same as the read, the data (in 'data') with a non-blocking transfer
eERRORRESULT _FT80X_I2C_CheckDMA(FT8XX *pComp, const uint16_t transactionNumber);                                          //!< Status of the DMA transfer in progress: the flag is cleared when it is not busy
#endif

#endif // #ifdef FT8XX_USE_FT80X
//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
#endif /* FT80X_H_INC */
