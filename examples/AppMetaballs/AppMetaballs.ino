/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppMetaballs.ino
 * @brief   Application note AN_382 "FT_App_Metaballs", adapted to the driver and to the 800x480 display
 * @details 80 balls and three large fireballs drawn with POINTS and an additive blend (BLEND_FUNC(SRC_ALPHA, ONE)): where the balls overlap the colors add up and reach white,
 *          which gives the glow. Each ball moves on its own Lissajous path around an origin; the origin goes to the point touched on the screen (a slow move toward it), or follows a path
 *          of its own when nobody touches. The bitmaps of the original (round gradient sprite) are replaced by 5 stacked points of different sizes per ball (12 for a fireball).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define BALL_COUNT       ( 80 ) //!< Count of the balls
#define BALL_LAYERS      ( 5 )  //!< Count of the stacked points of a ball
#define FIREBALL_COUNT   ( 3 )  //!< Count of the fireballs
#define FIREBALL_LAYERS  ( 12 ) //!< Count of the stacked points of a fireball

//! A ball of the scene
struct Ball
{
  float AmplitudeX, AmplitudeY; //!< Amplitudes of the path in pixels
  float SpeedX, SpeedY;         //!< Angular speeds of the path in radians per second
  float PhaseX, PhaseY;         //!< Phases of the path in radians
  float Size;                   //!< Radius in pixels
  uint8_t Red, Green, Blue;     //!< Color
};

static Ball Balls[BALL_COUNT];          //!< The balls
static float OriginX = SCREEN_W / 2;    //!< Origin of the balls: X
static float OriginY = SCREEN_H / 2;    //!< Origin of the balls: Y

//-----------------------------------------------------------------------------





//=============================================================================
// Add a point of a glow in the display list (inside BEGIN(POINTS))
//=============================================================================
static void Glow(float x, float y, float radius, uint8_t red, uint8_t green, uint8_t blue)
{
  // The display list has 8 KB (2048 commands): 3 commands per point, one BEGIN for all the points
  CMDS(FT8XX_COLOR_RGB(red, green, blue), FT8XX_POINT_SIZE((int32_t)(radius * 16.0f)), FT8XX_VERTEX2F((int32_t)(x * 16.0f), (int32_t)(y * 16.0f)));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppMetaballs", false, false);
  randomSeed(analogRead(A0));
  for (int32_t z = 0; z < BALL_COUNT; ++z)
  {
    Balls[z].AmplitudeX = 40.0f + (float)random(0, 260);
    Balls[z].AmplitudeY = 30.0f + (float)random(0, 160);
    Balls[z].SpeedX     = 0.4f + (float)random(0, 100) / 60.0f;
    Balls[z].SpeedY     = 0.4f + (float)random(0, 100) / 60.0f;
    Balls[z].PhaseX     = (float)random(0, 628) / 100.0f;
    Balls[z].PhaseY     = (float)random(0, 628) / 100.0f;
    Balls[z].Size       = 14.0f + (float)random(0, 22);
    Balls[z].Red        = (uint8_t)random(150, 256);
    Balls[z].Green      = (uint8_t)random(40, 140);
    Balls[z].Blue       = (uint8_t)random(0, 40);
  }
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const float Time = (float)millis() / 1000.0f;

  //--- Move the origin ---------------------------------
  int16_t TouchX, TouchY;
  float TargetX = SCREEN_W / 2 + 200.0f * sinf(Time * 0.35f);
  float TargetY = SCREEN_H / 2 + 100.0f * cosf(Time * 0.5f);
  if (TouchPoint(&TouchX, &TouchY))
  {
    TargetX = TouchX;
    TargetY = TouchY;
  }
  OriginX += (TargetX - OriginX) * 0.08f;
  OriginY += (TargetY - OriginY) * 0.08f;

  FrameBegin(0, 0, 0);
  CMDS(FT8XX_BLEND_FUNC(FT8XX_BLENDER_SRC_ALPHA, FT8XX_BLENDER_ONE), FT8XX_COLOR_A(255), FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS)); // Additive blending

  //--- Three large fireballs in the background ---------
  for (int32_t z = 0; z < FIREBALL_COUNT; ++z)
  {
    const float FireX = SCREEN_W * (0.2f + 0.3f * z) + 60.0f * sinf(Time * (0.3f + 0.1f * z));
    const float FireY = SCREEN_H / 2 + 80.0f * cosf(Time * (0.4f + 0.13f * z));
    for (int32_t Layer = 0; Layer < FIREBALL_LAYERS; ++Layer)                                                            // Stacked points: the colors add up toward the center
      Glow(FireX, FireY, 150.0f * (1.0f - Layer / (float)FIREBALL_LAYERS), 12, 5, 1);
  }

  //--- Balls -------------------------------------------
  for (int32_t z = 0; z < BALL_COUNT; ++z)
  {
    const Ball& CurrBall = Balls[z];
    const float PosX = OriginX + CurrBall.AmplitudeX * sinf(Time * CurrBall.SpeedX + CurrBall.PhaseX);
    const float PosY = OriginY + CurrBall.AmplitudeY * sinf(Time * CurrBall.SpeedY + CurrBall.PhaseY);
    for (int32_t Layer = 0; Layer < BALL_LAYERS; ++Layer)                                                                // Stacked points: halo, then core
      Glow(PosX, PosY, CurrBall.Size * (1.0f - Layer / (float)BALL_LAYERS), CurrBall.Red / 10, CurrBall.Green / 10, CurrBall.Blue / 10);
  }
  CMDS(FT8XX_END, FT8XX_BLEND_FUNC(FT8XX_BLENDER_SRC_ALPHA, FT8XX_BLENDER_ONE_MINUS_SRC_ALPHA), FT8XX_COLOR_A(255));
  White();
  Text(SCREEN_W / 2, 20, 26, FT8XX_TEXT_OPT_CENTER, "Metaballs: touch to move the origin");
  FrameEnd();
  AppPoll();
}
