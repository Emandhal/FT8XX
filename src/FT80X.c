/*!*****************************************************************************
 * @file    FT80X.c
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.7.0
 * @date    29/11/2026
 * @brief   FT800/FT801 specific functions of the FT8XX driver (private, called by FT8XX.c)
 * @details Needs FT8XX_USE_FT80X. Memory map and registers of the FT80X, clock, GPIO on 8 bits, rotation, touch host mode of the FT801
 * Follow datasheet RT_000002 Rev 1.4 (June 2017)
 * Follow FT810 Series Programmer Guide Rev 1.2 (Oct 2018)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#define FT8XX_DRIVER_SOURCE // Gives the private macros of FT8XX.h
#include "FT8XX.h"
#include "FT80X.h"
//-----------------------------------------------------------------------------
#ifdef FT8XX_USE_FT80X // Empty translation unit when the FT80X support is not enabled
//-----------------------------------------------------------------------------
#ifdef USE_ERROR_CONTEXT
#  define UNIT_ERR_CONTEXT  ERRCONTEXT__FT8XX // Error context of this unit
#else
#  define ERR_GENERATE(error)   error
#  define ERR_ERROR_Get(error)  error
#endif
//-----------------------------------------------------------------------------
#ifdef USE_DYNAMIC_INTERFACE
#  define GET_I2C_INTERFACE  pComp->I2C
#else
#  define GET_I2C_INTERFACE  &pComp->I2C
#endif
//-----------------------------------------------------------------------------
#ifdef __cplusplus
#  include <cstdint>
extern "C" {
#endif
//-----------------------------------------------------------------------------



#if defined(FT8XX_USE_EXTERNAL_TOUCH) && defined(FT8XX_USE_FT80X)
/*! @brief Touch host mode binary blob for FT801
 * Encrypted J1 boot code provided by Bridgetek to enable external (host) touch mode on FT801, allowing the MCU to feed touch coordinates directly to the FT801.
 * @source  Bridgetek Application Note AN336 "FT8xx - Touch Subsystem" Section 4 "Touch Host Mode"
 * @warning Do NOT modify. Signed binary blob.
 */
