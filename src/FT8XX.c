/*!*****************************************************************************
 * @file    FT8XX.c
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.8.0
 * @date    05/12/2026
 * @brief   FT8XX driver (FT800, FT801, FT810, FT811, FT812, FT813): common code
 * @details The FT8XX is an Embedded Video Engine (EVE)
 * Follow datasheet RT_000002 Rev 1.4 (June 2017)
 * Follow FT810 Series Programmer Guide Rev 1.2 (Oct 2018)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#define FT8XX_DRIVER_SOURCE // Gives the private macros of FT8XX.h
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "FT8XX.h"
#if !defined(FT8XX_ONLY_FT80X)
#  include "FT81X.h"
#endif
#ifdef FT8XX_USE_FT80X
#  include "FT80X.h"
#endif
//-----------------------------------------------------------------------------
#ifdef USE_ERROR_CONTEXT
#  define UNIT_ERR_CONTEXT  ERRCONTEXT__FT8XX // Error context of this unit
#else
#  define ERR_GENERATE(error)   error
#  define ERR_ERROR_Get(error)  error
#endif
//-----------------------------------------------------------------------------
#ifdef USE_DYNAMIC_INTERFACE
#  define GET_SPI_INTERFACE  pComp->SPI
#  define GET_PD_INTERFACE   pComp->PD
#else
#  define GET_SPI_INTERFACE  &pComp->SPI
#  define GET_PD_INTERFACE   &pComp->PD
#endif
//-----------------------------------------------------------------------------
// printf of the functions with a text format: vsnprintf() of the C library. With FT8XX_USE_INTEGER_PRINTF and a C library that has it (newlib), vsniprintf(): integers only (no %f, %e,
// %g), a smaller program only if nothing else uses the complete printf. A macro 'vsniprintf' of the project (compiler option or FT8XX_Conf.h) is used in place of both
#if defined(vsniprintf) || (defined(FT8XX_USE_INTEGER_PRINTF) && defined(_NEWLIB_VERSION))
#  define FT8XX_VSNPRINTF  vsniprintf //!< Function that formats the texts
#else
#  define FT8XX_VSNPRINTF  vsnprintf  //!< Function that formats the texts
#endif
#if defined(FT8XX_USE_INTEGER_PRINTF) && defined(_NEWLIB_VERSION)
#  define FT8XX_SNPRINTF   sniprintf  //!< Function that joins the two labels of a toggle
#else
#  define FT8XX_SNPRINTF   snprintf   //!< Function that joins the two labels of a toggle
#endif
//-----------------------------------------------------------------------------
/*! @brief Call the function of the family of the device (needs a local boolean 'Is80X' set with FT8XX_IS_FT80X())
 * @details FT8XX_FAMILY_CALL(CheckConfig, pComp, pConf) calls _FT80X_CheckConfig() for a FT800/FT801 or _FT81X_CheckConfig() for a FT810 to FT813
 */
#if defined(FT8XX_ONLY_FT80X)
#  define FT8XX_FAMILY_CALL(fn, ...)  (((void)Is80X), _FT80X_##fn(__VA_ARGS__))
#elif defined(FT8XX_USE_FT80X)
#  define FT8XX_FAMILY_CALL(fn, ...)  (Is80X ? _FT80X_##fn(__VA_ARGS__) : _FT81X_##fn(__VA_ARGS__))
#else
#  define FT8XX_FAMILY_CALL(fn, ...)  (((void)Is80X), _FT81X_##fn(__VA_ARGS__))
#endif
//-----------------------------------------------------------------------------
#ifdef __cplusplus
#  include <cstdint>
extern "C" {
#endif
//-----------------------------------------------------------------------------


//-----------------------------------------------------------------------------





//=============================================================================
// Prototypes for private functions
//=============================================================================
/*! @name Bus layer
 * The same transactions through the SPI interface or the I2C interface (FT800 and FT801 only: the I2C code is in FT80X.c).
 * SPI: one transaction = chip select active, address (3 bytes) then data. A transaction is kept open by a packet without terminate.
 * I2C: one transaction = start, device address + write, address (3 bytes), data, stop. A read is the address (no stop) then a restart and the read of the data, without dummy byte
 * @{
 */
/*! @brief Initialize the host interface
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] safeClock Set to 'true' for the first initialization: the SPI clock is limited to 11MHz until the system clock of the chip is enabled. The I2C is initialized only then
 * @param[in] spiMode Is the SPI mode of the initializations that follow the first one (bit width)
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_BusInit(FT8XX *pComp, const bool safeClock, const uint32_t spiMode);
/*! @brief Write bytes to the device
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *data Is the data to write
 * @param[in] size Is the count of bytes to write (0 with 'stop' only ends the open transaction: release of the chip select or stop condition)
 * @param[in] first Set to 'true' for the first packet of a transaction (start of the I2C transaction, not used by the SPI whose chip select is already active)
 * @param[in] stop Set to 'true' to end the transaction
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_BusWrite(FT8XX *pComp, const uint8_t* data, const size_t size, const bool first, const bool stop);
/*! @brief Read data from the device
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in,out] *buffer Starts with the 3 bytes of the address, then 'dummyCount' bytes (SPI only), then the 'dataSize' bytes read: the data is always at buffer[3 + dummyCount]
 * @param[in] dummyCount Is the count of dummy bytes of the read
 * @param[in] dataSize Is the count of bytes to read
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_BusRead(FT8XX *pComp, uint8_t* buffer, const size_t dummyCount, const size_t dataSize);
/*! @brief Write the data of an open transaction with a non-blocking transfer (DMA)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *data Is the data to write, it shall stay valid and unchanged up to the end of the transfer
 * @param[in] size Is the count of bytes to write
 * @param[in] stop Set to 'true' to end the transaction at the end of the transfer
 * @return Returns an #eERRORRESULT value enum: ERR__SPI_BUSY or ERR__I2C_BUSY if the transfer is in progress, ERR_NONE if the interface made it blocking
 */
static eERRORRESULT _FT8XX_BusWriteDMA(FT8XX *pComp, const uint8_t* data, const size_t size, const bool stop);
/*! @brief Read data from the device with a non-blocking transfer (DMA): the address is sent blocking, the data is received with the DMA
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *address Starts with the 3 bytes of the address, then 'dummyCount' bytes (SPI only)
 * @param[in] dummyCount Is the count of dummy bytes of the read
 * @param[out] *data Is where the data will be stored, it shall not be used up to the end of the transfer
 * @param[in] size Is the count of bytes to read
 * @return Returns an #eERRORRESULT value enum: ERR__SPI_BUSY or ERR__I2C_BUSY if the transfer is in progress, ERR_NONE if the interface made it blocking
 */
static eERRORRESULT _FT8XX_BusReadDMA(FT8XX *pComp, uint8_t* address, const size_t dummyCount, uint8_t* data, const size_t size);
/*! @brief Write data to a register of the FT8XX device, without the check of the DMA (used by FT8XX_CheckDMA() at the end of a transfer of commands)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the register address
 * @param[in] data Is the data to write
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_WriteRegisterNoCheck(FT8XX *pComp, const eFT8XX_Registers address, const uint32_t data);
/*! @brief Save the state of a non-blocking transfer just asked to the interface
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] error Is the result of the transfer function of the interface
 * @param[in] transactionNumber Is the transaction number given by the interface
 */
static void _FT8XX_SaveDMAstate(FT8XX *pComp, const eERRORRESULT error, const uint16_t transactionNumber);
/*! @brief Check that no DMA transfer is in progress before starting a new one
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum: ERR__SPI_OTHER_BUSY or ERR__I2C_OTHER_BUSY while the previous transfer is in progress
 */
static eERRORRESULT _FT8XX_CheckDMAavailable(FT8XX *pComp);
/*! @} */
//-----------------------------------------------------------------------------
/*! @brief Translate an address of the FT8XX memory map into the address of the device family (the FT80X has another memory map and other register addresses)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in,out] *address Is the address in the FT8XX memory map, replaced by the address of the device
 * @return Returns 'true' if the address exists on the device, 'false' if not (register of the FT81X that does not exist on the FT80X)
 */
static bool _FT8XX_DeviceAddress(const FT8XX *pComp, uint32_t* const address);
/*! @brief Measure the internal frequency of the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *frequency Is where the frequency measured will be stored (the time of the bus transactions is removed from the measure)
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_MeasureFrequency(FT8XX *pComp, uint32_t* frequency);
/*! @brief Trim the internal oscillator frequency of the FT8XX
 * @details Trim the internal oscillator (AN299): the value of REG_TRIM whose frequency is the closest to the wanted one is kept, and REG_FREQUENCY receives this frequency. One step of REG_TRIM is about 4% of the
 * frequency, so the frequency obtained is within about 2% of the wanted one (it can be above it)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] targetFreq Is the wanted frequency in Hz
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_TrimInternalOscillator(FT8XX *pComp, uint32_t targetFreq);
//-----------------------------------------------------------------------------
/*! @brief Update command buffer write pointer position to the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] incSize Is increment size to update
 * @param[in] refreshDevice Set to 'true' to refresh the REG_CMD_WRITE register on the device
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_CMD_UpdateBufferWritePointer(FT8XX *pComp, size_t incSize, bool refreshDevice);
/*! @brief Get command buffer read pointer position of the FT8XX
 * @details Read the REG_CMD_READ register and save it directly to `pComp->Cache.ReadBufferPointer`.
 * In case of co-processor error, the co-processor is automatically reinitialized.
 * In case of impossibility to reset, the function returns a general error and the device needs to be reset and reinitialized
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_CMD_GetBufferReadPointer(FT8XX *pComp);
//--- Reset the co-processor and the command buffer ---
static eERRORRESULT _FT8XX_CMD_Reset(FT8XX *pComp);
/*! @brief Send commands to the command buffer of the FT8XX device, without the display list overflow check of `FT8XX_CHECK_DL_OVERFLOW`
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *commands Is the array of commands to send
 * @param[in] count Is the count of commands (not the byte size) in the array to send
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_CMD_SendCommandsNoCheck(FT8XX *pComp, const uint32_t* commands, size_t count);
#ifdef FT8XX_CHECK_DL_OVERFLOW
/*! @brief Check that commands fit in the display list under construction (outside an update only)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] count Is the count of commands
 * @return Returns an #eERRORRESULT value enum: ERR__OVERFLOW if the commands do not fit
 */
static eERRORRESULT _FT8XX_CMD_CheckDLoverflow(FT8XX *pComp, const size_t count);
#endif
/*! @brief Get command buffer free space of the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns the command free space following last #_FT8XX_CMD_GetBufferReadPointer()
 */
static uint16_t _FT8XX_CMD_GetFreeSpace(FT8XX *pComp);
/*! @brief Send command RAM address to the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_CMD_SendRAMaddress(FT8XX *pComp);
//-----------------------------------------------------------------------------
/*! @brief Update the RAM_G FIFO write pointer position to the FT8XX
 * @warning This can not be perform in an update (using #FT8XX_CMD_StartUpdate())
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] incSize Is increment size to update
 * @param[in] refreshDevice Set to 'true' to refresh the REG_MEDIAFIFO_WRITE register on the device
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_RAMG_UpdateFIFOwritePointer(FT8XX *pComp, size_t incSize, bool refreshDevice);
/*! @brief Get the RAM_G FIFO read pointer position of the FT8XX
 * @details Read the REG_MEDIAFIFO_READ register and save it directly to `pComp->RAM_G_FIFO.RAMG_ReadBufferPointer`.
 * @warning This can not be perform in an update (using #FT8XX_CMD_StartUpdate())
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_RAMG_GetFIFOreadPointer(FT8XX *pComp);
/*! @brief Get RAM_G FIFO free space of the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns the RAM_G FIFO free space following last #_FT8XX_RAMG_GetFIFOreadPointer()
 */
static uint32_t _FT8XX_RAMG_GetFreeSpace(FT8XX *pComp);
/*! @brief Check the RAM_G FIFO space available until end of space allocated of the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] requested Is the size to check
 * @param[in] wait If 'true', the function will wait until there is enough space requested available. In case of update in progress, the 'wait' function will not be available
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_RAMG_CheckTheSpaceAvailable(FT8XX *pComp, const uint32_t requested, const bool wait);
/*! @brief Send RAM_G FIFO address to the FT8XX
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_RAMG_SendRAMaddress(FT8XX *pComp);
#ifdef FT8XX_USE_WIDGETS
//-----------------------------------------------------------------------------
/*! @brief Select the font of a widget
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] font Is the bitmap handle 0 to 31, or a ROM font 32 to 34 that is loaded in the handle 15
 * @param[out] *handle Is the bitmap handle to use in the command
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_WidgetFont(FT8XX *pComp, const uint8_t font, uint32_t* const handle);
/*! @brief Send the words of a command followed by a text
 * @details The text is zero terminated and padded with zeros to 4 bytes. A text longer than FT8XX_TEXT_BUFFER_SIZE is cut: the command is sent and #ERR__DATA_TRUNCATED is returned
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *head Is the words of the command before the text
 * @param[in] headCount Is the count of words of the head (4 at most)
 * @param[in] *text Is the text to send
 * @param[in] textLen Is the length of the text
 * @return Returns an #eERRORRESULT value enum
 */
static eERRORRESULT _FT8XX_SendWithText(FT8XX *pComp, const uint32_t* head, const size_t headCount, const char* text, const size_t textLen);
#endif
//-----------------------------------------------------------------------------
//! List of supported devices
const char* const FT8XX_DevicesNames[eFT8XX_DEVICE_COUNT] =
{
  "FT810",
  "FT811",
  "FT812",
  "FT813",
  "FT800",
  "FT801",
};
//-----------------------------------------------------------------------------





//********************************************************************************************************************
//=============================================================================
// [STATIC] Initialize the host interface
//=============================================================================
eERRORRESULT _FT8XX_BusInit(FT8XX *pComp, const bool safeClock, const uint32_t spiMode)
{
#ifdef FT8XX_I2C_DEFINED
  if (FT8XX_IS_I2C(pComp)) return _FT80X_I2C_BusInit(pComp, safeClock);   // The I2C interface is only for the FT800 and FT801
#endif
#ifdef FT8XX_SPI_DEFINED
  SPI_Interface* pSPI = GET_SPI_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pSPI == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pSPI->fnSPI_Init == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  uint32_t Clock = pComp->InterfaceClockSpeed;
  if (safeClock && (Clock > FT8XX_SPICLOCK_SAFE)) Clock = FT8XX_SPICLOCK_SAFE;
  return ERR_GENERATE(pSPI->fnSPI_Init(pSPI, pComp->SPIchipSelect, (safeClock ? STD_SPI_MODE0 : (eSPIInterface_Mode)spiMode), Clock));
#else
  (void)safeClock; (void)spiMode;
  return ERR_GENERATE(ERR__NOT_SUPPORTED);
#endif
}


//=============================================================================
// [STATIC] Write bytes to the device
//=============================================================================
eERRORRESULT _FT8XX_BusWrite(FT8XX *pComp, const uint8_t* data, const size_t size, const bool first, const bool stop)
{
#ifdef FT8XX_I2C_DEFINED
  if (FT8XX_IS_I2C(pComp)) return _FT80X_I2C_BusWrite(pComp, data, size, first, stop);
#endif
#ifdef FT8XX_SPI_DEFINED
  SPI_Interface* pSPI = GET_SPI_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pSPI == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pSPI->fnSPI_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  (void)first;
  SPIInterface_Packet PacketDesc = SPI_INTERFACE_TX_DATA_DESC(data, size, stop);
  return pSPI->fnSPI_Transfer(pSPI, &PacketDesc);
#else
  (void)data; (void)size; (void)first; (void)stop;
  return ERR__NOT_SUPPORTED;
#endif
}


//=============================================================================
// [STATIC] Read data from the device
//=============================================================================
eERRORRESULT _FT8XX_BusRead(FT8XX *pComp, uint8_t* buffer, const size_t dummyCount, const size_t dataSize)
{
#ifdef FT8XX_I2C_DEFINED
  if (FT8XX_IS_I2C(pComp)) return _FT80X_I2C_BusRead(pComp, buffer, dummyCount, dataSize);
#endif
#ifdef FT8XX_SPI_DEFINED
  SPI_Interface* pSPI = GET_SPI_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pSPI == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pSPI->fnSPI_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  SPIInterface_Packet PacketDesc = SPI_INTERFACE_RX_DATA_DESC(&buffer[0], (3 + dummyCount + dataSize), true);
  return pSPI->fnSPI_Transfer(pSPI, &PacketDesc);
#else
  (void)buffer; (void)dummyCount; (void)dataSize;
  return ERR__NOT_SUPPORTED;
#endif
}


//=============================================================================
// [STATIC] Write the data of an open transaction with a non-blocking transfer
//=============================================================================
eERRORRESULT _FT8XX_BusWriteDMA(FT8XX *pComp, const uint8_t* data, const size_t size, const bool stop)
{
#ifdef FT8XX_I2C_DEFINED
  if (FT8XX_IS_I2C(pComp))
  {
    uint16_t I2CtransactionNumber = 0;
    const eERRORRESULT I2Cerror = _FT80X_I2C_BusWriteDMA(pComp, data, size, stop, &I2CtransactionNumber);
    _FT8XX_SaveDMAstate(pComp, I2Cerror, I2CtransactionNumber);
    return I2Cerror;
  }
#endif
#ifdef FT8XX_SPI_DEFINED
  SPI_Interface* pSPI = GET_SPI_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pSPI == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pSPI->fnSPI_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  SPIInterface_Packet PacketDesc = SPI_INTERFACE_TX_DATA_DMA_DESC(data, true, size, stop);
  const eERRORRESULT Error = pSPI->fnSPI_Transfer(pSPI, &PacketDesc);
  _FT8XX_SaveDMAstate(pComp, Error, SPI_TRANSACTION_NUMBER_GET(PacketDesc.Config.Value));
  return Error;
#else
  (void)data; (void)size; (void)stop;
  return ERR__NOT_SUPPORTED;
#endif
}


//=============================================================================
// [STATIC] Read data from the device with a non-blocking transfer
//=============================================================================
eERRORRESULT _FT8XX_BusReadDMA(FT8XX *pComp, uint8_t* address, const size_t dummyCount, uint8_t* data, const size_t size)
{
#ifdef FT8XX_I2C_DEFINED
  if (FT8XX_IS_I2C(pComp))
  {
    uint16_t I2CtransactionNumber = 0;
    const eERRORRESULT I2Cerror = _FT80X_I2C_BusReadDMA(pComp, address, data, size, &I2CtransactionNumber); // No dummy byte on the I2C
    _FT8XX_SaveDMAstate(pComp, I2Cerror, I2CtransactionNumber);
    return I2Cerror;
  }
#endif
#ifdef FT8XX_SPI_DEFINED
  eERRORRESULT Error = _FT8XX_BusWrite(pComp, address, (3 + dummyCount), true, false);                       // Address and dummy bytes, the transaction stays open
  _FT8XX_RETURN_IF_ERROR;
  SPI_Interface* pSPI = GET_SPI_INTERFACE;                                                                   // Checked by _FT8XX_BusWrite()
  SPIInterface_Packet PacketDesc = SPI_INTERFACE_RX_DATA_DMA_WITH_DUMMYBYTE_DESC(0x00, data, true, size, true);
  Error = pSPI->fnSPI_Transfer(pSPI, &PacketDesc);
  _FT8XX_SaveDMAstate(pComp, Error, SPI_TRANSACTION_NUMBER_GET(PacketDesc.Config.Value));
  if ((Error != ERR_NONE) && (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig) == false))
    (void)_FT8XX_BusWrite(pComp, NULL, 0, false, true);                                                      // The transfer is not started: close the transaction
  return Error;
#else
  (void)address; (void)dummyCount; (void)data; (void)size;
  return ERR__NOT_SUPPORTED;
#endif
}


//=============================================================================
// [STATIC] Save the state of a non-blocking transfer just asked to the interface
//=============================================================================
void _FT8XX_SaveDMAstate(FT8XX *pComp, const eERRORRESULT error, const uint16_t transactionNumber)
{
  const eERRORRESULT Status = ERR_ERROR_Get(error);
  pComp->InternalConfig &= FT8XX_NO_DMA_TRANSFER_IN_PROGRESS_SET;
  FT8XX_TRANSACTION_NUMBER_CLEAR(pComp->InternalConfig);
  if ((Status == ERR__SPI_BUSY) || (Status == ERR__I2C_BUSY))                // The transfer is started and in progress
  {
    pComp->InternalConfig |= FT8XX_DMA_TRANSFER_IN_PROGRESS;
    pComp->InternalConfig |= FT8XX_TRANSACTION_NUMBER_SET(transactionNumber);
  }
}


//=============================================================================
// [STATIC] Check that no DMA transfer is in progress before starting a new one
//=============================================================================
eERRORRESULT _FT8XX_CheckDMAavailable(FT8XX *pComp)
{
  const eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  if (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig))              // The previous transfer is not finished: nothing new can be started
    return ERR_GENERATE(FT8XX_IS_I2C(pComp) ? ERR__I2C_OTHER_BUSY : ERR__SPI_OTHER_BUSY);
  return Error;
}

//-----------------------------------------------------------------------------




