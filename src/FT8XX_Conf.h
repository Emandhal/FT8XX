/* FT8XX_Conf.h - Configuration of the FT8XX driver in this library. The Arduino cores define __has_include(x) as 0, so the driver always includes this file when ARDUINO is defined: keep it.
 * Keep the options you need (they can also be defined in the options of the compiler). The complete list is in the template Conf of the driver sources and in FT8XX.h */
#ifndef FT8XX_CONF_H_INC
#define FT8XX_CONF_H_INC

/*=== Optional parts ===*/
#ifndef FT8XX_USE_WIDGETS
#  define FT8XX_USE_WIDGETS                     /* Functions of the widgets (button, gauge, clock, dial, slider...) and of the matrix commands, used by the examples. Unused functions are removed by the linker */
#endif
//#define FT8XX_CHECK_DL_OVERFLOW               /* FT8XX_CMD_SendCommands() refuses (ERR__OVERFLOW) the command that does not fit in the display list (2048 commands): two more bus reads per call */
//#define FT8XX_USE_INTEGER_PRINTF              /* FT8XX_DrawText() and the widgets with a format use vsniprintf() (newlib): no %f %e %g, smaller only if nothing else uses the complete printf */

/*=== Safety checks ===*/
//#define CHECK_NULL_PARAM                      /* Enable NULL pointer checks on all API entries */

/*=== Touch controllers (they can be combined, the controller is chosen in FT8XX_Config.TouchConfig.TouchCtrl) ===*/
//#define FT8XX_USE_GOODIX_TOUCH                /* Goodix capacitive touch (FT811/FT813) */
//#define FT8XX_USE_FOCALTECH_TOUCH             /* Focaltech FT6xx6 capacitive touch (FT811/FT813) */
//#define FT8XX_USE_EXTERNAL_TOUCH              /* Host-driven touch mode (the MCU feeds the coordinates) */

/*=== Device families ===*/
//#define FT8XX_USE_FT80X                       /* Add the FT800/FT801 support to the FT810-FT813 one */
//#define FT8XX_ONLY_FT80X                      /* FT800/FT801 only: removes the FT810-FT813 code (implies FT8XX_USE_FT80X) */

/*=== Host interfaces (the FT810 to FT813 have the SPI only; the FT800 and FT801 have the SPI and the I2C, chosen at run time with FT8XX.Interface) ===*/
//#define FT8XX_ONLY_SPI                        /* Remove the I2C code */
//#define FT8XX_ONLY_I2C                        /* Remove the SPI code (implies FT8XX_ONLY_FT80X) */

#endif /* FT8XX_CONF_H_INC */