static const uint32_t FT801_HOST_TOUCH_MODE[] =
{
  FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00102554), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000001), FT8XX_SWAP_IF_NEEDED(0xFFFFFF22), FT8XX_SWAP_IF_NEEDED(0x001CC000), FT8XX_SWAP_IF_NEEDED(0x523DDA78), FT8XX_SWAP_IF_NEEDED(0x41156B31), FT8XX_SWAP_IF_NEEDED(0xBECB9E10), FT8XX_SWAP_IF_NEEDED(0x9A78E297),
  FT8XX_SWAP_IF_NEEDED(0x22A084DB), FT8XX_SWAP_IF_NEEDED(0xC8BE77A7), FT8XX_SWAP_IF_NEEDED(0x2155E513), FT8XX_SWAP_IF_NEEDED(0x41F0A088), FT8XX_SWAP_IF_NEEDED(0x5887D410), FT8XX_SWAP_IF_NEEDED(0xF7729858), FT8XX_SWAP_IF_NEEDED(0xEF2EEF12), FT8XX_SWAP_IF_NEEDED(0x1274841E), FT8XX_SWAP_IF_NEEDED(0x380FCC52), FT8XX_SWAP_IF_NEEDED(0x62042ED8),
  FT8XX_SWAP_IF_NEEDED(0x23490420), FT8XX_SWAP_IF_NEEDED(0x2B5EC116), FT8XX_SWAP_IF_NEEDED(0x049581E1), FT8XX_SWAP_IF_NEEDED(0x85807F41), FT8XX_SWAP_IF_NEEDED(0xACA90A36), FT8XX_SWAP_IF_NEEDED(0x9517B39E), FT8XX_SWAP_IF_NEEDED(0x67667665), FT8XX_SWAP_IF_NEEDED(0x6FBE6676), FT8XX_SWAP_IF_NEEDED(0x3F41FB76), FT8XX_SWAP_IF_NEEDED(0x80F3AE20),
  FT8XX_SWAP_IF_NEEDED(0x8AEC465D), FT8XX_SWAP_IF_NEEDED(0x2D5BEEC8), FT8XX_SWAP_IF_NEEDED(0x65A593D2), FT8XX_SWAP_IF_NEEDED(0xF55C55C5), FT8XX_SWAP_IF_NEEDED(0x78BD646C), FT8XX_SWAP_IF_NEEDED(0x9B559FFB), FT8XX_SWAP_IF_NEEDED(0xCE52FD33), FT8XX_SWAP_IF_NEEDED(0xAD8DD6DE), FT8XX_SWAP_IF_NEEDED(0x469F3A8A), FT8XX_SWAP_IF_NEEDED(0x32A54B9D),
  FT8XX_SWAP_IF_NEEDED(0x6554AEB2), FT8XX_SWAP_IF_NEEDED(0xA0DE8B9D), FT8XX_SWAP_IF_NEEDED(0xC22F9D61), FT8XX_SWAP_IF_NEEDED(0x79542165), FT8XX_SWAP_IF_NEEDED(0x1EF65137), FT8XX_SWAP_IF_NEEDED(0x109B5339), FT8XX_SWAP_IF_NEEDED(0x6D21DC7D), FT8XX_SWAP_IF_NEEDED(0xD7DD265C), FT8XX_SWAP_IF_NEEDED(0x8A382869), FT8XX_SWAP_IF_NEEDED(0x64701CEB),
  FT8XX_SWAP_IF_NEEDED(0xC4B38D17), FT8XX_SWAP_IF_NEEDED(0x228F488F), FT8XX_SWAP_IF_NEEDED(0x8A3D42DB), FT8XX_SWAP_IF_NEEDED(0x0300F211), FT8XX_SWAP_IF_NEEDED(0x5FDF027A), FT8XX_SWAP_IF_NEEDED(0x55D59165), FT8XX_SWAP_IF_NEEDED(0xB5574BB3), FT8XX_SWAP_IF_NEEDED(0x18FE24B1), FT8XX_SWAP_IF_NEEDED(0x8E20C93D), FT8XX_SWAP_IF_NEEDED(0x245E6D2B),
  FT8XX_SWAP_IF_NEEDED(0xB560260B), FT8XX_SWAP_IF_NEEDED(0xB07499BA), FT8XX_SWAP_IF_NEEDED(0xCD845982), FT8XX_SWAP_IF_NEEDED(0x58CB571E), FT8XX_SWAP_IF_NEEDED(0xA1676527), FT8XX_SWAP_IF_NEEDED(0xE621B3AC), FT8XX_SWAP_IF_NEEDED(0x4B0D1578), FT8XX_SWAP_IF_NEEDED(0x0AD99ED1), FT8XX_SWAP_IF_NEEDED(0x9419F9E6), FT8XX_SWAP_IF_NEEDED(0x7F4B88B9),
  FT8XX_SWAP_IF_NEEDED(0x47FE1723), FT8XX_SWAP_IF_NEEDED(0x19C44B2E), FT8XX_SWAP_IF_NEEDED(0x3262B91A), FT8XX_SWAP_IF_NEEDED(0x4CDF7CA1), FT8XX_SWAP_IF_NEEDED(0x98BB0A61), FT8XX_SWAP_IF_NEEDED(0xF0936A4C), FT8XX_SWAP_IF_NEEDED(0x7222BA53), FT8XX_SWAP_IF_NEEDED(0x60AAE44D), FT8XX_SWAP_IF_NEEDED(0x876E903C), FT8XX_SWAP_IF_NEEDED(0xC824E548),
  FT8XX_SWAP_IF_NEEDED(0x5D9B3F32), FT8XX_SWAP_IF_NEEDED(0xDBE2D6C1), FT8XX_SWAP_IF_NEEDED(0x3A038378), FT8XX_SWAP_IF_NEEDED(0xAAF4D7A4), FT8XX_SWAP_IF_NEEDED(0x01E5D7B9), FT8XX_SWAP_IF_NEEDED(0x1A1B59B5), FT8XX_SWAP_IF_NEEDED(0xDE3EE31E), FT8XX_SWAP_IF_NEEDED(0x39EF9E27), FT8XX_SWAP_IF_NEEDED(0x320FA1DE), FT8XX_SWAP_IF_NEEDED(0xD154C13D),
  FT8XX_SWAP_IF_NEEDED(0x649F1748), FT8XX_SWAP_IF_NEEDED(0x63A91F52), FT8XX_SWAP_IF_NEEDED(0xB76BD19C), FT8XX_SWAP_IF_NEEDED(0xDD6D6028), FT8XX_SWAP_IF_NEEDED(0x9B4E4926), FT8XX_SWAP_IF_NEEDED(0x913DF955), FT8XX_SWAP_IF_NEEDED(0x69CB0D5B), FT8XX_SWAP_IF_NEEDED(0x75744B7C), FT8XX_SWAP_IF_NEEDED(0xDAC1658C), FT8XX_SWAP_IF_NEEDED(0xA2DA57C2),
  FT8XX_SWAP_IF_NEEDED(0x7B267E31), FT8XX_SWAP_IF_NEEDED(0x7A2FC238), FT8XX_SWAP_IF_NEEDED(0x621E7D27), FT8XX_SWAP_IF_NEEDED(0xD7D86786), FT8XX_SWAP_IF_NEEDED(0x4EF52DFB), FT8XX_SWAP_IF_NEEDED(0xEDE7EC49), FT8XX_SWAP_IF_NEEDED(0x489E23B4), FT8XX_SWAP_IF_NEEDED(0xF2ECF3C4), FT8XX_SWAP_IF_NEEDED(0x64CA9C63), FT8XX_SWAP_IF_NEEDED(0x3D4B98C6),
  FT8XX_SWAP_IF_NEEDED(0x4F9C13DF), FT8XX_SWAP_IF_NEEDED(0x1083A0F7), FT8XX_SWAP_IF_NEEDED(0x11F318DB), FT8XX_SWAP_IF_NEEDED(0x890FCA6E), FT8XX_SWAP_IF_NEEDED(0x91BBCFAC), FT8XX_SWAP_IF_NEEDED(0x6A36167E), FT8XX_SWAP_IF_NEEDED(0x9C2FECED), FT8XX_SWAP_IF_NEEDED(0xC96E9BA0), FT8XX_SWAP_IF_NEEDED(0x6D82161C), FT8XX_SWAP_IF_NEEDED(0xB795BEF1),
  FT8XX_SWAP_IF_NEEDED(0xFD940F99), FT8XX_SWAP_IF_NEEDED(0xB9D20782), FT8XX_SWAP_IF_NEEDED(0x0FE83F36), FT8XX_SWAP_IF_NEEDED(0x28B10703), FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00102554), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000000), FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x001024E0),
  FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000001), FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00102500), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x0000000F)
};
#define FT801_HOST_TOUCH_MODE_DATA_SIZE  (sizeof(FT801_HOST_TOUCH_MODE) / sizeof(FT801_HOST_TOUCH_MODE[0])) //!< Size of the FT801_HOST_TOUCH_MODE array
#endif // #if defined(FT8XX_USE_EXTERNAL_TOUCH) && defined(FT8XX_USE_FT80X)