//********************************************************************************************************************
// FT8XX Driver API
//********************************************************************************************************************
//=============================================================================
// FT8XX device initialization
//=============================================================================
eERRORRESULT Init_FT8XX(FT8XX *pComp, const FT8XX_Config *pConf)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (pConf == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->fnGetCurrentms  == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if ((pConf->OscSource == FT8XX_INTERNAL_OSC) && (pComp->fnDelayus == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR); // fnDelayus required for internal oscillator trimming
#endif
  GPIO_Interface* pPD = GET_PD_INTERFACE;
  uint32_t StartTime;
  eERRORRESULT Error;
  pComp->InternalConfig = 0;

  //--- Device family -----------------------------------------
#if defined(FT8XX_ONLY_FT80X)
  if (pConf->Family != FT8XX_FAMILY_FT80X) return ERR_GENERATE(ERR__NOT_SUPPORTED);                                      // The driver is compiled with FT8XX_ONLY_FT80X
  pComp->InternalConfig |= FT8XX_FT80X_FAMILY;
#elif defined(FT8XX_USE_FT80X)
  if (pConf->Family == FT8XX_FAMILY_FT80X) pComp->InternalConfig |= FT8XX_FT80X_FAMILY;
#else
  if (pConf->Family != FT8XX_FAMILY_FT81X) return ERR_GENERATE(ERR__NOT_SUPPORTED);                                      // The driver is not compiled with FT8XX_USE_FT80X
#endif
  const bool Is80X = FT8XX_IS_FT80X(pComp->InternalConfig);
  Error = FT8XX_FAMILY_CALL(CheckConfig, pComp, pConf);                                                                  // Check the configuration with the limits of the family
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If the configuration cannot be done by the family then return the error

  //--- Configure the host interface (SPI or I2C) -------------
  Error = _FT8XX_BusInit(pComp, true, 0);                                                                                // Initialize the SPI interface in a safe clock (11MHz max)
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while initializing the host interface (the SPI is in a safe clock, 11MHz max) then return the error

  //--- Reset -------------------------------------------------
  if (pPD != NULL)
  {                                                                                                                      // Only if the PD pin is specified
    if (pPD->fnGPIO_SetState != NULL)
    {
      FT8XX_PIN_LOW(PD);        _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                     // Set PD pin low level
      FT8XX_PIN_OUTPUT(PD);     _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                     // Set PD pin as output
      FT8XX_DELAY_ms(6);                                                                                                 // The reset pulse for PD shall be minimum 5ms
      FT8XX_PIN_HIGH(PD);       _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                     // Set PD pin high level
      FT8XX_DELAY_ms(21);                                                                                                // Minimum time to allow from rising PD to first access is 20ms
    }
  }

  //--- Reset driver's internal data --------------------------
  pComp->Cache.WriteBufferPointer           = 0;                                                                         // Reset write pointer
  pComp->Cache.ReadBufferPointer            = 0;                                                                         // Reset read pointer
  pComp->Cache.UpdateCount                  = 0;                                                                         // Reset update count
  pComp->RAM_G_FIFO.RAMG_WriteBufferPointer = 0;                                                                         // Reset RAM_G FIFO buffer write pointer
  pComp->RAM_G_FIFO.RAMG_ReadBufferPointer  = 0;                                                                         // Reset RAM_G FIFO buffer read pointer
  pComp->RAM_G_FIFO.RAMG_DMAbytes           = 0;                                                                         // No transfer to the RAM_G FIFO
  pComp->RAM_G_FIFO.RAMG_FIFOsize           = 0;                                                                         // Reset RAM_G FIFO size
  pComp->GPIOsOutLevel &= (uint16_t)~FT8XX_REG_GPIOX_INT_N_PUSH_PULL;                                                    // INT_N output type: it is in the same register as the GPIOs levels,
  if (pConf->InterruptPinType == FT8XX_INT_N_PUSH_PULL) pComp->GPIOsOutLevel |= FT8XX_REG_GPIOX_INT_N_PUSH_PULL;         // written by every FT8XX_SetGPIOPinsOutputLevel()

  //--- Configure component clock and start the device -------
  Error = FT8XX_FAMILY_CALL(StartClock, pComp, pConf);                                                                   // Oscillator source and clock frequency (the order depends on the family), then ACTIVE
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while starting the clock then return the error
  FT8XX_DELAY_ms(FT8XX_INIT_BOOT_DELAY_MS);                                                                              // The boot-up process may take up to 300ms (See §4.8.4), so due to uncertainty we put 200ms and the rest will be by probing the REG_ID

  //--- Probe REG_ID ------------------------------------------
  uint32_t Value;
  StartTime = pComp->fnGetCurrentms();                                                                                   // Set a general timeout of 400ms (200ms + 200ms) for the boot-up
  do                                                                                                                     // Probing the REG_ID register
  {
    Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_ID, &Value);                                                          // Read the REG_ID register
    _FT8XX_RETURN_IF_ERROR;                                                                                              // If there is an error while calling FT8XX_ReadRegister() then return the error
    if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > FT8XX_INIT_REGID_TIMEOUT_MS) return ERR_GENERATE(ERR__DEVICE_TIMEOUT); // The boot-up process takes too long, abort (general timeout of 200ms for the boot-up)
    FT8XX_YIELD();
  } while (Value != FT8XX_REG_ID_DEFAULT_VALUE);                                                                         // Check the value

  //--- Wait for all others engines to finished their reset ---
  StartTime = pComp->fnGetCurrentms();                                                                                   // Set a general timeout of 400ms (200ms + 200ms) for the boot-up
  do                                                                                                                     // Probing the CPU reset register
  {
    Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CPURESET, &Value);                                                    // Read the CPU reset register
    _FT8XX_RETURN_IF_ERROR;                                                                                              // If there is an error while calling FT8XX_ReadRegister() then return the error
    if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > FT8XX_INIT_CPURESET_TIMEOUT_MS) return ERR_GENERATE(ERR__DEVICE_TIMEOUT); // The boot-up process takes too long, abort (general timeout of 200ms for the boot-up)
    FT8XX_YIELD();
  } while ((Value & FT8XX_REG_CPURESET_ENGINES_RESET_Mask) != FT8XX_REG_CPURESET_ALL_ENGINES_WORKING);                   // Check the value

  //--- Check which FT8XX it is (needed by the configuration of the touch screen) ---
  Error = FT8XX_ReadRegister(pComp, RamFT81X_CHIP_ID, &Value);                                                           // Read the CHIP_ID register (same address on all the devices)
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_ReadRegister() then return the error
  Error = FT8XX_FAMILY_CALL(IdentifyDevice, pComp, Value);                                                               // Check the chip ID of the family and set the device ID in the internal config
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If the chip is not of the expected family then return the error

  //--- Check and set clock frequency -------------------------
  const uint32_t FCLKfreq = FT8XX_FAMILY_CALL(FclkFrequency, pConf);                                                     // Frequency of the system clock of the family (12 MHz x the PLL multiplier)
  if (pConf->OscSource == FT8XX_INTERNAL_OSC)
       Error = _FT8XX_TrimInternalOscillator(pComp, FCLKfreq);                                                           // Trim the internal oscillator to the frequency of the system clock, as indicated in the AN299
  else Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_FREQUENCY, FCLKfreq);                                             // Write the measured FCLK value
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error

  //--- Set pin configuration ---------------------------------
  Error = FT8XX_FAMILY_CALL(ConfigurePinsStrength, pComp, pConf);                                                        // Pin drive strength and power down state (FT81X only)
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while configuring the pins then return the error

  //--- Configure Display -------------------------------------
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PCLK, 0);                                                              // Stop pixel clock of the LCD
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  // Horizontal configuration
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_HSIZE  , (uint32_t)pConf->DisplayConfig.Hsize  );                      // Set horizontal display pixel count
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_HCYCLE , (uint32_t)pConf->DisplayConfig.Hcycle );                      // Set horizontal total cycle count
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_HOFFSET, (uint32_t)pConf->DisplayConfig.Hoffset);                      // Set horizontal display start offset
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_HSYNC0 , (uint32_t)pConf->DisplayConfig.Hsync0 );                      // Set horizontal sync fall offset
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_HSYNC1 , (uint32_t)pConf->DisplayConfig.Hsync1 );                      // Set horizontal sync rise offset
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  // Vertical configuration
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_VSIZE  , (uint32_t)pConf->DisplayConfig.Vsize  );                      // Set vertical display pixel count
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_VCYCLE , (uint32_t)pConf->DisplayConfig.Vcycle );                      // Set vertical total cycle count
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_VOFFSET, (uint32_t)pConf->DisplayConfig.Voffset);                      // Set vertical display start offset
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_VSYNC0 , (uint32_t)pConf->DisplayConfig.Vsync0 );                      // Set vertical sync fall offset
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_VSYNC1 , (uint32_t)pConf->DisplayConfig.Vsync1 );                      // Set vertical sync rise offset
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  // Controller configuration
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_SWIZZLE , (uint32_t)pConf->DisplayConfig.Swizzle);                     // Set output RGB signal swizzle
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PCLK_POL, FT8XX_PCLK_POL_SET(pConf->DisplayConfig.PCLKpolarity)     ); // Set PCLK polarity
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CSPREAD , FT8XX_CSPREAD_TIME_SET(pConf->DisplayConfig.ClkSpreadTime)); // Set output clock spreading enable
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_DITHER  , FT8XX_REG_DITHER_SET(pConf->DisplayConfig.EnableDither)   ); // Set output dither enable
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error

  //--- Configure Touch ---------------------------------------
  Error = FT8XX_FAMILY_CALL(ConfigureTouch, pComp, pConf);                                                               // Touch controller (configuration code, Goodix reset...) of the family
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while configuring the touch then return the error

  //--- Configure Audio ---------------------------------------
  Error = FT8XX_AUDIO_SetVolume(pComp, 0, 0);                                                                            // Turn off the playback and synthesizer volume
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_AUDIO_SetVolume() then return the error
  Error = FT8XX_AUDIO_StopSound(pComp);                                                                                  // Stop the sound
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_AUDIO_StopSound() then return the error

  //--- Initialize Display ------------------------------------
  Error = FT8XX_ScreenRotate(pComp, pConf->DisplayConfig.ScreenRotation);                                                // Set screen and touch rotation
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_ScreenRotate() then return the error
  const uint32_t Cmds[] =
  {
    FT8XX_DLSTART,
    FT8XX_CLEAR_COLOR_RGB(0, 0, 0),
    FT8XX_CLEAR(1, 1, 1),
    FT8XX_END_DISPLAY_LIST,
    FT8XX_SWAP_DISPLAY_LIST,
  };
  Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));                                                 // Send the first display list
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_CMD_SendCommands() then return the error

  //--- Configure Backlight -----------------------------------
  Error = FT8XX_SetBacklightPWM(pComp, pConf->BacklightPWMfreqHz, pConf->BacklightPWMdutyCycle);                         // Set backlight PWM parameters
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_ConfigurePins() then return the error

  //--- Initialize GPIOs and start display --------------------
  Error = FT8XX_ConfigurePins(pComp, pConf->StartupPinsDirection, FT8XX_DISP_HIGH | (uint16_t)pConf->StartupPinsLevel);  // Configure pins and set DISP pin output high
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_ConfigurePins() then return the error

  //--- Configure PCLK ----------------------------------------
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PCLK, pConf->DisplayConfig.PCLKdiv);                                   // Now start clocking pixels to the LCD panel
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_FAMILY_CALL(AfterPCLK, pComp, pConf);                                                                    // FT80X: switch the clock to 36 MHz when needed (effective when REG_PCLK is not zero)
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling the family function then return the error
  Error = FT8XX_FAMILY_CALL(ConfigureROMsAndSPI, pComp, pConf);                                                          // ROMs power down and SPI width (FT81X only)
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling the family function then return the error
  if ((FT8XX_IS_I2C(pComp) == false) && ((pComp->InterfaceClockSpeed > FT8XX_SPICLOCK_SAFE) || (pConf->SPIbitWidth != FT8XX_1bitSPI_STANDARD)))
  {
#ifdef FT8XX_SPI_DEFINED
    const uint32_t Mode = (uint32_t)(SPI_MSB_FIRST | SPI_COMM_MODE0 | SPI_PIN_COUNT_SET(1 << pConf->SPIbitWidth));       // Generate SPI mode for the interface
    Error = _FT8XX_BusInit(pComp, false, Mode);                                                                          // Initialize the SPI interface at the desired speed and desired interface
    _FT8XX_RETURN_IF_ERROR;                                                                                              // If there is an error while initializing the SPI interface then return the error
#endif
  }                                                                                                                      // At this point, the wanted interface is normally fully configured

  //--- Configure RAM_G FIFO ----------------------------------
  if (pConf->RAM_G_FIFOsize > 0)
  {
    Error = FT8XX_RAMG_FIFOsizeConfiguration(pComp, (pConf->RAM_G_FIFOsize + 3u) & ~(uint32_t)0x3u);                     // Set FIFO aligned size (FT8XX_RAM_G_ALIGN_Mask would cut a size of 1 MB to 0)
    _FT8XX_RETURN_IF_ERROR;                                                                                              // If there is an error while calling FT8XX_ReadRegister() then return the error
  }
  else pComp->RAM_G_FIFO.RAMG_FIFOsize = 0;                                                                              // Force configuration of RAM_G FIFO in case of size 0

  //--- System interrupt enable -------------------------------
  return FT8XX_ConfigureInterrupt(pComp, pConf->SysInterruptFlags);                                                      // Configure interrupts to enable
}

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// Get actual device of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_GetDeviceID(FT8XX *pComp, eFT8XX_Devices* device)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (device == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  *device = (eFT8XX_Devices)(FT8XX_DEV_ID_GET(pComp->InternalConfig) + (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT800 : FT810)); // Get device found when initializing the module
  return ERR_NONE;
}

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// [STATIC] Translate an address of the FT8XX memory map into the address of the device
//=============================================================================
static bool _FT8XX_DeviceAddress(const FT8XX *pComp, uint32_t* const address)
{
#ifdef FT8XX_USE_FT80X
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return _FT80X_DeviceAddress(address); // The FT80X has another memory map
#else
  (void)pComp; (void)address;
#endif
  return true;
}


//=============================================================================
// Read data from a register of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_ReadRegister(FT8XX *pComp, const eFT8XX_Registers address, uint32_t* const data)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (data == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if ((address & FT8XX_ADDR_REGISTER_Mask) > RamFT8XX_SPECIAL_REG_EndAddress) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                               // A DMA transfer in progress keeps the bus
  _FT8XX_RETURN_IF_ERROR;
  const size_t ByteSize = FT8XX_REG_BYTES_GET(address);                                     // Get byte count to retrieve from register by the data bit count of the register
  if (ByteSize > 4) return ERR_GENERATE(ERR__NOT_SUPPORTED);                                // >32bit data is not supported by this function
  const size_t DummyCount = 1 + FT8XX_DUMMY_BYTE_ON_READ_GET(pComp->InternalConfig);
  uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The register does not exist on this device
  const uint32_t Command = Addr | FT8XX_ADDRESS_READ;

  //--- Fill address ---
  uint8_t Buffer[FT8XX_COMMANDS_RX_BUFFER_SIZE] = { (uint8_t)(Command >> 16), (uint8_t)(Command >> 8), (uint8_t)(Command >> 0), 0, 0, 0, 0, 0, 0 };

  //--- Transfer data ---
  Error = _FT8XX_BusRead(pComp, &Buffer[0], DummyCount, ByteSize);                          // Transfer the data in the buffer (the data is at Buffer[3 + DummyCount])
  _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                      // If there is an error while calling the bus read then return the error

  //--- Extract data (compatibility big and little endian) ---
  uint8_t* pBuf = &Buffer[3 + DummyCount];
  *data = (uint32_t)*pBuf++;
  if (ByteSize > 1) *data |= ((uint32_t)(*pBuf++) <<  8);
  if (ByteSize > 2) *data |= ((uint32_t)(*pBuf++) << 16);
  if (ByteSize > 3) *data |= ((uint32_t)(*pBuf++) << 24);
  return ERR_NONE;
}


//=============================================================================
// Write data to a register of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_WriteRegister(FT8XX *pComp, const eFT8XX_Registers address, const uint32_t data)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  const eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                         // A DMA transfer in progress keeps the bus
  _FT8XX_RETURN_IF_ERROR;
  return _FT8XX_WriteRegisterNoCheck(pComp, address, data);
}


//=============================================================================
// [STATIC] Write data to a register of the FT8XX device, without the check of the DMA
//=============================================================================
eERRORRESULT _FT8XX_WriteRegisterNoCheck(FT8XX *pComp, const eFT8XX_Registers address, const uint32_t data)
{
  if ((address & FT8XX_ADDR_REGISTER_Mask) > RamFT8XX_SPECIAL_REG_EndAddress) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const size_t ByteSize = FT8XX_REG_BYTES_GET(address);                                     // Get byte count to retrieve from register by the data bit count of the register
  if (ByteSize > 4) return ERR_GENERATE(ERR__NOT_SUPPORTED);                                // >32bit data is not supported by this function
  uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The register does not exist on this device
  const uint32_t Command = Addr | FT8XX_ADDRESS_WRITE;

  //--- Fill address and data ---
  uint8_t Buffer[FT8XX_COMMANDS_TX_BUFFER_SIZE] = { (uint8_t)(Command >> 16), (uint8_t)(Command >> 8), (uint8_t)(Command >> 0),
                                                    (uint8_t)(data >> 0), (uint8_t)(data >> 8), (uint8_t)(data >> 16), (uint8_t)(data >> 24) };

  //--- Send the data through the host interface ---
  return ERR_GENERATE(_FT8XX_BusWrite(pComp, &Buffer[0], (3 + ByteSize), true, true));      // Transfer the data in the buffer
}


//=============================================================================
// Check if there is a DMA communication with the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CheckDMA(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  eERRORRESULT Error = ERR_NONE;

  //--- Check DMA ---
  if (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig))
  {
    const uint16_t CurrTransactionNumber = FT8XX_TRANSACTION_NUMBER_GET(pComp->InternalConfig);
#ifdef FT8XX_I2C_DEFINED
    if (FT8XX_IS_I2C(pComp)) Error = _FT80X_I2C_CheckDMA(pComp, CurrTransactionNumber); // The I2C interface is only for the FT800 and FT801
#endif
#ifdef FT8XX_SPI_DEFINED
# ifdef FT8XX_BOTH_DEFINED
    if (FT8XX_IS_I2C(pComp) == false)
# endif
    {
      SPI_Interface* pSPI = GET_SPI_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
      if (pSPI == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
      if (pSPI->fnSPI_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
      SPIInterface_Packet PacketDesc = SPI_INTERFACE_CHECK_DMA_DESC(CurrTransactionNumber);
      Error = pSPI->fnSPI_Transfer(pSPI, &PacketDesc); // Send only the chip address and get the Ack flag, to return the status of the current transfer
      // Note: DMA flag is also cleared on fatal errors (not just completion) to avoid blocking all subsequent operations. The caller is expected to handle the error and potentially reinitialize the SPI bus
      if ((ERR_ERROR_Get(Error) != ERR__SPI_BUSY) && (ERR_ERROR_Get(Error) != ERR__SPI_OTHER_BUSY)) pComp->InternalConfig &= FT8XX_NO_DMA_TRANSFER_IN_PROGRESS_SET;
    }
#endif

    //--- End of the transfer ---
    if (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig) == false)
    {
      const size_t Words = FT8XX_DMA_CMD_WORDS_GET(pComp->InternalConfig);
      pComp->InternalConfig &= ~FT8XX_DMA_CMD_WORDS_Mask;
      const uint32_t FIFObytes = pComp->RAM_G_FIFO.RAMG_DMAbytes;
      pComp->RAM_G_FIFO.RAMG_DMAbytes = 0;
      if ((Error == ERR_NONE) && (FIFObytes > 0))                                              // The data is now in the RAM_G FIFO
      {
        pComp->RAM_G_FIFO.RAMG_WriteBufferPointer = (pComp->RAM_G_FIFO.RAMG_WriteBufferPointer + FIFObytes) % pComp->RAM_G_FIFO.RAMG_FIFOsize;
        return _FT8XX_WriteRegisterNoCheck(pComp, RegFT8XX_REG_MEDIAFIFO_WRITE, pComp->RAM_G_FIFO.RAMG_WriteBufferPointer);
      }
      if ((Error == ERR_NONE) && (Words > 0))                                                  // The commands are now in the command buffer: the co-processor can execute them
      {
        pComp->Cache.WriteBufferPointer = (pComp->Cache.WriteBufferPointer + (Words * sizeof(uint32_t))) & FT8XX_RAM_CMD_Mask; // The space has been checked before the transfer
        if (pComp->Cache.UpdateCount == 0) return _FT8XX_WriteRegisterNoCheck(pComp, RegFT8XX_REG_CMD_WRITE, pComp->Cache.WriteBufferPointer); // In an update, FT8XX_CMD_EndUpdate() writes it
      }
    }
  }
  return ERR_GENERATE(Error);
}


//=============================================================================
// Send an internal command to the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SendInternalCommand(FT8XX *pComp, const eFT8XX_Commands command, const uint8_t parameter)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (command > FT8XX_COMMAND_MAX_VALUE) return ERR_GENERATE(ERR__UNKNOWN_COMMAND);

  //--- Fill address and data ---
  // ACTIVE is 00 00 00 on the wire (datasheet). Measured on a FT812: 01000000 does not wake the device. The other commands are 01cccccc
  FT8XX_InternalCommand Buffer = { .Bytes = { (uint8_t)((command == CmdFT8XX_ACTIVE) ? 0x00 : (FT8XX_INTERNAL_COMMAND_FIXED_BITS | FT8XX_INTERNAL_COMMAND_SET(command))), parameter, 0x00 }, };

  //--- Send the data through the host interface ---
  const eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                       // A DMA transfer in progress keeps the bus
  _FT8XX_RETURN_IF_ERROR;
  return ERR_GENERATE(_FT8XX_BusWrite(pComp, &Buffer.Bytes[0], 3, true, true));           // Transfer the data in the buffer
}

//-----------------------------------------------------------------------------



//=============================================================================
// [STATIC] Update command buffer write pointer position to the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_CMD_UpdateBufferWritePointer(FT8XX *pComp, size_t incSize, bool refreshDevice)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif

  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);  // The write pointer of the commands sent with DMA is updated first
  _FT8XX_RETURN_IF_ERROR;

  //--- Overflow guard: check that we won't wrap past the read pointer ---
  const uint32_t newWP = (pComp->Cache.WriteBufferPointer + incSize) & FT8XX_RAM_CMD_Mask;
  if (pComp->Cache.UpdateCount > 0)
  {
    // In batch mode, the read pointer isn't refreshed. Check against cached value.
    // If the new WP would cross or equal the RP, the buffer is full/overflowed.
    const uint16_t fullness = (newWP - pComp->Cache.ReadBufferPointer) & FT8XX_RAM_CMD_Mask;
    if (fullness > (FT8XX_RAM_CMD_SIZE - sizeof(uint32_t))) return ERR_GENERATE(ERR__BUFFER_OVERRIDE);
  }

  pComp->Cache.WriteBufferPointer = newWP;
  if (refreshDevice && (pComp->Cache.UpdateCount == 0))
  {
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CMD_WRITE, pComp->Cache.WriteBufferPointer);
  }
  return Error;
}


//=============================================================================
// [STATIC] Get command buffer read pointer position of the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_CMD_GetBufferReadPointer(FT8XX *pComp)
{
  eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_READ, &pComp->Cache.ReadBufferPointer);  // Get the new buffer read pointer position
  _FT8XX_RETURN_IF_ERROR;                                                                                  // If there is an error while calling FT8XX_ReadRegister() then return the error
  if (pComp->Cache.ReadBufferPointer == FT8XX_REG_CMD_READ_ERROR_VALUE)                                    // The co-processor is in error
  {
    Error = _FT8XX_CMD_Reset(pComp);                                                                       // Reset co-processor and command buffer
    if (Error != ERR_NONE) return Error;
    if (pComp->fnCoprocessorError != NULL) pComp->fnCoprocessorError(pComp);                               // Tell the application that the frame in progress is lost
    return ERR_GENERATE(ERR__COPROCESSOR_ERROR);
  }
  return ERR_NONE;
}


//=============================================================================
// [STATIC] Reset the co-processor and the pointers of the command buffer
//=============================================================================
eERRORRESULT _FT8XX_CMD_Reset(FT8XX *pComp)
{
  eERRORRESULT Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CPURESET, FT8XX_REG_CPURESET_GRAPHIC_ENGINE_IN_RESET); // Reset co-processor
  if (Error != ERR_NONE) return ERR_GENERATE(ERR__GENERAL_ERROR);                                        // If there is an error while calling FT8XX_WriteRegister() then return a general error, the device needs to be reset and reinitialized
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CMD_READ, 0x0000);                                     // Reset buffer read pointer
  if (Error != ERR_NONE) return ERR_GENERATE(ERR__GENERAL_ERROR);                                        // If there is an error while calling FT8XX_WriteRegister() then return a general error, the device needs to be reset and reinitialized
  pComp->Cache.ReadBufferPointer  = 0;                                                                   // Reset read pointer
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CMD_WRITE, 0x0000);                                    // Reset buffer write pointer
  if (Error != ERR_NONE) return ERR_GENERATE(ERR__GENERAL_ERROR);                                        // If there is an error while calling FT8XX_WriteRegister() then return a general error, the device needs to be reset and reinitialized
  pComp->Cache.WriteBufferPointer = 0;                                                                   // Reset write pointer
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CPURESET, FT8XX_REG_CPURESET_GRAPHIC_ENGINE_WORKING);  // Restart co-processor
  if (Error != ERR_NONE) return ERR_GENERATE(ERR__GENERAL_ERROR);                                        // If there is an error while calling FT8XX_WriteRegister() then return a general error, the device needs to be reset and reinitialized

  //--- Configure the media FIFO again ------------------
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize > 0)                                                               // Sent directly in the empty command buffer
  {
    const uint32_t Address = (RamFT8XX_RAM_G_StartAddress + FT81X_RAM_G_SIZE - pComp->RAM_G_FIFO.RAMG_FIFOsize);
    const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_MEDIAFIFO), FT8XX_SWAP_IF_NEEDED(Address), FT8XX_SWAP_IF_NEEDED(pComp->RAM_G_FIFO.RAMG_FIFOsize) };
    Error = _FT8XX_CMD_SendRAMaddress(pComp);
    if (Error == ERR_NONE) Error = _FT8XX_BusWrite(pComp, (const uint8_t*)&Cmds[0], sizeof(Cmds), false, true);
    if (Error == ERR_NONE) Error = _FT8XX_CMD_UpdateBufferWritePointer(pComp, sizeof(Cmds), true);
    if (Error != ERR_NONE) return ERR_GENERATE(ERR__GENERAL_ERROR);
    pComp->RAM_G_FIFO.RAMG_WriteBufferPointer = 0;
    pComp->RAM_G_FIFO.RAMG_ReadBufferPointer  = 0;
  }
  return ERR_NONE;
}


