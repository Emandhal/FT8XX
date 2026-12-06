/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the click.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppImageviewer.ino
 * @brief   Application note AN_423 "FT_App_Imageviewer", adapted to the driver and to the 800x480 display
 * @details An image viewer with a reflection: the picture is shown with the same picture flipped vertically under it (bitmap transform E = -1) and faded out in eight bands of decreasing
 *          alpha (the blend function). Left / right arrows or a horizontal drag change the picture with a slide, and a click is played. The JPEG files of the original (decoded by the chip)
 *          are replaced by six pictures computed by the sketch (plasma, sunset, rings, checkers, Mandelbrot set, waves), 320 x 194 pixels in RGB565, written into the RAM_G when they are
 *          needed (about 1 s per picture). Two pictures are kept in the RAM_G (the current one and the next one). Tags: left arrow 1, right arrow 2.
 *          The touch is not calibrated: the tags and the movement of the finger are enough.
 *          -DAPP_IMAGE_FIRST=n starts with the picture n, -DAPP_IMAGE_AUTO slides every 4 s (tests without touch).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F            ( 3.14159265f )                      //!< Pi
#define IMG_W           ( 320 )                              //!< Width of a picture
#define IMG_H           ( 194 )                              //!< Height of a picture
#define IMG_BYTES       ( (uint32_t)IMG_W * IMG_H * 2u )     //!< Size of a picture: 124160 bytes
#define PICTURE_COUNT   ( 6 )                                //!< Count of pictures
#define PICTURE_X       ( (SCREEN_W - IMG_W) / 2 )           //!< Position of the picture: X
#define PICTURE_Y       ( 50 )                               //!< Position of the picture: Y
#define BAND_COUNT      ( 8 )                                //!< Count of bands of the reflection
#define BAND_H          ( 12 )                               //!< Height of a band of the reflection
#define SLIDE_MS        ( 450.0f )                           //!< Duration of a slide in milliseconds
#define SLIDE_DISTANCE  ( 420.0f )                           //!< Distance of a slide in pixels
#define DRAG_MIN        ( 60 )                               //!< Drag that changes the picture, in pixels
#define TAP_MOVE        ( 20 )                               //!< Move of the finger under which it is a tap, in pixels
#define AUTO_PERIOD_MS  ( 4000 )                             //!< Period of the automatic slide

#if !defined(APP_IMAGE_FIRST)
#  define APP_IMAGE_FIRST  0
#endif

//! Tags
enum
{
  TAG_LEFT  = 1,
  TAG_RIGHT = 2,
};

static const char* const Names[PICTURE_COUNT] = { "Plasma", "Sunset", "Rings", "Checkers", "Mandelbrot", "Waves" };

static uint8_t  SinTab[256];                       //!< Sine table, 0 to 255
static int32_t  Current    = APP_IMAGE_FIRST;      //!< Picture shown
static int32_t  Slot       = 0;                    //!< Slot (RAM_G address) of the picture shown
static int32_t  Next       = -1;                   //!< Next picture, -1 = no slide
static int32_t  Direction  = 0;                    //!< Direction of the slide
static uint32_t SlideStart = 0;                    //!< Start of the slide
static bool     Down       = false;                //!< A finger was on the screen at the previous frame
static int16_t  StartX;                            //!< Position of the finger at the start of the touch
static float    Moved;                             //!< Move of the finger
static int32_t  StartTag;                          //!< Tag at the start of the touch

//-----------------------------------------------------------------------------





//=============================================================================
// RAM_G address of a slot
//=============================================================================
static uint32_t SlotAddr(int32_t slot)
{
  return (uint32_t)slot * IMG_BYTES;
}


//=============================================================================
// Limit a component to 0..255
//=============================================================================
static int32_t Limit(int32_t value)
{
  if (value < 0) return 0;
  if (value > 255) return 255;
  return value;
}


//=============================================================================
// RGB565 color of components that are limited to 0..255
//=============================================================================
static uint16_t Rgb565(int32_t red, int32_t green, int32_t blue)
{
  return (uint16_t)(((Limit(red) >> 3) << 11) | ((Limit(green) >> 2) << 5) | (Limit(blue) >> 3));
}


//=============================================================================
// Pixel of the Mandelbrot set in Q12 fixed point: c = (x - 220) * 3.5 / 320 + i (y - 97) * 2.4 / 194
//=============================================================================
static uint16_t Mandelbrot(int32_t x, int32_t y)
{
  const int32_t ConstReal = ((x - 220) * 448) / 10;
  const int32_t ConstImag = ((y - 97) * 507) / 10;
  int32_t Real = 0, Imag = 0, Iterations = 0;
  while (Iterations < 28)
  {
    const int32_t Real2 = (Real * Real) >> 12;
    const int32_t Imag2 = (Imag * Imag) >> 12;
    if (Real2 + Imag2 > 4 * 4096) break;
    Imag = ((2 * Real * Imag) >> 12) + ConstImag;
    Real = Real2 - Imag2 + ConstReal;
    ++Iterations;
  }
  return (Iterations >= 28) ? Rgb565(0, 0, 0) : Rgb565(Iterations * 9, Iterations * 4, 120 + Iterations * 5);
}