//-----------------------------------------------------------------------------



//! Registers of the RAM_REG: offset in the FT81X layout (from 0x302000) and offset in the FT80X (from 0x102400). Sources: datasheets BRT_000002 and BRT_000039, programmer guides BRT_000031 and BRT_000030
static const struct { uint16_t Ft81x; uint16_t Ft80x; } FT80X_RegisterMap[] =
{
  { 0x000, 0x000 }, // REG_ID
  { 0x004, 0x004 }, // REG_FRAMES
  { 0x008, 0x008 }, // REG_CLOCK
  { 0x00C, 0x00C }, // REG_FREQUENCY
  { 0x010, 0x010 }, // REG_RENDERMODE
  { 0x014, 0x014 }, // REG_SNAPY
  { 0x018, 0x018 }, // REG_SNAPSHOT
  { 0x020, 0x01C }, // REG_CPURESET
  { 0x024, 0x020 }, // REG_TAP_CRC
  { 0x028, 0x024 }, // REG_TAP_MASK
  { 0x02C, 0x028 }, // REG_HCYCLE
  { 0x030, 0x02C }, // REG_HOFFSET
  { 0x034, 0x030 }, // REG_HSIZE
  { 0x038, 0x034 }, // REG_HSYNC0
  { 0x03C, 0x038 }, // REG_HSYNC1
  { 0x040, 0x03C }, // REG_VCYCLE
  { 0x044, 0x040 }, // REG_VOFFSET
  { 0x048, 0x044 }, // REG_VSIZE
  { 0x04C, 0x048 }, // REG_VSYNC0
  { 0x050, 0x04C }, // REG_VSYNC1
  { 0x054, 0x050 }, // REG_DLSWAP
  { 0x058, 0x054 }, // REG_ROTATE
  { 0x05C, 0x058 }, // REG_OUTBITS
  { 0x060, 0x05C }, // REG_DITHER
  { 0x064, 0x060 }, // REG_SWIZZLE
  { 0x068, 0x064 }, // REG_CSPREAD
  { 0x06C, 0x068 }, // REG_PCLK_POL
  { 0x070, 0x06C }, // REG_PCLK
  { 0x074, 0x070 }, // REG_TAG_X
  { 0x078, 0x074 }, // REG_TAG_Y
  { 0x07C, 0x078 }, // REG_TAG
  { 0x080, 0x07C }, // REG_VOL_PB
  { 0x084, 0x080 }, // REG_VOL_SOUND
  { 0x088, 0x084 }, // REG_SOUND
  { 0x08C, 0x088 }, // REG_PLAY
  { 0x090, 0x08C }, // REG_GPIO_DIR
  { 0x094, 0x090 }, // REG_GPIO
  { 0x0A8, 0x098 }, // REG_INT_FLAGS
  { 0x0AC, 0x09C }, // REG_INT_EN
  { 0x0B0, 0x0A0 }, // REG_INT_MASK
  { 0x0B4, 0x0A4 }, // REG_PLAYBACK_START
  { 0x0B8, 0x0A8 }, // REG_PLAYBACK_LENGTH
  { 0x0BC, 0x0AC }, // REG_PLAYBACK_READPTR
  { 0x0C0, 0x0B0 }, // REG_PLAYBACK_FREQ
  { 0x0C4, 0x0B4 }, // REG_PLAYBACK_FORMAT
  { 0x0C8, 0x0B8 }, // REG_PLAYBACK_LOOP
  { 0x0CC, 0x0BC }, // REG_PLAYBACK_PLAY
  { 0x0D0, 0x0C0 }, // REG_PWM_HZ
  { 0x0D4, 0x0C4 }, // REG_PWM_DUTY
  { 0x0D8, 0x0C8 }, // REG_MACRO_0
  { 0x0DC, 0x0CC }, // REG_MACRO_1
  { 0x0F8, 0x0E4 }, // REG_CMD_READ
  { 0x0FC, 0x0E8 }, // REG_CMD_WRITE
  { 0x100, 0x0EC }, // REG_CMD_DL
  { 0x104, 0x0F0 }, // REG_TOUCH_MODE/REG_CTOUCH_MODE
  { 0x108, 0x0F4 }, // REG_TOUCH_ADC_MODE/REG_CTOUCH_EXTENDED
  { 0x10C, 0x0F8 }, // REG_TOUCH_CHARGE
  { 0x110, 0x0FC }, // REG_TOUCH_SETTLE
  { 0x114, 0x100 }, // REG_TOUCH_OVERSAMPLE
  { 0x118, 0x104 }, // REG_TOUCH_RZTHRESH
  { 0x11C, 0x108 }, // REG_TOUCH_RAW_XY/REG_CTOUCH_TOUCH1_XY
  { 0x120, 0x10C }, // REG_TOUCH_RZ/REG_CTOUCH_TOUCH4_Y
  { 0x124, 0x110 }, // REG_TOUCH_SCREEN_XY/REG_CTOUCH_TOUCH0_XY
  { 0x128, 0x114 }, // REG_TOUCH_TAG_XY
  { 0x12C, 0x118 }, // REG_TOUCH_TAG
  { 0x150, 0x11C }, // REG_TOUCH_TRANSFORM/REG_TOUCH_TRANSFORM_A
  { 0x154, 0x120 }, // REG_TOUCH_TRANSFORM_B
  { 0x158, 0x124 }, // REG_TOUCH_TRANSFORM_C
  { 0x15C, 0x128 }, // REG_TOUCH_TRANSFORM_D
  { 0x160, 0x12C }, // REG_TOUCH_TRANSFORM_E
  { 0x164, 0x130 }, // REG_TOUCH_TRANSFORM_F
  { 0x16C, 0x138 }, // REG_CTOUCH_TOUCH4_X
  { 0x170, 0x138 }, // REG_EHOST_TOUCH_ACK
  { 0x180, 0x16C }, // REG_TRIM
  { 0x18C, 0x174 }, // REG_TOUCH_DIRECT_XY/REG_CTOUCH_TOUCH2_XY
  { 0x190, 0x178 }, // REG_TOUCH_DIRECT_Z1Z2/REG_CTOUCH_TOUCH3_XY
};