//=============================================================================
// Reset the co-processor of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CMD_ResetCoprocessor(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;

  //--- Abandon an update in progress ---
  if (pComp->Cache.UpdateCount > 0)
  {
    pComp->Cache.UpdateCount = 0;
    Error = _FT8XX_BusWrite(pComp, NULL, 0, false, true);                                    // Release the transaction of the update
    _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;
  }

  //--- Reset ---
  Error = _FT8XX_CMD_Reset(pComp);
  _FT8XX_RETURN_IF_ERROR;
  return FT8XX_CMD_WaitEndGPUprocess(pComp);                                                 // The media FIFO is configured again at the return
}


//=============================================================================
// [STATIC] Get command buffer free space of the FT8XX
//=============================================================================
uint16_t _FT8XX_CMD_GetFreeSpace(FT8XX *pComp)
{
  const uint16_t Fullness = (uint16_t)((pComp->Cache.WriteBufferPointer - pComp->Cache.ReadBufferPointer) & FT8XX_RAM_CMD_Mask); // Get the fullness
  const uint16_t MaxUsable = FT8XX_RAM_CMD_SIZE - sizeof(uint32_t);                                                              // Get the max usable space
  return ((Fullness <= MaxUsable) ? (MaxUsable - Fullness) : 0);
}


//=============================================================================
// Check the command buffer space available of the FT8XX
//=============================================================================
eERRORRESULT FT8XX_CMD_CheckTheSpaceAvailable(FT8XX *pComp, const uint16_t requested, const bool wait)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->fnGetCurrentms  == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint16_t FreeSpace;
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                          // In an update the free space is computed with the cached pointers
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t StartTime = pComp->fnGetCurrentms();
  do
  {
    //--- Check space availability ---
    if (pComp->Cache.UpdateCount == 0) Error = _FT8XX_CMD_GetBufferReadPointer(pComp); // Get read pointer only if not in an update
    _FT8XX_RETURN_IF_ERROR;                                                            // If there is an error while calling _FT8XX_CMD_GetBufferReadPointer() then return the error
    FreeSpace = _FT8XX_CMD_GetFreeSpace(pComp);                                        // Get the free space
    if (requested > FreeSpace)                                                         // Not enough space?
    {
      if (pComp->Cache.UpdateCount > 0) break;                                         // If in an update, break
      if (wait) FT8XX_DELAY_ms(5);                                                     // If wait asked, wait 5ms
    }
    else break;                                                                        // Enough space? break
    if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > FT8XX_GPU_PROCESS_TIMEOUT_MS) return ERR_GENERATE(ERR__DEVICE_TIMEOUT);
    FT8XX_YIELD();
  }
  while (wait);
  return (requested > FreeSpace) ? ERR_GENERATE(ERR__NOT_ENOUGH_SPACE) : ERR_NONE;
}


//=============================================================================
// [STATIC] Send command RAM address to the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_CMD_SendRAMaddress(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif

  //--- Fill address ---
  uint32_t Addr = RamFT8XX_RAM_CMD_StartAddress + pComp->Cache.WriteBufferPointer;
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED);
  const uint32_t Command = Addr | FT8XX_ADDRESS_WRITE;
  uint8_t Buffer[3] = { (uint8_t)(Command >> 16), (uint8_t)(Command >> 8), (uint8_t)(Command >> 0) };

  //--- Send the address through the host interface ---
  return ERR_GENERATE(_FT8XX_BusWrite(pComp, &Buffer[0], sizeof(Buffer), true, false)); // Transfer the address in the buffer to the FT8XX, keep the transaction open (CS active or no stop)
}


//=============================================================================
// Start updating the content of the frame of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CMD_StartUpdate(FT8XX *pComp)
{
  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;                           // If there is an error while calling FT8XX_CheckDMA() then return the error

  //--- Update the count ---
  if (pComp->Cache.UpdateCount >= UINT_FAST8_MAX) return ERR_GENERATE(ERR__OUT_OF_RANGE);
  ++pComp->Cache.UpdateCount;

  //--- Read current read pointer position ---
  if (pComp->Cache.UpdateCount == 1)
  {
    Error = _FT8XX_CMD_GetBufferReadPointer(pComp); // Only on the first start update
    _FT8XX_RETURN_IF_ERROR;                         // If there is an error while calling _FT8XX_CMD_GetBufferReadPointer() then return the error
    Error = _FT8XX_CMD_SendRAMaddress(pComp);       // Send command buffer address start
  }
  return Error;
}


//=============================================================================
// Send commands to the command buffer of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CMD_SendCommands(FT8XX *pComp, const uint32_t* commands, size_t count)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
#ifdef FT8XX_CHECK_DL_OVERFLOW
  const eERRORRESULT Error = _FT8XX_CMD_CheckDLoverflow(pComp, count);
  _FT8XX_RETURN_IF_ERROR;
#endif
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, commands, count);
}


#ifdef FT8XX_CHECK_DL_OVERFLOW
//=============================================================================
// [STATIC] Check that the commands fit in the display list under construction
//=============================================================================
eERRORRESULT _FT8XX_CMD_CheckDLoverflow(FT8XX *pComp, const size_t count)
{
  if (pComp->Cache.UpdateCount > 0) return ERR_NONE;                                             // The registers cannot be read inside an update
  uint32_t ReadPointer = 0, DLoffset = 0;
  eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_READ, &ReadPointer);           // The commands already sent but not yet executed are counted too
  _FT8XX_RETURN_IF_ERROR;
  if (ReadPointer == FT8XX_REG_CMD_READ_ERROR_VALUE) return ERR_NONE;                            // The co-processor is in error: the normal path resets it
  Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_DL, &DLoffset);
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t Pending = (pComp->Cache.WriteBufferPointer - ReadPointer) & FT8XX_RAM_CMD_Mask; // Bytes of the command buffer that the co-processor did not execute yet
  if (((uint64_t)DLoffset + Pending + ((uint64_t)count * sizeof(uint32_t)) + sizeof(uint32_t)) > ((uint64_t)FT8XX_DL_MAX_ENTRIES * sizeof(uint32_t))) // + 4: the final DISPLAY
    return ERR_GENERATE(ERR__OVERFLOW);
  return ERR_NONE;
}
#endif


#define FT8XX_CMD_DATA_WAIT_SIZE  ( 1024u ) //!< FT8XX_CMD_SendData() waits this free space (or the end of its data) before sending a part
#define FT8XX_LOGO_DURATION_MS    ( 2600u ) //!< Time without access to the chip after CMD_LOGO (2.5 s for the animation)


//=============================================================================
// Send the data of a command to the command buffer of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CMD_SendData(FT8XX *pComp, const uint8_t* data, uint32_t size)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->fnGetCurrentms == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (size == 0) return ERR_NONE;
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                                 // In an update the free space is computed with the cached pointers
  _FT8XX_RETURN_IF_ERROR;

  //--- Check the space of an update --------------------
  if (pComp->Cache.UpdateCount > 0)                                                           // The co-processor cannot empty the command buffer during an update: all the data has to fit
  {
    if (size > (FT8XX_RAM_CMD_SIZE - sizeof(uint32_t))) return ERR_GENERATE(ERR__OUT_OF_RANGE);
    Error = FT8XX_CMD_CheckTheSpaceAvailable(pComp, (uint16_t)((size + 3u) & ~(uint32_t)0x3u), false);
    _FT8XX_RETURN_IF_ERROR;
  }

  //--- Send the whole words by parts -------------------
  uint32_t StartTime = pComp->fnGetCurrentms();
  while (size >= sizeof(uint32_t))                                                            // The bytes are in the order of the memory: sent from the buffer of the caller, no swap
  {
    //--- Free space ---
    const uint32_t Aligned = size & ~(uint32_t)0x3u;
    if (pComp->Cache.UpdateCount == 0)
    {
      Error = _FT8XX_CMD_GetBufferReadPointer(pComp);
      _FT8XX_RETURN_IF_ERROR;
    }
    uint32_t Part = (uint32_t)_FT8XX_CMD_GetFreeSpace(pComp) & ~(uint32_t)0x3u;               // Send as much as the free space allows
    if (Part > Aligned) Part = Aligned;
    if ((Part < Aligned) && (Part < FT8XX_CMD_DATA_WAIT_SIZE))                                // Not enough yet: ask again without pause, the co-processor empties the buffer fast
    {
      if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > FT8XX_GPU_PROCESS_TIMEOUT_MS) return ERR_GENERATE(ERR__DEVICE_TIMEOUT);
      FT8XX_YIELD();
      continue;
    }

    //--- Send a part ---
    if (pComp->Cache.UpdateCount == 0)
    {
      Error = _FT8XX_CMD_SendRAMaddress(pComp);
      _FT8XX_RETURN_IF_ERROR;
    }
    Error = _FT8XX_BusWrite(pComp, data, Part, false, (pComp->Cache.UpdateCount == 0));
    _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;
    Error = _FT8XX_CMD_UpdateBufferWritePointer(pComp, Part, (pComp->Cache.UpdateCount == 0));
    _FT8XX_RETURN_IF_ERROR;
    data += Part; size -= Part;
    StartTime = pComp->fnGetCurrentms();                                                      // The timeout is the one of a part
  }

  //--- Send the last bytes, padded with zeros ----------
  if (size > 0)
  {
    uint32_t Last = 0;
    memcpy(&Last, data, size);
    Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Last, 1);
  }
  return Error;
}


//=============================================================================
// Send commands to the command buffer of the FT8XX device, with DMA
//=============================================================================
eERRORRESULT FT8XX_CMD_SendCommandsWithDMA(FT8XX *pComp, const uint32_t* commands, size_t count)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((commands == NULL) && (count > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (count == 0) return ERR_NONE;
  if (count > ((FT8XX_RAM_CMD_SIZE - sizeof(uint32_t)) / sizeof(uint32_t))) return ERR_GENERATE(ERR__OUT_OF_RANGE); // The free space never exceeds the buffer size minus 4 bytes

  //--- Check DMA ---
  eERRORRESULT Error = _FT8XX_CheckDMAavailable(pComp);
  _FT8XX_RETURN_IF_ERROR;

  //--- Check space availability ---
#ifdef FT8XX_CHECK_DL_OVERFLOW
  Error = _FT8XX_CMD_CheckDLoverflow(pComp, count);
  _FT8XX_RETURN_IF_ERROR;
#endif
  const uint16_t Size = (uint16_t)(count * sizeof(uint32_t));                                  // Compute size to send in bytes
  Error = FT8XX_CMD_CheckTheSpaceAvailable(pComp, Size, true);                                 // Check the space available
  _FT8XX_RETURN_IF_ERROR;

  //--- Send address ---
  if (pComp->Cache.UpdateCount == 0)                                                           // Only if not in an update
  {
    Error = _FT8XX_CMD_SendRAMaddress(pComp);                                                  // Send command buffer address start
    _FT8XX_RETURN_IF_ERROR;
  }

  //--- Send the data through the host interface ---
  Error = _FT8XX_BusWriteDMA(pComp, (const uint8_t*)commands, Size, (pComp->Cache.UpdateCount == 0)); // The transaction is closed at the end of the transfer if not in an update
  if (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig))
  {
    pComp->InternalConfig |= FT8XX_DMA_CMD_WORDS_SET(count);                                   // FT8XX_CheckDMA() updates the write pointer at the end of the transfer
    return ERR_GENERATE(Error);
  }
  if (Error != ERR_NONE)                                                                       // The transfer is not started
  {
    if (pComp->Cache.UpdateCount == 0) (void)_FT8XX_BusWrite(pComp, NULL, 0, false, true);     // Close the transaction opened by this function
    return ERR_GENERATE(Error);
  }

  //--- Update the write pointer ---
  return _FT8XX_CMD_UpdateBufferWritePointer(pComp, Size, (pComp->Cache.UpdateCount == 0));    // The interface made the transfer blocking: it is finished
}


//=============================================================================
// [STATIC] Send commands to the command buffer of the FT8XX device, without the display list overflow check
//=============================================================================
eERRORRESULT _FT8XX_CMD_SendCommandsNoCheck(FT8XX *pComp, const uint32_t* commands, size_t count)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif

  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;                                                                               // If there is an error while calling FT8XX_CheckDMA() then return the error

  //--- Check space availability ---
  const size_t ByteSize = count * sizeof(uint32_t);                                                     // Compute size to send in bytes
  if (ByteSize > (FT8XX_RAM_CMD_SIZE - sizeof(uint32_t))) return ERR_GENERATE(ERR__OUT_OF_RANGE);       // The free space never exceeds the buffer size minus 4 bytes
  const uint16_t Size = (uint16_t)ByteSize;
  Error = FT8XX_CMD_CheckTheSpaceAvailable(pComp, Size, true);                                          // Check the space available
  _FT8XX_RETURN_IF_ERROR;                                                                               // If there is an error while calling FT8XX_CMD_CheckTheSpaceAvailable() then return the error

  //--- Send address ---
  if (pComp->Cache.UpdateCount == 0)                                                                    // Only if not in an update
  {
    Error = _FT8XX_CMD_SendRAMaddress(pComp);                                                           // Send command buffer address start
    _FT8XX_RETURN_IF_ERROR;                                                                             // If there is an error while calling _FT8XX_CMD_SendRAMaddress() then return the error
  }

  //--- Send the data through the host interface ---
  Error = _FT8XX_BusWrite(pComp, (const uint8_t*)commands, Size, false, pComp->Cache.UpdateCount == 0); // Transfer the data (the transaction is closed if not in an update)
  _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                                  // If there is an error while calling the bus write then return the error

  //--- Update the write pointer ---
  return _FT8XX_CMD_UpdateBufferWritePointer(pComp, Size, (pComp->Cache.UpdateCount == 0));             // Update write pointer in the device only if not in an update
}


//=============================================================================
// End updating the content of the frame of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CMD_EndUpdate(FT8XX *pComp)
{
  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;                                        // If there is an error while calling FT8XX_CheckDMA() then return the error

  //--- Update the count ---
  const bool WasInUpdate = (pComp->Cache.UpdateCount > 0);
  if (WasInUpdate) --pComp->Cache.UpdateCount;
  if (pComp->Cache.UpdateCount == 0)                             // Update write pointer only if UpdateCount is zero
  {
    if (WasInUpdate)                                             // The commands of the update were sent with the chip select kept active: release it, else the write of REG_CMD_WRITE would be sent as commands
    {
      Error = _FT8XX_BusWrite(pComp, NULL, 0, false, true);      // Only ends the transaction (releases the chip select or sends the stop condition)
      _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                       // If there is an error while calling the bus write then return the error
    }
    Error = _FT8XX_CMD_UpdateBufferWritePointer(pComp, 0, true);
  }
  return Error;
}


//=============================================================================
// Abort an in-progress update batch and release the bus
//=============================================================================
eERRORRESULT FT8XX_CMD_AbortUpdate(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount == 0) return ERR_NONE; // Nothing to abort

  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  if (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig)) return Error; // A transfer in progress cannot be stopped: call again after its end

  //--- Force the end of the transaction (CS deassert or stop condition) ---
  Error = _FT8XX_BusWrite(pComp, NULL, 0, false, true);

  //--- Reset update state ---
  pComp->Cache.UpdateCount = 0;

  //--- Resync write pointer with device ---
  // The commands partially written during the aborted update are discarded: REG_CMD_WRITE was not changed since the start of the update
  // (the read pointer can be behind it if the co-processor did not execute all the previous commands, so it must not be used)
  eERRORRESULT SyncError = _FT8XX_CMD_GetBufferReadPointer(pComp);
  if (SyncError == ERR_NONE) SyncError = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_WRITE, &pComp->Cache.WriteBufferPointer);
  if ((Error == ERR_NONE) && (SyncError != ERR_NONE)) Error = SyncError;

  return Error;
}


//=============================================================================
// Wait until the end of the GPU command FIFO processing of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_CMD_WaitEndGPUprocess(FT8XX *pComp)
{
  return FT8XX_CMD_WaitEndGPUprocessTimeout(pComp, FT8XX_GPU_PROCESS_TIMEOUT_MS);
}


//=============================================================================
// Wait until the end of the GPU command FIFO processing of the FT8XX device, with a timeout
//=============================================================================
eERRORRESULT FT8XX_CMD_WaitEndGPUprocessTimeout(FT8XX *pComp, uint32_t timeoutMs)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress

  //--- Update write pointer ---
  eERRORRESULT Error = _FT8XX_CMD_UpdateBufferWritePointer(pComp, 0, true);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling _FT8XX_CMD_UpdateBufferWritePointer() then return the error

  //--- Wait end processing ---
  const uint32_t StartTime = pComp->fnGetCurrentms();
  do
  {
    //--- Get read position ---
    Error = _FT8XX_CMD_GetBufferReadPointer(pComp);
    _FT8XX_RETURN_IF_ERROR;                                                  // If there is an error while calling _FT8XX_CMD_GetBufferReadPointer() then return the error
    if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > timeoutMs) return ERR_GENERATE(ERR__DEVICE_TIMEOUT);
    FT8XX_YIELD();
  }
  while (pComp->Cache.WriteBufferPointer != pComp->Cache.ReadBufferPointer);
  return ERR_NONE;
}

//-----------------------------------------------------------------------------



//=============================================================================
// Configure the size of the RAM_G FIFO (from the end of the RAM_G) of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_RAMG_FIFOsizeConfiguration(FT8XX *pComp, uint32_t size)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED); // No media FIFO on the FT80X
  if ((size & 0x3) != 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);                 // Size shall be 4-byte aligned
  if (size > FT81X_RAM_G_SIZE) return ERR_GENERATE(ERR__OUT_OF_RANGE);                // The FIFO is in the RAM_G, it cannot be larger (the base address would be below 0)
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);          // Impossible to do this with an update in progress

  //--- Send the FIFO configuration ---
  const uint32_t Address = (RamFT8XX_RAM_G_StartAddress + FT81X_RAM_G_SIZE - size);
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_MEDIAFIFO), FT8XX_SWAP_IF_NEEDED(Address), FT8XX_SWAP_IF_NEEDED(size) }; // Commands to do configure the RAM_G FIFO
  const eERRORRESULT Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;                                                                                                // If there is an error while calling FT8XX_CMD_SendCommands() then return the error
  pComp->RAM_G_FIFO.RAMG_WriteBufferPointer = 0;                                                                         // Set write pointer at origin
  pComp->RAM_G_FIFO.RAMG_ReadBufferPointer  = 0;                                                                         // Set read pointer at origin
  pComp->RAM_G_FIFO.RAMG_FIFOsize           = size;                                                                      // Save configured size for checks

  //--- Check end of command execution ---
  return FT8XX_CMD_WaitEndGPUprocess(pComp);
}


#define FT8XX_RAMG_ALIGN4(size)  ( ((uint32_t)(size) + 3u) & ~(uint32_t)0x3u ) //!< Size aligned on 4 bytes (FT8XX_RAMG_SendData() sends the last bytes padded to 4 bytes)

//=============================================================================
// [STATIC] Update the RAM_G FIFO write pointer position to the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_RAMG_UpdateFIFOwritePointer(FT8XX *pComp, size_t incSize, bool refreshDevice)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize == 0) return ERR_NONE;
#endif
  eERRORRESULT Error = ERR_NONE;
  pComp->RAM_G_FIFO.RAMG_WriteBufferPointer = (pComp->RAM_G_FIFO.RAMG_WriteBufferPointer + incSize) % pComp->RAM_G_FIFO.RAMG_FIFOsize; // Update cache write pointer
  if (refreshDevice)                                                                                                                   // Refresh device pointer if ask
  {
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_MEDIAFIFO_WRITE, pComp->RAM_G_FIFO.RAMG_WriteBufferPointer);                       // Write the new RAM_G FIFO write pointer position (relative address)
  }
  return Error;
}


//=============================================================================
// [STATIC] Get the RAM_G FIFO read pointer position of the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_RAMG_GetFIFOreadPointer(FT8XX *pComp)
{
  uint32_t Offset;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_MEDIAFIFO_READ, &Offset);
  _FT8XX_RETURN_IF_ERROR;

  // REG_MEDIAFIFO_READ returns an offset relative to the FIFO base address.
  // Validate that the offset falls within the configured FIFO region.
  if (Offset >= pComp->RAM_G_FIFO.RAMG_FIFOsize) return ERR_GENERATE(ERR__OUT_OF_RANGE);

  pComp->RAM_G_FIFO.RAMG_ReadBufferPointer = Offset;
  return ERR_NONE;
}


//=============================================================================
// [STATIC] Get RAM_G FIFO free space of the FT8XX
//=============================================================================
uint32_t _FT8XX_RAMG_GetFreeSpace(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return 0;
#endif
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize == 0) return 0;
  // Both pointers are offsets lower than the size: the size is added before the subtraction (an unsigned wrap would only be right for a size that is a power of 2)
  const uint32_t Fullness  = (pComp->RAM_G_FIFO.RAMG_WriteBufferPointer + pComp->RAM_G_FIFO.RAMG_FIFOsize - pComp->RAM_G_FIFO.RAMG_ReadBufferPointer) % pComp->RAM_G_FIFO.RAMG_FIFOsize; // Get the fullness
  const uint32_t MaxUsable = pComp->RAM_G_FIFO.RAMG_FIFOsize - sizeof(uint32_t); // Max usable space (reserve 4 bytes to distinguish full from empty)
  return ((Fullness <= MaxUsable) ? (MaxUsable - Fullness) : 0);                 // Get the free space, clamped to 0 on stale pointer
}


//=============================================================================
// [STATIC] Check the RAM_G FIFO space available until end of space allocated of the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_RAMG_CheckTheSpaceAvailable(FT8XX *pComp, const uint32_t requested, const bool wait)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->fnGetCurrentms  == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t FreeSpace;
  eERRORRESULT Error = ERR_NONE;

  const uint32_t StartTime = pComp->fnGetCurrentms();
  do
  {
    //--- Check space availability ---
    Error = _FT8XX_RAMG_GetFIFOreadPointer(pComp); // Get read pointer only if not in an update
    _FT8XX_RETURN_IF_ERROR;                        // If there is an error while calling _FT8XX_RAMG_GetFIFOreadPointer() then return the error
    FreeSpace = _FT8XX_RAMG_GetFreeSpace(pComp);   // Get the free space
    if (requested > FreeSpace)                     // Not enough space?
    {
      if (pComp->Cache.UpdateCount > 0) break;     // If in an update, break
      if (wait) FT8XX_DELAY_ms(5);                 // If wait asked, wait 5ms
    }
    else break;                                    // Enough space? break
    if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > FT8XX_GPU_PROCESS_TIMEOUT_MS) return ERR_GENERATE(ERR__DEVICE_TIMEOUT);
    FT8XX_YIELD();
  }
  while (wait);
  return (requested > FreeSpace) ? ERR_GENERATE(ERR__NOT_ENOUGH_SPACE) : ERR_NONE;
}


