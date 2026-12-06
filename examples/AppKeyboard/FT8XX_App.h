/*!*****************************************************************************
 * @file    FT8XX_App.h
 * @brief   Helpers of the example: driver structure, start of the chip, frames, widgets, drawing, touch and screen copy
 * @details Include it in the sketch after FT8XX_Port.h. It gives the driver structure (Dev), the start of the chip, the frames (display lists), the widgets of the co-processor
 *          (gauge, clock, dial, gradient, button, slider, toggle, progress, number), the touch reading and the screen copy on the serial port. The functions are in FT8XX_App.cpp.
 *          The compile options below are read by the sketch and by FT8XX_App.cpp: change them here or give them to the compiler (-D...).
 *          The strings of the commands are packed in 32-bit words in the byte order of the chip: the ports (Due and GIGA) are little-endian, like the chip.
 *          Screen copy: send the character 's' on the serial port, the snapshot is sent as text. Arduino/snap.ps1 and snap2png.py turn it into a PNG.
 ******************************************************************************/
#ifndef FT8XX_APP_H_INC
#define FT8XX_APP_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include <math.h>
#include <stdarg.h>
//-----------------------------------------------------------------------------

#define SCREEN_W        ( 800 )       //!< Riverdi RVT50AQFFWR00
#define SCREEN_H        ( 480 )       //!< Riverdi RVT50AQFFWR00
#define APP_SNAP_ADDR   ( 0x44800UL ) //!< RAM_G address of the screen copy
#define CALIBRATE_LINE  ( 6 )         //!< Count of coefficients of the touch matrix

#if !defined(APP_TOUCH_HOLD_MS)
#  define APP_TOUCH_HOLD_MS  ( 50u )  //!< A finger lost for less than this time is still on the screen: a resistive panel loses a moving or light touch for a few frames
#endif

//! Color 0xRRGGBB
#define RGB(r, g, b)  ((((uint32_t)(r) & 0xFF) << 16) | (((uint32_t)(g) & 0xFF) << 8) | ((uint32_t)(b) & 0xFF))

//! Send commands given as arguments
#define CMDS(...)  do { const uint32_t c_[] = { __VA_ARGS__ }; Cmds(c_, sizeof c_ / sizeof c_[0]); } while (0)

#if !defined(ERR_ERROR_Get)
#  define ERR_ERROR_Get(error)  (error) //!< Without USE_ERROR_CONTEXT the error has no context
#endif
#if !defined(APP_SCREEN_INDEX)
#  define APP_SCREEN_INDEX  0           // Screen of this sketch in the table (-DAPP_SCREEN_INDEX=1 for the second screen)
#endif

extern FT8XX Dev; //!< The driver structure

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Error handling and frames
//********************************************************************************************************************
//! Show an error and stop; a co-processor error only drops the frame
void AppCheck(eERRORRESULT error, const char* what);

//! Send commands to the co-processor (see CMDS())
void Cmds(const uint32_t* cmds, size_t count);

//! Start of a frame, the screen cleared with this color
void FrameBegin(uint8_t red, uint8_t green, uint8_t blue);

//! End of a frame: swap the display lists and wait for the co-processor
void FrameEnd(void);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Widgets of the co-processor: the functions of the driver (FT8XX_USE_WIDGETS), with the error check of the examples. Colors are 0xRRGGBB.
// The parameters are the ones of the commands CMD_xxx (see the programmer's guide of the chip)
//********************************************************************************************************************
//! Gauge (CMD_GAUGE)
void Gauge(int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t major, uint16_t minor, uint16_t value, uint16_t range);

//! Clock (CMD_CLOCK)
void Clock(int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t hours, uint16_t minutes, uint16_t seconds, uint16_t milliseconds);

//! Dial (CMD_DIAL)
void Dial(int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t value);

//! Color gradient (CMD_GRADIENT)
void Gradient(int16_t x0, int16_t y0, uint32_t rgb0, int16_t x1, int16_t y1, uint32_t rgb1);

//! Slider (CMD_SLIDER)
void Slider(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint16_t range);