//-----------------------------------------------------------------------------



//=============================================================================
// [FT80X] Translate an address of the FT8XX memory map (FT81X layout) into the address of the FT80X
//=============================================================================
bool _FT80X_DeviceAddress(uint32_t* const address)
{
  const uint32_t A = *address;
  if (A < 0x100000ul) return true;                                                                                                                              // RAM_G, ROM_CHIPID and ROM_FONT are at the same address
  if ((A >= RamFT8XX_RAM_DL_StartAddress ) && (A <= RamFT8XX_RAM_DL_EndAddress )) { *address = 0x100000ul + (A - RamFT8XX_RAM_DL_StartAddress ); return true; } // RAM_DL
  if ((A >= RamFT8XX_RAM_CMD_StartAddress) && (A <= RamFT8XX_RAM_CMD_EndAddress)) { *address = 0x108000ul + (A - RamFT8XX_RAM_CMD_StartAddress); return true; } // RAM_CMD
  if (A == 0x309000ul) { *address = 0x109000ul; return true; }                                                                                                  // REG_TRACKER (the FT80X has only this one)
  if ((A >= RamFT8XX_RAM_REG_StartAddress) && (A <= RamFT8XX_RAM_REG_EndAddress))                                                                               // Registers
  {
    const uint32_t Off = A - RamFT8XX_RAM_REG_StartAddress;
    const uint32_t Base = Off & ~0x3ul;
    for (size_t z = 0; z < FT8XX_COUNT_OF(FT80X_RegisterMap); ++z)
      if (FT80X_RegisterMap[z].Ft81x == Base) { *address = 0x102400ul + FT80X_RegisterMap[z].Ft80x + (Off - Base); return true; }
  }
  return false;                                                                                                                                                 // This address does not exist on the FT80X
}


