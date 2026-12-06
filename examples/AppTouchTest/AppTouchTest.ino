/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the touch log. Send 's' to get a copy of the screen.
 * 6) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppTouchTest.ino
 * @brief   Checks the touch screen (calibration, position, pressure, tags, trackers) and logs it on the serial port
 * @details The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 *          Then: a cross follows the finger (its size shows the pressure of a resistive screen), the eight tiles have a tag (the touched one lights up), the slider
 *          and the dial are followed by the co-processor trackers (CMD_TRACK). The targets in the corners and in the center show the accuracy of the calibration.
 *          The serial port gets one line at each change: "T x y pressure tag tracker".
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define TILE_W        ( 150 )  //!< Width of a tile
#define TILE_H        ( 90 )   //!< Height of a tile
#define TILE_COUNT    ( 8 )    //!< Count of tiles
#define TARGET_COUNT  ( 5 )    //!< Count of targets
#define LOG_PERIOD    ( 100 )  //!< Minimum time between two lines of the log, in milliseconds
#define LOG_DISTANCE  ( 6 )    //!< Move of the finger that makes a new line of the log, in pixels

//! Tags of the objects
enum
{
  TAG_TILE0  = 1,
  TAG_SLIDER = 20,
  TAG_DIAL   = 21,
};

//-----------------------------------------------------------------------------





//=============================================================================
// Log a touch on the serial port at each change (a few lines per second at most)
//=============================================================================
static void LogTouch(bool touched, int16_t x, int16_t y, uint16_t pressure, uint8_t tag, uint8_t trackTag, uint16_t trackValue)
{
  static int16_t  LastX       = -1;
  static int16_t  LastY       = -1;
  static uint8_t  LastTag     = 0xFF;
  static uint32_t LastTime    = 0;
  static bool     LastTouched = false;

  const bool Moved = touched && ((abs(x - LastX) > LOG_DISTANCE) || (abs(y - LastY) > LOG_DISTANCE) || (tag != LastTag));
  if ((touched == LastTouched) && (Moved == false)) return;
  if ((millis() - LastTime <= LOG_PERIOD) && (touched == LastTouched)) return;

  if (touched)
  {
    uint32_t RawTag = 0, RawTagXY = 0, RawTracker = 0; // Raw registers (diagnostic)
    FT8XX_ReadRegister(&Dev, RegFT8XX_REG_TOUCH_TAG, &RawTag);
    FT8XX_ReadRegister(&Dev, RegFT8XX_REG_TOUCH_TAG_XY, &RawTagXY);
    FT8XX_ReadRegister(&Dev, RegFT8XX_REG_TRACKER, &RawTracker);
    Serial.print("T ");
    Serial.print(x);
    Serial.print(' ');
    Serial.print(y);
    Serial.print(' ');
    Serial.print(pressure);
    Serial.print(" tag=");
    Serial.print(tag);
    Serial.print(" track(tag=");
    Serial.print(trackTag);
    Serial.print(")=");
    Serial.print(trackValue);
    Serial.print("  raw TAG=0x");
    Serial.print(RawTag, HEX);
    Serial.print(" TAG_XY=0x");
    Serial.print(RawTagXY, HEX);
    Serial.print(" TRACKER=0x");
    Serial.println(RawTracker, HEX);
  }
  else Serial.println("T release");
  LastX       = x;
  LastY       = y;
  LastTag     = tag;
  LastTime    = millis();
  LastTouched = touched;
}


//=============================================================================
// Draw the targets of the corners (20 pixels from the edges) and of the center
//=============================================================================
static void DrawTargets(void)
{
  static const int16_t TargetX[TARGET_COUNT] = { 20, SCREEN_W - 20, 20, SCREEN_W - 20, SCREEN_W / 2 };
  static const int16_t TargetY[TARGET_COUNT] = { 20, 20, SCREEN_H - 20, SCREEN_H - 20, SCREEN_H / 2 };
  for (int32_t z = 0; z < TARGET_COUNT; ++z)
  {
    Disc(TargetX[z], TargetY[z], 12, RGB(90, 90, 90));
    Disc(TargetX[z], TargetY[z], 4, RGB(255, 255, 255));
  }
}


//=============================================================================
// Draw the tiles with their tags, the touched one lights up
//=============================================================================
static void DrawTiles(uint8_t tag)
{
  for (int32_t z = 0; z < TILE_COUNT; ++z)
  {
    const int16_t TileX = 60 + (z % 4) * (TILE_W + 10);
    const int16_t TileY = 60 + (z / 4) * (TILE_H + 10);
    CMDS(FT8XX_TAG(TAG_TILE0 + z));
    Rect(TileX, TileY, TileX + TILE_W, TileY + TILE_H, (tag == TAG_TILE0 + z) ? RGB(40, 200, 80) : RGB(60, 60, 110));
    White();
    Text(TileX + TILE_W / 2, TileY + TILE_H / 2, 29, FT8XX_TEXT_OPT_CENTER, "%d", (int)(z + 1));
  }
  CMDS(FT8XX_TAG(0));
}


//=============================================================================
// Draw a cross on the finger, its size shows the pressure
//=============================================================================
static void DrawCross(int16_t x, int16_t y, uint16_t pressure)
{
  const int16_t Radius = (pressure < 3000) ? (int16_t)(8 + (3000 - pressure) / 100) : 8;
  Line(x - Radius - 12, y, x + Radius + 12, y, 1.5f, RGB(255, 255, 0));
  Line(x, y - Radius - 12, x, y + Radius + 12, 1.5f, RGB(255, 255, 0));
  Disc(x, y, Radius, RGB(255, 80, 80));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppTouchTest", false, true);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Touch -------------------------------------------
  int16_t TouchX = 0, TouchY = 0;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const uint8_t Tag = TouchTag();
  const uint16_t Pressure = TouchPressure();
  uint8_t TrackTag = 0;
  const uint16_t TrackValue = TrackerValue(&TrackTag);
  LogTouch(Touched, TouchX, TouchY, Pressure, Tag, TrackTag, TrackValue);

  FrameBegin(20, 20, 40);
  DrawTiles(Tag);
  CMDS(FT8XX_TAG_MASK(0));           // The targets are drawn over the tiles, which keep their tags
  DrawTargets();
  CMDS(FT8XX_TAG_MASK(1));

  //--- Slider and dial followed by the trackers --------
  CMDS(FT8XX_TAG(TAG_SLIDER));       // The tag of a tracker is the one set before the CMD_TRACK
  Track(60, 300, 400, 30, TAG_SLIDER);
  FgColor(0x2060C0);
  Slider(60, 300, 400, 30, 0, (TrackTag == TAG_SLIDER) ? TrackValue : 0, 65535);
  CMDS(FT8XX_TAG(TAG_DIAL));
  Track(620, 340, 1, 1, TAG_DIAL);   // 1 x 1 at the center of the dial: rotary tracker, the value is the angle of the finger
  Dial(620, 340, 60, 0, (TrackTag == TAG_DIAL) ? TrackValue : 0);
  CMDS(FT8XX_TAG(0));
  White();

  Text(SCREEN_W / 2, 440, 28, FT8XX_TEXT_OPT_CENTER, Touched ? "x=%d  y=%d  pressure=%u  tag=%d" : "no touch", TouchX, TouchY, (unsigned)Pressure, Tag);

  //--- Cross on the finger -----------------------------
  CMDS(FT8XX_TAG_MASK(0));           // The cross does not write the tag buffer, else it hides the tag of the object under the finger
  if (Touched) DrawCross(TouchX, TouchY, Pressure);
  FrameEnd();
  AppPoll();
}