//=============================================================================
// [STATIC] Send RAM_G FIFO address to the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_RAMG_SendRAMaddress(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif

  //--- Fill address ---
  const uint32_t Command = (RamFT8XX_RAM_G_StartAddress + (FT81X_RAM_G_SIZE - pComp->RAM_G_FIFO.RAMG_FIFOsize) + pComp->RAM_G_FIFO.RAMG_WriteBufferPointer) | FT8XX_ADDRESS_WRITE;
  uint8_t Buffer[3] = { (uint8_t)(Command >> 16), (uint8_t)(Command >> 8), (uint8_t)(Command >> 0) };

  //--- Send the address through the host interface ---
  return ERR_GENERATE(_FT8XX_BusWrite(pComp, &Buffer[0], sizeof(Buffer), true, false)); // Transfer the address in the FIFO to the FT8XX, keep the transaction open
}


//=============================================================================
// Get the free space of the RAM_G FIFO of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_RAMG_GetFreeSpace(FT8XX *pComp, uint32_t* const freeBytes)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (freeBytes == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                 // Impossible to do this with an update in progress
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize < sizeof(uint32_t)) return ERR_GENERATE(ERR__OUT_OF_MEMORY);
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;
  Error = _FT8XX_RAMG_GetFIFOreadPointer(pComp);
  _FT8XX_RETURN_IF_ERROR;
  *freeBytes = _FT8XX_RAMG_GetFreeSpace(pComp);
  return ERR_NONE;
}


//=============================================================================
// Send data to the RAM_G FIFO of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_RAMG_SendData(FT8XX *pComp, const uint8_t* data, uint32_t size)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                                                   // Impossible to do this with an update in progress
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize < sizeof(uint32_t)) return ERR_GENERATE(ERR__OUT_OF_MEMORY);
  if (FT8XX_RAMG_ALIGN4(size) > (pComp->RAM_G_FIFO.RAMG_FIFOsize - sizeof(uint32_t))) return ERR_GENERATE(ERR__OUT_OF_MEMORY); // There is no possibility to store the data (aligned on 4 bytes) in the FIFO (4 bytes are always kept free)
  uint32_t PageRemData;

  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;                                                                                                      // If there is an error while calling FT8XX_CheckDMA() then return the error

  //--- Cut data to write into pages ---
  uint32_t SizeAlign = (size & ~0x3u);                                                                                         // Work only on 4-bytes multiple data
  while (SizeAlign > 0)                                                                                                        // Here page defines a FIFO with no auto-wrapping
  {
    PageRemData = pComp->RAM_G_FIFO.RAMG_FIFOsize - pComp->RAM_G_FIFO.RAMG_WriteBufferPointer;                                 // Get how many bytes remain until the end of FIFO
    PageRemData = (SizeAlign < PageRemData ? SizeAlign : PageRemData);                                                         // Get the least remaining bytes to write between remain size and remain in page
    SizeAlign -= PageRemData;

    //--- Check space availability ---
    Error = _FT8XX_RAMG_CheckTheSpaceAvailable(pComp, PageRemData, true);                                                      // Wait the space availability
    _FT8XX_RETURN_IF_ERROR;                                                                                                    // If there is an error while calling _FT8XX_RAMG_CheckTheSpaceAvailable() then return the error

    //--- Send address ---
    Error = _FT8XX_RAMG_SendRAMaddress(pComp);                                                                                 // Send the address
    _FT8XX_RETURN_IF_ERROR;                                                                                                    // If there is an error while calling _FT8XX_RAMG_SendRAMaddress() then return the error

    //--- Write data ---
    Error = _FT8XX_BusWrite(pComp, data, PageRemData, false, true);                                                            // Transfer the data to the FIFO to the FT8XX and close the transaction
    _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                                                       // If there is an error while calling the bus write then return the error
    data      += PageRemData;

    //--- Update write pointer ---
    Error = _FT8XX_RAMG_UpdateFIFOwritePointer(pComp, PageRemData, true);                                                      // Update FIFO write pointer
    _FT8XX_RETURN_IF_ERROR;                                                                                                    // If there is an error while calling _FT8XX_RAMG_UpdateFIFOwritePointer() then return the error
  }
  size &= 0x3;

  if (size > 0)                                                                                                                // There is some byte remaining that need alignment?
  {
    //--- Check space availability for trailing bytes ---
    Error = _FT8XX_RAMG_CheckTheSpaceAvailable(pComp, 4, true);
    _FT8XX_RETURN_IF_ERROR;

    //--- Send address if deasserted ---
    Error = _FT8XX_RAMG_SendRAMaddress(pComp);                                                                                 // Send the address
    _FT8XX_RETURN_IF_ERROR;                                                                                                    // If there is an error while calling _FT8XX_RAMG_SendRAMaddress() then return the error
    //--- Send last data ---
    const uint8_t AlignData[4] = { data[0], (size > 1 ? data[1] : 0x00), (size > 2 ? data[2] : 0x00), 0x00 };
    Error = _FT8XX_BusWrite(pComp, &AlignData[0], sizeof(AlignData), false, true);                                             // Transfer the data to the FIFO to the FT8XX and close the transaction
    _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                                                                       // If there is an error while calling the bus write then return the error

    //--- Update write pointer ---
    Error = _FT8XX_RAMG_UpdateFIFOwritePointer(pComp, 4, true);                                                                // Update write pointer in the device only if not in an update
  }
  return Error;
}


//=============================================================================
// Send data to the RAM_G FIFO of the FT8XX device with a DMA
//=============================================================================
eERRORRESULT FT8XX_RAMG_SendDataWithDMA(FT8XX *pComp, const uint8_t* data, uint32_t size, uint32_t* const sent)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (sent == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  *sent = 0;
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                // A transaction is open during an update
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize < sizeof(uint32_t)) return ERR_GENERATE(ERR__OUT_OF_MEMORY);
  if (size == 0) return ERR_NONE;
  eERRORRESULT Error = _FT8XX_CheckDMAavailable(pComp);
  _FT8XX_RETURN_IF_ERROR;

  //--- Last bytes of the data, without DMA ---
  if (size < sizeof(uint32_t))
  {
    Error = FT8XX_RAMG_SendData(pComp, data, size);
    if (Error == ERR_NONE) *sent = size;
    return Error;
  }

  //--- What can be sent in one transfer ----------------
  Error = _FT8XX_RAMG_GetFIFOreadPointer(pComp);
  _FT8XX_RETURN_IF_ERROR;
  uint32_t Part = size;
  const uint32_t Free = _FT8XX_RAMG_GetFreeSpace(pComp);
  const uint32_t ToEnd = pComp->RAM_G_FIFO.RAMG_FIFOsize - pComp->RAM_G_FIFO.RAMG_WriteBufferPointer;
  if (Part > Free) Part = Free;
  if (Part > ToEnd) Part = ToEnd;
  Part &= ~(uint32_t)0x3u;
  if (Part == 0) return ERR_NONE;                                                            // The FIFO is full: nothing is taken

  //--- Send the address, then the data with the DMA ----
  Error = _FT8XX_RAMG_SendRAMaddress(pComp);
  _FT8XX_RETURN_IF_ERROR;
  Error = _FT8XX_BusWriteDMA(pComp, data, Part, true);
  if (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig))
  {
    pComp->RAM_G_FIFO.RAMG_DMAbytes = Part;                                                  // FT8XX_CheckDMA() updates the write pointer at the end of the transfer
    *sent = Part;
    return ERR_GENERATE(Error);
  }
  if (Error != ERR_NONE)                                                                     // The transfer is not started
  {
    (void)_FT8XX_BusWrite(pComp, NULL, 0, false, true);                                      // Close the transaction opened by this function
    return ERR_GENERATE(Error);
  }
  *sent = Part;
  return _FT8XX_RAMG_UpdateFIFOwritePointer(pComp, Part, true);                              // The interface made the transfer blocking: it is finished
}


//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// Compute a CRC-32 of memory in the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_MemCRC(FT8XX *pComp, const uint32_t address, const uint16_t size, uint32_t* const result)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                // The end of a DMA transfer of commands moves the write pointer
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((pComp->Cache.WriteBufferPointer + 12) & FT8XX_RAM_CMD_Mask);

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_MEM_CRC(address, size) };
  Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;                                                   // If there is an error while calling FT8XX_CMD_SendCommands() then return the error

  //--- Wait ---
  Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  _FT8XX_RETURN_IF_ERROR;                                                   // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
  return FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), result); // Get CRC result
}


//=============================================================================
// Write zero to a block of memory in the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_MemZero(FT8XX *pComp, const uint32_t address, const uint16_t size, const bool wait)
{
  const uint32_t Cmds[] = { FT8XX_MEM_ZERO(address, size) };
  eERRORRESULT Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;                                                   // If there is an error while calling FT8XX_CMD_SendCommands() then return the error

  //--- Wait if asked ---
  if (wait && (pComp->Cache.UpdateCount == 0)) Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  return Error;
}


//=============================================================================
// Fill a block of memory with a byte value in the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_MemSet(FT8XX *pComp, const uint32_t address, const uint16_t size, const uint8_t value, const bool wait)
{
  const uint32_t Cmds[] = { FT8XX_MEM_SET(address, size, value) };
  eERRORRESULT Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;                                                   // If there is an error while calling FT8XX_CMD_SendCommands() then return the error

  //--- Wait if asked ---
  if (wait && (pComp->Cache.UpdateCount == 0)) Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  return Error;
}


//=============================================================================
// Copy a block of memory into another in the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_MemCopy(FT8XX *pComp, const uint32_t srcAddr, const uint32_t destAddr, const uint16_t size, const bool wait)
{
  const uint32_t Cmds[] = { FT8XX_MEM_CPY(srcAddr, destAddr, size) };
  eERRORRESULT Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;                                                   // If there is an error while calling FT8XX_CMD_SendCommands() then return the error

  //--- Wait if asked ---
  if (wait && (pComp->Cache.UpdateCount == 0)) Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  return Error;
}


//=============================================================================
// Write bytes in the memory or the registers of the FT8XX device with the co-processor
//=============================================================================
eERRORRESULT FT8XX_MemWrite(FT8XX *pComp, const uint32_t address, const uint8_t* data, const uint32_t size, const bool wait)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (size == 0) return ERR_NONE;
  uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
  if ((Addr > RamFT8XX_SPECIAL_REG_EndAddress) || (size > (RamFT8XX_SPECIAL_REG_EndAddress + 1u - Addr))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The memory does not exist on this device
  eERRORRESULT Error = ERR_NONE;

  //--- Check the space of an update --------------------
  if (pComp->Cache.UpdateCount > 0)                                                         // The co-processor cannot empty the command buffer during an update: all the command has to fit
  {
    if (size > (FT8XX_RAM_CMD_SIZE - (4 * sizeof(uint32_t)))) return ERR_GENERATE(ERR__OUT_OF_RANGE); // Command (3 words), data, and the 4 bytes that are never used
    Error = FT8XX_CMD_CheckTheSpaceAvailable(pComp, (uint16_t)((3 * sizeof(uint32_t)) + ((size + 3u) & ~3u)), false);
    _FT8XX_RETURN_IF_ERROR;
  }

  //--- Send the command and its data -------------------
  const uint32_t Cmds[] = { FT8XX_MEM_WRITE_START(Addr, size) };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));             // These words do not go in the display list
  _FT8XX_RETURN_IF_ERROR;
  Error = FT8XX_CMD_SendData(pComp, data, size);
  _FT8XX_RETURN_IF_ERROR;

  //--- Wait if asked ---
  if (wait && (pComp->Cache.UpdateCount == 0)) Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  return Error;
}


//=============================================================================
// Read a register of the FT8XX device with the co-processor
//=============================================================================
eERRORRESULT FT8XX_RegRead(FT8XX *pComp, const eFT8XX_Registers address, uint32_t* const value)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (value == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
  if (Addr > RamFT8XX_SPECIAL_REG_EndAddress) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The register does not exist on this device
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                // The end of a DMA transfer of commands moves the write pointer
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((pComp->Cache.WriteBufferPointer + 8) & FT8XX_RAM_CMD_Mask);

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_REG_READ(Addr) };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;

  //--- Wait ---
  Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
  return FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), value);   // Get the value
}


//=============================================================================
// Get the end address of the data decompressed by the last CMD_INFLATE of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_GetPtr(FT8XX *pComp, uint32_t* const endAddress)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (endAddress == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                // The end of a DMA transfer of commands moves the write pointer
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((pComp->Cache.WriteBufferPointer + 4) & FT8XX_RAM_CMD_Mask);

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_GET_PTR };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;

  //--- Wait ---
  Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  _FT8XX_RETURN_IF_ERROR;                                                       // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
  return FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), endAddress); // Get the end address
}


//=============================================================================
// Decompress zlib data into the RAM_G of the FT8XX device with the co-processor
//=============================================================================
eERRORRESULT FT8XX_Inflate(FT8XX *pComp, const uint32_t address, const uint8_t* data, const uint32_t size, uint32_t* const endAddress)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (endAddress != NULL)
  {
    if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);               // Impossible to read a result with an update in progress
    if (size == 0) return ERR_GENERATE(ERR__PARAMETER_ERROR);                                // The end address is known only after all the data
  }
  if (address >= (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT80X_RAM_G_SIZE : FT81X_RAM_G_SIZE)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);
  _FT8XX_RETURN_IF_ERROR;

  //--- Check the space of an update --------------------
  if (pComp->Cache.UpdateCount > 0)
  {
    if (size > (FT8XX_RAM_CMD_SIZE - (3 * sizeof(uint32_t)))) return ERR_GENERATE(ERR__OUT_OF_RANGE); // Command (2 words), data, and the 4 bytes that are never used
    Error = FT8XX_CMD_CheckTheSpaceAvailable(pComp, (uint16_t)((2 * sizeof(uint32_t)) + ((size + 3u) & ~(uint32_t)0x3u)), false);
    _FT8XX_RETURN_IF_ERROR;
  }

  //--- Send the command and its data -------------------
  const uint32_t Cmds[] = { FT8XX_INFLATE_START(address) };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));             // These words do not go in the display list
  _FT8XX_RETURN_IF_ERROR;
  Error = FT8XX_CMD_SendData(pComp, data, size);
  _FT8XX_RETURN_IF_ERROR;

  //--- Get the end address if asked ---
  if (endAddress == NULL) return ERR_NONE;
  Error = FT8XX_GetPtr(pComp, endAddress);
  _FT8XX_RETURN_IF_ERROR;
  if (*endAddress > (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT80X_RAM_G_SIZE : FT81X_RAM_G_SIZE)) // The result is not written: the stream is not complete and the command was taken as data
  {
    Error = FT8XX_CMD_ResetCoprocessor(pComp);                                               // The co-processor waits for the rest of the stream: stop it
    return (Error != ERR_NONE) ? Error : ERR_GENERATE(ERR__BAD_DATA);
  }
  return ERR_NONE;
}

//-----------------------------------------------------------------------------



//=============================================================================
// Play an AVI video on the screen of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_PlayVideo(FT8XX *pComp, const setFT8XX_PlayvideoOptParam options, const uint8_t* data, uint32_t size)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No video on the FT80X
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  const bool FromFIFO = ((options & FT8XX_PLAYVIDEO_OPT_MEDIAFIFO) > 0);
  if (FromFIFO && (pComp->RAM_G_FIFO.RAMG_FIFOsize < (2 * sizeof(uint32_t)))) return ERR_GENERATE(ERR__OUT_OF_MEMORY); // The media FIFO is not configured

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_PLAY_VIDEO_START(options), FT8XX_REG_READ(RegFT8XX_REG_ID) };
  eERRORRESULT Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], (FromFIFO ? FT8XX_COUNT_OF(Cmds) : 2)); // The video makes its own display lists
  _FT8XX_RETURN_IF_ERROR;
  if (FromFIFO == false) return FT8XX_CMD_SendData(pComp, data, size);                       // The data follows the command
  // With the media FIFO the co-processor frees the video command before the end of the video: the read of REG_ID queued behind it is executed at the end, so FT8XX_CMD_WaitEndGPUprocess() waits for the video

  //--- Feed the media FIFO ---
  const uint32_t MaxPart = (pComp->RAM_G_FIFO.RAMG_FIFOsize / 2) & ~(uint32_t)0x3u;
  while (size > 0)
  {
    const uint32_t Part = (size > MaxPart) ? MaxPart : size;
    Error = FT8XX_RAMG_SendData(pComp, data, Part);
    if (Error != ERR_NONE)
    {
      const eERRORRESULT CopError = _FT8XX_CMD_GetBufferReadPointer(pComp);                  // A co-processor in error does not read the FIFO anymore: say it, and reset it
      return (CopError != ERR_NONE) ? CopError : Error;
    }
    data += Part; size -= Part;
  }
  return ERR_NONE;
}


//=============================================================================
// Start the decoding frame by frame of an AVI video on the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_VideoStart(FT8XX *pComp, const bool wait)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No video on the FT80X
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize == 0) return ERR_GENERATE(ERR__OUT_OF_MEMORY);         // The video comes from the media FIFO

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_VIDEO_START };
  eERRORRESULT Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;

  //--- Wait if asked ---
  if (wait && (pComp->Cache.UpdateCount == 0)) Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  return Error;
}


//=============================================================================
// Decode the next frame of a video into the RAM_G of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_VideoFrame(FT8XX *pComp, const uint32_t destAddr, const uint32_t resultAddr, bool* const moreFrames)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No video on the FT80X
  if ((moreFrames != NULL) && (pComp->Cache.UpdateCount > 0)) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  if ((resultAddr & 0x3) != 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);
  if ((destAddr >= FT81X_RAM_G_SIZE) || (resultAddr > (FT81X_RAM_G_SIZE - sizeof(uint32_t)))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize == 0) return ERR_GENERATE(ERR__OUT_OF_MEMORY);         // The video comes from the media FIFO

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_VIDEO_FRAME(destAddr, resultAddr) };
  eERRORRESULT Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;
  if (moreFrames == NULL) return ERR_NONE;

  //--- Wait and get the completion ---
  Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  _FT8XX_RETURN_IF_ERROR;
  uint8_t Result[sizeof(uint32_t)] = { 0, 0, 0, 0 };
  Error = FT8XX_ReadMemory(pComp, resultAddr, &Result[0], sizeof(Result));
  _FT8XX_RETURN_IF_ERROR;
  *moreFrames = ((Result[0] | Result[1] | Result[2] | Result[3]) != 0);
  return ERR_NONE;
}

//-----------------------------------------------------------------------------



//=============================================================================
// Set the co-processor of the FT8XX device to its default state
//=============================================================================
eERRORRESULT FT8XX_ColdStart(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  const uint32_t Address = (RamFT8XX_RAM_G_StartAddress + FT81X_RAM_G_SIZE - pComp->RAM_G_FIFO.RAMG_FIFOsize);
  const uint32_t Cmds[] = { FT8XX_COLD_START, FT8XX_CMD(FT8XX_CMD_MEDIAFIFO), FT8XX_SWAP_IF_NEEDED(Address), FT8XX_SWAP_IF_NEEDED(pComp->RAM_G_FIFO.RAMG_FIFOsize) };
  const size_t Count = (pComp->RAM_G_FIFO.RAMG_FIFOsize > 0) ? FT8XX_COUNT_OF(Cmds) : 1;     // The command forgets the media FIFO: configure it again
  const eERRORRESULT Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], Count);
  _FT8XX_RETURN_IF_ERROR;
  pComp->RAM_G_FIFO.RAMG_WriteBufferPointer = 0;
  pComp->RAM_G_FIFO.RAMG_ReadBufferPointer  = 0;
  return ERR_NONE;
}


//=============================================================================
// Play the logo animation of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_PlayLogo(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->fnGetCurrentms == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  const uint32_t Cmds[] = { FT8XX_PLAY_LOGO };
  eERRORRESULT Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;

  //--- No access to the chip during the animation ------
  const uint32_t StartTime = pComp->fnGetCurrentms();
  while (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) < FT8XX_LOGO_DURATION_MS) FT8XX_DELAY_ms(10);

  //--- Wait the reset of the pointers ------------------
  while (true)
  {
    uint32_t ReadPointer = 0, WritePointer = 0;
    Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_READ, &ReadPointer);
    _FT8XX_RETURN_IF_ERROR;
    Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_WRITE, &WritePointer);
    _FT8XX_RETURN_IF_ERROR;
    if ((ReadPointer == 0) && (WritePointer == 0)) break;
    if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > (FT8XX_LOGO_DURATION_MS + FT8XX_GPU_PROCESS_TIMEOUT_MS)) return ERR_GENERATE(ERR__DEVICE_TIMEOUT);
    FT8XX_YIELD();
  }
  pComp->Cache.ReadBufferPointer  = 0;
  pComp->Cache.WriteBufferPointer = 0;

  //--- The media FIFO ----------------------------------
  if (pComp->RAM_G_FIFO.RAMG_FIFOsize > 0) Error = FT8XX_RAMG_FIFOsizeConfiguration(pComp, pComp->RAM_G_FIFO.RAMG_FIFOsize);
  return Error;
}


//=============================================================================
// Use a custom font with the co-processor
//=============================================================================
eERRORRESULT FT8XX_SetFont(FT8XX *pComp, const uint8_t handle, const uint32_t metricsAddr)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (handle > 31) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if ((metricsAddr & 0x3) != 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);
  if (metricsAddr >= (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT80X_RAM_G_SIZE : FT81X_RAM_G_SIZE)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SET_FONT(handle, metricsAddr) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Use a custom font with its first character with the co-processor
//=============================================================================
eERRORRESULT FT8XX_SetFont2(FT8XX *pComp, const uint8_t handle, const uint32_t metricsAddr, const uint8_t firstChar)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No CMD_SETFONT2 on the FT80X
  if (handle > 31) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if ((metricsAddr & 0x3) != 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);
  if (metricsAddr >= FT81X_RAM_G_SIZE) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SET_FONT2(handle, metricsAddr, firstChar) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Write the display list commands of a bitmap of the RAM_G
//=============================================================================
eERRORRESULT FT8XX_SetBitmap(FT8XX *pComp, const uint32_t address, const eFT8XX_BitmapPixelFormat format, const uint16_t width, const uint16_t height)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No CMD_SETBITMAP on the FT80X
  if (address >= FT81X_RAM_G_SIZE) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SET_BITMAP(address, format, width, height) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Start the screensaver of the co-processor
//=============================================================================
eERRORRESULT FT8XX_StartScreensaver(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_SCREENSAVER };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Start the sketch of the co-processor
//=============================================================================
eERRORRESULT FT8XX_StartSketch(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height, const uint32_t address, const eFT8XX_BitmapPixelFormat format)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if ((format != FT8XX_BMP_FORMAT_L1) && (format != FT8XX_BMP_FORMAT_L8)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if ((width == 0) || (height == 0) || (address >= (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT80X_RAM_G_SIZE : FT81X_RAM_G_SIZE))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SKETCH(x, y, width, height, address, format) };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Start the sketch of a FT801 (deprecated command)
//=============================================================================
eERRORRESULT FT8XX_StartCSketch(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height, const uint32_t address, const eFT8XX_BitmapPixelFormat format, const uint16_t freq)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if ((format != FT8XX_BMP_FORMAT_L1) && (format != FT8XX_BMP_FORMAT_L8)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if ((width == 0) || (height == 0) || (address >= (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT80X_RAM_G_SIZE : FT81X_RAM_G_SIZE))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_CSKETCH(x, y, width, height, address, format, freq) };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Stop the spinner, the screensaver or the sketch of the co-processor
//=============================================================================
eERRORRESULT FT8XX_StopProcess(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_STOP };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Copy the whole screen into the RAM_G
//=============================================================================
eERRORRESULT FT8XX_SnapshotScreen(FT8XX *pComp, const uint32_t address)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  if ((address & 0x3) != 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);
  uint32_t Width = 0, Height = 0, PixelClock = 0;
  eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_HSIZE, &Width);
  _FT8XX_RETURN_IF_ERROR;
  Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_VSIZE, &Height);
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t RamSize = (FT8XX_IS_FT80X(pComp->InternalConfig) ? FT80X_RAM_G_SIZE : FT81X_RAM_G_SIZE);
  if ((address >= RamSize) || ((Width * Height * 2u) > (RamSize - address))) return ERR_GENERATE(ERR__OUT_OF_RANGE); // The picture does not fit
  Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_PCLK, &PixelClock);
  _FT8XX_RETURN_IF_ERROR;
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PCLK, 0);                                  // Asked by the programmer guide during the copy
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t Cmds[] = { FT8XX_SNAPSHOT_SCREEN(address) };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  if (Error == ERR_NONE) Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  const eERRORRESULT Restore = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PCLK, PixelClock);    // Also after an error
  return (Error != ERR_NONE) ? Error : Restore;
}


