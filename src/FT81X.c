/*!*****************************************************************************
 * @file    FT81X.c
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.6.0
 * @date    29/11/2026
 * @brief   FT810-FT813 specific functions of the FT8XX driver (private, called by FT8XX.c)
 * @details Clock (CLKSEL), pin drive strength, ROMs power down, SPI width, capacitive touch controllers (Goodix, Focaltech FT6xx6, touch host mode). Not needed with FT8XX_ONLY_FT80X
 * Follow datasheet RT_000002 Rev 1.4 (June 2017)
 * Follow FT810 Series Programmer Guide Rev 1.2 (Oct 2018)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#define FT8XX_DRIVER_SOURCE // Gives the private macros of FT8XX.h
#include "FT8XX.h"
#if !defined(FT8XX_ONLY_FT80X) // Empty translation unit when only the FT800 and FT801 are supported
#include "FT81X.h"
//-----------------------------------------------------------------------------
#ifdef USE_ERROR_CONTEXT
#  define UNIT_ERR_CONTEXT  ERRCONTEXT__FT8XX // Error context of this unit
#else
#  define ERR_GENERATE(error)   error
#  define ERR_ERROR_Get(error)  error
#endif
//-----------------------------------------------------------------------------
#ifdef USE_DYNAMIC_INTERFACE
#  define GET_GOODIX_INTERFACE  pConf->TouchConfig.Capacitive.GOODIX
#else
#  define GET_GOODIX_INTERFACE  ((GPIO_Interface*)&pConf->TouchConfig.Capacitive.GOODIX) // The GPIO functions take a non-const descriptor
#endif
//-----------------------------------------------------------------------------
#ifdef __cplusplus
#  include <cstdint>
extern "C" {
#endif
//-----------------------------------------------------------------------------



#if defined(FT8XX_USE_FOCALTECH_TOUCH) || defined(FT8XX_USE_GOODIX_TOUCH)
/*! @brief Touch configuration binary blob for Goodix and Focaltech FT6xx6 on FT811/FT813
 * This is an encrypted J1 boot code provided by Bridgetek (formerly FTDI) and required to enable Goodix and Focaltech FT6xx6 capacitive touch controllers on FT811/FT813.
 * It patches the co-processor firmware to support these external touch controllers.
 * @source  Bridgetek Application Note AN336 "FT8xx - Touch Subsystem" Section 3.2 "Capacitive Touch - Goodix and FT6xx6"
 * @warning Do NOT modify this data. It is a signed binary blob; any alteration will cause the co-processor to reject it and the touch subsystem will not initialize.
 * @note    This blob writes to RAM address 0x0030B000 and configures REG_CPURESET (0x302020). It must be sent via the command buffer before any touch configuration.
 */