//=============================================================================
// Pixel of the picture 'index' at (x, y)
//=============================================================================
static uint16_t Pixel(int32_t index, int32_t x, int32_t y)
{
  switch (index)
  {
    case 0:      // Plasma
    {
      const int32_t Value = SinTab[(x + y) & 255] + SinTab[(x * 2) & 255] + SinTab[(y * 3 + x) & 255] + SinTab[(x * 3 - y * 2) & 255];
      return Rgb565(Value / 2 - 60, SinTab[(Value / 2) & 255], 255 - Value / 3);
    }
    case 1:      // Sunset
    {
      if (y < 120)
      {
        const int32_t DistanceX = x - 160, DistanceY = y - 100;
        if (DistanceX * DistanceX + DistanceY * DistanceY < 40 * 40) return Rgb565(255, 230, 120);
        return Rgb565(255 - y / 2, 90 + y / 3, 80 + y);
      }
      const int32_t Wave = SinTab[(x * 2 + y * 9) & 255] / 24;
      return Rgb565(30 + Wave, 60 + Wave * 2 - (y - 120), 120 + Wave * 3 - (y - 120));
    }
    case 2:      // Rings
    {
      const int32_t DistanceX = x - 160, DistanceY = y - 97;
      const int32_t Radius = (int32_t)sqrtf((float)(DistanceX * DistanceX + DistanceY * DistanceY));
      return (((Radius / 12) & 1) != 0) ? Rgb565(240, 240 - Radius, 60) : Rgb565(20, 40, 120 + Radius / 2);
    }
    case 3:      // Checkers
    {
      const bool Odd = (((x / 20) + (y / 20)) & 1) != 0;
      return Odd ? Rgb565(240, x, 255 - y) : Rgb565(20, 30 + y / 2, 60 + x / 3);
    }
    case 4:      // Mandelbrot
      return Mandelbrot(x, y);
    default:     // Waves
    {
      const int32_t Wave = SinTab[(x * 2 + SinTab[(y * 3) & 255]) & 255];
      return Rgb565(Wave / 2, 80 + Wave / 2 + y / 4, 200 - Wave / 3);
    }
  }
}


//=============================================================================
// Write the picture in the slot, row by row
//=============================================================================
static void Generate(int32_t index, int32_t slot)
{
  static uint8_t Row[IMG_W * 2] __attribute__((aligned(4)));
  for (int32_t y = 0; y < IMG_H; ++y)
  {
    for (int32_t x = 0; x < IMG_W; ++x)
    {
      const uint16_t Color = Pixel(index, x, y);
      Row[2 * x]     = (uint8_t)Color;
      Row[2 * x + 1] = (uint8_t)(Color >> 8);
    }
    RamgWrite(SlotAddr(slot) + (uint32_t)y * IMG_W * 2u, Row, IMG_W * 2u);
  }
  AppCheck(FT8XX_CMD_WaitEndGPUprocess(&Dev), "picture written");
}


//=============================================================================
// The picture and its reflection, with the top left corner at (x, y)
//=============================================================================
static void DrawPicture(int32_t slot, int32_t x, int32_t y)
{
  CMDS(FT8XX_BITMAP_SOURCE(SlotAddr(slot)), FT8XX_BITMAP_LAYOUT(FT8XX_BMP_FORMAT_RGB565, IMG_W * 2, IMG_H), FT8XX_BITMAP_SIZE(0, 0, 0, IMG_W, IMG_H),
       FT8XX_BITMAP_TRANSFORM_A(256), FT8XX_BITMAP_TRANSFORM_B(0), FT8XX_BITMAP_TRANSFORM_C(0), FT8XX_BITMAP_TRANSFORM_D(0), FT8XX_BITMAP_TRANSFORM_E(256), FT8XX_BITMAP_TRANSFORM_F(0),
       FT8XX_COLOR_A(255), FT8XX_BEGIN(FT8XX_PRIM_OP_BITMAPS), FT8XX_VERTEX2F(x * 16, y * 16), FT8XX_END);

  //--- Reflection: bitmap flipped (E = -1, F = last line), bands of decreasing alpha
  CMDS(FT8XX_BITMAP_TRANSFORM_E(-256), FT8XX_BITMAP_TRANSFORM_F((IMG_H - 1) * 256));
  for (int32_t Band = 0; Band < BAND_COUNT; ++Band)
  {
    CMDS(FT8XX_SCISSOR_XY((x < 0) ? 0 : x, y + IMG_H + 4 + Band * BAND_H), FT8XX_SCISSOR_SIZE((x < 0) ? IMG_W + x : IMG_W, BAND_H), FT8XX_COLOR_A(110 - Band * 13),
         FT8XX_BEGIN(FT8XX_PRIM_OP_BITMAPS), FT8XX_VERTEX2F(x * 16, (y + IMG_H + 4) * 16), FT8XX_END);
  }
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H), FT8XX_COLOR_A(255), FT8XX_BITMAP_TRANSFORM_E(256), FT8XX_BITMAP_TRANSFORM_F(0));
}