//=============================================================================
// Calibrate the touch screen with the routine of the co-processor
//=============================================================================
eERRORRESULT FT8XX_TOUCH_CalibrateByChip(FT8XX *pComp, const uint32_t timeoutMs, bool* const success)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (success == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                                // The end of a DMA transfer of commands moves the write pointer
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((pComp->Cache.WriteBufferPointer + 4) & FT8XX_RAM_CMD_Mask);
  const uint32_t Cmds[] = { FT8XX_CALIBRATE };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;
  Error = FT8XX_CMD_WaitEndGPUprocessTimeout(pComp, timeoutMs);                              // The co-processor waits the three touches
  if (ERR_ERROR_Get(Error) == ERR__DEVICE_TIMEOUT)
  {
    const eERRORRESULT ResetError = FT8XX_CMD_ResetCoprocessor(pComp);                       // Do not leave the co-processor in the calibration
    return (ResetError != ERR_NONE) ? ResetError : Error;
  }
  _FT8XX_RETURN_IF_ERROR;
  uint32_t Result = 0;
  Error = FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), &Result);
  _FT8XX_RETURN_IF_ERROR;
  *success = (Result != 0);
  return ERR_NONE;
}

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// [STATIC] Measure the internal frequency of the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_MeasureFrequency(FT8XX *pComp, uint32_t* frequency)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (frequency == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->fnDelayus == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  eERRORRESULT Error;
  uint32_t T0, T1, T2;

  Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CLOCK, &T0); // Two reads without waiting: their difference is the count of cycles of one register read
  _FT8XX_RETURN_IF_ERROR;                                     // If there is an error while calling FT8XX_ReadRegister() then return the error
  Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CLOCK, &T1); // Read the current register clock value (T1)
  _FT8XX_RETURN_IF_ERROR;                                     // If there is an error while calling FT8XX_ReadRegister() then return the error
  pComp->fnDelayus(15625);                                    // Wait 15625µs
  Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CLOCK, &T2); // Read the current register clock value (T2)
  _FT8XX_RETURN_IF_ERROR;                                     // If there is an error while calling FT8XX_ReadRegister() then return the error
  *frequency = (((T2 - T1) - (T1 - T0)) << 6);                // Cycles of the delay only (without the register read) x64 = cycles in 1s
  return ERR_NONE;
}


//=============================================================================
// [STATIC] Trim the internal oscillator frequency of the FT8XX
//=============================================================================
eERRORRESULT _FT8XX_TrimInternalOscillator(FT8XX *pComp, uint32_t targetFreq)
{
  uint32_t Frequency = 0;
  uint32_t BestTrim = 0, BestFrequency = 0, BestDifference = UINT32_MAX;
  eERRORRESULT Error;

  //--- Search the trim value whose frequency is the closest to the wanted one ---
  // The value 0 is the one of the reset; from 1 to FT8XX_REG_TRIM_MAX_VALUE the frequency increases: the search stops at the first of these values that reaches the wanted frequency
  // Worst case: (FT8XX_REG_TRIM_MAX_VALUE + 1) iterations x ~15.6 ms each = ~0.5 s
  for (uint32_t Trim = 0; Trim <= FT8XX_REG_TRIM_MAX_VALUE; ++Trim)
  {
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TRIM, Trim);        // Write the trim value to try
    _FT8XX_RETURN_IF_ERROR;                                             // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = _FT8XX_MeasureFrequency(pComp, &Frequency);                 // Measure frequency
    _FT8XX_RETURN_IF_ERROR;                                             // If there is an error while calling _FT8XX_MeasureFrequency() then return the error
    const uint32_t Difference = (Frequency > targetFreq) ? (Frequency - targetFreq) : (targetFreq - Frequency);
    if (Difference < BestDifference) { BestDifference = Difference; BestTrim = Trim; BestFrequency = Frequency; }
    if ((Trim > 0) && (Frequency >= targetFreq)) break;                 // The next values are further from the wanted frequency
  }

  //--- Keep the best value and write its frequency ---
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TRIM, BestTrim);      // Write the best trim value
  _FT8XX_RETURN_IF_ERROR;                                               // If there is an error while calling FT8XX_WriteRegister() then return the error
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_FREQUENCY, BestFrequency); // Write the measured FCLK value
}

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// Set FT8XX device mode
//=============================================================================
eERRORRESULT FT8XX_SetDeviceMode(FT8XX *pComp, const eFT8XX_PowerMode powerMode)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig) && (powerMode == FT8XX_POWER_DOWN)) return FT8XX_SendInternalCommand(pComp, CmdFT8XX_PWRDOWN_, 0); // The FT80X power down command is 0x50
  return FT8XX_SendInternalCommand(pComp, FT8XX_COMMAND_GET(powerMode), FT8XX_PARAMETER_GET(powerMode));
}

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// Configure pins of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_ConfigurePins(FT8XX *pComp, const uint8_t pinsDirection, const uint16_t pinsLevel)
{
  const eERRORRESULT Error = FT8XX_SetGPIOPinsDirection(pComp, pinsDirection, FT8XX_GPIO_Mask);
  _FT8XX_RETURN_IF_ERROR;              // If there is an error while calling FT8XX_ReadRegister() then return the error
  return FT8XX_SetGPIOPinsOutputLevel(pComp, pinsLevel, FT8XX_GPIO_DISP_Mask);
}


//=============================================================================
// Set GPIO pins direction of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SetGPIOPinsDirection(FT8XX *pComp, const uint8_t pinsDirection, uint8_t pinsChangeMask)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif

  pinsChangeMask &= FT8XX_GPIO_Mask;                                                                                    // GPIO0..3 only, DO NOT TOUCH the DISP pin direction
  pComp->GPIOsOutDir &= ~pinsChangeMask;                                                                                // Force change bits to 0
  pComp->GPIOsOutDir |= (~pinsDirection & pinsChangeMask);                                                              // Apply new direction only on changed pins. On this device: '1' = output and '0' = input, so we invert to keep logic on all drivers of the creator
  pComp->GPIOsOutDir |= FT8XX_DISP_OUTPUT;                                                                              // Force DISP pin as output
#ifdef FT8XX_USE_FT80X
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return _FT80X_WriteGPIO(pComp, RegFT8XX_REG_GPIO_DIR, pComp->GPIOsOutDir); // FT80X: 8-bit register
#endif
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_GPIOX_DIR, (uint32_t)pComp->GPIOsOutDir);                              // Write new configuration to the GPIOX register
}


//=============================================================================
// Get GPIO pins input level of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_GetGPIOPinsInputLevel(FT8XX *pComp, uint16_t* const pinsState)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (pinsState == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t PinValue = 0;
  const bool Is80X = FT8XX_IS_FT80X(pComp->InternalConfig);
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, (Is80X ? RegFT8XX_REG_GPIO : RegFT8XX_REG_GPIOX), &PinValue);           // Read actual state of the input pins
  if (Error == ERR_NONE) *pinsState = Is80X ? (uint16_t)((PinValue & 0x03u) | ((PinValue & 0x80u) << 8)) : (uint16_t)PinValue; // FT80X: GPIO0, GPIO1 and DISP (bit 7) are moved to the FT8XX positions
  return Error;
}


//=============================================================================
// Set GPIO pins output level of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SetGPIOPinsOutputLevel(FT8XX *pComp, const uint16_t pinsLevel, uint16_t pinsChangeMask)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif

  pinsChangeMask &= FT8XX_GPIO_DISP_Mask;                                                                             // GPIO0..3 and DISP pin
  pComp->GPIOsOutLevel &= ~pinsChangeMask;                                                                            // Force change bits to 0
  pComp->GPIOsOutLevel |= (pinsLevel & pinsChangeMask);                                                               // Apply new output level only on changed pins
#ifdef FT8XX_USE_FT80X
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return _FT80X_WriteGPIO(pComp, RegFT8XX_REG_GPIO, pComp->GPIOsOutLevel); // FT80X: 8-bit register
#endif
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_GPIOX, pComp->GPIOsOutLevel);                                        // Write new configuration to the GPIOX register
}

//-----------------------------------------------------------------------------



#ifdef USE_GENERICS_DEFINED

//=============================================================================
// Set PORT direction of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SetPORTdirection_Gen(PORT_Interface *pIntDev, const uint32_t pinsDirection, const uint32_t pinsChangeMask)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR_GENERATE(ERR__NULL_POINTER);
#endif
  if (pIntDev->UniqueID != FT8XX_UNIQUE_ID) return ERR_GENERATE(ERR__UNKNOWN_ELEMENT);
  FT8XX* pDevice = (FT8XX*)(pIntDev->InterfaceDevice); // Get the FT8XX device of this GPIO port
  return FT8XX_SetGPIOPinsDirection(pDevice, (uint8_t)pinsDirection, (uint8_t)pinsChangeMask);
}


//=============================================================================
// Get PORT pins input level of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_GetPORTinputLevel_Gen(PORT_Interface *pIntDev, uint32_t* const pinsLevel, const uint32_t pinsChangeMask)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR_GENERATE(ERR__NULL_POINTER);
#endif
  if (pIntDev->UniqueID != FT8XX_UNIQUE_ID) return ERR_GENERATE(ERR__UNKNOWN_ELEMENT);
  FT8XX* pDevice = (FT8XX*)(pIntDev->InterfaceDevice); // Get the FT8XX device of this GPIO port
  uint16_t Value = 0;
  const eERRORRESULT Error = FT8XX_GetGPIOPinsInputLevel(pDevice, &Value);
  if (Error == ERR_NONE) *pinsLevel = (uint32_t)Value & pinsChangeMask;
  return Error;
}


//=============================================================================
// Set PORT pins output level of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SetPORToutputLevel_Gen(PORT_Interface *pIntDev, const uint32_t pinsLevel, const uint32_t pinsChangeMask)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR_GENERATE(ERR__NULL_POINTER);
#endif
  if (pIntDev->UniqueID != FT8XX_UNIQUE_ID) return ERR_GENERATE(ERR__UNKNOWN_ELEMENT);
  FT8XX* pDevice = (FT8XX*)(pIntDev->InterfaceDevice); // Get the FT8XX device of this GPIO port
  return FT8XX_SetGPIOPinsOutputLevel(pDevice, (uint16_t)pinsLevel, (uint16_t)pinsChangeMask);
}

//-----------------------------------------------------------------------------





//=============================================================================
// Set a pin on PORT direction of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SetPinState_Gen(GPIO_Interface *pIntDev, const eGPIO_State pinState)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR_GENERATE(ERR__NULL_POINTER);
#endif
  if (pIntDev->UniqueID != FT8XX_UNIQUE_ID) return ERR_GENERATE(ERR__UNKNOWN_ELEMENT);
  FT8XX* pDevice = (FT8XX*)(pIntDev->InterfaceDevice); // Get the FT8XX device of this GPIO port
#ifdef CHECK_NULL_PARAM
  if (pDevice == NULL) return ERR_GENERATE(ERR__UNKNOWN_DEVICE);
#endif
  switch (pinState)
  {
    default: break;
    case GPIO_STATE_OUTPUT: return FT8XX_SetGPIOPinsDirection(pDevice, 0x00, pIntDev->PinBitMask);
    case GPIO_STATE_INPUT : return FT8XX_SetGPIOPinsDirection(pDevice, pIntDev->PinBitMask, pIntDev->PinBitMask);
    case GPIO_STATE_RESET : return FT8XX_SetGPIOPinsOutputLevel(pDevice, 0x00, pIntDev->PinBitMask);
    case GPIO_STATE_SET   : return FT8XX_SetGPIOPinsOutputLevel(pDevice, pIntDev->PinBitMask, pIntDev->PinBitMask);
    case GPIO_STATE_TOGGLE: return FT8XX_SetGPIOPinsOutputLevel(pDevice, pDevice->GPIOsOutLevel ^ (uint16_t)pIntDev->PinBitMask, (uint16_t)pIntDev->PinBitMask);
  }
  return ERR_GENERATE(ERR__PARAMETER_ERROR);
}


//=============================================================================
// Get a pin on PORT input level of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_GetPinInputLevel_Gen(GPIO_Interface *pIntDev, eGPIO_State *pinLevel)
{
#ifdef CHECK_NULL_PARAM
  if (pIntDev == NULL) return ERR_GENERATE(ERR__NULL_POINTER);
#endif
  if (pIntDev->UniqueID != FT8XX_UNIQUE_ID) return ERR_GENERATE(ERR__UNKNOWN_ELEMENT);
  FT8XX* pDevice = (FT8XX*)(pIntDev->InterfaceDevice); // Get the FT8XX device of this GPIO port
#ifdef CHECK_NULL_PARAM
  if (pDevice == NULL) return ERR_GENERATE(ERR__UNKNOWN_DEVICE);
#endif
  uint16_t PinState = 0;
  const eERRORRESULT Error = FT8XX_GetGPIOPinsInputLevel(pDevice, &PinState);
  if (Error == ERR_NONE) *pinLevel = ((PinState & pIntDev->PinBitMask) > 0 ? GPIO_STATE_SET : GPIO_STATE_RESET);
  return Error;
}

#endif

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// Configure interrupt of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_ConfigureInterrupt(FT8XX *pComp, setFT8XX_InterruptEvents interruptsFlags)
{
  eERRORRESULT Error;
  //--- Global interrupt enable ---
  uint32_t Value = (interruptsFlags != FT8XX_INT_DISABLE_INTERRUPT ? FT8XX_INTERRUPTS_EN : FT8XX_INTERRUPTS_DIS);
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_INT_EN, Value);  // Write global interrupts enable register
  _FT8XX_RETURN_IF_ERROR;                                          // If there is an error while calling FT8XX_WriteRegister() then return the error
  //--- Individual interrupt enable ---
  Value = FT8XX_INTERRUPTS_SET(interruptsFlags);
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_INT_MASK, Value); // Write individual interrupt enable register
}


//=============================================================================
// Get interrupt events of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_GetInterruptEvents(FT8XX *pComp, setFT8XX_InterruptEvents* interruptsFlags)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (interruptsFlags == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t Value = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_INT_FLAGS, &Value); // Read interrupt flags, clear by read
  if (Error == ERR_NONE) *interruptsFlags = FT8XX_INTERRUPTS_GET(Value);
  return Error;
}

//-----------------------------------------------------------------------------