//=============================================================================
// [FT80X] Check the configuration: what the FT80X cannot do is refused
//=============================================================================
eERRORRESULT _FT80X_CheckConfig(FT8XX *pComp, const FT8XX_Config *pConf)
{
  // The FT80X has no QSPI/dual SPI, no pin drive command, no ROM power down, no RAM_G FIFO, no push-pull INT_N, only 48 or 36 MHz and 512x512 pixels
  if ((pConf->SPIbitWidth != FT8XX_1bitSPI_STANDARD) || (pConf->DummyByteReadCount != FT8XX_ONE_DUMMY_BYTE_ON_READ)) return ERR_GENERATE(ERR__NOT_SUPPORTED);
  if ((pConf->PinDriveStrength != 0) || (pConf->PinPowerDownState != 0) || (pConf->ROMsPowerState != 0) || (pConf->RAM_G_FIFOsize != 0)) return ERR_GENERATE(ERR__NOT_SUPPORTED);
  if (pConf->InterruptPinType != FT8XX_INT_N_OPEN_DRAIN) return ERR_GENERATE(ERR__NOT_SUPPORTED);
  if ((pConf->FclkClockFrequency != FT8XX_FCLK_DEFAULT) && (pConf->FclkClockFrequency != FT8XX_FCLK_48MHz) && (pConf->FclkClockFrequency != FT8XX_FCLK_36MHz)) return ERR_GENERATE(ERR__NOT_SUPPORTED);
  if ((pConf->DisplayConfig.Hsize > FT80X_RESOLUTION_WIDTH_MAX) || (pConf->DisplayConfig.Vsize > FT80X_RESOLUTION_HEIGHT_MAX)) return ERR_GENERATE(ERR__OUT_OF_RANGE);
  if ((FT8XX_IS_I2C(pComp) == false) && (pComp->InterfaceClockSpeed > FT8XX_SPICLOCK_MAX)) return ERR_GENERATE(ERR__SPI_FREQUENCY_ERROR); // The I2C clock is checked by the initialization of the interface
  return ERR_NONE;
}


//=============================================================================
// [FT80X] ACTIVE, then CLKEXT if the external oscillator is wanted (the internal one is the default, 48 MHz is the default clock)
//=============================================================================
eERRORRESULT _FT80X_StartClock(FT8XX *pComp, const FT8XX_Config *pConf)
{
  const eERRORRESULT Error = FT8XX_SetDeviceActive(pComp);                                                                  // Activate the FT8XX
  _FT8XX_RETURN_IF_ERROR;                                                                                                   // If there is an error while calling FT8XX_SendInternalCommand() then return the error
  if (pConf->OscSource == FT8XX_EXTERNAL_OSC) return FT8XX_SendInternalCommand(pComp, CmdFT8XX_CLKEXT, FT8XX_CLKEXT_PARAM); // FT80X: ACTIVE, then CLKEXT
  return ERR_NONE;
}