static const uint32_t FT811_FT813_FT6XX6_GOODIX_DATA[] =
{
  FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00302020), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000002), FT8XX_SWAP_IF_NEEDED(0xFFFFFF22), FT8XX_SWAP_IF_NEEDED(0x0030B000), FT8XX_SWAP_IF_NEEDED(0x54EDDA78), FT8XX_SWAP_IF_NEEDED(0x45546FDD), FT8XX_SWAP_IF_NEEDED(0xB3333F14), FT8XX_SWAP_IF_NEEDED(0x6594A05D),
  FT8XX_SWAP_IF_NEEDED(0x2C054C6F), FT8XX_SWAP_IF_NEEDED(0xA16F7B8D), FT8XX_SWAP_IF_NEEDED(0x109ADB0B), FT8XX_SWAP_IF_NEEDED(0xE5111009), FT8XX_SWAP_IF_NEEDED(0x0B1A4B9C), FT8XX_SWAP_IF_NEEDED(0x03E3150D), FT8XX_SWAP_IF_NEEDED(0xB3B8FC10), FT8XX_SWAP_IF_NEEDED(0x2D8FDB2D), FT8XX_SWAP_IF_NEEDED(0x48907D29), FT8XX_SWAP_IF_NEEDED(0x47966443),
  FT8XX_SWAP_IF_NEEDED(0x241271BD), FT8XX_SWAP_IF_NEEDED(0xA564A511), FT8XX_SWAP_IF_NEEDED(0x112010C6), FT8XX_SWAP_IF_NEEDED(0x80F0C495), FT8XX_SWAP_IF_NEEDED(0x26A410A1), FT8XX_SWAP_IF_NEEDED(0xD100F036), FT8XX_SWAP_IF_NEEDED(0x260F8248), FT8XX_SWAP_IF_NEEDED(0x5242307D), FT8XX_SWAP_IF_NEEDED(0x1F134C1E), FT8XX_SWAP_IF_NEEDED(0x8B2E67AC),
  FT8XX_SWAP_IF_NEEDED(0xE304FF18), FT8XX_SWAP_IF_NEEDED(0x339CCC9D), FT8XX_SWAP_IF_NEEDED(0xE7CE6673), FT8XX_SWAP_IF_NEEDED(0xAA05DCEF), FT8XX_SWAP_IF_NEEDED(0x4B89815E), FT8XX_SWAP_IF_NEEDED(0x5E62D8C2), FT8XX_SWAP_IF_NEEDED(0x79737567), FT8XX_SWAP_IF_NEEDED(0x7DB1834C), FT8XX_SWAP_IF_NEEDED(0x7B527D59), FT8XX_SWAP_IF_NEEDED(0x8E3AF33C),
  FT8XX_SWAP_IF_NEEDED(0xF3B9CCF2), FT8XX_SWAP_IF_NEEDED(0xE39C76BC), FT8XX_SWAP_IF_NEEDED(0xEEEECB9B), FT8XX_SWAP_IF_NEEDED(0xE5CDFBC3), FT8XX_SWAP_IF_NEEDED(0xA91C5C47), FT8XX_SWAP_IF_NEEDED(0x8F54B8BE), FT8XX_SWAP_IF_NEEDED(0xF4358971), FT8XX_SWAP_IF_NEEDED(0x57EDB567), FT8XX_SWAP_IF_NEEDED(0xE98971FD), FT8XX_SWAP_IF_NEEDED(0xA5C60C30),
  FT8XX_SWAP_IF_NEEDED(0x198B68B5), FT8XX_SWAP_IF_NEEDED(0x729BFD54), FT8XX_SWAP_IF_NEEDED(0x3600BF4A), FT8XX_SWAP_IF_NEEDED(0x3E0CA38A), FT8XX_SWAP_IF_NEEDED(0x1781CF83), FT8XX_SWAP_IF_NEEDED(0x1F5B22D9), FT8XX_SWAP_IF_NEEDED(0xA3F64180), FT8XX_SWAP_IF_NEEDED(0x9308D5AF), FT8XX_SWAP_IF_NEEDED(0xCB236BD5), FT8XX_SWAP_IF_NEEDED(0x6F036C5E),
  FT8XX_SWAP_IF_NEEDED(0x1853AB28), FT8XX_SWAP_IF_NEEDED(0xDEB1A50F), FT8XX_SWAP_IF_NEEDED(0xBC176174), FT8XX_SWAP_IF_NEEDED(0x2A96CE8C), FT8XX_SWAP_IF_NEEDED(0x4E57B566), FT8XX_SWAP_IF_NEEDED(0x86AAB656), FT8XX_SWAP_IF_NEEDED(0x1A79F1D7), FT8XX_SWAP_IF_NEEDED(0x4C02FCF3), FT8XX_SWAP_IF_NEEDED(0xDE8BD973), FT8XX_SWAP_IF_NEEDED(0x8488ADCE),
  FT8XX_SWAP_IF_NEEDED(0xB9233D51), FT8XX_SWAP_IF_NEEDED(0x2E177127), FT8XX_SWAP_IF_NEEDED(0x36B24CC7), FT8XX_SWAP_IF_NEEDED(0x00E0B797), FT8XX_SWAP_IF_NEEDED(0x951CBD28), FT8XX_SWAP_IF_NEEDED(0x4F833AB6), FT8XX_SWAP_IF_NEEDED(0x224C1E98), FT8XX_SWAP_IF_NEEDED(0xD8A2EA62), FT8XX_SWAP_IF_NEEDED(0x27668D85), FT8XX_SWAP_IF_NEEDED(0x65C028AA),
  FT8XX_SWAP_IF_NEEDED(0xBF92C935), FT8XX_SWAP_IF_NEEDED(0xB12C4D25), FT8XX_SWAP_IF_NEEDED(0x05D34AD1), FT8XX_SWAP_IF_NEEDED(0x0605BBCE), FT8XX_SWAP_IF_NEEDED(0x60352FD8), FT8XX_SWAP_IF_NEEDED(0x6732167B), FT8XX_SWAP_IF_NEEDED(0x1154C0FB), FT8XX_SWAP_IF_NEEDED(0x38B9E34A), FT8XX_SWAP_IF_NEEDED(0xA15B336A), FT8XX_SWAP_IF_NEEDED(0x30A3B660),
  FT8XX_SWAP_IF_NEEDED(0x418B8DAB), FT8XX_SWAP_IF_NEEDED(0x0B424298), FT8XX_SWAP_IF_NEEDED(0x4B9E2B66), FT8XX_SWAP_IF_NEEDED(0xB8935024), FT8XX_SWAP_IF_NEEDED(0x11708B93), FT8XX_SWAP_IF_NEEDED(0x6F67D8EB), FT8XX_SWAP_IF_NEEDED(0x0A5CF5EF), FT8XX_SWAP_IF_NEEDED(0x2C28C2AF), FT8XX_SWAP_IF_NEEDED(0x3B057D3A), FT8XX_SWAP_IF_NEEDED(0xF5673270),
  FT8XX_SWAP_IF_NEEDED(0x05C04E04), FT8XX_SWAP_IF_NEEDED(0x3C33C29C), FT8XX_SWAP_IF_NEEDED(0x6E4B86BF), FT8XX_SWAP_IF_NEEDED(0xC02EEDAD), FT8XX_SWAP_IF_NEEDED(0x73C09C79), FT8XX_SWAP_IF_NEEDED(0x4378DAB8), FT8XX_SWAP_IF_NEEDED(0x0B2E733F), FT8XX_SWAP_IF_NEEDED(0xE8610A66), FT8XX_SWAP_IF_NEEDED(0xB672EB32), FT8XX_SWAP_IF_NEEDED(0x29B27694),
  FT8XX_SWAP_IF_NEEDED(0x4D870CBC), FT8XX_SWAP_IF_NEEDED(0x600C7CCA), FT8XX_SWAP_IF_NEEDED(0xEAA123EE), FT8XX_SWAP_IF_NEEDED(0xF91781BD), FT8XX_SWAP_IF_NEEDED(0x19E68BD4), FT8XX_SWAP_IF_NEEDED(0x34CD3035), FT8XX_SWAP_IF_NEEDED(0x3575A35D), FT8XX_SWAP_IF_NEEDED(0x5551AA9A), FT8XX_SWAP_IF_NEEDED(0x4546B2A3), FT8XX_SWAP_IF_NEEDED(0x0EF1A742),
  FT8XX_SWAP_IF_NEEDED(0xE201F12E), FT8XX_SWAP_IF_NEEDED(0xC5B39888), FT8XX_SWAP_IF_NEEDED(0xFE94B83B), FT8XX_SWAP_IF_NEEDED(0x0F308431), FT8XX_SWAP_IF_NEEDED(0x4CC089B0), FT8XX_SWAP_IF_NEEDED(0x6869C483), FT8XX_SWAP_IF_NEEDED(0xA05156A2), FT8XX_SWAP_IF_NEEDED(0xAD1AFFA5), FT8XX_SWAP_IF_NEEDED(0x915689A2), FT8XX_SWAP_IF_NEEDED(0x37C0B7D2),
  FT8XX_SWAP_IF_NEEDED(0x3CD3C2AF), FT8XX_SWAP_IF_NEEDED(0xB8E6785B), FT8XX_SWAP_IF_NEEDED(0x83291BAE), FT8XX_SWAP_IF_NEEDED(0x1DE0289B), FT8XX_SWAP_IF_NEEDED(0x10E8B357), FT8XX_SWAP_IF_NEEDED(0xA5073737), FT8XX_SWAP_IF_NEEDED(0xA5175193), FT8XX_SWAP_IF_NEEDED(0xE0366531), FT8XX_SWAP_IF_NEEDED(0x6C51B44B), FT8XX_SWAP_IF_NEEDED(0x45E21D12),
  FT8XX_SWAP_IF_NEEDED(0xE0AF6EE1), FT8XX_SWAP_IF_NEEDED(0x2F19D42A), FT8XX_SWAP_IF_NEEDED(0xEA6EC182), FT8XX_SWAP_IF_NEEDED(0x38FCD7C0), FT8XX_SWAP_IF_NEEDED(0x2E18A24A), FT8XX_SWAP_IF_NEEDED(0x6A36AEFB), FT8XX_SWAP_IF_NEEDED(0x090EF544), FT8XX_SWAP_IF_NEEDED(0x7816A09B), FT8XX_SWAP_IF_NEEDED(0x1DF068CF), FT8XX_SWAP_IF_NEEDED(0x1C8CB25A),
  FT8XX_SWAP_IF_NEEDED(0xA62FDC18), FT8XX_SWAP_IF_NEEDED(0xD0FB3D70), FT8XX_SWAP_IF_NEEDED(0xEF386FC0), FT8XX_SWAP_IF_NEEDED(0xFBFF5DEE), FT8XX_SWAP_IF_NEEDED(0xC120633E), FT8XX_SWAP_IF_NEEDED(0xEBBE3D4B), FT8XX_SWAP_IF_NEEDED(0xDA6EE57B), FT8XX_SWAP_IF_NEEDED(0xE14F55C2), FT8XX_SWAP_IF_NEEDED(0xEE14623B), FT8XX_SWAP_IF_NEEDED(0x0BDCEBE3),
  FT8XX_SWAP_IF_NEEDED(0xB41995DD), FT8XX_SWAP_IF_NEEDED(0x6F9FC274), FT8XX_SWAP_IF_NEEDED(0xD518C060), FT8XX_SWAP_IF_NEEDED(0x9CB38B3B), FT8XX_SWAP_IF_NEEDED(0x13E645D7), FT8XX_SWAP_IF_NEEDED(0x75872318), FT8XX_SWAP_IF_NEEDED(0xA2CEABCE), FT8XX_SWAP_IF_NEEDED(0x3DEA8143), FT8XX_SWAP_IF_NEEDED(0x67680BEB), FT8XX_SWAP_IF_NEEDED(0xA7DF4054),
  FT8XX_SWAP_IF_NEEDED(0x65A328FE), FT8XX_SWAP_IF_NEEDED(0x962B545C), FT8XX_SWAP_IF_NEEDED(0xCDDBF92E), FT8XX_SWAP_IF_NEEDED(0x5B0B7407), FT8XX_SWAP_IF_NEEDED(0x4B393D68), FT8XX_SWAP_IF_NEEDED(0x193008DF), FT8XX_SWAP_IF_NEEDED(0xDEFC771C), FT8XX_SWAP_IF_NEEDED(0xF9563171), FT8XX_SWAP_IF_NEEDED(0x9CD3B44A), FT8XX_SWAP_IF_NEEDED(0xA8D73DB5),
  FT8XX_SWAP_IF_NEEDED(0xC7FB079D), FT8XX_SWAP_IF_NEEDED(0x5BFAF296), FT8XX_SWAP_IF_NEEDED(0x795E843A), FT8XX_SWAP_IF_NEEDED(0x8B973507), FT8XX_SWAP_IF_NEEDED(0x99A50662), FT8XX_SWAP_IF_NEEDED(0x6E20D645), FT8XX_SWAP_IF_NEEDED(0x1F6564D3), FT8XX_SWAP_IF_NEEDED(0x62512D59), FT8XX_SWAP_IF_NEEDED(0xC5CDCD17), FT8XX_SWAP_IF_NEEDED(0xC6BA6DD1),
  FT8XX_SWAP_IF_NEEDED(0xF9BF8D23), FT8XX_SWAP_IF_NEEDED(0xDF843C19), FT8XX_SWAP_IF_NEEDED(0x1462FB99), FT8XX_SWAP_IF_NEEDED(0x148B92EF), FT8XX_SWAP_IF_NEEDED(0xFA29FAD9), FT8XX_SWAP_IF_NEEDED(0x5AB13A89), FT8XX_SWAP_IF_NEEDED(0x6C334F39), FT8XX_SWAP_IF_NEEDED(0xC2FD14E9), FT8XX_SWAP_IF_NEEDED(0xCDDE31BB), FT8XX_SWAP_IF_NEEDED(0x30608D72),
  FT8XX_SWAP_IF_NEEDED(0x366BDBAF), FT8XX_SWAP_IF_NEEDED(0x9A168A6F), FT8XX_SWAP_IF_NEEDED(0x3A4F6C67), FT8XX_SWAP_IF_NEEDED(0x4FB2B3FC), FT8XX_SWAP_IF_NEEDED(0x9902C3A4), FT8XX_SWAP_IF_NEEDED(0xC7AA2724), FT8XX_SWAP_IF_NEEDED(0x55C5A7C9), FT8XX_SWAP_IF_NEEDED(0xB13B086A), FT8XX_SWAP_IF_NEEDED(0x02382E51), FT8XX_SWAP_IF_NEEDED(0x11724BE6),
  FT8XX_SWAP_IF_NEEDED(0x41BC7037), FT8XX_SWAP_IF_NEEDED(0x724D89D0), FT8XX_SWAP_IF_NEEDED(0x3A37730A), FT8XX_SWAP_IF_NEEDED(0x7AADC5D0), FT8XX_SWAP_IF_NEEDED(0x6E8C0657), FT8XX_SWAP_IF_NEEDED(0xA37CD02A), FT8XX_SWAP_IF_NEEDED(0x68F16C46), FT8XX_SWAP_IF_NEEDED(0xD662F512), FT8XX_SWAP_IF_NEEDED(0x2A3586BB), FT8XX_SWAP_IF_NEEDED(0x85B616DD),
  FT8XX_SWAP_IF_NEEDED(0xB19474D3), FT8XX_SWAP_IF_NEEDED(0x55C0D1C2), FT8XX_SWAP_IF_NEEDED(0x373AC75A), FT8XX_SWAP_IF_NEEDED(0x13E502CB), FT8XX_SWAP_IF_NEEDED(0xE4A1BB89), FT8XX_SWAP_IF_NEEDED(0x91CB709A), FT8XX_SWAP_IF_NEEDED(0xDCBCF47D), FT8XX_SWAP_IF_NEEDED(0xC929E476), FT8XX_SWAP_IF_NEEDED(0x90C329B5), FT8XX_SWAP_IF_NEEDED(0x5033B7D7),
  FT8XX_SWAP_IF_NEEDED(0x10D915FA), FT8XX_SWAP_IF_NEEDED(0x6DEBC8D9), FT8XX_SWAP_IF_NEEDED(0xDA7ABCE3), FT8XX_SWAP_IF_NEEDED(0xE0AA3C8E), FT8XX_SWAP_IF_NEEDED(0x82B8F070), FT8XX_SWAP_IF_NEEDED(0x0571E0E5), FT8XX_SWAP_IF_NEEDED(0x50A394DF), FT8XX_SWAP_IF_NEEDED(0xBB82B7A5), FT8XX_SWAP_IF_NEEDED(0xEE407484), FT8XX_SWAP_IF_NEEDED(0x73DC55A1),
  FT8XX_SWAP_IF_NEEDED(0xE362CD8B), FT8XX_SWAP_IF_NEEDED(0x7D661DF4), FT8XX_SWAP_IF_NEEDED(0x7BF32507), FT8XX_SWAP_IF_NEEDED(0x5C1A0BDF), FT8XX_SWAP_IF_NEEDED(0x3D74F33F), FT8XX_SWAP_IF_NEEDED(0xF47B8ABF), FT8XX_SWAP_IF_NEEDED(0x4ABA54A0), FT8XX_SWAP_IF_NEEDED(0xF7AE051F), FT8XX_SWAP_IF_NEEDED(0xF8C78777), FT8XX_SWAP_IF_NEEDED(0x61F287FD),
  FT8XX_SWAP_IF_NEEDED(0x90BE9166), FT8XX_SWAP_IF_NEEDED(0xDDEE550E), FT8XX_SWAP_IF_NEEDED(0x309EC1E7), FT8XX_SWAP_IF_NEEDED(0xF87819CD), FT8XX_SWAP_IF_NEEDED(0x9E1DDC0F), FT8XX_SWAP_IF_NEEDED(0x1EB94609), FT8XX_SWAP_IF_NEEDED(0xFE21E567), FT8XX_SWAP_IF_NEEDED(0xACA0ED17), FT8XX_SWAP_IF_NEEDED(0xDE5AC13E), FT8XX_SWAP_IF_NEEDED(0xC80EE8E0),
  FT8XX_SWAP_IF_NEEDED(0x8E685A38), FT8XX_SWAP_IF_NEEDED(0x066E78E3), FT8XX_SWAP_IF_NEEDED(0x41CBD315), FT8XX_SWAP_IF_NEEDED(0xDC976396), FT8XX_SWAP_IF_NEEDED(0x32A457F7), FT8XX_SWAP_IF_NEEDED(0xEAEF319F), FT8XX_SWAP_IF_NEEDED(0x6D008E3A), FT8XX_SWAP_IF_NEEDED(0x4F127B6C), FT8XX_SWAP_IF_NEEDED(0xF86424E3), FT8XX_SWAP_IF_NEEDED(0x7F60CDDE),
  FT8XX_SWAP_IF_NEEDED(0xE4AB1A78), FT8XX_SWAP_IF_NEEDED(0x11243F45), FT8XX_SWAP_IF_NEEDED(0x7411C8FC), FT8XX_SWAP_IF_NEEDED(0x58E3BBF2), FT8XX_SWAP_IF_NEEDED(0x4B02F78F), FT8XX_SWAP_IF_NEEDED(0x3B8206BF), FT8XX_SWAP_IF_NEEDED(0xF0370BBC), FT8XX_SWAP_IF_NEEDED(0x987AF31F), FT8XX_SWAP_IF_NEEDED(0x9ACFB7E2), FT8XX_SWAP_IF_NEEDED(0xDB27BC49),
  FT8XX_SWAP_IF_NEEDED(0x57DE692B), FT8XX_SWAP_IF_NEEDED(0x8C8D8F29), FT8XX_SWAP_IF_NEEDED(0xB87049AF), FT8XX_SWAP_IF_NEEDED(0x10B83DFC), FT8XX_SWAP_IF_NEEDED(0xA823FA5A), FT8XX_SWAP_IF_NEEDED(0x39B07752), FT8XX_SWAP_IF_NEEDED(0x96C85E74), FT8XX_SWAP_IF_NEEDED(0x2CB3BE16), FT8XX_SWAP_IF_NEEDED(0x54EB0C68), FT8XX_SWAP_IF_NEEDED(0x59FC6695),
  FT8XX_SWAP_IF_NEEDED(0xE463C19A), FT8XX_SWAP_IF_NEEDED(0xF87DF26A), FT8XX_SWAP_IF_NEEDED(0xDFFFC240), FT8XX_SWAP_IF_NEEDED(0x0B53F27F), FT8XX_SWAP_IF_NEEDED(0xD64602FF), FT8XX_SWAP_IF_NEEDED(0x000080E2), FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00302114), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x0000000F),
  FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00302020), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000000)
};
#define FT811_FT813_FT6XX6_GOODIX_DATA_SIZE  (sizeof(FT811_FT813_FT6XX6_GOODIX_DATA) / sizeof(FT811_FT813_FT6XX6_GOODIX_DATA[0])) //!< Size of the FT811_FT813_FT6XX6_GOODIX_DATA array
#endif // #if defined(FT8XX_USE_FOCALTECH_TOUCH) || defined(FT8XX_USE_GOODIX_TOUCH)