//! Progress bar (CMD_PROGRESS)
void Progress(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint16_t range);

//! Number (CMD_NUMBER)
void Number(int16_t x, int16_t y, uint16_t font, uint16_t options, int32_t number);

//! Tracker of the touch engine (CMD_TRACK)
void Track(int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t tag);

//! Foreground color of the widgets, 0xRRGGBB
void FgColor(uint32_t rgb);

//! Background color of the widgets, 0xRRGGBB
void BgColor(uint32_t rgb);

//! Color of the 3D effect gradient of the widgets, 0xRRGGBB
void GradColor(uint32_t rgb);

//! Button (CMD_BUTTON)
void Button(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t font, uint16_t options, const char* text);

//! Row of keys (CMD_KEYS): the tag of each key is its character; options = style | the character drawn as pressed
void Keys(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t font, uint16_t options, const char* keys);

//! Toggle (CMD_TOGGLE): the two labels are separated by the character 0xFF in 'text', e.g. "off\xFF" "on"
void Toggle(int16_t x, int16_t y, uint16_t width, uint16_t font, uint16_t options, uint16_t state, const char* text);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Drawing, text, logo, memory and sound
//********************************************************************************************************************
//! Line from (x0,y0) to (x1,y1), width in pixels
void Line(float x0, float y0, float x1, float y1, float width, uint32_t rgb);

//! Filled rectangle (pixels)
void Rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t rgb);

//! Filled disc (pixels)
void Disc(float x, float y, float radius, uint32_t rgb);

//! White color for the following widgets and texts
void White(void);

//! Text with a printf format
void Text(int16_t x, int16_t y, uint8_t font, uint16_t options, const char* format, ...);

//! Logo animation of the chip (CMD_LOGO, 2.7 s without bus access)
void PlayChipLogo(void);

//! Copy bytes into the RAM_G
void RamgWrite(uint32_t address, const uint8_t* data, uint32_t size);

//! A note of the synthesizer: MIDI note (60 = middle C) and instrument
void Note(uint8_t midi, eFT8XX_SoundEffect instrument);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Touch
//********************************************************************************************************************
//! Position of the touch, true if the screen is touched (kept for APP_TOUCH_HOLD_MS after a loss)
bool TouchPoint(int16_t* pX, int16_t* pY);

//! Tag of the object under the finger (kept for APP_TOUCH_HOLD_MS after a loss)
uint8_t TouchTag(void);

//! Pressure of the finger (REG_TOUCH_RZ: 32767 = no touch, small value = hard press)
uint16_t TouchPressure(void);

//! Value and tag of the tracker (CMD_TRACK), 16 bits (kept for APP_TOUCH_HOLD_MS after a loss)
uint16_t TrackerValue(uint8_t* pTag);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Touch matrix kept for each screen: the table APP_TOUCH_MATRICES of FT8XX_TouchMatrix.h (one line per screen, the index is APP_SCREEN_INDEX, 0 by default).
// A screen that has its line gets its matrix from the driver at Init_FT8XX() (FT8XX_TouchConfig.Transform), the three dots are not asked.
//********************************************************************************************************************
//! Matrix of the screen 'screen' of FT8XX_TouchMatrix.h, true if it has one
bool AppStoredMatrix(uint8_t screen, FT8XX_TouchTransform* pMatrix);

//! Calibration of the screen (three dots, 30 s each), then print the line for FT8XX_TouchMatrix.h
void AppCalibrate(FT8XX* pDev, const FT8XX_Config* pConf, uint8_t screen);

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Start of the application and screen copy
//********************************************************************************************************************
//! Serial port, chip, touch matrix of the screen (calibrate = true: three dots if the screen has no matrix)
void AppStart(const char* name, bool audio, bool calibrate);

//! Copy of the screen sent as text on the serial port
void DumpSnapshot(void);

//! Serial port commands ('s' = copy of the screen): call it in loop()
void AppPoll(void);

//-----------------------------------------------------------------------------

#endif /* FT8XX_APP_H_INC */