//=============================================================================
// [FT80X] Check the chip ID
//=============================================================================
eERRORRESULT _FT80X_IdentifyDevice(FT8XX *pComp, const uint32_t chipID)
{
  if ((chipID & FT80X_CHIP_ID_Mask32) != FT80X_CHIP_ID_Val32) return ERR_GENERATE(ERR__UNKNOWN_DEVICE); // FT800 (0x00010008) or FT801 (0x00010108)
  pComp->InternalConfig |= FT8XX_DEV_ID_SET(chipID >> 8);                                               // Set device ID in the internal config
  return ERR_NONE;
}


//=============================================================================
// [FT80X] Frequency of the system clock: 48 MHz by default or 36 MHz
//=============================================================================
uint32_t _FT80X_FclkFrequency(const FT8XX_Config *pConf)
{
  return FT8XX_OSCILLATOR_FREQUENCY * ((pConf->FclkClockFrequency == FT8XX_FCLK_36MHz) ? 3u : 4u);
}


//=============================================================================
// [FT80X] No pin drive strength command
//=============================================================================
eERRORRESULT _FT80X_ConfigurePinsStrength(FT8XX *pComp, const FT8XX_Config *pConf)
{
  (void)pComp; (void)pConf;
  return ERR_NONE;
}


//=============================================================================
// [FT80X] Configure the touch screen and the touch controller
//=============================================================================
eERRORRESULT _FT80X_ConfigureTouch(FT8XX *pComp, const FT8XX_Config *pConf)
{
  eERRORRESULT Error;
  switch (pConf->TouchConfig.TouchCtrl)
  {
    default:
    case FT8XX_TOUCH_DEFAULT:                                                                               // Default Touch Controller
#ifdef FT8XX_USE_FOCALTECH_TOUCH
    case FT8XX_TOUCH_FOCALTECH_FT6XX6:                                                                      // The FT801 works with the FT6xx6 without configuration code (AN336)
#endif
      Error = FT8XX_TOUCH_Configuration(pComp, &pConf->TouchConfig);                                        // Set touch configuration
      _FT8XX_RETURN_IF_ERROR;                                                                               // If there is an error while calling FT8XX_TOUCH_Configuration() then return the error
      break;
#ifdef FT8XX_USE_GOODIX_TOUCH
    case FT8XX_TOUCH_GOODIX:                                                                                // Goodix Touch Controller
      return ERR_GENERATE(ERR__NOT_SUPPORTED);                                                              // Not on the FT80X
#endif
#ifdef FT8XX_USE_EXTERNAL_TOUCH
    case FT8XX_TOUCH_EXTERNAL_TOUCH:                                                                        // External Touch Controller (Called Touch Host mode)
      if (FT8XX_DEV_IS_CAPACITIVE(pComp->InternalConfig) == false) return ERR_GENERATE(ERR__NOT_SUPPORTED); // The code of the host mode exists only for the FT801
      Error = FT8XX_CMD_SendCommands(pComp, &FT801_HOST_TOUCH_MODE[0], FT801_HOST_TOUCH_MODE_DATA_SIZE);    // Send binary-blob as requested in AN336
      _FT8XX_RETURN_IF_ERROR;                                                                               // If there is an error while calling FT8XX_CMD_SendCommands() then return the error
      Error = FT8XX_CMD_WaitEndGPUprocess(pComp);                                                           // Wait end of command completion
      _FT8XX_RETURN_IF_ERROR;                                                                               // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
      break;
#endif
  }
  return ERR_NONE;
}


//=============================================================================
// [FT80X] The switch to 36 MHz is effective only when REG_PCLK is not zero
//=============================================================================
eERRORRESULT _FT80X_AfterPCLK(FT8XX *pComp, const FT8XX_Config *pConf)
{
  if (pConf->FclkClockFrequency == FT8XX_FCLK_36MHz) return FT8XX_SendInternalCommand(pComp, CmdFT80X_CLK36M, 0);
  return ERR_NONE;
}