#ifdef FT8XX_USE_EXTERNAL_TOUCH
/*! @brief Touch host mode binary blob for FT811/FT813
 * Encrypted J1 boot code provided by Bridgetek to enable external (host) touch mode on FT811/FT813, allowing the MCU to feed touch coordinates directly to the EVE chip.
 * @source  Bridgetek Application Note AN336 "FT8xx - Touch Subsystem" Section 4 "Touch Host Mode"
 * @warning Do NOT modify. Signed binary blob.
 * @note    This blob configures REG_CTOUCH_EXTENDED (0x302108) to mode 0x0F (host mode) and resets REG_CPURESET (0x302020) to 0x00 (all engines working).
 */
static const uint32_t FT811_FT813_HOST_TOUCH_MODE[] =
{
  FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00302020), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000002), FT8XX_SWAP_IF_NEEDED(0xFFFFFF22), FT8XX_SWAP_IF_NEEDED(0x0030B000), FT8XX_SWAP_IF_NEEDED(0x523DDA78), FT8XX_SWAP_IF_NEEDED(0x41146AC1), FT8XX_SWAP_IF_NEEDED(0xEF49AD10), FT8XX_SWAP_IF_NEEDED(0x66AC30E6),
  FT8XX_SWAP_IF_NEEDED(0xC8A8213A), FT8XX_SWAP_IF_NEEDED(0xDC598CE0), FT8XX_SWAP_IF_NEEDED(0x1053D945), FT8XX_SWAP_IF_NEEDED(0x041E1411), FT8XX_SWAP_IF_NEEDED(0x83C45D41), FT8XX_SWAP_IF_NEEDED(0x9EEC7307), FT8XX_SWAP_IF_NEEDED(0xCEC999C4), FT8XX_SWAP_IF_NEEDED(0x424DC842), FT8XX_SWAP_IF_NEEDED(0x0301F50E), FT8XX_SWAP_IF_NEEDED(0x0C40937D),
  FT8XX_SWAP_IF_NEEDED(0x88B92084), FT8XX_SWAP_IF_NEEDED(0x4F5DE087), FT8XX_SWAP_IF_NEEDED(0x092782C2), FT8XX_SWAP_IF_NEEDED(0x07807E82), FT8XX_SWAP_IF_NEEDED(0xE4E428BD), FT8XX_SWAP_IF_NEEDED(0xA89EAD69), FT8XX_SWAP_IF_NEEDED(0x5D55D534), FT8XX_SWAP_IF_NEEDED(0x5EF555D5), FT8XX_SWAP_IF_NEEDED(0x41820F75), FT8XX_SWAP_IF_NEEDED(0x01E75C40),
  FT8XX_SWAP_IF_NEEDED(0x15D88CBB), FT8XX_SWAP_IF_NEEDED(0x5AB7DD91), FT8XX_SWAP_IF_NEEDED(0xCB4B27A4), FT8XX_SWAP_IF_NEEDED(0xEAB8AB8A), FT8XX_SWAP_IF_NEEDED(0xF17AC8D9), FT8XX_SWAP_IF_NEEDED(0x36AB3FF6), FT8XX_SWAP_IF_NEEDED(0x9CA5FA67), FT8XX_SWAP_IF_NEEDED(0x5B1BADBD), FT8XX_SWAP_IF_NEEDED(0x8B3E7515), FT8XX_SWAP_IF_NEEDED(0x654A973A),
  FT8XX_SWAP_IF_NEEDED(0xCAA95D64), FT8XX_SWAP_IF_NEEDED(0x49BD173A), FT8XX_SWAP_IF_NEEDED(0x865F3AA3), FT8XX_SWAP_IF_NEEDED(0xF2A842CB), FT8XX_SWAP_IF_NEEDED(0x5DECA24E), FT8XX_SWAP_IF_NEEDED(0x2136A672), FT8XX_SWAP_IF_NEEDED(0xDA4DB806), FT8XX_SWAP_IF_NEEDED(0x6FBA4CB8), FT8XX_SWAP_IF_NEEDED(0x147048D0), FT8XX_SWAP_IF_NEEDED(0xC8E038D7),
  FT8XX_SWAP_IF_NEEDED(0x89671B2E), FT8XX_SWAP_IF_NEEDED(0x471E921F), FT8XX_SWAP_IF_NEEDED(0x1C7A85B6), FT8XX_SWAP_IF_NEEDED(0x8621E423), FT8XX_SWAP_IF_NEEDED(0xBFBE18F4), FT8XX_SWAP_IF_NEEDED(0xABAB22CA), FT8XX_SWAP_IF_NEEDED(0x6AAE9766), FT8XX_SWAP_IF_NEEDED(0x63F8A6F3), FT8XX_SWAP_IF_NEEDED(0x388324F4), FT8XX_SWAP_IF_NEEDED(0x9E79B4AE),
  FT8XX_SWAP_IF_NEEDED(0x6AC04D74), FT8XX_SWAP_IF_NEEDED(0x60E92B6D), FT8XX_SWAP_IF_NEEDED(0x9B08F315), FT8XX_SWAP_IF_NEEDED(0xB056AE3D), FT8XX_SWAP_IF_NEEDED(0x43CECA41), FT8XX_SWAP_IF_NEEDED(0x2C436759), FT8XX_SWAP_IF_NEEDED(0x961A1AF0), FT8XX_SWAP_IF_NEEDED(0x55B33DA2), FT8XX_SWAP_IF_NEEDED(0x2853F22C), FT8XX_SWAP_IF_NEEDED(0xFE971173),
  FT8XX_SWAP_IF_NEEDED(0x8FFC2E46), FT8XX_SWAP_IF_NEEDED(0x3388965C), FT8XX_SWAP_IF_NEEDED(0x74C57634), FT8XX_SWAP_IF_NEEDED(0x99BEF94A), FT8XX_SWAP_IF_NEEDED(0x31760CC1), FT8XX_SWAP_IF_NEEDED(0xE526D69D), FT8XX_SWAP_IF_NEEDED(0x64457427), FT8XX_SWAP_IF_NEEDED(0x8C112449), FT8XX_SWAP_IF_NEEDED(0x10EDD207), FT8XX_SWAP_IF_NEEDED(0xC824E557),
  FT8XX_SWAP_IF_NEEDED(0x5D9B3F32), FT8XX_SWAP_IF_NEEDED(0x5BE2D6C1), FT8XX_SWAP_IF_NEEDED(0x3A038378), FT8XX_SWAP_IF_NEEDED(0xAAF4D7A4), FT8XX_SWAP_IF_NEEDED(0x21E5D7B9), FT8XX_SWAP_IF_NEEDED(0x1A1B59B5), FT8XX_SWAP_IF_NEEDED(0xDE1EE31D), FT8XX_SWAP_IF_NEEDED(0x39EF9E27), FT8XX_SWAP_IF_NEEDED(0x641F417E), FT8XX_SWAP_IF_NEEDED(0xA2A9827A),
  FT8XX_SWAP_IF_NEEDED(0xC93E2EB1), FT8XX_SWAP_IF_NEEDED(0xC7523EA4), FT8XX_SWAP_IF_NEEDED(0x6FD7A338), FT8XX_SWAP_IF_NEEDED(0xBADAC050), FT8XX_SWAP_IF_NEEDED(0x369C922D), FT8XX_SWAP_IF_NEEDED(0x227BF2AB), FT8XX_SWAP_IF_NEEDED(0xB3961AB7), FT8XX_SWAP_IF_NEEDED(0xEAE896F8), FT8XX_SWAP_IF_NEEDED(0xB5822B18), FT8XX_SWAP_IF_NEEDED(0x4DB4AF85),
  FT8XX_SWAP_IF_NEEDED(0xF64CFC13), FT8XX_SWAP_IF_NEEDED(0xF45F8470), FT8XX_SWAP_IF_NEEDED(0x807E7D0E), FT8XX_SWAP_IF_NEEDED(0x5F639E39), FT8XX_SWAP_IF_NEEDED(0x3BD4B7EF), FT8XX_SWAP_IF_NEEDED(0xB59FB125), FT8XX_SWAP_IF_NEEDED(0x22788ED3), FT8XX_SWAP_IF_NEEDED(0xCFB3CF11), FT8XX_SWAP_IF_NEEDED(0x932A708F), FT8XX_SWAP_IF_NEEDED(0xF5216099),
  FT8XX_SWAP_IF_NEEDED(0x3E704F7C), FT8XX_SWAP_IF_NEEDED(0x420E83DD), FT8XX_SWAP_IF_NEEDED(0x47C260EC), FT8XX_SWAP_IF_NEEDED(0x243F2EB8), FT8XX_SWAP_IF_NEEDED(0x9FAF3EB2), FT8XX_SWAP_IF_NEEDED(0x6A36167E), FT8XX_SWAP_IF_NEEDED(0x9C2FECFD), FT8XX_SWAP_IF_NEEDED(0x96DD2960), FT8XX_SWAP_IF_NEEDED(0x1D837439), FT8XX_SWAP_IF_NEEDED(0xB795BEF1),
  FT8XX_SWAP_IF_NEEDED(0xFD940C59), FT8XX_SWAP_IF_NEEDED(0xB9D2FB82), FT8XX_SWAP_IF_NEEDED(0x0FE83F36), FT8XX_SWAP_IF_NEEDED(0x3AB12110), FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00302114), FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x0000000F), FT8XX_SWAP_IF_NEEDED(0xFFFFFF1A), FT8XX_SWAP_IF_NEEDED(0x00302020),
  FT8XX_SWAP_IF_NEEDED(0x00000004), FT8XX_SWAP_IF_NEEDED(0x00000000)
};
#define FT811_FT813_HOST_TOUCH_MODE_DATA_SIZE  (sizeof(FT811_FT813_HOST_TOUCH_MODE) / sizeof(FT811_FT813_HOST_TOUCH_MODE[0])) //!< Size of the FT811_FT813_HOST_TOUCH_MODE array
#endif // #ifdef FT8XX_USE_EXTERNAL_TOUCH

