/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 * 6) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppDials.ino
 * @brief   Application notes AN_311 "FT800 App Dials" and AN_424 "FT_App_RotaryDial", adapted to the driver and to the 800x480 display
 * @details Touch controls of the co-processor with their trackers:
 *            - a rotary dial (CMD_DIAL + CMD_TRACK with a 1x1 area: the angle of the finger around the center is the value, 0 to 65535),
 *            - a slider (CMD_SLIDER + CMD_TRACK on its area: the position of the finger along the slider is the value),
 *            - a toggle (CMD_TOGGLE) and three buttons (CMD_BUTTON) read with their tag (REG_TOUCH_TAG): the toggle changes its state at each touch, the buttons set the dial to 0, 25 and 50 %.
 *          A progress bar shows the value of the dial. The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define VALUE_MAX  ( 65535 ) //!< Full scale of the dial, of the slider and of the toggle

//! Tags of the controls
enum
{
  TAG_NONE   = 0,
  TAG_DIAL   = 1,
  TAG_SLIDER = 2,
  TAG_TOGGLE = 3,
  TAG_BTN0   = 10,
  TAG_BTN25  = 11,
  TAG_BTN50  = 12,
};

static uint16_t DialValue   = 0;     //!< Value of the dial
static uint16_t SliderValue = 32768; //!< Value of the slider
static uint16_t ToggleState = 0;     //!< State of the toggle: 0 = off, VALUE_MAX = on
static uint8_t  LastTag     = 0;     //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppDials", false, true);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Read the touch ----------------------------------
  uint8_t TrackTag = 0;
  const uint16_t Value = TrackerValue(&TrackTag); // The trackers give the value of the object being touched
  const uint8_t  Tag   = TouchTag();              // The tag says which object is touched
  if (TrackTag == TAG_DIAL) DialValue = Value;
  else if (TrackTag == TAG_SLIDER) SliderValue = Value;
  if (Tag != LastTag)                             // A new object is touched
  {
    if (Tag == TAG_TOGGLE) ToggleState = (ToggleState != 0) ? 0 : VALUE_MAX;
    else if (Tag == TAG_BTN0) DialValue = 0;
    else if (Tag == TAG_BTN25) DialValue = 16384;
    else if (Tag == TAG_BTN50) DialValue = 32768;
    LastTag = Tag;
  }

  FrameBegin(10, 40, 40);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "Dial, slider, toggle, buttons");

  //--- Dial --------------------------------------------
  BgColor(RGB(20, 60, 120));
  FgColor(RGB(40, 110, 190));
  CMDS(FT8XX_TAG(TAG_DIAL));                      // The tag is set before the object, the tracker after it
  Dial(210, 230, 150, FT8XX_OBJECT_OPT_3D, DialValue);
  Track(210, 230, 1, 1, TAG_DIAL);
  White();
  Number(210, 420, 31, FT8XX_NUMBER_OPT_CENTER, (int32_t)((uint32_t)DialValue * 360u / 65536u));
  Text(270, 420, 29, FT8XX_TEXT_OPT_CENTERY, "deg");

  //--- Slider and progress bar -------------------------
  BgColor(RGB(20, 60, 120));
  FgColor(RGB(220, 120, 20));
  CMDS(FT8XX_TAG(TAG_SLIDER));
  Slider(440, 110, 320, 28, FT8XX_OBJECT_OPT_3D, SliderValue, VALUE_MAX);
  Track(440, 110, 320, 28, TAG_SLIDER);
  CMDS(FT8XX_TAG(0));
  White();
  Text(440, 80, 27, 0, "Slider: %u %%", (unsigned)((uint32_t)SliderValue * 100u / VALUE_MAX));
  Text(440, 170, 27, 0, "Dial: %u %%", (unsigned)((uint32_t)DialValue * 100u / VALUE_MAX));
  Progress(440, 200, 320, 22, FT8XX_OBJECT_OPT_3D, DialValue, VALUE_MAX);

  //--- Toggle and buttons ------------------------------
  CMDS(FT8XX_TAG(TAG_TOGGLE));
  Toggle(440, 290, 120, 28, FT8XX_OBJECT_OPT_3D, ToggleState, "off\xFF" "on");
  CMDS(FT8XX_TAG(TAG_BTN0));
  Button(440, 350, 100, 50, 29, FT8XX_OBJECT_OPT_3D, "0 %");
  CMDS(FT8XX_TAG(TAG_BTN25));
  Button(555, 350, 100, 50, 29, FT8XX_OBJECT_OPT_3D, "25 %");
  CMDS(FT8XX_TAG(TAG_BTN50));
  Button(670, 350, 100, 50, 29, FT8XX_OBJECT_OPT_3D, "50 %");
  CMDS(FT8XX_TAG(0));
  White();
  Text(600, 300, 27, FT8XX_TEXT_OPT_CENTERY, "tag touched: %u", (unsigned)Tag);
  FrameEnd();
  AppPoll();
}
