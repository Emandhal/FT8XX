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
 * 7) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppMeter.ino
 * @brief   Application note AN_286 "FT800_App_Meter", adapted to the driver and to the 800x480 display
 * @details A knob moved around its center with a rotary tracker (CMD_TRACK with a 1x1 area: REG_TRACKER reports the angle of the finger, 0 to 65535, 0 = straight down).
 *            Absolute dial (default): the knob follows the finger between a minimum and a maximum position, like a volume knob.
 *            Relative dial (-DAPP_METER_RELATIVE): the knob turns by the angle the finger travels, the level increases or decreases, whatever the starting point of the finger.
 *          The output is drawn on the right: ten concentric points, the outermost one dark, lightening toward the center (a glow); more points are shown as the level rises.
 *          A click is played when the knob is grabbed. The bitmaps of the original (knob, info screen, play button) are replaced by points and text. The touch is calibrated at the start.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F           ( 3.14159265f ) //!< Pi
#define KNOB_X         ( 200 )         //!< Center of the dial: X
#define KNOB_Y         ( 250 )         //!< Center of the dial: Y
#define KNOB_R         ( 140 )         //!< Radius of the track of the knob
#define OUT_X          ( 600 )         //!< Center of the output: X
#define OUT_Y          ( 250 )         //!< Center of the output: Y
#define TAG_KNOB       ( 1 )           //!< Tag of the dial
#define ANGLE_MIN      ( 45.0f )       //!< Minimum position of the knob (degrees from straight down, clockwise on the screen)
#define ANGLE_MAX      ( 315.0f )      //!< Maximum position of the knob
#define MARK_STEP      ( 15 )          //!< Angle between two marks of the track in degrees
#define OUTPUT_POINTS  ( 10 )          //!< Count of points of the output

static float    Level     = 0.0f;  //!< Level of the output, 0 to 1
static bool     Touching  = false; //!< The knob was grabbed at the previous frame
static uint16_t LastValue = 0;     //!< Value of the tracker at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Update the level from the tracker
//=============================================================================
static void UpdateLevel(void)
{
  uint8_t TrackTag = 0;
  const uint16_t Value = TrackerValue(&TrackTag);
  const bool Grabbed = (TrackTag == TAG_KNOB);
  if (Grabbed && (Touching == false))
  {
    AppCheck(FT8XX_AUDIO_SetMIDIsound(&Dev, 60, FT8XX_SOUND_CLICK), "SetMIDIsound");
    AppCheck(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
    LastValue = Value;
  }
#ifdef APP_METER_RELATIVE
  if (Grabbed && Touching)
  {
    const int16_t Delta = (int16_t)(Value - LastValue);     // Wraps at 65536: the shortest way around
    Level += (float)Delta / 65536.0f * 1.5f;
    LastValue = Value;
  }
#else
  if (Grabbed)
  {
    float Angle = (float)Value * 360.0f / 65536.0f;         // Degrees from straight down, clockwise
    if (Angle < ANGLE_MIN) Angle = ANGLE_MIN;               // Dead zone at the bottom: the closest limit
    else if (Angle > ANGLE_MAX) Angle = ANGLE_MAX;
    Level = (Angle - ANGLE_MIN) / (ANGLE_MAX - ANGLE_MIN);
  }
#endif
  Touching = Grabbed;
  if (Level < 0.0f) Level = 0.0f;
  if (Level > 1.0f) Level = 1.0f;
}


//=============================================================================
// Draw the dial, its marks and the knob
//=============================================================================
static void DrawDialKnob(void)
{
  // Position of the knob on the circle (0 = straight down, clockwise on the screen = toward the left first)
  const float Theta = (ANGLE_MIN + Level * (ANGLE_MAX - ANGLE_MIN)) * PI_F / 180.0f;
  const float PosX  = KNOB_X - KNOB_R * sinf(Theta);
  const float PosY  = KNOB_Y + KNOB_R * cosf(Theta);

  Disc(KNOB_X, KNOB_Y, KNOB_R + 36, RGB(40, 40, 60));
  Disc(KNOB_X, KNOB_Y, KNOB_R + 28, RGB(15, 15, 25));
  CMDS(FT8XX_TAG(TAG_KNOB));                                // The whole dial is the touch area of the tracker
  Disc(KNOB_X, KNOB_Y, KNOB_R + 36, RGB(25, 25, 40));
  CMDS(FT8XX_TAG(0));
  Track(KNOB_X, KNOB_Y, 1, 1, TAG_KNOB);
  for (int32_t Degrees = 0; Degrees <= 270; Degrees += MARK_STEP) // Marks of the track
  {
    const float Angle = (ANGLE_MIN + (float)Degrees) * PI_F / 180.0f;
    Line(KNOB_X - (KNOB_R + 14) * sinf(Angle), KNOB_Y + (KNOB_R + 14) * cosf(Angle), KNOB_X - (KNOB_R + 26) * sinf(Angle), KNOB_Y + (KNOB_R + 26) * cosf(Angle), 3.0f,
         ((float)Degrees / 270.0f <= Level) ? RGB(255, 180, 40) : RGB(90, 90, 110));
  }
  Disc(KNOB_X, KNOB_Y, 70, RGB(60, 60, 90));
  Disc(PosX, PosY, 26, RGB(255, 255, 255));
  Disc(PosX, PosY, 18, RGB(255, 180, 40));
}


//=============================================================================
// Draw the output: ten points, from the darkest (outermost) to the lightest (innermost)
//=============================================================================
static void DrawOutput(void)
{
  Disc(OUT_X, OUT_Y, 140, RGB(18, 18, 30));                 // Outline of the output
  CMDS(FT8XX_BLEND_FUNC(FT8XX_BLENDER_SRC_ALPHA, FT8XX_BLENDER_ONE));
  for (int32_t z = 0; z < OUTPUT_POINTS; ++z)
  {
    if (Level * (float)OUTPUT_POINTS <= (float)z) break;
    const int32_t Shade = 25 + z * 22;
    CMDS(FT8XX_COLOR_A(255), FT8XX_COLOR_RGB(Shade, Shade / 2, 0), FT8XX_POINT_SIZE((OUTPUT_POINTS - z) * 16 * 12), FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS), FT8XX_VERTEX2F(OUT_X * 16, OUT_Y * 16), FT8XX_END);
  }
  CMDS(FT8XX_BLEND_FUNC(FT8XX_BLENDER_SRC_ALPHA, FT8XX_BLENDER_ONE_MINUS_SRC_ALPHA), FT8XX_COLOR_A(255));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppMeter", true, true);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  UpdateLevel();

  FrameBegin(10, 10, 30);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER,
#ifdef APP_METER_RELATIVE
       "Relative dial"
#else
       "Absolute dial"
#endif
  );
  DrawDialKnob();
  DrawOutput();
  White();
  Text(OUT_X, 440, 31, FT8XX_TEXT_OPT_CENTER, "%d %%", (int)(Level * 100.0f + 0.5f));
  Text(KNOB_X, 440, 28, FT8XX_TEXT_OPT_CENTER, "Touch the dial and turn it");
  FrameEnd();
  AppPoll();
}