//-----------------------------------------------------------------------------




//=============================================================================
// [FT81X] Check the configuration
//=============================================================================
eERRORRESULT _FT81X_CheckConfig(FT8XX *pComp, const FT8XX_Config *pConf)
{
  if (FT8XX_IS_I2C(pComp)) return ERR_GENERATE(ERR__NOT_SUPPORTED);                                                // The FT810 to FT813 have only the SPI host interface
  if ((pConf->SPIbitWidth != FT8XX_4bitSPI_QUADSPI) && (pComp->InterfaceClockSpeed > FT8XX_SPICLOCK_MAX    )) return ERR_GENERATE(ERR__SPI_FREQUENCY_ERROR);
  if ((pConf->SPIbitWidth == FT8XX_4bitSPI_QUADSPI) && (pComp->InterfaceClockSpeed > FT81X_QUADSPICLOCK_MAX)) return ERR_GENERATE(ERR__SPI_FREQUENCY_ERROR);
  return ERR_NONE;
}


//=============================================================================
// [FT81X] Oscillator source, clock frequency and ACTIVE
//=============================================================================
eERRORRESULT _FT81X_StartClock(FT8XX *pComp, const FT8XX_Config *pConf)
{
  eERRORRESULT Error = FT8XX_SendInternalCommand(pComp, FT8XX_COMMAND_GET(pConf->OscSource), FT8XX_PARAMETER_GET(pConf->OscSource)); // Configure the oscillator source
  _FT8XX_RETURN_IF_ERROR;                                                                                                            // If there is an error while calling FT8XX_SendInternalCommand() then return the error
  Error = FT8XX_SendInternalCommand(pComp, CmdFT8XX_CLKSEL, (uint8_t)pConf->FclkClockFrequency);                                     // Configure the FCLK frequency
  _FT8XX_RETURN_IF_ERROR;                                                                                                            // If there is an error while calling FT8XX_SendInternalCommand() then return the error
  return FT8XX_SetDeviceActive(pComp);                                                                                               // Activate the FT8XX
}


