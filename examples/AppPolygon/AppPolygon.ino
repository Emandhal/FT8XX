/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 *    With -DAPP_POLYGON_MULTITOUCH -DFT8XX_RIVERDI_CAPACITIVE_TOUCH, connect a capacitive module (FT801, FT811 or FT813) instead.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 * 6) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppPolygon.ino
 * @brief   Application note AN_334 "FT801_Polygon_Application", adapted to the driver, to the 800x480 display and to a resistive touch screen
 * @details The original draws a polygon whose corners are the (up to 5) points touched at the same time on the multi-touch screen of the FT801 (capacitive touch), and lightens the part of a
 *          bitmap (read from an SD card) inside the polygon. The RVT50 panel is resistive and detects ONE touch point, so here each tap adds a corner (5 at most; a sixth tap starts over)
 *          and the button "Clear" removes them. The picture is drawn by the sketch (colored bands and circles) twice: dark everywhere, then bright inside the polygon.
 *          The polygon is filled with the STENCIL: each edge is drawn as its own edge strip (BEGIN EDGE_STRIP_R: every pixel to the right of the edge) with the stencil operation INVERT, so
 *          a pixel is set when it has an odd number of edges on its left (even-odd rule); the bright picture is then drawn where the stencil is 1. One strip per edge: a strip is one
 *          primitive and counts a pixel once, whatever the number of segments it has. INVERT flips all the bits of the stencil: the write mask keeps only the bit 0 (STENCIL_MASK(1)) and
 *          the test looks at that bit.
 *          -DAPP_POLYGON_DEMO starts with five corners (a test without touch). The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 *
 *          -DAPP_POLYGON_MULTITOUCH is the behaviour of the original: for a capacitive module (chip FT801, FT811 or FT813, not the FT812 of the RVT50AQFFWR00), the corners are the points
 *          touched at the same time (up to 5, read with FT8XX_TOUCH_GetPoint() for the indexes 0 to 4 after the touch engine was put in extended mode by
 *          TouchConfig.Capacitive.UseMultiTouch, see FT8XX_RIVERDI_CAPACITIVE_TOUCH in FT8XX_Riverdi_RVT50.h). The corners are sorted by angle around their center so that the
 *          polygon never crosses itself. The polygon follows the fingers. This mode is only compiled here: it has not been run on a capacitive panel.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
#if defined(APP_POLYGON_MULTITOUCH) && !defined(FT8XX_RIVERDI_CAPACITIVE_TOUCH)
#  error "APP_POLYGON_MULTITOUCH needs the capacitive touch configuration: add -DFT8XX_RIVERDI_CAPACITIVE_TOUCH (or define it in FT8XX_Riverdi_RVT50.h)"
#endif
//-----------------------------------------------------------------------------

#if !defined(STRIP_ALPHA)
#  define STRIP_ALPHA  ( 0 )             // -DSTRIP_ALPHA=255 draws the edge strips (magenta): to see what the stencil receives
#endif
#define MAX_CORNERS     ( 5 )            //!< Count of corners of the polygon
#define STENCIL_ALWAYS  ( 7 )            //!< Stencil test: always
#define STENCIL_EQUAL   ( 5 )            //!< Stencil test: equal
#define DARK            ( 70 )           //!< Brightness of the dark picture
#define BRIGHT          ( 256 )          //!< Brightness of the bright picture

//! Tags
enum
{
  TAG_CLEAR = 2,
};

static int16_t CornerX[MAX_CORNERS];     //!< Corners: X
static int16_t CornerY[MAX_CORNERS];     //!< Corners: Y
static int32_t Count = 0;                //!< Count of corners
#if !defined(APP_POLYGON_MULTITOUCH)
static bool    Down  = false;            //!< A finger was on the screen at the previous frame
static int16_t LastX, LastY;             //!< Position of the finger
static int32_t StartTag;                 //!< Tag at the start of the touch
#endif