//**********************************************************************************************************************************************************
//=============================================================================
// Set the backlight PWM frequency and duty cycle of the FT8XX device
//=============================================================================
eERRORRESULT FT8XX_SetBacklightPWM(FT8XX *pComp, uint16_t freqHz, uint8_t dutyCycle)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                                     // Impossible to do this with an update in progress
  if ((freqHz < FT8XX_PWM_FREQ_MIN) || (freqHz > FT8XX_PWM_FREQ_MAX)) return ERR_GENERATE(ERR__FREQUENCY_ERROR); // Frequency out of range? break
  if (dutyCycle > FT8XX_PWM_DUTY_CYCLE_MAX) return ERR_GENERATE(ERR__OUT_OF_RANGE);                              // Duty cycle out of range? break

  //--- Set PWM values ---
  const eERRORRESULT Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PWM_HZ, freqHz);                            // Set the PWM frequency
  _FT8XX_RETURN_IF_ERROR;                                                                                        // If there is an error while calling FT8XX_WriteRegister() then return the error
  return  FT8XX_WriteRegister(pComp, RegFT8XX_REG_PWM_DUTY, dutyCycle);                                          // Set the PWM duty cycle
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// FT8XX screen API
//********************************************************************************************************************
//=============================================================================
// Set the rotation of the screen and touch on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_ScreenRotate(FT8XX *pComp, const eFT8XX_ScreenRotation rotation)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
#ifdef FT8XX_USE_FT80X
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return _FT80X_ScreenRotate(pComp, rotation); // FT80X: no CMD_SETROTATE, only REG_ROTATE
#endif
  const uint32_t Cmds[] = { FT8XX_SCREEN_ROTATE(rotation) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set current color on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_SetColor(FT8XX *pComp, const uint8_t red, const uint8_t green, const uint8_t blue)
{
  const uint32_t Cmds[] = { FT8XX_SET_COLOR_RGB(red, green, blue) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set current point size on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_SetPointSize(FT8XX *pComp, const uint16_t size)
{
  const uint32_t Cmds[] = { FT8XX_POINT_SIZE(size) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set current line width on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_SetLineWidth(FT8XX *pComp, const uint16_t width)
{
  const uint32_t Cmds[] = { FT8XX_LINE_WIDTH(width) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set ROM FONT into bitmap handle on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_SetROMFONTbitmapHandle(FT8XX *pComp, const uint8_t fontSize, const uint8_t handle)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED); // No CMD_ROMFONT on the FT80X
  if ((fontSize < 16) || (fontSize > 34)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (handle > 31) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SET_FONT_BITMAP_HANDLE(fontSize, handle) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//-----------------------------------------------------------------------------



//=============================================================================
// Save the context on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_SaveContext(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_SAVE_CONTEXT };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Restore the context on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_RestoreContext(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_RESTORE_CONTEXT };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Trigger interrupt on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TriggerInterrupt(FT8XX *pComp, uint32_t delay_ms)
{
  const uint32_t Cmds[] = { FT8XX_TRIGGER_INTERRUPT(delay_ms) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//-----------------------------------------------------------------------------



//=============================================================================
// Start a new display list on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_StartDisplayList(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_DLSTART };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Get the used size of the display list under construction on the FT8XX
//=============================================================================
eERRORRESULT FT8XX_GetDisplayListUsage(FT8XX *pComp, uint16_t* const usedBytes)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (usedBytes == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t DLoffset = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CMD_DL, &DLoffset);
  _FT8XX_RETURN_IF_ERROR;                                       // If there is an error while calling FT8XX_ReadRegister() then return the error
  *usedBytes = (uint16_t)DLoffset;
  return ERR_NONE;
}


//=============================================================================
// Write bytes in the memory of the FT8XX device with the host
//=============================================================================
eERRORRESULT FT8XX_WriteMemory(FT8XX *pComp, uint32_t address, const uint8_t* data, size_t size)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                  // A transaction is open during an update
  if (size == 0) return ERR_NONE;
  if (((address & FT8XX_ADDR_REGISTER_Mask) > RamFT8XX_SPECIAL_REG_EndAddress) || (size > (RamFT8XX_SPECIAL_REG_EndAddress + 1u - (address & FT8XX_ADDR_REGISTER_Mask)))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const eERRORRESULT DMAerror = FT8XX_CheckDMA(pComp);                                       // A DMA transfer in progress keeps the bus
  if (DMAerror != ERR_NONE) return DMAerror;
  uint8_t Buffer[3 + FT8XX_MEMORY_CHUNK_SIZE];
  while (size > 0)
  {
    const size_t Chunk = (size > FT8XX_MEMORY_CHUNK_SIZE) ? FT8XX_MEMORY_CHUNK_SIZE : size;
    uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
    if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The memory does not exist on this device
    const uint32_t Command = Addr | FT8XX_ADDRESS_WRITE;
    Buffer[0] = (uint8_t)(Command >> 16); Buffer[1] = (uint8_t)(Command >> 8); Buffer[2] = (uint8_t)(Command >> 0);
    memcpy(&Buffer[3], data, Chunk);
    const eERRORRESULT Error = _FT8XX_BusWrite(pComp, &Buffer[0], 3 + Chunk, true, true);
    _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;
    address += (uint32_t)Chunk; data += Chunk; size -= Chunk;
  }
  return ERR_NONE;
}


//=============================================================================
// Read bytes in the memory of the FT8XX device with the host
//=============================================================================
eERRORRESULT FT8XX_ReadMemory(FT8XX *pComp, uint32_t address, uint8_t* data, size_t size)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                  // A transaction is open during an update
  if (size == 0) return ERR_NONE;
  if (((address & FT8XX_ADDR_REGISTER_Mask) > RamFT8XX_SPECIAL_REG_EndAddress) || (size > (RamFT8XX_SPECIAL_REG_EndAddress + 1u - (address & FT8XX_ADDR_REGISTER_Mask)))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const eERRORRESULT DMAerror = FT8XX_CheckDMA(pComp);                                       // A DMA transfer in progress keeps the bus
  if (DMAerror != ERR_NONE) return DMAerror;
  const size_t DummyCount = 1 + FT8XX_DUMMY_BYTE_ON_READ_GET(pComp->InternalConfig);
  uint8_t Buffer[3 + 2 + FT8XX_MEMORY_CHUNK_SIZE];                                            // Address, dummy bytes (1 or 2), data
  while (size > 0)
  {
    const size_t Chunk = (size > FT8XX_MEMORY_CHUNK_SIZE) ? FT8XX_MEMORY_CHUNK_SIZE : size;
    uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
    if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The memory does not exist on this device
    const uint32_t Command = Addr | FT8XX_ADDRESS_READ;
    Buffer[0] = (uint8_t)(Command >> 16); Buffer[1] = (uint8_t)(Command >> 8); Buffer[2] = (uint8_t)(Command >> 0); Buffer[3] = 0; Buffer[4] = 0;
    const eERRORRESULT Error = _FT8XX_BusRead(pComp, &Buffer[0], DummyCount, Chunk);
    _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;
    memcpy(data, &Buffer[3 + DummyCount], Chunk);
    address += (uint32_t)Chunk; data += Chunk; size -= Chunk;
  }
  return ERR_NONE;
}


//=============================================================================
// Write bytes in the memory of the FT8XX device with the host, with DMA
//=============================================================================
eERRORRESULT FT8XX_WriteMemoryWithDMA(FT8XX *pComp, uint32_t address, const uint8_t* data, size_t size)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                // A transaction is open during an update
  if (size == 0) return ERR_NONE;
  if (((address & FT8XX_ADDR_REGISTER_Mask) > RamFT8XX_SPECIAL_REG_EndAddress) || (size > (RamFT8XX_SPECIAL_REG_EndAddress + 1u - (address & FT8XX_ADDR_REGISTER_Mask)))) return ERR_GENERATE(ERR__PARAMETER_ERROR);

  //--- Check DMA ---
  eERRORRESULT Error = _FT8XX_CheckDMAavailable(pComp);
  _FT8XX_RETURN_IF_ERROR;

  //--- Send the address ---
  uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The memory does not exist on this device
  const uint32_t Command = Addr | FT8XX_ADDRESS_WRITE;
  uint8_t Buffer[3] = { (uint8_t)(Command >> 16), (uint8_t)(Command >> 8), (uint8_t)(Command >> 0) };
  Error = _FT8XX_BusWrite(pComp, &Buffer[0], sizeof(Buffer), true, false);                  // The transaction stays open
  _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;

  //--- Send the data ---
  Error = _FT8XX_BusWriteDMA(pComp, data, size, true);
  if ((Error != ERR_NONE) && (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(pComp->InternalConfig) == false))
    (void)_FT8XX_BusWrite(pComp, NULL, 0, false, true);                                     // The transfer is not started: close the transaction
  return ERR_GENERATE(Error);
}


//=============================================================================
// Read bytes in the memory of the FT8XX device with the host, with DMA
//=============================================================================
eERRORRESULT FT8XX_ReadMemoryWithDMA(FT8XX *pComp, uint32_t address, uint8_t* data, size_t size)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((data == NULL) && (size > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                // A transaction is open during an update
  if (size == 0) return ERR_NONE;
  if (((address & FT8XX_ADDR_REGISTER_Mask) > RamFT8XX_SPECIAL_REG_EndAddress) || (size > (RamFT8XX_SPECIAL_REG_EndAddress + 1u - (address & FT8XX_ADDR_REGISTER_Mask)))) return ERR_GENERATE(ERR__PARAMETER_ERROR);

  //--- Check DMA ---
  eERRORRESULT Error = _FT8XX_CheckDMAavailable(pComp);
  _FT8XX_RETURN_IF_ERROR;

  //--- Send the address and read the data ---
  const size_t DummyCount = 1 + FT8XX_DUMMY_BYTE_ON_READ_GET(pComp->InternalConfig);
  uint32_t Addr = (address & FT8XX_ADDR_REGISTER_Mask);
  if (_FT8XX_DeviceAddress(pComp, &Addr) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The memory does not exist on this device
  const uint32_t Command = Addr | FT8XX_ADDRESS_READ;
  uint8_t Buffer[3 + 2] = { (uint8_t)(Command >> 16), (uint8_t)(Command >> 8), (uint8_t)(Command >> 0), 0, 0 };
  return ERR_GENERATE(_FT8XX_BusReadDMA(pComp, &Buffer[0], DummyCount, data, size));        // The address is sent before the function returns: the buffer can be on the stack
}


//=============================================================================
// Write display list commands in RAM_DL with the host
//=============================================================================
eERRORRESULT FT8XX_WriteDisplayList(FT8XX *pComp, uint16_t offset, const uint32_t* commands, size_t count)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || ((commands == NULL) && (count > 0))) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (((size_t)offset + count) > FT8XX_DL_MAX_ENTRIES) return ERR_GENERATE(ERR__OUT_OF_RANGE);
  return FT8XX_WriteMemory(pComp, RamFT8XX_RAM_DL_StartAddress + ((uint32_t)offset * sizeof(uint32_t)), (const uint8_t*)commands, count * sizeof(uint32_t)); // The commands are 32-bit words in the byte order of the chip
}


//=============================================================================
// Copy a part of the screen into the RAM_G
//=============================================================================
eERRORRESULT FT8XX_Snapshot(FT8XX *pComp, uint8_t format, uint32_t addressRAMG, uint16_t x, uint16_t y, uint16_t width, uint16_t height)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED); // CMD_SNAPSHOT2 is a FT81X command
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_SNAPSHOT2), FT8XX_PARAM_TO_UINT32(format), FT8XX_PARAM_TO_UINT32(addressRAMG), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, height) };
  const eERRORRESULT Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;
  return FT8XX_CMD_WaitEndGPUprocess(pComp);
}


//=============================================================================
// Append commands to current display list on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_AppendToDisplayList(FT8XX *pComp, const uint32_t offsetRAMG, const uint32_t size)
{
  const uint32_t Cmds[] = { FT8XX_APPEND(offsetRAMG, size) };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Swap the current display list on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_SwapDisplayList(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_SWAP_DISPLAY_LIST };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// End the current display list on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_EndDisplayList(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_END_DISPLAY_LIST };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//-----------------------------------------------------------------------------



//=============================================================================
// Draw a point at specified coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawPoint(FT8XX *pComp, const int16_t x, const int16_t y)
{
  const uint32_t Cmds[] = { FT8XX_DRAW_POINT(x, y) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a line at specified coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawLine(FT8XX *pComp, const int16_t x1, const int16_t y1, const int16_t x2, const int16_t y2)
{
  const uint32_t Cmds[] = { FT8XX_DRAW_LINE(x1, y1, x2, y2) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a rectangle at specified coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawRect(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height)
{
  const uint32_t Cmds[] = { FT8XX_DRAW_RECT(x, y, width, height) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a circle at specified coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawCircle(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t size)
{
  const uint32_t Cmds[] = { FT8XX_DRAW_CIRCLE(x, y, size) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a line strip at multiple coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawLineStrip(FT8XX *pComp, uint32_t count, ...)
{
  if (count == 0) return ERR_NONE;
  eERRORRESULT ErrorSend = ERR_NONE;

  //--- Start strip lines ---
  eERRORRESULT Error = FT8XX_CMD_StartUpdate(pComp);                               // Start updating the content of the line strip
  _FT8XX_RETURN_IF_ERROR;                                                          // If there is an error while calling FT8XX_CMD_StartUpdate() then return the error

  _Static_assert(sizeof(uint32_t) >= sizeof(int), "FT8XX_DrawLineStrip varargs assume uint32_t >= int");
  va_list args;
  va_start(args, count);
  const uint32_t FirstArg = va_arg(args, uint32_t);
  const uint32_t StartX = (FirstArg >> 16) & 0xFFFF;
  const uint32_t StartY = (FirstArg >>  0) & 0xFFFF;
  const uint32_t CmdStart[] = { FT8XX_DRAWSTRIP_START(StartX, StartY) };
  Error = FT8XX_CMD_SendCommands(pComp, &CmdStart[0], FT8XX_COUNT_OF(CmdStart));
  --count;

  //--- Send each points of the strip line 1 by 1 ---
  while (count > 0)
  {
    const uint32_t Argument = va_arg(args, uint32_t);                              // Get value from FT8XX_POINT()
    const uint32_t X = (Argument >> 16) & 0xFFFF;                                  // Get X coordinate from FT8XX_POINT()
    const uint32_t Y = (Argument >>  0) & 0xFFFF;                                  // Get Y coordinate from FT8XX_POINT()
    const uint32_t CmdPoint[] = { FT8XX_DRAWSTRIP_NEXT(X, Y) };
    Error = FT8XX_CMD_SendCommands(pComp, &CmdPoint[0], FT8XX_COUNT_OF(CmdPoint)); // Send next point of the line strip
    if (Error != ERR_NONE) break;                                                  // If there is an error while calling FT8XX_CMD_SendCommands() then break
    --count;
  }
  va_end(args);
  if (Error != ERR_NONE) ErrorSend = Error;                                        // If there is an error while calling FT8XX_CMD_SendCommands() then save the error

  //--- End strip lines ---
  if (ErrorSend == ERR_NONE)
  {
    const uint32_t CmdEnd[] = { FT8XX_DRAWSTRIP_END };
    Error = FT8XX_CMD_SendCommands(pComp, &CmdEnd[0], FT8XX_COUNT_OF(CmdEnd));     // Send end of line strip
    if (Error != ERR_NONE) ErrorSend = Error;
  }
  if (ErrorSend != ERR_NONE)
  {
    FT8XX_CMD_AbortUpdate(pComp);                                                  // Rollback: discard partial commands
    return ErrorSend;
  }
  return FT8XX_CMD_EndUpdate(pComp);                                               // End updating the content of the line strip
}


//=============================================================================
// Draw a character at specified coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawCharacter(FT8XX *pComp, const int16_t x, const int16_t y, const uint8_t fontSize, const char character)
{
  eERRORRESULT Error = ERR_NONE;

  //--- Prepare the FONT ---
  uint32_t Handle = 15;
  if (fontSize > 31)                                                               // Fonts 0 to 31 are bitmap handles (16 to 31 are the ROM fonts), 32 to 34 are ROM fonts to load in a handle
  {
    Error = FT8XX_SetROMFONTbitmapHandle(pComp, fontSize, Handle);
    _FT8XX_RETURN_IF_ERROR;                                                        // If there is an error while calling FT8XX_SetROMFONTbitmapHandle() then return the error
  }
  else Handle = fontSize;

  //--- Draw the character ---
  if ((x >= 0) && (x <= 511) && (y >= 0) && (y <= 511))                            // VERTEX2II reaches only the pixels 0 to 511
  {
    const uint32_t Cmds[] = { FT8XX_DRAW_CHAR(x, y, Handle, character) };
    return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  }
  const uint32_t CmdsF[] = { FT8XX_BEGIN(FT8XX_PRIM_OP_BITMAPS), FT8XX_BITMAP_HANDLE(Handle), FT8XX_CELL((uint8_t)character), FT8XX_VERTEX2F_PX(x, y) };
  return FT8XX_CMD_SendCommands(pComp, &CmdsF[0], FT8XX_COUNT_OF(CmdsF));
}


//=============================================================================
// Draw a text at specified coordinate on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DrawText(FT8XX *pComp, const int16_t x, const int16_t y, const uint8_t fontSize, const setFT8XX_TextOptParam options, const char* format, ...)
{
#ifdef CHECK_NULL_PARAM
  if (format == NULL) return ERR_GENERATE(ERR__NULL_POINTER);
#endif
  if (*format == 0) return ERR_NONE;
  eERRORRESULT Error, ErrorSend = ERR_NONE;

  //--- Prepare the FONT ---
  uint32_t Handle = 15;
  if (fontSize > 31)                                                                               // Fonts 0 to 31 are bitmap handles (16 to 31 are the ROM fonts), 32 to 34 are ROM fonts to load in a handle
  {
    Error = FT8XX_SetROMFONTbitmapHandle(pComp, fontSize, Handle);
    _FT8XX_RETURN_IF_ERROR;                                                                        // If there is an error while calling FT8XX_SetROMFONTbitmapHandle() then return the error
  }
  else Handle = fontSize;

  //--- Build the string to send ---
  va_list args;
  va_start(args, format);
  FT8XX_TextBuffer TextBuff;
  const int Written = FT8XX_VSNPRINTF(&TextBuff.Text[0], FT8XX_TEXT_BUFFER_SIZE_ALIGNED, format, args); // Build the string to send with zero terminal and get its size
  va_end(args);

  if (Written < 0) return ERR_GENERATE(ERR__PARSE_ERROR);                                          // Encoding error of the format
  if (Written == 0) return ERR_NONE;                                                               // Empty result, nothing to draw

  //--- Handle truncation ---
  bool Truncated = false;
  int Size = Written;
  if ((size_t)Size >= FT8XX_TEXT_BUFFER_SIZE_ALIGNED)
  {
    Size = FT8XX_TEXT_BUFFER_SIZE_ALIGNED - 1;                                                     // Cap to buffer capacity (excluding null terminator)
    Truncated = true;
  }

  //--- Align with zero ---
  char* pBuff = &TextBuff.Text[Size];                                                              // Select zero terminal
  *pBuff++ = '\0';                                                                                 // Ensure null termination
  const size_t TotalWithNull = Size + 1;                                                           // Include null terminator
  const size_t PadCount = (4 - (TotalWithNull & 0x3)) & 0x3;                                       // 0 if already aligned, else 1-3
  for (size_t zAlign = 0; zAlign < PadCount; ++zAlign) *pBuff++ = 0;                               // Fill with 0 to align
  // The text bytes are sent in the order of the memory: no swap is needed for a big endian CPU (only the commands are 32-bit words)

  //--- Start text command ---
  Error = FT8XX_CMD_StartUpdate(pComp);                                                            // Start updating the content of the text
  _FT8XX_RETURN_IF_ERROR;                                                                          // If there is an error while calling FT8XX_CMD_StartUpdate() then return the error
  const uint32_t CmdStart[] = { FT8XX_DRAW_TEXT_START(x, y, Handle, options) };
  Error = FT8XX_CMD_SendCommands(pComp, &CmdStart[0], FT8XX_COUNT_OF(CmdStart));                   // Start text command
  if (Error == ERR_NONE)
  {
    //--- Send data ---
    const size_t SendSize = TotalWithNull + PadCount;                                              // Actual byte count to send: the text, its NUL and the padding up to the next 4 bytes (nothing more: a word of zeros would be a DISPLAY command)
    Error = FT8XX_CMD_SendCommands(pComp, &TextBuff.Uint32[0], SendSize / sizeof(uint32_t));       // Send the text
    if (Error != ERR_NONE) ErrorSend = Error;                                                      // If there is an error while calling FT8XX_CMD_SendCommands() then save the error

    //--- End text command ---
    if (ErrorSend == ERR_NONE)
    {
      const uint32_t CmdEnd[] = { FT8XX_DRAW_TEXT_END };
      Error = FT8XX_CMD_SendCommands(pComp, &CmdEnd[0], FT8XX_COUNT_OF(CmdEnd));                   // Send end of text
      if (Error != ERR_NONE) ErrorSend = Error;                                                    // If there is an error while calling FT8XX_CMD_SendCommands() and no saved error then save the error
    }
  }
  else ErrorSend = Error;                                                                          // If there is an error while calling FT8XX_CMD_SendCommands() then save the error

  //--- End update ---
  if (ErrorSend != ERR_NONE)
  {
    FT8XX_CMD_AbortUpdate(pComp);                                                                  // Rollback: discard partial commands
    return ErrorSend;
  }
  Error = FT8XX_CMD_EndUpdate(pComp);                                                              // Commit: flush write pointer
  _FT8XX_RETURN_IF_ERROR;                                                                          // Then end-update errors
  return Truncated ? ERR_GENERATE(ERR__DATA_TRUNCATED) : ERR_NONE;                                 // Finally, signal truncation if it occurred
}


//=============================================================================
// Load (decompress) an image into RAM_G in the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_LoadImage(FT8XX *pComp, eFT8XX_LoadImageSourceData srcDataPos, const uint32_t decompressAddr, const uint8_t* data, uint32_t dataSize, uint16_t* const width, uint16_t* const height)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if ((pComp->Cache.UpdateCount > 0) && ((width != NULL) || (height != NULL))) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  bool PutDataInCmd = false;
  eERRORRESULT ErrorSend = ERR_NONE;

  //--- Check DMA ---
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                                        // In an update the free space is computed with the cached pointers
  _FT8XX_RETURN_IF_ERROR;

  //--- Get free spaces ---
  if (pComp->Cache.UpdateCount == 0)                                                                 // Check only if not in an update
  {
    Error = _FT8XX_CMD_GetBufferReadPointer(pComp);                                                  // Get command buffer read pointer
    _FT8XX_RETURN_IF_ERROR;                                                                          // If there is an error while calling _FT8XX_CMD_GetBufferReadPointer() then return the error
  }
  const uint32_t CMDfreeSpace = _FT8XX_CMD_GetFreeSpace(pComp);                                      // Get command buffer free space

  //--- Check where to put image data ---
  const uint32_t MAX_CMD_FREE_SPACE = (FT8XX_RAM_CMD_Mask - (sizeof(uint32_t) * 4));                 // Max data size that can be put in the command buffer (the command takes 3 words and 4 bytes are always kept free)
  const uint32_t CMDneeded = (uint32_t)(sizeof(uint32_t) * 3) + ((dataSize + 3u) & ~(uint32_t)0x3u); // Command buffer space needed to put the command and the data in it
  switch (srcDataPos)
  {
    case FT8XX_SourceDataInCmd:
      if (CMDfreeSpace < CMDneeded)
      {
        if ((dataSize > MAX_CMD_FREE_SPACE)                                                          // If the size of data is superior to the command possible space (4 4-bytes data because of #FT8XX_CMD_LOADIMAGE parameters)
         || (pComp->Cache.UpdateCount > 0)) return ERR_GENERATE(ERR__NOT_ENOUGH_SPACE);              // Or in an update, there is no possibility to gain more free space
      }
      PutDataInCmd = true;
      break;

    case FT8XX_SourceDataInFIFO:
      if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);            // No media FIFO on the FT80X
      if ((pComp->RAM_G_FIFO.RAMG_FIFOsize < sizeof(uint32_t)) || (FT8XX_RAMG_ALIGN4(dataSize) > (pComp->RAM_G_FIFO.RAMG_FIFOsize - sizeof(uint32_t)))) return ERR_GENERATE(ERR__NOT_ENOUGH_SPACE); // If the size of data is superior to the FIFO size, there is no possibility to gain more free space
      break;

    case FT8XX_SourceDataAuto:
      if (CMDneeded <= CMDfreeSpace) PutDataInCmd = true;                                            // Put source data into the command buffer if there is enough free space
      else if (pComp->Cache.UpdateCount == 0)
      {
        if ((pComp->RAM_G_FIFO.RAMG_FIFOsize >= sizeof(uint32_t)) && (FT8XX_RAMG_ALIGN4(dataSize) <= (pComp->RAM_G_FIFO.RAMG_FIFOsize - sizeof(uint32_t)))) PutDataInCmd = false; // (the FIFO size is 0 on the FT80X) // Else put source data into the RAM_G FIFO if there is enough free space and not in an update
        else if (dataSize <= MAX_CMD_FREE_SPACE) PutDataInCmd = true;                                // Else put source data into the command buffer if there is enough free space and not in an update
        else return ERR_GENERATE(ERR__NOT_ENOUGH_SPACE);                                             // Else there is no possibility to store the source data for decompression
      }
      else return ERR_GENERATE(ERR__NOT_ENOUGH_SPACE);                                               // Else there is no possibility to store the source data for decompression
      break;
  }

  //--- Put data in RAM_G FIFO ---
  if (PutDataInCmd == false)
  {
    Error = FT8XX_RAMG_SendData(pComp, data, dataSize);                                              // Send data to RAM_G
    _FT8XX_RETURN_IF_ERROR;                                                                          // If there is an error while calling FT8XX_RAMG_SendData() then return the error
  }

  //--- Wait the space for the command and the data ---
  if (PutDataInCmd && (pComp->Cache.UpdateCount == 0) && (CMDfreeSpace < CMDneeded))
  {
    Error = FT8XX_CMD_CheckTheSpaceAvailable(pComp, (uint16_t)CMDneeded, true);                      // Wait that the co-processor executes the previous commands
    _FT8XX_RETURN_IF_ERROR;                                                                          // If there is an error while calling FT8XX_CMD_CheckTheSpaceAvailable() then return the error
  }
  //--- Start a load image ---
  Error = FT8XX_CMD_StartUpdate(pComp);                                                              // Start updating the load image command
  _FT8XX_RETURN_IF_ERROR;                                                                            // If there is an error while calling FT8XX_CMD_StartUpdate() then return the error

  //--- Send command and data if possible ---
  const uint32_t Cmds[] = { FT8XX_LOADIMAGE_START(decompressAddr, FT8XX_LOADIMAGE_OPT_RGB565 | FT8XX_LOADIMAGE_OPT_NODL | (PutDataInCmd ? 0 : FT8XX_LOADIMAGE_OPT_MEDIAFIFO)) };
  Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  if (PutDataInCmd)
  {
    if (Error == ERR_NONE)
    {
      //--- Send 4-byte aligned bulk data ---
      const size_t alignedSize = dataSize & ~(size_t)0x3;                                            // Compute the 4-byte aligned portion
      if (alignedSize > 0)
      {
        if (((uintptr_t)data & 0x3) == 0)
        {
          //--- Fast path: data pointer is already 4-byte aligned, send directly ---
          Error = FT8XX_CMD_SendCommands(pComp, (const uint32_t*)(const void*)data, alignedSize / sizeof(uint32_t));
          if (Error != ERR_NONE) ErrorSend = Error;                                                  // Save error, fall through to EndUpdate
        }
        else
        {
          //--- Slow path: data pointer is NOT aligned, send word-by-word via memcpy ---
          for (size_t i = 0; (i < alignedSize) && (Error == ERR_NONE); i += sizeof(uint32_t))
          {
            uint32_t word;
            memcpy(&word, &data[i], sizeof(uint32_t));                                               // Safe unaligned read, no UB on any architecture
            Error = FT8XX_CMD_SendCommands(pComp, &word, 1);
          }
          if (Error != ERR_NONE) ErrorSend = Error;                                                  // Save error, fall through to EndUpdate
        }
      }

      //--- Send remaining 1-3 bytes (if any), padded with zeros ---
      if (Error == ERR_NONE)
      {
        const uint8_t* pTail = data + alignedSize;                                                   // Point to the beginning of remaining unaligned data
        const uint32_t tailSize = dataSize - (uint32_t)alignedSize;                                  // Get remaining byte count (0..3)
        if (tailSize > 0)
        {
          const uint32_t AlignData = FT8XX_4PARAM_TO_UINT32(pTail[0], (tailSize > 1 ? pTail[1] : 0x00), (tailSize > 2 ? pTail[2] : 0x00), 0x00);
          Error = FT8XX_CMD_SendCommands(pComp, &AlignData, 1);                                      // Send last padded word
          if (Error != ERR_NONE) ErrorSend = Error;                                                  // Save error, fall through to EndUpdate
        }
      }
    }
    else ErrorSend = Error;                                                                          // If there is an error while calling FT8XX_CMD_SendCommands() then save the error
  }

  //--- End load image ---
  if (ErrorSend != ERR_NONE)
  {
    FT8XX_CMD_AbortUpdate(pComp);                                                                    // Rollback: discard partial commands
    return ErrorSend;
  }
  Error = FT8XX_CMD_EndUpdate(pComp);                                                                // End updating the load image command

  //--- Get decompressed image information ---
  if ((width != NULL) || (height != NULL))
  {
    _FT8XX_RETURN_IF_ERROR;                                                                          // If there is an error while calling FT8XX_CMD_EndUpdate() then return the error

    //--- Wait end image decompression ---
    Error = FT8XX_CMD_WaitEndGPUprocess(pComp);                                                      // Wait end of process
    _FT8XX_RETURN_IF_ERROR;                                                                          // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error

    //--- Get image properties ---
    Error = FT8XX_GetImageProperties(pComp, NULL, width, height);
  }
  return Error;
}


//=============================================================================
// Get last decompressed image properties in the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_GetImageProperties(FT8XX *pComp, uint32_t* const decompressAddr, uint16_t* const width, uint16_t* const height)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);           // Impossible to do this with an update in progress
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                          // The end of a DMA transfer of commands moves the write pointer
  _FT8XX_RETURN_IF_ERROR;
  uint32_t ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((pComp->Cache.WriteBufferPointer + 4) & FT8XX_RAM_CMD_Mask);

  //--- Send command ---
  const uint32_t Cmds[] = { FT8XX_GET_IMAGE_PROPS };
  Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;                                                              // If there is an error while calling FT8XX_CMD_SendCommands() then return the error

  //--- Wait ---
  Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  _FT8XX_RETURN_IF_ERROR;                                                              // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error

  //--- Get properties ---
  uint32_t TmpValue;
  if (decompressAddr != NULL)
  {
    Error = FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), decompressAddr); // Get pointer result
    _FT8XX_RETURN_IF_ERROR;                                                            // If there is an error while calling FT8XX_ReadRegister() then return the error
  }
  ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((ResultAddr - RamFT8XX_RAM_CMD_StartAddress + 4) & FT8XX_RAM_CMD_Mask);
  if (width != NULL)
  {
    Error = FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), &TmpValue);      // Get width result
    _FT8XX_RETURN_IF_ERROR;                                                            // If there is an error while calling FT8XX_ReadRegister() then return the error
    *width = (uint16_t)TmpValue;
  }
  ResultAddr = RamFT8XX_RAM_CMD_StartAddress + ((ResultAddr - RamFT8XX_RAM_CMD_StartAddress + 4) & FT8XX_RAM_CMD_Mask);
  if (height != NULL)
  {
    Error = FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(ResultAddr), &TmpValue);      // Get height result
    _FT8XX_RETURN_IF_ERROR;                                                            // If there is an error while calling FT8XX_ReadRegister() then return the error
    *height = (uint16_t)TmpValue;
  }
  return ERR_NONE;
}


//=============================================================================
// Compute the bitmap line stride in bytes for a given pixel format and width
//=============================================================================
uint16_t FT8XX_GetBytesPerPixel(const eFT8XX_BitmapPixelFormat format, const uint16_t width)
{
  switch (format)
  {
    // Sub-byte formats: round up to nearest byte boundary
    case FT8XX_BMP_FORMAT_L1:           return (uint16_t)((width + 7u) >> 3); // 1 bit/pixel  -> ceil(width / 8)
    case FT8XX_BMP_FORMAT_L2:           return (uint16_t)((width + 3u) >> 2); // 2 bits/pixel -> ceil(width / 4)
    case FT8XX_BMP_FORMAT_L4:           return (uint16_t)((width + 1u) >> 1); // 4 bits/pixel -> ceil(width / 2)

    // 1 byte/pixel formats
    case FT8XX_BMP_FORMAT_L8:           // fall through
    case FT8XX_BMP_FORMAT_RGB332:       // fall through
    case FT8XX_BMP_FORMAT_ARGB2:        // fall through
    case FT8XX_BMP_FORMAT_PALETTED565:  // fall through
    case FT8XX_BMP_FORMAT_PALETTED4444: // fall through
    case FT8XX_BMP_FORMAT_PALETTED8:    return (uint16_t)(width * 1u);        // 8 bits/pixel

    // 2 bytes/pixel formats
    case FT8XX_BMP_FORMAT_ARGB1555: // fall through
    case FT8XX_BMP_FORMAT_ARGB4:    // fall through
    case FT8XX_BMP_FORMAT_RGB565:       return (uint16_t)(width * 2u);        // 16 bits/pixel

    // Special formats: no generic stride computation possible
    case FT8XX_BMP_FORMAT_TEXT8X8:  // fall through
    case FT8XX_BMP_FORMAT_TEXTVGA:  // fall through
    case FT8XX_BMP_FORMAT_BARGRAPH: // fall through
    default:                            return 0u;                            // Unsupported or special format
  }
}


//=============================================================================
// Display a bitmap image from RAM_G in the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_DisplayBitmap(FT8XX *pComp, const uint32_t offsetRAMG, const uint16_t x, const uint16_t y, const uint16_t width, const uint16_t height, const uint16_t stride, const int16_t scale, const int16_t rotation, const eFT8XX_BitmapPixelFormat bitmapPixelFormat)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  // Guard against invalid scale values
  if (scale <= 0) return ERR_GENERATE(ERR__PARAMETER_ERROR);

  // Use uint32_t intermediate to avoid silent uint16_t overflow
  const uint32_t ScaledW32 = (uint32_t)width  * (uint32_t)scale;
  const uint32_t ScaledH32 = (uint32_t)height * (uint32_t)scale;
  const bool Is80X = FT8XX_IS_FT80X(pComp->InternalConfig);
  if ((ScaledW32 > (Is80X ? FT80X_RESOLUTION_WIDTH_MAX : FT81X_RESOLUTION_WIDTH_MAX)) || (ScaledH32 > (Is80X ? FT80X_RESOLUTION_HEIGHT_MAX : FT81X_RESOLUTION_HEIGHT_MAX))) return ERR_GENERATE(ERR__OUT_OF_RANGE);
  if (Is80X && ((ScaledW32 > 511u) || (ScaledH32 > 511u) || (height > 511u) || (stride > 1023u))) return ERR_GENERATE(ERR__OUT_OF_RANGE); // No BITMAP_LAYOUT_H and BITMAP_SIZE_H on the FT80X: 9-bit sizes and 10-bit stride

  const uint16_t ScaledW = (uint16_t)ScaledW32;
  const uint16_t ScaledH = (uint16_t)ScaledH32;
  const uint32_t Cmds[] =
  {
    FT8XX_BITMAP_HANDLE(0),                                                         // The bitmap parameters below are the ones of the handle 0
    FT8XX_BITMAP_SOURCE(RamFT8XX_RAM_G_StartAddress + offsetRAMG),
    FT8XX_BITMAP_LAYOUT(bitmapPixelFormat, stride, height),                         // Use caller-provided stride instead of hardcoded width * 2
    FT8XX_BITMAP_LAYOUT_H(stride >> 10, height >> 9),                               // High bits of layout
    FT8XX_BITMAP_SIZE(FT8XX_NEAREST, FT8XX_BORDER, FT8XX_BORDER, ScaledW, ScaledH),
    FT8XX_BITMAP_SIZE_H(ScaledW >> 9, ScaledH >> 9),                                // High bits of size
    FT8XX_BEGIN(FT8XX_PRIM_OP_BITMAPS),
    FT8XX_CMD(FT8XX_CMD_LOADIDENTITY),
    FT8XX_CMD(FT8XX_CMD_TRANSLATE),
    FT8XX_SWAP_IF_NEEDED((uint32_t)((int32_t)ScaledW / 2) << 16),                   // +center (scaled)
    FT8XX_SWAP_IF_NEEDED((uint32_t)((int32_t)ScaledH / 2) << 16),
    FT8XX_CMD(FT8XX_CMD_SCALE),
    FT8XX_SWAP_IF_NEEDED((int32_t)scale << 16),
    FT8XX_SWAP_IF_NEEDED((int32_t)scale << 16),
    FT8XX_CMD(FT8XX_CMD_ROTATE),
    FT8XX_SWAP_IF_NEEDED((uint32_t)(((int32_t)rotation * 65536L) / 360L)),
    FT8XX_CMD(FT8XX_CMD_TRANSLATE),
    FT8XX_SWAP_IF_NEEDED((uint32_t)(65536L * (-(int32_t)(width  >> 1)))),           // -center (unscaled)
    FT8XX_SWAP_IF_NEEDED((uint32_t)(65536L * (-(int32_t)(height >> 1)))),
    FT8XX_CMD(FT8XX_CMD_SETMATRIX),
    FT8XX_BLEND_FUNC(FT8XX_BLENDER_ONE, FT8XX_BLENDER_ONE),
    FT8XX_CELL(0),
    FT8XX_VERTEX2F_PX(x, y)
  };
  if (Is80X)                                                                        // FT80X: remove BITMAP_LAYOUT_H (3) and BITMAP_SIZE_H (5), they do not exist
  {
    uint32_t Cmds80[FT8XX_COUNT_OF(Cmds) - 2]; size_t n = 0;
    for (size_t z = 0; z < FT8XX_COUNT_OF(Cmds); ++z) if ((z != 3) && (z != 5)) Cmds80[n++] = Cmds[z];
    return FT8XX_CMD_SendCommands(pComp, &Cmds80[0], n);
  }
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//-----------------------------------------------------------------------------







//********************************************************************************************************************
// FT8XX audio API
//********************************************************************************************************************
//=============================================================================
// Set volume of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_SetVolume(FT8XX *pComp, const uint8_t playbackVolume, const uint8_t synthesizerVolume)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  const eERRORRESULT Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_VOL_PB, (uint32_t)playbackVolume);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_VOL_SOUND, (uint32_t)synthesizerVolume);
}


//=============================================================================
// Play sound of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_PlaySound(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAY, FT8XX_AUDIO_PLAYSOUND);
}


//=============================================================================
// Is the FT8XX playing sound?
//=============================================================================
eERRORRESULT FT8XX_AUDIO_IsSoundPlaying(FT8XX *pComp, bool* const isPlaying)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (isPlaying == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  uint32_t Value = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_PLAY, &Value);
  if (Error == ERR_NONE) *isPlaying = FT8XX_AUDIO_IS_PLAYING(Value);
  return Error;
}