//=============================================================================
// [FT81X] Check the chip ID
//=============================================================================
eERRORRESULT _FT81X_IdentifyDevice(FT8XX *pComp, const uint32_t chipID)
{
  if ((chipID & FT81X_CHIP_ID_Mask32) != FT81X_CHIP_ID_Val32) return ERR_GENERATE(ERR__UNKNOWN_DEVICE);
  pComp->InternalConfig |= FT8XX_DEV_ID_SET(chipID >> 8); // Set device ID in the internal config
  return ERR_NONE;
}


//=============================================================================
// [FT81X] Frequency of the system clock
//=============================================================================
uint32_t _FT81X_FclkFrequency(const FT8XX_Config *pConf)
{
  const uint32_t PLLmul = FT8XX_FCLK_PLL_MUL_GET(pConf->FclkClockFrequency == FT8XX_FCLK_DEFAULT ? FT8XX_FCLK_60MHz : pConf->FclkClockFrequency); // Get the PLL multiplier (default is 60MHz, see CLKSEL in Table 4-5 4.1.5)
  return FT8XX_OSCILLATOR_FREQUENCY * PLLmul;
}


//=============================================================================
// [FT81X] Pin drive strength and power down state
//=============================================================================
eERRORRESULT _FT81X_ConfigurePinsStrength(FT8XX *pComp, const FT8XX_Config *pConf)
{
  eERRORRESULT Error;
  for (uint_fast8_t zPin = 0; zPin < FT8XX_PIN_Count; ++zPin)                                                              // Get each pin drive strength
  {
    const uint8_t Strength = (uint8_t)(pConf->PinDriveStrength >> (zPin * 3));                                             // Get the pin strength
    if ((Strength & 0x01) > 0)                                                                                             // First bit indicate that this pin needs a strength change
    {
      const uint8_t PinDriveParam = FT8XX_PINDRIVE_STRENGTH_SET(Strength >> 1) | FT8XX_PIN_SELECT_SET(zPin);               // Set the pin strength parameter
      Error = FT8XX_SendInternalCommand(pComp, CmdFT8XX_PINDRIVE, PinDriveParam);                                          // Configure the pin strength
      _FT8XX_RETURN_IF_ERROR;                                                                                              // If there is an error while calling FT8XX_SendInternalCommand() then return the error
    }
  }
  for (uint_fast8_t zPin = 0; zPin < FT8XX_PIN_Count; ++zPin)                                                              // Get each pin drive power down state
  {
    const uint8_t PowerDownState = (uint8_t)(pConf->PinPowerDownState >> (zPin * 3));                                      // Get the pin power down state
    if ((PowerDownState & 0x01) > 0)                                                                                       // First bit indicate that this pin needs a power down state change
    {
      const uint8_t PinPowerDownStateParam = FT8XX_PINPDSTATE_STATE_SET(PowerDownState >> 1) | FT8XX_PIN_SELECT_SET(zPin); // Set the pin power down state
      Error = FT8XX_SendInternalCommand(pComp, CmdFT8XX_PIN_PD_STATE, PinPowerDownStateParam);                             // Configure the pin power down state
      _FT8XX_RETURN_IF_ERROR;                                                                                              // If there is an error while calling FT8XX_SendInternalCommand() then return the error
    }
  }
  return ERR_NONE;
}