//-----------------------------------------------------------------------------





//=============================================================================
// The picture: bands and circles, with a brightness factor (0 to BRIGHT)
//=============================================================================
static void Picture(int32_t brightness)
{
  for (int32_t z = 0; z < 8; ++z)
  {
    const uint32_t Color = RGB(((z * 37) % 200 + 55) * brightness / BRIGHT, ((z * 91) % 200 + 55) * brightness / BRIGHT, ((z * 53) % 200 + 55) * brightness / BRIGHT);
    Rect(0, z * 60, SCREEN_W, z * 60 + 60, Color);
  }
  for (int32_t z = 0; z < 6; ++z) Disc(100.0f + z * 130.0f, 240.0f + 90.0f * sinf(z * 1.3f), 55, RGB(255 * brightness / BRIGHT, 230 * brightness / BRIGHT, 80 * brightness / BRIGHT));
}


#if defined(APP_POLYGON_MULTITOUCH)
//=============================================================================
// Corners = the points touched at the same time, sorted by angle around their center
//=============================================================================
static void ReadTouchedCorners(void)
{
  int16_t PointX[MAX_CORNERS], PointY[MAX_CORNERS];
  int32_t Points = 0;
  for (uint8_t Index = 0; Index < MAX_CORNERS; ++Index) // The points touched at the same time
  {
    int16_t TouchX = FT8XX_NO_TOUCH, TouchY = FT8XX_NO_TOUCH;
    if (FT8XX_TOUCH_GetPoint(&Dev, Index, &TouchX, &TouchY, NULL, NULL, NULL) != ERR_NONE) break;
    if (TouchX != FT8XX_NO_TOUCH)
    {
      PointX[Points] = TouchX;
      PointY[Points] = TouchY;
      ++Points;
    }
  }
  float CenterX = 0, CenterY = 0;
  for (int32_t z = 0; z < Points; ++z)
  {
    CenterX += PointX[z];
    CenterY += PointY[z];
  }
  if (Points > 0)
  {
    CenterX /= Points;
    CenterY /= Points;
  }
  for (int32_t z = 1; z < Points; ++z)                  // Sort by angle around the center (insertion sort)
  {
    const int16_t x = PointX[z], y = PointY[z];
    const float Angle = atan2f(y - CenterY, x - CenterX);
    int32_t Previous = z - 1;
    while ((Previous >= 0) && (atan2f(PointY[Previous] - CenterY, PointX[Previous] - CenterX) > Angle))
    {
      PointX[Previous + 1] = PointX[Previous];
      PointY[Previous + 1] = PointY[Previous];
      --Previous;
    }
    PointX[Previous + 1] = x;
    PointY[Previous + 1] = y;
  }
  for (int32_t z = 0; z < Points; ++z)
  {
    CornerX[z] = PointX[z];
    CornerY[z] = PointY[z];
  }
  Count = Points;
}

#else

//=============================================================================
// A tap (touch then release) adds a corner, the "Clear" button removes them
//=============================================================================
static void ReadTaps(void)
{
  int16_t TouchX, TouchY;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const uint8_t Tag = TouchTag();
  if (Touched)
  {
    if (Down == false)
    {
      Down     = true;
      StartTag = Tag;
    }
    else if (StartTag == 0) StartTag = Tag;             // The tag of a new touch comes one frame after its position
    LastX = TouchX;
    LastY = TouchY;
  }
  else if (Down)                                        // The finger is released: a tap adds a corner
  {
    Down = false;
    if (StartTag == TAG_CLEAR) Count = 0;
    else
    {
      if (Count == MAX_CORNERS) Count = 0;
      CornerX[Count] = LastX;
      CornerY[Count] = LastY;
      ++Count;
    }
  }
}
#endif // #if defined(APP_POLYGON_MULTITOUCH)