//=============================================================================
// [FT80X] No PD_ROMS command and no REG_SPI_WIDTH
//=============================================================================
eERRORRESULT _FT80X_ConfigureROMsAndSPI(FT8XX *pComp, const FT8XX_Config *pConf)
{
  (void)pComp; (void)pConf;
  return ERR_NONE;
}


//=============================================================================
// [FT80X] Write the GPIO direction or level of the FT80X (8-bit register: GPIO0, GPIO1, DISP in bit 7; the bits 2 to 6 are the drive strength and are kept)
//=============================================================================
eERRORRESULT _FT80X_WriteGPIO(FT8XX *pComp, const eFT8XX_Registers reg, const uint16_t image)
{
  uint32_t Current = 0;
  const eERRORRESULT Error = FT8XX_ReadRegister(pComp, reg, &Current);
  _FT8XX_RETURN_IF_ERROR;
  return FT8XX_WriteRegister(pComp, reg, (Current & 0x7Cu) | (uint32_t)(image & 0x03u) | (uint32_t)((image >> 8) & 0x80u)); // GPIO2 and GPIO3 do not exist on the FT80X
}


//=============================================================================
// [FT80X] Set the rotation: no CMD_SETROTATE, only REG_ROTATE (0 = normal, 1 = rotated by 180 degrees)
//=============================================================================
eERRORRESULT _FT80X_ScreenRotate(FT8XX *pComp, const eFT8XX_ScreenRotation rotation)
{
  if ((rotation != FT8XX_ROTATE_LANDSCAPE) && (rotation != FT8XX_ROTATE_INVERTED_LANDSCAPE)) return ERR_GENERATE(ERR__NOT_SUPPORTED);
  if (pComp->Cache.UpdateCount > 0) return ERR_GENERATE(ERR__NOT_AVAILABLE);
  return FT8XX_WriteRegister(pComp, RegFT8XX_REG_ROTATE, (uint32_t)rotation);
}

//-----------------------------------------------------------------------------




#ifdef FT8XX_I2C_DEFINED
/*! @name [FT80X] I2C host interface
 * One transaction = start, device address + write, address (3 bytes), data, stop. A read is the address (no stop) then a restart and the read of the data, without dummy byte
 * @{
 */

//=============================================================================
// [FT80X] Initialize the I2C interface
//=============================================================================
eERRORRESULT _FT80X_I2C_BusInit(FT8XX *pComp, const bool safeClock)
{
  I2C_Interface* pI2C = GET_I2C_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pI2C == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pI2C->fnI2C_Init == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  if (safeClock == false) return ERR_NONE;                                                                                                                                             // The I2C is initialized only once (no safe clock before the system clock is enabled)
  if ((pComp->I2Caddress < FT8XX_I2C_ADDRESS_MIN) || (pComp->I2Caddress > FT8XX_I2C_ADDRESS_MAX) || ((pComp->I2Caddress & 0x01u) != 0)) return ERR_GENERATE(ERR__I2C_INVALID_ADDRESS); // The address is the 8-bit form (0x40 to 0x4E)
  if (pComp->InterfaceClockSpeed > FT8XX_I2CCLOCK_MAX) return ERR_GENERATE(ERR__I2C_FREQUENCY_ERROR);
  return ERR_GENERATE(pI2C->fnI2C_Init(pI2C, pComp->InterfaceClockSpeed));
}


//=============================================================================
// [FT80X] Write bytes through the I2C interface
//=============================================================================
eERRORRESULT _FT80X_I2C_BusWrite(FT8XX *pComp, const uint8_t* data, const size_t size, const bool first, const bool stop)
{
  I2C_Interface* pI2C = GET_I2C_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pI2C == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pI2C->fnI2C_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  if ((size == 0) && stop)
  {
    I2CInterface_Packet StopDesc = I2C_INTERFACE8_STOP_TRANSFER_DESC;                    // Only the stop condition
    return pI2C->fnI2C_Transfer(pI2C, &StopDesc);
  }
  I2CInterface_Packet PacketDesc = I2C_INTERFACE8_TX_DATA_DESC(pComp->I2Caddress, first, data, size, stop, I2C_SIMPLE_TRANSFER);
  return pI2C->fnI2C_Transfer(pI2C, &PacketDesc);
}