//=============================================================================
// Set MIDI sound of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_SetMIDIsound(FT8XX *pComp, const FT8XX_MIDInoteEffect midiNote, const eFT8XX_SoundEffect effect)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  FT8XX_SOUND_Register Reg = { .SOUND = (uint16_t)(FT8XX_AUDIO_SOUND_NOTE_SET(midiNote) | FT8XX_AUDIO_SOUND_EFFECT_SET(effect)) };
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_SOUND, (uint32_t)Reg.SOUND);
}


//=============================================================================
// Stop the sound of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_StopSound(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  const eERRORRESULT Error = FT8XX_AUDIO_SetMIDIsound(pComp, 0, FT8XX_SOUND_SILENCE);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_AUDIO_SetMIDIsound() then return the error
  return FT8XX_AUDIO_PlaySound(pComp);
}

//-----------------------------------------------------------------------------



//=============================================================================
// Play an audio in RAM_G of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_PlayAudio(FT8XX *pComp, const uint32_t offsetRAMG, const uint32_t size, const uint16_t sampleRateHz, const eFT8XX_AudioFormat format, const bool loop)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  if ((offsetRAMG & 0x7) > 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);   // offsetRAMG shall be 8-bytes aligned
  if ((size       & 0x7) > 0) return ERR_GENERATE(ERR__ADDRESS_ALIGNMENT);   // Size of data shall be 8-bytes aligned
  eERRORRESULT Error;
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_START,  (uint32_t)offsetRAMG);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_LENGTH, (uint32_t)size);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_FREQ,   (uint32_t)sampleRateHz);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_FORMAT, (uint32_t)format);
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_LOOP,   (loop ? 1 : 0));
  _FT8XX_RETURN_IF_ERROR;                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_PLAY, FT8XX_AUDIO_PLAYSOUND);
}


//=============================================================================
// Is the FT8XX playing audio?
//=============================================================================
eERRORRESULT FT8XX_AUDIO_IsAudioPlaying(FT8XX *pComp, bool* const isPlaying)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (isPlaying == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  uint32_t Value = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_PLAYBACK_PLAY, &Value);
  if (Error == ERR_NONE) *isPlaying = FT8XX_AUDIO_IS_PLAYING(Value);
  return Error;
}


//=============================================================================
// Get audio read pointer in RAM_G of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_GetAudioReadPointer(FT8XX *pComp, uint32_t* const readPointer)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (readPointer == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  uint32_t Pointer = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_PLAYBACK_READPTR, &Pointer);
  if (Error == ERR_NONE) *readPointer = FT8XX_AUDIO_READ_POINTER_GET(Pointer);
  return Error;
}


//=============================================================================
// Stop the audio playback of the FT8XX audio
//=============================================================================
eERRORRESULT FT8XX_AUDIO_StopAudio(FT8XX *pComp)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);              // Impossible to do this with an update in progress
  const eERRORRESULT Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_LENGTH, 0); // Set length to 0
  _FT8XX_RETURN_IF_ERROR;                                                                 // If there is an error while calling FT8XX_WriteRegister() then return the error
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_PLAYBACK_PLAY, FT8XX_AUDIO_PLAYSOUND);
}

//-----------------------------------------------------------------------------







//********************************************************************************************************************
// FT8XX touch panel API
//********************************************************************************************************************
//=============================================================================
// Configure the touch screen on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_Configuration(FT8XX *pComp, const FT8XX_TouchConfig* const pConf)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  FT8XX_TOUCH_CONFIG_Register Reg = { 0 };
  eERRORRESULT Error = ERR_NONE;
  pComp->InternalConfig &= ~FT8XX_MULTI_TOUCH;                                                                                  // Clear multi-touch flag
  if (FT8XX_DEV_IS_CAPACITIVE(pComp->InternalConfig))                                                                           // If device support capacitive touch?
  {
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CTOUCH_MODE, FT8XX_TOUCH_MODE_SET(pConf->Mode));                            // Set the touch mode configuration of the FT8XX
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CTOUCH_EXTENDED, (pConf->Capacitive.UseMultiTouch ? 0 : 1));                // Set the extended touch configuration of the FT8XX
    if (pConf->Capacitive.UseMultiTouch) pComp->InternalConfig |= FT8XX_MULTI_TOUCH;                                            // Save the multi-touch configuration
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Reg.CONFIG = FT8XX_TOUCH_CONFIG_CAPACITIVE                                                                                  // Touch screen is capacitive
#ifdef FT8XX_USE_FOCALTECH_TOUCH
               | ((pConf->Capacitive.Azoteq && (pConf->TouchCtrl != FT8XX_TOUCH_FOCALTECH_FT6XX6)) ? FT8XX_TOUCH_CONFIG_VENDOR_AZOTEQ : FT8XX_TOUCH_CONFIG_VENDOR_FOCALTECH) // Set vendor of capacitive touch screen
#else
               | (pConf->Capacitive.Azoteq ? FT8XX_TOUCH_CONFIG_VENDOR_AZOTEQ : FT8XX_TOUCH_CONFIG_VENDOR_FOCALTECH)            // Set vendor of capacitive touch screen
#endif
               | (pConf->Capacitive.EnableLowPower ? FT8XX_TOUCH_CONFIG_LOWPOWEREN : 0)                                         // Enable low-power mode
               | FT8XX_TOUCH_CONFIG_I2CADDR_SET(pConf->Capacitive.I2Caddress)                                                   // Set I2C address
               | (pConf->Capacitive.Suppress300ms  ? FT8XX_TOUCH_CONFIG_SUPP300ms  : 0)                                         // Suppress 300ms startup
               | FT8XX_TOUCH_CONFIG_SAMPLER_SET(FT8XX_TOUCH_CONFIG_SAMPLER_DEFAULT_VALUE);                                      // Set default sampler clocks
  }
  else                                                                                                                          // Else device support resistive touch
  {
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_MODE, FT8XX_TOUCH_MODE_SET(pConf->Mode));                             // Set the touch mode configuration of the FT8XX
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_ADC_MODE, FT8XX_TOUCH_ADC_MODE_SET(pConf->Resistive.ADCmode));        // Set ADC sampling mode
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_CHARGE, FT8XX_TOUCH_CHARGE_SET(pConf->Resistive.ChargeTime));         // Set touch screen charge time
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_SETTLE, FT8XX_TOUCH_SETTLE_SET(pConf->Resistive.SettleTime));         // Set touch screen settle time
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_RZTHRESH, FT8XX_TOUCH_RZTHRESH_SET(pConf->Resistive.ResThreshold));   // Set touch screen resistance threshold
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_OVERSAMPLE, FT8XX_TOUCH_OVERSAMPLE_SET(pConf->Resistive.Oversample)); // Set oversample
    _FT8XX_RETURN_IF_ERROR;                                                                                                     // If there is an error while calling FT8XX_WriteRegister() then return the error
    if (pConf->Transform != NULL)                                                                                               // The touch matrix of this screen is given (kept from a previous calibration)?
    {
      Error = FT8XX_TOUCH_SetMatrixTransform(pComp, pConf->Transform);                                                          // Write it: no calibration needed
      _FT8XX_RETURN_IF_ERROR;                                                                                                   // If there is an error while calling FT8XX_TOUCH_SetMatrixTransform() then return the error
    }
    Reg.CONFIG = FT8XX_TOUCH_CONFIG_RESISTIVE                                                                                   // Touch screen is resistive
               | (pConf->Resistive.IgnoreShortCircuit ? FT8XX_TOUCH_CONFIG_SHRTCIRC : 0)                                        // Ignore short-circuit
               | FT8XX_TOUCH_CONFIG_I2CADDR_SET(FT8XX_TOUCH_CONFIG_I2CADDR_DEFAULT_VALUE)                                       // Set default I2C address
               | FT8XX_TOUCH_CONFIG_SAMPLER_SET(pConf->Resistive.SamplerClock);                                                 // Set sampler clocks
  }
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_NONE;                                                                   // No REG_TOUCH_CONFIG on the FT80X
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_CONFIG, Reg.CONFIG);                                                     // Set touch config
}


//=============================================================================
// Set a touch tracker on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_SetTracker(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height, const uint8_t tag)
{
  const uint32_t Cmds[] = { FT8XX_TOUCH_SET_TRACKER(x, y, width, height, tag) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Get a touch tracker on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_GetTracker(FT8XX *pComp, const uint8_t index, uint8_t* const tag, uint16_t* const value)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                                           // Impossible to do this with an update in progress
  if (index >= FT8XX_MULTI_TOUCH_POINTS_MAX) return ERR_GENERATE(ERR__PARAMETER_ERROR);                                // Tracker's index is between 0 and 4
  if ((FT8XX_USE_MULTI_TOUCH(pComp->InternalConfig) == false) && (index > 0)) return ERR_GENERATE(ERR__NOT_AVAILABLE); // No multi-touch but index > 0? return a Not Available error
  uint32_t Tracker = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_TRACKER + (index * sizeof(uint32_t)), &Tracker);
  if (Error == ERR_NONE)
  {
    if (tag   != NULL) *tag   = FT8XX_TRACKER_TAG_GET(Tracker);
    if (value != NULL) *value = FT8XX_TRACKER_VALUE_GET(Tracker);
  }
  return Error;
}



//=============================================================================
// Get a touch point on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_GetPoint(FT8XX *pComp, const uint8_t index, int16_t* const xPoint, int16_t* const yPoint, uint8_t* const tag, uint16_t* const xTag, uint16_t* const yTag)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                                           // Impossible to do this with an update in progress
  if (index >= FT8XX_MULTI_TOUCH_POINTS_MAX) return ERR_GENERATE(ERR__PARAMETER_ERROR);                                // Tracker's index is between 0 and 4
  if ((FT8XX_USE_MULTI_TOUCH(pComp->InternalConfig) == false) && (index > 0)) return ERR_GENERATE(ERR__NOT_AVAILABLE); // No multi-touch but index > 0? return a Not Available error

  //--- Get registers addresses ---
  eFT8XX_Registers RegTouchXY, RegTag, RegTagXY;
  switch (index)
  {
    default:
    case 0: RegTouchXY = RegFT8XX_REG_CTOUCH_TOUCH0_XY;
            RegTag     = RegFT8XX_REG_TOUCH_TAG;
            RegTagXY   = RegFT8XX_REG_TOUCH_TAG_XY;
           break;
    case 1: RegTouchXY = RegFT8XX_REG_CTOUCH_TOUCH1_XY;
            RegTag     = RegFT8XX_REG_TOUCH_TAG1;
            RegTagXY   = RegFT8XX_REG_TOUCH_TAG1_XY;
            break;
    case 2: RegTouchXY = RegFT8XX_REG_CTOUCH_TOUCH2_XY;
            RegTag     = RegFT8XX_REG_TOUCH_TAG2;
            RegTagXY   = RegFT8XX_REG_TOUCH_TAG2_XY;
            break;
    case 3: RegTouchXY = RegFT8XX_REG_CTOUCH_TOUCH3_XY;
            RegTag     = RegFT8XX_REG_TOUCH_TAG3;
            RegTagXY   = RegFT8XX_REG_TOUCH_TAG3_XY;
            break;
    case 4: RegTouchXY = RegFT8XX_REG_CTOUCH_TOUCH4_Y;                             // TOUCH4: Y only in this register
            RegTag     = RegFT8XX_REG_TOUCH_TAG4;
            RegTagXY   = RegFT8XX_REG_TOUCH_TAG4_XY;
            break;
  }

  //--- Get touch point values ---
  uint32_t TouchXY = 0;
  uint32_t TouchTagValue = 0;
  eERRORRESULT Error = ERR_NONE;

  if ((xPoint != NULL) || (yPoint != NULL))
  {
    if (index != 4)                                                                // TOUCH0-3: X and Y packed in same register
    {
      Error = FT8XX_ReadRegister(pComp, RegTouchXY, &TouchXY);                     // Read selected RegTouchXY
      _FT8XX_RETURN_IF_ERROR;
      if (xPoint != NULL) *xPoint = (int16_t)FT8XX_TOUCHx_XY_X_GET(TouchXY);       //*** Set X coordinate of Touch point
      if (yPoint != NULL) *yPoint = (int16_t)FT8XX_TOUCHx_XY_Y_GET(TouchXY);       //*** Set Y coordinate of Touch point
    }
    else                                                                           // TOUCH4: Y in REG_CTOUCH_TOUCH4_Y, X in REG_CTOUCH_TOUCH4_X
    {
      if (xPoint != NULL)
      {
        Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CTOUCH_TOUCH4_X, &TouchXY); // Read selected RegTouch4_X
        _FT8XX_RETURN_IF_ERROR;
        *xPoint = (int16_t)FT8XX_TOUCH4_XY_X_GET(TouchXY);                         //*** Set X coordinate of Touch point
      }
      if (yPoint != NULL)
      {
        Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CTOUCH_TOUCH4_Y, &TouchXY); // Read selected RegTouch4_Y
        _FT8XX_RETURN_IF_ERROR;
        *yPoint = (int16_t)FT8XX_TOUCHx_XY_Y_GET(TouchXY);                         //*** Set Y coordinate of Touch point
      }
    }
  }

  //--- Get touch tag value ---
  if (tag != NULL)
  {
    Error = FT8XX_ReadRegister(pComp, RegTag, &TouchTagValue);                     // Read selected RegTag
    _FT8XX_RETURN_IF_ERROR;                                                        // If there is a previous error then return the error
    *tag = FT8XX_TOUCH_TAG_GET(TouchTagValue);                                     //*** Set Tag value
  }

  //--- Get touch tag XY coordinates ---
  if ((xTag != NULL) || (yTag != NULL))
  {
    Error = FT8XX_ReadRegister(pComp, RegTagXY, &TouchXY);                         // Read selected RegTagXY
    _FT8XX_RETURN_IF_ERROR;                                                        // If there is a previous error then return the error
    if (index != 4)                                                                // If TOUCH0 to TOUCH3
    {                                                                              // TOUCH0-3: X and Y packed in same register
      if (xTag != NULL) *xTag = FT8XX_TOUCHx_XY_X_GET(TouchXY);                    //*** Set X coordinate of Tag
      if (yTag != NULL) *yTag = FT8XX_TOUCHx_XY_Y_GET(TouchXY);                    //*** Set Y coordinate of Tag
    }
    else                                                                           // TOUCH4: same split as touch point
    {
      if (yTag != NULL) *yTag = FT8XX_TOUCHx_XY_Y_GET(TouchXY);                    //*** Set Y coordinate of 4th-touch Tag
      if (xTag != NULL)
      {
        Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_CTOUCH_TOUCH4_X, &TouchXY); // Read X coordinate
        _FT8XX_RETURN_IF_ERROR;
        *xTag = FT8XX_TOUCH4_XY_X_GET(TouchXY);                                    //*** Set X coordinate of 4th-touch Tag
      }
    }
  }
  return Error;
}

//-----------------------------------------------------------------------------



//=============================================================================
// Set a touch transform matrix on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_SetMatrixTransform(FT8XX *pComp, const FT8XX_TouchTransform* const matrix)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (matrix == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  eERRORRESULT Error;
  for (size_t zIdx = 0; zIdx < FT8XX_TOUCH_TRANSFORM_MATRIX_COUNT; ++zIdx)
  {
    const eFT8XX_Registers Address = (eFT8XX_Registers)((uint32_t)RegFT8XX_REG_TOUCH_TRANSFORM + (zIdx * sizeof(uint32_t)));
    Error = FT8XX_WriteRegister(pComp, Address, matrix->TRANSFORM[zIdx]);
    _FT8XX_RETURN_IF_ERROR;                                               // If there is an error while calling FT8XX_WriteRegister() then return the error
  }
  return ERR_NONE;
}


//=============================================================================
// Get a touch transform matrix on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_GetMatrixTransform(FT8XX *pComp, FT8XX_TouchTransform* const matrix)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (matrix == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  eERRORRESULT Error;
  for (size_t zIdx = 0; zIdx < FT8XX_TOUCH_TRANSFORM_MATRIX_COUNT; ++zIdx)
  {
    const eFT8XX_Registers Address = (eFT8XX_Registers)((uint32_t)RegFT8XX_REG_TOUCH_TRANSFORM + (zIdx * sizeof(uint32_t)));
    uint32_t Value = 0;
    Error = FT8XX_ReadRegister(pComp, Address, &Value);
    _FT8XX_RETURN_IF_ERROR;                                               // If there is an error while calling FT8XX_ReadRegister() then return the error
    matrix->TRANSFORM[zIdx] = Value;
  }
  return ERR_NONE;
}

//-----------------------------------------------------------------------------



#ifdef FT8XX_USE_EXTERNAL_TOUCH // Called Touch Host mode in the AN336

