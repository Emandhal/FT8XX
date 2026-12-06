/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the clicks.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppLogos.ino
 * @brief   Application note AN_285 "FT800_App_Logos", adapted to the driver and to the 800x480 display
 * @details Start-up logo animations and a selection menu. Five animations: 0 = the logo animation built into the chip (CMD_LOGO, 2.5 s, see PlayChipLogo() in FT8XX_App.cpp), then four
 *          drawn by the sketch with primitives:
 *            1 = three bars sliding in and a text fading in (alpha blend), 2 = twelve squares turning at different speeds (sine and cosine), 3 = balls dropping and bouncing,
 *            4 = a bar graph whose bars follow a wave (many rectangles per frame: the frame rate falls, as the note warns).
 *          The bitmaps and the bitmap transform of the original are replaced by lines and rectangles. The animation changes by itself every 6 s; the buttons select one (the animation
 *          restarts). Tags: buttons 10 to 14. Buttons 0 to 4: the chip logo is played once, then the animation 1 follows. The touch is not calibrated: the tags give the touched button.
 *          -DAPP_LOGO_FIRST=n starts with the animation n and does not change it by itself (test without touch).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F            ( 3.14159265f ) //!< Pi
#define LOGO_COUNT      ( 5 )           //!< Count of animations
#define ANIMATION_MS    ( 6000 )        //!< Duration of an animation before the next one
#if !defined(APP_LOGO_FIRST)
#  define APP_LOGO_FIRST  1
#  define APP_LOGO_AUTO   true
#else
#  define APP_LOGO_AUTO   false
#endif

//! Tags of the buttons
enum
{
  TAG_LOGO0 = 10,
};

static int32_t  Logo    = APP_LOGO_FIRST; //!< Current animation
static uint32_t Start   = 0;              //!< Start of the animation
static uint8_t  LastTag = 0;              //!< Tag touched at the previous frame
static bool     Auto    = APP_LOGO_AUTO;  //!< The animation changes by itself

//-----------------------------------------------------------------------------





//=============================================================================
// Smooth step from 0 to 1
//=============================================================================
static float Ease(float t)
{
  if (t < 0) return 0;
  if (t > 1) return 1;
  return t * t * (3.0f - 2.0f * t);
}


//=============================================================================
// Color of the color wheel at 'turns' turns
//=============================================================================
static uint32_t Hue(float turns)
{
  return RGB((int32_t)(127 + 127 * cosf(2.0f * PI_F * turns)), (int32_t)(127 + 127 * cosf(2.0f * PI_F * (turns - 0.33f))), (int32_t)(127 + 127 * cosf(2.0f * PI_F * (turns - 0.66f))));
}


//=============================================================================
// Outline of a square turned by 'angle'
//=============================================================================
static void Square(float centerX, float centerY, float half, float angle, float width, uint32_t rgb)
{
  float CornerX[4], CornerY[4];
  for (int32_t z = 0; z < 4; ++z)
  {
    const float CornerAngle = angle + z * PI_F / 2.0f + PI_F / 4.0f;
    CornerX[z] = centerX + half * 1.4142f * cosf(CornerAngle);
    CornerY[z] = centerY + half * 1.4142f * sinf(CornerAngle);
  }
  for (int32_t z = 0; z < 4; ++z) Line(CornerX[z], CornerY[z], CornerX[(z + 1) % 4], CornerY[(z + 1) % 4], width, rgb);
}


//=============================================================================
// Height above the ground (pixels) of a ball dropped from 'startHeight' at t = 0: free fall, then bounces of decreasing height
//=============================================================================
static float BounceHeight(float t, float startHeight, float restitution)
{
  const float Gravity = 900.0f;                           // Pixels per second squared
  const float FallTime = sqrtf(2.0f * startHeight / Gravity);
  if (t < FallTime) return startHeight - 0.5f * Gravity * t * t;
  t -= FallTime;
  float Speed = Gravity * FallTime * restitution;         // Speed after the first bounce
  for (int32_t Bounce = 0; Bounce < 8; ++Bounce)
  {
    const float Flight = 2.0f * Speed / Gravity;
    if (t < Flight) return Speed * t - 0.5f * Gravity * t * t;
    t -= Flight;
    Speed *= restitution;
  }
  return 0.0f;
}


