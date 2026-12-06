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
 * @file    AppGradient.ino
 * @brief   Application note AN_264 "FT_App_Gradient", adapted to the driver and to the 800x480 display
 * @details Linear gradients (CMD_GRADIENT) clipped by the scissor, with three panels:
 *            - left: a gradient whose axis goes from the center of the panel to the finger (the colors change along this axis),
 *            - middle: four horizontal bands whose colors change slowly,
 *            - right: a gradient rotating around the center of the panel, between two moving colors.
 *          Without touch the point of the left panel moves on its own.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F            ( 3.14159265f ) //!< Pi
#define PANEL_Y         ( 40 )          //!< Top of the panels
#define PANEL_H         ( 400 )         //!< Height of the panels
#define PANEL_W         ( 250 )         //!< Width of the left and middle panels
#define LEFT_X          ( 10 )          //!< Left of the left panel
#define MIDDLE_X        ( 280 )         //!< Left of the middle panel
#define RIGHT_X         ( 550 )         //!< Left of the right panel
#define RIGHT_W         ( 240 )         //!< Width of the right panel
#define BAND_COUNT      ( 4 )           //!< Count of the bands of the middle panel
#define BAND_H          ( 100 )         //!< Height of a band
#define GRADIENT_REACH  ( 240.0f )      //!< Distance from the center to the two points of the left gradient (more than the half diagonal of the panel, 236 pixels)

//-----------------------------------------------------------------------------





//=============================================================================
// Color of the color wheel at 'turns' turns
//=============================================================================
static uint32_t Hue(float turns)
{
  const float Red   = 0.5f + 0.5f * cosf(2.0f * PI_F * turns);
  const float Green = 0.5f + 0.5f * cosf(2.0f * PI_F * (turns - 1.0f / 3.0f));
  const float Blue  = 0.5f + 0.5f * cosf(2.0f * PI_F * (turns - 2.0f / 3.0f));
  return RGB((int32_t)(Red * 255), (int32_t)(Green * 255), (int32_t)(Blue * 255));
}


//=============================================================================
// Left panel: the second point of the gradient follows the finger
//=============================================================================
static void DrawLeftPanel(float time)
{
  int16_t TouchX, TouchY;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const int32_t PointX = Touched ? TouchX : (int32_t)(LEFT_X + PANEL_W / 2 + (PANEL_W / 2 - 10) * sinf(time));
  const int32_t PointY = Touched ? TouchY : (int32_t)(PANEL_Y + PANEL_H / 2 + (PANEL_H / 2 - 10) * cosf(time * 0.7f));

  // The gradient is drawn between the two lines perpendicular to its axis, through its two points: the two points are placed on each side of the center of the panel, on the axis that goes
  // from the center to the touch point
  const float CenterX = LEFT_X + PANEL_W / 2.0f;
  const float CenterY = PANEL_Y + PANEL_H / 2.0f;
  float AxisX = PointX - CenterX;
  float AxisY = PointY - CenterY;
  const float Length = sqrtf(AxisX * AxisX + AxisY * AxisY);
  if (Length < 1.0f)
  {
    AxisX = 1.0f;
    AxisY = 0.0f;
  }
  else
  {
    AxisX /= Length;
    AxisY /= Length;
  }
  CMDS(FT8XX_SCISSOR_XY(LEFT_X, PANEL_Y), FT8XX_SCISSOR_SIZE(PANEL_W, PANEL_H));
  Gradient((int16_t)(CenterX - GRADIENT_REACH * AxisX), (int16_t)(CenterY - GRADIENT_REACH * AxisY), RGB(0, 0, 160),
           (int16_t)(CenterX + GRADIENT_REACH * AxisX), (int16_t)(CenterY + GRADIENT_REACH * AxisY), RGB(255, 255, 0));
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  Disc(PointX, PointY, 8, RGB(255, 255, 255));
  White();
  Text(LEFT_X + PANEL_W / 2, 20, 27, FT8XX_TEXT_OPT_CENTER, Touched ? "touch point" : "(no touch: automatic)");
}


//=============================================================================
// Middle panel: four bands
//=============================================================================
static void DrawMiddlePanel(float time)
{
  for (int32_t z = 0; z < BAND_COUNT; ++z)
  {
    const int32_t BandY = PANEL_Y + z * BAND_H;
    CMDS(FT8XX_SCISSOR_XY(MIDDLE_X, BandY), FT8XX_SCISSOR_SIZE(PANEL_W, BAND_H));
    Gradient(MIDDLE_X, BandY, Hue(time * 0.05f + z * 0.12f), MIDDLE_X + PANEL_W, BandY, Hue(time * 0.05f + z * 0.12f + 0.4f));
  }
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  White();
  Text(MIDDLE_X + PANEL_W / 2, 20, 27, FT8XX_TEXT_OPT_CENTER, "4 bands");
}


//=============================================================================
// Right panel: rotating gradient
//=============================================================================
static void DrawRightPanel(float time)
{
  const int32_t CenterX = RIGHT_X + RIGHT_W / 2;
  const int32_t CenterY = PANEL_Y + PANEL_H / 2;
  const float Angle  = time * 0.8f;
  const float Radius = 190.0f;
  CMDS(FT8XX_SCISSOR_XY(RIGHT_X, PANEL_Y), FT8XX_SCISSOR_SIZE(RIGHT_W, PANEL_H));
  Gradient((int16_t)(CenterX + Radius * cosf(Angle)), (int16_t)(CenterY + Radius * sinf(Angle)), Hue(time * 0.1f),
           (int16_t)(CenterX - Radius * cosf(Angle)), (int16_t)(CenterY - Radius * sinf(Angle)), Hue(time * 0.1f + 0.5f));
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  White();
  Text(RIGHT_X + RIGHT_W / 2, 20, 27, FT8XX_TEXT_OPT_CENTER, "rotating");
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppGradient", false, false);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const float Time = (float)millis() / 1000.0f;
  FrameBegin(0, 0, 0);
  DrawLeftPanel(Time);
  DrawMiddlePanel(Time);
  DrawRightPanel(Time);
  FrameEnd();
  AppPoll();
}