//=============================================================================
// [FT81X] Configure the touch screen and the touch controller
//=============================================================================
eERRORRESULT _FT81X_ConfigureTouch(FT8XX *pComp, const FT8XX_Config *pConf)
{
  eERRORRESULT Error;
#ifdef FT8XX_USE_GOODIX_TOUCH
  GPIO_Interface* pGOODIX = GET_GOODIX_INTERFACE;
#endif
  switch (pConf->TouchConfig.TouchCtrl)
  {
    default:
    case FT8XX_TOUCH_DEFAULT:                                                                                         // Default Touch Controller
      Error = FT8XX_TOUCH_Configuration(pComp, &pConf->TouchConfig);                                                  // Set touch configuration
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_TOUCH_Configuration() then return the error
      break;
#ifdef FT8XX_USE_GOODIX_TOUCH
    case FT8XX_TOUCH_GOODIX:                                                                                          // Goodix Touch Controller
      if (pGOODIX->fnGPIO_SetState == NULL) return ERR_GENERATE(ERR__PARAMETER_ERROR);                                // Check Goodix GPIO availability
      Error = FT8XX_CMD_SendCommands(pComp, &FT811_FT813_FT6XX6_GOODIX_DATA[0], FT811_FT813_FT6XX6_GOODIX_DATA_SIZE); // Send binary-blob as requested in AN336
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_CMD_SendCommands() then return the error
      Error = FT8XX_CMD_WaitEndGPUprocess(pComp);                                                                     // Wait end of command completion
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
      Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CPURESET, FT8XX_REG_CPURESET_TOUCH_ENGINE_IN_RESET);            // Hold the touch engine in reset
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_WriteRegister() then return the error
      Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_OVERSAMPLE, FT8XX_TOUCH_OVERSAMPLE_SET(0xF));             // Set oversample as hidden in binary-blob of AN336
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_WriteRegister() then return the error
      Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_TOUCH_CONFIG, 0x05D0);                                          // Set touch config as requested in AN336
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_WriteRegister() then return the error
      FT8XX_PIN_LOW(GOODIX);        _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                              // Set GOODIX pin low level
      FT8XX_PIN_OUTPUT(GOODIX);     _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                              // Set GOODIX pin as output
      FT8XX_DELAY_ms(1);                                                                                              // Wait more than 100µs
      Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_CPURESET, FT8XX_REG_CPURESET_TOUCH_ENGINE_WORKING);             // Restart the touch engine
      if (Error != ERR_NONE) return ERR_GENERATE(ERR__GENERAL_ERROR);                                                 // If there is an error while calling FT8XX_WriteRegister() then return the error
      FT8XX_DELAY_ms(56);                                                                                             // Wait more than 55ms
      FT8XX_PIN_INPUT(GOODIX);      _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT;                                              // Set GOODIX pin as input (floating)
      break;