//=============================================================================
// [FT80X] Read bytes through the I2C interface
//=============================================================================
eERRORRESULT _FT80X_I2C_BusRead(FT8XX *pComp, uint8_t* buffer, const size_t dummyCount, const size_t dataSize)
{
  I2C_Interface* pI2C = GET_I2C_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pI2C == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pI2C->fnI2C_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  I2CInterface_Packet AddrDesc = I2C_INTERFACE8_TX_DATA_DESC(pComp->I2Caddress, true, &buffer[0], 3, false, I2C_WRITE_THEN_READ_FIRST_PART);                     // Address without stop
  const eERRORRESULT Error = pI2C->fnI2C_Transfer(pI2C, &AddrDesc);
  if (Error != ERR_NONE) return Error;
  I2CInterface_Packet DataDesc = I2C_INTERFACE8_RX_DATA_DESC(pComp->I2Caddress, true, &buffer[3 + dummyCount], dataSize, true, I2C_WRITE_THEN_READ_SECOND_PART); // Restart, read and stop
  return pI2C->fnI2C_Transfer(pI2C, &DataDesc);
}


//=============================================================================
// [FT80X] Write the data of an open transaction through the I2C interface with a non-blocking transfer
//=============================================================================
eERRORRESULT _FT80X_I2C_BusWriteDMA(FT8XX *pComp, const uint8_t* data, const size_t size, const bool stop, uint16_t* const transactionNumber)
{
  I2C_Interface* pI2C = GET_I2C_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pI2C == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pI2C->fnI2C_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  I2CInterface_Packet PacketDesc = I2C_INTERFACE8_TX_DATA_DMA_DESC(pComp->I2Caddress, false, data, true, size, stop, I2C_SIMPLE_TRANSFER);
  const eERRORRESULT Error = pI2C->fnI2C_Transfer(pI2C, &PacketDesc);
  *transactionNumber = I2C_TRANSACTION_NUMBER_GET(PacketDesc.Config.Value);
  return Error;
}


//=============================================================================
// [FT80X] Read bytes through the I2C interface with a non-blocking transfer of the data
//=============================================================================
eERRORRESULT _FT80X_I2C_BusReadDMA(FT8XX *pComp, uint8_t* address, uint8_t* data, const size_t size, uint16_t* const transactionNumber)
{
  I2C_Interface* pI2C = GET_I2C_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pI2C == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pI2C->fnI2C_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  I2CInterface_Packet AddrDesc = I2C_INTERFACE8_TX_DATA_DESC(pComp->I2Caddress, true, address, 3, false, I2C_WRITE_THEN_READ_FIRST_PART);            // Address without stop
  eERRORRESULT Error = pI2C->fnI2C_Transfer(pI2C, &AddrDesc);
  if (Error != ERR_NONE) return Error;
  I2CInterface_Packet DataDesc = I2C_INTERFACE8_RX_DATA_DMA_DESC(pComp->I2Caddress, true, data, true, size, true, I2C_WRITE_THEN_READ_SECOND_PART); // Restart, read and stop
  Error = pI2C->fnI2C_Transfer(pI2C, &DataDesc);
  *transactionNumber = I2C_TRANSACTION_NUMBER_GET(DataDesc.Config.Value);
  return Error;
}


//=============================================================================
// [FT80X] Check the DMA transfer in progress through the I2C interface
//=============================================================================
eERRORRESULT _FT80X_I2C_CheckDMA(FT8XX *pComp, const uint16_t transactionNumber)
{
  I2C_Interface* pI2C = GET_I2C_INTERFACE;
# if defined(CHECK_NULL_PARAM)
#   if defined(USE_DYNAMIC_INTERFACE)
  if (pI2C == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
#   endif
  if (pI2C->fnI2C_Transfer == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);
# endif
  I2CInterface_Packet PacketDesc = I2C_INTERFACE8_CHECK_DMA_DESC(pComp->I2Caddress, transactionNumber);
  const eERRORRESULT Error = pI2C->fnI2C_Transfer(pI2C, &PacketDesc);                    // Get the status of the current transfer
  if ((ERR_ERROR_Get(Error) != ERR__I2C_BUSY) && (ERR_ERROR_Get(Error) != ERR__I2C_OTHER_BUSY)) pComp->InternalConfig &= FT8XX_NO_DMA_TRANSFER_IN_PROGRESS_SET;
  return Error;
}

/*! @} */
#endif // #ifdef FT8XX_I2C_DEFINED

//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
#endif // #ifdef FT8XX_USE_FT80X