//=============================================================================
// Start a slide toward the next picture (direction 1) or the previous one (-1)
//=============================================================================
static void StartSlide(int32_t direction)
{
  Direction = direction;
  Next = (Current + direction + PICTURE_COUNT) % PICTURE_COUNT;
  Generate(Next, 1 - Slot);                 // Written in the free slot, then the two pictures slide
  SlideStart = millis();
  Note(72, FT8XX_SOUND_CLICK);
}


//=============================================================================
// Touch: a drag or a tap on an arrow
//=============================================================================
static void ProcessTouch(void)
{
  int16_t TouchX, TouchY;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const uint8_t Tag = TouchTag();
  if (Next >= 0) return;                    // A slide is in progress
  if (Touched && (Down == false))
  {
    Down     = true;
    StartX   = TouchX;
    Moved    = 0;
    StartTag = Tag;
  }
  else if (Touched && Down)
  {
    Moved = (float)(TouchX - StartX);
    if (StartTag == 0) StartTag = Tag;      // The tag of a new touch comes one frame after its position
  }
  else if ((Touched == false) && Down)
  {
    Down = false;
    if (Moved < -DRAG_MIN) StartSlide(1);
    else if (Moved > DRAG_MIN) StartSlide(-1);
    else if (fabsf(Moved) < TAP_MOVE)
    {
      if (StartTag == TAG_RIGHT) StartSlide(1);
      else if (StartTag == TAG_LEFT) StartSlide(-1);
    }
  }
}


//=============================================================================
// Draw the picture, or the two pictures that slide
//=============================================================================
static void DrawPictures(void)
{
  if (Next < 0)
  {
    DrawPicture(Slot, PICTURE_X, PICTURE_Y);
    return;
  }
  float Ratio = (float)(millis() - SlideStart) / SLIDE_MS;
  if (Ratio > 1.0f) Ratio = 1.0f;
  const float Ease = Ratio * Ratio * (3.0f - 2.0f * Ratio);      // Ease in and out
  DrawPicture(Slot, PICTURE_X - (int32_t)(Direction * Ease * SLIDE_DISTANCE), PICTURE_Y);
  DrawPicture(1 - Slot, PICTURE_X + (int32_t)(Direction * (1.0f - Ease) * SLIDE_DISTANCE), PICTURE_Y);
  if (Ratio >= 1.0f)
  {
    Current = Next;
    Slot    = 1 - Slot;
    Next    = -1;
  }
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppImageviewer", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  for (int32_t z = 0; z < 256; ++z) SinTab[z] = (uint8_t)(127.5f + 127.5f * sinf(2.0f * PI_F * (float)z / 256.0f));
  const uint32_t Start = millis();
  Generate(Current, Slot);
  Serial.print("Picture generated in ");
  Serial.print(millis() - Start);
  Serial.println(" ms");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  ProcessTouch();

#if defined(APP_IMAGE_AUTO)
  static uint32_t LastSlide = 0;            // Test without touch: a slide to the right
  if ((Next < 0) && (millis() - LastSlide > AUTO_PERIOD_MS))
  {
    StartSlide(1);
    LastSlide = millis();
    Serial.print("slide to picture ");
    Serial.println(Next);
  }
#endif
  FrameBegin(0, 0, 0);
  Gradient(0, 0, RGB(30, 30, 50), 0, SCREEN_H, RGB(5, 5, 10));
  DrawPictures();
  White();
  const int32_t Shown = (Next < 0) ? Current : Next;
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "%s  (%d / %d)", Names[Shown], (int)(Shown + 1), PICTURE_COUNT);
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  CMDS(FT8XX_TAG(TAG_LEFT));
  Button(30, 190, 70, 90, 31, FT8XX_OBJECT_OPT_3D, "<");
  CMDS(FT8XX_TAG(TAG_RIGHT));
  Button(700, 190, 70, 90, 31, FT8XX_OBJECT_OPT_3D, ">");
  CMDS(FT8XX_TAG(0));
  FrameEnd();
  AppPoll();
}