//=============================================================================
// Animation 1: three bars slide in from the left, one after the other, then a text fades in
//=============================================================================
static void AnimateBars(float t, float centerX, float centerY)
{
  for (int32_t z = 0; z < 3; ++z)
  {
    const float Slide  = Ease((t - z * 0.3f) / 0.8f);
    const float Length = 260.0f * ((z == 1) ? 0.8f : 1.0f);
    Rect((int32_t)(centerX - 140 - (1.0f - Slide) * 500), (int32_t)(centerY - 90 + z * 70), (int32_t)(centerX - 140 + Length * Slide - (1.0f - Slide) * 500), (int32_t)(centerY - 90 + z * 70 + 46),
         Hue(0.1f + z * 0.2f));
  }
  CMDS(FT8XX_COLOR_A((uint8_t)(255.0f * Ease((t - 1.4f) / 1.0f))));
  CMDS(FT8XX_COLOR_RGB(255, 255, 255));
  Text((int16_t)centerX, (int16_t)(centerY + 150), 31, FT8XX_TEXT_OPT_CENTER, "FT8XX driver");
  CMDS(FT8XX_COLOR_A(255));
}


//=============================================================================
// Animation 2: twelve squares turning at different speeds
//=============================================================================
static void AnimateSquares(float t, float centerX, float centerY)
{
  for (int32_t z = 0; z < 12; ++z) Square(centerX, centerY, 20.0f + z * 14.0f, t * (0.4f + 0.12f * z) * (((z % 2) != 0) ? -1 : 1), 4, Hue(z / 12.0f + t * 0.1f));
}


//=============================================================================
// Animation 3: balls dropping and bouncing
//=============================================================================
static void AnimateBalls(float t, float centerX, float centerY)
{
  for (int32_t z = 0; z < 6; ++z)
  {
    const float BallTime = t - z * 0.25f;                 // Each ball drops 0.25 s after the previous one
    if (BallTime < 0) continue;
    Disc(centerX - 150 + z * 60, centerY + 100 - BounceHeight(BallTime, 260.0f, 0.55f), 22, Hue(z / 6.0f));
  }
  White();
  Text((int16_t)centerX, (int16_t)(centerY + 150), 31, FT8XX_TEXT_OPT_CENTER, "BOUNCE");
}


//=============================================================================
// Animation 4: 24 bars that follow a wave
//=============================================================================
static void AnimateGraph(float t, float centerX, float centerY)
{
  for (int32_t z = 0; z < 24; ++z)
  {
    const float Height = 20.0f + 110.0f * (0.5f + 0.5f * sinf(t * 3.0f + z * 0.4f)) * Ease(t / 1.0f);
    Rect((int32_t)(centerX - 288 + z * 24), (int32_t)(centerY + 120 - Height), (int32_t)(centerX - 288 + z * 24 + 18), (int32_t)(centerY + 120), Hue(z / 24.0f + t * 0.1f));
  }
}


//=============================================================================
// Draw the animation 'logo' at 't' seconds from its start
//=============================================================================
static void Animate(int32_t logo, float t)
{
  const float CenterX = SCREEN_W / 2.0f;
  const float CenterY = SCREEN_H / 2.0f - 20.0f;
  if (logo == 1) AnimateBars(t, CenterX, CenterY);
  else if (logo == 2) AnimateSquares(t, CenterX, CenterY);
  else if (logo == 3) AnimateBalls(t, CenterX, CenterY);
  else AnimateGraph(t, CenterX, CenterY);
}


//=============================================================================
// Draw the buttons of the animations
//=============================================================================
static void DrawMenu(void)
{
  static const char* const Names[LOGO_COUNT] = { "Chip logo", "Bars", "Squares", "Balls", "Graph" };
  White();
  BgColor(RGB(20, 50, 90));
  for (int32_t z = 0; z < LOGO_COUNT; ++z)
  {
    FgColor((z == Logo) ? RGB(220, 120, 20) : RGB(30, 90, 160));
    CMDS(FT8XX_TAG(TAG_LOGO0 + z));
    Button(30 + z * 150, 425, 140, 44, 28, FT8XX_OBJECT_OPT_3D, Names[z]);
  }
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppLogos", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  Start = millis();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Selection of the animation ----------------------
  const uint8_t Tag = TouchTag();
  if ((Tag != LastTag) && (Tag >= TAG_LOGO0) && (Tag < TAG_LOGO0 + LOGO_COUNT))
  {
    Logo  = Tag - TAG_LOGO0;
    Start = millis();
    Auto  = false;
    Note(60, FT8XX_SOUND_CLICK);
  }
  LastTag = Tag;
  if (Auto && (millis() - Start > ANIMATION_MS))
  {
    Logo  = Logo % (LOGO_COUNT - 1) + 1;
    Start = millis();
  }
  if (Logo == 0)                    // The chip logo, then the first drawn animation
  {
    PlayChipLogo();
    Logo  = 1;
    Start = millis();
    Auto  = APP_LOGO_AUTO;
  }

  FrameBegin(0, 0, 0);
  Gradient(0, 0, RGB(10, 10, 40), 0, SCREEN_H, RGB(0, 0, 0));
  Animate(Logo, (float)(millis() - Start) / 1000.0f);
  DrawMenu();
  FrameEnd();
  AppPoll();
}