//=============================================================================
// Set an external touch to the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_ETOUCH_SetPoint(FT8XX *pComp, uint16_t xPoint, uint16_t yPoint, uint8_t touchID, uint8_t phase, bool wait)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  if (pComp->fnGetCurrentms  == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);                 // Impossible to do this with an update in progress
  eERRORRESULT Error;

  //--- Set values ---
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_ETOUCH_TOUCH_X, FT8XX_EHOST_TOUCH_X_SET(xPoint));
  _FT8XX_RETURN_IF_ERROR;                                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_ETOUCH_TOUCH_Y, FT8XX_EHOST_TOUCH_Y_SET(yPoint));
  _FT8XX_RETURN_IF_ERROR;                                                                    // If there is an error while calling FT8XX_WriteRegister() then return the error
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_ETOUCH_TOUCH_ID, FT8XX_EHOST_TOUCH_ID_NUM_SET(touchID) | FT8XX_EHOST_TOUCH_ID_PH_SET(phase));

  //--- Wait if wanted ---
  if (wait)
  {
    _FT8XX_RETURN_IF_ERROR;                                                                  // If there is a previous error then return the error
    uint8_t ACKtouchID = 0xFF, ACKphase = 0xFF;
    const uint32_t StartTime = pComp->fnGetCurrentms();                                      // Start the timeout
    while (true)
    {
      Error = FT8XX_ETOUCH_GetACK(pComp, &ACKtouchID, &ACKphase);                            // Read ACK register
      if (Error != ERR_NONE) break;                                                          // If there is an error while calling FT8XX_ETOUCH_GetACK() then return the error
      if ((ACKtouchID == touchID) && (ACKphase == phase)) break;                             // ACK return the same ID and phase? break
      if (FT8XX_TIME_DIFF(StartTime, pComp->fnGetCurrentms()) > FT8XX_ETOUCH_ACK_TIMEOUT_MS) // Wait at least 1ms (the touch engine guarantees to process any touch in under 0.5ms) because GetCurrentms can be 1 cycle before the new ms
      {
        return ERR_GENERATE(ERR__DEVICE_TIMEOUT);                                            // Timeout? return the error
      }
    }
  }
  return Error;
}


//=============================================================================
// Get external touch acknowledgement by the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_ETOUCH_GetACK(FT8XX *pComp, uint8_t* const touchID, uint8_t* const phase)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE); // Impossible to do this with an update in progress
  uint32_t Ack = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_ETOUCH_ACK, &Ack);
  if (Error == ERR_NONE)
  {
    if (touchID != NULL) *touchID = FT8XX_EHOST_TOUCH_ACK_NUM_GET(Ack);
    if (phase   != NULL) *phase   = FT8XX_EHOST_TOUCH_ACK_PH_GET(Ack);
  }
  return Error;
}

#endif // #ifdef FT8XX_USE_EXTERNAL_TOUCH

//-----------------------------------------------------------------------------



//=============================================================================
// Perform a manual calibration on the FT8XX screen
//=============================================================================
eERRORRESULT FT8XX_TOUCH_Calibrate(FT8XX *pComp, const FT8XX_DisplayConfig* const pDispConf, FT8XX_TouchTransform* const matrix)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (pDispConf == NULL) || (matrix == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  // The dots are in the coordinates of the screen (0 to Hsize and 0 to Vsize): Hoffset and Voffset are timing parameters of the display, not a shift of the pixels
  const int32_t DisplayX[3] = { (int32_t)((((uint32_t)pDispConf->Hsize) * FT8XX_CALIB_MARGIN_PERCENT) / 100u),
                                (int32_t)((((uint32_t)pDispConf->Hsize) * FT8XX_CALIB_INNER_PERCENT)  / 100u),
                                (int32_t)((((uint32_t)pDispConf->Hsize) >> 1)                               ) };
  const int32_t DisplayY[3] = { (int32_t)((((uint32_t)pDispConf->Vsize) * FT8XX_CALIB_MARGIN_PERCENT) / 100u),
                                (int32_t)((((uint32_t)pDispConf->Vsize) >> 1)                               ),
                                (int32_t)((((uint32_t)pDispConf->Vsize) * FT8XX_CALIB_INNER_PERCENT)  / 100u) };
  int32_t TouchX[3], TouchY[3];
  uint32_t TouchValue = 0;
  size_t Point = 0;

  //--- Reject capacitive devices (raw ADC is 10-bit resistive only) ---
  if (FT8XX_DEV_IS_CAPACITIVE(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);

  //--- Detect a touch pressed ---
  bool IsTouchPressed;
  eERRORRESULT Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_TOUCH_DIRECT_XY, &TouchValue);
  _FT8XX_RETURN_IF_ERROR;
  IsTouchPressed = ((TouchValue & (0x8000u << 16)) == 0);                                                        // 'true' if a finger is detected

  //--- For each points ---
  while (Point < 3)
  {
    //--- Set display ---
    uint32_t Cmds[] =
    {
      FT8XX_DLSTART,
      FT8XX_CLEAR_COLOR_RGB(0, 0, 0),
      FT8XX_CLEAR(1, 1, 1),
      //--- Draw points ---
      FT8XX_COLOR_RGB(255, 0, 0), // Color Red
      FT8XX_POINT_SIZE(FT8XX_CALIB_POINT_SIZE_SUB_PX),
      FT8XX_DRAW_POINT((uint32_t)DisplayX[Point], (uint32_t)DisplayY[Point]),
      FT8XX_END,
      FT8XX_COLOR_RGB(255, 255, 255), // Color White
      FT8XX_DRAW_TEXT_START((pDispConf->Hsize / 2), FT8XX_CALIB_TEXT_Y_POS, FT8XX_CALIB_FONT, FT8XX_OPT_CENTER), // Draw text "Please tap on the dot"
        FT8XX_TEXT_24(FT8XX_CALIB_TEXT_TAP_DOT),
      FT8XX_DRAW_TEXT_START(DisplayX[Point], DisplayY[Point], FT8XX_CALIB_FONT, FT8XX_OPT_CENTER),               // Draw the point number
        FT8XX_DRAW_TEXT_NEXT((Point + 0x31), 0, 0, 0),
      FT8XX_END_DISPLAY_LIST,
      FT8XX_SWAP_DISPLAY_LIST
    };
    Error = FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
    _FT8XX_RETURN_IF_ERROR;                                                                                      // If there is an error while calling FT8XX_CMD_SendCommands() then return the error
    Error = FT8XX_CMD_WaitEndGPUprocess(pComp);                                                                  // Wait end of command completion
    _FT8XX_RETURN_IF_ERROR;                                                                                      // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
    FT8XX_DELAY_ms(FT8XX_CALIB_DEBOUNCE_MS);                                                                     // Fixed delay for debounce (300ms)

    //--- Get the point coordinate ---
    const uint32_t TouchStartTime = pComp->fnGetCurrentms();
    while(1)
    {
      Error = FT8XX_ReadRegister(pComp, RegFT8XX_REG_TOUCH_DIRECT_XY, &TouchValue);                              // Read for any new touch tag inputs
      _FT8XX_RETURN_IF_ERROR;                                                                                    // If there is an error while calling FT8XX_ReadRegister() then return the error
      if (FT8XX_TIME_DIFF(TouchStartTime, pComp->fnGetCurrentms()) > FT8XX_TOUCH_CALIBRATION_TIMEOUT_MS) return ERR_GENERATE(ERR__DEVICE_TIMEOUT);
      FT8XX_YIELD();                                                                                             // Give back CPU time to RTOS during touch polling

      //--- Check touch value ---
      if (IsTouchPressed)
      {
        if (TouchValue & 0x80000000u)                                                                            // Check if we have no touch
        {
          IsTouchPressed = false;
        }
      }
      else
      {
        if ((TouchValue & 0x80000000u) == 0u)                                                                    // Check if a touch is detected
        {
          TouchX[Point] = (int32_t)((TouchValue >> 16) & 0x03FF);                                                // RAW Touchscreen X coordinate
          TouchY[Point] = (int32_t)((TouchValue >>  0) & 0x03FF);                                                // RAW Touchscreen Y coordinate
          IsTouchPressed = true;
          ++Point;
          break;
        }
      }
    }
  }

  //--- Calculate the new matrix ---
  const int32_t Coefficient = ((TouchX[0] - TouchX[2]) * (TouchY[1] - TouchY[2]))
                            - ((TouchX[1] - TouchX[2]) * (TouchY[0] - TouchY[2]));
  if (Coefficient == 0) return ERR_GENERATE(ERR__CALIBRATION_ERROR);
  // Guard: reject near-degenerate calibrations that would overflow s15.16 result
  if ((Coefficient > -12554) && (Coefficient < 12554)) return ERR_GENERATE(ERR__CALIBRATION_ERROR);

  //--- TRANSFORM_A: (DisplayX deltas × TouchY deltas) fits in int32_t ---
  int32_t Transform;
  Transform = (((DisplayX[0] - DisplayX[2]) * (TouchY[1] - TouchY[2]))
             - ((DisplayX[1] - DisplayX[2]) * (TouchY[0] - TouchY[2])));
  matrix->Regs.TRANSFORM_A = (s32fp15_16)(((int64_t)Transform * 65536) / Coefficient);

  //--- TRANSFORM_B: (TouchX deltas × DisplayX deltas) fits in int32_t ---
  Transform = (((TouchX[0]   - TouchX[2]  ) * (DisplayX[1] - DisplayX[2]))
             - ((DisplayX[0] - DisplayX[2]) * (TouchX[1]   - TouchX[2]  )));
  matrix->Regs.TRANSFORM_B = (s32fp15_16)(((int64_t)Transform * 65536) / Coefficient);

  //--- TRANSFORM_C: triple product of TouchY × TouchX × DisplayX can exceed INT32_MAX ---
  int64_t Transform64; // Resolution max 800x600 for TRANSFORM_C and TRANSFORM_F.
  Transform64 = ((int64_t)TouchY[0] * ((int64_t)TouchX[2] * DisplayX[1] - (int64_t)TouchX[1] * DisplayX[2]))
              + ((int64_t)TouchY[1] * ((int64_t)TouchX[0] * DisplayX[2] - (int64_t)TouchX[2] * DisplayX[0]))
              + ((int64_t)TouchY[2] * ((int64_t)TouchX[1] * DisplayX[0] - (int64_t)TouchX[0] * DisplayX[1]));
  matrix->Regs.TRANSFORM_C = (s32fp15_16)((Transform64 * 65536) / Coefficient);

  //--- TRANSFORM_D: (DisplayY deltas × TouchY deltas) fits in int32_t ---
  Transform = (((DisplayY[0] - DisplayY[2]) * (TouchY[1] - TouchY[2]))
             - ((DisplayY[1] - DisplayY[2]) * (TouchY[0] - TouchY[2])));
  matrix->Regs.TRANSFORM_D = (s32fp15_16)(((int64_t)Transform * 65536) / Coefficient);

  //--- TRANSFORM_E: (TouchX deltas × DisplayY deltas) fits in int32_t ---
  Transform = (((TouchX[0]   - TouchX[2]  ) * (DisplayY[1] - DisplayY[2]))
             - ((DisplayY[0] - DisplayY[2]) * (TouchX[1]   - TouchX[2]  )));
  matrix->Regs.TRANSFORM_E = (s32fp15_16)(((int64_t)Transform * 65536) / Coefficient);

  //--- TRANSFORM_F: triple product of TouchY × TouchX × DisplayY can exceed INT32_MAX ---
  Transform64 = ((int64_t)TouchY[0] * ((int64_t)TouchX[2] * DisplayY[1] - (int64_t)TouchX[1] * DisplayY[2]))
              + ((int64_t)TouchY[1] * ((int64_t)TouchX[0] * DisplayY[2] - (int64_t)TouchX[2] * DisplayY[0]))
              + ((int64_t)TouchY[2] * ((int64_t)TouchX[1] * DisplayY[0] - (int64_t)TouchX[0] * DisplayY[1]));
  matrix->Regs.TRANSFORM_F = (s32fp15_16)((Transform64 * 65536) / Coefficient);

  return ERR_NONE;
}

//-----------------------------------------------------------------------------





#ifdef FT8XX_USE_WIDGETS
//********************************************************************************************************************
//=============================================================================
// [STATIC] Select the font of a widget
//=============================================================================
eERRORRESULT _FT8XX_WidgetFont(FT8XX *pComp, const uint8_t font, uint32_t* const handle)
{
  *handle = font;
  if (font <= 31) return ERR_NONE;
  *handle = 15;
  return FT8XX_SetROMFONTbitmapHandle(pComp, font, 15);
}


//=============================================================================
// [STATIC] Send the words of a command followed by a text
//=============================================================================
eERRORRESULT _FT8XX_SendWithText(FT8XX *pComp, const uint32_t* head, const size_t headCount, const char* text, const size_t textLen)
{
  uint32_t Words[4 + (FT8XX_TEXT_BUFFER_SIZE_ALIGNED / sizeof(uint32_t)) + 1];
  size_t Len = textLen; bool Truncated = false;
  if (Len >= FT8XX_TEXT_BUFFER_SIZE_ALIGNED) { Len = FT8XX_TEXT_BUFFER_SIZE_ALIGNED - 1; Truncated = true; }
  const size_t TextWords = (Len + 1 + 3) / 4;                        // The text, its zero and the padding
  memcpy(&Words[0], head, headCount * sizeof(uint32_t));
  Words[headCount + TextWords - 1] = 0;                              // The last word, zero padded
  memcpy(&Words[headCount], text, Len);                              // The bytes are in the order of the memory: no swap
  ((uint8_t*)&Words[headCount])[Len] = 0;
  const eERRORRESULT Error = FT8XX_CMD_SendCommands(pComp, &Words[0], headCount + TextWords);
  _FT8XX_RETURN_IF_ERROR;
  return Truncated ? ERR_GENERATE(ERR__DATA_TRUNCATED) : ERR_NONE;
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
//=============================================================================
// Set the foreground color of the widgets
//=============================================================================
eERRORRESULT FT8XX_SetForeColor(FT8XX *pComp, uint8_t red, uint8_t green, uint8_t blue)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_FGCOLOR), FT8XX_PARAM_TO_UINT32(((uint32_t)red << 16) | ((uint32_t)green << 8) | blue) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set the background color of the widgets
//=============================================================================
eERRORRESULT FT8XX_SetBackColor(FT8XX *pComp, uint8_t red, uint8_t green, uint8_t blue)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_BGCOLOR), FT8XX_PARAM_TO_UINT32(((uint32_t)red << 16) | ((uint32_t)green << 8) | blue) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set the color of the 3D effect gradient of the widgets
//=============================================================================
eERRORRESULT FT8XX_SetGradientColor(FT8XX *pComp, uint8_t red, uint8_t green, uint8_t blue)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_GRADCOLOR), FT8XX_PARAM_TO_UINT32(((uint32_t)red << 16) | ((uint32_t)green << 8) | blue) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
//=============================================================================
// Draw a button whose label is formatted like printf
//=============================================================================
eERRORRESULT FT8XX_DrawButton(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t font, uint16_t options, const char* format, ...)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (format == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t Handle; eERRORRESULT Error = _FT8XX_WidgetFont(pComp, font, &Handle);
  _FT8XX_RETURN_IF_ERROR;
  char Text[FT8XX_TEXT_BUFFER_SIZE_ALIGNED];
  va_list args; va_start(args, format);
  const int Written = FT8XX_VSNPRINTF(&Text[0], sizeof Text, format, args);
  va_end(args);
  if (Written < 0) return ERR_GENERATE(ERR__PARSE_ERROR);
  const uint32_t Head[] = { FT8XX_CMD(FT8XX_CMD_BUTTON), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, height), FT8XX_2PARAM_TO_UINT32(Handle, options) };
  return _FT8XX_SendWithText(pComp, &Head[0], FT8XX_COUNT_OF(Head), &Text[0], (size_t)Written);
}


//=============================================================================
// Draw a toggle switch
//=============================================================================
eERRORRESULT FT8XX_DrawToggle(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint8_t font, uint16_t options, uint16_t state, const char* labelOff, const char* labelOn)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (labelOff == NULL) || (labelOn == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t Handle; eERRORRESULT Error = _FT8XX_WidgetFont(pComp, font, &Handle);
  _FT8XX_RETURN_IF_ERROR;
  char Text[FT8XX_TEXT_BUFFER_SIZE_ALIGNED];                                                        // "off", the separator 0xFF, "on"
  const int Written = FT8XX_SNPRINTF(&Text[0], sizeof Text, "%s\xFF%s", labelOff, labelOn);
  if (Written < 0) return ERR_GENERATE(ERR__PARSE_ERROR);
  const uint32_t Head[] = { FT8XX_CMD(FT8XX_CMD_TOGGLE), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, Handle), FT8XX_2PARAM_TO_UINT32(options, state) };
  return _FT8XX_SendWithText(pComp, &Head[0], FT8XX_COUNT_OF(Head), &Text[0], (size_t)Written);
}


//=============================================================================
// Draw a row of keys
//=============================================================================
eERRORRESULT FT8XX_DrawKeys(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t font, uint16_t options, const char* keys)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (keys == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t Handle; eERRORRESULT Error = _FT8XX_WidgetFont(pComp, font, &Handle);
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t Head[] = { FT8XX_CMD(FT8XX_CMD_KEYS), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, height), FT8XX_2PARAM_TO_UINT32(Handle, options) };
  return _FT8XX_SendWithText(pComp, &Head[0], FT8XX_COUNT_OF(Head), keys, strlen(keys));
}


//=============================================================================
// Draw a gauge
//=============================================================================
eERRORRESULT FT8XX_DrawGauge(FT8XX *pComp, int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t major, uint16_t minor, uint16_t value, uint16_t range)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_GAUGE), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(radius, options), FT8XX_2PARAM_TO_UINT32(major, minor), FT8XX_2PARAM_TO_UINT32(value, range) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw an analog clock
//=============================================================================
eERRORRESULT FT8XX_DrawClock(FT8XX *pComp, int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t hours, uint16_t minutes, uint16_t seconds, uint16_t milliseconds)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_CLOCK), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(radius, options), FT8XX_2PARAM_TO_UINT32(hours, minutes), FT8XX_2PARAM_TO_UINT32(seconds, milliseconds) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a rotary dial
//=============================================================================
eERRORRESULT FT8XX_DrawDial(FT8XX *pComp, int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t value)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_DIAL), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(radius, options), FT8XX_PARAM_TO_UINT32(value) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a slider
//=============================================================================
eERRORRESULT FT8XX_DrawSlider(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint32_t range)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_SLIDER), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, height), FT8XX_2PARAM_TO_UINT32(options, value), FT8XX_PARAM_TO_UINT32(range) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a progress bar
//=============================================================================
eERRORRESULT FT8XX_DrawProgress(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint32_t range)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_PROGRESS), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, height), FT8XX_2PARAM_TO_UINT32(options, value), FT8XX_PARAM_TO_UINT32(range) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a scroll bar
//=============================================================================
eERRORRESULT FT8XX_DrawScrollbar(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint16_t size, uint16_t range)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_SCROLLBAR), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(width, height), FT8XX_2PARAM_TO_UINT32(options, value), FT8XX_2PARAM_TO_UINT32(size, range) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a number in decimal
//=============================================================================
eERRORRESULT FT8XX_DrawNumber(FT8XX *pComp, int16_t x, int16_t y, uint8_t font, uint16_t options, int32_t number)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  uint32_t Handle; eERRORRESULT Error = _FT8XX_WidgetFont(pComp, font, &Handle);
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_NUMBER), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(Handle, options), FT8XX_PARAM_TO_UINT32((uint32_t)number) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Draw a color gradient
//=============================================================================
eERRORRESULT FT8XX_DrawGradient(FT8XX *pComp, int16_t x0, int16_t y0, uint32_t rgb0, int16_t x1, int16_t y1, uint32_t rgb1)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_GRADIENT), FT8XX_2PARAM_TO_UINT32(x0, y0), FT8XX_PARAM_TO_UINT32(rgb0 & 0xFFFFFFu), FT8XX_2PARAM_TO_UINT32(x1, y1), FT8XX_PARAM_TO_UINT32(rgb1 & 0xFFFFFFu) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Start the spinner
//=============================================================================
eERRORRESULT FT8XX_DrawSpinner(FT8XX *pComp, int16_t x, int16_t y, uint16_t style, uint16_t scale)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_SPINNER), FT8XX_2PARAM_TO_UINT32(x, y), FT8XX_2PARAM_TO_UINT32(style, scale) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
//=============================================================================
// Set the current matrix to the identity
//=============================================================================
eERRORRESULT FT8XX_MatrixLoadIdentity(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_LOADIDENTITY) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Apply a scale to the current matrix
//=============================================================================
eERRORRESULT FT8XX_MatrixScale(FT8XX *pComp, int32_t scaleX, int32_t scaleY)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_SCALE), FT8XX_PARAM_TO_UINT32((uint32_t)scaleX), FT8XX_PARAM_TO_UINT32((uint32_t)scaleY) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Apply a rotation to the current matrix
//=============================================================================
eERRORRESULT FT8XX_MatrixRotate(FT8XX *pComp, int32_t angle)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_ROTATE), FT8XX_PARAM_TO_UINT32((uint32_t)angle) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Apply a translation to the current matrix
//=============================================================================
eERRORRESULT FT8XX_MatrixTranslate(FT8XX *pComp, int32_t translateX, int32_t translateY)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_TRANSLATE), FT8XX_PARAM_TO_UINT32((uint32_t)translateX), FT8XX_PARAM_TO_UINT32((uint32_t)translateY) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Write the current matrix to the display list as the bitmap transform
//=============================================================================
eERRORRESULT FT8XX_MatrixSet(FT8XX *pComp)
{
  const uint32_t Cmds[] = { FT8XX_CMD(FT8XX_CMD_SETMATRIX) };
  return FT8XX_CMD_SendCommands(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}

//=============================================================================
// Set the base of the numbers of the co-processor
//=============================================================================
eERRORRESULT FT8XX_SetBase(FT8XX *pComp, const uint8_t base)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No CMD_SETBASE on the FT80X
  if ((base < 2) || (base > 36)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SET_BASE(base) };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Set the bitmap handle of the widgets
//=============================================================================
eERRORRESULT FT8XX_SetScratch(FT8XX *pComp, const uint8_t handle)
{
#ifdef CHECK_NULL_PARAM
  if (pComp == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (FT8XX_IS_FT80X(pComp->InternalConfig)) return ERR_GENERATE(ERR__NOT_SUPPORTED);        // No CMD_SETSCRATCH on the FT80X
  if (handle > 31) return ERR_GENERATE(ERR__PARAMETER_ERROR);
  const uint32_t Cmds[] = { FT8XX_SET_SCRATCH(handle) };
  return _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
}


//=============================================================================
// Get the current matrix of the co-processor
//=============================================================================
eERRORRESULT FT8XX_GetMatrix(FT8XX *pComp, int32_t* const matrix)
{
#ifdef CHECK_NULL_PARAM
  if ((pComp == NULL) || (matrix == NULL)) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#endif
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  eERRORRESULT Error = FT8XX_CheckDMA(pComp);                                                // The end of a DMA transfer of commands moves the write pointer
  _FT8XX_RETURN_IF_ERROR;
  const uint32_t ResultOffset = pComp->Cache.WriteBufferPointer + 4;
  const uint32_t Cmds[] = { FT8XX_GET_MATRIX };
  Error = _FT8XX_CMD_SendCommandsNoCheck(pComp, &Cmds[0], FT8XX_COUNT_OF(Cmds));
  _FT8XX_RETURN_IF_ERROR;
  Error = FT8XX_CMD_WaitEndGPUprocess(pComp);
  _FT8XX_RETURN_IF_ERROR;
  for (uint32_t z = 0; z < 6; ++z)                                                           // The results can wrap at the end of the command buffer
  {
    uint32_t Value = 0;
    Error = FT8XX_ReadRegister(pComp, FT8XX_RAM_CMD_WORD(RamFT8XX_RAM_CMD_StartAddress + ((ResultOffset + (z * 4)) & FT8XX_RAM_CMD_Mask)), &Value);
    _FT8XX_RETURN_IF_ERROR;
    matrix[z] = (int32_t)Value;
  }
  return ERR_NONE;
}

//-----------------------------------------------------------------------------
#endif // #ifdef FT8XX_USE_WIDGETS
//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