//=============================================================================
// The bright picture inside the polygon, filled with the stencil
//=============================================================================
static void DrawFilledPolygon(void)
{
  CMDS(FT8XX_CLEAR(0, 1, 0), FT8XX_STENCIL_MASK(1), FT8XX_STENCIL_FUNC(STENCIL_ALWAYS, 0, 255), FT8XX_STENCIL_OP(FT8XX_STENCIL_KEEP, FT8XX_STENCIL_INVERT), FT8XX_COLOR_A(STRIP_ALPHA),
       FT8XX_COLOR_RGB(255, 0, 255));
  for (int32_t z = 0; z < Count; ++z)                   // One edge strip per edge (a strip is one primitive: a pixel is counted once per strip), the last edge closes the polygon
  {
    const int32_t Next = (z + 1) % Count;
    CMDS(FT8XX_BEGIN(FT8XX_PRIM_OP_EDGE_STRIP_R), FT8XX_VERTEX2F(CornerX[z] * 16, CornerY[z] * 16), FT8XX_VERTEX2F(CornerX[Next] * 16, CornerY[Next] * 16), FT8XX_END);
  }
  CMDS(FT8XX_COLOR_A(255), FT8XX_STENCIL_FUNC(STENCIL_EQUAL, 1, 1), FT8XX_STENCIL_OP(FT8XX_STENCIL_KEEP, FT8XX_STENCIL_KEEP));
  Picture(BRIGHT);                                      // Bright picture, only inside the polygon
  CMDS(FT8XX_STENCIL_FUNC(STENCIL_ALWAYS, 0, 255), FT8XX_STENCIL_MASK(255));
}


//=============================================================================
// Outline and corners
//=============================================================================
static void DrawOutline(void)
{
  for (int32_t z = 0; z < Count; ++z)
  {
    const int32_t Next = (z + 1) % Count;
    if ((Count >= 2) && ((z + 1 < Count) || (Count >= 3))) Line(CornerX[z], CornerY[z], CornerX[Next], CornerY[Next], 2.0f, RGB(255, 255, 255));
    Disc(CornerX[z], CornerY[z], 9, RGB(255, 255, 255));
    Disc(CornerX[z], CornerY[z], 6, RGB(220, 40, 40));
  }
}


//=============================================================================
// Top bar: count of corners and "Clear" button
//=============================================================================
static void DrawBar(void)
{
  CMDS(FT8XX_COLOR_RGB(0, 0, 0));
  Rect(0, 0, SCREEN_W, 44, RGB(0, 0, 0));
  White();
  Text(20, 22, 28, FT8XX_TEXT_OPT_CENTERY, (Count < 3) ? "Tap 3 to 5 corners (%d)" : "Polygon of %d corners (tap to add, 6th restarts)", (int)Count);
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  CMDS(FT8XX_TAG(TAG_CLEAR));
  Button(660, 4, 120, 36, 27, FT8XX_OBJECT_OPT_3D, "Clear");
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
#if defined(APP_POLYGON_MULTITOUCH)
  AppStart("AppPolygon (multi-touch)", false, false);   // A capacitive panel needs no calibration
#else
  AppStart("AppPolygon", false, true);
#endif
#if defined(APP_POLYGON_DEMO)
  static const int16_t DemoX[MAX_CORNERS] = { 150, 400, 650, 560, 250 };
  static const int16_t DemoY[MAX_CORNERS] = { 160, 60, 200, 380, 400 };
  for (int32_t z = 0; z < MAX_CORNERS; ++z)
  {
    CornerX[z] = DemoX[z];
    CornerY[z] = DemoY[z];
  }
  Count = MAX_CORNERS;
#endif
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
#if defined(APP_POLYGON_MULTITOUCH)
  ReadTouchedCorners();
#else
  ReadTaps();
#endif

  FrameBegin(0, 0, 0);
  Picture(DARK);                                        // Dark picture
  if (Count >= 3) DrawFilledPolygon();
  DrawOutline();
  DrawBar();
  FrameEnd();
  AppPoll();
}
