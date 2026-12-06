/*!*****************************************************************************
 * @file    FT8XX.h
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.8.0
 * @date    05/12/2026
 * @brief   FT8XX driver (FT800, FT801, FT810, FT811, FT812, FT813)
 * @details The FT8XX is an Embedded Video Engine (EVE). The common code is in FT8XX.c, the FT810 to FT813 specific code in FT81X.c and the FT800/FT801 specific one in FT80X.c (compile it with FT8XX_USE_FT80X; with FT8XX_ONLY_FT80X the files of the FT810 to FT813 are not needed)
 * Follow datasheets BRT_000002 Rev 1.4 (FT81X) and BRT_000039 Rev 1.4 (FT800), FT81X Series Programmer Guide Rev 1.2 (Oct 2018), FT800 Series Programmer Guide Rev 2.1, AN_336
 ******************************************************************************/
/* @page License
 *
 * Copyright (c) 2020-2025 Fabien MAILLY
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
 * 2.8.0    Added: the functions of the co-processor commands CMD_MEMWRITE, CMD_REGREAD, CMD_GETPTR and CMD_INFLATE: FT8XX_MemWrite(), FT8XX_RegRead(), FT8XX_GetPtr(), FT8XX_Inflate(); of the video of the
            FT81X (CMD_PLAYVIDEO, CMD_VIDEOSTART, CMD_VIDEOFRAME): FT8XX_PlayVideo(), FT8XX_VideoStart(), FT8XX_VideoFrame(); their macros. Added: FT8XX_CMD_SendData() (data that follows a command),
            FT8XX_CMD_ResetCoprocessor() and FT8XX_RAMG_GetFreeSpace()
 *          Added: the other commands of the co-processor: FT8XX_ColdStart(), FT8XX_PlayLogo(), FT8XX_SetFont(), FT8XX_SetFont2() and FT8XX_FontMetrics, FT8XX_SetBitmap(), FT8XX_StartScreensaver(),
            FT8XX_StartSketch(), FT8XX_StartCSketch(), FT8XX_StopProcess(), FT8XX_SnapshotScreen(), FT8XX_TOUCH_CalibrateByChip(), with the widgets FT8XX_SetBase(), FT8XX_SetScratch() and FT8XX_GetMatrix();
            their macros. Added: FT8XX_RAMG_SendDataWithDMA()
 *          Fixed: the free space of the RAM_G FIFO was wrong, after the wrap of the pointers, for a FIFO whose size is not a power of 2 (data not yet read could be overwritten)
 *          Fixed: FT8XX_MemCRC() and FT8XX_GetImageProperties() read their result at a wrong address if they were called after the end of a FT8XX_CMD_SendCommandsWithDMA() not yet seen by FT8XX_CheckDMA()
 * 2.7.0    Added: the transfers with DMA, FT8XX_WriteMemoryWithDMA(), FT8XX_ReadMemoryWithDMA() and FT8XX_CMD_SendCommandsWithDMA(): the data is asked to the interface as a non-blocking transfer and
            FT8XX_CheckDMA() gives its state (and updates the write pointer of the commands at its end). While a transfer is in progress the other functions that use the bus do nothing and return ERR__SPI_BUSY or
            ERR__I2C_BUSY (they now all check the transfer first). With an interface that has no DMA the new functions are blocking
 * 2.6.0    Added: the option FT8XX_ONLY_FT80X (FT800 and FT801 only: the code of the FT810 to FT813 is removed, FT81X.c and FT81X.h are not needed), implied by FT8XX_ONLY_I2C. FT8XX_Conf.h is included
            before the options are used: FT8XX_USE_FT80X, FT8XX_ONLY_I2C, FT8XX_ONLY_SPI and FT8XX_ENDIAN can be defined in it. FT80X.h is only included with FT8XX_USE_FT80X
 *          Added: the option FT8XX_USE_INTEGER_PRINTF, the functions with a text format use vsniprintf() of newlib, without %f, %e and %g (a smaller program only if nothing else uses the complete printf)
 * 2.5.0    Added: the field FT8XX_Config.InterruptPinType, INT_N can be a push-pull output (FT81X only, REG_GPIOX bit 9, kept by the functions of the GPIOs)
 * 2.4.0    The trim of the internal oscillator keeps the value of REG_TRIM whose frequency is the closest to the wanted one (it kept the first one above 98 percent), and the time of the bus transactions is
            removed from the measure of the frequency. The private macros of the driver are in FT8XX.h (FT8XX_DRIVER_SOURCE), the file FT8XX_Internal.h is removed
 * 2.3.0    Added: the widgets and the matrix commands as functions (FT8XX_DrawButton(), FT8XX_DrawGauge()... compiled only with FT8XX_USE_WIDGETS), FT8XX_ReadMemory(), FT8XX_WriteMemory(), FT8XX_WriteDisplayList(),
            FT8XX_Snapshot(), FT8XX_CMD_WaitEndGPUprocessTimeout() and the callback FT8XX.fnCoprocessorError. Changed: the vendor of the capacitive touch screen is FocalTech unless the new field Capacitive.Azoteq is true
            (the driver always selected Azoteq; the reset value of REG_TOUCH_CONFIG selects FocalTech). Added: the field FT8XX_TouchConfig.Transform, the touch matrix of a resistive screen (calibration kept per screen):
            FT8XX_TOUCH_Configuration() and so Init_FT8XX() write it in the device, the three dots of FT8XX_TOUCH_Calibrate() are not needed again
 * 2.2.0    Added: FT8XX_GetDisplayListUsage(), the option FT8XX_CHECK_DL_OVERFLOW (FT8XX_CMD_SendCommands() returns ERR__OVERFLOW instead of sending commands that would not fit in the display list),
            FT8XX_RAM_DL_SIZE and FT8XX_DL_MAX_ENTRIES. Documented: a display list holds 2048 commands (including the final DISPLAY, measured on a FT812), a longer one puts the co-processor in error (ERR__COPROCESSOR_ERROR, the driver resets it)
 * 2.1.2    Fixed: FT8XX_SOUND_DTMF_STAR is the effect 0x2A (the ASCII code of '*'; 0x2C is silent on the FT812). Documented: the effect MUTE does not mute the following sounds on the FT812
 * 2.1.1    Tested on a FT812 (Arduino Due + Riverdi RVT50AQFFWR00, 846 checks with the screen read back by CMD_SNAPSHOT2). Fixed: the ACTIVE host command is sent as 00 00 00 (01000000 does not wake the device), the special registers
            (REG_TRACKER_x, REG_MEDIAFIFO_READ/WRITE) are at 0x309000 (not 0x307000), REG_SOUND is (MIDI note << 8) | effect (the two bytes were swapped), the dots of the touch calibration are at 15 % of the screen
            (HOFFSET/VOFFSET were added), the RAM_G FIFO size of the initialization is no more cut to 20 bits (1 MB gave 0) and a FIFO larger than the RAM_G is refused, the NULL pointer checks (CHECK_NULL_PARAM)
            of the functions that did not have them, the bit-field ADC of FT8XX_TOUCH_ADC_MODE_Register is renamed ADCmode (ADC is a macro of the Atmel SAM headers), FT8XX_CSPREAD_xxx macros removed (they hid the
            enumerators and prevented the use from C++), FT8XX_TEXT_n macros usable from C++, _FT8XX_TrimInternalOscillator() variable initialized
 * 2.1.0    I2C host interface of the FT800 and FT801 (like the SC16IS7XX: compile with FT8XX_USE_FT80X, FT8XX_ONLY_SPI or FT8XX_ONLY_I2C remove one interface, field Interface to choose it when both are compiled, I2Caddress and I2C in the device structure).
            SPIclockSpeed is renamed InterfaceClockSpeed (SPI or I2C clock). Fixed: fnSPI_Init() was called with the InterfaceDevice pointer instead of the SPI_Interface
 * 2.0.0    The driver is renamed FT8XX (it was FT81X, all the names change from FT81X_ to FT8XX_) and split in FT8XX.c (common code, dispatch to the family), FT81X.c (FT810-FT813) and FT80X.c (FT800/FT801, only with FT8XX_USE_FT80X)
 * 1.2.0    FT800 and FT801 support (compile with FT8XX_USE_FT80X and set FT8XX_Config.Family): the addresses of the FT81X memory map are translated into the FT80X ones (memory map and registers), no QSPI, pin drive, ROM power down, RAM_G FIFO,
            CMD_ROMFONT, CMD_SETROTATE, BITMAP_LAYOUT_H and BITMAP_SIZE_H on this family, GPIO on 8 bits, CLK48M/CLK36M, FT801 host touch mode. Fonts 0 to 31 are used as bitmap handles (only 32 to 34 are loaded with CMD_ROMFONT)
 * 1.1.0    The driver is now compiled and tested with a fake EVE chip. Initialization: PD_ROMS (not PWRDOWN) powers down the ROMs, CLKSEL is sent, the device is detected before the touch configuration,
            the oscillator trim stops at 31. Command FIFO: the chip select is released at the end of an update, an aborted update keeps the commands already queued, 4096 bytes are refused at once.
            Fixed: MemCRC and GetImageProperties results, MemCopy direction, DrawText padding, REG_TOUCH_CONFIG (16 bits) and REG_SOUND (16 bits) images, end of display list, coordinates above 511 pixels (VERTEX2F),
            LoadImage space check, RAM_G FIFO limits. FT8XX_TOUCH_Calibrate() and FT8XX_GetBytesPerPixel() are declared and defined. The ROMs power down macros are now FT8XX_PD_ROMS_PARAM_xxx
 * 1.0.1    Update error management to add context
 * 1.0.0    Release version
 *****************************************************************************/
#ifndef FT8XX_H_INC
#define FT8XX_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
//-----------------------------------------------------------------------------
/*! If the file "FT8XX_Conf.h" is present, it will use the custom configuration for this driver
 * If not present, all parameters will be set by default. With ARDUINO or FT8XX_HAS_CONF_H defined the file is always included and shall exist: the cores of the Arduino Due and of other boards define
 * __has_include(x) as 0, so the presence of the file cannot be tested there
 */
#if defined(ARDUINO) || defined(FT8XX_HAS_CONF_H)
#  include "FT8XX_Conf.h"
#elif defined __has_include
#  if __has_include("FT8XX_Conf.h")
#    include "FT8XX_Conf.h"
#  endif
#endif
//-----------------------------------------------------------------------------
// Families: the FT810 to FT813 are supported by default, FT8XX_USE_FT80X adds the FT800 and FT801. FT8XX_ONLY_FT80X supports the FT800 and FT801 only: the code of the FT810 to FT813
// is removed, the files FT81X.c and FT81X.h are not needed. It implies FT8XX_USE_FT80X, and FT8XX_ONLY_I2C implies it (no FT810 to FT813 has the I2C)
#if defined(FT8XX_ONLY_I2C) && !defined(FT8XX_ONLY_FT80X)
#  define FT8XX_ONLY_FT80X
#endif
#if defined(FT8XX_ONLY_FT80X) && !defined(FT8XX_USE_FT80X)
#  define FT8XX_USE_FT80X
#endif
//-----------------------------------------------------------------------------
// Host interfaces: the FT810 to FT813 only have the SPI. The FT800 and FT801 have the SPI and the I2C (selected by the MODE pin of the chip).
// FT8XX_ONLY_SPI removes the I2C code, FT8XX_ONLY_I2C removes the SPI code. Without them, the I2C exists only with FT8XX_USE_FT80X
#if defined(FT8XX_ONLY_I2C) && defined(FT8XX_ONLY_SPI)
#  error "FT8XX_ONLY_I2C and FT8XX_ONLY_SPI cannot be defined together"
#endif
#if !defined(FT8XX_ONLY_I2C) && !defined(FT8XX_SPI_DEFINED)
#  define FT8XX_SPI_DEFINED
#endif
#if defined(FT8XX_USE_FT80X) && !defined(FT8XX_ONLY_SPI) && !defined(FT8XX_I2C_DEFINED)
#  define FT8XX_I2C_DEFINED
#endif
#if defined(FT8XX_I2C_DEFINED) && defined(FT8XX_SPI_DEFINED)
#  define FT8XX_BOTH_DEFINED
#endif
//-----------------------------------------------------------------------------
#include "ErrorsDef.h"
#ifdef FT8XX_SPI_DEFINED
#  include "SPI_Interface.h"
#endif
#ifdef FT8XX_I2C_DEFINED
#  include "I2C_Interface.h"
#endif
#include "GPIO_Interface.h"
//-----------------------------------------------------------------------------
#if !defined(__GNUC__) && (__STDC_VERSION__ < 201112L)
#  error "This driver requires C11 or GNU extensions (anonymous structs)"
#endif
//-----------------------------------------------------------------------------
#ifdef __cplusplus

#  define FT8XX_MEMBER(name)
  extern "C" {

#else

#  define FT8XX_MEMBER(name)  .name =

#endif

#define _FORMATPRINTF67_      __attribute__((__format__(__printf__, 6, 7))) // 6: Format at sixth argument ; 7: args at seventh argument (...)
//-----------------------------------------------------------------------------

//! Compile-time check: item size must be >= expected minimum. If not, it will raise a "divide by 0" error at compile time
#define FT8XX_CONTROL_ITEM_SIZE_MIN(item, minsize)  enum { item##_size_must_be_at_least_##minsize##_bytes = 1 / (int)(!!(sizeof(item) >= (minsize))) }
//! This macro is used to check if the size of an object is a multiple of a value. If not, it will raise a "divide by 0" error at compile time
#define FT8XX_CONTROL_MULTIPLE_OF(item, mod)  enum { item##_not_multiple_of_##mod##_bytes = 1 / (int)(!!((sizeof(item) % (mod)) == 0)) }

//-----------------------------------------------------------------------------

/*! @defgroup Endian Check endianness of the CPU
 * @details The FT8XX gets data in little endian on the SPI bus. To get commands lists sent properly on Big Endians CPU, following defines and macros will help to do the job
 * @see https://github.com/Tencent/rapidjson/blob/a95e013b97ca6523f32da23f5095fcc9dd6067e5/include/rapidjson/rapidjson.h#L245-L282
 * @see https://stackoverflow.com/questions/4239993/determining-endianness-at-compile-time
 */
//! @addtogroup Endian
//! @{
#define FT8XX_LITTLE_ENDIAN  0 //!< Little endian CPU
#define FT8XX_BIG_ENDIAN     1 //!< Big endian CPU

//#define FT8XX_ENDIAN  (FT8XX_LITTLE_ENDIAN) //!< Manual define of the CPU endianness

#if !defined(FT8XX_ENDIAN)
    // Detect with GCC 4.6's macro.
#   if defined(__BYTE_ORDER__)
#       if (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__)
#           define FT8XX_ENDIAN  (FT8XX_LITTLE_ENDIAN)
#       elif (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#           define FT8XX_ENDIAN  (FT8XX_BIG_ENDIAN)
#       else
#           error "Unknown machine byteorder endianness detected. User needs to define FT8XX_ENDIAN."
#       endif
    // Detect with GLIBC's endian.h.
#   elif defined(__GLIBC__)
#       include <endian.h>
#       if (__BYTE_ORDER == __LITTLE_ENDIAN)
#           define FT8XX_ENDIAN  (FT8XX_LITTLE_ENDIAN)
#       elif (__BYTE_ORDER == __BIG_ENDIAN)
#           define FT8XX_ENDIAN  (FT8XX_BIG_ENDIAN)
#       else
#           error "Unknown machine byteorder endianness detected. User needs to define FT8XX_ENDIAN."
#       endif
    // Detect with _LITTLE_ENDIAN and _BIG_ENDIAN macro.
#   elif defined(_LITTLE_ENDIAN) && !defined(_BIG_ENDIAN)
#       define FT8XX_ENDIAN  (FT8XX_LITTLE_ENDIAN)
#   elif defined(_BIG_ENDIAN) && !defined(_LITTLE_ENDIAN)
#       define FT8XX_ENDIAN  (FT8XX_BIG_ENDIAN)
    // Detect with architecture macros.
#   elif defined(__sparc) || defined(__sparc__) || defined(_POWER) || defined(__powerpc__) || defined(__ppc__) || defined(__hpux) || defined(__hppa) || defined(_MIPSEB) || defined(_POWER) || defined(__s390__)
#       define FT8XX_ENDIAN  (FT8XX_BIG_ENDIAN)
#   elif defined(__i386__) || defined(__alpha__) || defined(__ia64) || defined(__ia64__) || defined(_M_IX86) || defined(_M_IA64) || defined(_M_ALPHA) || defined(__amd64) || defined(__amd64__) || defined(_M_AMD64) || defined(__x86_64) || defined(__x86_64__) || defined(_M_X64) || defined(__bfin__)
#       define FT8XX_ENDIAN  (FT8XX_LITTLE_ENDIAN)
#   elif defined(_MSC_VER) && (defined(_M_ARM) || defined(_M_ARM64))
#       define FT8XX_ENDIAN  (FT8XX_LITTLE_ENDIAN)
#   else
#       error "Unknown machine byteorder endianness detected. User needs to define FT8XX_ENDIAN."
#   endif
#endif

//! Data swap for 32-bits values (commands are 32-bits)
#define FT8XX_SWAP32(x)              ( (uint32_t)((((uint32_t)(x) & 0xFF) << 24) | (((uint32_t)(x) & 0xFF00) << 8) | (((uint32_t)(x) >> 8) & 0xFF00) | (((uint32_t)(x) >> 24) & 0xFF)) )
//! This macro will help you to automatically swap commands and/or data that are 32-bits long. Will return a fixed value on fixed data
#define FT8XX_SWAP_IF_NEEDED(value)  ( FT8XX_ENDIAN == FT8XX_LITTLE_ENDIAN ? (uint32_t)(value) : FT8XX_SWAP32(value) )
//! @}
//-----------------------------------------------------------------------------

//! Generate the compound literal declaration of the command list
#define FT8XX_COMPOUND_LITERAL(cmdList)  (uint32_t []){ cmdList }

//-----------------------------------------------------------------------------






//********************************************************************************************************************
// FT8XX device definitions
//********************************************************************************************************************

//! List of supported devices
typedef enum
{
  FT810 = 0x0,         //!< FT810 supported (Resistive, 18-bit RGB666, 1MB RAM, 800x600px, SPI/QSPI, rotation, video, ROM fonts)
  FT811 = 0x1,         //!< FT811 supported (Capacitive, 18-bit RGB666, 1MB RAM, 800x600px, SPI/QSPI, rotation, video, ROM fonts)
  FT812 = 0x2,         //!< FT812 supported (Resistive, 24-bit RGB888, 1MB RAM, 800x600px, SPI/QSPI, rotation, video, ROM fonts)
  FT813 = 0x3,         //!< FT813 supported (Capacitive, 24-bit RGB888, 1MB RAM, 800x600px, SPI/QSPI, rotation, video, ROM fonts)
  FT800 = 0x4,         //!< FT800 supported (Resistive, RGB565, 256KB RAM, 512x512px, SPI or I2C host interface). Needs `FT8XX_USE_FT80X` and #FT8XX_Config.Family = `FT8XX_FAMILY_FT80X`
  FT801 = 0x5,         //!< FT801 supported (Capacitive, RGB565, 256KB RAM, 512x512px, SPI or I2C host interface). Needs `FT8XX_USE_FT80X` and #FT8XX_Config.Family = `FT8XX_FAMILY_FT80X`
  eFT8XX_DEVICE_COUNT, // Device count of this enum, keep last
} eFT8XX_Devices;

#define FT8XX_DEV_ID_Pos         0
#define FT8XX_DEV_ID_Mask        (0x3u << FT8XX_DEV_ID_Pos)
#define FT8XX_DEV_ID_SET(value)  (((uint8_t)(value) << FT8XX_DEV_ID_Pos) & FT8XX_DEV_ID_Mask) //!< Set Device ID
#define FT8XX_DEV_ID_GET(value)  (((uint8_t)(value) & FT8XX_DEV_ID_Mask) >> FT8XX_DEV_ID_Pos) //!< Get Device ID

#define FT8XX_DEV_IS_CAPACITIVE(value)  ( (FT8XX_DEV_ID_GET(value) & 0x1) > 0 ) //!< Does the controller support capacitive?

extern const char* const FT8XX_DevicesNames[eFT8XX_DEVICE_COUNT];

//-----------------------------------------------------------------------------



//********************************************************************************************************************
// FT8XX limits definitions
//********************************************************************************************************************

// Limits definitions for FT8XX
#define FT8XX_SPICLOCK_MAX       ( 30000000u ) //!< Max SPI/Dual-SPI clock frequency for FT8XX
#define FT8XX_SPICLOCK_SAFE      ( 11000000u ) //!< Safe SPI clock frequency for internal registers of the FT8XX
#define FT8XX_I2CCLOCK_MAX       (  3400000u ) //!< Max I2C clock frequency for the FT800 and FT801 (high-speed mode)

//! I2C address (8-bit form, as the I2C_Interface uses it) of the FT800 and FT801: the 7-bit address is 0b0100A2A1A0, A2 to A0 are the levels of the pins I2C_SA2 to I2C_SA0 (0x40 to 0x4E)
#define FT8XX_I2C_ADDRESS(A2,A1,A0)  ( (uint8_t)(0x40u | (((A2) & 1u) << 3) | (((A1) & 1u) << 2) | (((A0) & 1u) << 1)) )
#define FT8XX_I2C_ADDRESS_MIN        ( 0x40u ) //!< Lowest I2C address (A2 = A1 = A0 = 0)
#define FT8XX_I2C_ADDRESS_MAX        ( 0x4Eu ) //!< Highest I2C address (A2 = A1 = A0 = 1)

//! Host interface of the device
typedef enum
{
  FT8XX_INTERFACE_SPI, //!< SPI host interface (all the devices)
  FT8XX_INTERFACE_I2C, //!< I2C host interface (FT800 and FT801 only)
} eFT8XX_Interface;

#if defined(FT8XX_BOTH_DEFINED)
#  define FT8XX_IS_I2C(pComp)  ( (pComp)->Interface == FT8XX_INTERFACE_I2C ) //!< Is the interface of the device the I2C?
#elif defined(FT8XX_I2C_DEFINED)
#  define FT8XX_IS_I2C(pComp)  ( true )
#else
#  define FT8XX_IS_I2C(pComp)  ( false )
#endif

//-----------------------------------------------------------------------------

#define FT8XX_OSCILLATOR_FREQUENCY ( 12000000u ) //!< The FT8XX works at 12MHz

//-----------------------------------------------------------------------------

#define FT81X_RESOLUTION_WIDTH_MAX    (     800u ) //!< The FT810 to FT813 maximum width is 800 pixels
#define FT81X_RESOLUTION_HEIGHT_MAX   (     600u ) //!< The FT810 to FT813 maximum height is 600 pixels
#define FT80X_RESOLUTION_WIDTH_MAX    (     512u ) //!< The FT80X maximum width is 512 pixels
#define FT80X_RESOLUTION_HEIGHT_MAX   (     512u ) //!< The FT80X maximum height is 512 pixels
#define FT80X_RAM_G_SIZE              ( 0x40000u ) //!< The FT80X RAM_G is 256 KB

#define FT8XX_MULTI_TOUCH_POINTS_MAX  (       5u ) //!< The maximum touch point possible on FT8XX

#if !defined(FT8XX_TEXT_BUFFER_SIZE)
#  define FT8XX_TEXT_BUFFER_SIZE  ( FT81X_RESOLUTION_WIDTH_MAX / (3 + 1) ) //!< The limit is 800 pixels, the minimum character width is 3 pixels and 1 for the space
#endif

/*! @warning FT8XX_TEXT_BUFFER_SIZE controls the size of a stack-allocated buffer in FT8XX_DrawText(). The actual stack usage is approximately FT8XX_TEXT_BUFFER_SIZE + 8 bytes (alignment + union overhead).
 * On MCUs with limited stack (e.g., 1-4 KB), keep this value below 256. The default is 200 bytes which is safe for most configurations.
 */
#if (FT8XX_TEXT_BUFFER_SIZE > 512)
#  warning "FT8XX_TEXT_BUFFER_SIZE > 512 bytes: verify that your task/thread stack is large enough for FT8XX_DrawText()"
#endif

//-----------------------------------------------------------------------------

#if !defined(FT8XX_INIT_BOOT_DELAY_MS)
#  define FT8XX_INIT_BOOT_DELAY_MS            (   200u ) //!< Initial delay after ACTIVE command for device boot-up (datasheet §4.8.4 says up to 300ms total)
#endif
#if !defined(FT8XX_INIT_REGID_TIMEOUT_MS)
#  define FT8XX_INIT_REGID_TIMEOUT_MS         (   200u ) //!< Timeout for REG_ID polling after boot delay
#endif
#if !defined(FT8XX_INIT_CPURESET_TIMEOUT_MS)
#  define FT8XX_INIT_CPURESET_TIMEOUT_MS      (   200u ) //!< Timeout for all engines to exit reset (REG_CPURESET polling)
#endif
#if !defined(FT8XX_GPU_PROCESS_TIMEOUT_MS)
#  define FT8XX_GPU_PROCESS_TIMEOUT_MS        (  2000u ) //!< Timeout in ms for GPU command FIFO processing. Can be overridden by the user
#endif
#if !defined(FT8XX_TOUCH_CALIBRATION_TIMEOUT_MS)
#  define FT8XX_TOUCH_CALIBRATION_TIMEOUT_MS  ( 30000u ) //!< Timeout in ms for each touch point during manual calibration. Can be overridden by the user
#endif
#if !defined(FT8XX_ETOUCH_ACK_TIMEOUT_MS)
#  define FT8XX_ETOUCH_ACK_TIMEOUT_MS         (     5u ) //!< Touch engine guarantees < 0.5ms, margin for timer granularity
#endif

//--- Display list overflow guard ---
// A display list holds FT8XX_DL_MAX_ENTRIES commands (RAM_DL of 8 KB, the final DISPLAY included). A longer one puts the co-processor in error: FT8XX_CMD_SendCommands() then returns ERR__COPROCESSOR_ERROR
// (the driver resets the co-processor, the frame is lost). Define FT8XX_CHECK_DL_OVERFLOW to have FT8XX_CMD_SendCommands() read REG_CMD_READ and REG_CMD_DL before each call (two more bus reads) and return
// ERR__OVERFLOW, without sending anything, when the commands would not fit: the frame in progress stays valid and can be finished with FT8XX_EndDisplayList() and FT8XX_SwapDisplayList().
// The check counts every word sent as one display list command: exact for display list commands, a lower bound for the commands of the co-processor that generate several (CMD_BUTTON, CMD_TEXT...),
// and too high for the words that are not display list commands (data of CMD_MEMWRITE...) when the display list is almost full. It is not done inside an update (FT8XX_CMD_StartUpdate())
// The parts that repeat can be written at the end of RAM_DL and called with FT8XX_CALL() (offset in commands) after setting the position with FT8XX_VERTEX_TRANSLATE_X() and
// FT8XX_VERTEX_TRANSLATE_Y(): the list is shorter and less data is sent (see Examples/AppBigScene). The display list memory is double (exchanged at each swap): write the subroutines in both, in two
// successive frames. This does not allow more drawing: the chip builds each line during the scan, one command per clock, subroutines included (1856 clocks per line with the timings of the
// Riverdi RVT50 screen; measured: a screen with a few widgets is correct up to 1720 commands per line, less when a line has more to draw); beyond, the screen shows artifacts that CMD_SNAPSHOT2 does not show. CMD_NEWLIST and CMD_CALLLIST (BT81x only) replay commands: the display list entries that they
// generate are written in RAM_DL too
//#define FT8XX_CHECK_DL_OVERFLOW

//--- Optional parts ---
// FT8XX_USE_WIDGETS: compile the functions that draw the widgets of the co-processor (button, toggle, keys, gauge, clock, dial, slider, progress, scrollbar, number, gradient, spinner), set their colors and apply
// the matrix commands (identity, scale, rotate, translate, set). Without it only the macros of the commands exist and nothing is compiled
//#define FT8XX_USE_WIDGETS
#if !defined(FT8XX_MEMORY_CHUNK_SIZE)
#  define FT8XX_MEMORY_CHUNK_SIZE  ( 64u ) //!< Bytes of a bus transaction of FT8XX_ReadMemory() and FT8XX_WriteMemory() (stack buffer of this size plus 5 bytes). Can be overridden by the user
#endif

//--- Touch calibration display settings ---
#define FT8XX_CALIB_MARGIN_PERCENT     (  15u )                              //!< Percentage margin from screen edges for calibration points (default: 15%). Can be overridden by the user
#define FT8XX_CALIB_INNER_PERCENT      ( 100u - FT8XX_CALIB_MARGIN_PERCENT ) //!< Complement percentage for outer calibration points
#define FT8XX_CALIB_POINT_RADIUS       (  20u )                              //!< Calibration dot radius in pixels
#define FT8XX_CALIB_POINT_SIZE_SUB_PX  ( FT8XX_CALIB_POINT_RADIUS * 16u )    //!< Calibration dot radius in 1/16th pixel units for FT8XX_POINT_SIZE
#define FT8XX_CALIB_FONT               (  27u )                              //!< ROM font handle used for calibration UI text
#define FT8XX_CALIB_TEXT_Y_POS         (  50u )                              //!< Y position (in pixels) for the calibration instruction text
#define FT8XX_CALIB_DEBOUNCE_MS        ( 300u )                              //!< Debounce delay in ms between calibration points display

#if !defined(FT8XX_CALIB_TEXT_TAP_DOT)
#  define FT8XX_CALIB_TEXT_TAP_DOT  "Please tap on the dot"  //!< Default text for the touch-screen calibration
#endif

//-----------------------------------------------------------------------------



//********************************************************************************************************************
// FT8XX Internal Commands list
//********************************************************************************************************************

#define FT8XX_COMMAND_SEND       ( 0x40 ) //!< Bitset for sending command
#define FT8XX_COMMAND_MAX_VALUE  ( 0x7F ) //!< Command value max

//! FT8XX internal commands list
typedef enum
{
  // Power modes
  CmdFT8XX_ACTIVE       = 0x00, //!< Switch from Standby/Sleep/PWRDOWN modes to active mode
  CmdFT8XX_STANDBY      = 0x41, //!< Put FT81x core to standby mode
  CmdFT8XX_SLEEP        = 0x42, //!< Put FT81x core to sleep mode
  CmdFT8XX_PWRDOWN      = 0x43, //!< Switch off 1.2V core voltage to the digital core circuits
  CmdFT8XX_PD_ROMS      = 0x49, //!< Select power down individual ROMs
  CmdFT8XX_PWRDOWN_     = 0x50, //!< Switch off 1.2V core voltage to the digital core circuits
  // Clock and Reset
  CmdFT8XX_CLKEXT       = 0x44, //!< Select PLL input from external crystal oscillator or external input clock
  CmdFT8XX_CLKINT       = 0x48, //!< Select PLL input from internal relaxation oscillator (default)
  CmdFT8XX_CLKSEL       = 0x61, //!< This command will only be effective when the PLL is stopped (SLEEP mode)
  CmdFT8XX_CLKSEL_      = 0x62, //!< This command will only be effective when the PLL is stopped (SLEEP mode)
  CmdFT80X_CLK36M       = 0x61, //!< [FT80X only] Switch PLL output clock to 36MHz
  CmdFT80X_CLK48M       = 0x62, //!< [FT80X only] Switch PLL output clock to 48MHz (default)
  CmdFT8XX_RST_PULSE    = 0x68, //!< Send reset pulse to FT81x core
  // Configuration
  CmdFT8XX_PINDRIVE     = 0x70, //!< This will set the drive strength for various pins
  CmdFT8XX_PIN_PD_STATE = 0x71, //!< During power down, all output and in/out pins will not be driven
} eFT8XX_Commands;

//-----------------------------------------------------------------------------

//! Internal Command Buffer
PACKITEM
typedef union __PACKED__ FT8XX_InternalCommand
{
  uint8_t Bytes[3];
  struct
  {
    uint8_t Command;   //!< Host sends a '0' bit and '1' bit, followed by the 6-bit command code
    uint8_t Parameter; //!< Parameter of that command
    uint8_t Fixed_0;   //!< Fixed at 0x00
  };
} FT8XX_InternalCommand;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_InternalCommand, 3);

#define FT8XX_INTERNAL_COMMAND_Pos         0
#define FT8XX_INTERNAL_COMMAND_Mask        (0x3Fu << FT8XX_INTERNAL_COMMAND_Pos)
#define FT8XX_INTERNAL_COMMAND_SET(value)  (((uint8_t)(value) << FT8XX_INTERNAL_COMMAND_Pos) & FT8XX_INTERNAL_COMMAND_Mask) //!< Set the Internal Command
#define FT8XX_INTERNAL_COMMAND_FIXED_BITS  ( 0b01000000 ) //!< Fixed bits of the internal command

//-----------------------------------------------------------------------------

// Power Modes parameters
#define FT8XX_ACTIVE_PARAM   ( 0x00u ) //!< Switch from Standby/Sleep/PWRDOWN modes to active mode. Dummy memory read from address 0(read twice) generates ACTIVE command
#define FT8XX_STANDBY_PARAM  ( 0x00u ) //!< Put FT81x core to standby mode. Clock gate off, PLL and Oscillator remain on (default). ACTIVE command to wake up
#define FT8XX_SLEEP_PARAM    ( 0x00u ) //!< Put FT81x core to sleep mode. Clock gate off, PLL and Oscillator off. ACTIVE command to wake up
#define FT8XX_PWRDOWN_PARAM  ( 0x00u ) //!< Switch off 1.2V core voltage to the digital core circuits. Clock, PLL and Oscillator off. SPI is alive. ACTIVE command to wake up

//-----------------------------------------------------------------------------

// Clock and Reset parameters
#define FT8XX_CLKEXT_PARAM     ( 0x00u ) //!< Select PLL input from external crystal oscillator or external input clock. No effect if external clock is already selected, otherwise a system reset will be generated
#define FT8XX_CLKINT_PARAM     ( 0x00u ) //!< Select PLL input from internal relaxation oscillator (default). No effect if internal clock is already selected, otherwise a system reset will be generated
#define FT8XX_RST_PULSE_PARAM  ( 0x00u ) //!< Send reset pulse to FT81x core. The behaviour is the same as POR except that settings done through SPI commands will not be affected

//-----------------------------------------------------------------------------

#define FT8XX_COMMAND_Pos    ( 8 )
#define FT8XX_PARAMETER_Pos  ( 0 )

//! Oscillator source command enumerator
PACKENUM(eFT8XX_OscSource, uint16_t)
{
  FT8XX_INTERNAL_OSC = (CmdFT8XX_CLKINT << FT8XX_COMMAND_Pos) | (FT8XX_CLKINT_PARAM << FT8XX_PARAMETER_Pos), //!< Set the internal oscillator
  FT8XX_EXTERNAL_OSC = (CmdFT8XX_CLKEXT << FT8XX_COMMAND_Pos) | (FT8XX_CLKEXT_PARAM << FT8XX_PARAMETER_Pos), //!< Set the external oscillator
} UNPACKENUM(eFT8XX_OscSource);
CONTROL_ITEM_SIZE(eFT8XX_OscSource, 2);


//! Power mode command enumerator
PACKENUM(eFT8XX_PowerMode, uint16_t)
{
  FT8XX_POWER_ACTIVE  = (CmdFT8XX_ACTIVE  << FT8XX_COMMAND_Pos) | (FT8XX_ACTIVE_PARAM  << FT8XX_PARAMETER_Pos), //!< Set the device as active
  FT8XX_POWER_STANDBY = (CmdFT8XX_STANDBY << FT8XX_COMMAND_Pos) | (FT8XX_STANDBY_PARAM << FT8XX_PARAMETER_Pos), //!< Set the device as standby mode
  FT8XX_POWER_SLEEP   = (CmdFT8XX_SLEEP   << FT8XX_COMMAND_Pos) | (FT8XX_SLEEP_PARAM   << FT8XX_PARAMETER_Pos), //!< Set the device as sleep mode
  FT8XX_POWER_DOWN    = (CmdFT8XX_PWRDOWN << FT8XX_COMMAND_Pos) | (FT8XX_PWRDOWN_PARAM << FT8XX_PARAMETER_Pos), //!< Set the device as power-down mode
} UNPACKENUM(eFT8XX_PowerMode);
CONTROL_ITEM_SIZE(eFT8XX_PowerMode, 2);

#define FT8XX_COMMAND_GET(value)    ( (uint8_t)((value) >> FT8XX_COMMAND_Pos) )   //!< Get command from enum
#define FT8XX_PARAMETER_GET(value)  ( (uint8_t)((value) >> FT8XX_PARAMETER_Pos) ) //!< Get parameter from enum

//-----------------------------------------------------------------------------

//! Power Down ROMs Command Parameter
PACKITEM
typedef union __PACKED__ FT8XX_PD_ROMS_CmdParam
{
  uint8_t PD_ROMS;
  struct
  {
    uint8_t             : 3; //!< 0-2
    uint8_t ROM_J1BOOT  : 1; //!< 3   - Select power down of J1BOOT ROM: 1 = powers down ; 0 = powers up
    uint8_t ROM_JABOOT  : 1; //!< 4   - Select power down of JABOOT ROM: 1 = powers down ; 0 = powers up
    uint8_t ROM_SAMPLE  : 1; //!< 5   - Select power down of SAMPLE ROM: 1 = powers down ; 0 = powers up
    uint8_t ROM_RCOSATAN: 1; //!< 6   - Select power down of RCOSATAN ROM: 1 = powers down ; 0 = powers up
    uint8_t ROM_MAIN    : 1; //!< 7   - Select power down of MAIN ROM: 1 = powers down ; 0 = powers up
  } Bits;
} FT8XX_PD_ROMS_CmdParam;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_PD_ROMS_CmdParam, 1);

//! ROM power down selector command enumerator
typedef enum
{
  FT8XX_POWER_DOWN_ROM_J1BOOT   = 0x01, //!< Power down J1 microcode
  FT8XX_POWER_DOWN_ROM_JABOOT   = 0x02, //!< Power down JA microcode
  FT8XX_POWER_DOWN_ROM_SAMPLE   = 0x04, //!< Power down JA samples
  FT8XX_POWER_DOWN_ROM_RCOSATAN = 0x08, //!< Power down line slope table
  FT8XX_POWER_DOWN_ROM_MAIN     = 0x10, //!< Power down main graphics
  FT8XX_POWER_ON_ALL_ROMS       = 0x00, //!< Power on all ROMs (default)
} eFT8XX_ROMpower;

typedef eFT8XX_ROMpower setFT8XX_ROMpower; //!< Set of ROM power down (can be OR'ed)

/*! @note The enumerators of #eFT8XX_ROMpower above are the values to use in #FT8XX_Config.ROMsPowerState: they are NOT shifted, #FT8XX_POWER_DOWN_ROMS_SET() shifts them to the bits 3-7 of the PD_ROMS parameter.
 * The macros FT8XX_PD_ROMS_PARAM_xxx below are the bits of the PD_ROMS parameter itself (already shifted): do not mix the two groups
 */
#define FT8XX_POWER_DOWN_ROMS_Pos                3
#define FT8XX_POWER_DOWN_ROMS_Mask               (0x1Fu << FT8XX_POWER_DOWN_ROMS_Pos)
#define FT8XX_POWER_DOWN_ROMS_SET(value)         (((uint8_t)(value) << FT8XX_POWER_DOWN_ROMS_Pos) & FT8XX_POWER_DOWN_ROMS_Mask) //!< Set all the ROMs power down set
#define FT8XX_POWER_DOWN_ROMS_GET(value)         (((uint8_t)(value) & FT8XX_POWER_DOWN_ROMS_Mask) >> FT8XX_POWER_DOWN_ROMS_Pos) //!< Get all the ROMs power down set
#define FT8XX_PD_ROMS_PARAM_J1BOOT_DOWN          ((uint8_t)(0x1u << 3))                                 //!< Power down ROM J1BOOT
#define FT8XX_PD_ROMS_PARAM_J1BOOT_UP            ((uint8_t)(0x0u << 3))                                 //!< Power up ROM J1BOOT
#define FT8XX_PD_ROMS_PARAM_J1BOOT_GET(value)    ((uint8_t)(value) & FT8XX_PD_ROMS_PARAM_J1BOOT_DOWN)   //!< Get power state of ROM J1BOOT alone
#define FT8XX_PD_ROMS_PARAM_JABOOT_DOWN          ((uint8_t)(0x1u << 4))                                 //!< Power down ROM JABOOT
#define FT8XX_PD_ROMS_PARAM_JABOOT_UP            ((uint8_t)(0x0u << 4))                                 //!< Power up ROM JABOOT
#define FT8XX_PD_ROMS_PARAM_JABOOT_GET(value)    ((uint8_t)(value) & FT8XX_PD_ROMS_PARAM_JABOOT_DOWN)   //!< Get power state of ROM JABOOT alone
#define FT8XX_PD_ROMS_PARAM_SAMPLE_DOWN          ((uint8_t)(0x1u << 5))                                 //!< Power down ROM SAMPLE
#define FT8XX_PD_ROMS_PARAM_SAMPLE_UP            ((uint8_t)(0x0u << 5))                                 //!< Power up ROM SAMPLE
#define FT8XX_PD_ROMS_PARAM_SAMPLE_GET(value)    ((uint8_t)(value) & FT8XX_PD_ROMS_PARAM_SAMPLE_DOWN)   //!< Get power state of ROM SAMPLE alone
#define FT8XX_PD_ROMS_PARAM_RCOSATAN_DOWN        ((uint8_t)(0x1u << 6))                                 //!< Power down ROM RCOSATAN
#define FT8XX_PD_ROMS_PARAM_RCOSATAN_UP          ((uint8_t)(0x0u << 6))                                 //!< Power up ROM RCOSATAN
#define FT8XX_PD_ROMS_PARAM_RCOSATAN_GET(value)  ((uint8_t)(value) & FT8XX_PD_ROMS_PARAM_RCOSATAN_DOWN) //!< Get power state of ROM RCOSATAN alone
#define FT8XX_PD_ROMS_PARAM_MAIN_DOWN            ((uint8_t)(0x1u << 7))                                 //!< Power down ROM MAIN
#define FT8XX_PD_ROMS_PARAM_MAIN_UP              ((uint8_t)(0x0u << 7))                                 //!< Power up ROM MAIN
#define FT8XX_PD_ROMS_PARAM_MAIN_GET(value)      ((uint8_t)(value) & FT8XX_PD_ROMS_PARAM_MAIN_DOWN)     //!< Get power state of ROM MAIN alone
#define FT8XX_PD_ROMS_PARAM_Mask                 ( FT8XX_PD_ROMS_PARAM_J1BOOT_DOWN | FT8XX_PD_ROMS_PARAM_JABOOT_DOWN | FT8XX_PD_ROMS_PARAM_SAMPLE_DOWN | FT8XX_PD_ROMS_PARAM_RCOSATAN_DOWN | FT8XX_PD_ROMS_PARAM_MAIN_DOWN )

//-----------------------------------------------------------------------------

//! Clock Select Command Parameter (This command will only be effective when the PLL is stopped (SLEEP mode))
PACKITEM
typedef union __PACKED__ FT8XX_CLKSEL_CmdParam
{
  uint8_t CLKSEL;
  struct
  {
    uint8_t CLOCK_FREQ: 6; //!< 0-5 - Sets the clock frequency
    uint8_t PLL_RANGE : 2; //!< 6-7 - Sets the PLL range
  } Bits;
} FT8XX_CLKSEL_CmdParam;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_CLKSEL_CmdParam, 1);

//! System Clock frequency selector command enumerator
typedef enum
{
  FT8XX_FCLK_DEFAULT = 0x00,                //!< Set the FCLK to 60MHz with FT80X compatibility (default)
  FT8XX_FCLK_24MHz   = (2 << 0) | (0 << 6), //!< Set the FCLK to 24MHz
  FT8XX_FCLK_36MHz   = (3 << 0) | (0 << 6), //!< Set the FCLK to 36MHz
  FT8XX_FCLK_48MHz   = (4 << 0) | (1 << 6), //!< Set the FCLK to 48MHz
  FT8XX_FCLK_60MHz   = (5 << 0) | (1 << 6), //!< Set the FCLK to 60MHz
} eFT8XX_FclkFreq;

#define FT8XX_FCLK_PLL_MUL_Pos         0
#define FT8XX_FCLK_PLL_MUL_Mask        (0x3Fu << FT8XX_FCLK_PLL_MUL_Pos)
#define FT8XX_FCLK_PLL_MUL_SET(value)  (((uint8_t)(value) << FT8XX_FCLK_PLL_MUL_Pos) & FT8XX_FCLK_PLL_MUL_Mask) //!< Set the FCLK PLL multiplier
#define FT8XX_FCLK_PLL_MUL_GET(value)  (((uint8_t)(value) & FT8XX_FCLK_PLL_MUL_Mask) >> FT8XX_FCLK_PLL_MUL_Pos) //!< Get the FCLK PLL multiplier

//-----------------------------------------------------------------------------

/*! Pin driver strength Command Parameter
 * This will set the drive strength for various pins
 * For FT800/FT801 compatibility, by default those settings are from the GPIO registers. FT81x supports setting the drive strength via SPI command instead.
 * When PINDRIVE for a pin from the SPI command is not updated, the drive strength will be determined by its corresponding GPIO register bits, if they exist.
 * If they don't exist, a hard coded setting is used. Please refer to table 4-20 in §4.8.5 for default values.
 * When PINDRIVE for a pin from the SPI command is updated, it will override the corresponding setting in the GPIO register bits.
 */
PACKITEM
typedef union __PACKED__ FT8XX_PINDRIVE_CmdParam
{
  uint8_t PINDRIVE;
  struct
  {
    uint8_t STRENGTH: 2; //!< 0-1 - Drive Strength
    uint8_t PINGROUP: 6; //!< 2-7 - Pin / Pin Group
  } Bits;
} FT8XX_PINDRIVE_CmdParam;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_PINDRIVE_CmdParam, 1);

//! Pin drive strength command enumerator
typedef enum
{
  FT8XX_PINDRIVE_STRENGTH_5mA  = 0x0, //!< Pin drive strength 5mA
  FT8XX_PINDRIVE_STRENGTH_10mA = 0x1, //!< Pin drive strength 10mA
  FT8XX_PINDRIVE_STRENGTH_15mA = 0x2, //!< Pin drive strength 15mA
  FT8XX_PINDRIVE_STRENGTH_20mA = 0x3, //!< Pin drive strength 20mA
} eFT8XX_PinDriveStrength;

#define FT8XX_PINDRIVE_STRENGTH_Pos         0
#define FT8XX_PINDRIVE_STRENGTH_Mask        (0x3u << FT8XX_PINDRIVE_STRENGTH_Pos)
#define FT8XX_PINDRIVE_STRENGTH_SET(value)  (((uint8_t)(value) << FT8XX_PINDRIVE_STRENGTH_Pos) & FT8XX_PINDRIVE_STRENGTH_Mask) //!< Set the drive strength

/*! Pin selector command enumerator
 * @note GPIO0 shares the same pin as SPI IO2 and GPIO1 with SPI IO3. When SPI is set in Quad mode, IO2 and IO3 will inherit the drive strength set in GROUP 13h; otherwise GPIO0 and GPIO1 will inherit the drive strength from GROUP 00h and 01h respectively.
 */
typedef enum
{
  FT8XX_PIN_GPIO0      = 0x00, //!< Select pin GPIO0
  FT8XX_PIN_GPIO1      = 0x01, //!< Select pin GPIO1
  FT8XX_PIN_GPIO2      = 0x02, //!< Select pin GPIO2
  FT8XX_PIN_GPIO3      = 0x03, //!< Select pin GPIO3
  FT8XX_PIN_DISP       = 0x08, //!< Select pin DISP
  FT8XX_PIN_DE         = 0x09, //!< Select pin DE
  FT8XX_PIN_VSYNCHSYNC = 0x0A, //!< Select pin VSYNC and HSYNC
  FT8XX_PIN_PCLK       = 0x0B, //!< Select pin PCLK
  FT8XX_PIN_BACKLIGHT  = 0x0C, //!< Select pin BACKLIGHT
  FT8XX_PIN_RxGxBx     = 0x0D, //!< Select pin R[7:0], G[7:0], B[7:0]
  FT8XX_PIN_AUDIO_L    = 0x0E, //!< Select pin AUDIO_L
  FT8XX_PIN_INT_N      = 0x0F, //!< Select pin INT_N
  FT8XX_PIN_CTP_RST_N  = 0x10, //!< Select pin CTP_RST_N
  FT8XX_PIN_CTP_SCL    = 0x11, //!< Select pin CTP_SCL
  FT8XX_PIN_CTP_SDA    = 0x12, //!< Select pin CTP_SDA
  FT8XX_PIN_SPI        = 0x13, //!< Select pin SPI MISO/MOSI/IO2/IO3
  FT8XX_PIN_Count            , // Pin count, KEEP LAST
} eFT8XX_PinSelect;

#define FT8XX_PIN_SELECT_Pos         2
#define FT8XX_PIN_SELECT_Mask        (0x3Fu << FT8XX_PIN_SELECT_Pos)
#define FT8XX_PIN_SELECT_SET(value)  (((uint8_t)(value) << FT8XX_PIN_SELECT_Pos) & FT8XX_PIN_SELECT_Mask) //!< Set the pin select

/*! @brief Set drive strength for a specific pin
 * @param[in] pin    Pin selector from eFT8XX_PinSelect
 * @param[in] strength  Drive strength from eFT8XX_PinDriveStrength
 * @return A uint64_t bitmask with the strength + "touched" flag at the correct position
 */
#define FT8XX_SET_PIN_STRENGTH(pin, strength)  ( ((((uint64_t)(strength) << 1ull) | 1ull) << ((uint64_t)(pin) * 3ull)) )

//-----------------------------------------------------------------------------

#define FT8XX_SET_PIN_5mA(pin)   FT8XX_SET_PIN_STRENGTH((pin), FT8XX_PINDRIVE_STRENGTH_5mA)
#define FT8XX_SET_PIN_10mA(pin)  FT8XX_SET_PIN_STRENGTH((pin), FT8XX_PINDRIVE_STRENGTH_10mA)
#define FT8XX_SET_PIN_15mA(pin)  FT8XX_SET_PIN_STRENGTH((pin), FT8XX_PINDRIVE_STRENGTH_15mA)
#define FT8XX_SET_PIN_20mA(pin)  FT8XX_SET_PIN_STRENGTH((pin), FT8XX_PINDRIVE_STRENGTH_20mA)

#define FT8XX_SET_DEFAULT_PIN_GPIO0_STRENGTH       FT8XX_SET_PIN_5mA(FT8XX_PIN_GPIO0)      //!< Set pin GPIO0 to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_GPIO1_STRENGTH       FT8XX_SET_PIN_5mA(FT8XX_PIN_GPIO1)      //!< Set pin GPIO1 to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_GPIO2_STRENGTH       FT8XX_SET_PIN_5mA(FT8XX_PIN_GPIO2)      //!< Set pin GPIO2 to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_GPIO3_STRENGTH       FT8XX_SET_PIN_5mA(FT8XX_PIN_GPIO3)      //!< Set pin GPIO3 to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_DISP_STRENGTH        FT8XX_SET_PIN_5mA(FT8XX_PIN_DISP)       //!< Set pin DISP to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_DE_STRENGTH          FT8XX_SET_PIN_5mA(FT8XX_PIN_DE)         //!< Set pin DE to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_VSYNCHSYNC_STRENGTH  FT8XX_SET_PIN_5mA(FT8XX_PIN_VSYNCHSYNC) //!< Set pin VSYNCHSYNC to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_PCLK_STRENGTH        FT8XX_SET_PIN_5mA(FT8XX_PIN_PCLK)       //!< Set pin PCLK to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_BACKLIGHT_STRENGTH   FT8XX_SET_PIN_5mA(FT8XX_PIN_BACKLIGHT)  //!< Set pin BACKLIGHT to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_RxGxBx_STRENGTH      FT8XX_SET_PIN_5mA(FT8XX_PIN_RxGxBx)     //!< Set pin R[7:0], G[7:0], B[7:0] to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_AUDIO_L_STRENGTH     FT8XX_SET_PIN_20mA(FT8XX_PIN_AUDIO_L)   //!< Set pin AUDIO_L to 20mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_INT_N_STRENGTH       FT8XX_SET_PIN_5mA(FT8XX_PIN_INT_N)      //!< Set pin INT_N to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_CTP_RST_N_STRENGTH   FT8XX_SET_PIN_5mA(FT8XX_PIN_CTP_RST_N)  //!< Set pin RST_N to 5mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_CTP_SCL_STRENGTH     FT8XX_SET_PIN_20mA(FT8XX_PIN_CTP_SCL)   //!< Set pin CTP_SCL to 20mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_CTP_SDA_STRENGTH     FT8XX_SET_PIN_20mA(FT8XX_PIN_CTP_SDA)   //!< Set pin CTP_SDA to 20mA (See table 4-20 in §4.8.5)
#define FT8XX_SET_DEFAULT_PIN_SPI_STRENGTH         FT8XX_SET_PIN_5mA(FT8XX_PIN_SPI)        //!< Set pin SPI MISO/MOSI/IO2/IO3 to 5mA (See table 4-20 in §4.8.5)

#define FT8XX_SET_PIN_STRENGTH_UNTOUCHED_MASK  ( 0xEDB6DB6DB6DB6DB6ull )
#define FT8XX_SET_PINS_DEFAULT_STRENGTH        ( (FT8XX_SET_DEFAULT_PIN_GPIO0_STRENGTH      | FT8XX_SET_DEFAULT_PIN_GPIO1_STRENGTH   | FT8XX_SET_DEFAULT_PIN_GPIO2_STRENGTH     \
                                                | FT8XX_SET_DEFAULT_PIN_GPIO3_STRENGTH      | FT8XX_SET_DEFAULT_PIN_DISP_STRENGTH    | FT8XX_SET_DEFAULT_PIN_DE_STRENGTH        \
                                                | FT8XX_SET_DEFAULT_PIN_VSYNCHSYNC_STRENGTH | FT8XX_SET_DEFAULT_PIN_PCLK_STRENGTH    | FT8XX_SET_DEFAULT_PIN_BACKLIGHT_STRENGTH \
                                                | FT8XX_SET_DEFAULT_PIN_RxGxBx_STRENGTH     | FT8XX_SET_DEFAULT_PIN_AUDIO_L_STRENGTH | FT8XX_SET_DEFAULT_PIN_INT_N_STRENGTH     \
                                                | FT8XX_SET_DEFAULT_PIN_CTP_RST_N_STRENGTH  | FT8XX_SET_DEFAULT_PIN_CTP_SCL_STRENGTH | FT8XX_SET_DEFAULT_PIN_CTP_SDA_STRENGTH   \
                                                | FT8XX_SET_DEFAULT_PIN_SPI_STRENGTH) & FT8XX_SET_PIN_STRENGTH_UNTOUCHED_MASK )

typedef uint64_t setFT8XX_PinDriveStrength; //!< Set of pin drive strength (can be OR'ed)

//-----------------------------------------------------------------------------

/*! Pin state at power down Command Parameter
 * During power down, all output and in/out pins will not be driven. Please refer to table 4-20 in §4.8.5 for their default power down state.
 * These settings will only be effective during power down and will not affect normal operations.
 * Also note that these configuration bits are sticky and, unlike other configuration bits, will not reset to default values upon exiting power down. Only POR will reset them.
 */
PACKITEM
typedef union __PACKED__ FT8XX_PINPDSTATE_Command
{
  uint8_t PINPDSTATE;
  struct
  {
    uint8_t STATE   : 2; //!< 0-1 - Pin state at power down
    uint8_t PINGROUP: 6; //!< 2-7 - Pin / Pin Group
  } Bits;
} FT8XX_PINPDSTATE_Command;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_PINPDSTATE_Command, 1);

//! Pin power down state command enumerator
typedef enum
{
  FT8XX_PINPDSTATE_FLOAT     = 0x0, //!< Pin left float at power down
  FT8XX_PINPDSTATE_PULL_DOWN = 0x1, //!< Pin left pull-down at power down
  FT8XX_PINPDSTATE_PULL_UP   = 0x2, //!< Pin left pull-up at power down
} eFT8XX_PinPowerDownState;

#define FT8XX_PINPDSTATE_STATE_Pos         0
#define FT8XX_PINPDSTATE_STATE_Mask        (0x3u << FT8XX_PINPDSTATE_STATE_Pos)
#define FT8XX_PINPDSTATE_STATE_SET(value)  (((uint8_t)(value) << FT8XX_PINPDSTATE_STATE_Pos) & FT8XX_PINPDSTATE_STATE_Mask) //!< Set the power down state

//-----------------------------------------------------------------------------

#define FT8XX_PD_PIN_GPIO0_FLOAT           ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO0 * 3ull)) ) //!< Leave pin GPIO0 floating at power down
#define FT8XX_PD_PIN_GPIO0_PULL_DOWN       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO0 * 3ull)) ) //!< Leave pin GPIO0 pulled-down at power down
#define FT8XX_PD_PIN_GPIO0_PULL_UP         ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO0 * 3ull)) ) //!< Leave pin GPIO0 pulled-up at power down
#define FT8XX_PD_PIN_GPIO0_DEFAULT_STATE  ( FT8XX_PD_PIN_GPIO0_FLOAT ) //!< Leave pin GPIO0 floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_GPIO1_FLOAT           ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO1 * 3ull)) ) //!< Leave pin GPIO1 floating at power down
#define FT8XX_PD_PIN_GPIO1_PULL_DOWN       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO1 * 3ull)) ) //!< Leave pin GPIO1 pulled-down at power down
#define FT8XX_PD_PIN_GPIO1_PULL_UP         ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO1 * 3ull)) ) //!< Leave pin GPIO1 pulled-up at power down
#define FT8XX_PD_PIN_GPIO1_DEFAULT_STATE  ( FT8XX_PD_PIN_GPIO1_FLOAT ) //!< Leave pin GPIO1 floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_GPIO2_FLOAT           ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO2 * 3ull)) ) //!< Leave pin GPIO2 floating at power down
#define FT8XX_PD_PIN_GPIO2_PULL_DOWN       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO2 * 3ull)) ) //!< Leave pin GPIO2 pulled-down at power down
#define FT8XX_PD_PIN_GPIO2_PULL_UP         ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO2 * 3ull)) ) //!< Leave pin GPIO2 pulled-up at power down
#define FT8XX_PD_PIN_GPIO2_DEFAULT_STATE  ( FT8XX_PD_PIN_GPIO2_FLOAT ) //!< Leave pin GPIO2 floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_GPIO3_FLOAT           ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO3 * 3ull)) ) //!< Leave pin GPIO3 floating at power down
#define FT8XX_PD_PIN_GPIO3_PULL_DOWN       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO3 * 3ull)) ) //!< Leave pin GPIO3 pulled-down at power down
#define FT8XX_PD_PIN_GPIO3_PULL_UP         ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_GPIO3 * 3ull)) ) //!< Leave pin GPIO3 pulled-up at power down
#define FT8XX_PD_PIN_GPIO3_DEFAULT_STATE  ( FT8XX_PD_PIN_GPIO3_FLOAT ) //!< Leave pin GPIO3 floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_DISP_FLOAT            ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_DISP * 3ull)) ) //!< Leave pin DISP floating at power down
#define FT8XX_PD_PIN_DISP_PULL_DOWN        ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_DISP * 3ull)) ) //!< Leave pin DISP pulled-down at power down
#define FT8XX_PD_PIN_DISP_PULL_UP          ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_DISP * 3ull)) ) //!< Leave pin DISP pulled-up at power down
#define FT8XX_PD_PIN_DISP_DEFAULT_STATE  ( FT8XX_PD_PIN_DISP_PULL_DOWN ) //!< Leave pin DISP pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_DE_FLOAT              ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_DE * 3ull)) ) //!< Leave pin DE floating at power down
#define FT8XX_PD_PIN_DE_PULL_DOWN          ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_DE * 3ull)) ) //!< Leave pin DE pulled-down at power down
#define FT8XX_PD_PIN_DE_PULL_UP            ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_DE * 3ull)) ) //!< Leave pin DE pulled-up at power down
#define FT8XX_PD_PIN_DE_DEFAULT_STATE  ( FT8XX_PD_PIN_DE_PULL_DOWN ) //!< Leave pin DE pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_VSYNCHSYNC_FLOAT      ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_VSYNCHSYNC * 3ull)) ) //!< Leave pin VSYNC and HSYNC floating at power down
#define FT8XX_PD_PIN_VSYNCHSYNC_PULL_DOWN  ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_VSYNCHSYNC * 3ull)) ) //!< Leave pin VSYNC and HSYNC pulled-down at power down
#define FT8XX_PD_PIN_VSYNCHSYNC_PULL_UP    ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_VSYNCHSYNC * 3ull)) ) //!< Leave pin VSYNC and HSYNC pulled-up at power down
#define FT8XX_PD_PIN_VSYNCHSYNC_DEFAULT_STATE  ( FT8XX_PD_PIN_VSYNCHSYNC_PULL_DOWN ) //!< Leave pin VSYNC and HSYNC pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_PCLK_FLOAT            ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_PCLK * 3ull)) ) //!< Leave pin PCLK floating at power down
#define FT8XX_PD_PIN_PCLK_PULL_DOWN        ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_PCLK * 3ull)) ) //!< Leave pin PCLK pulled-down at power down
#define FT8XX_PD_PIN_PCLK_PULL_UP          ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_PCLK * 3ull)) ) //!< Leave pin PCLK pulled-up at power down
#define FT8XX_PD_PIN_PCLK_DEFAULT_STATE  ( FT8XX_PD_PIN_PCLK_PULL_DOWN ) //!< Leave pin PCLK pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_BACKLIGHT_FLOAT       ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_BACKLIGHT * 3ull)) ) //!< Leave pin BACKLIGHT floating at power down
#define FT8XX_PD_PIN_BACKLIGHT_PULL_DOWN   ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_BACKLIGHT * 3ull)) ) //!< Leave pin BACKLIGHT pulled-down at power down
#define FT8XX_PD_PIN_BACKLIGHT_PULL_UP     ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_BACKLIGHT * 3ull)) ) //!< Leave pin BACKLIGHT pulled-up at power down
#define FT8XX_PD_PIN_BACKLIGHT_DEFAULT_STATE  ( FT8XX_PD_PIN_BACKLIGHT_PULL_DOWN ) //!< Leave pin BACKLIGHT pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_RxGxBx_FLOAT          ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_RxGxBx * 3ull)) ) //!< Leave pin R[7:0], G[7:0], B[7:0] floating at power down
#define FT8XX_PD_PIN_RxGxBx_PULL_DOWN      ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_RxGxBx * 3ull)) ) //!< Leave pin R[7:0], G[7:0], B[7:0] pulled-down at power down
#define FT8XX_PD_PIN_RxGxBx_PULL_UP        ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_RxGxBx * 3ull)) ) //!< Leave pin R[7:0], G[7:0], B[7:0] pulled-up at power down
#define FT8XX_PD_PIN_RxGxBx_DEFAULT_STATE  ( FT8XX_PD_PIN_RxGxBx_PULL_DOWN ) //!< Leave pin R[7:0], G[7:0], B[7:0] pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_AUDIO_L_FLOAT         ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_AUDIO_L * 3ull)) ) //!< Leave pin AUDIO_L floating at power down
#define FT8XX_PD_PIN_AUDIO_L_PULL_DOWN     ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_AUDIO_L * 3ull)) ) //!< Leave pin AUDIO_L pulled-down at power down
#define FT8XX_PD_PIN_AUDIO_L_PULL_UP       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_AUDIO_L * 3ull)) ) //!< Leave pin AUDIO_L pulled-up at power down
#define FT8XX_PD_PIN_AUDIO_L_DEFAULT_STATE  ( FT8XX_PD_PIN_AUDIO_L_PULL_DOWN ) //!< Leave pin AUDIO_L pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_INT_N_FLOAT           ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_INT_N * 3ull)) ) //!< Leave pin INT_N floating at power down
#define FT8XX_PD_PIN_INT_N_PULL_DOWN       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_INT_N * 3ull)) ) //!< Leave pin INT_N pulled-down at power down
#define FT8XX_PD_PIN_INT_N_PULL_UP         ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_INT_N * 3ull)) ) //!< Leave pin INT_N pulled-up at power down
#define FT8XX_PD_PIN_INT_N_DEFAULT_STATE  ( FT8XX_PD_PIN_INT_N_FLOAT ) //!< Leave pin INT_N floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_CTP_RST_N_FLOAT       ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_RST_N * 3ull)) ) //!< Leave pin RST_N floating at power down
#define FT8XX_PD_PIN_CTP_RST_N_PULL_DOWN   ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_RST_N * 3ull)) ) //!< Leave pin RST_N pulled-down at power down
#define FT8XX_PD_PIN_CTP_RST_N_PULL_UP     ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_RST_N * 3ull)) ) //!< Leave pin RST_N pulled-up at power down
#define FT8XX_PD_PIN_CTP_RST_N_DEFAULT_STATE  ( FT8XX_PD_PIN_CTP_RST_N_PULL_DOWN ) //!< Leave pin RST_N pulled-down at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_CTP_SCL_FLOAT         ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_CTP_SCL * 3ull)) ) //!< Leave pin CTP_SCL floating at power down
#define FT8XX_PD_PIN_CTP_SCL_PULL_DOWN     ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_CTP_SCL * 3ull)) ) //!< Leave pin CTP_SCL pulled-down at power down
#define FT8XX_PD_PIN_CTP_SCL_PULL_UP       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_CTP_SCL * 3ull)) ) //!< Leave pin CTP_SCL pulled-up at power down
#define FT8XX_PD_PIN_CTP_SCL_DEFAULT_STATE  ( FT8XX_PD_PIN_CTP_SCL_FLOAT ) //!< Leave pin CTP_SCL floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_CTP_SDA_FLOAT         ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_CTP_SDA * 3ull)) ) //!< Leave pin CTP_SDA floating at power down
#define FT8XX_PD_PIN_CTP_SDA_PULL_DOWN     ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_CTP_SDA * 3ull)) ) //!< Leave pin CTP_SDA pulled-down at power down
#define FT8XX_PD_PIN_CTP_SDA_PULL_UP       ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_CTP_SDA * 3ull)) ) //!< Leave pin CTP_SDA pulled-up at power down
#define FT8XX_PD_PIN_CTP_SDA_DEFAULT_STATE  ( FT8XX_PD_PIN_CTP_SDA_FLOAT ) //!< Leave pin CTP_SDA floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_SPI_FLOAT             ( ((((uint64_t)FT8XX_PINPDSTATE_FLOAT     << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_SPI * 3ull)) ) //!< Leave pin SPI MISO/MOSI/IO2/IO3 floating at power down
#define FT8XX_PD_PIN_SPI_PULL_DOWN         ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_DOWN << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_SPI * 3ull)) ) //!< Leave pin SPI MISO/MOSI/IO2/IO3 pulled-down at power down
#define FT8XX_PD_PIN_SPI_PULL_UP           ( ((((uint64_t)FT8XX_PINPDSTATE_PULL_UP   << 1ull) | 1ull) << ((uint64_t)FT8XX_PIN_SPI * 3ull)) ) //!< Leave pin SPI MISO/MOSI/IO2/IO3 pulled-up at power down
#define FT8XX_PD_PIN_SPI_DEFAULT_STATE  ( FT8XX_PD_PIN_SPI_FLOAT ) //!< Leave pin SPI MISO/MOSI/IO2/IO3 floating at power down (See table 4-20 in §4.8.5)

#define FT8XX_PD_PIN_DEFAULT_STATE_UNTOUCHED_MASK  ( 0xEDB6DB6DB6DB6DB6ull )
#define FT8XX_SET_PINS_DEFAULT_STATE       ( (FT8XX_PD_PIN_GPIO0_DEFAULT_STATE      | FT8XX_PD_PIN_GPIO1_DEFAULT_STATE   | FT8XX_PD_PIN_GPIO2_DEFAULT_STATE     \
                                            | FT8XX_PD_PIN_GPIO3_DEFAULT_STATE      | FT8XX_PD_PIN_DISP_DEFAULT_STATE    | FT8XX_PD_PIN_DE_DEFAULT_STATE        \
                                            | FT8XX_PD_PIN_VSYNCHSYNC_DEFAULT_STATE | FT8XX_PD_PIN_PCLK_DEFAULT_STATE    | FT8XX_PD_PIN_BACKLIGHT_DEFAULT_STATE \
                                            | FT8XX_PD_PIN_RxGxBx_DEFAULT_STATE     | FT8XX_PD_PIN_AUDIO_L_DEFAULT_STATE | FT8XX_PD_PIN_INT_N_DEFAULT_STATE     \
                                            | FT8XX_PD_PIN_CTP_RST_N_DEFAULT_STATE  | FT8XX_PD_PIN_CTP_SCL_DEFAULT_STATE | FT8XX_PD_PIN_CTP_SDA_DEFAULT_STATE   \
                                            | FT8XX_PD_PIN_SPI_DEFAULT_STATE) & FT8XX_PD_PIN_DEFAULT_STATE_UNTOUCHED_MASK )

typedef uint64_t setFT8XX_PinPowerDownState; //!< Set of pin power down state (can be OR'ed)

//-----------------------------------------------------------------------------



//********************************************************************************************************************
// FT8XX Register list
//********************************************************************************************************************

#define FT8XX_REG_BITS_Pos          ( 32 - 8 )
#define FT8XX_REG_BITS_Mask         (0x1Ful << FT8XX_REG_BITS_Pos)
#define FT8XX_REG_BITS(bits)        ( ((((uint32_t)(bits) + 7) >> 3) << FT8XX_REG_BITS_Pos) & FT8XX_REG_BITS_Mask ) | //!< Add byte count of the register from the bit value on the upper byte
#define FT8XX_REG_BYTES_GET(value)  (size_t)(((uint32_t)(value) & FT8XX_REG_BITS_Mask) >> FT8XX_REG_BITS_Pos)         //!< Get the dummy bytes count on read

//-----------------------------------------------------------------------------

//! FT8XX registers list. The addresses and the register sizes are the ones of the FT810 to FT813 (FT81X memory map, the reference of the driver): the FT800/FT801 addresses are obtained by a translation (see FT80X.c)
PACKENUM(eFT8XX_Registers, uint32_t)
{
  // Memory map
  RamFT8XX_RAM_G_StartAddress         = 0x000000ul, //!< General purpose graphics RAM start
  RamFT8XX_RAM_G_EndAddress           = 0x0FFFFFul, //!< General purpose graphics RAM end
  RomFT8XX_ROM_FONT_StartAddress      = 0x1E0000ul, //!< Font table and bitmap start
  RomFT8XX_ROM_FONT_EndAddress        = 0x2FFFFBul, //!< Font table and bitmap end
  RomFT8XX_ROM_FONT_ADDR_StartAddress = 0x2FFFFCul, //!< Font table pointer address start
  RomFT8XX_ROM_FONT_ADDR_EndAddress   = 0x2FFFFFul, //!< Font table pointer address end
  RamFT8XX_RAM_DL_StartAddress        = 0x300000ul, //!< Display List RAM start
  RamFT8XX_RAM_DL_EndAddress          = 0x301FFFul, //!< Display List RAM end
  RamFT8XX_RAM_REG_StartAddress       = 0x302000ul, //!< Registers start
  RamFT8XX_RAM_REG_EndAddress         = 0x302FFFul, //!< Registers end
  RamFT8XX_RAM_CMD_StartAddress       = 0x308000ul, //!< Command buffer start
  RamFT8XX_RAM_CMD_EndAddress         = 0x308FFFul, //!< Command buffer end
  RamFT8XX_SPECIAL_REG_StartAddress   = 0x309000ul, //!< Special registers start (REG_TRACKER, REG_MEDIAFIFO_xxx: offset 0x7000 from RAM_REG)
  RamFT8XX_SPECIAL_REG_EndAddress     = 0x309FFFul, //!< Special registers end

  // FT8XX registers
                                                                   // 0x000000 to 0x0BFFFC: Reserved
  RamFT81X_CHIP_ID               = FT8XX_REG_BITS( 32) 0x0C0000ul, //!< Chip ID location. The Chip ID location can be over-written by software
                                                                   // 0x0C0004 to 0x102568: Reserved
  RegFT8XX_REG_TRIM_             = FT8XX_REG_BITS( 32) 0x10256Cul, //!< [Miscellaneous engine] Trim internal clock
                                                                   // 0x102570 to 0x301FFC: Reserved
  RegFT8XX_REG_ID                = FT8XX_REG_BITS(  8) 0x302000ul, //!< [Miscellaneous engine] Identification register, always reads as 0x7C
  RegFT8XX_REG_FRAMES            = FT8XX_REG_BITS( 32) 0x302004ul, //!< [Miscellaneous engine] Frame counter, since reset
  RegFT8XX_REG_CLOCK             = FT8XX_REG_BITS( 32) 0x302008ul, //!< [Miscellaneous engine] Clock cycles, since reset
  RegFT8XX_REG_FREQUENCY         = FT8XX_REG_BITS( 28) 0x30200Cul, //!< [Miscellaneous engine] Main clock frequency (Hz)
  RegFT8XX_REG_RENDERMODE        = FT8XX_REG_BITS(  1) 0x302010ul, //!< Rendering mode: 0 = normal, 1 = singleline
  RegFT8XX_REG_SNAPY             = FT8XX_REG_BITS( 11) 0x302014ul, //!< Scanline select for RENDERMODE 1
  RegFT8XX_REG_SNAPSHOT          = FT8XX_REG_BITS(  1) 0x302018ul, //!< Trigger for RENDERMODE 1
  RegFT8XX_REG_SNAPFORMAT        = FT8XX_REG_BITS(  6) 0x30201Cul, //!< Pixel format for scanline readout
  RegFT8XX_REG_CPURESET          = FT8XX_REG_BITS(  3) 0x302020ul, //!< [Miscellaneous engine] Graphics, audio and touch engines reset control
  RegFT8XX_REG_TAP_CRC           = FT8XX_REG_BITS( 32) 0x302024ul, //!< Live video tap crc. Frame CRC is computed every DL SWAP
  RegFT8XX_REG_TAP_MASK          = FT8XX_REG_BITS( 32) 0x302028ul, //!< Live video tap mask
  RegFT8XX_REG_HCYCLE            = FT8XX_REG_BITS( 12) 0x30202Cul, //!< [Graphic engine] Horizontal total cycle count
  RegFT8XX_REG_HOFFSET           = FT8XX_REG_BITS( 12) 0x302030ul, //!< [Graphic engine] Horizontal display start offset
  RegFT8XX_REG_HSIZE             = FT8XX_REG_BITS( 12) 0x302034ul, //!< [Graphic engine] Horizontal display pixel count
  RegFT8XX_REG_HSYNC0            = FT8XX_REG_BITS( 12) 0x302038ul, //!< [Graphic engine] Horizontal sync fall offset
  RegFT8XX_REG_HSYNC1            = FT8XX_REG_BITS( 12) 0x30203Cul, //!< [Graphic engine] Horizontal sync rise offset
  RegFT8XX_REG_VCYCLE            = FT8XX_REG_BITS( 12) 0x302040ul, //!< [Graphic engine] Vertical total cycle count
  RegFT8XX_REG_VOFFSET           = FT8XX_REG_BITS( 12) 0x302044ul, //!< [Graphic engine] Vertical display start offset
  RegFT8XX_REG_VSIZE             = FT8XX_REG_BITS( 12) 0x302048ul, //!< [Graphic engine] Vertical display line count
  RegFT8XX_REG_VSYNC0            = FT8XX_REG_BITS( 10) 0x30204Cul, //!< [Graphic engine] Vertical sync fall offset
  RegFT8XX_REG_VSYNC1            = FT8XX_REG_BITS( 10) 0x302050ul, //!< [Graphic engine] Vertical sync rise offset
  RegFT8XX_REG_DLSWAP            = FT8XX_REG_BITS(  2) 0x302054ul, //!< [Graphic engine] Display list swap control
  RegFT8XX_REG_ROTATE            = FT8XX_REG_BITS(  3) 0x302058ul, //!< [Graphic engine] Screen rotation control
  RegFT8XX_REG_OUTBITS           = FT8XX_REG_BITS(  9) 0x30205Cul, //!< [Graphic engine] Output bit resolution, 3 bits each for R/G/B
  RegFT8XX_REG_DITHER            = FT8XX_REG_BITS(  1) 0x302060ul, //!< [Graphic engine] Output dither enable
  RegFT8XX_REG_SWIZZLE           = FT8XX_REG_BITS(  4) 0x302064ul, //!< [Graphic engine] Output RGB signal swizzle
  RegFT8XX_REG_CSPREAD           = FT8XX_REG_BITS(  1) 0x302068ul, //!< [Graphic engine] Output clock spreading enable
  RegFT8XX_REG_PCLK_POL          = FT8XX_REG_BITS(  1) 0x30206Cul, //!< [Graphic engine] PCLK polarity
  RegFT8XX_REG_PCLK              = FT8XX_REG_BITS(  8) 0x302070ul, //!< [Graphic engine] PCLK frequency divider, 0 = disable
  RegFT8XX_REG_TAG_X             = FT8XX_REG_BITS( 11) 0x302074ul, //!< [Graphic engine] Tag query X coordinate
  RegFT8XX_REG_TAG_Y             = FT8XX_REG_BITS( 11) 0x302078ul, //!< [Graphic engine] Tag query Y coordinate
  RegFT8XX_REG_TAG               = FT8XX_REG_BITS(  8) 0x30207Cul, //!< [Graphic engine] Tag query result
  RegFT8XX_REG_VOL_PB            = FT8XX_REG_BITS(  8) 0x302080ul, //!< [Audio engine] Volume for playback
  RegFT8XX_REG_VOL_SOUND         = FT8XX_REG_BITS(  8) 0x302084ul, //!< [Audio engine] Volume for synthesizer sound
  RegFT8XX_REG_SOUND             = FT8XX_REG_BITS( 16) 0x302088ul, //!< [Audio engine] Sound effect select
  RegFT8XX_REG_PLAY              = FT8XX_REG_BITS(  1) 0x30208Cul, //!< [Audio engine] Start effect playback
  RegFT8XX_REG_GPIO_DIR          = FT8XX_REG_BITS(  8) 0x302090ul, //!< [Miscellaneous engine] Legacy GPIO pin direction
  RegFT8XX_REG_GPIO              = FT8XX_REG_BITS(  8) 0x302094ul, //!< [Miscellaneous engine] Legacy GPIO read/write
  RegFT8XX_REG_GPIOX_DIR         = FT8XX_REG_BITS( 16) 0x302098ul, //!< [Miscellaneous engine] Extended GPIO pin direction
  RegFT8XX_REG_GPIOX             = FT8XX_REG_BITS( 16) 0x30209Cul, //!< [Miscellaneous engine] Extended GPIO read/write
                                                                   // 0x3020E0 to 0x3020F4: Reserved
  RegFT8XX_REG_INT_FLAGS         = FT8XX_REG_BITS(  8) 0x3020A8ul, //!< [Miscellaneous engine] Interrupt flags, clear by read
  RegFT8XX_REG_INT_EN            = FT8XX_REG_BITS(  1) 0x3020ACul, //!< [Miscellaneous engine] Global interrupt enable
  RegFT8XX_REG_INT_MASK          = FT8XX_REG_BITS(  8) 0x3020B0ul, //!< [Miscellaneous engine] Individual interrupt enable
  RegFT8XX_REG_PLAYBACK_START    = FT8XX_REG_BITS( 20) 0x3020B4ul, //!< [Audio engine] Audio playback RAM start address
  RegFT8XX_REG_PLAYBACK_LENGTH   = FT8XX_REG_BITS( 20) 0x3020B8ul, //!< [Audio engine] Audio playback sample length (bytes)
  RegFT8XX_REG_PLAYBACK_READPTR  = FT8XX_REG_BITS( 20) 0x3020BCul, //!< [Audio engine] Audio playback current read pointer
  RegFT8XX_REG_PLAYBACK_FREQ     = FT8XX_REG_BITS( 16) 0x3020C0ul, //!< [Audio engine] Audio playback sampling frequency (Hz)
  RegFT8XX_REG_PLAYBACK_FORMAT   = FT8XX_REG_BITS(  2) 0x3020C4ul, //!< [Audio engine] Audio playback format
  RegFT8XX_REG_PLAYBACK_LOOP     = FT8XX_REG_BITS(  1) 0x3020C8ul, //!< [Audio engine] Audio playback loop enable
  RegFT8XX_REG_PLAYBACK_PLAY     = FT8XX_REG_BITS(  1) 0x3020CCul, //!< [Audio engine] Start audio playback
  RegFT8XX_REG_PWM_HZ            = FT8XX_REG_BITS( 14) 0x3020D0ul, //!< [Miscellaneous engine] BACKLIGHT PWM output frequency (Hz)
  RegFT8XX_REG_PWM_DUTY          = FT8XX_REG_BITS(  8) 0x3020D4ul, //!< [Miscellaneous engine] BACKLIGHT PWM output duty cycle
  RegFT8XX_REG_MACRO_0           = FT8XX_REG_BITS( 32) 0x3020D8ul, //!< Display list macro command 0
  RegFT8XX_REG_MACRO_1           = FT8XX_REG_BITS( 32) 0x3020DCul, //!< Display list macro command 1
  RegFT8XX_REG_CMD_READ          = FT8XX_REG_BITS( 12) 0x3020F8ul, //!< [Co-processor engine] Command buffer read pointer
  RegFT8XX_REG_CMD_WRITE         = FT8XX_REG_BITS( 12) 0x3020FCul, //!< [Co-processor engine] Command buffer write pointer
  RegFT8XX_REG_CMD_DL            = FT8XX_REG_BITS( 13) 0x302100ul, //!< [Co-processor engine] Command display list offset
  RegFT8XX_REG_TOUCH_MODE        = FT8XX_REG_BITS(  2) 0x302104ul, //!< [Resistive Touch engine] Touch-screen sampling mode
  RegFT8XX_REG_CTOUCH_MODE       = FT8XX_REG_BITS(  2) 0x302104ul, //!< [Capacitive Touch engine] Touch-screen sampling mode
  RegFT8XX_REG_TOUCH_ADC_MODE    = FT8XX_REG_BITS(  1) 0x302108ul, //!< [Resistive Touch engine] Set Touch ADC mode
  RegFT8XX_REG_CTOUCH_EXTENDED   = FT8XX_REG_BITS(  1) 0x302108ul, //!< [Capacitive Touch engine] Set capacitive touch operation mode
  RegFT8XX_REG_TOUCH_CHARGE      = FT8XX_REG_BITS( 16) 0x30210Cul, //!< [Resistive Touch engine] Touch charge time, units of 6 clocks
  RegFT8XX_REG_TOUCH_SETTLE      = FT8XX_REG_BITS(  4) 0x302110ul, //!< [Resistive Touch engine] Touch settle time, units of 6 clocks
  RegFT8XX_REG_TOUCH_OVERSAMPLE  = FT8XX_REG_BITS(  4) 0x302114ul, //!< [Resistive Touch engine] Touch oversample factor
  RegFT8XX_REG_TOUCH_RZTHRESH    = FT8XX_REG_BITS( 16) 0x302118ul, //!< [Resistive Touch engine] Touch resistance threshold
  RegFT8XX_REG_TOUCH_RAW_XY      = FT8XX_REG_BITS( 32) 0x30211Cul, //!< [Resistive Touch engine] Compatibility mode: touch-screen raw
  RegFT8XX_REG_CTOUCH_TOUCH1_XY  = FT8XX_REG_BITS( 32) 0x30211Cul, //!< [Capacitive Touch engine] Extended mode: touch-screen data for touch 1
  RegFT8XX_REG_TOUCH_RZ          = FT8XX_REG_BITS( 16) 0x302120ul, //!< [Resistive Touch engine] Compatibility mode: touch-screen resistance
  RegFT8XX_REG_CTOUCH_TOUCH4_Y   = FT8XX_REG_BITS( 16) 0x302120ul, //!< [Capacitive Touch engine] Extended mode: touch-screen Y data for touch 4
  RegFT8XX_REG_TOUCH_SCREEN_XY   = FT8XX_REG_BITS( 32) 0x302124ul, //!< [Resistive Touch engine] Compatibility mode: touch-screen
  RegFT8XX_REG_CTOUCH_TOUCH0_XY  = FT8XX_REG_BITS( 32) 0x302124ul, //!< [Capacitive Touch engine] Extended mode: touch-screen data for touch 0
  RegFT8XX_REG_TOUCH_TAG_XY      = FT8XX_REG_BITS( 32) 0x302128ul, //!< [Touch Screen engine] Touch-screen screen used for tag 0 lookup
  RegFT8XX_REG_TOUCH_TAG         = FT8XX_REG_BITS(  8) 0x30212Cul, //!< [Touch Screen engine] Touch-screen tag result 0
  RegFT8XX_REG_TOUCH_TAG1_XY     = FT8XX_REG_BITS( 32) 0x302130ul, //!< [Touch Screen engine] Touch-screen screen used for tag 1 lookup
  RegFT8XX_REG_TOUCH_TAG1        = FT8XX_REG_BITS(  8) 0x302134ul, //!< [Touch Screen engine] Touch-screen tag result 1
  RegFT8XX_REG_TOUCH_TAG2_XY     = FT8XX_REG_BITS( 32) 0x302138ul, //!< [Touch Screen engine] Touch-screen screen used for tag 2 lookup
  RegFT8XX_REG_TOUCH_TAG2        = FT8XX_REG_BITS(  8) 0x30213Cul, //!< [Touch Screen engine] Touch-screen tag result 2
  RegFT8XX_REG_TOUCH_TAG3_XY     = FT8XX_REG_BITS( 32) 0x302140ul, //!< [Touch Screen engine] Touch-screen screen used for tag 3 lookup
  RegFT8XX_REG_TOUCH_TAG3        = FT8XX_REG_BITS(  8) 0x302144ul, //!< [Touch Screen engine] Touch-screen tag result 3
  RegFT8XX_REG_TOUCH_TAG4_XY     = FT8XX_REG_BITS( 32) 0x302148ul, //!< [Touch Screen engine] Touch-screen screen used for tag 4 lookup
  RegFT8XX_REG_TOUCH_TAG4        = FT8XX_REG_BITS(  8) 0x30214Cul, //!< [Touch Screen engine] Touch-screen tag result 4
  RegFT8XX_REG_TOUCH_TRANSFORM   = FT8XX_REG_BITS( 32) 0x302150ul, //!< [Touch Screen engine] Touch-screen transform coefficients register start
  RegFT8XX_REG_TOUCH_TRANSFORM_A = FT8XX_REG_BITS( 32) 0x302150ul, //!< [Touch Screen engine] Touch-screen transform coefficient
  RegFT8XX_REG_TOUCH_TRANSFORM_B = FT8XX_REG_BITS( 32) 0x302154ul, //!< [Touch Screen engine] Touch-screen transform coefficient
  RegFT8XX_REG_TOUCH_TRANSFORM_C = FT8XX_REG_BITS( 32) 0x302158ul, //!< [Touch Screen engine] Touch-screen transform coefficient
  RegFT8XX_REG_TOUCH_TRANSFORM_D = FT8XX_REG_BITS( 32) 0x30215Cul, //!< [Touch Screen engine] Touch-screen transform coefficient
  RegFT8XX_REG_TOUCH_TRANSFORM_E = FT8XX_REG_BITS( 32) 0x302160ul, //!< [Touch Screen engine] Touch-screen transform coefficient
  RegFT8XX_REG_TOUCH_TRANSFORM_F = FT8XX_REG_BITS( 32) 0x302164ul, //!< [Touch Screen engine] Touch-screen transform coefficient
  RegFT8XX_REG_TOUCH_CONFIG      = FT8XX_REG_BITS( 16) 0x302168ul, //!< [Touch Screen engine] Touch configuration
  RegFT8XX_REG_CTOUCH_TOUCH4_X   = FT8XX_REG_BITS( 16) 0x30216Cul, //!< Extended mode: touch-screen X data for touch 4
                                                                   // 0x302170: Reserved
  RegFT8XX_REG_BIST_EN           = FT8XX_REG_BITS(  1) 0x302174ul, //!< BIST memory mapping enable
                                                                   // 0x302178 to 0x30217C: Reserved
  RegFT8XX_REG_TRIM              = FT8XX_REG_BITS(  8) 0x302180ul, //!< [Miscellaneous engine] Internal relaxation clock trimming
  RegFT8XX_REG_ANA_COMP          = FT8XX_REG_BITS(  8) 0x302184ul, //!< Analogue control register
  RegFT8XX_REG_SPI_WIDTH         = FT8XX_REG_BITS(  3) 0x302188ul, //!< [Miscellaneous engine] QSPI bus width setting
  RegFT8XX_REG_TOUCH_DIRECT_XY   = FT8XX_REG_BITS( 32) 0x30218Cul, //!< [Resistive Touch engine] Compatibility mode: Touch screen direct conversions
  RegFT8XX_REG_CTOUCH_TOUCH2_XY  = FT8XX_REG_BITS( 32) 0x30218Cul, //!< [Capacitive Touch engine] Extended mode: touch-screen data for touch 2
  RegFT8XX_REG_TOUCH_DIRECT_Z1Z2 = FT8XX_REG_BITS( 32) 0x302190ul, //!< [Resistive Touch engine] Compatibility mode: Touch screen direct conversions
  RegFT8XX_REG_CTOUCH_TOUCH3_XY  = FT8XX_REG_BITS( 32) 0x302190ul, //!< [Capacitive Touch engine] Extended mode: touch-screen data for touch 3
                                                                   // 0x302194 to 0x302560: Reserved
  RegFT8XX_REG_DATESTAMP         = FT8XX_REG_BITS(128) 0x302564ul, //!< Stamp date code
  RegFT8XX_REG_CMDB_SPACE        = FT8XX_REG_BITS( 12) 0x302574ul, //!< [Co-processor engine] Command DL (bulk) space available
  RegFT8XX_REG_CMDB_WRITE        = FT8XX_REG_BITS( 32) 0x302578ul, //!< [Co-processor engine] Command DL (bulk) write
                                                                   // 0x30257C to 0x306FFC: Reserved
  RegFT8XX_REG_TRACKER           = FT8XX_REG_BITS( 32) 0x309000ul, //!< [Special engine] Tracker
  RegFT8XX_REG_TRACKER_1         = FT8XX_REG_BITS( 32) 0x309004ul, //!< [Special engine] Tracker 1
  RegFT8XX_REG_TRACKER_2         = FT8XX_REG_BITS( 32) 0x309008ul, //!< [Special engine] Tracker 2
  RegFT8XX_REG_TRACKER_3         = FT8XX_REG_BITS( 32) 0x30900Cul, //!< [Special engine] Tracker 3
  RegFT8XX_REG_TRACKER_4         = FT8XX_REG_BITS( 32) 0x309010ul, //!< [Special engine] Tracker 4
  RegFT8XX_REG_MEDIAFIFO_READ    = FT8XX_REG_BITS( 32) 0x309014ul, //!< [Special engine] Media info read
  RegFT8XX_REG_MEDIAFIFO_WRITE   = FT8XX_REG_BITS( 32) 0x309018ul, //!< [Special engine] Media info write
} UNPACKENUM(eFT8XX_Registers);
CONTROL_ITEM_SIZE(eFT8XX_Registers, 4);


#define FT8XX_RAM_DL_SIZE     ( RamFT8XX_RAM_DL_EndAddress - RamFT8XX_RAM_DL_StartAddress + 1)   //!< Display list memory size in bytes (8192)
#define FT8XX_DL_MAX_ENTRIES  ( FT8XX_RAM_DL_SIZE / 4 )                                          //!< Maximum count of commands of a display list, the final DISPLAY included (2048: the 2049th puts the co-processor in error)
#define FT8XX_RAM_CMD_SIZE    ( RamFT8XX_RAM_CMD_EndAddress - RamFT8XX_RAM_CMD_StartAddress + 1) //!< Command buffer size
#define FT8XX_RAM_CMD_Mask    ( FT8XX_RAM_CMD_SIZE - 1 )                                         //!< Command buffer mask
_Static_assert(FT8XX_RAM_CMD_SIZE <= UINT16_MAX, "FT8XX_RAM_CMD_SIZE exceeds uint16_t range; review casts in FT8XX_CMD_SendCommands()");
_Static_assert((FT8XX_RAM_CMD_SIZE / 4) <= 1024, "FT8XX_RAM_CMD_SIZE exceeds the count of commands of FT8XX_DMA_CMD_WORDS_Mask");

#define FT81X_RAM_G_SIZE        ( RamFT8XX_RAM_G_EndAddress - RamFT8XX_RAM_G_StartAddress + 1) //!< RAM_G buffer size
#define FT8XX_RAM_G_Mask        ( FT81X_RAM_G_SIZE - 1 )                                       //!< RAM_G buffer mask
#define FT8XX_RAM_G_ALIGN_Mask  ( FT8XX_RAM_G_Mask & ~0x3 )                                    //!< RAM_G aligned buffer mask

#define FT8XX_RAM_CMD_WORD(address)  ( FT8XX_REG_BITS(32) (address) ) //!< Use a RAM_CMD address as a 32-bit register address for FT8XX_ReadRegister() (the byte count of the access is in the upper byte)
#define FT8XX_ADDRESS_READ           ( 0x000000 )                     //!< Bitset for address reading
#define FT8XX_ADDRESS_WRITE          ( 0x800000 )                     //!< Bitset for address writing
#define FT8XX_ADDR_REGISTER_Mask     ( 0x3FFFFF )                     //!< Extract register from address

//-----------------------------------------------------------------------------

#define FT8XX_COMMANDS_TX_BUFFER_SIZE  ( 3 + 4 )         //!< Size of transmit buffer for register writes (3 for address + 4 for 32-bits data)
#define FT8XX_COMMANDS_RX_BUFFER_SIZE  ( 3 + 1 + 1 + 4 ) //!< Size of receive buffer for commands (3 for address + 1 for dummy byte on read + 1 for extra dummy byte on read + 4 for 32-bits data)

//-----------------------------------------------------------------------------



//********************************************************************************************************************
// FT8XX Specific Controller Registers
//********************************************************************************************************************

#define FT8XX_REG_ID_DEFAULT_VALUE  ( 0x7C ) //!< Default REG_ID value

//-----------------------------------------------------------------------------

//! REG_SPI_WIDTH Register (Address: 0x302188)
PACKITEM
typedef union __PACKED__ FT8XX_SPI_WIDTH_Register
{
  uint32_t SPI_WIDTH;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t WIDTH:  2; //!< 0-1 - SPI data bus width: 0b00: 1-bit (SPI) ; 0b01: 2-bit (Dual-SPI) ; 0b10: 4-bit (Quad-SPI)
    uint32_t DUMMY:  1; //!< 2   - Extra dummy on SPI read transfer. Writing 1 to enable one extra dummy byte on SPI read transfer
    uint32_t      : 29; //!< 3-31
  } Bits;
} FT8XX_SPI_WIDTH_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_SPI_WIDTH_Register, 4);

//! SPI bit width configuration enumerator
typedef enum
{
  FT8XX_1bitSPI_STANDARD = 0b00, //!< Communication with device with 1 bit per clock (standard SPI)
  FT8XX_2bitSPI_DUALSPI  = 0b01, //!< Communication with device with 2 bit per clock (Dual-SPI)
  FT8XX_4bitSPI_QUADSPI  = 0b10, //!< Communication with device with 4 bit per clock (Quad-SPI)
} eFT8XX_SPIbitWidth;

#define FT8XX_SPI_BIT_LENGTH_Pos         0
#define FT8XX_SPI_BIT_LENGTH_Mask        (0x3u << FT8XX_SPI_BIT_LENGTH_Pos)
#define FT8XX_SPI_BIT_LENGTH_SET(value)  (((uint32_t)(value) << FT8XX_SPI_BIT_LENGTH_Pos) & FT8XX_SPI_BIT_LENGTH_Mask) //!< Set the SPI bit width

//! SPI dummy byte count enumerator
typedef enum
{
  FT8XX_ONE_DUMMY_BYTE_ON_READ = 0b00, //!< Use one dummy byte on read
  FT8XX_TWO_DUMMY_BYTE_ON_READ = 0b01, //!< Use two dummy byte on read
} eFT8XX_DummyByteRead;

#define FT8XX_DUMMY_BYTE_ON_READ_Pos         2
#define FT8XX_DUMMY_BYTE_ON_READ_Mask        (0x1u << FT8XX_DUMMY_BYTE_ON_READ_Pos)
#define FT8XX_DUMMY_BYTE_ON_READ_SET(value)  (((uint32_t)(value) << FT8XX_DUMMY_BYTE_ON_READ_Pos) & FT8XX_DUMMY_BYTE_ON_READ_Mask) //!< Set the dummy bytes count on read
#define FT8XX_DUMMY_BYTE_ON_READ_GET(value)  (((uint32_t)(value) & FT8XX_DUMMY_BYTE_ON_READ_Mask) >> FT8XX_DUMMY_BYTE_ON_READ_Pos) //!< Get the dummy bytes count on read
#define FT8XX_USE_EXTRA_DUMMY_BYTE_ON_READ   ((uint32_t)(0x1u << 2)) //!< Use extra dummy on SPI read transfer

//-----------------------------------------------------------------------------

#define FT8XX_REG_CPURESET_GRAPHIC_ENGINE_IN_RESET  ( 1u << 0 ) //!< The graphic engine is in reset
#define FT8XX_REG_CPURESET_GRAPHIC_ENGINE_WORKING   ( 0u << 0 ) //!< The graphic engine is working
#define FT8XX_REG_CPURESET_TOUCH_ENGINE_IN_RESET    ( 1u << 1 ) //!< The touch engine is in reset
#define FT8XX_REG_CPURESET_TOUCH_ENGINE_WORKING     ( 0u << 1 ) //!< The touch engine is working
#define FT8XX_REG_CPURESET_AUDIO_ENGINE_IN_RESET    ( 1u << 2 ) //!< The audio engine is in reset
#define FT8XX_REG_CPURESET_AUDIO_ENGINE_WORKING     ( 0u << 2 ) //!< The audio engine is working
#define FT8XX_REG_CPURESET_ENGINES_RESET_Mask       ( FT8XX_REG_CPURESET_GRAPHIC_ENGINE_IN_RESET | FT8XX_REG_CPURESET_TOUCH_ENGINE_IN_RESET | FT8XX_REG_CPURESET_AUDIO_ENGINE_IN_RESET )
#define FT8XX_REG_CPURESET_ALL_ENGINES_WORKING      ( FT8XX_REG_CPURESET_GRAPHIC_ENGINE_WORKING | FT8XX_REG_CPURESET_TOUCH_ENGINE_WORKING | FT8XX_REG_CPURESET_AUDIO_ENGINE_WORKING )

//-----------------------------------------------------------------------------

//! Interrupt Events, can be OR'ed.
typedef enum
{
  // System interrupts
  FT8XX_INT_DISABLE_INTERRUPT  = 0x00, //!< No interrupt events
  FT8XX_INT_SWAP_EVENT         = 0x01, //!< Display list swap occurred
  FT8XX_INT_CMDEMPTY_EVENT     = 0x20, //!< Command FIFO empty
  FT8XX_INT_CMDFLAG_EVENT      = 0x40, //!< Command FIFO flag, generated with #FT8XX_CMD_INTERRUPT by #FT8XX_TriggerInterrupt()
  // Touch interrupts
  FT8XX_INT_TOUCH_EVENT        = 0x02, //!< Touch detected
  FT8XX_INT_TAG_EVENT          = 0x04, //!< Touch-screen tag value change
  FT8XX_INT_CONVCOMPLETE_EVENT = 0x80, //!< Touch-screen conversions completed
  // Audio interrupts
  FT8XX_INT_SOUND_EVENT        = 0x08, //!< Sound effect ended
  FT8XX_INT_PLAYBACK_EVENT     = 0x10, //!< Audio playback ended

  FT8XX_INT_ENABLE_ALL_EVENTS  = 0xFF, //!< Enable all events
} eFT8XX_InterruptEvents;

typedef eFT8XX_InterruptEvents setFT8XX_InterruptEvents; //!< Set of Interrupt Events (can be OR'ed)

#define FT8XX_INTERRUPTS_Pos         0
#define FT8XX_INTERRUPTS_Mask        (0xFFu << FT8XX_INTERRUPTS_Pos)
#define FT8XX_INTERRUPTS_SET(value)  (((uint32_t)(value) << FT8XX_INTERRUPTS_Pos) & FT8XX_INTERRUPTS_Mask) //!< Set the interrupts
#define FT8XX_INTERRUPTS_GET(value)  (((uint32_t)(value) & FT8XX_INTERRUPTS_Mask) >> FT8XX_INTERRUPTS_Pos) //!< Get the interrupts
#define FT8XX_INTERRUPTS_EN          ( 1u << 0 ) //!< Enable global interrupts
#define FT8XX_INTERRUPTS_DIS         ( 0u << 0 ) //!< Disable global interrupts

//-----------------------------------------------------------------------------

//! INT_N output type enumerator
typedef enum
{
  FT8XX_INT_N_OPEN_DRAIN = 0x0, //!< INT_N is an open drain output, it needs a pull-up resistor (default)
  FT8XX_INT_N_PUSH_PULL  = 0x1, //!< INT_N is a push-pull output, only if no other output drives the same line (FT81X only)
} eFT8XX_InterruptPinType;

#define FT8XX_REG_GPIOX_INT_N_PUSH_PULL  ( 1u << 9 ) //!< REG_GPIOX bit 9: INT_N is a push-pull output

//-----------------------------------------------------------------------------

#define FT8XX_REG_DITHER_EN          ( 1u << 0 ) //!< Enable dithering feature on RGB signals output
#define FT8XX_REG_DITHER_DIS         ( 0u << 0 ) //!< Disable dithering feature on RGB signals output
#define FT8XX_REG_DITHER_SET(value)  (uint32_t)((value) ? FT8XX_REG_DITHER_EN : FT8XX_REG_DITHER_DIS) //!< Set dithering feature on RGB signals output

//-----------------------------------------------------------------------------

//! CSPREAD time enumerator
typedef enum
{
  FT8XX_CSPREAD_SAME_TIME     = 0b0, //!< The transition of RGB signals with PCLK active clock edge: all the color signals are updated at the same time
  FT8XX_CSPREAD_ADJUSTED_TIME = 0b1, //!< The transition of RGB signals with PCLK active clock edge: all the color signals timing are adjusted slightly so that fewer signal changes simultaneously
} eFT8XX_CSPREADtime;

#define FT8XX_CSPREAD_TIME_Pos         0
#define FT8XX_CSPREAD_TIME_Mask        (0x1u << FT8XX_CSPREAD_TIME_Pos)
#define FT8XX_CSPREAD_TIME_SET(value)  (((uint32_t)(value) << FT8XX_CSPREAD_TIME_Pos) & FT8XX_CSPREAD_TIME_Mask) //!< Set the CSPREAD time

//-----------------------------------------------------------------------------

//! PCLK polarity enumerator
typedef enum
{
  FT8XX_PCLK_RISING_EDGE  = 0b0, //!< PCLK polarity is on the rising edge
  FT8XX_PCLK_FALLING_EDGE = 0b1, //!< PCLK polarity is on the falling edge
} eFT8XX_PCLKpolarity;

#define FT8XX_PCLK_POL_Pos           0
#define FT8XX_PCLK_POL_Mask          (0x1u << FT8XX_PCLK_POL_Pos)
#define FT8XX_PCLK_POL_SET(value)    (((uint32_t)(value) << FT8XX_PCLK_POL_Pos) & FT8XX_PCLK_POL_Mask) //!< Set the PCLK polarity
#define FT8XX_PCLK_POL_FALLING_EDGE  ( 1u << 0 ) //!< PCLK polarity is on the falling edge
#define FT8XX_PCLK_POL_RISING_EDGE   ( 0u << 0 ) //!< PCLK polarity is on the rising edge

//-----------------------------------------------------------------------------

#define FT8XX_GPIO0_Mask    ( 0b0001 ) //!< Define the GPIO0 mask
#define FT8XX_GPIO1_Mask    ( 0b0010 ) //!< Define the GPIO1 mask
#define FT8XX_GPIO2_Mask    ( 0b0100 ) //!< Define the GPIO2 mask
#define FT8XX_GPIO3_Mask    ( 0b1000 ) //!< Define the GPIO3 mask

#define FT8XX_GPIO0_OUTPUT  ( 0b0000 ) //!< Define the GPIO0 as output
#define FT8XX_GPIO0_INPUT   ( 0b0001 ) //!< Define the GPIO0 as input

#define FT8XX_GPIO1_OUTPUT  ( 0b0000 ) //!< Define the GPIO1 as output
#define FT8XX_GPIO1_INPUT   ( 0b0010 ) //!< Define the GPIO1 as input

#define FT8XX_GPIO2_OUTPUT  ( 0b0000 ) //!< Define the GPIO2 as output
#define FT8XX_GPIO2_INPUT   ( 0b0100 ) //!< Define the GPIO2 as input

#define FT8XX_GPIO3_OUTPUT  ( 0b0000 ) //!< Define the GPIO3 as output
#define FT8XX_GPIO3_INPUT   ( 0b1000 ) //!< Define the GPIO3 as input

#define FT8XX_GPIO0_LOW     ( 0b0000 ) //!< Define the GPIO0 low status
#define FT8XX_GPIO0_HIGH    ( 0b0001 ) //!< Define the GPIO0 high status

#define FT8XX_GPIO1_LOW     ( 0b0000 ) //!< Define the GPIO1 low status
#define FT8XX_GPIO1_HIGH    ( 0b0010 ) //!< Define the GPIO1 high status

#define FT8XX_GPIO2_LOW     ( 0b0000 ) //!< Define the GPIO2 low status
#define FT8XX_GPIO2_HIGH    ( 0b0100 ) //!< Define the GPIO2 high status

#define FT8XX_GPIO3_LOW     ( 0b0000 ) //!< Define the GPIO3 low status
#define FT8XX_GPIO3_HIGH    ( 0b1000 ) //!< Define the GPIO3 high status

#define FT8XX_DISP_Mask     ( 0x8000 ) //!< Define the DISP mask
#define FT8XX_DISP_OUTPUT   ( 0x8000 ) //!< Define the DISP as output
#define FT8XX_DISP_LOW      ( 0x0000 ) //!< Define the DISP low status
#define FT8XX_DISP_HIGH     ( 0x8000 ) //!< Define the DISP high status

#define FT8XX_GPIO_Mask       ( FT8XX_GPIO0_Mask | FT8XX_GPIO1_Mask | FT8XX_GPIO2_Mask | FT8XX_GPIO3_Mask )                   //!< Mask for all GPIOs pins only
#define FT8XX_GPIO_DISP_Mask  ( FT8XX_DISP_Mask | FT8XX_GPIO0_Mask | FT8XX_GPIO1_Mask | FT8XX_GPIO2_Mask | FT8XX_GPIO3_Mask ) //!< Mask for all GPIOs and DISP pins

//-----------------------------------------------------------------------------

#define FT8XX_REG_TRIM_MAX_VALUE  ( 31 )          //!< Maximum REG-TRIM value
#define FT8XX_REG_CMD_READ_ERROR_VALUE  ( 0xFFF ) //!< Co-processor error value set to REG_CMD_READ

//-----------------------------------------------------------------------------

#define FT8XX_PWM_FREQ_MIN        (   250u ) //!< Minimum PWM frequency value
#define FT8XX_PWM_FREQ_MAX        ( 10000u ) //!< Maximum PWM frequency value
#define FT8XX_PWM_DUTY_CYCLE_MAX  (   128u ) //!< Maximum PWM duty cycle value

//-----------------------------------------------------------------------------



//********************************************************************************************************************
// FT8XX Display Commands
//********************************************************************************************************************

//! Screen rotations enumerator
typedef enum
{
  FT8XX_ROTATE_LANDSCAPE                   = 0, //!< Landscape orientation (Default)
  FT8XX_ROTATE_INVERTED_LANDSCAPE          = 1, //!< Inverted landscape
  FT8XX_ROTATE_PORTRAIT                    = 2, //!< Portrait
  FT8XX_ROTATE_INVERTED_PORTRAIT           = 3, //!< Inverted portrait
  FT8XX_ROTATE_MIRRORED_LANDSCAPE          = 4, //!< Mirrored landscape
  FT8XX_ROTATE_MIRRORED_INVERTED_LANDSCAPE = 5, //!< Mirrored inverted landscape
  FT8XX_ROTATE_MIRRORED_PORTRAIT           = 6, //!< Mirrored portrait
  FT8XX_ROTATE_MIRRORED_INVERTED_PORTRAIT  = 7, //!< Mirrored inverted portrait
} eFT8XX_ScreenRotation;

//-----------------------------------------------------------------------------

//! Alpha test function enumerator
typedef enum
{
  FT8XX_ALPHA_TEST_NEVER    = 0, //!< Never
  FT8XX_ALPHA_TEST_LESS     = 1, //!< Less than
  FT8XX_ALPHA_TEST_LEQUAL   = 2, //!< Less or equal
  FT8XX_ALPHA_TEST_GREATER  = 3, //!< Greater than
  FT8XX_ALPHA_TEST_GEQUAL   = 4, //!< Greater or equal
  FT8XX_ALPHA_TEST_EQUAL    = 5, //!< Equal
  FT8XX_ALPHA_TEST_NOTEQUAL = 6, //!< Not equal
  FT8XX_ALPHA_TEST_Always   = 7, //!< Always
} eFT8XX_AlphaTestFunc;

/*! @brief Specify the alpha test function
 * @param[in] func Specifies the test function, one of NEVER, LESS, LEQUAL, GREATER, GEQUAL, EQUAL, NOTEQUAL, or ALWAYS. The initial value is ALWAYS (7)
 * @param[in] ref Specifies the reference value for the alpha test. The initial value is 0
 */
#define FT8XX_ALPHA_TEST(func,ref)  FT8XX_SWAP_IF_NEEDED( (0x09ul << 24) | (((uint32_t)(func) & 0x7) << 8) | (((uint32_t)(ref) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

//! Graphics primitive operation enumerator
typedef enum
{
  FT8XX_PRIM_OP_BITMAPS      = 1, //!< Bitmap drawing primitive
  FT8XX_PRIM_OP_POINTS       = 2, //!< Point drawing primitive
  FT8XX_PRIM_OP_LINES        = 3, //!< Line drawing primitive
  FT8XX_PRIM_OP_LINE_STRIP   = 4, //!< Line strip drawing primitive
  FT8XX_PRIM_OP_EDGE_STRIP_R = 5, //!< Edge strip right side drawing primitive
  FT8XX_PRIM_OP_EDGE_STRIP_L = 6, //!< Edge strip left side drawing primitive
  FT8XX_PRIM_OP_EDGE_STRIP_A = 7, //!< Edge strip above drawing primitive
  FT8XX_PRIM_OP_EDGE_STRIP_B = 8, //!< Edge strip below side drawing primitive
  FT8XX_PRIM_OP_RECTS        = 9, //!< Rectangle drawing primitive
} eFT8XX_PrimitiveOp;

/*! @brief Begin drawing a graphics primitive
 * @details All primitives supported by the FT8XX are defined in the table above. The primitive to be drawn is selected by the BEGIN command. Once the primitive is selected, it will be valid till the new primitive is selected by the BEGIN command.
 * Please note that the primitive drawing operation will not be performed until VERTEX2II or VERTEX2F is executed
 * @param[in] prim Graphics primitive, see #eFT8XX_PrimitiveOp
 */
#define FT8XX_BEGIN(prim)  FT8XX_SWAP_IF_NEEDED( (0x1Ful << 24) | (((uint32_t)(prim) & 0xF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the bitmap handle
 * @details By default, bitmap handles 16 to 31 are used for built-in font and 15 is used as scratch bitmap handle by co-processor engine commands CMD_GRADIENT, CMD_BUTTON and CMD_KEYS
 * The value of handle is part of the graphics context
 * @param[in] handle Bitmap handle. The initial value is 0. The valid value range is from 0 to 31
 */
#define FT8XX_BITMAP_HANDLE(handle)  FT8XX_SWAP_IF_NEEDED( (0x05ul << 24) | (((uint32_t)(handle) & 0x1F) << 0) )

//-----------------------------------------------------------------------------

//! Bitmap pixel format enumerator
typedef enum
{
  FT8XX_BMP_FORMAT_ARGB1555     =  0, //!< Bits/pixel = 16 ; Alpha bits = 1 ; Red bits = 5 ; Green bits = 5 ; Blue bits = 5
  FT8XX_BMP_FORMAT_L1           =  1, //!< Bits/pixel =  1 ; Alpha bits = 1 ; Red bits = 0 ; Green bits = 0 ; Blue bits = 0
  FT8XX_BMP_FORMAT_L4           =  2, //!< Bits/pixel =  4 ; Alpha bits = 4 ; Red bits = 0 ; Green bits = 0 ; Blue bits = 0
  FT8XX_BMP_FORMAT_L8           =  3, //!< Bits/pixel =  8 ; Alpha bits = 8 ; Red bits = 0 ; Green bits = 0 ; Blue bits = 0
  FT8XX_BMP_FORMAT_RGB332       =  4, //!< Bits/pixel =  8 ; Alpha bits = 0 ; Red bits = 3 ; Green bits = 3 ; Blue bits = 2
  FT8XX_BMP_FORMAT_ARGB2        =  5, //!< Bits/pixel =  8 ; Alpha bits = 2 ; Red bits = 2 ; Green bits = 2 ; Blue bits = 2
  FT8XX_BMP_FORMAT_ARGB4        =  6, //!< Bits/pixel = 16 ; Alpha bits = 4 ; Red bits = 4 ; Green bits = 4 ; Blue bits = 4
  FT8XX_BMP_FORMAT_RGB565       =  7, //!< Bits/pixel = 16 ; Alpha bits = 0 ; Red bits = 5 ; Green bits = 6 ; Blue bits = 5
  FT8XX_BMP_FORMAT_TEXT8X8      =  9, //!< Bits/pixel =  - ; Alpha bits = - ; Red bits = - ; Green bits = - ; Blue bits = -
  FT8XX_BMP_FORMAT_TEXTVGA      = 10, //!< Bits/pixel =  - ; Alpha bits = - ; Red bits = - ; Green bits = - ; Blue bits = -
  FT8XX_BMP_FORMAT_BARGRAPH     = 11, //!< Bits/pixel =  - ; Alpha bits = - ; Red bits = - ; Green bits = - ; Blue bits = -
  FT8XX_BMP_FORMAT_PALETTED565  = 14, //!< Bits/pixel =  8 ; Alpha bits = 0 ; Red bits = 5 ; Green bits = 6 ; Blue bits = 5
  FT8XX_BMP_FORMAT_PALETTED4444 = 15, //!< Bits/pixel =  8 ; Alpha bits = 4 ; Red bits = 4 ; Green bits = 4 ; Blue bits = 4
  FT8XX_BMP_FORMAT_PALETTED8    = 16, //!< Bits/pixel =  8 ; Alpha bits = 8 ; Red bits = 8 ; Green bits = 8 ; Blue bits = 8
  FT8XX_BMP_FORMAT_L2           = 17, //!< Bits/pixel =  2 ; Alpha bits = 2 ; Red bits = 0 ; Green bits = 0 ; Blue bits = 0
} eFT8XX_BitmapPixelFormat;

/*! @brief Specify the source bitmap memory format and layout for the current handle
 * @details By default, bitmap handles 16 to 31 are used for built-in font and 15 is used as scratch bitmap handle by co-processor engine commands CMD_GRADIENT, CMD_BUTTON and CMD_KEYS
 * @param[in] format Bitmap pixel format. The valid range is from 0 to 11 and defined as per the table below
 * @param[in] linestride Bitmap line strides, in bytes. It represents the amount of memory used for each line of bitmap pixels. For L1, L2, L4 format, the necessary data has to be padded to make it byte aligned: linestride = width * byte/pixel
 * @param[in] height Bitmap height, in lines
 */
#define FT8XX_BITMAP_LAYOUT(format,linestride,height)  FT8XX_SWAP_IF_NEEDED( (0x07ul << 24) | (((uint32_t)(format) & 0x1F) << 19) | (((uint32_t)(linestride) & 0x3FF) << 9) | (((uint32_t)(height) & 0x1FF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the 2 most significant bits of the source bitmap memory format and layout for the current handle
 * @details This command is the extension command of BITMAP_LAYOUT for large drawn bitmaps. This command is not needed if the specified linestride parameter value to BITMAP_LAYOUT is less than 1024 and the height parameter value is less than 512
 * @param[in] linestride The 2 most significant bits of the 12-bit linestride parameter value specified to BITMAP_LAYOUT
 * @param[in] height The 2 most significant bits of the 11-bit height parameter value specified to BITMAP_LAYOUT
 */
#define FT8XX_BITMAP_LAYOUT_H(linestride,height)  FT8XX_SWAP_IF_NEEDED( (0x28ul << 24) | (((uint32_t)(linestride) & 0x3) << 2) | (((uint32_t)(height) & 0x3) << 0) )

//-----------------------------------------------------------------------------

#define FT8XX_BORDER    0u //!< Border bitmap wrap mode
#define FT8XX_REPEAT    1u //!< Repeat bitmap wrap mode
#define FT8XX_NEAREST   0u //!< Nearest bitmap filtering mode
#define FT8XX_BILINEAR  1u //!< Bilinear bitmap filtering mode

/*! @brief Specify the screen drawing of bitmaps for the current handle
 * @details This command controls the drawing of bitmaps: the on-screen size of the bitmap, the behavior for wrapping, and the filtering function. Please note that if wrapx or wrapy is REPEAT then the corresponding memory layout dimension (BITMAP_LAYOUT line stride or height) must be power of two, otherwise the result is undefined.
 * For width and height, the value from 1 to 511 means the bitmap width and height in pixel. The value zero has the special meaning if there are no BITMAP_SIZE_H present before or a high bit in BITMAP_SIZE_H is zero: it means 2048 pixels, other than 0 pixels
 * @param[in] filter Bitmap filtering mode, one of NEAREST or BILINEAR. The value of NEAREST is 0 and the value of BILINEAR is 1
 * @param[in] wrapx Bitmap x wrap mode, one of REPEAT or BORDER. The value of BORDER is 0 and the value of REPEAT is 1
 * @param[in] wrapy Bitmap y wrap mode, one of REPEAT or BORDER. The value of BORDER is 0 and the value of REPEAT is 1
 * @param[in] width Drawn bitmap width, in pixels. From 1 to 511. Zero has special meaning
 * @param[in] height Drawn bitmap height, in pixels. From 1 to 511. Zero has special meaning
 */
#define FT8XX_BITMAP_SIZE(filter,wrapx,wrapy,width,height)  FT8XX_SWAP_IF_NEEDED( (0x08ul << 24) | (((uint32_t)(filter) & 0x1) << 20) | (((uint32_t)(wrapx) & 0x1) << 19) | (((uint32_t)(wrapy) & 0x1) << 18) | (((uint32_t)(width) & 0x1FF) << 9) | (((uint32_t)(height) & 0x1FF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the 2 most significant bits of bitmaps dimension for the current handle
 * @details This command is the extension command of BITMAP_SIZE for bitmap larger than 511 x 511 pixels
 * @param[in] width The 2 most significant bits of bitmap width. The initial value is zero
 * @param[in] height The 2 most significant bits of bitmap height. The initial value is zero
 */
#define FT8XX_BITMAP_SIZE_H(width,height)  FT8XX_SWAP_IF_NEEDED( (0x29ul << 24) | (((uint32_t)(width) & 0x3) << 2) | (((uint32_t)(height) & 0x3) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the source address of bitmap data in FT8XX graphics memory RAM_G
 * @details The bitmap source address is normally the address in main memory where the bitmap graphic data is loaded
 * @param[in] addr Bitmap address in RAM_G of FT8XX, aligned with respect to the bitmap format. For example, if the bitmap format is RGB565/ARGB4/ARGB1555, the bitmap source shall be aligned to 2 bytes
 */
#define FT8XX_BITMAP_SOURCE(addr)  FT8XX_SWAP_IF_NEEDED( (0x01ul << 24) | (((uint32_t)(addr) & 0x3FFFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the A coefficient of the bitmap transform matrix
 * @details The value of a is part of the graphics context. BITMAP_TRANSFORM_A-F coefficients are used to perform bitmap transform functionalities such as scaling, rotation and translation. These are similar to openGL transform functionality
 * @param[in] a Coefficient A of the bitmap transform matrix, in signed 8.8 bit fixed-point form. The initial value is 256
 */
#define FT8XX_BITMAP_TRANSFORM_A(a)  FT8XX_SWAP_IF_NEEDED( (0x15ul << 24) | (((uint32_t)(a) & 0x1FFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the B coefficient of the bitmap transform matrix
 * @details The value of B is part of the graphics context. BITMAP_TRANSFORM_A-F coefficients are used to perform bitmap transform functionalities such as scaling, rotation and translation. These are similar to openGL transform functionality
 * @param[in] b Coefficient B of the bitmap transform matrix, in signed 8.8 bit fixed-point form. The initial value is 0
 */
#define FT8XX_BITMAP_TRANSFORM_B(b)  FT8XX_SWAP_IF_NEEDED( (0x16ul << 24) | (((uint32_t)(b) & 0x1FFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the C coefficient of the bitmap transform matrix
 * @details The value of c is part of the graphics context. BITMAP_TRANSFORM_A-F coefficients are used to perform bitmap transform functionalities such as scaling, rotation and translation. These are similar to openGL transform functionality
 * @param[in] c Coefficient C of the bitmap transform matrix, in signed 15.8 bit fixed-point form. The initial value is 0
 */
#define FT8XX_BITMAP_TRANSFORM_C(c)  FT8XX_SWAP_IF_NEEDED( (0x17ul << 24) | (((uint32_t)(c) & 0xFFFFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the D coefficient of the bitmap transform matrix
 * @details The value of d is part of the graphics context. BITMAP_TRANSFORM_A-F coefficients are used to perform bitmap transform functionalities such as scaling, rotation and translation. These are similar to openGL transform functionality
 * @param[in] d Coefficient D of the bitmap transform matrix, in signed 8.8 bit fixed-point form. The initial value is 0
 */
#define FT8XX_BITMAP_TRANSFORM_D(d)  FT8XX_SWAP_IF_NEEDED( (0x18ul << 24) | (((uint32_t)(d) & 0x1FFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the E coefficient of the bitmap transform matrix
 * @details The value of e is part of the graphics context. BITMAP_TRANSFORM_A-F coefficients are used to perform bitmap transform functionalities such as scaling, rotation and translation. These are similar to openGL transform functionality
 * @param[in] e Coefficient E of the bitmap transform matrix, in signed 8.8 bit fixed-point form. The initial value is 256
 */
#define FT8XX_BITMAP_TRANSFORM_E(e)  FT8XX_SWAP_IF_NEEDED( (0x19ul << 24) | (((uint32_t)(e) & 0x1FFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the F coefficient of the bitmap transform matrix
 * @details The value of f is part of the graphics context. BITMAP_TRANSFORM_A-F coefficients are used to perform bitmap transform functionalities such as scaling, rotation and translation. These are similar to openGL transform functionality
 * @param[in] f Coefficient F of the bitmap transform matrix, in signed 15.8 bit fixed-point form. The initial value is 0
 */
#define FT8XX_BITMAP_TRANSFORM_F(f)  FT8XX_SWAP_IF_NEEDED( (0x1Aul << 24) | (((uint32_t)(f) & 0xFFFFFF) << 0) )

//-----------------------------------------------------------------------------

//! Blender computation enumerator
typedef enum
{
  FT8XX_BLENDER_ZERO                = 0, //!< Factor is equal to 0
  FT8XX_BLENDER_ONE                 = 1, //!< Factor is equal to 1
  FT8XX_BLENDER_SRC_ALPHA           = 2, //!< Factor is equal to the alpha component of the source color vector Csource
  FT8XX_BLENDER_DST_ALPHA           = 3, //!< Factor is equal to the alpha component of the destination color vector Cdestination
  FT8XX_BLENDER_ONE_MINUS_SRC_ALPHA = 4, //!< Factor is equal to 1−alpha of the source color vector Csource
  FT8XX_BLENDER_ONE_MINUS_DST_ALPHA = 5, //!< Factor is equal to 1−alpha of the destination color vector Cdestination
} eFT8XX_BlenderComp;

/*! @brief Specify pixel arithmetic
 * @details The blend function controls how new color values are combined with the values already in the color buffer. Given a pixel value source and a previous value in the color buffer destination, the computed color is: (source * src + destination * dst) for each color channel: red, green, blue and alpha
 * The values of src and dst are part of the graphics context
 * @param[in] src Specifies how the source blending factor is computed. One of ZERO, ONE, SRC_ALPHA, DST_ALPHA, ONE_MINUS_SRC_ALPHA or ONE_MINUS_DST_ALPHA. The initial value is SRC_ALPHA (2)
 * @param[in] dst Specifies how the destination blending factor is computed, one of the same constants as src. The initial value is ONE_MINUS_SRC_ALPHA(4)
 */
#define FT8XX_BLEND_FUNC(src,dst)  FT8XX_SWAP_IF_NEEDED( (0x0Bul << 24) | (((uint32_t)(src) & 0x7) << 3) | (((uint32_t)(dst) & 0x7) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Execute a sequence of commands at another location in the display list
 * @details CALL and RETURN have a 4 level stack in addition to the current pointer. Any additional CALL/RETURN done will lead to unexpected behavior
 * @param[in] dest The offset of the destination address from RAM_DL which the display command is to be switched to. FT8XX has the stack to store the return address. To come back to the next command of source address, the RETURN command can help. The valid range is from 0 to 8191
 */
#define FT8XX_CALL(dest)  FT8XX_SWAP_IF_NEEDED( (0x1Dul << 24) | (((uint32_t)(dest) & 0xFFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the bitmap cell number for the VERTEX2F command
 * @details The value of cell is part of the graphics context
 * @param[in] cell Bitmap cell number. The initial value is 0
 */
#define FT8XX_CELL(cell)  FT8XX_SWAP_IF_NEEDED( (0x06ul << 24) | (((uint32_t)(cell) & 0x7F) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Clear buffers to preset values
 * @details The scissor test and the buffer write masks affect the operation of the clear. Scissor limits the cleared rectangle, and the buffer write masks limit the affected buffers. The state of the alpha function, blend function, and stenciling do not affect the clear
 * @param[in] c Clear color buffer. Setting this bit to 1 will clear the color buffer of the FT8XX to the preset value. Setting this bit to 0 will maintain the color buffer of the FT8XX with an unchanged value. The preset value is defined in command CLEAR_COLOR_RGB for RGB channel and CLEAR_COLOR_A for alpha channel
 * @param[in] s Clear stencil buffer. Setting this bit to 1 will clear the stencil buffer of the FT8XX to the preset value. Setting this bit to 0 will maintain the stencil buffer of the FT8XX with an unchanged value. The preset value is defined in command CLEAR_STENCIL
 * @param[in] t Clear tag buffer. Setting this bit to 1 will clear the tag buffer of the FT8XX to the preset value. Setting this bit to 0 will maintain the tag buffer of the FT8XX with an unchanged value. The preset value is defined in command CLEAR_TAG
 */
#define FT8XX_CLEAR(c,s,t)  FT8XX_SWAP_IF_NEEDED( (0x26ul << 24) | (((uint32_t)(c) & 0x1) << 2) | (((uint32_t)(s) & 0x1) << 1) | (((uint32_t)(t) & 0x1) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify clear value for the alpha channel
 * @details The value of alpha is part of the graphics context
 * @param[in] alpha Alpha value used when the color buffer is cleared. The initial value is 0
 */
#define FT8XX_CLEAR_COLOR_A(alpha)  FT8XX_SWAP_IF_NEEDED( (0x0Ful << 24) | (((uint32_t)(alpha) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify clear values for red, green and blue channels
 * @details The values of red, green and blue are part of the graphics context
 * @param[in] red Red value used when the color buffer is cleared. The initial value is 0
 * @param[in] green Green value used when the color buffer is cleared. The initial value is 0
 * @param[in] blue Blue value used when the color buffer is cleared. The initial value is 0
 */
#define FT8XX_CLEAR_COLOR_RGB(red,green,blue)  FT8XX_SWAP_IF_NEEDED( (0x02ul << 24) | (((uint32_t)(red) & 0xFF) << 16) | (((uint32_t)(green) & 0xFF) << 8) | (((uint32_t)(blue) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify clear value for the stencil buffer
 * @details The value of s is part of the graphics context
 * @param[in] s Value used when the stencil buffer is cleared. The initial value is 0
 */
#define FT8XX_CLEAR_STENCIL(s)  FT8XX_SWAP_IF_NEEDED( (0x11ul << 24) | (((uint32_t)(s) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify clear value for the tag buffer
 * @details The value of s is part of the graphics context
 * @param[in] t Value used when the tag buffer is cleared. The initial value is 0
 */
#define FT8XX_CLEAR_TAG(t)  FT8XX_SWAP_IF_NEEDED( (0x12ul << 24) | (((uint32_t)(t) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Set the current color alpha
 * @details Sets the alpha value applied to drawn elements - points, lines, and bitmaps. How the alpha value affects image pixels depends on BLEND_FUNC; the default behavior is a transparent blend
 * @param[in] alpha Alpha for the current color. The initial value is 255
 */
#define FT8XX_COLOR_A(alpha)  FT8XX_SWAP_IF_NEEDED( (0x10ul << 24) | (((uint32_t)(alpha) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Enable or disable writing of color components
 * @details The color mask controls whether the color values of a pixel are updated. Sometimes it is used to selectively update only the red, green, blue or alpha channels of the image. More often, it is used to completely disable color updates while updating the tag and stencil buffers
 * @param[in] r Enable or disable the red channel update of the FT8XX color buffer. The initial value is 1 and means enable
 * @param[in] g Enable or disable the green channel update of the FT8XX color buffer. The initial value is 1 and means enable
 * @param[in] b Enable or disable the blue channel update of the FT8XX color buffer. The initial value is 1 and means enable
 * @param[in] a Enable or disable the alpha channel update of the FT8XX color buffer. The initial value is 1 and means enable
 */
#define FT8XX_COLOR_MASK(r,g,b,a)  FT8XX_SWAP_IF_NEEDED( (0x20ul << 24) | (((uint32_t)(r) & 0x1) << 3) | (((uint32_t)(g) & 0x1) << 2) | (((uint32_t)(b) & 0x1) << 1) | (((uint32_t)(a) & 0x1) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Set the current color red, green and blue
 * @details Sets the red, green and blue values of the FT8XX color buffer which will be applied to the following draw operation
 * @param[in] red Red value for the current color. The initial value is 255
 * @param[in] green Green value for the current color. The initial value is 255
 * @param[in] blue Blue value for the current color. The initial value is 255
 */
#define FT8XX_COLOR_RGB(red,green,blue)  FT8XX_SWAP_IF_NEEDED( (0x04ul << 24) | (((uint32_t)(red) & 0xFF) << 16) | (((uint32_t)(green) & 0xFF) << 8) | (((uint32_t)(blue) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

//! @brief End the display list. FT8XX will ignore all the commands following this command
#define FT8XX_DISPLAY  FT8XX_SWAP_IF_NEEDED( 0x00ul << 24 )

//-----------------------------------------------------------------------------

/*! @brief End the display list. FT8XX will ignore all the commands following this command
 * @note It is recommended to have an END for each BEGIN. However, advanced users may avoid the usage of END in order to save space for extra graphics instructions in RAM_DL
 */
#define FT8XX_END  FT8XX_SWAP_IF_NEEDED( 0x21ul << 24 )

//-----------------------------------------------------------------------------

/*! @brief Execute commands at another location in the display list
 * @details CALL and RETURN have a 4 level stack in addition to the current pointer. Any additional CALL/RETURN done will lead to unexpected behavior
 * @param[in] dest Display list address (offset from RAM_DL) to be jumped. The valid range is from 0 to 8191
 */
#define FT8XX_JUMP(dest)  FT8XX_SWAP_IF_NEEDED( (0x1Eul << 24) | (((uint32_t)(dest) & 0xFFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the width of lines to be drawn with primitive LINES in 1/16 pixel precision
 * @details Sets the width of drawn lines. The width is the distance from the center of the line to the outermost drawn pixel, in units of 1/16 pixel. The valid range is from zero to 4095. i.e. from zero to 255 pixels.
 * Please note the LINE_WIDTH command will affect the LINES, LINE_STRIP, RECTS, EDGE_STRIP_A/B/R/L primitives
 * @param[in] width Line width in 1/16 pixel precision. The initial value is 16
 */
#define FT8XX_LINE_WIDTH(width)  FT8XX_SWAP_IF_NEEDED( (0x0Eul << 24) | (((uint32_t)(width) & 0xFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Execute a single command from a macro register
 * @param[in] m Macro registers to read. Value 0 means the FT8XX will fetch the command from REG_MACRO_0 to execute. Value 1 means the FT8XX will fetch the command from REG_MACRO_1 to execute. The content of REG_MACRO_0 or REG_MACRO_1 shall be a valid display list command, otherwise the behavior is undefined
 */
#define FT8XX_MACRO(m)  FT8XX_SWAP_IF_NEEDED( (0x25ul << 24) | (((uint32_t)(m) & 0x1) << 0) )

//-----------------------------------------------------------------------------

//! @brief No operation. Does nothing. May be used as a spacer in display lists, if required
#define FT8XX_NOP  FT8XX_SWAP_IF_NEEDED( 0x2Dul << 24 )

//-----------------------------------------------------------------------------

/*! @brief Specify the base address of the palette
 * @details Specify the base address in RAM_G for palette
 * @param[in] addr Address of palette in RAM_G, 2-byte alignment is required if pixel format is PALETTE4444 or PALETTE565. The initial value is RAM_G
 */
#define FT8XX_PALETTE_SOURCE(addr)  FT8XX_SWAP_IF_NEEDED( (0x2Aul << 24) | (((uint32_t)(addr) & 0x3FFFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the radius of points
 * @details Sets the size of drawn points. The width is the distance from the center of the point to the outermost drawn pixel, in units of 1/16 pixels
 * @param[in] size Point radius in 1/16 pixel precision. The initial value is 16. The valid range is from zero to 8191, i.e. from 0 to 511 pixels
 */
#define FT8XX_POINT_SIZE(size)  FT8XX_SWAP_IF_NEEDED( (0x0Dul << 24) | (((uint32_t)(size) & 0x1FFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Restore the current graphics context from the context stack
 * @details Restores the current graphics context, as described in section 4.1. Four levels of SAVE and RESTORE stacks are available in the FT8XX. Any extra RESTORE_CONTEXT will load the default values into the present context
 */
#define FT8XX_RESTORE_CONTEXT  FT8XX_SWAP_IF_NEEDED( 0x23ul << 24 )

//-----------------------------------------------------------------------------

/*! @brief Return from a previous CALL command
 * @details CALL and RETURN have 4 levels of stack in addition to the current pointer. Any additional CALL/RETURN done will lead to unexpected behavior
 */
#define FT8XX_RETURN  FT8XX_SWAP_IF_NEEDED( 0x24ul << 24 )

//-----------------------------------------------------------------------------

/*! @brief Push the current graphics context on the context stack
 * @details Saves the current graphics context, as described in section 4.1. Any extra SAVE_CONTEXT will throw away the earliest saved context
 */
#define FT8XX_SAVE_CONTEXT  FT8XX_SWAP_IF_NEEDED( 0x22ul << 24 )

//-----------------------------------------------------------------------------

/*! @brief Specify the size of the scissor clip rectangle
 * @details Sets the width and height of the scissor clip rectangle, which limits the drawing area
 * @param[in] width The width of the scissor clip rectangle, in pixels. The initial value is 2048. The value of zero will cause zero output on screen. The valid range is from zero to 2048
 * @param[in] height The height of the scissor clip rectangle, in pixels. The initial value is 2048. The value of zero will cause zero output on screen. The valid range is from zero to 2048
 */
#define FT8XX_SCISSOR_SIZE(width,height)  FT8XX_SWAP_IF_NEEDED( (0x1Cul << 24) | (((uint32_t)(width) & 0xFFF) << 12) | (((uint32_t)(height) & 0xFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the top left corner of the scissor clip rectangle
 * @details Sets the top-left position of the scissor clip rectangle, which limits the drawing area
 * @param[in] x The unsigned x coordinate of the scissor clip rectangle, in pixels. The initial value is 0. The valid range is from zero to 2047
 * @param[in] y The unsigned y coordinates of the scissor clip rectangle, in pixels. The initial value is 0. The valid range is from zero to 2047
 */
#define FT8XX_SCISSOR_XY(x,y)  FT8XX_SWAP_IF_NEEDED( (0x1Bul << 24) | (((uint32_t)(x) & 0x7FF) << 11) | (((uint32_t)(y) & 0x7FF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Set function and reference value for stencil testing
 * @details Stencil test rejects or accepts pixels depending on the result of the test function defined in func parameter, which operates on the current value in the stencil buffer against the reference value
 * @param[in] func Specifies the test function, one of NEVER, LESS, LEQUAL, GREATER, GEQUAL, EQUAL, NOTEQUAL, or ALWAYS. The initial value is ALWAYS
 * @param[in] ref Specifies the reference value for the stencil test. The initial value is 0
 * @param[in] mask Specifies a mask that is ANDed with the reference value and the stored stencil value. The initial value is 255
 */
#define FT8XX_STENCIL_FUNC(func,ref,mask)  FT8XX_SWAP_IF_NEEDED( (0x0Aul << 24) | (((uint32_t)(func) & 0xF) << 16) | (((uint32_t)(ref) & 0xFF) << 8) | (((uint32_t)(mask) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Control the writing of individual bits in the stencil planes
 * @details The value of mask is part of the graphics context
 * @param[in] mask The mask used to enable writing stencil bits. The initial value is 255
 */
#define FT8XX_STENCIL_MASK(mask)  FT8XX_SWAP_IF_NEEDED( (0x13ul << 24) | (((uint32_t)(mask) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

//! Stencil operation enumerator
typedef enum
{
  FT8XX_STENCIL_ZERO    = 0,
  FT8XX_STENCIL_KEEP    = 1,
  FT8XX_STENCIL_REPLACE = 2,
  FT8XX_STENCIL_INCR    = 3,
  FT8XX_STENCIL_DECR    = 4,
  FT8XX_STENCIL_INVERT  = 5,
} eFT8XX_StencilOp;

/*! @brief Set stencil test actions
 * @details The stencil operation specifies how the stencil buffer is updated. The operation selected depends on whether the stencil test passes or not.
 * @param[in] sfail Specifies the action to take when the stencil test fails, one of KEEP, ZERO, REPLACE, INCR, DECR, and INVERT. The initial value is KEEP (1)
 * @param[in] spass Specifies the action to take when the stencil test passes, one of the same constants as sfail. The initial value is KEEP (1)
 */
#define FT8XX_STENCIL_OP(sfail,spass)  FT8XX_SWAP_IF_NEEDED( (0x0Cul << 24) | (((uint32_t)(sfail) & 0x7) << 3) | (((uint32_t)(spass) & 0x7) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Attach the tag value for the following graphics objects drawn on the screen. The initial tag buffer value is 255
 * @details The initial value of the tag buffer of the FT8XX is specified by command CLEAR_TAG and takes effect by issuing command CLEAR. The TAG command can specify the value of the tag buffer of the FT8XX that applies to the graphics objects when they are drawn on the screen. This TAG value will be assigned to all the following objects, unless the TAG_MASK command is used to disable it. Once the following graphics objects are drawn, they are attached with the tag value successfully.
 * When the graphics objects attached with the tag value are touched, the register REG_TOUCH_TAG will be updated with the tag value of the graphics object being touched. If there are no TAG commands in one display list, all the graphics objects rendered by the display list will report the tag value as 255 in REG_TOUCH_TAG when they are touched
 * @param[in] s Tag value. Valid value range is from 1 to 255
 */
#define FT8XX_TAG(s)  FT8XX_SWAP_IF_NEEDED( (0x03ul << 24) | (((uint32_t)(s) & 0xFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Control the writing of the tag buffer
 * @details Every graphics object drawn on screen is attached with the tag value which is defined in the FT8XX tag buffer. The FT8XX tag buffer can be updated by the TAG command. The default value of the FT8XX tag buffer is determined by CLEAR_TAG and CLEAR commands. If there is no CLEAR_TAG command present in the display list, the default value in tag buffer shall be 0.
 * TAG_MASK command decides whether the FT8XX tag buffer takes the value from the default value of the FT8XX tag buffer or the TAG command of the display list
 * @param[in] mask Allow updates to the tag buffer. The initial value is one and it means the tag buffer of the FT8XX is updated with the value given by the TAG command. Therefore, the following graphics objects will be attached to the tag value given by the TAG command. The value zero means the tag buffer of the FT8XX is set as the default value, rather than the value given by TAG command in the display list
 */
#define FT8XX_TAG_MASK(mask)  FT8XX_SWAP_IF_NEEDED( (0x14ul << 24) | (((uint32_t)(mask) & 0x1) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Supply a vertex with fractional coordinates
 * @details Start the operation of graphics primitives at the specified screen coordinate, in the pixel precision defined by VERTEX_FORMAT.
 * The pixel precision depends on the value of VERTEX_FORMAT. The maximum range of coordinates depends on pixel precision and is described in the VERTEX_FORMAT instruction
 * @param[in] x Signed x-coordinate in units of pixel precision defined in command VERTEX_FORMAT, which by default is 1/16 pixel precision
 * @param[in] y Signed y-coordinate in units of pixel precision defined in command VERTEX_FORMAT, which by default is 1/16 pixel precision
 */
#define FT8XX_VERTEX2F(x,y)  FT8XX_SWAP_IF_NEEDED( (0x1ul << 30) | (((uint32_t)(x) & 0x7FFF) << 15) | (((uint32_t)(y) & 0x7FFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Supply a vertex with unsigned coordinates
 * @details Start the operation of graphics primitive at the specified coordinates in pixel precision.
 * The range of coordinates is from -16384 to +16383 in terms of single pixel unit. The handle and cell parameters are ignored unless the graphics primitive is specified as bitmap by command BEGIN, prior to this command
 * @param[in] x x-coordinate in pixels, from 0 to 511
 * @param[in] y y-coordinate in pixels, from 0 to 511
 * @param[in] handle Bitmap handle. The valid range is from 0 to 31
 * @param[in] cell Cell number. Cell number is the index of the bitmap with same bitmap layout and format. For example, for handle 31, the cell 65 means the character "A" in built in font 31
 */
#define FT8XX_VERTEX2II(x,y,handle,cell)  FT8XX_SWAP_IF_NEEDED( (0x2ul << 30) | (((uint32_t)(x) & 0x1FF) << 21) | (((uint32_t)(y) & 0x1FF) << 12) | (((uint32_t)(handle) & 0x1F) << 7) | (((uint32_t)(cell) & 0x7F) << 0) )

/*! @brief Specify the coordinates of a vertex in pixels (VERTEX2F with the default 1/16 pixel vertex format)
 * @details VERTEX2II is limited to the pixels 0 to 511 (9 bits), which is too small for the displays up to 800x600. This macro is a VERTEX2F in pixels, from -1024 to 1023 (15 bits in 1/16 pixel)
 * @warning The vertex format must be the default one (4 fractional bits, see #FT8XX_VERTEX_FORMAT), which is the case at the start of each display list
 * @param[in] x signed x-coordinate in pixel
 * @param[in] y signed y-coordinate in pixel
 */
#define FT8XX_VERTEX2F_PX(x,y)  FT8XX_VERTEX2F( ((int32_t)(x) * 16), ((int32_t)(y) * 16) )

//-----------------------------------------------------------------------------

/*! @brief Set the precision of VERTEX2F coordinates
 * @details VERTEX2F uses 15 bit signed numbers for its (X,Y) coordinates. This command controls the interpretation of these numbers by specifying the number of fractional bits. By varying the format, an application can trade range against precision
 * @param[in] frac Number of fractional bits in X,Y coordinates. Valid range is from 0 to 4. The initial value is 4. Units in pixel precision = 1 << frac. VERTEX2F range in pixels = int16_t / (1 << frac)
 */
#define FT8XX_VERTEX_FORMAT(frac)  FT8XX_SWAP_IF_NEEDED( (0x27ul << 24) | (((uint32_t)(frac) & 0x7) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the vertex transformation's X translation component
 * @details Specifies the offset added to vertex X coordinates. This command allows drawing to be shifted on the screen. The value of x is part of the graphics context
 * @param[in] x signed x-coordinate in 1/16 pixel. The initial value is 0
 */
#define FT8XX_VERTEX_TRANSLATE_X(x)  FT8XX_SWAP_IF_NEEDED( (0x2Bul << 24) | (((uint32_t)(x) & 0x1FFFF) << 0) )

//-----------------------------------------------------------------------------

/*! @brief Specify the vertex transformation's Y translation component
 * @details Specifies the offset added to vertex Y coordinates. This command allows drawing to be shifted on the screen. The value of y is part of the graphics context
 * @param[in] y signed y-coordinate in 1/16 pixel. The initial value is 0
 */
#define FT8XX_VERTEX_TRANSLATE_Y(y)  FT8XX_SWAP_IF_NEEDED( (0x2Cul << 24) | (((uint32_t)(y) & 0x1FFFF) << 0) )

//-----------------------------------------------------------------------------

//! Specific commands enumerator
typedef enum
{
  FT8XX_CMD_DLSTART      = 0x00, //!< Start a new display list
  FT8XX_CMD_SWAP         = 0x01, //!< Swap the current display list
  FT8XX_CMD_COLDSTART    = 0x32, //!< Set co-processor engine state to default values
  FT8XX_CMD_INTERRUPT    = 0x02, //!< Trigger interrupt #FT8XX_INT_CMDFLAG_EVENT
  FT8XX_CMD_APPEND       = 0x1E, //!< Append more commands to current display list
  FT8XX_CMD_REGREAD      = 0x19, //!< Read a register value
  FT8XX_CMD_MEMWRITE     = 0x1A, //!< Write bytes into memory
  FT8XX_CMD_INFLATE      = 0x22, //!< Decompress data into memory
  FT8XX_CMD_LOADIMAGE    = 0x24, //!< Load a JPEG or PNG image
  FT8XX_CMD_MEDIAFIFO    = 0x39, //!< Set up a streaming media FIFO in RAM_G
  FT8XX_CMD_PLAYVIDEO    = 0x3A, //!< Video playback
  FT8XX_CMD_VIDEOSTART   = 0x40, //!< Initialize video frame decoder
  FT8XX_CMD_VIDEOFRAME   = 0x41, //!< Load the next frame of video
  FT8XX_CMD_MEMCRC       = 0x18, //!< Compute a CRC-32 for memory
  FT8XX_CMD_MEMZERO      = 0x1C, //!< Write zero to a block of memory
  FT8XX_CMD_MEMSET       = 0x1B, //!< Fill memory with a byte value
  FT8XX_CMD_MEMCPY       = 0x1D, //!< Copy a block of memory
  FT8XX_CMD_BUTTON       = 0x0D, //!< Draw a button
  FT8XX_CMD_CLOCK        = 0x14, //!< Draw an analog clock
  FT8XX_CMD_FGCOLOR      = 0x0A, //!< Set the foreground color
  FT8XX_CMD_BGCOLOR      = 0x09, //!< Set the background color
  FT8XX_CMD_GRADCOLOR    = 0x34, //!< Set the 3D button highlight color
  FT8XX_CMD_GAUGE        = 0x13, //!< Draw a gauge
  FT8XX_CMD_GRADIENT     = 0x0B, //!< Draw a smooth color gradient
  FT8XX_CMD_KEYS         = 0x0E, //!< Draw a row of keys
  FT8XX_CMD_PROGRESS     = 0x0F, //!< Draw a progress bar
  FT8XX_CMD_SCROLLBAR    = 0x11, //!< Draw a scroll bar
  FT8XX_CMD_SLIDER       = 0x10, //!< Draw a slider
  FT8XX_CMD_DIAL         = 0x2D, //!< Draw a rotary dial control
  FT8XX_CMD_TOGGLE       = 0x12, //!< Draw a toggle switch
  FT8XX_CMD_TEXT         = 0x0C, //!< Draw text
  FT8XX_CMD_SETBASE      = 0x38, //!< Set the base for number output
  FT8XX_CMD_NUMBER       = 0x2E, //!< Draw number
  FT8XX_CMD_LOADIDENTITY = 0x26, //!< Set the current matrix to the identity matrix
  FT8XX_CMD_SETMATRIX    = 0x2A, //!< Write the current matrix to the display list
  FT8XX_CMD_GETMATRIX    = 0x33, //!< Retrieves the current matrix coefficients
  FT8XX_CMD_GETPTR       = 0x23, //!< Get the end memory address of data inflated by CMD_INFLATE
  FT8XX_CMD_GETPROPS     = 0x25, //!< Get the image properties decompressed by CMD_LOADIMAGE
  FT8XX_CMD_SCALE        = 0x28, //!< Apply a scale to the current matrix
  FT8XX_CMD_ROTATE       = 0x29, //!< Apply a rotation to the current matrix
  FT8XX_CMD_TRANSLATE    = 0x27, //!< Apply a translation to the current matrix
  FT8XX_CMD_CALIBRATE    = 0x15, //!< Execute the touch screen calibration routine
  FT8XX_CMD_SETROTATE    = 0x36, //!< Rotate the screen
  FT8XX_CMD_SPINNER      = 0x16, //!< Start an animated spinner
  FT8XX_CMD_SCREENSAVER  = 0x2F, //!< Start an animated screensaver
  FT8XX_CMD_SKETCH       = 0x30, //!< Start a continuous sketch update
  FT8XX_CMD_STOP         = 0x17, //!< Stop any of spinner, screensaver or sketch
  FT8XX_CMD_SETFONT      = 0x2B, //!< Set up a custom font
  FT8XX_CMD_SETFONT2     = 0x3B, //!< Set up a custom font
  FT8XX_CMD_SETSCRATCH   = 0x3C, //!< Set the scratch bitmap for widget use
  FT8XX_CMD_ROMFONT      = 0x3F, //!< Load a ROM font into bitmap handle
  FT8XX_CMD_TRACK        = 0x2C, //!< Track touches for a graphics object
  FT8XX_CMD_SNAPSHOT     = 0x1F, //!< Take a snapshot of the current screen
  FT8XX_CMD_SNAPSHOT2    = 0x37, //!< Take a snapshot of part of the current screen
  FT8XX_CMD_SETBITMAP    = 0x43, //!< Set up display list for bitmap
  FT8XX_CMD_LOGO         = 0x31, //!< Play FTDI logo animation
  FT8XX_CMD_CSKETCH      = 0x35, //!< [Deprecated] Start a continuous sketch update
} eFT8XX_SpeCmd;

/*! @brief Set the specific command
 * @param[in] cmd Is the command to generate
 */
#define FT8XX_CMD(cmd)  FT8XX_SWAP_IF_NEEDED( 0xFFFFFF00ul | ((uint32_t)(cmd) & 0xFF) )

/*! @brief Transform a uint32_t params into a uint32_t data
 * @param[in] param1 Is the param to set
 * @return The uint32_t to send following the command
 */
#define FT8XX_PARAM_TO_UINT32(param1)  FT8XX_SWAP_IF_NEEDED( (uint32_t)(param1) )

/*! @brief Transform 2 uint16_t params into a uint32_t data
 * @param[in] param1 Is the first to appears in the param list (at LSB)
 * @param[in] param2 Is the second to appears in the param list (at MSB)
 * @return The uint32_t to send following the command
 */
#define FT8XX_2PARAM_TO_UINT32(param1,param2)  FT8XX_SWAP_IF_NEEDED( (((uint32_t)(param1) & 0xFFFF) <<  0)  \
                                                                   | (((uint32_t)(param2) & 0xFFFF) << 16) )

/*! @brief Transform 4 uint8_t params into a uint32_t data
 * @param[in] param1 Is the first to appears in the param list (at LSB)
 * @param[in] param2 Is the second to appears in the param list
 * @param[in] param3 Is the third to appears in the param list
 * @param[in] param4 Is the fourth to appears in the param list (at MSB)
 * @return The uint32_t to send following the command
 */
#define FT8XX_4PARAM_TO_UINT32(param1,param2,param3,param4) FT8XX_SWAP_IF_NEEDED( (((uint32_t)(param1) & 0xFF) <<  0)  \
                                                                                | (((uint32_t)(param2) & 0xFF) <<  8)  \
                                                                                | (((uint32_t)(param3) & 0xFF) << 16)  \
                                                                                | (((uint32_t)(param4) & 0xFF) << 24) )

//! Options enumerator. List of all available values for "option" parameter
PACKENUM(eFT8XX_OptionsParam, uint16_t)
{
  FT8XX_OPT_3D         =     0, //!< 3D effect
  FT8XX_OPT_RGB565     =     0, //!< Decode the source image to RGB565 format
  FT8XX_OPT_MONO       =     1, //!< Decode the source JPEG image to L8 format, i.e., monochrome
  FT8XX_OPT_NODL       =     2, //!< No display list commands generated
  FT8XX_OPT_FLAT       =   256, //!< No 3D effect
  FT8XX_OPT_SIGNED     =   256, //!< The number is treated as a 32 bit signed integer
  FT8XX_OPT_CENTERX    =   512, //!< Horizontally-centred style
  FT8XX_OPT_CENTERY    =  1024, //!< Vertically centred style
  FT8XX_OPT_CENTER     =  1536, //!< Horizontally and vertically centred style
  FT8XX_OPT_RIGHTX     =  2048, //!< Right justified style
  FT8XX_OPT_NOBACK     =  4096, //!< No background drawn
  FT8XX_OPT_NOTICKS    =  8192, //!< No Ticks
  FT8XX_OPT_NOHM       = 16384, //!< No hour and minute hands
  FT8XX_OPT_NOPOINTER  = 16384, //!< No pointer
  FT8XX_OPT_NOSECS     = 32768, //!< No second hands
  FT8XX_OPT_NOHANDS    = 49152, //!< No hands
  FT8XX_OPT_NOTEAR     =     4, //!< Synchronize video updates to the display blanking interval, avoiding horizontal "tearing" artefacts
  FT8XX_OPT_FULLSCREEN =     8, //!< Zoom the video so that it fills as much of the screen as possible
  FT8XX_OPT_MEDIAFIFO  =    16, //!< Source video data from the defined media FIFO
  FT8XX_OPT_SOUND      =    32, //!< Decode the audio data
} UNPACKENUM(eFT8XX_OptionsParam);
CONTROL_ITEM_SIZE(eFT8XX_OptionsParam, 2);
typedef eFT8XX_OptionsParam setFT8XX_OptionsParam; //!< Set of options


//! Loadimage options enumerator. List of all available values for "option" parameter of `CMD_LOADIMAGE`
PACKENUM(eFT8XX_LoadImageOptParam, uint16_t)
{
  FT8XX_LOADIMAGE_OPT_RGB565    = FT8XX_OPT_RGB565    , //!< Decode the source image to RGB565 format
  FT8XX_LOADIMAGE_OPT_MONO      = FT8XX_OPT_MONO      , //!< Decode the source JPEG image to L8 format, i.e., monochrome
  FT8XX_LOADIMAGE_OPT_NODL      = FT8XX_OPT_NODL      , //!< No display list commands generated
  FT8XX_LOADIMAGE_OPT_MEDIAFIFO = FT8XX_OPT_MEDIAFIFO , //!< Source image data from the defined media FIFO
} UNPACKENUM(eFT8XX_LoadImageOptParam);
// The values fit in 8 bits: the compiler can pack this enum in 1 byte, so its size is not checked
typedef eFT8XX_LoadImageOptParam setFT8XX_LoadImageOptParam; //!< Set of loadimage options

//! Object options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_BUTTON, #FT8XX_CMD_CLOCK, #FT8XX_CMD_KEYS, #FT8XX_CMD_GAUGE, #FT8XX_CMD_SLIDER, #FT8XX_CMD_DIAL, #FT8XX_CMD_TOGGLE, #FT8XX_CMD_PROGRESS, #FT8XX_CMD_SCROLLBAR
PACKENUM(eFT8XX_ObjectOptParam, uint16_t)
{
  FT8XX_OBJECT_OPT_3D   = FT8XX_OPT_3D  , //!< 3D effect
  FT8XX_OBJECT_OPT_FLAT = FT8XX_OPT_FLAT, //!< No 3D effect
} UNPACKENUM(eFT8XX_ObjectOptParam);
CONTROL_ITEM_SIZE(eFT8XX_ObjectOptParam, 2);
typedef eFT8XX_ObjectOptParam setFT8XX_ObjectOptParam; //!< Set of object options

//! Number options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_NUMBER
PACKENUM(eFT8XX_NumberOptParam, uint16_t)
{
  FT8XX_NUMBER_OPT_SIGNED  = FT8XX_OPT_SIGNED , //!< The number is treated as a 32 bit signed integer
  FT8XX_NUMBER_OPT_CENTERX = FT8XX_OPT_CENTERX, //!< Horizontally-centred style
  FT8XX_NUMBER_OPT_CENTERY = FT8XX_OPT_CENTERY, //!< Vertically centred style
  FT8XX_NUMBER_OPT_CENTER  = FT8XX_OPT_CENTER , //!< Horizontally and vertically centred style
  FT8XX_NUMBER_OPT_RIGHTX  = FT8XX_OPT_RIGHTX , //!< Right justified style
} UNPACKENUM(eFT8XX_NumberOptParam);
CONTROL_ITEM_SIZE(eFT8XX_NumberOptParam, 2);
typedef eFT8XX_NumberOptParam setFT8XX_NumberOptParam; //!< Set of number options

//! Text options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_TEXT
PACKENUM(eFT8XX_TextOptParam, uint16_t)
{
  FT8XX_TEXT_OPT_CENTERX = FT8XX_OPT_CENTERX, //!< Horizontally-centred style
  FT8XX_TEXT_OPT_CENTERY = FT8XX_OPT_CENTERY, //!< Vertically centred style
  FT8XX_TEXT_OPT_CENTER  = FT8XX_OPT_CENTER , //!< Horizontally and vertically centred style
  FT8XX_TEXT_OPT_RIGHTX  = FT8XX_OPT_RIGHTX , //!< Right justified style
} UNPACKENUM(eFT8XX_TextOptParam);
CONTROL_ITEM_SIZE(eFT8XX_TextOptParam, 2);
typedef eFT8XX_TextOptParam setFT8XX_TextOptParam; //!< Set of text options

//! Keys options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_KEYS
PACKENUM(eFT8XX_KeysOptParam, uint16_t)
{
  FT8XX_KEYS_OPT_3D      = FT8XX_OPT_3D     , //!< 3D effect
  FT8XX_KEYS_OPT_FLAT    = FT8XX_OPT_FLAT   , //!< No 3D effect
  FT8XX_KEYS_OPT_CENTERX = FT8XX_OPT_CENTERX, //!< Horizontally-centred style
  FT8XX_KEYS_OPT_CENTERY = FT8XX_OPT_CENTERY, //!< Vertically centred style
  FT8XX_KEYS_OPT_CENTER  = FT8XX_OPT_CENTER , //!< Horizontally and vertically centred style
  FT8XX_KEYS_OPT_RIGHTX  = FT8XX_OPT_RIGHTX , //!< Right justified style
} UNPACKENUM(eFT8XX_KeysOptParam);
CONTROL_ITEM_SIZE(eFT8XX_KeysOptParam, 2);
typedef eFT8XX_KeysOptParam setFT8XX_KeysOptParam; //!< Set of keys options

//! Gauge options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_GAUGE
PACKENUM(eFT8XX_GaugeOptParam, uint16_t)
{
  FT8XX_GAUGE_OPT_3D        = FT8XX_OPT_3D       , //!< 3D effect
  FT8XX_GAUGE_OPT_FLAT      = FT8XX_OPT_FLAT     , //!< No 3D effect
  FT8XX_GAUGE_OPT_NOBACK    = FT8XX_OPT_NOBACK   , //!< No background drawn
  FT8XX_GAUGE_OPT_NOPOINTER = FT8XX_OPT_NOPOINTER, //!< No pointer
} UNPACKENUM(eFT8XX_GaugeOptParam);
CONTROL_ITEM_SIZE(eFT8XX_GaugeOptParam, 2);
typedef eFT8XX_GaugeOptParam setFT8XX_GaugeOptParam; //!< Set of gauge options

//! Clock options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_CLOCK
PACKENUM(eFT8XX_ClockOptParam, uint16_t)
{
  FT8XX_CLOCK_OPT_3D        = FT8XX_OPT_3D       , //!< 3D effect
  FT8XX_CLOCK_OPT_FLAT      = FT8XX_OPT_FLAT     , //!< No 3D effect
  FT8XX_CLOCK_OPT_NOBACK    = FT8XX_OPT_NOBACK   , //!< No background drawn
  FT8XX_CLOCK_OPT_NOTICKS   = FT8XX_OPT_NOTICKS  , //!< No Ticks
  FT8XX_CLOCK_OPT_NOHM      = FT8XX_OPT_NOHM     , //!< No hour and minute hands
  FT8XX_CLOCK_OPT_NOSECS    = FT8XX_OPT_NOSECS   , //!< No second hands
  FT8XX_CLOCK_OPT_NOHANDS   = FT8XX_OPT_NOHANDS  , //!< No hands
} UNPACKENUM(eFT8XX_ClockOptParam);
CONTROL_ITEM_SIZE(eFT8XX_ClockOptParam, 2);
typedef eFT8XX_ClockOptParam setFT8XX_ClockOptParam; //!< Set of clock options

//! Playvideo options enumerator. List of all available values for "option" parameter of #FT8XX_CMD_PLAYVIDEO
PACKENUM(eFT8XX_PlayvideoOptParam, uint16_t)
{
  FT8XX_PLAYVIDEO_OPT_NOTEAR     = FT8XX_OPT_NOTEAR    , //!< Synchronize video updates to the display blanking interval, avoiding horizontal "tearing" artefacts
  FT8XX_PLAYVIDEO_OPT_FULLSCREEN = FT8XX_OPT_FULLSCREEN, //!< Zoom the video so that it fills as much of the screen as possible
  FT8XX_PLAYVIDEO_OPT_MEDIAFIFO  = FT8XX_OPT_MEDIAFIFO , //!< Source video data from the defined media FIFO
  FT8XX_PLAYVIDEO_OPT_SOUND      = FT8XX_OPT_SOUND     , //!< Decode the audio data
} UNPACKENUM(eFT8XX_PlayvideoOptParam);
// The values fit in 8 bits: the compiler can pack this enum in 1 byte, so its size is not checked
typedef eFT8XX_PlayvideoOptParam setFT8XX_PlayvideoOptParam; //!< Set of playvideo options

//-----------------------------------------------------------------------------

#define FT8XX_TEXT_BUFFER_SIZE_ALIGNED  ( (FT8XX_TEXT_BUFFER_SIZE + 3) & (~0x3) ) //!< Text buffer size rounded up to the next 4-byte boundary for SPI command alignment
#define FT8XX_TEXT_BUFFER_TOTAL_SIZE    ( FT8XX_TEXT_BUFFER_SIZE_ALIGNED + 4 )    //!< Total buffer size including worst-case 4 bytes of null padding when text is already aligned

//! Text buffer to uint32_t array conversion. Will manage the alignment
PACKITEM
typedef union ___PACKED___
{
  uint32_t Uint32[FT8XX_TEXT_BUFFER_TOTAL_SIZE / sizeof(uint32_t)];
  char     Text[FT8XX_TEXT_BUFFER_TOTAL_SIZE];
} FT8XX_TextBuffer;
UNPACKITEM;
FT8XX_CONTROL_MULTIPLE_OF(FT8XX_TextBuffer, 4); // Check alignment

//-----------------------------------------------------------------------------

//! Load image source data position enumerator
typedef enum
{
  FT8XX_SourceDataInCmd,  //!< Load image source data loaded with the command #FT8XX_CMD_LOADIMAGE in the buffer
  FT8XX_SourceDataInFIFO, //!< Load image source data loaded in the RAM_G FIFO
  FT8XX_SourceDataAuto,   //!< Auto-select load image source data. It will put source data into the command buffer if there is enough free space, else in the FIFO if its size is sufficient. If FIFO space is too small, it will check the command buffer and if not possible, fail
} eFT8XX_LoadImageSourceData;

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// FT8XX Driver API
//********************************************************************************************************************

/*! @brief Driver Internal data flags
 * @details When configuring the FT8XX device, some information will be stored in order to speed-up the driver
 * -----CCCCCCCCCCF NNNNNNTMPPPPPEDD (bits 31 to 0)
 * D -> eFT8XX_Devices
 * E -> `#define FT8XX_USE_EXTRA_DUMMY_BYTE_ON_READ  ((uint32_t)(0x1u << 2))`
 * P -> enum FT8XX_PD_ROMS_CmdParam
 * M -> Multi-touch
 * T -> DMA transfer in progress
 * N -> Transaction number
 * F -> FT80X family
 * C -> Count of commands of the DMA transfer in progress (FT8XX_CMD_SendCommandsWithDMA()), 0 if the transfer is not a transfer of commands
 */
typedef uint32_t TFT8XXinternal; //!< Alias for Driver Internal data flags

#define FT8XX_FT80X_FAMILY       ( 1u << 16 )                          //!< The device is a FT800 or a FT801 (the register addresses are translated, see `FT8XX_USE_FT80X`)
#if defined(FT8XX_ONLY_FT80X)
#  define FT8XX_IS_FT80X(value)  ((void)(value), true)                 //!< With `FT8XX_ONLY_FT80X` the driver only supports the FT800 and FT801
#elif defined(FT8XX_USE_FT80X)
#  define FT8XX_IS_FT80X(value)  (((value) & FT8XX_FT80X_FAMILY) != 0) //!< Is the device a FT80X (FT800 or FT801)?
#else
#  define FT8XX_IS_FT80X(value)  (false)                               //!< Without `FT8XX_USE_FT80X` the driver only supports the FT810 to FT813
#endif

#define FT8XX_DMA_TRANSFER_IN_PROGRESS_Pos        ( 9 )
#define FT8XX_DMA_TRANSFER_IN_PROGRESS            ( 1u << FT8XX_DMA_TRANSFER_IN_PROGRESS_Pos )                           // DMA transfer in progress
#define FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(value)  (((uint16_t)(value) & (1u << FT8XX_DMA_TRANSFER_IN_PROGRESS_Pos)) > 0) // Is DMA transfer in progress?
#define FT8XX_NO_DMA_TRANSFER_IN_PROGRESS_SET     (~FT8XX_DMA_TRANSFER_IN_PROGRESS)            // Mask to set no DMA transfer to the device

#define FT8XX_TRANSACTION_NUMBER_Pos           ( 10 )
#define FT8XX_TRANSACTION_NUMBER_Mask          ( 0x3F << FT8XX_TRANSACTION_NUMBER_Pos )
#define FT8XX_TRANSACTION_NUMBER_SET(value)    (((uint16_t)(value) << FT8XX_TRANSACTION_NUMBER_Pos) & FT8XX_TRANSACTION_NUMBER_Mask) // Set the transaction number to internal config
#define FT8XX_TRANSACTION_NUMBER_GET(value)    (((uint16_t)(value) & FT8XX_TRANSACTION_NUMBER_Mask) >> FT8XX_TRANSACTION_NUMBER_Pos) // Get the transaction number of internal config
#define FT8XX_TRANSACTION_NUMBER_CLEAR(value)  value &= ~FT8XX_TRANSACTION_NUMBER_Mask // Clears the transaction number of internal config

#define FT8XX_DMA_CMD_WORDS_Pos         ( 17 )
#define FT8XX_DMA_CMD_WORDS_Mask        ( 0x3FFu << FT8XX_DMA_CMD_WORDS_Pos )
#define FT8XX_DMA_CMD_WORDS_SET(value)  (((uint32_t)(value) << FT8XX_DMA_CMD_WORDS_Pos) & FT8XX_DMA_CMD_WORDS_Mask)  // Set the count of commands of the DMA transfer to internal config
#define FT8XX_DMA_CMD_WORDS_GET(value)  (((uint32_t)(value) & FT8XX_DMA_CMD_WORDS_Mask) >> FT8XX_DMA_CMD_WORDS_Pos)  // Get the count of commands of the DMA transfer of internal config

#define FT8XX_MULTI_TOUCH             ( 0x1u << 8 )                                 // FT8XX is configured as multi-touch
#define FT8XX_USE_MULTI_TOUCH(value)  (((uint16_t)(value) & FT8XX_MULTI_TOUCH) > 0) // Is FT8XX is configured to use multi-touch?

//-----------------------------------------------------------------------------

typedef struct FT8XX FT8XX; //!< Typedef of FT8XX device object structure

//-----------------------------------------------------------------------------

/*! @brief Function that gives the current millisecond of the system to the driver
 *
 * This function will be called when the driver needs to get current millisecond
 * @return Returns the current millisecond of the system
 */
typedef uint32_t (*GetCurrentms_Func)(void);

/*! @brief Function that generate a delay in µs of the system to the driver
 *
 * This function will be called when the driver needs to delay in microseconds
 * @param[in] us Is the delay in microsecond needed
 */
typedef void (*Delayus_Func)(uint32_t us);

/*! @brief Optional yield function called during busy-wait loops
 *
 * This function will be called when the driver is waiting in a polling loop,
 * allowing the RTOS scheduler to run other tasks or the MCU to enter low-power idle.
 * If set to NULL, the driver performs pure busy-wait.
 */
typedef void (*Yield_Func)(void);

/*! @brief Optional function called when the co-processor was in error and has been reset by the driver
 *
 * The frame in progress is lost: the application can draw it again. It is called from the function that detected the error (before it returns ERR__COPROCESSOR_ERROR),
 * with no command in progress: it can use the driver, but a call that sends commands may report the same error again if the cause is still there
 * @param[in] *pComp Is the pointed structure of the device that was reset
 */
typedef void (*CoprocessorError_Func)(FT8XX *pComp);

//-----------------------------------------------------------------------------

//! FT8XX device object structure
struct FT8XX
{
  //--- Device configuration ---
  void *UserDriverData;                     //!< Optional, can be used to store driver data or NULL
  TFT8XXinternal InternalConfig;            //!< DO NOT USE OR CHANGE THIS VALUE, IT'S THE INTERNAL DRIVER CONFIGURATION
  struct Cache                              //!< This is the device cache structure to speed up the driver
  {
    uint32_t WriteBufferPointer;            //!< [Co-processor engine] Command buffer write pointer cache
    uint32_t ReadBufferPointer;             //!< [Co-processor engine] Command buffer read pointer cache
    uint_fast8_t UpdateCount;               //!< Current count of update for #FT8XX_CMD_StartUpdate() and #FT8XX_CMD_EndUpdate()
  } Cache;
  struct RAM_G_FIFO                         //!< This is the device RAM_G FIFO structure to speed up the driver
  {
    uint32_t RAMG_WriteBufferPointer;       //!< [Co-processor engine] RAM_G FIFO buffer write pointer cache. Add (#RamFT8XX_RAM_G_StartAddress + #FT81X_RAM_G_SIZE - `pComp->RAMG_FIFOsize`) to get the real address
    uint32_t RAMG_ReadBufferPointer;        //!< [Co-processor engine] RAM_G FIFO buffer read pointer cache. Add (#RamFT8XX_RAM_G_StartAddress + #FT81X_RAM_G_SIZE - `pComp->RAMG_FIFOsize`) to get the real address
    uint32_t RAMG_FIFOsize;                 //!< [Co-processor engine] RAM_G FIFO size used for size check
    uint32_t RAMG_DMAbytes;                 //!< [Co-processor engine] Bytes of the DMA transfer to the RAM_G FIFO in progress, the write pointer moves at its end
  } RAM_G_FIFO;

  //--- Interface driver params and call functions ---
#ifdef FT8XX_BOTH_DEFINED
  eFT8XX_Interface Interface;               //!< Interface to use with this device. The I2C interface is only available on the FT800 and FT801
#endif
  union
  {
#ifdef FT8XX_I2C_DEFINED
    struct
    {
      uint8_t I2Caddress;                   //!< I2C address of the device (0x40 to 0x4E, even). Use #FT8XX_I2C_ADDRESS
#  ifdef USE_DYNAMIC_INTERFACE
      I2C_Interface* I2C;                   //!< This is the I2C_Interface descriptor pointer that will be used to communicate with the device
#  else
      I2C_Interface I2C;                    //!< This is the I2C_Interface descriptor that will be used to communicate with the device
#  endif
    };
#endif
#ifdef FT8XX_SPI_DEFINED
    struct
    {
      uint8_t SPIchipSelect;                //!< This is the Chip Select index that will be set at the call of a transfer
#  ifdef USE_DYNAMIC_INTERFACE
      SPI_Interface* SPI;                   //!< This is the SPI_Interface descriptor pointer that will be used to communicate with the device
#  else
      SPI_Interface SPI;                    //!< This is the SPI_Interface descriptor that will be used to communicate with the device
#  endif
    };
#endif
  };
  uint32_t InterfaceClockSpeed;             //!< SPI/Dual-SPI/Quad-SPI nominal clock speed, or I2C clock speed (maximum #FT8XX_I2CCLOCK_MAX)
#ifdef USE_DYNAMIC_INTERFACE
  GPIO_Interface* PD;                       //!< This is the GPIO_Interface descriptor pointer that will be used to communicate with the PD pin of the device (Can be set to NULL if not used)
#else
  GPIO_Interface PD;                        //!< This is the GPIO_Interface descriptor that will be used to communicate with the PD pin of the device (Set fnGPIO_SetState to NULL if not used)
#endif

  //--- Time call function ---
  GetCurrentms_Func fnGetCurrentms;         //!< [MANDATORY] Returns current system time in milliseconds
  Delayus_Func fnDelayus;                   //!< [REQUIRED] when using FT8XX_INTERNAL_OSC (needed for precise clock trimming). [OPTIONAL] Delay function in microseconds. If NULL, FT8XX_DELAY_ms() falls back to busy-wait via fnGetCurrentms
  Yield_Func fnYield;                       //!< [OPTIONAL] Called during busy-wait loops (NULL = pure busy-wait)
  CoprocessorError_Func fnCoprocessorError; //!< [OPTIONAL] Called after the driver reset the co-processor following an error, for example a display list that is too long (NULL = nothing)

  //--- GPIO configuration ---
  uint16_t GPIOsOutDir;                     //!< GPIOs pins direction as written in REG_GPIOX_DIR (0 = set to input ; 1 = set to output, DISP is always an output). Used to speed up direction change
  uint16_t GPIOsOutLevel;                   //!< GPIOs pins output level (0 = set to '0' ; 1 = set to '1'). Used to speed up output change. Bit 9 is the INT_N output type of the FT81X, set by Init_FT8XX()
};

//! This unique ID is a helper for pointer recognition when using USE_GENERICS_DEFINED for generic call of GPIO or PORT use (using GPIO_Interface.h)
#define FT8XX_UNIQUE_ID  ( (((uint32_t)'F' << 0) ^ ((uint32_t)'T' << 6) ^ ((uint32_t)'8' << 12) ^ ((uint32_t)'X' << 18) ^ ((uint32_t)'X' << 24)) + (sizeof(struct FT8XX) << 19) )

//-----------------------------------------------------------------------------

//! FT8XX display configuration structure
typedef struct FT8XX_DisplayConfig
{
  //--- Horizontal configuration ---
  uint16_t Hsize;                       //!< Horizontal display pixel count (Width)
  uint16_t Hcycle;                      //!< Horizontal total cycle count
  uint16_t Hoffset;                     //!< Horizontal display start offset
  uint16_t Hsync0;                      //!< Horizontal sync fall offset
  uint16_t Hsync1;                      //!< Horizontal sync rise offset

  //--- Vertical configuration ---
  uint16_t Vsize;                       //!< Vertical display pixel count (Height)
  uint16_t Vcycle;                      //!< Vertical total cycle count
  uint16_t Voffset;                     //!< Vertical display start offset
  uint16_t Vsync0;                      //!< Vertical sync fall offset
  uint16_t Vsync1;                      //!< Vertical sync rise offset

  //--- Controller configuration ---
  uint8_t Swizzle;                      //!< Output RGB signal swizzle
  uint8_t PCLKdiv;                      //!< PCLK frequency divider (divide the #FT8XX_Config.FclkClockFrequency)
  eFT8XX_PCLKpolarity PCLKpolarity;     //!< PCLK polarity
  eFT8XX_CSPREADtime ClkSpreadTime;     //!< Output clock spreading enable
  bool EnableDither;                    //!< Output dither enable
  eFT8XX_ScreenRotation ScreenRotation; //!< Screen rotation control. Allow normal/mirrored/inverted for landscape or portrait orientation
} FT8XX_DisplayConfig;

//********************************************************************************************************************


/*! @brief Get actual device of the FT8XX
 *
 * @param[in] *pComp Is the pointed structure of the device
 * @param[out] *device Is the device found (FT810, FT811, FT812, or FT813)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetDeviceID(FT8XX *pComp, eFT8XX_Devices* device);

//********************************************************************************************************************


/*! @brief Read data from a register of the FT8XX
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the register address where data will be read in the FT8XX
 * @param[out] *data Is where the register's data will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ReadRegister(FT8XX *pComp, const eFT8XX_Registers address, uint32_t* const data);

/*! @brief Write data to a register of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the register address where data will be written in the FT8XX
 * @param[in] *data Is the data to write to the register
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_WriteRegister(FT8XX *pComp, const eFT8XX_Registers address, const uint32_t data);

/*! @brief Check if there is a DMA communication with the FT8XX device
 * @details Call this function to know the state of the transfer started by a function `...WithDMA()`. When the DMA has just finished the transfer, the driver refreshes its own DMA state and, for a transfer of
 * commands, updates the write pointer of the command buffer: the co-processor then executes them. ERR_NONE: no transfer in progress, the last one is complete. ERR__SPI_BUSY or ERR__I2C_BUSY: in progress.
 * Every function of the driver that uses the bus calls this function first: while a transfer is in progress they do nothing and return the same busy error
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CheckDMA(FT8XX *pComp);

/*! @brief Send an internal command to the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] command Is the command address where parameter will be written in the FT8XX
 * @param[in] parameter Is the parameter to write to the command
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SendInternalCommand(FT8XX *pComp, const eFT8XX_Commands command, const uint8_t parameter);

//-----------------------------------------------------------------------------


/*! @brief Check the command buffer space available of the FT8XX
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] requested Is the size to check
 * @param[in] wait If 'true', the function will wait until there is enough space requested available. In case of update in progress, the 'wait' function will not be available
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_CheckTheSpaceAvailable(FT8XX *pComp, const uint16_t requested, const bool wait);

/*! @brief Start updating the content of the frame of the FT8XX device
 * @details This function helps you optimize your app's rendering efficiency by reducing updates of write pointer between commands.
 * Before you render a frame, you might need to respond to interactions with your content and update your app's data structures before you render the frame.
 * Call this function immediately before you start that work, and call #FT8XX_CMD_EndUpdate() as soon as you finish
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_StartUpdate(FT8XX *pComp);

/*! @brief Send commands to the command buffer of the FT8XX device
 * @details If not in an update and there is not enough space available, this function will wait until there is enough space available
 * @warning A display list holds #FT8XX_DL_MAX_ENTRIES commands (the final DISPLAY included). Sending more puts the co-processor in error: this function (or the next one that reads the co-processor) returns
 * ERR__COPROCESSOR_ERROR after having reset the co-processor, and the frame is lost. With `FT8XX_CHECK_DL_OVERFLOW` defined, ERR__OVERFLOW is returned before sending the commands that would not fit
 * @note #FT8XX_StartDisplayList(), #FT8XX_EndDisplayList(), #FT8XX_SwapDisplayList() and #FT8XX_AppendToDisplayList() are never refused by the overflow check, so that a frame can always be finished
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *commands Is the array of commands to send
 * @param[in] count Is the count of commands (not the byte size) in the array to send
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_SendCommands(FT8XX *pComp, const uint32_t* commands, size_t count);

/*! @brief Send commands to the command buffer of the FT8XX device with DMA
 * @details Same as #FT8XX_CMD_SendCommands() with a non-blocking transfer of the commands: the function waits for the space in the command buffer, sends the address, then asks the interface a non-blocking
 * transfer and returns. It can be used inside and outside an update. Returned values:
 *
 * - ERR__SPI_BUSY or ERR__I2C_BUSY: the transfer is started. Call #FT8XX_CheckDMA() until it returns ERR_NONE: the commands are then queued (inside an update, #FT8XX_CMD_EndUpdate() executes them as usual)
 *
 * - ERR_NONE: the interface made a blocking transfer (no DMA), the commands are sent
 *
 * - ERR__SPI_OTHER_BUSY or ERR__I2C_OTHER_BUSY: nothing is sent because a transfer is in progress (of this device, or of the bus), call the function again later
 * @warning The commands shall stay valid and unchanged up to the end of the transfer (static or global array, not a local one if the function that owns it returns before)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *commands Is the array of commands to send
 * @param[in] count Is the count of commands (not the byte size) in the array to send
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_SendCommandsWithDMA(FT8XX *pComp, const uint32_t* commands, size_t count);

/*! @brief End updating the content of the frame of the FT8XX device
 * @details Indicates that you finished updating the frame content and you need to render the frame
 * Before you render a frame, you might need to respond to interactions with your content and update your app's data structures before you render the frame.
 * Call #FT8XX_CMD_StartUpdate() immediately before you start that work, and call this function as soon as you finish
 * @note If the function is called without previous FT8XX_CMD_StartUpdate(), the result is simply a no-op on the controller
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_EndUpdate(FT8XX *pComp);

/*! @brief Abort an in-progress update batch and release the bus
 * @details Call this when an error occurs between FT8XX_CMD_StartUpdate() and
 * FT8XX_CMD_EndUpdate() to restore the driver to a clean state.
 * This will deassert CS and reset the update nesting counter.
 * @code
 *  Error = FT8XX_CMD_StartUpdate(pComp);
 *  if (Error != ERR_NONE) return Error;
 *
 *  Error = FT8XX_CMD_SendCommands(pComp, cmds, count);
 *  if (Error != ERR_NONE)
 *  {
 *    FT8XX_CMD_AbortUpdate(pComp);  // Clean recovery
 *    return Error;
 *  }
 *
 *  Error = FT8XX_CMD_EndUpdate(pComp);
 * @endcode
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_AbortUpdate(FT8XX *pComp);

/*! @brief Wait until the end of the GPU command FIFO processing of the FT8XX device
 * @details Wait until ReadBufferPointer equals the WriteBufferPointer indicating that the GPU has processed all of the commands in the circular command buffer
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_WaitEndGPUprocess(FT8XX *pComp);

/*! @brief Wait until the end of the GPU command FIFO processing of the FT8XX device, with a timeout given by the call
 * @details Same as #FT8XX_CMD_WaitEndGPUprocess() whose timeout is #FT8XX_GPU_PROCESS_TIMEOUT_MS. Use it for the commands that take long (decoding of a big image, CMD_LOGO...)
 * @warning The co-processor writes 0 in REG_CMD_READ and REG_CMD_WRITE at the end of CMD_LOGO and the host must not access the chip during its 2.5 s: wait before calling, then set #FT8XX.Cache to 0
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] timeoutMs Is the maximum time to wait, in milliseconds
 * @return Returns an #eERRORRESULT value enum. ERR__DEVICE_TIMEOUT if the co-processor is still busy at the end of the timeout
 */
eERRORRESULT FT8XX_CMD_WaitEndGPUprocessTimeout(FT8XX *pComp, uint32_t timeoutMs);

/*! @brief Send the data of a command to the command buffer of the FT8XX device
 * @details Data that follows a command in the command buffer: the bytes of CMD_MEMWRITE, the compressed data of CMD_INFLATE, the video of CMD_PLAYVIDEO, an image of CMD_LOADIMAGE. The command is sent first,
 * then its data with one or several calls. Outside of an update the data can be longer than the command buffer, the function waits the free space; in an update the data of a call has to fit in the free space.
 * The data does not need to be aligned, but the size of a call is padded with zeros to a multiple of 4 bytes: when the data of a command is sent by several calls, only the last one can have a size that is not
 * a multiple of 4. The data is not counted by the check of the display list overflow (FT8XX_CHECK_DL_OVERFLOW)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *data Is the pointer to the data to send
 * @param[in] size Is the number of bytes to send
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_SendData(FT8XX *pComp, const uint8_t* data, uint32_t size);

/*! @brief Reset the co-processor of the FT8XX device
 * @details Stops the command in progress (a video, a decompression that waits for data...) and empties the command buffer: the commands not yet executed are lost, an update in progress is abandoned.
 * The media FIFO is configured again if one was configured, it is then empty. The sound of a video keeps playing: stop it with #FT8XX_AUDIO_StopAudio()
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_CMD_ResetCoprocessor(FT8XX *pComp);

//-----------------------------------------------------------------------------


/*! @brief Configure the size of the RAM_G FIFO (from the end of the RAM_G) of the FT8XX device
 * @warning This can not be perform in an update (using #FT8XX_CMD_StartUpdate())
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] size This is the size of the FIFO to configure. Shall be 4-bytes aligned
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_RAMG_FIFOsizeConfiguration(FT8XX *pComp, uint32_t size);

//-----------------------------------------------------------------------------


/*! @brief Send data to the RAM_G FIFO of the FT8XX device
 * @warning This cannot be performed during an update (using #FT8XX_CMD_StartUpdate())
 * @note Data size does not need to be 4-byte aligned; the function handles alignment padding internally
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *data Is the pointer to the data to send to the RAM_G FIFO
 * @param[in] size Is the size of the data to send in bytes
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_RAMG_SendData(FT8XX *pComp, const uint8_t* data, uint32_t size);

/*! @brief Get the free space of the RAM_G FIFO (media FIFO) of the FT8XX device
 * @details A call of #FT8XX_RAMG_SendData() whose size (rounded up to a multiple of 4) is not larger than this free space does not wait
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *freeBytes Is where the count of free bytes will be stored
 * @return Returns an #eERRORRESULT value enum. ERR__OUT_OF_MEMORY if no FIFO is configured
 */
eERRORRESULT FT8XX_RAMG_GetFreeSpace(FT8XX *pComp, uint32_t* const freeBytes);

/*! @brief Send data to the RAM_G FIFO (media FIFO) of the FT8XX device with a DMA
 * @details Sends in one DMA transfer what can be sent at once: not more than the free space of the FIFO nor than the room before its end, and a multiple of 4 bytes (the last 1 to 3 bytes of the data are
 * sent without DMA). The function does not wait for space: 'sent' receives the count of bytes taken, 0 if the FIFO is full. Call it again with the rest of the data after the end of the transfer.
 * The write pointer of the FIFO is updated at the end of the transfer, seen by #FT8XX_CheckDMA() (or another function of the driver). The data has to stay valid and unchanged up to this end.
 * With an interface that has no DMA the function is blocking
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *data Is the pointer to the data to send
 * @param[in] size Is the number of bytes of the data that remain to send
 * @param[out] *sent Is where the count of bytes taken by this call will be stored
 * @return Returns an #eERRORRESULT value enum. ERR__SPI_BUSY when a transfer is started, ERR__SPI_OTHER_BUSY when another transfer is in progress (nothing is taken)
 */
eERRORRESULT FT8XX_RAMG_SendDataWithDMA(FT8XX *pComp, const uint8_t* data, uint32_t size, uint32_t* const sent);

//********************************************************************************************************************


/*! @brief Compute a CRC-32 of memory in the FT8XX device
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the starting address of the memory block
 * @param[in] size Is the number of bytes to clear
 * @param[out] *result Is where the result CRC will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_MemCRC(FT8XX *pComp, const uint32_t address, const uint16_t size, uint32_t* const result);
#define FT8XX_MEM_CRC(address,size)  FT8XX_CMD(FT8XX_CMD_MEMCRC),   \
                                     FT8XX_SWAP_IF_NEEDED(address), \
                                     FT8XX_SWAP_IF_NEEDED(size),    \
                                     FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF) //!< Commands to do memory clear


/*! @brief Write zero to a block of memory in the FT8XX device
 * @warning 'wait' is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the starting address of the memory block
 * @param[in] size Is the number of bytes to clear
 * @param[in] wait If 'true', the function will wait until the completion of this function by checking that the ReadBufferPointer equals the WriteBufferPointer
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_MemZero(FT8XX *pComp, const uint32_t address, const uint16_t size, const bool wait);
#define FT8XX_MEM_ZERO(address,size)  FT8XX_CMD(FT8XX_CMD_MEMZERO),  \
                                      FT8XX_SWAP_IF_NEEDED(address), \
                                      FT8XX_SWAP_IF_NEEDED(size) //!< Commands to do memory clear


/*! @brief Fill a block of memory with a byte value in the FT8XX device
 * @warning 'wait' is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the starting address of the memory block
 * @param[in] size Is the number of bytes to set
 * @param[in] value Is the byte value that fills the block
 * @param[in] wait If 'true', the function will wait until the completion of this function by checking that the ReadBufferPointer equals the WriteBufferPointer
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_MemSet(FT8XX *pComp, const uint32_t address, const uint16_t size, const uint8_t value, const bool wait);
#define FT8XX_MEM_SET(address,size,value)  FT8XX_CMD(FT8XX_CMD_MEMSET),   \
                                           FT8XX_SWAP_IF_NEEDED(address), \
                                           FT8XX_SWAP_IF_NEEDED(value),   \
                                           FT8XX_SWAP_IF_NEEDED(size) //!< Commands to do memory fill


/*! @brief Copy a block of memory into another in the FT8XX device
 * @warning 'wait' is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] srcAddr Is the source address of the memory block to copy
 * @param[in] destAddr Is the destination address of the memory block to copy
 * @param[in] size Is the number of bytes to copy
 * @param[in] wait Set to 'true' to force wait end of copy else 'false'
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_MemCopy(FT8XX *pComp, const uint32_t srcAddr, const uint32_t destAddr, const uint16_t size, const bool wait);
#define FT8XX_MEM_CPY(srcAddr,destAddr,size)  FT8XX_CMD(FT8XX_CMD_MEMCPY),    \
                                              FT8XX_SWAP_IF_NEEDED(destAddr), \
                                              FT8XX_SWAP_IF_NEEDED(srcAddr),  \
                                              FT8XX_SWAP_IF_NEEDED(size) //!< Commands to do memory copy

//********************************************************************************************************************


/*! @brief Write bytes in the memory or the registers of the FT8XX device with the co-processor
 * @details The write is made by the co-processor, in the order of the commands (CMD_MEMWRITE): a register or a memory can be changed at a precise place of a command list, after a swap for example.
 * The data is sent after the command (#FT8XX_CMD_SendData()), the size does not need to be 4-byte aligned. Outside of an update the data can be longer than the command buffer;
 * in an update the command and its data have to fit in the free space of the command buffer (size of 4080 bytes at most). The address range must stay in one memory. To write the memory from the host without
 * the co-processor, use FT8XX_WriteMemory()
 * @warning 'wait' is not available in an update. A wrong address can corrupt the memory of the device
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the address to write (RAM_G address or register of the FT81X memory map, translated on a FT800 or FT801)
 * @param[in] *data Is the pointer to the data to write
 * @param[in] size Is the number of bytes to write
 * @param[in] wait If 'true', the function will wait until the completion of this function by checking that the ReadBufferPointer equals the WriteBufferPointer
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_MemWrite(FT8XX *pComp, const uint32_t address, const uint8_t* data, const uint32_t size, const bool wait);
#define FT8XX_MEM_WRITE_START(address,size)  FT8XX_CMD(FT8XX_CMD_MEMWRITE), \
                                             FT8XX_SWAP_IF_NEEDED(address), \
                                             FT8XX_SWAP_IF_NEEDED(size) //!< Commands to start a memory write: the 'size' bytes follow, padded to a multiple of 4 bytes


/*! @brief Read a register of the FT8XX device with the co-processor
 * @details The register is read by the co-processor, in the order of the commands (CMD_REGREAD): the value is the one at this place of the command list, REG_CLOCK gives the time at which the previous commands
 * are done for example. The function waits the completion and reads the result. To read a register from the host, use FT8XX_ReadRegister()
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the register to read (4 bytes are read)
 * @param[out] *value Is where the value of the register will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_RegRead(FT8XX *pComp, const eFT8XX_Registers address, uint32_t* const value);
#define FT8XX_REG_READ(address)  FT8XX_CMD(FT8XX_CMD_REGREAD),                                 \
                                 FT8XX_SWAP_IF_NEEDED((address) & FT8XX_ADDR_REGISTER_Mask), \
                                 FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF) //!< Commands to read a register, the last word receives the value


/*! @brief Get the end address of the data decompressed by the last CMD_INFLATE of the FT8XX device
 * @details CMD_INFLATE does not tell the size of the decompressed data: this function gives the address that follows the last byte written (CMD_GETPTR). It waits the completion and reads the result.
 * #FT8XX_Inflate() can call it
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *endAddress Is where the end address of the decompressed data will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetPtr(FT8XX *pComp, uint32_t* const endAddress);
#define FT8XX_GET_PTR  FT8XX_CMD(FT8XX_CMD_GETPTR), \
                       FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF) //!< Commands to get the end address of the decompressed data, the last word receives it


/*! @brief Decompress zlib data into the RAM_G of the FT8XX device with the co-processor
 * @details CMD_INFLATE: the data (zlib format, DEFLATE algorithm) is sent through the command buffer, the co-processor writes the decompressed bytes in the RAM_G. Nothing is displayed.
 * The data can be given at once, or by parts: call with 'size' = 0 (only the command is sent), then send the data with #FT8XX_CMD_SendData() (every part but the last has a size multiple of 4).
 * Outside of an update the data can be longer than the command buffer; in an update it has to fit in its free space (4084 bytes at most). The chip does not check that the result fits in the RAM_G
 * @warning 'endAddress' is not available in an update and needs all the data in this call. Data that is not a zlib stream puts the co-processor in error (ERR__COPROCESSOR_ERROR, the driver resets it).
 * Data that is cut short gives no error by itself: the co-processor looks idle, waits for the rest and takes the following commands as data (a read of a result then gives 0xFFFFFFFF without error).
 * With 'endAddress' the function sees it, resets the co-processor and returns ERR__BAD_DATA; without it use #FT8XX_CMD_ResetCoprocessor()
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the RAM_G address where the decompressed data is written
 * @param[in] *data Is the pointer to the zlib data. This parameter can be NULL if 'size' is 0
 * @param[in] size Is the number of bytes of the zlib data given by this call
 * @param[out] *endAddress Is where the address that follows the last decompressed byte will be stored, the function then waits the end. This parameter can be NULL if not needed (no wait)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_Inflate(FT8XX *pComp, const uint32_t address, const uint8_t* data, const uint32_t size, uint32_t* const endAddress);
#define FT8XX_INFLATE_START(address)  FT8XX_CMD(FT8XX_CMD_INFLATE), \
                                      FT8XX_SWAP_IF_NEEDED(address) //!< Commands to start a decompression: the zlib data follows, padded to a multiple of 4 bytes

//********************************************************************************************************************
// Video (FT81X only)
//********************************************************************************************************************


/*! @brief Play an AVI video on the screen of the FT8XX device
 * @details CMD_PLAYVIDEO: the co-processor decodes a motion JPEG AVI file and displays it, with its own display lists, until the end of the file. The audio of the file (IMA ADPCM 4 bits, PCM 8 bits signed
 * or u-law) is played with #FT8XX_PLAYVIDEO_OPT_SOUND, at the volume set by #FT8XX_AUDIO_SetVolume().
 * Without #FT8XX_PLAYVIDEO_OPT_MEDIAFIFO the file goes through the command buffer: give it here, at once or by parts (this call with 'size' = 0 or a first part multiple of 4, then #FT8XX_CMD_SendData()).
 * With #FT8XX_PLAYVIDEO_OPT_MEDIAFIFO the file goes through the media FIFO (see #FT8XX_RAMG_FIFOsizeConfiguration()): give it here, or send it with #FT8XX_RAMG_SendData().
 * The function returns when the data given is sent, not at the end of the video: wait with #FT8XX_CMD_WaitEndGPUprocessTimeout(). To stop a video use #FT8XX_CMD_ResetCoprocessor().
 * With the media FIFO the co-processor frees the video command before the end of the video, so the function queues a read of REG_ID behind it: the wait ends with the video.
 * The video uses the RAM_G from the address 0: width x height x 2 bytes for the picture, then 32 KB for the sound with #FT8XX_PLAYVIDEO_OPT_SOUND. Data that is not an AVI file, or a file cut short, gives no
 * error: the video does not end (the wait times out)
 * @warning This function is not available in an update. The commands sent during a video are executed after it; without media FIFO, commands sent before the end of the file are taken as video data
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] options Is a set of options (#eFT8XX_PlayvideoOptParam)
 * @param[in] *data Is the pointer to the AVI data. This parameter can be NULL if 'size' is 0
 * @param[in] size Is the number of bytes of AVI data given by this call
 * @return Returns an #eERRORRESULT value enum. ERR__NOT_SUPPORTED on a FT80X
 */
eERRORRESULT FT8XX_PlayVideo(FT8XX *pComp, const setFT8XX_PlayvideoOptParam options, const uint8_t* data, uint32_t size);
#define FT8XX_PLAY_VIDEO_START(options)  FT8XX_CMD(FT8XX_CMD_PLAYVIDEO), \
                                         FT8XX_SWAP_IF_NEEDED(options) //!< Commands to start a video: the AVI data follows, if it does not come from the media FIFO


/*! @brief Start the decoding frame by frame of an AVI video on the FT8XX device
 * @details CMD_VIDEOSTART: the co-processor reads the header of the AVI file from the media FIFO. Then #FT8XX_VideoFrame() decodes the frames one by one, and the application displays them.
 * The media FIFO is configured and the beginning of the file sent with #FT8XX_RAMG_SendData() before the call
 * @warning 'wait' is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] wait If 'true', the function will wait until the header is read: the FIFO has to hold all of it
 * @return Returns an #eERRORRESULT value enum. ERR__NOT_SUPPORTED on a FT80X
 */
eERRORRESULT FT8XX_VideoStart(FT8XX *pComp, const bool wait);
#define FT8XX_VIDEO_START  FT8XX_CMD(FT8XX_CMD_VIDEOSTART) //!< Command to read the header of a video from the media FIFO


/*! @brief Decode the next frame of a video into the RAM_G of the FT8XX device
 * @details CMD_VIDEOFRAME: the co-processor reads the next frame from the media FIFO and writes the picture (RGB565 for a color video) at 'destAddr', then a 32-bit word at 'resultAddr':
 * not zero while there is something left to read, 0 at the end. The application draws the picture as any bitmap of the RAM_G.
 * The programmer guide says the word is 1: a FT812 writes the count of bytes of the file not yet read. So with an index after the frames it is not zero after the last picture: one more call then gives 0
 * and leaves the picture unchanged
 * @warning Do not call the function after it gave 'false': the co-processor waits for a frame that does not exist (ERR__DEVICE_TIMEOUT, use #FT8XX_CMD_ResetCoprocessor()).
 * 'moreFrames' is not available in an update. When the function waits, the media FIFO has to hold the whole frame: fill it before (see #FT8XX_RAMG_GetFreeSpace())
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] destAddr Is the RAM_G address of the picture
 * @param[in] resultAddr Is the RAM_G address of a 32-bit word for the completion (aligned on 4 bytes)
 * @param[out] *moreFrames Is set to 'true' while the word is not zero (call again), the function then waits the end. This parameter can be NULL (no wait): the application reads the word at 'resultAddr'
 * @return Returns an #eERRORRESULT value enum. ERR__NOT_SUPPORTED on a FT80X
 */
eERRORRESULT FT8XX_VideoFrame(FT8XX *pComp, const uint32_t destAddr, const uint32_t resultAddr, bool* const moreFrames);
#define FT8XX_VIDEO_FRAME(destAddr,resultAddr)  FT8XX_CMD(FT8XX_CMD_VIDEOFRAME), \
                                                FT8XX_SWAP_IF_NEEDED(destAddr),  \
                                                FT8XX_SWAP_IF_NEEDED(resultAddr) //!< Commands to decode the next frame of a video

//********************************************************************************************************************
// Other commands of the co-processor
//********************************************************************************************************************


/*! @brief Set the co-processor of the FT8XX device to its default state
 * @details CMD_COLDSTART: colors of the widgets, matrix, spinner, trackers, interrupt timer, scratch bitmap handle, base of the numbers. The command also forgets the media FIFO: the driver configures it
 * again if one was configured (it is then empty)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ColdStart(FT8XX *pComp);
#define FT8XX_COLD_START  FT8XX_CMD(FT8XX_CMD_COLDSTART) //!< Command to set the co-processor to its default state


/*! @brief Play the logo animation of the FT8XX device
 * @details CMD_LOGO: the co-processor plays the animation of its maker for 2.5 s, then resets the pointers of its command buffer. The function waits the end (no access to the chip meanwhile, the yield of
 * the application is still called: it shall not access the chip), puts the pointers of the driver at 0 and configures the media FIFO again
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_PlayLogo(FT8XX *pComp);
#define FT8XX_PLAY_LOGO  FT8XX_CMD(FT8XX_CMD_LOGO) //!< Command to play the logo animation: no access to the chip during 2.5 s, then the pointers are at 0


//! Font metrics block of a custom font, in RAM_G at a 4-byte aligned address (148 bytes). The 32-bit fields are in the byte order of the chip (little endian: FT8XX_SWAP_IF_NEEDED() on a big endian host)
typedef struct FT8XX_FontMetrics
{
  uint8_t  Widths[128]; //!< Width in pixels of each character
  uint32_t Format;      //!< Bitmap format of the glyphs (#eFT8XX_BitmapPixelFormat: L1, L2, L4 or L8)
  uint32_t Stride;      //!< Bytes of a line of a glyph
  uint32_t Width;       //!< Width of the font in pixels
  uint32_t Height;      //!< Height of the font in pixels
  uint32_t Address;     //!< RAM_G address of the glyphs
} FT8XX_FontMetrics;


/*! @brief Use a custom font with the text and the widgets of the co-processor
 * @details CMD_SETFONT: the bitmap handle becomes a font for the co-processor, from the metrics block in RAM_G (#FT8XX_FontMetrics). The application sets the bitmap itself in the display list
 * (BITMAP_HANDLE, BITMAP_SOURCE, BITMAP_LAYOUT, BITMAP_SIZE): the cell of a character is its code
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] handle Is the bitmap handle of the font (0 to 31)
 * @param[in] metricsAddr Is the RAM_G address of the metrics block (4-byte aligned)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetFont(FT8XX *pComp, const uint8_t handle, const uint32_t metricsAddr);
#define FT8XX_SET_FONT(handle,metricsAddr)  FT8XX_CMD(FT8XX_CMD_SETFONT), \
                                            FT8XX_SWAP_IF_NEEDED(handle), \
                                            FT8XX_SWAP_IF_NEEDED(metricsAddr) //!< Commands to use a custom font


/*! @brief Use a custom font with the text and the widgets of the co-processor, with its first character (FT81x only)
 * @details CMD_SETFONT2: like #FT8XX_SetFont(), the glyphs in RAM_G start at the character 'firstChar' (the cell 0), and the co-processor writes the display list commands of the bitmap
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] handle Is the bitmap handle of the font (0 to 31)
 * @param[in] metricsAddr Is the RAM_G address of the metrics block (4-byte aligned)
 * @param[in] firstChar Is the code of the first character of the glyphs
 * @return Returns an #eERRORRESULT value enum. ERR__NOT_SUPPORTED on a FT80X
 */
eERRORRESULT FT8XX_SetFont2(FT8XX *pComp, const uint8_t handle, const uint32_t metricsAddr, const uint8_t firstChar);
#define FT8XX_SET_FONT2(handle,metricsAddr,firstChar)  FT8XX_CMD(FT8XX_CMD_SETFONT2),    \
                                                       FT8XX_SWAP_IF_NEEDED(handle),     \
                                                       FT8XX_SWAP_IF_NEEDED(metricsAddr),\
                                                       FT8XX_SWAP_IF_NEEDED(firstChar) //!< Commands to use a custom font with its first character

#define FT8XX_SET_SCRATCH(handle)  FT8XX_CMD(FT8XX_CMD_SETSCRATCH), \
                                   FT8XX_SWAP_IF_NEEDED(handle) //!< Commands to set the bitmap handle of the widgets
#define FT8XX_SET_BASE(base)       FT8XX_CMD(FT8XX_CMD_SETBASE), \
                                   FT8XX_SWAP_IF_NEEDED(base)   //!< Commands to set the base of the numbers
#define FT8XX_GET_MATRIX           FT8XX_CMD(FT8XX_CMD_GETMATRIX), 0, 0, 0, 0, 0, 0 //!< Commands to get the current matrix: the 6 last words receive A to F


/*! @brief Write the display list commands of a bitmap of the RAM_G (FT81x only)
 * @details CMD_SETBITMAP: BITMAP_SOURCE, BITMAP_LAYOUT and BITMAP_SIZE for the current bitmap handle, with the filter nearest and the wrap border
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the RAM_G address of the bitmap
 * @param[in] format Is the pixel format of the bitmap
 * @param[in] width Is the width of the bitmap in pixels
 * @param[in] height Is the height of the bitmap in pixels
 * @return Returns an #eERRORRESULT value enum. ERR__NOT_SUPPORTED on a FT80X
 */
eERRORRESULT FT8XX_SetBitmap(FT8XX *pComp, const uint32_t address, const eFT8XX_BitmapPixelFormat format, const uint16_t width, const uint16_t height);
#define FT8XX_SET_BITMAP(address,format,width,height)  FT8XX_CMD(FT8XX_CMD_SETBITMAP),          \
                                                       FT8XX_SWAP_IF_NEEDED(address),           \
                                                       FT8XX_2PARAM_TO_UINT32(format, width),   \
                                                       FT8XX_2PARAM_TO_UINT32(height, 0) //!< Commands to write the display list commands of a bitmap


/*! @brief Start the screensaver of the co-processor
 * @details CMD_SCREENSAVER: the co-processor changes the vertex of REG_MACRO_0 at each frame: a bitmap drawn with FT8XX_MACRO(0) in the display list moves on the screen. Only one of screensaver, sketch and
 * spinner at a time, stop it with #FT8XX_StopProcess()
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_StartScreensaver(FT8XX *pComp);
#define FT8XX_SCREENSAVER  FT8XX_CMD(FT8XX_CMD_SCREENSAVER) //!< Command to start the screensaver


/*! @brief Start the sketch of the co-processor: the finger draws in a bitmap
 * @details CMD_SKETCH: the co-processor samples the touch screen and paints in the bitmap of the RAM_G, without the host. The application displays the bitmap, and clears it before (FT8XX_MemZero()).
 * Stop it with #FT8XX_StopProcess()
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the top left corner of the drawing area on the screen
 * @param[in] y Is the Y coordinate of the top left corner of the drawing area on the screen
 * @param[in] width Is the width of the area in pixels
 * @param[in] height Is the height of the area in pixels
 * @param[in] address Is the RAM_G address of the bitmap
 * @param[in] format Is the format of the bitmap: L1 or L8
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_StartSketch(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height, const uint32_t address, const eFT8XX_BitmapPixelFormat format);
#define FT8XX_SKETCH(x,y,width,height,address,format)  FT8XX_CMD(FT8XX_CMD_SKETCH),        \
                                                       FT8XX_2PARAM_TO_UINT32(x, y),       \
                                                       FT8XX_2PARAM_TO_UINT32(width, height), \
                                                       FT8XX_SWAP_IF_NEEDED(address),      \
                                                       FT8XX_2PARAM_TO_UINT32(format, 0) //!< Commands to start the sketch


/*! @brief Start the sketch of a FT801 (deprecated command CMD_CSKETCH)
 * @details The command of the FT801 for its capacitive touch, kept by the FT81x for compatibility: use #FT8XX_StartSketch(). Stop it with #FT8XX_StopProcess()
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x, y, width, height, address, format Are the ones of #FT8XX_StartSketch()
 * @param[in] freq Is the deprecated frequency parameter
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_StartCSketch(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height, const uint32_t address, const eFT8XX_BitmapPixelFormat format, const uint16_t freq);
#define FT8XX_CSKETCH(x,y,width,height,address,format,freq)  FT8XX_CMD(FT8XX_CMD_CSKETCH),       \
                                                             FT8XX_2PARAM_TO_UINT32(x, y),       \
                                                             FT8XX_2PARAM_TO_UINT32(width, height), \
                                                             FT8XX_SWAP_IF_NEEDED(address),      \
                                                             FT8XX_2PARAM_TO_UINT32(format, freq) //!< Commands to start the sketch of a FT801


/*! @brief Stop the periodic process of the co-processor: spinner, screensaver or sketch
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_StopProcess(FT8XX *pComp);
#define FT8XX_STOP  FT8XX_CMD(FT8XX_CMD_STOP) //!< Command to stop the spinner, the screensaver or the sketch


/*! @brief Copy the whole screen into the RAM_G as an ARGB4 bitmap
 * @details CMD_SNAPSHOT, available on all the chips (the FT81x can copy a part of the screen with FT8XX_Snapshot()). The picture is of the size of the screen, 2 bytes per pixel. As the programmer guide asks,
 * the pixel clock is stopped during the copy (the screen blinks), then restored
 * @warning This function is not available in an update. The destination shall not be used by the display list on the screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the RAM_G address of the picture (4-byte aligned)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SnapshotScreen(FT8XX *pComp, const uint32_t address);
#define FT8XX_SNAPSHOT_SCREEN(address)  FT8XX_CMD(FT8XX_CMD_SNAPSHOT), \
                                        FT8XX_SWAP_IF_NEEDED(address) //!< Commands to copy the screen into the RAM_G


/*! @brief Calibrate the touch screen with the routine of the co-processor
 * @details CMD_CALIBRATE: the application starts a display list (clear, a text that asks to tap) and calls the function: the co-processor adds three targets, waits the three touches and writes the matrix in
 * REG_TOUCH_TRANSFORM_A to F (read it with #FT8XX_TOUCH_GetMatrixTransform() to keep it). The driver has its own calibration, FT8XX_TOUCH_Calibrate()
 * @warning This function is not available in an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] timeoutMs Is the time given to the user for the three touches, in milliseconds
 * @param[out] *success Is set to 'false' if the chip could not compute the matrix
 * @return Returns an #eERRORRESULT value enum. ERR__DEVICE_TIMEOUT if the touches did not come in time (the co-processor is then reset)
 */
eERRORRESULT FT8XX_TOUCH_CalibrateByChip(FT8XX *pComp, const uint32_t timeoutMs, bool* const success);
#define FT8XX_CALIBRATE  FT8XX_CMD(FT8XX_CMD_CALIBRATE), \
                         FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF) //!< Commands to calibrate the touch screen, the last word receives 0 on failure

//********************************************************************************************************************


/*! @brief Set FT8XX device mode
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] powerMode Is the power mode to set to the FT8XX
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetDeviceMode(FT8XX *pComp, const eFT8XX_PowerMode powerMode);

/*! @brief Set the FT8XX device as active
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static inline eERRORRESULT FT8XX_SetDeviceActive(FT8XX *pComp)
{
  return FT8XX_SetDeviceMode(pComp, FT8XX_POWER_ACTIVE);
}

/*! @brief Set the FT8XX device as standby
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static inline eERRORRESULT FT8XX_SetDeviceStandby(FT8XX *pComp)
{
  return FT8XX_SetDeviceMode(pComp, FT8XX_POWER_STANDBY);
}

/*! @brief Set the FT8XX device as sleep
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static inline eERRORRESULT FT8XX_SetDeviceSleep(FT8XX *pComp)
{
  return FT8XX_SetDeviceMode(pComp, FT8XX_POWER_SLEEP);
}

/*! @brief Set the FT8XX device as power-down
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
static inline eERRORRESULT FT8XX_SetDevicePowerDown(FT8XX *pComp)
{
  return FT8XX_SetDeviceMode(pComp, FT8XX_POWER_DOWN);
}

//********************************************************************************************************************


/*! @brief Configure pins of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be configured
 * @param[in] pinsDirection Set the IO pins direction, if bit is '1' then the corresponding GPIO is input else it's output
 * @param[in] pinsLevel Set the IO pins output level, if bit is '1' then the corresponding GPIO is level high else it's level low
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ConfigurePins(FT8XX *pComp, const uint8_t pinsDirection, const uint16_t pinsLevel);

/*! @brief Set GPIO pins direction of the FT8XX device
 *
 * @warning This function does not touch the DISP pin configuration (remains output)
 * @param[in] *pComp Is the pointed structure of the device to be configured
 * @param[in] pinsDirection Set the IO pins direction, if bit is '1' then the corresponding GPIO is input else it's output
 * @param[in] pinsChangeMask If the bit is set to '1', then the corresponding GPIO must be modified
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetGPIOPinsDirection(FT8XX *pComp, const uint8_t pinsDirection, uint8_t pinsChangeMask);

/*! @brief Get GPIO pins input level of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be configured
 * @param[out] *pinsState Return the actual level of all I/O pins. If bit is '1' then the corresponding GPIO is level high else it's level low
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetGPIOPinsInputLevel(FT8XX *pComp, uint16_t* const pinsState);

/*! @brief Set GPIO pins output level of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be configured
 * @param[in] pinsLevel Set the IO pins output level, if bit is '1' then the corresponding GPIO is level high else it's level low
 * @param[in] pinsChangeMask If the bit is set to '1', then the corresponding GPIO must be modified
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetGPIOPinsOutputLevel(FT8XX *pComp, const uint16_t pinsLevel, uint16_t pinsChangeMask);

//-----------------------------------------------------------------------------


#ifdef USE_GENERICS_DEFINED
/*! @brief Set PORT direction of the FT8XX device
 *
 * @param[in] *pIntDev Is the pointed structure of the GPIO interface to be used
 * @param[in] pinsDirection Set the IO pins output level, if bit is '1' then the corresponding GPIO is level high else it's level low
 * @param[in] pinsChangeMask Set the PORT pin mask, if bit is '1' then the corresponding GPIO will be configured
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetPORTdirection_Gen(PORT_Interface *pIntDev, const uint32_t pinsDirection, const uint32_t pinsChangeMask);

/*! @brief Get PORT pins input level of the FT8XX device
 *
 * @param[in] *pIntDev Is the PORT interface container structure used to get input level of a whole PORT
 * @param[out] *pinsLevel Return the actual level of the PORT pins. If bit is '1' then the corresponding GPIO is level high else it's level low
 * @param[in] pinsChangeMask Set the PORT pin mask, if bit is '1' then the corresponding GPIO will be read
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetPORTinputLevel_Gen(PORT_Interface *pIntDev, uint32_t* const pinsLevel, const uint32_t pinsChangeMask);

/*! @brief Set PORT pins output level of the FT8XX device
 *
 * @param[in] *pIntDev Is the PORT interface container structure used to set output level of a whole PORT
 * @param[in] pinsLevel Set the PORT pins output level, if bit is '1' then the corresponding GPIO is level high else it's level low
 * @param[in] pinsChangeMask Set the PORT pin mask, if bit is '1' then the corresponding GPIO will be configured
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetPORToutputLevel_Gen(PORT_Interface *pIntDev, const uint32_t pinsLevel, const uint32_t pinsChangeMask);

//-----------------------------------------------------------------------------


/*! @brief Set a pin on PORT direction of the FT8XX device
 *
 * This function will be called to change the direction of the GPIO
 * @param[in] *pIntDev Is the GPIO interface container structure used for the GPIO set direction
 * @param[in] pinState Set the GPIO state following #eGPIO_State enumerator
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetPinState_Gen(GPIO_Interface *pIntDev, const eGPIO_State pinState);

/*! @brief Get a pin on PORT input level of the FT8XX device
 *
 * @param[in] *pIntDev Is the GPIO interface container structure used for the GPIO get input level
 * @param[out] *pinLevel Return the actual level of the I/O pin
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetPinInputLevel_Gen(GPIO_Interface *pIntDev, eGPIO_State *pinLevel);
#endif

//********************************************************************************************************************


/*! @brief Configure interrupt of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] interruptsFlags Is the set of events where interrupts will be enabled. Flags can be OR'ed
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ConfigureInterrupt(FT8XX *pComp, setFT8XX_InterruptEvents interruptsFlags);

/*! @brief Get interrupt events of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *interruptsFlags Is the return value of interrupt events. Flags are OR'ed
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetInterruptEvents(FT8XX *pComp, setFT8XX_InterruptEvents* interruptsFlags);

//********************************************************************************************************************


/*! @brief Set the backlight PWM output of the FT8XX device
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] freqHz Is the backlight PWM output frequency in HZ. The default is 250 Hz after reset. The valid frequency is from 250Hz to 10000Hz
 * @param[in] dutyCycle Is the backlight PWM output duty cycle. The valid range is from 0 to 128. 0 means backlight completely off, 128 means backlight in max brightness
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetBacklightPWM(FT8XX *pComp, uint16_t freqHz, uint8_t dutyCycle);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// FT8XX screen API
//********************************************************************************************************************
/*! @brief Set the rotation of the screen and touch on the FT8XX screen
 * @details Set the screen to rotate. It also appropriately adjusts the touch transform matrix so that coordinates of touch points are adjusted to rotated coordinate system
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] rotation Is the rotation to apply to the screen and touch
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ScreenRotate(FT8XX *pComp, const eFT8XX_ScreenRotation rotation);
#define FT8XX_SCREEN_ROTATE(rotation)  FT8XX_CMD(FT8XX_CMD_SETROTATE), \
                                       FT8XX_PARAM_TO_UINT32(rotation) //!< Commands to change the screen rotation


/*! @brief Set current color on the FT8XX screen
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] red Is the Red value for the current color
 * @param[in] green Is the Green value for the current color
 * @param[in] blue Is the Blue value for the current color
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetColor(FT8XX *pComp, const uint8_t red, const uint8_t green, const uint8_t blue);
#define FT8XX_SET_COLOR_RGB(red,green,blue)  FT8XX_COLOR_RGB(red,green,blue) //!< Commands to change the current color


/*! @brief Set current point size on the FT8XX screen
 * @details Specify the size of points to be drawn with primitive POINTS in 1/16 pixel precision
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] size Is the point size in 1/16 pixel precision. The initial value is 16
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetPointSize(FT8XX *pComp, const uint16_t size);
// See #define FT8XX_POINT_SIZE(size) //!< Commands to change the current point size


/*! @brief Set current line width on the FT8XX screen
 * @details Specify the width of lines to be drawn with primitive LINES in 1/16 pixel precision
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] width Is the line width in 1/16 pixel precision. The initial value is 16
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetLineWidth(FT8XX *pComp, const uint16_t width);
// See #define FT8XX_LINE_WIDTH(width) //!< Commands to change the current line width


/*! @brief Set ROM FONT into bitmap handle on the FT8XX screen
 * @details Useful for font with size > 31, else just select the handle with the fontSize (handle = fontSize)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] fontSize Is the FONT size to load into bitmap handle (16..34)
 * @param[in] handle Is the bitmap handle (0..31)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetROMFONTbitmapHandle(FT8XX *pComp, const uint8_t fontSize, const uint8_t handle);
#define FT8XX_SET_FONT_BITMAP_HANDLE(fontSize,handle)  FT8XX_CMD(FT8XX_CMD_ROMFONT),  \
                                                       FT8XX_PARAM_TO_UINT32(handle), \
                                                       FT8XX_PARAM_TO_UINT32(fontSize) //!< Commands to set a ROM FONT into bitmap handle

//-----------------------------------------------------------------------------


/*! @brief Save the context on the FT8XX screen
 * @details Push the current graphics context on the context stack
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SaveContext(FT8XX *pComp);
// See #define FT8XX_SAVE_CONTEXT


/*! @brief Restore the context on the FT8XX screen
 * @details Restore the current graphics context from the context stack
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_RestoreContext(FT8XX *pComp);
// See #define FT8XX_RESTORE_CONTEXT


/*! @brief Trigger interrupt on the FT8XX screen
 * @details When the co-processor engine executes this command, it triggers interrupt #FT8XX_INT_CMDFLAG_EVENT
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] delay_ms The delay before the interrupt triggers, in milliseconds. The interrupt is guaranteed not to fire before this delay. If ms are zero, the interrupt fires immediately
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TriggerInterrupt(FT8XX *pComp, uint32_t delay_ms);
#define FT8XX_TRIGGER_INTERRUPT(delay)  FT8XX_CMD(FT8XX_CMD_INTERRUPT), \
                                        FT8XX_PARAM_TO_UINT32(delay) //!< Commands to trigger interrupt #FT8XX_INT_CMDFLAG_EVENT

//-----------------------------------------------------------------------------


/*! @brief Start a new display list on the FT8XX screen
 * @details When the co-processor engine executes this command, it waits until the current display list is scanned out, and then sets REG_CMD_DL to zero
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_StartDisplayList(FT8XX *pComp);

/*! @brief Get the used size of the display list under construction on the FT8XX
 * @details Reads REG_CMD_DL, the write offset of the co-processor in RAM_DL. The value counts the commands already executed by the co-processor: call #FT8XX_CMD_WaitEndGPUprocess() before to get the
 * result of all the commands sent. Its maximum is #FT8XX_RAM_DL_SIZE - 1 (13 bits: a display list of 2047 or more commands reads 8188 to 8191, and the value stays there when the display list overflows)
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *usedBytes Is where the used size of the display list will be stored, in bytes (4 per command). The free commands count is #FT8XX_DL_MAX_ENTRIES - usedBytes / 4
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetDisplayListUsage(FT8XX *pComp, uint16_t* const usedBytes);

/*! @brief Write bytes in the memory of the FT8XX device with the host (RAM_G, RAM_DL, RAM_REG...), without the co-processor
 * @details The bytes are sent by transactions of #FT8XX_MEMORY_CHUNK_SIZE bytes. The address range must stay in one memory (the chip does not wrap from one to the next). Not available during an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the address in the memory map of the FT81X (the driver translates it on a FT800 or FT801)
 * @param[in] *data Is the data to write
 * @param[in] size Is the count of bytes to write
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_WriteMemory(FT8XX *pComp, uint32_t address, const uint8_t* data, size_t size);

/*! @brief Read bytes in the memory of the FT8XX device with the host (RAM_G, RAM_DL, RAM_REG...), without the co-processor
 * @details The bytes are read by transactions of #FT8XX_MEMORY_CHUNK_SIZE bytes. Not available during an update
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the address in the memory map of the FT81X (the driver translates it on a FT800 or FT801)
 * @param[out] *data Is where the bytes will be stored
 * @param[in] size Is the count of bytes to read
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ReadMemory(FT8XX *pComp, uint32_t address, uint8_t* data, size_t size);

/*! @brief Write bytes in the memory of the FT8XX device with the host, with DMA
 * @details Same as #FT8XX_WriteMemory() with one transaction of any size: the address is sent, then the interface is asked a non-blocking transfer of the data and the function returns. Returned values:
 *
 * - ERR__SPI_BUSY or ERR__I2C_BUSY: the transfer is started. Call #FT8XX_CheckDMA() until it returns ERR_NONE
 *
 * - ERR_NONE: the interface made a blocking transfer (no DMA), the data is written
 *
 * - ERR__SPI_OTHER_BUSY or ERR__I2C_OTHER_BUSY: nothing is written because a transfer is in progress (of this device, or of the bus), call the function again later
 * @warning The data shall stay valid and unchanged up to the end of the transfer. A DMA controller may limit the size of a transfer: the interface function handles it
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the address in the memory map of the FT81X (the driver translates it on a FT800 or FT801)
 * @param[in] *data Is the data to write
 * @param[in] size Is the count of bytes to write
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_WriteMemoryWithDMA(FT8XX *pComp, uint32_t address, const uint8_t* data, size_t size);

/*! @brief Read bytes in the memory of the FT8XX device with the host, with DMA
 * @details Same as #FT8XX_ReadMemory() with one transaction of any size: the address is sent, then the interface is asked a non-blocking transfer of the data and the function returns. Returned values:
 *
 * - ERR__SPI_BUSY or ERR__I2C_BUSY: the transfer is started. Call #FT8XX_CheckDMA() until it returns ERR_NONE, the data is then in the buffer
 *
 * - ERR_NONE: the interface made a blocking transfer (no DMA), the data is in the buffer
 *
 * - ERR__SPI_OTHER_BUSY or ERR__I2C_OTHER_BUSY: nothing is read because a transfer is in progress (of this device, or of the bus), call the function again later
 * @warning Do not use the buffer up to the end of the transfer. On a MCU with a data cache, the interface function handles the cache of the buffer
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] address Is the address in the memory map of the FT81X (the driver translates it on a FT800 or FT801)
 * @param[out] *data Is where the bytes will be stored
 * @param[in] size Is the count of bytes to read
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ReadMemoryWithDMA(FT8XX *pComp, uint32_t address, uint8_t* data, size_t size);

/*! @brief Write display list commands in RAM_DL with the host, at a given position
 * @details Used to put subroutines at the end of the display list memory, out of the way of the co-processor that fills the list from the start, then call them with #FT8XX_CALL().
 * The display list memory is double: RAM_DL is the memory that is not displayed, the two are exchanged at each swap (checked on a FT812). Subroutines that every frame calls shall be written in both:
 * write them in two successive frames, each time after the CMD_DLSTART of the frame has been executed (#FT8XX_StartDisplayList() then #FT8XX_CMD_WaitEndGPUprocess()). Neither CMD_DLSTART nor CMD_SWAP clears
 * them. The commands must not overlap the display list under construction. The commands of the subroutines count in the time of each line of the screen: see Examples/AppBigScene
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] offset Is the position in commands (4 bytes each) from the start of RAM_DL, it is the value to give to #FT8XX_CALL() and #FT8XX_JUMP()
 * @param[in] *commands Is the array of commands to write
 * @param[in] count Is the count of commands. offset + count shall not exceed #FT8XX_DL_MAX_ENTRIES
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_WriteDisplayList(FT8XX *pComp, uint16_t offset, const uint32_t* commands, size_t count);

/*! @brief Copy a part of the screen into the RAM_G (CMD_SNAPSHOT2), then wait for the end of the copy
 * @details FT81X only. The copy is made at the next frame: the screen shows what the last swapped display list drew, so wait for a frame (about 20 ms) after #FT8XX_SwapDisplayList() to copy the new image.
 * Read the copy with #FT8XX_ReadMemory(). The size in bytes is width x height x #FT8XX_GetBytesPerPixel()
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] format Is the format of the copy: #FT8XX_BMP_FORMAT_RGB565 (the screen as it is displayed) or #FT8XX_BMP_FORMAT_ARGB4
 * @param[in] addressRAMG Is the address in the RAM_G of the copy (4 bytes aligned)
 * @param[in] x Is the X position of the part to copy
 * @param[in] y Is the Y position of the part to copy
 * @param[in] width Is the width of the part to copy
 * @param[in] height Is the height of the part to copy
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_Snapshot(FT8XX *pComp, uint8_t format, uint32_t addressRAMG, uint16_t x, uint16_t y, uint16_t width, uint16_t height);

#ifdef FT8XX_USE_WIDGETS
//-----------------------------------------------------------------------------
// Widgets of the co-processor and matrix commands. The 'options' of the widgets are the FT8XX_OPT_xxx values (3D, FLAT, NOBACK, NOTICKS, NOHM, NOPOINTER, NOSECS, NOHANDS, CENTERX, CENTERY, CENTER,
// RIGHTX, SIGNED). The 'font' is a bitmap handle 0 to 31 (16 to 31 are the ROM fonts), or 32 to 34 for a ROM font that is loaded in the handle 15 before the command. A widget that has a text takes the colors
// of the widgets (FT8XX_SetForeColor(), FT8XX_SetBackColor(), FT8XX_SetGradientColor()) and the current color of #FT8XX_SetColor() for its text
//-----------------------------------------------------------------------------

/*! @brief Set the foreground color of the widgets (CMD_FGCOLOR): buttons, keys, sliders, knobs...
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] red Is the red component
 * @param[in] green Is the green component
 * @param[in] blue Is the blue component
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SetForeColor(FT8XX *pComp, uint8_t red, uint8_t green, uint8_t blue);
//! Set the background color of the widgets (CMD_BGCOLOR): tracks of the sliders and progress bars, backgrounds of the gauges and clocks. See #FT8XX_SetForeColor()
eERRORRESULT FT8XX_SetBackColor(FT8XX *pComp, uint8_t red, uint8_t green, uint8_t blue);
//! Set the color of the gradient of the 3D effect of the widgets (CMD_GRADCOLOR). See #FT8XX_SetForeColor()
eERRORRESULT FT8XX_SetGradientColor(FT8XX *pComp, uint8_t red, uint8_t green, uint8_t blue);

/*! @brief Draw a button (CMD_BUTTON) whose label is formatted like printf
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X position of the top left corner
 * @param[in] y Is the Y position of the top left corner
 * @param[in] width Is the width of the button
 * @param[in] height Is the height of the button
 * @param[in] font Is the font of the label
 * @param[in] options Is the options: FT8XX_OPT_3D, FT8XX_OPT_FLAT
 * @param[in] *format Is the label (printf format, then its arguments). A label longer than #FT8XX_TEXT_BUFFER_SIZE is truncated: #ERR__DATA_TRUNCATED is returned after the command was sent
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawButton(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t font, uint16_t options, const char* format, ...);
/*! @brief Draw a toggle switch (CMD_TOGGLE)
 * @param[in] width Is the width of the toggle
 * @param[in] state Is the position: 0 = off, 65535 = on, in between for an animation
 * @param[in] *labelOff Is the label of the off position
 * @param[in] *labelOn Is the label of the on position
 * @return Returns an #eERRORRESULT value enum. See #FT8XX_DrawButton() for the other parameters
 */
eERRORRESULT FT8XX_DrawToggle(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint8_t font, uint16_t options, uint16_t state, const char* labelOff, const char* labelOn);
/*! @brief Draw a row of keys (CMD_KEYS): each character of 'keys' is a key whose touch tag is the character
 * @param[in] options Is the options: FT8XX_OPT_3D, FT8XX_OPT_FLAT, FT8XX_OPT_CENTER..., plus in the low 8 bits the character of the key drawn as pressed (0 = none)
 * @return Returns an #eERRORRESULT value enum. See #FT8XX_DrawButton() for the other parameters
 */
eERRORRESULT FT8XX_DrawKeys(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t font, uint16_t options, const char* keys);
//! Draw a gauge (CMD_GAUGE): 'radius' in pixels, 'major' and 'minor' are the counts of divisions (major with their minor ones), the needle is at 'value' of 'range'
eERRORRESULT FT8XX_DrawGauge(FT8XX *pComp, int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t major, uint16_t minor, uint16_t value, uint16_t range);
//! Draw an analog clock (CMD_CLOCK) with the time given. Center (x, y), 'radius' in pixels
eERRORRESULT FT8XX_DrawClock(FT8XX *pComp, int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t hours, uint16_t minutes, uint16_t seconds, uint16_t milliseconds);
//! Draw a rotary dial (CMD_DIAL): 'value' is the angle, 0 to 65535 for a turn, 0 is the marker pointing down
eERRORRESULT FT8XX_DrawDial(FT8XX *pComp, int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t value);
//! Draw a slider (CMD_SLIDER): the knob is at 'value' of 'range'
eERRORRESULT FT8XX_DrawSlider(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint32_t range);
//! Draw a progress bar (CMD_PROGRESS): filled to 'value' of 'range'
eERRORRESULT FT8XX_DrawProgress(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint32_t range);
//! Draw a scroll bar (CMD_SCROLLBAR): the thumb starts at 'value' and its length is 'size', of 'range'
eERRORRESULT FT8XX_DrawScrollbar(FT8XX *pComp, int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint16_t size, uint16_t range);
//! Draw a number (CMD_NUMBER) in decimal. 'options': FT8XX_OPT_SIGNED, FT8XX_OPT_CENTER, FT8XX_OPT_CENTERX, FT8XX_OPT_CENTERY, FT8XX_OPT_RIGHTX
eERRORRESULT FT8XX_DrawNumber(FT8XX *pComp, int16_t x, int16_t y, uint8_t font, uint16_t options, int32_t number);
//! Draw a gradient (CMD_GRADIENT) from the point 0 to the point 1 (colors 0xRRGGBB). It paints between the two lines perpendicular to the axis through the two points, inside the scissor
eERRORRESULT FT8XX_DrawGradient(FT8XX *pComp, int16_t x0, int16_t y0, uint32_t rgb0, int16_t x1, int16_t y1, uint32_t rgb1);
//! Start the spinner (CMD_SPINNER) at (x, y): 'style' 0 = circle of dots, 1 = line of dots, 2 = clock hand, 3 = rotating dots. 'scale' 0 = small to 2 = large. Stop it with CMD_STOP
eERRORRESULT FT8XX_DrawSpinner(FT8XX *pComp, int16_t x, int16_t y, uint16_t style, uint16_t scale);

//! Set the current matrix to the identity (CMD_LOADIDENTITY)
eERRORRESULT FT8XX_MatrixLoadIdentity(FT8XX *pComp);
//! Apply a scale to the current matrix (CMD_SCALE): factors in 16.16 fixed point (65536 = 1.0, negative values flip)
eERRORRESULT FT8XX_MatrixScale(FT8XX *pComp, int32_t scaleX, int32_t scaleY);
//! Apply a rotation to the current matrix (CMD_ROTATE): 'angle' in units of 1/65536 of a turn, clockwise
eERRORRESULT FT8XX_MatrixRotate(FT8XX *pComp, int32_t angle);
//! Apply a translation to the current matrix (CMD_TRANSLATE): in 16.16 fixed point (65536 = 1 pixel)
eERRORRESULT FT8XX_MatrixTranslate(FT8XX *pComp, int32_t translateX, int32_t translateY);
//! Write the current matrix to the display list as the bitmap transform A to F (CMD_SETMATRIX)
eERRORRESULT FT8XX_MatrixSet(FT8XX *pComp);

//! Set the base of the numbers of FT8XX_DrawNumber(): 2 to 36, 10 after a reset of the co-processor (CMD_SETBASE, FT81x only)
eERRORRESULT FT8XX_SetBase(FT8XX *pComp, const uint8_t base);
//! Set the bitmap handle that the widgets use to draw, 15 after a reset of the co-processor (CMD_SETSCRATCH, FT81x only)
eERRORRESULT FT8XX_SetScratch(FT8XX *pComp, const uint8_t handle);
//! Get the current matrix (CMD_GETMATRIX): 'matrix' receives the 6 coefficients A to F. Waits the result, not available in an update. A FT812 gives them in 16.16 fixed point (65536 = 1.0), and it is the matrix
//! of the bitmap transform, from the screen to the bitmap: after FT8XX_MatrixScale() of 2, A is 32768 (0.5), after FT8XX_MatrixTranslate() of 10 pixels, C is -10 x 65536
eERRORRESULT FT8XX_GetMatrix(FT8XX *pComp, int32_t* const matrix);
#endif // #ifdef FT8XX_USE_WIDGETS
#define FT8XX_DLSTART  FT8XX_CMD(FT8XX_CMD_DLSTART) //!< Commands to start a new display list


/*! @brief Append commands to current display list on the FT8XX screen
 * @details Append more commands to current display list
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] offsetRAMG Is the offset in RAM_G of the data to append
 * @param[in] size Set the size of the data in bytes to append. Shall be 4-bytes aligned
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AppendToDisplayList(FT8XX *pComp, const uint32_t offsetRAMG, const uint32_t size);
#define FT8XX_APPEND(offsetRAMG,size)  FT8XX_CMD(FT8XX_CMD_APPEND),       \
                                       FT8XX_PARAM_TO_UINT32(offsetRAMG), \
                                       FT8XX_PARAM_TO_UINT32(size) //!< Commands to append data to current display list


/*! @brief Swap the current display list on the FT8XX screen
 * @details When the co-processor engine executes this command, it requests a display list swap immediately after the current display list is scanned out.
 * Internally, the co-processor engine implements this command by writing to REG_DLSWAP. Refer to the REG_DLSWAP Definition.
 * This co-processor engine command will not generate any display list command into display list memory RAM_DL
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_SwapDisplayList(FT8XX *pComp);
#define FT8XX_SWAP_DISPLAY_LIST  FT8XX_CMD(FT8XX_CMD_SWAP) //!< Commands to swap


/*! @brief End the current display list on the FT8XX screen
 * @details End the display list. FT8XX will ignore all the commands following this command
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_EndDisplayList(FT8XX *pComp);
#define FT8XX_END_DISPLAY_LIST  FT8XX_DISPLAY //!< Commands to end the current display list

//-----------------------------------------------------------------------------


/*! @brief Draw a point at specified coordinate on the FT8XX screen
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the point
 * @param[in] y Is the Y coordinate of the point
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawPoint(FT8XX *pComp, const int16_t x, const int16_t y);
#define FT8XX_DRAW_POINT(x,y)  FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS), \
                               FT8XX_VERTEX2F_PX((x),(y)) //!< Commands to draw a single point at X and Y coordinate


/*! @brief Draw a line at specified coordinate on the FT8XX screen
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x1 Is the X coordinate of the first point
 * @param[in] y1 Is the Y coordinate of the first point
 * @param[in] x2 Is the X coordinate of the second point
 * @param[in] y2 Is the Y coordinate of the second point
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawLine(FT8XX *pComp, const int16_t x1, const int16_t y1, const int16_t x2, const int16_t y2);
#define FT8XX_DRAW_LINE(x1,y1,x2,y2)  FT8XX_BEGIN(FT8XX_PRIM_OP_LINES), \
                                      FT8XX_VERTEX2F_PX((x1),(y1)),   \
                                      FT8XX_VERTEX2F_PX((x2),(y2)) //!< Commands to draw a single line at X1,Y1 coordinate to X2,Y2 coordinate


/*! @brief Draw a rectangle at specified coordinate on the FT8XX screen
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the first point
 * @param[in] y Is the Y coordinate of the first point
 * @param[in] width Is the width of the rectangle
 * @param[in] height Is the height of the rectangle
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawRect(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height);
#define FT8XX_DRAW_RECT(x,y,width,height)  FT8XX_BEGIN(FT8XX_PRIM_OP_RECTS), \
                                           FT8XX_VERTEX2F_PX((x),(y)), \
                                           FT8XX_VERTEX2F_PX(((x) + (width)),((y) + (height))) //!< Commands to draw a rectangle at X,Y coordinate with width,height size


/*! @brief Draw a circle at specified coordinate on the FT8XX screen
 * @warning This function will change the point size
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the point
 * @param[in] y Is the Y coordinate of the point
 * @param[in] size Is the size of the circle
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawCircle(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t size);
#define FT8XX_DRAW_CIRCLE(x,y,size)  FT8XX_POINT_SIZE(size),            \
                                     FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS), \
                                     FT8XX_VERTEX2F_PX((x),(y)) //!< Commands to draw a circle at X and Y coordinate


/*! @brief Draw a line strip at multiple coordinate on the FT8XX screen
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] count Is the count of vertex to draw
 * @param[in] ... Are the set of points. Each argument shall be filled with #FT8XX_POINT(x,y)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawLineStrip(FT8XX *pComp, uint32_t count, ...);
#define FT8XX_POINT(x,y)            ( (((uint32_t)(x) & 0xFFFF) << 16) | ((uint32_t)(y) & 0xFFFF) ) //!< Use this macro to fill each parameters of #FT8XX_DrawLineStrip()
#define FT8XX_DRAWSTRIP_START(x,y)  FT8XX_BEGIN(FT8XX_PRIM_OP_LINE_STRIP), \
                                    FT8XX_VERTEX2F_PX((x),(y)) //!< Commands to start a strip line at X,Y coordinate
#define FT8XX_DRAWSTRIP_NEXT(x,y)   FT8XX_VERTEX2F_PX((x),(y)) //!< Commands to continue the strip line at X,Y coordinate
#define FT8XX_DRAWSTRIP_END         FT8XX_END                    //!< Commands to end the strip line


/*! @brief Draw a character at specified coordinate on the FT8XX screen
 * @warning FONT size > 31, the function will call #FT8XX_SetROMFONTbitmapHandle() and use the handle 15
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the point
 * @param[in] y Is the Y coordinate of the point
 * @param[in] fontSize Is the FONT size
 * @param[in] character Is the character to draw
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawCharacter(FT8XX *pComp, const int16_t x, const int16_t y, const uint8_t fontSize, const char character);
#define FT8XX_DRAW_CHAR(x,y,handle,character)  FT8XX_BEGIN(FT8XX_PRIM_OP_BITMAPS), \
                                               FT8XX_VERTEX2II((x),(y),(handle),(character)) //!< Commands to draw a character at X and Y coordinate with selected FONT


/*! @brief Draw a text at specified coordinate on the FT8XX screen
 * @warning FONT size > 31, the function will call #FT8XX_SetROMFONTbitmapHandle() and use the handle 15
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the point
 * @param[in] y Is the Y coordinate of the point
 * @param[in] fontSize Is the FONT size
 * @param[in] options Is the drawing option. @see #setFT8XX_TextOptParam
 * @param[in] *format Format string (printf format), followed by arguments. With `FT8XX_USE_INTEGER_PRINTF` it shall not use `%f`, `%e` or `%g`
 * @param[in] ... Arguments for format specification
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DrawText(FT8XX *pComp, const int16_t x, const int16_t y, const uint8_t fontSize, const setFT8XX_TextOptParam options, const char* format, ...) _FORMATPRINTF67_;
#define FT8XX_DRAW_TEXT_START(x,y,fontSize,option)    FT8XX_CMD(FT8XX_CMD_TEXT),       \
                                                      FT8XX_2PARAM_TO_UINT32((x),(y)), \
                                                      FT8XX_2PARAM_TO_UINT32((fontSize),(option))             //!< Commands to start a text at X,Y coordinate with selected FONT and options
#define FT8XX_DRAW_TEXT_NEXT(char1,char2,char3,char4) FT8XX_4PARAM_TO_UINT32((char1),(char2),(char3),(char4)) //!< Commands to continue the text to draw
#define FT8XX_DRAW_TEXT_END                           FT8XX_END                                               //!< Commands to end the text

//! Compile-time assertion that string s fits within the specified tier size. On failure, the compiler will report a negative-size error on a field named "string_too_long_for_FT8XX_TEXT_XX", making the cause obvious.
#ifdef __cplusplus // A type cannot be defined in a sizeof expression in C++: use an array type that has a negative size when the text is too long
#  define FT8XX_TEXT_ASSERT_FITS(s, size)  ((void)sizeof(char[1 - 2 * (int)(sizeof(s) > (size))]))
#else
#  define FT8XX_TEXT_ASSERT_FITS(s, size)  ((void)sizeof(struct { char string_too_long_for_FT8XX_TEXT_##size[1 - 2 * (int)(sizeof(s) > (size))]; }))
#endif

//! Safe access to a character in a string literal: returns 0 beyond the string length
#define FT8XX_SC(s, i)  ((i) < sizeof(s) ? (uint8_t)(s)[i] : 0u)

//! Pack 4 characters starting at offset o from string s into a single uint32_t
#define FT8XX_TEXT4(s, o)  FT8XX_DRAW_TEXT_NEXT(FT8XX_SC(s,o), FT8XX_SC(s,o+1), FT8XX_SC(s,o+2), FT8XX_SC(s,o+3))

/*! Text helper macros for various string lengths, in 4-character increments. Choose the macro whose number is >= strlen(text)+1 (to include the null terminator).
 * Null padding beyond the string is automatic thanks to FT8XX_SC.
 */
#define FT8XX_TEXT_4(s)   ( FT8XX_TEXT_ASSERT_FITS(s,  4), FT8XX_TEXT4(s, 0) )
#define FT8XX_TEXT_8(s)   ( FT8XX_TEXT_ASSERT_FITS(s,  8), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4)
#define FT8XX_TEXT_12(s)  ( FT8XX_TEXT_ASSERT_FITS(s, 12), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4), FT8XX_TEXT4(s, 8)
#define FT8XX_TEXT_16(s)  ( FT8XX_TEXT_ASSERT_FITS(s, 16), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4), FT8XX_TEXT4(s, 8), FT8XX_TEXT4(s, 12)
#define FT8XX_TEXT_20(s)  ( FT8XX_TEXT_ASSERT_FITS(s, 20), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4), FT8XX_TEXT4(s, 8), FT8XX_TEXT4(s, 12), FT8XX_TEXT4(s, 16)
#define FT8XX_TEXT_24(s)  ( FT8XX_TEXT_ASSERT_FITS(s, 24), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4), FT8XX_TEXT4(s, 8), FT8XX_TEXT4(s, 12), FT8XX_TEXT4(s, 16), FT8XX_TEXT4(s, 20)
#define FT8XX_TEXT_28(s)  ( FT8XX_TEXT_ASSERT_FITS(s, 28), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4), FT8XX_TEXT4(s, 8), FT8XX_TEXT4(s, 12), FT8XX_TEXT4(s, 16), FT8XX_TEXT4(s, 20), FT8XX_TEXT4(s, 24)
#define FT8XX_TEXT_32(s)  ( FT8XX_TEXT_ASSERT_FITS(s, 32), FT8XX_TEXT4(s, 0)), FT8XX_TEXT4(s, 4), FT8XX_TEXT4(s, 8), FT8XX_TEXT4(s, 12), FT8XX_TEXT4(s, 16), FT8XX_TEXT4(s, 20), FT8XX_TEXT4(s, 24), FT8XX_TEXT4(s, 28)


/*! @brief Load (decompress) an image into RAM_G in the FT8XX screen
 * @details Decompress the following JPEG or PNG image data into an FT8XX bitmap, in RAM_G. The image data should be in the following formats:
 *   - Regular baseline JPEG (JFIF)
 *   - PNG, except Adam-7 interlaced images. Only bit-depth 8 is supported, bit-depths 1, 2, 4, and 16 are not
 * The PNG standard defines several image color formats. Each format is loaded as a bitmap as follows:
 *   - Grayscale loads as L8
 *   - Truecolor loads as RGB565
 *   - Indexed loads as PALETTED565 or PALETTED4444
 *   - Grayscale and alpha not supported
 *   - Truecolor and alpha loads as ARGB4
 * When loading indexed images, CMD_LOADIMAGE generates a PALETTE_SOURCE instruction to the display list to specify the palette.
 * CMD_LOADIMAGE uses PALETTED4444 if the indexed image contains transparency, or PALETTED565 otherwise.
 * For JPEG images, the bitmap is loaded as either a RGB565 or L8 format bitmap, depending on the original image. If OPT_MONO is given, L8 is used.
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] srcDataPos Indicates where the `data` will be stored
 * @param[in] decompressAddr Is the offset address where the decompressed image will be stored in the RAM_G (Start at 0)
 * @param[in] *data Image data to decompress
 * @param[in] dataSize Is the size of the image data to decompress
 * @param[out] *width Is the width of the image which was decompressed
 * @param[out] *height Is the height of the image which was decompressed
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_LoadImage(FT8XX *pComp, eFT8XX_LoadImageSourceData srcDataPos, const uint32_t decompressAddr, const uint8_t* data, uint32_t dataSize, uint16_t* const width, uint16_t* const height);
#define FT8XX_LOADIMAGE_START(decompressAddr,options)  FT8XX_CMD(FT8XX_CMD_LOADIMAGE),        \
                                                       FT8XX_PARAM_TO_UINT32(decompressAddr), \
                                                       FT8XX_PARAM_TO_UINT32(options) //!< Commands to load an image (decompress) into RAM_G
#define FT8XX_LOADIMAGE_DATA(data,size)                (uint32_t)*(data)              //!< Commands to send the image data into CMD buffer


/*! @brief Get last decompressed image properties in the FT8XX screen
 * @warning Not available if there is an update in progress
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *decompressAddr Is where the offset address where the decompressed image is in the RAM_G will be stored. This parameter can be NULL if not needed
 * @param[out] *width Is the width of the image which was decompressed. This parameter can be NULL if not needed
 * @param[out] *height Is the height of the image which was decompressed. This parameter can be NULL if not needed
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_GetImageProperties(FT8XX *pComp, uint32_t* const decompressAddr, uint16_t* const width, uint16_t* const height);
#define FT8XX_GET_IMAGE_PROPS  FT8XX_CMD(FT8XX_CMD_GETPROPS),    \
                               FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF), \
                               FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF), \
                               FT8XX_SWAP_IF_NEEDED(0xFFFFFFFF) //!< Commands to get last decompressed image properties


/*! @brief Compute the bitmap line stride in bytes for a given pixel format and width
 * @details Handles sub-byte formats (L1, L2, L4) by rounding up to byte boundary.
 * For unsupported or special formats (TEXT8X8, TEXTVGA, BARGRAPH), returns 0
 * @param[in] format Is the bitmap pixel format
 * @param[in] width Is the bitmap width in pixels
 * @return Returns the line stride in bytes, or 0 if the format is not a standard pixel format
 */
uint16_t FT8XX_GetBytesPerPixel(const eFT8XX_BitmapPixelFormat format, const uint16_t width);


/*! @brief Display a bitmap image from RAM_G in the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] offsetRAMG Is the offset in RAM_G of the bitmap
 * @param[in] x Is the X coordinate of the point
 * @param[in] y Is the Y coordinate of the point
 * @param[in] width Is the width of the bitmap in pixels
 * @param[in] height Is the height of the bitmap in lines
 * @param[in] stride Is the bitmap line stride in bytes. Use #FT8XX_GetBytesPerPixel() to compute it from format and width
 * @param[in] scale Is the scale to apply to the bitmap
 * @param[in] rotation Is the rotation to apply to the bitmap in degrees
 * @param[in] bitmapPixelFormat Specify the source bitmap memory format and layout for the draw
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_DisplayBitmap(FT8XX *pComp, const uint32_t offsetRAMG, const uint16_t x, const uint16_t y, const uint16_t width, const uint16_t height, const uint16_t stride, const int16_t scale, const int16_t rotation, const eFT8XX_BitmapPixelFormat bitmapPixelFormat);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// FT8XX audio API
//********************************************************************************************************************

//! REG_SOUND Register (Address: 0x302088)
PACKITEM
typedef union __PACKED__ FT8XX_SOUND_Register
{
  uint16_t SOUND;
  uint8_t Bytes[sizeof(uint16_t)];
  struct
  {
    uint16_t EFFECT: 8; //!< 0- 7 - Sound effect
    uint16_t NOTE  : 8; //!< 8-15 - The MIDI note of the sound effect (0 = middle C). Used only by the sound effects that are pitch adjustable, ignored by the others
  } Bits;
} FT8XX_SOUND_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_SOUND_Register, 2);

//! ANSI note effect enumerator
typedef enum
{
  FT8XX_ANSI_EFFECT_A0  = 21, /*!< MIDI note:  21; ANSI note: A0 ; Freq:   27.5Hz */    FT8XX_ANSI_EFFECT_F4  =  65, /*!< MIDI note:  65; ANSI note: F4 ; Freq:  349.2Hz */
  FT8XX_ANSI_EFFECT_As0 = 22, /*!< MIDI note:  22; ANSI note: A#0; Freq:   29.1Hz */    FT8XX_ANSI_EFFECT_Fs4 =  66, /*!< MIDI note:  66; ANSI note: F#4; Freq:  370.0Hz */
  FT8XX_ANSI_EFFECT_B0  = 23, /*!< MIDI note:  23; ANSI note: B0 ; Freq:   30.9Hz */    FT8XX_ANSI_EFFECT_G4  =  67, /*!< MIDI note:  67; ANSI note: G4 ; Freq:  392.0Hz */
  FT8XX_ANSI_EFFECT_C1  = 24, /*!< MIDI note:  24; ANSI note: C1 ; Freq:   32.7Hz */    FT8XX_ANSI_EFFECT_Gs4 =  68, /*!< MIDI note:  68; ANSI note: G#4; Freq:  415.3Hz */
  FT8XX_ANSI_EFFECT_Cs1 = 25, /*!< MIDI note:  25; ANSI note: C#1; Freq:   34.6Hz */    FT8XX_ANSI_EFFECT_A4  =  69, /*!< MIDI note:  69; ANSI note: A4 ; Freq:  440.0Hz */
  FT8XX_ANSI_EFFECT_D1  = 26, /*!< MIDI note:  26; ANSI note: D1 ; Freq:   36.7Hz */    FT8XX_ANSI_EFFECT_As4 =  70, /*!< MIDI note:  70; ANSI note: A#4; Freq:  466.2Hz */
  FT8XX_ANSI_EFFECT_Ds1 = 27, /*!< MIDI note:  27; ANSI note: D#1; Freq:   38.9Hz */    FT8XX_ANSI_EFFECT_B4  =  71, /*!< MIDI note:  71; ANSI note: B4 ; Freq:  493.9Hz */
  FT8XX_ANSI_EFFECT_E1  = 28, /*!< MIDI note:  28; ANSI note: E1 ; Freq:   41.2Hz */    FT8XX_ANSI_EFFECT_C5  =  72, /*!< MIDI note:  72; ANSI note: C5 ; Freq:  523.3Hz */
  FT8XX_ANSI_EFFECT_F1  = 29, /*!< MIDI note:  29; ANSI note: F1 ; Freq:   43.7Hz */    FT8XX_ANSI_EFFECT_Cs5 =  73, /*!< MIDI note:  73; ANSI note: C#5; Freq:  554.4Hz */
  FT8XX_ANSI_EFFECT_Fs1 = 30, /*!< MIDI note:  30; ANSI note: F#1; Freq:   46.2Hz */    FT8XX_ANSI_EFFECT_D5  =  74, /*!< MIDI note:  74; ANSI note: D5 ; Freq:  587.3Hz */
  FT8XX_ANSI_EFFECT_G1  = 31, /*!< MIDI note:  31; ANSI note: G1 ; Freq:   49.0Hz */    FT8XX_ANSI_EFFECT_Ds5 =  75, /*!< MIDI note:  75; ANSI note: D#5; Freq:  622.3Hz */
  FT8XX_ANSI_EFFECT_Gs1 = 32, /*!< MIDI note:  32; ANSI note: G#1; Freq:   51.9Hz */    FT8XX_ANSI_EFFECT_E5  =  76, /*!< MIDI note:  76; ANSI note: E5 ; Freq:  659.3Hz */
  FT8XX_ANSI_EFFECT_A1  = 33, /*!< MIDI note:  33; ANSI note: A1 ; Freq:   55.0Hz */    FT8XX_ANSI_EFFECT_F5  =  77, /*!< MIDI note:  77; ANSI note: F5 ; Freq:  698.5Hz */
  FT8XX_ANSI_EFFECT_As1 = 34, /*!< MIDI note:  34; ANSI note: A#1; Freq:   58.3Hz */    FT8XX_ANSI_EFFECT_Fs5 =  78, /*!< MIDI note:  78; ANSI note: F#5; Freq:  740.0Hz */
  FT8XX_ANSI_EFFECT_B1  = 35, /*!< MIDI note:  35; ANSI note: B1 ; Freq:   61.7Hz */    FT8XX_ANSI_EFFECT_G5  =  79, /*!< MIDI note:  79; ANSI note: G5 ; Freq:  784.0Hz */
  FT8XX_ANSI_EFFECT_C2  = 36, /*!< MIDI note:  36; ANSI note: C2 ; Freq:   65.4Hz */    FT8XX_ANSI_EFFECT_Gs5 =  80, /*!< MIDI note:  80; ANSI note: G#5; Freq:  830.6Hz */
  FT8XX_ANSI_EFFECT_Cs2 = 37, /*!< MIDI note:  37; ANSI note: C#2; Freq:   69.3Hz */    FT8XX_ANSI_EFFECT_A5  =  81, /*!< MIDI note:  81; ANSI note: A5 ; Freq:  880.0Hz */
  FT8XX_ANSI_EFFECT_D2  = 38, /*!< MIDI note:  38; ANSI note: D2 ; Freq:   73.4Hz */    FT8XX_ANSI_EFFECT_As5 =  82, /*!< MIDI note:  82; ANSI note: A#5; Freq:  932.3Hz */
  FT8XX_ANSI_EFFECT_Ds2 = 39, /*!< MIDI note:  39; ANSI note: D#2; Freq:   77.8Hz */    FT8XX_ANSI_EFFECT_B5  =  83, /*!< MIDI note:  83; ANSI note: B5 ; Freq:  987.8Hz */
  FT8XX_ANSI_EFFECT_E2  = 40, /*!< MIDI note:  40; ANSI note: E2 ; Freq:   82.4Hz */    FT8XX_ANSI_EFFECT_C6  =  84, /*!< MIDI note:  84; ANSI note: C6 ; Freq: 1046.5Hz */
  FT8XX_ANSI_EFFECT_F2  = 41, /*!< MIDI note:  41; ANSI note: F2 ; Freq:   87.3Hz */    FT8XX_ANSI_EFFECT_Cs6 =  85, /*!< MIDI note:  85; ANSI note: C#6; Freq: 1108.7Hz */
  FT8XX_ANSI_EFFECT_Fs2 = 42, /*!< MIDI note:  42; ANSI note: F#2; Freq:   92.5Hz */    FT8XX_ANSI_EFFECT_D6  =  86, /*!< MIDI note:  86; ANSI note: D6 ; Freq: 1174.7Hz */
  FT8XX_ANSI_EFFECT_G2  = 43, /*!< MIDI note:  43; ANSI note: G2 ; Freq:   98.0Hz */    FT8XX_ANSI_EFFECT_Ds6 =  87, /*!< MIDI note:  87; ANSI note: D#6; Freq: 1244.5Hz */
  FT8XX_ANSI_EFFECT_Gs2 = 44, /*!< MIDI note:  44; ANSI note: G#2; Freq:  103.8Hz */    FT8XX_ANSI_EFFECT_E6  =  88, /*!< MIDI note:  88; ANSI note: E6 ; Freq: 1318.5Hz */
  FT8XX_ANSI_EFFECT_A2  = 45, /*!< MIDI note:  45; ANSI note: A2 ; Freq:  110.0Hz */    FT8XX_ANSI_EFFECT_F6  =  89, /*!< MIDI note:  89; ANSI note: F6 ; Freq: 1396.9Hz */
  FT8XX_ANSI_EFFECT_As2 = 46, /*!< MIDI note:  46; ANSI note: A#2; Freq:  116.5Hz */    FT8XX_ANSI_EFFECT_Fs6 =  90, /*!< MIDI note:  90; ANSI note: F#6; Freq: 1480.0Hz */
  FT8XX_ANSI_EFFECT_B2  = 47, /*!< MIDI note:  47; ANSI note: B2 ; Freq:  123.5Hz */    FT8XX_ANSI_EFFECT_G6  =  91, /*!< MIDI note:  91; ANSI note: G6 ; Freq: 1568.0Hz */
  FT8XX_ANSI_EFFECT_C3  = 48, /*!< MIDI note:  48; ANSI note: C3 ; Freq:  130.8Hz */    FT8XX_ANSI_EFFECT_Gs6 =  92, /*!< MIDI note:  92; ANSI note: G#6; Freq: 1661.2Hz */
  FT8XX_ANSI_EFFECT_Cs3 = 49, /*!< MIDI note:  49; ANSI note: C#3; Freq:  138.6Hz */    FT8XX_ANSI_EFFECT_A6  =  93, /*!< MIDI note:  93; ANSI note: A6 ; Freq: 1760.0Hz */
  FT8XX_ANSI_EFFECT_D3  = 50, /*!< MIDI note:  50; ANSI note: D3 ; Freq:  146.8Hz */    FT8XX_ANSI_EFFECT_As6 =  94, /*!< MIDI note:  94; ANSI note: A#6; Freq: 1864.7Hz */
  FT8XX_ANSI_EFFECT_Ds3 = 51, /*!< MIDI note:  51; ANSI note: D#3; Freq:  155.6Hz */    FT8XX_ANSI_EFFECT_B6  =  95, /*!< MIDI note:  95; ANSI note: B6 ; Freq: 1975.5Hz */
  FT8XX_ANSI_EFFECT_E3  = 52, /*!< MIDI note:  52; ANSI note: E3 ; Freq:  164.8Hz */    FT8XX_ANSI_EFFECT_C7  =  96, /*!< MIDI note:  96; ANSI note: C7 ; Freq: 2093.0Hz */
  FT8XX_ANSI_EFFECT_F3  = 53, /*!< MIDI note:  53; ANSI note: F3 ; Freq:  174.6Hz */    FT8XX_ANSI_EFFECT_Cs7 =  97, /*!< MIDI note:  97; ANSI note: C#7; Freq: 2217.5Hz */
  FT8XX_ANSI_EFFECT_Fs3 = 54, /*!< MIDI note:  54; ANSI note: F#3; Freq:  185.0Hz */    FT8XX_ANSI_EFFECT_D7  =  98, /*!< MIDI note:  98; ANSI note: D7 ; Freq: 2349.3Hz */
  FT8XX_ANSI_EFFECT_G3  = 55, /*!< MIDI note:  55; ANSI note: G3 ; Freq:  196.0Hz */    FT8XX_ANSI_EFFECT_Ds7 =  99, /*!< MIDI note:  99; ANSI note: D#7; Freq: 2489.0Hz */
  FT8XX_ANSI_EFFECT_Gs3 = 56, /*!< MIDI note:  56; ANSI note: G#3; Freq:  207.7Hz */    FT8XX_ANSI_EFFECT_E7  = 100, /*!< MIDI note: 100; ANSI note: E7 ; Freq: 2637.0Hz */
  FT8XX_ANSI_EFFECT_A3  = 57, /*!< MIDI note:  57; ANSI note: A3 ; Freq:  220.0Hz */    FT8XX_ANSI_EFFECT_F7  = 101, /*!< MIDI note: 101; ANSI note: F7 ; Freq: 2793.8Hz */
  FT8XX_ANSI_EFFECT_As3 = 58, /*!< MIDI note:  58; ANSI note: A#3; Freq:  233.1Hz */    FT8XX_ANSI_EFFECT_Fs7 = 102, /*!< MIDI note: 102; ANSI note: F#7; Freq: 2960.0Hz */
  FT8XX_ANSI_EFFECT_B3  = 59, /*!< MIDI note:  59; ANSI note: B3 ; Freq:  246.9Hz */    FT8XX_ANSI_EFFECT_G7  = 103, /*!< MIDI note: 103; ANSI note: G7 ; Freq: 3136.0Hz */
  FT8XX_ANSI_EFFECT_C4  = 60, /*!< MIDI note:  60; ANSI note: C4 ; Freq:  261.6Hz */    FT8XX_ANSI_EFFECT_Gs7 = 104, /*!< MIDI note: 104; ANSI note: G#7; Freq: 3322.4Hz */
  FT8XX_ANSI_EFFECT_Cs4 = 61, /*!< MIDI note:  61; ANSI note: C#4; Freq:  277.2Hz */    FT8XX_ANSI_EFFECT_A7  = 105, /*!< MIDI note: 105; ANSI note: A7 ; Freq: 3520.0Hz */
  FT8XX_ANSI_EFFECT_D4  = 62, /*!< MIDI note:  62; ANSI note: D4 ; Freq:  293.7Hz */    FT8XX_ANSI_EFFECT_As7 = 106, /*!< MIDI note: 106; ANSI note: A#7; Freq: 3729.3Hz */
  FT8XX_ANSI_EFFECT_Ds4 = 63, /*!< MIDI note:  63; ANSI note: D#4; Freq:  311.1Hz */    FT8XX_ANSI_EFFECT_B7  = 107, /*!< MIDI note: 107; ANSI note: B7 ; Freq: 3951.1Hz */
  FT8XX_ANSI_EFFECT_E4  = 64, /*!< MIDI note:  64; ANSI note: E4 ; Freq:  329.6Hz */    FT8XX_ANSI_EFFECT_C8  = 108, /*!< MIDI note: 108; ANSI note: C8 ; Freq: 4186.0Hz */
} eFT8XX_ANSInoteEffect;

typedef uint8_t FT8XX_MIDInoteEffect; //!< MIDI note effect value (21..108)

#define FT8XX_AUDIO_SOUND_NOTE_Pos         8
#define FT8XX_AUDIO_SOUND_NOTE_Mask        (0xFFu << FT8XX_AUDIO_SOUND_NOTE_Pos)
#define FT8XX_AUDIO_SOUND_NOTE_SET(value)  (((uint16_t)(value) << FT8XX_AUDIO_SOUND_NOTE_Pos) & FT8XX_AUDIO_SOUND_NOTE_Mask) //!< Set the audio sound note

//! Sound effect enumerator
typedef enum
{
  FT8XX_SOUND_SILENCE       = 0x00, //!< [Continuous: Y; Pitch adjust: N] No sound
  FT8XX_SOUND_SQUARE_WAVE   = 0x01, //!< [Continuous: Y; Pitch adjust: Y] Square wave
  FT8XX_SOUND_SINE_WAVE     = 0x02, //!< [Continuous: Y; Pitch adjust: Y] Sine wave
  FT8XX_SOUND_SAWTOOTH_WAVE = 0x03, //!< [Continuous: Y; Pitch adjust: Y] Sawtooth wave
  FT8XX_SOUND_TRIANGLE_WAVE = 0x04, //!< [Continuous: Y; Pitch adjust: Y] Triangle wave
  FT8XX_SOUND_BEEPING       = 0x05, //!< [Continuous: Y; Pitch adjust: Y] Beeping
  FT8XX_SOUND_ALARM         = 0x06, //!< [Continuous: Y; Pitch adjust: Y] Alarm
  FT8XX_SOUND_WARBLE        = 0x07, //!< [Continuous: Y; Pitch adjust: Y] Warble
  FT8XX_SOUND_CAROUSEL      = 0x08, //!< [Continuous: Y; Pitch adjust: Y] Carousel
  FT8XX_SOUND_1_SHORT_PIP   = 0x10, //!< [Continuous: N; Pitch adjust: Y] 1 short pip
  FT8XX_SOUND_2_SHORT_PIPS  = 0x11, //!< [Continuous: N; Pitch adjust: Y] 2 short pip
  FT8XX_SOUND_3_SHORT_PIPS  = 0x12, //!< [Continuous: N; Pitch adjust: Y] 3 short pip
  FT8XX_SOUND_4_SHORT_PIPS  = 0x13, //!< [Continuous: N; Pitch adjust: Y] 4 short pip
  FT8XX_SOUND_5_SHORT_PIPS  = 0x14, //!< [Continuous: N; Pitch adjust: Y] 5 short pip
  FT8XX_SOUND_6_SHORT_PIPS  = 0x15, //!< [Continuous: N; Pitch adjust: Y] 6 short pip
  FT8XX_SOUND_7_SHORT_PIPS  = 0x16, //!< [Continuous: N; Pitch adjust: Y] 7 short pip
  FT8XX_SOUND_8_SHORT_PIPS  = 0x17, //!< [Continuous: N; Pitch adjust: Y] 8 short pip
  FT8XX_SOUND_9_SHORT_PIPS  = 0x18, //!< [Continuous: N; Pitch adjust: Y] 9 short pip
  FT8XX_SOUND_10_SHORT_PIPS = 0x19, //!< [Continuous: N; Pitch adjust: Y] 10 short pip
  FT8XX_SOUND_11_SHORT_PIPS = 0x1A, //!< [Continuous: N; Pitch adjust: Y] 11 short pip
  FT8XX_SOUND_12_SHORT_PIPS = 0x1B, //!< [Continuous: N; Pitch adjust: Y] 12 short pip
  FT8XX_SOUND_13_SHORT_PIPS = 0x1C, //!< [Continuous: N; Pitch adjust: Y] 13 short pip
  FT8XX_SOUND_14_SHORT_PIPS = 0x1D, //!< [Continuous: N; Pitch adjust: Y] 14 short pip
  FT8XX_SOUND_15_SHORT_PIPS = 0x1E, //!< [Continuous: N; Pitch adjust: Y] 15 short pip
  FT8XX_SOUND_16_SHORT_PIPS = 0x1F, //!< [Continuous: N; Pitch adjust: Y] 16 short pip
  FT8XX_SOUND_DTMF_HASH     = 0x23, //!< [Continuous: Y; Pitch adjust: N] DTMF #
  FT8XX_SOUND_DTMF_STAR     = 0x2A, //!< [Continuous: Y; Pitch adjust: N] DTMF * (0x2A as the ASCII code; 0x2C is silent, measured on a FT812)
  FT8XX_SOUND_DTMF_0        = 0x30, //!< [Continuous: Y; Pitch adjust: N] DTMF 0
  FT8XX_SOUND_DTMF_1        = 0x31, //!< [Continuous: Y; Pitch adjust: N] DTMF 1
  FT8XX_SOUND_DTMF_2        = 0x32, //!< [Continuous: Y; Pitch adjust: N] DTMF 2
  FT8XX_SOUND_DTMF_3        = 0x33, //!< [Continuous: Y; Pitch adjust: N] DTMF 3
  FT8XX_SOUND_DTMF_4        = 0x34, //!< [Continuous: Y; Pitch adjust: N] DTMF 4
  FT8XX_SOUND_DTMF_5        = 0x35, //!< [Continuous: Y; Pitch adjust: N] DTMF 5
  FT8XX_SOUND_DTMF_6        = 0x36, //!< [Continuous: Y; Pitch adjust: N] DTMF 6
  FT8XX_SOUND_DTMF_7        = 0x37, //!< [Continuous: Y; Pitch adjust: N] DTMF 7
  FT8XX_SOUND_DTMF_8        = 0x38, //!< [Continuous: Y; Pitch adjust: N] DTMF 8
  FT8XX_SOUND_DTMF_9        = 0x39, //!< [Continuous: Y; Pitch adjust: N] DTMF 9
  FT8XX_SOUND_HARP          = 0x40, //!< [Continuous: N; Pitch adjust: Y] Harp
  FT8XX_SOUND_XYLOPHONE     = 0x41, //!< [Continuous: N; Pitch adjust: Y] Xylophone
  FT8XX_SOUND_TUBA          = 0x42, //!< [Continuous: N; Pitch adjust: Y] Tuba
  FT8XX_SOUND_GLOCKENSPIEL  = 0x43, //!< [Continuous: N; Pitch adjust: Y] Glockenspiel
  FT8XX_SOUND_ORGAN         = 0x44, //!< [Continuous: N; Pitch adjust: Y] Organ
  FT8XX_SOUND_TRUMPET       = 0x45, //!< [Continuous: N; Pitch adjust: Y] Trumpet
  FT8XX_SOUND_PIANO         = 0x46, //!< [Continuous: N; Pitch adjust: Y] Piano
  FT8XX_SOUND_CHIMES        = 0x47, //!< [Continuous: N; Pitch adjust: Y] Chimes
  FT8XX_SOUND_MUSIC_BOX     = 0x48, //!< [Continuous: N; Pitch adjust: Y] Music box
  FT8XX_SOUND_BELL          = 0x49, //!< [Continuous: N; Pitch adjust: Y] Bell
  FT8XX_SOUND_CLICK         = 0x50, //!< [Continuous: N; Pitch adjust: N] Click
  FT8XX_SOUND_SWITCH        = 0x51, //!< [Continuous: N; Pitch adjust: N] Switch
  FT8XX_SOUND_COWBELL       = 0x52, //!< [Continuous: N; Pitch adjust: N] Cowbell
  FT8XX_SOUND_NOTCH         = 0x53, //!< [Continuous: N; Pitch adjust: N] Notch
  FT8XX_SOUND_HIHAT         = 0x54, //!< [Continuous: N; Pitch adjust: N] Hihat
  FT8XX_SOUND_KICKDRUM      = 0x55, //!< [Continuous: N; Pitch adjust: N] Kickdrum
  FT8XX_SOUND_POP           = 0x56, //!< [Continuous: N; Pitch adjust: N] Pop
  FT8XX_SOUND_CLACK         = 0x57, //!< [Continuous: N; Pitch adjust: N] Clack
  FT8XX_SOUND_CHACK         = 0x58, //!< [Continuous: N; Pitch adjust: N] Check
  FT8XX_SOUND_MUTE          = 0x60, //!< [Continuous: N; Pitch adjust: N] Mute (measured on a FT812: a 20 ms thump, it does not mute the sounds played after it)
  FT8XX_SOUND_UNMUTE        = 0x61, //!< [Continuous: N; Pitch adjust: N] Unmute
} eFT8XX_SoundEffect;

#define FT8XX_AUDIO_SOUND_EFFECT_Pos         0
#define FT8XX_AUDIO_SOUND_EFFECT_Mask        (0xFFu << FT8XX_AUDIO_SOUND_EFFECT_Pos)
#define FT8XX_AUDIO_SOUND_EFFECT_SET(value)  (((uint16_t)(value) << FT8XX_AUDIO_SOUND_EFFECT_Pos) & FT8XX_AUDIO_SOUND_EFFECT_Mask) //!< Set the audio sound effect

//-----------------------------------------------------------------------------

#define FT8XX_AUDIO_PLAYSOUND          1 //!< Triggers the play of the synthesized sound effect specified in REG_SOUND
#define FT8XX_AUDIO_IS_PLAYING(value)  ( ((value) & FT8XX_AUDIO_PLAYSOUND) > 0 ) //!< Is a sound playing?

//-----------------------------------------------------------------------------

//! Audio format enumerator
typedef enum
{
  FT8XX_AUDIO_FORMAT_LINEAR = 0b00, //!< Linear Sample format
  FT8XX_AUDIO_FORMAT_ULAW   = 0b01, //!< uLaw Sample format
  FT8XX_AUDIO_FORMAT_ADPCM  = 0b10, //!< 4 bit IMA ADPCM Sample format
  FT8XX_AUDIO_FORMAT_UNDEF  = 0b11, //!< Undefined
} eFT8XX_AudioFormat;

//-----------------------------------------------------------------------------

//! REG_SOUND Register (Address: 0x302088)
PACKITEM
typedef union __PACKED__ FT8XX_PLAYBACK_RDPTR_Register
{
  uint32_t RDPTR;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t PTR: 20; //!<  0-19 - Updated by audio engine while playing audio data from RAM_G. It is the current audio data address which is playing back. The host can read this register to check if the audio engine has consumed all the audio data
    uint32_t    : 12; //!< 20-31
  } Bits;
} FT8XX_PLAYBACK_RDPTR_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_PLAYBACK_RDPTR_Register, 4);

#define FT8XX_AUDIO_READ_POINTER_Pos         0
#define FT8XX_AUDIO_READ_POINTER_Mask        (0xFFFFFu << FT8XX_AUDIO_READ_POINTER_Pos)
#define FT8XX_AUDIO_READ_POINTER_GET(value)  (((uint32_t)(value) & FT8XX_AUDIO_READ_POINTER_Mask) >> FT8XX_AUDIO_READ_POINTER_Pos) //!< Get the audio read pointer

//-----------------------------------------------------------------------------

/*! @brief Set the volume of the playback and of the synthesizer of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] playbackVolume Set the volume for playback
 * @param[in] synthesizerVolume Set the volume for synthesizer sound
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_SetVolume(FT8XX *pComp, const uint8_t playbackVolume, const uint8_t synthesizerVolume);

/*! @brief Play sound of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_PlaySound(FT8XX *pComp);

/*! @brief Is the FT8XX playing sound?
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *isPlaying Is where the result will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_IsSoundPlaying(FT8XX *pComp, bool* const isPlaying);

/*! @brief Set MIDI sound of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] midiNote Set the MIDI note of the sound
 * @param[in] effect Set the effect of the sound
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_SetMIDIsound(FT8XX *pComp, const FT8XX_MIDInoteEffect midiNote, const eFT8XX_SoundEffect effect);

/*! @brief Set ANSI sound of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] ansiNote Set the ANSI note of the sound
 * @param[in] effect Set the effect of the sound
 * @return Returns an #eERRORRESULT value enum
 */
static inline eERRORRESULT FT8XX_AUDIO_SetANSIsound(FT8XX *pComp, const eFT8XX_ANSInoteEffect ansiNote, const eFT8XX_SoundEffect effect)
{
  return FT8XX_AUDIO_SetMIDIsound(pComp, (FT8XX_MIDInoteEffect)ansiNote, effect);
}

/*! @brief Stop the sound of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_StopSound(FT8XX *pComp);

//-----------------------------------------------------------------------------


/*! @brief Play an audio in RAM_G of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] offsetRAMG Is the offset in RAM_G of the audio to play. Shall be 8-bytes aligned
 * @param[in] size Set the size of the audio in bytes to play. Shall be 8-bytes aligned
 * @param[in] sampleRateHz Set the sample rate of the audio in RAM_G in Hertz (Hz)
 * @param[in] format Set the format of the audio in the RAM_G
 * @param[in] loop If 'true', the audio will be looped
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_PlayAudio(FT8XX *pComp, const uint32_t offsetRAMG, const uint32_t size, const uint16_t sampleRateHz, const eFT8XX_AudioFormat format, const bool loop);

/*! @brief Is the FT8XX playing audio?
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *isPlaying Is where the result will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_IsAudioPlaying(FT8XX *pComp, bool* const isPlaying);

/*! @brief Get audio read pointer in RAM_G of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *readPointer Is where the read pointer position will be stored
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_GetAudioReadPointer(FT8XX *pComp, uint32_t* const readPointer);

/*! @brief Stop the audio playback of the FT8XX audio
 *
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_AUDIO_StopAudio(FT8XX *pComp);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// FT8XX touch panel API
//********************************************************************************************************************

#ifdef FT8XX_USE_ALL_TOUCH // If use all touch controllers, force all touch declaration

#  if !defined(FT8XX_USE_GOODIX_TOUCH)
#    define FT8XX_USE_GOODIX_TOUCH
#  endif // #if !defined(FT8XX_USE_GOODIX_TOUCH)
#  if !defined(FT8XX_USE_FOCALTECH_TOUCH)
#    define FT8XX_USE_FOCALTECH_TOUCH
#  endif // #if !defined(FT8XX_USE_FOCALTECH_TOUCH)
#  if !defined(FT8XX_USE_EXTERNAL_TOUCH) // Called Touch Host mode in the AN336
#    define FT8XX_USE_EXTERNAL_TOUCH
#  endif // #if !defined(FT8XX_USE_EXTERNAL_TOUCH)

#endif // #ifdef FT8XX_USE_ALL_TOUCH

//! Touch controller vendors enumerator
typedef enum
{
  FT8XX_TOUCH_DEFAULT         , //!< Default Touch Controller
#ifdef FT8XX_USE_GOODIX_TOUCH
  FT8XX_TOUCH_GOODIX          , //!< Goodix Touch Controller
#endif
#ifdef FT8XX_USE_FOCALTECH_TOUCH
  FT8XX_TOUCH_FOCALTECH_FT6XX6, //!< Focaltech FT6xx6 Series Touch Controller
#endif
#ifdef FT8XX_USE_EXTERNAL_TOUCH
  FT8XX_TOUCH_EXTERNAL_TOUCH  , //!< External Touch Controller (Called Touch Host mode)
#endif
} eFT8XX_TouchController;

//-----------------------------------------------------------------------------

#ifdef FT8XX_USE_EXTERNAL_TOUCH
#  define RegFT8XX_REG_ETOUCH_TOUCH_X   ( FT8XX_REG_BITS(16) 0x30210Cul ) //!< [Host Touch Screen engine] Touch X coordinate
#  define RegFT8XX_REG_ETOUCH_TOUCH_Y   ( FT8XX_REG_BITS(16) 0x302118ul ) //!< [Host Touch Screen engine] Touch Y coordinate
#  define RegFT8XX_REG_ETOUCH_TOUCH_ID  ( FT8XX_REG_BITS( 4) 0x302114ul ) //!< [Host Touch Screen engine] Touch ID / phase
#  define RegFT8XX_REG_ETOUCH_ACK       ( FT8XX_REG_BITS( 4) 0x302170ul ) //!< [Host Touch Screen engine] Touch acknowledgement
#endif // #ifdef FT8XX_USE_EXTERNAL_TOUCH

//-----------------------------------------------------------------------------

//! REG_(C)TOUCH_MODE Register (Address: 0x302104)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_MODE_Register
{
  uint32_t TOUCH_MODE;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t MODE:  2; //!< 0- 1 - The host can set these two bits to control the touch screen sampling mode of the FT800 touch engine
    uint32_t     : 30; //!< 2-31
  } Bits;
} FT8XX_TOUCH_MODE_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_MODE_Register, 4);

//! Touch modes enumerator
typedef enum
{
  FT8XX_RES_TOUCH_MODE_OFF    = 0b00, //!< Acquisition stopped, only touch detection interrupt is still valid
  FT8XX_RES_TOUCH_ONE_SHOT    = 0b01, //!< Perform acquisition once every time the MPU writes '1' to REG_TOUCH_MODE
  FT8XX_RES_TOUCH_FRAME_SYNC  = 0b10, //!< Perform acquisition for every frame sync (~60 data acquisition/second)
  FT8XX_RES_TOUCH_CONTINUOUS  = 0b11, //!< Perform acquisition continuously at approximately 1000 data acquisition/second
  FT8XX_CAPA_TOUCH_MODE_OFF   = 0b00, //!< Acquisition stopped, only touch detection interrupt is still valid
  FT8XX_CAPA_TOUCH_CONTINUOUS = 0b11, //!< Perform acquisition continuously at the reporting rate of the connected CTPM
} eFT8XX_TouchModes;

#define FT8XX_TOUCH_MODE_Pos         0
#define FT8XX_TOUCH_MODE_Mask        (0x3u << FT8XX_TOUCH_MODE_Pos)
#define FT8XX_TOUCH_MODE_SET(value)  (((uint32_t)(value) << FT8XX_TOUCH_MODE_Pos) & FT8XX_TOUCH_MODE_Mask)                    //!< Set the touch mode
#define FT8XX_TOUCH_MODE_GET(value)  (eFT8XX_TouchModes)(((uint32_t)(value) & FT8XX_TOUCH_MODE_Mask) >> FT8XX_TOUCH_MODE_Pos) //!< Get the touch mode

//-----------------------------------------------------------------------------

//! REG_TOUCH_ADC_MODE Register (Address: 0x302108)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_ADC_MODE_Register
{
  uint32_t ADC_MODE;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t ADCmode:  1; //!< 0    - ADC sampling mode (not named ADC: it is a macro of the Atmel SAM headers)
    uint32_t        : 31; //!< 1-31
  } Bits;
} FT8XX_TOUCH_ADC_MODE_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_ADC_MODE_Register, 4);

//! ADC sampling mode enumerator
typedef enum
{
  FT8XX_ADC_SINGLE_ENDED_MODE = 0b0, //!< Single Ended mode. It causes lower power consumption but with less accuracy
  FT8XX_ADC_DIFFERENTIAL_MODE = 0b1, //!< Differential Mode. It causes higher power consumption but with more accuracy
} eFT8XX_ADCsampleMode;

#define FT8XX_TOUCH_ADC_MODE_Pos         0
#define FT8XX_TOUCH_ADC_MODE_Mask        (0x1u << FT8XX_TOUCH_ADC_MODE_Pos)
#define FT8XX_TOUCH_ADC_MODE_SET(value)  (((uint32_t)(value) << FT8XX_TOUCH_ADC_MODE_Pos) & FT8XX_TOUCH_ADC_MODE_Mask)                       //!< Set the ADC sampling mode
#define FT8XX_TOUCH_ADC_MODE_GET(value)  (eFT8XX_ADCsampleMode)(((uint32_t)(value) & FT8XX_TOUCH_ADC_MODE_Mask) >> FT8XX_TOUCH_ADC_MODE_Pos) //!< Get the ADC sampling mode

//-----------------------------------------------------------------------------

//! REG_TOUCH_CHARGE Register (Address: 0x30210C)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_CHARGE_Register
{
  uint32_t CHARGE;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t CRG: 16; //!<  0-15 - Touch screen charge time, in the unit of 6 system clocks. The default value after reset is 6000, i.e. the charge time will be 6000*6 clock cycles
    uint32_t    : 16; //!< 16-31
  } Bits;
} FT8XX_TOUCH_CHARGE_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_CHARGE_Register, 4);

#define FT8XX_TOUCH_CHARGE_Pos            0
#define FT8XX_TOUCH_CHARGE_Mask           (0xFFFFu << FT8XX_TOUCH_CHARGE_Pos)
#define FT8XX_TOUCH_CHARGE_SET(value)     (((uint32_t)(value) << FT8XX_TOUCH_CHARGE_Pos) & FT8XX_TOUCH_CHARGE_Mask) //!< Set touch screen charge time
#define FT8XX_TOUCH_CHARGE_GET(value)     (((uint32_t)(value) & FT8XX_TOUCH_CHARGE_Mask) >> FT8XX_TOUCH_CHARGE_Pos) //!< Get touch screen charge time
#define FT8XX_TOUCH_CHARGE_TYPICAL_VALUE  ( 6000 ) //!< Touch screen charge time typical value is 6000

//-----------------------------------------------------------------------------

//! REG_TOUCH_SETTLE Register (Address: 0x302110)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_SETTLE_Register
{
  uint32_t SETTLE;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t STL:  4; //!< 0- 3 - Touch screen settle time, in the unit of 6 clocks. The default value is 3, meaning the settle time is 18 (3*6) system clock cycles
    uint32_t    : 28; //!< 4-31
  } Bits;
} FT8XX_TOUCH_SETTLE_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_SETTLE_Register, 4);

#define FT8XX_TOUCH_SETTLE_Pos            0
#define FT8XX_TOUCH_SETTLE_Mask           (0xFu << FT8XX_TOUCH_SETTLE_Pos)
#define FT8XX_TOUCH_SETTLE_SET(value)     (((uint32_t)(value) << FT8XX_TOUCH_SETTLE_Pos) & FT8XX_TOUCH_SETTLE_Mask) //!< Set touch screen settle time
#define FT8XX_TOUCH_SETTLE_GET(value)     (((uint32_t)(value) & FT8XX_TOUCH_SETTLE_Mask) >> FT8XX_TOUCH_SETTLE_Pos) //!< Get touch screen settle time
#define FT8XX_TOUCH_SETTLE_TYPICAL_VALUE  ( 3 ) //!< Touch screen settle time typical value is 3

//-----------------------------------------------------------------------------

//! REG_TOUCH_OVERSAMPLE Register (Address: 0x302114)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_OVERSAMPLE_Register
{
  uint32_t OVERSAMPLE;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t OVS:  4; //!< 0- 3 - Touch screen oversample factor. The higher value of this register causes more accuracy with more power consumption, but may not be necessary. The valid range is from 1 to 15
    uint32_t    : 28; //!< 4-31
  } Bits;
} FT8XX_TOUCH_OVERSAMPLE_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_OVERSAMPLE_Register, 4);

#define FT8XX_TOUCH_OVERSAMPLE_Pos         0
#define FT8XX_TOUCH_OVERSAMPLE_Mask        (0xFu << FT8XX_TOUCH_OVERSAMPLE_Pos)
#define FT8XX_TOUCH_OVERSAMPLE_SET(value)  (((uint32_t)(value) << FT8XX_TOUCH_OVERSAMPLE_Pos) & FT8XX_TOUCH_OVERSAMPLE_Mask) //!< Set touch screen oversample factor
#define FT8XX_TOUCH_OVERSAMPLE_GET(value)  (((uint32_t)(value) & FT8XX_TOUCH_OVERSAMPLE_Mask) >> FT8XX_TOUCH_OVERSAMPLE_Pos) //!< Get touch screen oversample factor

//-----------------------------------------------------------------------------

//! REG_TOUCH_RZTHRESH Register (Address: 0x302118)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_RZTHRESH_Register
{
  uint32_t RZTHRESH;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t THR: 16; //!<  0-15 - Touch screen resistance threshold. The host can adjust the touch screen touching sensitivity by setting this register. The default value after reset is 0xFFFF and it means the lightest touch will be accepted by the RTE. The host can set this register by doing experiments. The typical value is 1200
    uint32_t    : 16; //!< 16-31
  } Bits;
} FT8XX_TOUCH_RZTHRESH_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_RZTHRESH_Register, 4);

#define FT8XX_TOUCH_RZTHRESH_Pos            0
#define FT8XX_TOUCH_RZTHRESH_Mask           (0xFFFFu << FT8XX_TOUCH_RZTHRESH_Pos)
#define FT8XX_TOUCH_RZTHRESH_SET(value)     (((uint32_t)(value) << FT8XX_TOUCH_RZTHRESH_Pos) & FT8XX_TOUCH_RZTHRESH_Mask) //!< Set touch screen resistance threshold
#define FT8XX_TOUCH_RZTHRESH_GET(value)     (((uint32_t)(value) & FT8XX_TOUCH_RZTHRESH_Mask) >> FT8XX_TOUCH_RZTHRESH_Pos) //!< Get touch screen resistance threshold
#define FT8XX_TOUCH_RZTHRESH_TYPICAL_VALUE  ( 1200 ) //!< Touch screen resistance threshold typical value is 1200

//-----------------------------------------------------------------------------

//! REG_TRACKER_X Register (Address: 0x309000 to 0x309010)
PACKITEM
typedef union __PACKED__ FT8XX_TRACKER_Register
{
  uint32_t TRACKER;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t TAG  : 16; //!<  0-15 - These bits are set to indicate the tag value of a graphics object which is being touched
    uint32_t TRACK: 16; //!< 16-31 - These bits are set to indicate the tracking value for the tracked graphics objects. The coprocessor calculates the tracking value that the touching point takes within the predefined range
  } Bits;
} FT8XX_TRACKER_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TRACKER_Register, 4);

#define FT8XX_TRACKER_TAG_Pos           0
#define FT8XX_TRACKER_TAG_Mask          (0xFFFFu << FT8XX_TRACKER_TAG_Pos)
#define FT8XX_TRACKER_TAG_GET(value)    (((uint32_t)(value) & FT8XX_TRACKER_TAG_Mask) >> FT8XX_TRACKER_TAG_Pos) //!< Get the tracker tag
#define FT8XX_TRACKER_VALUE_Pos         16
#define FT8XX_TRACKER_VALUE_Mask        (0xFFFFu << FT8XX_TRACKER_VALUE_Pos)
#define FT8XX_TRACKER_VALUE_GET(value)  (((uint32_t)(value) & FT8XX_TRACKER_VALUE_Mask) >> FT8XX_TRACKER_VALUE_Pos) //!< Get the tracking value

//-----------------------------------------------------------------------------

/*! @brief Touch coordinate
 * REG_CTOUCH_TOUCHx_XY Register (Address: 0x302124, 0x30211C, 0x30218C, 0x302190, and 0x30216C(X)+0x302120(Y))
 * REG_TOUCH_TAGx_XY Register (Address: 0x302128, 0x302130, 0x302138, 0x302140, and 0x302148)
 */
PACKITEM
typedef union __PACKED__ FT8XX_TOUCHx_XY_Register
{
  uint32_t TOUCHx_XY;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t Y: 16; //!<  0-15 - The value of these bits are the Y coordinates of the Xth-touch point
    uint32_t X: 16; //!< 16-31 - The value of these bits are the X coordinates of the Xth-touch point
  } Bits;
} FT8XX_TOUCHx_XY_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCHx_XY_Register, 4);

#define FT8XX_TOUCHx_XY_Y_Pos         0
#define FT8XX_TOUCHx_XY_Y_Mask        (0xFFFFu << FT8XX_TOUCHx_XY_Y_Pos)
#define FT8XX_TOUCHx_XY_Y_GET(value)  (((uint32_t)(value) & FT8XX_TOUCHx_XY_Y_Mask) >> FT8XX_TOUCHx_XY_Y_Pos) //!< Get the Y coordinates of the x-touch point
#define FT8XX_TOUCHx_XY_X_Pos         16
#define FT8XX_TOUCHx_XY_X_Mask        (0xFFFFu << FT8XX_TOUCHx_XY_X_Pos)
#define FT8XX_TOUCHx_XY_X_GET(value)  (((uint32_t)(value) & FT8XX_TOUCHx_XY_X_Mask) >> FT8XX_TOUCHx_XY_X_Pos) //!< Get the X coordinates of the x-touch point

#define FT8XX_TOUCH4_XY_X_Pos         0
#define FT8XX_TOUCH4_XY_X_Mask        (0xFFFFu << FT8XX_TOUCH4_XY_X_Pos)
#define FT8XX_TOUCH4_XY_X_GET(value)  (((uint32_t)(value) & FT8XX_TOUCH4_XY_X_Mask) >> FT8XX_TOUCH4_XY_X_Pos) //!< Get the Y coordinates of the 5th-touch point (register specific)

#define FT8XX_NO_TOUCH  ( -32768 ) //!< No touch value for touch point

//-----------------------------------------------------------------------------

//! REG_TOUCH_TAG Register (Address: 0x30212C, 0x302134, 0x30213C, 0x302144, and 0x30214C)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_TAG_Register
{
  uint32_t TOUCH_TAG;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t TAG:  8; //!< 0- 7 - These bits are set as the tag value of the specific graphics object on the screen which is being touched. These bits are updated once when all the lines of the current frame are scanned out to the screen.It works in both extended mode and compatibility mode
    uint32_t    : 24; //!< 8-31
  } Bits;
} FT8XX_TOUCH_TAG_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_TAG_Register, 4);

#define FT8XX_TOUCH_TAG_Pos         0
#define FT8XX_TOUCH_TAG_Mask        (0xFFu << FT8XX_TOUCH_TAG_Pos)
#define FT8XX_TOUCH_TAG_GET(value)  (((uint32_t)(value) & FT8XX_TOUCH_TAG_Mask) >> FT8XX_TOUCH_TAG_Pos) //!< Get the tag

//-----------------------------------------------------------------------------

typedef int32_t s32fp15_16; //!< Typedef of Fixed-Point 15.16 in a signed 32-bit

//! REG_TOUCH_TRANSFORM_x Registers (Address: 0x302150, 0x302154, 0x302158, 0x30215C, 0x302160, and 0x302164)
PACKITEM
typedef union __PACKED__ FT8XX_TouchTransform
{
  uint32_t TRANSFORM[6];
  uint8_t Bytes[sizeof(uint32_t) * 6];
  struct
  {
    s32fp15_16 TRANSFORM_A; //!< Transform coefficient A of matrix
    s32fp15_16 TRANSFORM_B; //!< Transform coefficient B of matrix
    s32fp15_16 TRANSFORM_C; //!< Transform coefficient C of matrix
    s32fp15_16 TRANSFORM_D; //!< Transform coefficient D of matrix
    s32fp15_16 TRANSFORM_E; //!< Transform coefficient E of matrix
    s32fp15_16 TRANSFORM_F; //!< Transform coefficient F of matrix
  } Regs;
} FT8XX_TouchTransform;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TouchTransform, 24);

#define FT8XX_TOUCH_TRANSFORM_MATRIX_COUNT  (sizeof(FT8XX_TouchTransform) / sizeof(uint32_t)) //!< Count of matrix transform elements registers

//-----------------------------------------------------------------------------

//! REG_TOUCH_CONFIG Register (Address: 0x302168)
PACKITEM
typedef union __PACKED__ FT8XX_TOUCH_CONFIG_Register
{
  uint32_t CONFIG;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t SAMPLER   :  2; //!<  0- 1 - Sampler clocks
    uint32_t SUPP300ms :  1; //!<  2    - Suppress 300ms startup
    uint32_t VENDOR    :  1; //!<  3    - Determines the vendor of capacitive touch screen: '0' = FocalTech ; '1' = Azoteq
    uint32_t I2CADDR   :  7; //!<  4-10 - I2C address of touch screen module
    uint32_t LOWPOWEREN:  1; //!< 11    - Enable low-power mode
    uint32_t SHRTCIRC  :  1; //!< 12    - Ignore short-circuit
    uint32_t           :  2; //!< 13-14
    uint32_t WORKMODE  :  1; //!< 15    - Working mode of touch engine: '0' = capacitive ; '1' = resistive
    uint32_t           : 16; //!< 16-31
  } Bits;
} FT8XX_TOUCH_CONFIG_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_TOUCH_CONFIG_Register, 4);

#define FT8XX_TOUCH_CONFIG_SAMPLER_Pos            0
#define FT8XX_TOUCH_CONFIG_SAMPLER_Mask           (0x3u << FT8XX_TOUCH_CONFIG_SAMPLER_Pos)
#define FT8XX_TOUCH_CONFIG_SAMPLER_SET(value)     (((uint32_t)(value) << FT8XX_TOUCH_CONFIG_SAMPLER_Pos) & FT8XX_TOUCH_CONFIG_SAMPLER_Mask) //!< Set the Sampler clocks
#define FT8XX_TOUCH_CONFIG_SAMPLER_GET(value)     (((uint32_t)(value) & FT8XX_TOUCH_CONFIG_SAMPLER_Mask) >> FT8XX_TOUCH_CONFIG_SAMPLER_Pos) //!< Get the Sampler clocks
#define FT8XX_TOUCH_CONFIG_SAMPLER_DEFAULT_VALUE  ( 0x1u )      //!< Default value of the Sampler clocks
#define FT8XX_TOUCH_CONFIG_SUPP300ms              ( 0x1u << 2 ) //!< Suppress 300ms startup
#define FT8XX_TOUCH_CONFIG_VENDOR_AZOTEQ          ( 0x1u << 3 ) //!< Vendor of capacitive touch screen is Azoteq
#define FT8XX_TOUCH_CONFIG_VENDOR_FOCALTECH       ( 0x0u << 3 ) //!< Vendor of capacitive touch screen is FocalTech
#define FT8XX_TOUCH_CONFIG_I2CADDR_Pos            4
#define FT8XX_TOUCH_CONFIG_I2CADDR_Mask           (0x7Fu << FT8XX_TOUCH_CONFIG_I2CADDR_Pos)
#define FT8XX_TOUCH_CONFIG_I2CADDR_SET(value)     (((uint32_t)(value) << FT8XX_TOUCH_CONFIG_I2CADDR_Pos) & FT8XX_TOUCH_CONFIG_I2CADDR_Mask) //!< Set the I2C address of touch screen module
#define FT8XX_TOUCH_CONFIG_I2CADDR_GET(value)     (((uint32_t)(value) & FT8XX_TOUCH_CONFIG_I2CADDR_Mask) >> FT8XX_TOUCH_CONFIG_I2CADDR_Pos) //!< Get the I2C address of touch screen module
#define FT8XX_TOUCH_CONFIG_I2CADDR_DEFAULT_VALUE  ( 0x38u )      //!< Default value of the I2C address of touch screen module
#define FT8XX_TOUCH_CONFIG_LOWPOWEREN             ( 0x1u << 11 ) //!< Enable low-power mode
#define FT8XX_TOUCH_CONFIG_SHRTCIRC               ( 0x1u << 12 ) //!< Ignore short-circuit
#define FT8XX_TOUCH_CONFIG_RESISTIVE              ( 0x1u << 15 ) //!< Touch engine is resistive
#define FT8XX_TOUCH_CONFIG_CAPACITIVE             ( 0x0u << 15 ) //!< Touch engine is capacitive

//-----------------------------------------------------------------------------

#ifdef FT8XX_USE_EXTERNAL_TOUCH // Called Touch Host mode in the AN336

//! REG_EHOST_TOUCH_X Register (Address FT80X: 0x1024F8 ; Address FT8XX: 0x30210C)
PACKITEM
typedef union __PACKED__ FT8XX_EHOST_TOUCH_X_Register
{
  uint32_t Value;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t X: 16; //!<  0-15 - Touch X Coordinate
    uint32_t  : 16; //!< 16-31
  } Bits;
} FT8XX_EHOST_TOUCH_X_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_EHOST_TOUCH_X_Register, 4);

#define FT8XX_EHOST_TOUCH_X_Pos         0
#define FT8XX_EHOST_TOUCH_X_Mask        (0xFFFFu << FT8XX_EHOST_TOUCH_X_Pos)
#define FT8XX_EHOST_TOUCH_X_SET(value)  (((uint32_t)(value) << FT8XX_EHOST_TOUCH_X_Pos) & FT8XX_EHOST_TOUCH_X_Mask) //!< Set Touch X Coordinate

//! REG_EHOST_TOUCH_Y Register (Address FT80X: 0x102504 ; Address FT8XX: 0x302118)
PACKITEM
typedef union __PACKED__ FT8XX_EHOST_TOUCH_Y_Register
{
  uint32_t Value;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t Y: 16; //!<  0-15 - Touch Y Coordinate
    uint32_t  : 16; //!< 16-31
  } Bits;
} FT8XX_EHOST_TOUCH_Y_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_EHOST_TOUCH_Y_Register, 4);

#define FT8XX_EHOST_TOUCH_Y_Pos         0
#define FT8XX_EHOST_TOUCH_Y_Mask        (0xFFFFu << FT8XX_EHOST_TOUCH_Y_Pos)
#define FT8XX_EHOST_TOUCH_Y_SET(value)  (((uint32_t)(value) << FT8XX_EHOST_TOUCH_Y_Pos) & FT8XX_EHOST_TOUCH_Y_Mask) //!< Set Touch Y Coordinate

//! REG_EHOST_TOUCH_ID Register (Address FT80X: 0x102500 ; Address FT8XX: 0x302114)
PACKITEM
typedef union __PACKED__ FT8XX_EHOST_TOUCH_ID_Register
{
  uint32_t ID;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t NUM:  3; //!< 0- 2 - Touch ID (0..4). This field should be zero in touch compatibility mode
    uint32_t PH :  1; //!< 3    - Touch phase indicator, so that the host can confirm that the touch engine has processed each touch update
    uint32_t    : 28; //!< 4-31
  } Bits;
} FT8XX_EHOST_TOUCH_ID_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_EHOST_TOUCH_ID_Register, 4);

#define FT8XX_EHOST_TOUCH_ID_NUM_Pos         0
#define FT8XX_EHOST_TOUCH_ID_NUM_Mask        (0x7u << FT8XX_EHOST_TOUCH_ID_NUM_Pos)
#define FT8XX_EHOST_TOUCH_ID_NUM_SET(value)  (((uint32_t)(value) << FT8XX_EHOST_TOUCH_ID_NUM_Pos) & FT8XX_EHOST_TOUCH_ID_NUM_Mask) //!< Set Touch ID
#define FT8XX_EHOST_TOUCH_ID_PH_Pos          3
#define FT8XX_EHOST_TOUCH_ID_PH_Mask         (0x1u << FT8XX_EHOST_TOUCH_ID_PH_Pos)
#define FT8XX_EHOST_TOUCH_ID_PH_SET(value)   (((uint32_t)(value) << FT8XX_EHOST_TOUCH_ID_PH_Pos) & FT8XX_EHOST_TOUCH_ID_PH_Mask) //!< Set Touch phase

//! REG_EHOST_TOUCH_ACK Register (Address FT80X: 0x102538 ; Address FT8XX: 0x302170)
PACKITEM
typedef union __PACKED__ FT8XX_EHOST_TOUCH_ACK_Register
{
  uint32_t ACK;
  uint8_t Bytes[sizeof(uint32_t)];
  struct
  {
    uint32_t NUM:  3; //!< 0- 2 - Touch ID (0..4). This field is a copy of the #FT8XX_EHOST_TOUCH_ID_Register.Bits.NUM
    uint32_t PH :  1; //!< 3    - Touch phase indicator, so that the host can confirm that the touch engine has processed each touch update
    uint32_t    : 28; //!< 4-31
  } Bits;
} FT8XX_EHOST_TOUCH_ACK_Register;
UNPACKITEM;
CONTROL_ITEM_SIZE(FT8XX_EHOST_TOUCH_ACK_Register, 4);

#define FT8XX_EHOST_TOUCH_ACK_NUM_Pos         0
#define FT8XX_EHOST_TOUCH_ACK_NUM_Mask        (0x7u << FT8XX_EHOST_TOUCH_ACK_NUM_Pos)
#define FT8XX_EHOST_TOUCH_ACK_NUM_GET(value)  (((uint32_t)(value) & FT8XX_EHOST_TOUCH_ACK_NUM_Mask) >> FT8XX_EHOST_TOUCH_ACK_NUM_Pos) //!< Get Touch ID
#define FT8XX_EHOST_TOUCH_ACK_PH_Pos          3
#define FT8XX_EHOST_TOUCH_ACK_PH_Mask         (0x1u << FT8XX_EHOST_TOUCH_ACK_PH_Pos)
#define FT8XX_EHOST_TOUCH_ACK_PH_GET(value)   (((uint32_t)(value) & FT8XX_EHOST_TOUCH_ACK_PH_Mask) >> FT8XX_EHOST_TOUCH_ACK_PH_Pos) //!< Get Touch phase

#endif // #ifdef FT8XX_USE_EXTERNAL_TOUCH

//-----------------------------------------------------------------------------

//! FT8XX touch configuration structure
typedef struct FT8XX_TouchConfig
{
  eFT8XX_TouchController TouchCtrl; //!< Touch controller vendor
  eFT8XX_TouchModes Mode;           //!< Touch screen operation mode
  union
  {
    struct
    {
#ifdef USE_DYNAMIC_INTERFACE
      GPIO_Interface* GOODIX;            //!< This is the GPIO_Interface descriptor pointer that will be used to communicate with the GOODIX pin of the device
#else
      GPIO_Interface GOODIX;             //!< This is the GPIO_Interface descriptor that will be used to communicate with the GOODIX pin of the device
#endif
      bool UseMultiTouch;                //!< Set to 'true' to use multi-touch
      uint8_t I2Caddress;                //!< I2C address of touch screen module (default: 0x38 or #FT8XX_TOUCH_CONFIG_I2CADDR_DEFAULT_VALUE)
      bool Suppress300ms;                //!< Set to 'true' to suppress 300ms startup
      bool EnableLowPower;               //!< Set to 'true' to enable touch screen low-power mode
      bool Azoteq;                       //!< Set to 'true' if the touch controller is an Azoteq one (REG_TOUCH_CONFIG bit 3 = 1). 'false' (default) selects FocalTech, the reset value of the register, which is also the protocol used by the Goodix controllers
    } Capacitive;
    struct
    {
      eFT8XX_ADCsampleMode ADCmode;      //!< Touch screen ADC sampling mode
      uint16_t ChargeTime;               //!< Touch screen charge time, in the unit of 6 system clocks. The default value after reset is 6000 or #FT8XX_TOUCH_CHARGE_TYPICAL_VALUE, i.e. the charge time will be 6000*6 clock cycles
      uint8_t SettleTime;                //!< Touch screen settle time (0..15), in the unit of 6 clocks. The default value is 3 or #FT8XX_TOUCH_SETTLE_TYPICAL_VALUE, meaning the settle time is 18 (3*6) system clock cycles
      uint16_t ResThreshold;             //!< Touch screen resistance threshold. Typical value is 1200 or #FT8XX_TOUCH_RZTHRESH_TYPICAL_VALUE
      uint8_t Oversample;                //!< Touch screen oversample factor. The higher value of this register causes more accuracy with more power consumption, but may not be necessary. The valid range is from 1 to 15
      bool IgnoreShortCircuit;           //!< Touch screen ignore short-circuit
      uint8_t SamplerClock;              //!< Touch screen sampler clocks (default: 1 or #FT8XX_TOUCH_CONFIG_SAMPLER_DEFAULT_VALUE)
    } Resistive;
  };
  const FT8XX_TouchTransform* Transform; //!< Resistive screens only: the touch matrix of THIS screen (the one given by FT8XX_TOUCH_Calibrate(), kept by the application), written in the device by FT8XX_TOUCH_Configuration(). NULL (default) keeps the matrix of the device, the calibration must then be done again. The pointed matrix is read during the configuration only. Each device has its own configuration, so each screen has its own matrix
} FT8XX_TouchConfig;

//-----------------------------------------------------------------------------

/*! @brief Configure the touch screen on the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *pConf Is the touch screen configuration to set
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TOUCH_Configuration(FT8XX *pComp, const FT8XX_TouchConfig* const pConf);

/*! @brief Set a touch tracker on the FT8XX screen
 * The FT8XX can assist the MCU in tracking touches on graphical objects. For example touches on dial objects can be reported as angles, saving computation load of the MCU.
 * To do this, the MCU draws the object using a chosen tag value, and registers a track area for that tag.
 * @note A width and height of (1,1) means that the tracker is rotary, and reports an angle value in REG_TRACKER. A width and height of (0,0) disables the track functionality of the co-processor engine. Other values mean that the tracker is linear, and reports values along its length from 0 to 65535 in REG_TRACKER
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] x Is the X coordinate of the point
 * @param[in] y Is the Y coordinate of the point
 * @param[in] width Is the width of the rectangle
 * @param[in] height Is the height of the rectangle
 * @param[in] tag Is the tag value of this tracker to set
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TOUCH_SetTracker(FT8XX *pComp, const int16_t x, const int16_t y, const uint16_t width, const uint16_t height, const uint8_t tag);
#define FT8XX_TOUCH_SET_TRACKER(x,y,width,height,tag)  FT8XX_CMD(FT8XX_CMD_TRACK),               \
                                                       FT8XX_2PARAM_TO_UINT32((x),(y)),          \
                                                       FT8XX_2PARAM_TO_UINT32((width),(height)), \
                                                       FT8XX_4PARAM_TO_UINT32(tag, 0, 0, 0) //!< Commands to set a tracker at X,Y coordinate with Width,Height size and the Tag value


/*! @brief Get a touch tracker on the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] index Is the tracker's index to use
 * @param[out] *tag Is where the tag value of a graphics object which is being touched will be stored. Will be 0 if no tracker touched (Can be set to NULL if not used)
 * @param[out] *value Is where the tracking value for the tracked graphics objects will be stored (Can be set to NULL if not used)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TOUCH_GetTracker(FT8XX *pComp, const uint8_t index, uint8_t* const tag, uint16_t* const value);

/*! @brief Get a touch point on the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] index Is the tracker's index to use
 * @param[out] *xPoint Is where the X coordinates of the touch point will be stored. No-Touch value is -32768 or #FT8XX_NO_TOUCH (Can be set to NULL if not used)
 * @param[out] *yPoint Is where the Y coordinates of the touch point will be stored. No-Touch value is -32768 or #FT8XX_NO_TOUCH (Can be set to NULL if not used)
 * @param[out] *tag Is where the tag value of a graphics object which is being touched will be stored. Will be 0 if no tracker touched (Can be set to NULL if not used)
 * @param[out] *xTag Is where the X coordinates of the touch screen which were used by the touch engine to look up the tag result will be stored (Can be set to NULL if not used)
 * @param[out] *yTag Is where the Y coordinates of the touch screen which were used by the touch engine to look up the tag result will be stored (Can be set to NULL if not used)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TOUCH_GetPoint(FT8XX *pComp, const uint8_t index, int16_t* const xPoint, int16_t* const yPoint, uint8_t* const tag, uint16_t* const xTag, uint16_t* const yTag);

//-----------------------------------------------------------------------------


/*! @brief Set a touch transform matrix on the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] matrix Is the matrix transform to set
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TOUCH_SetMatrixTransform(FT8XX *pComp, const FT8XX_TouchTransform* const matrix);

/*! @brief Get a touch transform matrix on the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[out] *matrix Is the matrix transform to get
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_TOUCH_GetMatrixTransform(FT8XX *pComp, FT8XX_TouchTransform* const matrix);

/*! @brief Perform a manual calibration of the resistive touch screen on the FT8XX screen
 * @details Displays three dots (at 15 %, 85 % and 50 % of the width and 15 %, 50 % and 85 % of the height of the display, see #FT8XX_CALIB_MARGIN_PERCENT) with the text "Please tap on the dot",
 * waits for a touch on each of them (each touch must be released before the next dot, timeout of #FT8XX_TOUCH_CALIBRATION_TIMEOUT_MS per dot) and computes the transform matrix from the three touches
 * @warning Only for the resistive touch screens (FT800, FT810 and FT812): the raw values are 10-bit ADC values. The matrix is returned, not written in the device: use #FT8XX_TOUCH_SetMatrixTransform() to apply it
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] *pDispConf Is the display configuration used to place the dots
 * @param[out] *matrix Is where the transform matrix will be stored
 * @return Returns an #eERRORRESULT value enum: #ERR__NOT_SUPPORTED on a capacitive device, #ERR__DEVICE_TIMEOUT if a dot is not touched in time, #ERR__CALIBRATION_ERROR if the three touches are aligned or too close
 */
eERRORRESULT FT8XX_TOUCH_Calibrate(FT8XX *pComp, const FT8XX_DisplayConfig* const pDispConf, FT8XX_TouchTransform* const matrix);

//-----------------------------------------------------------------------------


#ifdef FT8XX_USE_EXTERNAL_TOUCH // Called Touch Host mode in the AN336

/*! @brief Set an external touch to the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] xPoint Is the X-coordinate to set
 * @param[in] yPoint Is the Y-coordinate to set
 * @param[in] touchID Is the touch ID to set (0..4)
 * @param[in] phase Is the touch phase to set (0 or 1)
 * @param[in] wait Set to 'true' to wait the end of acquisition by the FT80X or FT8XX
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ETOUCH_SetPoint(FT8XX *pComp, uint16_t xPoint, uint16_t yPoint, uint8_t touchID, uint8_t phase, bool wait);

/*! @brief Get external touch acknowledgement by the FT8XX screen
 * @param[in] *pComp Is the pointed structure of the device to be used
 * @param[in] touchID Is the touch ID to set (0..4)
 * @param[in] phase Is the touch phase to set (0 or 1)
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT FT8XX_ETOUCH_GetACK(FT8XX *pComp, uint8_t* const touchID, uint8_t* const phase);

#endif // #ifdef FT8XX_USE_EXTERNAL_TOUCH

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// FT8XX initialization (at the end of the file: the configuration uses the display and touch types)
//********************************************************************************************************************

//! FT8XX configuration structure
//! Device family enumerator
typedef enum
{
  FT8XX_FAMILY_FT81X = 0, //!< FT810, FT811, FT812 or FT813 (default). Refused with #FT8XX_ONLY_FT80X
#ifdef FT8XX_USE_FT80X
  FT8XX_FAMILY_FT80X = 1, //!< FT800 or FT801: needs the driver to be compiled with #FT8XX_USE_FT80X
#endif
} eFT8XX_Family;

typedef struct FT8XX_Config
{
  //--- Family ---
  eFT8XX_Family Family;                         //!< Device family of the chip, needed before the chip can be read (the register addresses are not the same). Checked against the chip ID

  //--- Clocks ---
  eFT8XX_OscSource OscSource;                   //!< Oscillator source of the FT8XX
  eFT8XX_FclkFreq FclkClockFrequency;           //!< Selects the FCLK clock frequency in Hz of the FT8XX

  //--- SPI interface configuration (not used with the I2C interface of the FT800 and FT801) ---
  eFT8XX_SPIbitWidth SPIbitWidth;               //!< SPI bit width per clock
  eFT8XX_DummyByteRead DummyByteReadCount;      //!< Dummy byte on read count

  //--- Pins configuration ---
  setFT8XX_PinDriveStrength PinDriveStrength;   //!< Set of pin drive strength (can be OR'ed). For default value, use #FT8XX_SET_PINS_DEFAULT_STRENGTH or 0
  setFT8XX_PinPowerDownState PinPowerDownState; //!< Set of pin power down state (can be OR'ed). For default value, use #FT8XX_SET_PINS_DEFAULT_STATE or 0

  //--- Power down ROMs ---
  setFT8XX_ROMpower ROMsPowerState;             //!< Set of ROMs power down state (can be OR'ed)

  //--- Interrupts ---
  setFT8XX_InterruptEvents SysInterruptFlags;   //!< Set of interrupt flags to enable. Configuration can be OR'ed
  eFT8XX_InterruptPinType InterruptPinType;     //!< Output type of the INT_N pin (the FT80X have only the open drain one)

  //--- GPIOs configuration ---
  uint8_t StartupPinsDirection;                 //!< Startup GPIOs direction
  uint8_t StartupPinsLevel;                     //!< Startup GPIOs output level

  //--- RAM_G FIFO ---
  uint32_t RAM_G_FIFOsize;                      //!< This is the FIFO size to configure for the RAM_G (will be 4-bytes aligned). This FIFO will be configured at the last bytes of the RAM_G. Max size is 1048576 bytes (0x100000)

  //--- Screen configuration ---
  FT8XX_DisplayConfig DisplayConfig;            //!< Display configuration

  //--- Touch configuration ---
  FT8XX_TouchConfig TouchConfig;                //!< Touch screen configuration

  //--- Backlight ---
  uint16_t BacklightPWMfreqHz;                  //!< Define the backlight PWM output frequency in HZ. The default is 250 Hz after reset. The valid frequency is from 250Hz to 10000Hz
  uint8_t BacklightPWMdutyCycle;                //!< Define the backlight PWM output duty cycle. The valid range is from 0 to 128. 0 means backlight completely off, 128 means backlight in max brightness
} FT8XX_Config;

//********************************************************************************************************************


/*! @brief FT8XX device initialization
 *
 * This function initializes the FT8XX driver and call the initialization of the interface driver (SPI, or I2C for the FT800 and FT801). It checks parameters and perform a RESET
 * Next this function configures the FT8XX Controller
 * @warning This function must be used after component power-on otherwise the reset function call can fail when the component is used with DRIVER_SAFE_RESET
 * @param[in] *pComp Is the pointed structure of the device to be initialized
 * @param[in] *pConf Is the pointed structure of the device configuration
 * @return Returns an #eERRORRESULT value enum
 */
eERRORRESULT Init_FT8XX(FT8XX *pComp, const FT8XX_Config *pConf);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Private macros of the driver: only for FT8XX.c, FT81X.c and FT80X.c, which define FT8XX_DRIVER_SOURCE before they include this file
// The macros that use a local variable 'Error', 'pComp' or 'pPD' need these variables in the function where they are used
//********************************************************************************************************************
#ifdef FT8XX_DRIVER_SOURCE
#define FT8XX_COUNT_OF(array)       (sizeof(array) / sizeof(array[0]))                         //!< Get the number of elements in a C array (compile-time only, do not use on pointers)
#define FT8XX_PIN_LOW(pin)          Error = p##pin->fnGPIO_SetState(p##pin, GPIO_STATE_RESET)  //!< Set the GPIO pin to low level. Requires a local 'Error' variable of type eERRORRESULT and a 'p##pin' pointer to a GPIO_Interface
#define FT8XX_PIN_HIGH(pin)         Error = p##pin->fnGPIO_SetState(p##pin, GPIO_STATE_SET)    //!< Set the GPIO pin to high level. Requires a local 'Error' variable and a 'p##pin' pointer
#define FT8XX_PIN_OUTPUT(pin)       Error = p##pin->fnGPIO_SetState(p##pin, GPIO_STATE_OUTPUT) //!< Set the GPIO pin as output. Requires a local 'Error' variable and a 'p##pin' pointer
#define FT8XX_PIN_INPUT(pin)        Error = p##pin->fnGPIO_SetState(p##pin, GPIO_STATE_INPUT)  //!< Set the GPIO pin as input. Requires a local 'Error' variable and a 'p##pin' pointer
/*! @brief Compute elapsed time between two timestamps with uint32_t wrap-around handling
 * @warning Works correctly only if the actual time difference is strictly less than UINT32_MAX/2 and fnGetCurrentms() is called frequently enough
 */
#define FT8XX_TIME_DIFF(begin,end)           ( ((end) >= (begin)) ? ((end) - (begin)) : (UINT32_MAX - ((begin) - (end) - 1)) )
#define _FT8XX_RETURN_IF_ERROR_WITH_CONTEXT  if (Error != ERR_NONE) return ERR_GENERATE(Error) //!< Check the local 'Error' variable and return immediately with context if it indicates a failure
#define _FT8XX_RETURN_IF_ERROR               if (Error != ERR_NONE) return Error               //!< Check the local 'Error' variable and return immediately if it indicates a failure
//-----------------------------------------------------------------------------
/*! @brief Delay the task using the driver's fnYield() callback
 * @code
 *   void my_yield(void) { vTaskDelay(1); } // FreeRTOS
 *     or
 *   void my_yield(void) { __WFI(); }       // Bare-metal low-power idle
 * @endcode
 */
#define FT8XX_YIELD()  do { if (pComp->fnYield != NULL) pComp->fnYield(); } while (0)
//! Level 2: concatenates the already-expanded tokens
#define FT8XX_DELAY_VAR_NAME2(prefix, line)  prefix##line
//! Level 1: forces the expansion of __LINE__ before concatenation
#define FT8XX_DELAY_VAR_NAME(prefix, line)   FT8XX_DELAY_VAR_NAME2(prefix, line)
/*! @brief Busy-wait delay in milliseconds using the driver's fnGetCurrentms() callback
 * @note Uses a unique variable name per call site via __LINE__ concatenation to avoid shadowing warnings
 * @param[in] ms Delay duration in milliseconds
 */
#define FT8XX_DELAY_ms(ms)  do {                                                                                                                          \
                                 if (pComp->fnDelayus != NULL)                                                                                            \
                                 {                                                                                                                        \
                                   pComp->fnDelayus((uint32_t)(ms) * 1000u);                                                                              \
                                 }                                                                                                                        \
                                 else                                                                                                                     \
                                 {                                                                                                                        \
                                   uint32_t FT8XX_DELAY_VAR_NAME(StartTime_, __LINE__) = pComp->fnGetCurrentms();                                         \
                                   while (FT8XX_TIME_DIFF(FT8XX_DELAY_VAR_NAME(StartTime_, __LINE__), pComp->fnGetCurrentms()) < (ms)) { FT8XX_YIELD(); } \
                                 }                                                                                                                        \
                               } while (0)
#endif // #ifdef FT8XX_DRIVER_SOURCE

//-----------------------------------------------------------------------------
#ifdef __cplusplus
}
#endif
//-----------------------------------------------------------------------------
#endif /* FT8XX_H_INC */