#endif
#ifdef FT8XX_USE_FOCALTECH_TOUCH
    case FT8XX_TOUCH_FOCALTECH_FT6XX6:                                                                                // Focaltech FT6xx6 Series Touch Controller
      Error = FT8XX_CMD_SendCommands(pComp, &FT811_FT813_FT6XX6_GOODIX_DATA[0], FT811_FT813_FT6XX6_GOODIX_DATA_SIZE); // Send binary-blob as requested in AN336
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_CMD_SendCommands() then return the error
      Error = FT8XX_CMD_WaitEndGPUprocess(pComp);                                                                     // Wait end of command completion
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
      Error = FT8XX_TOUCH_Configuration(pComp, &pConf->TouchConfig);                                                  // Set touch configuration
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_TOUCH_Configuration() then return the error
      break;
#endif
#ifdef FT8XX_USE_EXTERNAL_TOUCH
    case FT8XX_TOUCH_EXTERNAL_TOUCH:                                                                                  // External Touch Controller (Called Touch Host mode)
      Error = FT8XX_CMD_SendCommands(pComp, &FT811_FT813_HOST_TOUCH_MODE[0], FT811_FT813_HOST_TOUCH_MODE_DATA_SIZE);  // Send binary-blob as requested in AN336
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_CMD_SendCommands() then return the error
      Error = FT8XX_CMD_WaitEndGPUprocess(pComp);                                                                     // Wait end of command completion
      _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_CMD_WaitEndGPUprocess() then return the error
      break;
