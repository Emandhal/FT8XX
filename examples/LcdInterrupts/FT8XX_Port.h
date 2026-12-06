/*!*****************************************************************************
 * @file    FT8XX_Port.h
 * @brief   Selects the port of the board: the sketch only includes this file
 * @details The port of a board is a pair of files, FT8XX_Port_<board>.h and FT8XX_Port_<board>.cpp: both give Port_Begin(), Port_Attach() and PORT_NAME.
 ******************************************************************************/
#ifndef FT8XX_PORT_H_INC
#define FT8XX_PORT_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#if defined(ARDUINO_ARCH_SAM)
#  include "FT8XX_Port_Due.h"
#elif defined(ARDUINO_ARCH_MBED) || defined(ARDUINO_GIGA)
#  include "FT8XX_Port_Giga.h"
#else
#  error "Port the SPI / GPIO / time functions of your board like FT8XX_Port_Due.h and add it here"
#endif
//-----------------------------------------------------------------------------

#endif /* FT8XX_PORT_H_INC */