#endif
  }
  return ERR_NONE;
}

//=============================================================================
// [FT81X] Nothing to do after REG_PCLK
//=============================================================================
eERRORRESULT _FT81X_AfterPCLK(FT8XX *pComp, const FT8XX_Config *pConf)
{
  (void)pComp; (void)pConf;
  return ERR_NONE;
}


//=============================================================================
// [FT81X] ROMs power down and SPI width
//=============================================================================
eERRORRESULT _FT81X_ConfigureROMsAndSPI(FT8XX *pComp, const FT8XX_Config *pConf)
{
  eERRORRESULT Error;
  uint32_t Value;
  //--- Power down ROMs ---------------------------------------
  Error = FT8XX_SendInternalCommand(pComp, CmdFT8XX_PD_ROMS, FT8XX_POWER_DOWN_ROMS_SET(pConf->ROMsPowerState));   // Set the ROMs power down state the FT8XX
  _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_SendInternalCommand() then return the error
  pComp->InternalConfig |= FT8XX_POWER_DOWN_ROMS_SET(pConf->ROMsPowerState);                                      // Save the power down state

  //--- Set SPI configuration ---------------------------------
  Value = FT8XX_SPI_BIT_LENGTH_SET(pConf->SPIbitWidth) | FT8XX_DUMMY_BYTE_ON_READ_SET(pConf->DummyByteReadCount); // Set the register parameter
  Error = FT8XX_WriteRegister(pComp, RegFT8XX_REG_SPI_WIDTH, Value);                                              // Set the SPI configuration of the FT8XX
  pComp->InternalConfig |= FT8XX_DUMMY_BYTE_ON_READ_SET(pConf->DummyByteReadCount);                               // Save the dummy byte on read configuration
  _FT8XX_RETURN_IF_ERROR;                                                                                         // If there is an error while calling FT8XX_WriteRegister() then return the error
  return ERR_NONE;
}

//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
#endif // #if !defined(FT8XX_ONLY_FT80X)
