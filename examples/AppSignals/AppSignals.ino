/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the peaks.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppSignals.ino
 * @brief   Application note AN_268 "FT_App_Signals", adapted to the driver and to the 800x480 display
 * @details An oscilloscope-like trace: sine, sawtooth, triangle and electrocardiogram signals computed by the sketch and drawn as a line strip that sweeps the screen from left to right
 *          (the trace is cut by a gap in front of the writing point). A sound is played (synthesizer, harp) each time the signal reaches its peak.
 *          Menu on the right (tags of the touch engine): rate + / rate - (1 to 6 pixels per sample) and the choice of the signal. The menu slides out of the screen after 4 s without touch
 *          and comes back when the screen is touched. The touch is not calibrated: the tags give the touched object whatever the matrix is.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F             ( 3.14159265f ) //!< Pi
#define ZERO_Y           ( 240 )         //!< Zero line
#define POINTS_MAX       ( SCREEN_W )    //!< Count of points of the trace
#define SINE_PERIOD      ( 64u )         //!< Count of samples of a period of the sine, sawtooth and triangle
#define ECG_PERIOD       ( 120u )        //!< Count of samples of a heart beat
#define SAMPLES_FRAME    ( 4 )           //!< Count of new samples per frame
#define RATE_MAX         ( 6 )           //!< Maximum count of pixels per sample
#define MENU_HIDE_MS     ( 4000 )        //!< Time without touch before the menu slides out
#define MENU_HIDDEN      ( 130 )         //!< Position of the menu out of the screen
#define BEEP_PERIOD_MS   ( 150 )         //!< Minimum time between two sounds
#define VERTEX_COUNT     ( 100 )         //!< Count of vertices of a call of FT8XX_CMD_SendCommands()

//! Tags
enum
{
  TAG_RATE_UP   = 1,
  TAG_RATE_DOWN = 2,
  TAG_SINE      = 3,
  TAG_SAW       = 4,
  TAG_TRIANGLE  = 5,
  TAG_ECG       = 6,
};

static int16_t  Samples[POINTS_MAX];    //!< The trace
static int32_t  Rate        = 2;        //!< Pixels per sample
static uint8_t  Wave        = TAG_SINE; //!< Signal shown
static uint32_t Count       = 0;        //!< Index of the next sample of the signal
static int32_t  WriteIndex  = 0;        //!< Where the trace is written
static uint32_t LastTouchMs = 0;        //!< Time of the last touch
static uint32_t LastSoundMs = 0;        //!< Time of the last sound
static uint32_t MenuX       = 0;        //!< Offset of the menu: 0 = shown
static uint8_t  LastTag     = 0;        //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Gaussian pulse centered on 'mu', of width 'sigma'
//=============================================================================
static float Gauss(float t, float mu, float sigma)
{
  const float Distance = (t - mu) / sigma;
  return expf(-Distance * Distance);
}


//=============================================================================
// Value of the signal for the sample 'index', in pixels (positive = up)
//=============================================================================
static int16_t Signal(uint8_t wave, uint32_t index)
{
  const float Phase = (float)(index % SINE_PERIOD) / (float)SINE_PERIOD;
  switch (wave)
  {
    case TAG_SINE:     return (int16_t)(100.0f * sinf(2.0f * PI_F * Phase));
    case TAG_SAW:      return (int16_t)(100.0f * (2.0f * Phase - 1.0f));
    case TAG_TRIANGLE: return (int16_t)(100.0f * ((Phase < 0.5f) ? 4.0f * Phase - 1.0f : 3.0f - 4.0f * Phase));
    default:           // ECG: P wave, QRS complex, T wave
    {
      const float Beat = (float)(index % ECG_PERIOD);
      return (int16_t)(130.0f * (0.15f * Gauss(Beat, 20, 4) - 0.15f * Gauss(Beat, 44, 1.5f) + 1.0f * Gauss(Beat, 48, 1.5f) - 0.25f * Gauss(Beat, 52, 1.5f) + 0.3f * Gauss(Beat, 80, 7)));
    }
  }
}


//=============================================================================
// Count of points of the trace at the current rate
//=============================================================================
static int32_t PointsCount(void)
{
  return POINTS_MAX / Rate;
}


//=============================================================================
// Erase the trace
//=============================================================================
static void ClearTrace(void)
{
  for (int32_t z = 0; z < POINTS_MAX; ++z) Samples[z] = 0;
  WriteIndex = 0;
}


//=============================================================================
// Line strip through the samples 'first' to 'last'-1
//=============================================================================
static void Trace(int32_t first, int32_t last)
{
  if (last - first < 2) return;
  CMDS(FT8XX_BEGIN(FT8XX_PRIM_OP_LINE_STRIP));
  uint32_t Buffer[VERTEX_COUNT];
  int32_t Vertices = 0;
  for (int32_t z = first; z < last; ++z)
  {
    Buffer[Vertices++] = FT8XX_VERTEX2F(z * Rate * 16, (ZERO_Y - Samples[z]) * 16);
    if (Vertices == VERTEX_COUNT)
    {
      Cmds(Buffer, Vertices);
      Vertices = 0;
    }
  }
  if (Vertices != 0) Cmds(Buffer, (size_t)Vertices);
  CMDS(FT8XX_END);
}


//=============================================================================
// Sound of a peak
//=============================================================================
static void Beep(void)
{
  AppCheck(FT8XX_AUDIO_SetMIDIsound(&Dev, 84, FT8XX_SOUND_HARP), "SetMIDIsound");
  AppCheck(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}


//=============================================================================
// Touch: the menu is shown while the screen is touched and after, the tag of the touched button is acted upon once
//=============================================================================
static void ProcessTouch(void)
{
  int16_t TouchX, TouchY;
  if (TouchPoint(&TouchX, &TouchY)) LastTouchMs = millis();
  const uint8_t Tag = TouchTag();
  if ((Tag != LastTag) && (Tag != 0) && (MenuX == 0))
  {
    if ((Tag == TAG_RATE_UP) && (Rate > 1))
    {
      --Rate;
      ClearTrace();
    }
    else if ((Tag == TAG_RATE_DOWN) && (Rate < RATE_MAX))
    {
      ++Rate;
      ClearTrace();
    }
    else if ((Tag >= TAG_SINE) && (Tag <= TAG_ECG))
    {
      Wave  = Tag;
      Count = 0;
      ClearTrace();
    }
  }
  LastTag = Tag;
  if (millis() - LastTouchMs < MENU_HIDE_MS)           // Slides in
  {
    if (MenuX > 0) MenuX = (MenuX > 40) ? MenuX - 40 : 0;
  }
  else if (MenuX < MENU_HIDDEN) MenuX += 4;            // Slides out
}


//=============================================================================
// New samples at the writing point
//=============================================================================
static void NewSamples(void)
{
  for (int32_t z = 0; z < SAMPLES_FRAME; ++z)
  {
    const int16_t Value    = Signal(Wave, Count);
    const int16_t Previous = Signal(Wave, Count - 1);
    Samples[WriteIndex] = Value;
    const bool Peak = (Wave != TAG_ECG) ? ((Value >= 99) && (Previous < 99)) : ((Value >= 120) && (Previous < 120)); // The peak value is reached
    if (Peak && (millis() - LastSoundMs > BEEP_PERIOD_MS))
    {
      Beep();
      LastSoundMs = millis();
    }
    ++Count;
    if (++WriteIndex >= PointsCount()) WriteIndex = 0;
  }
}


//=============================================================================
// Gradient background (darker at the top and bottom edges) and grid
//=============================================================================
static void DrawBackground(void)
{
  Gradient(0, 0, RGB(0, 40, 60), 0, SCREEN_H / 2, RGB(0, 110, 130));
  CMDS(FT8XX_SCISSOR_XY(0, SCREEN_H / 2), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H / 2));
  Gradient(0, SCREEN_H / 2, RGB(0, 110, 130), 0, SCREEN_H, RGB(0, 40, 60));
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  for (int32_t PosX = 0; PosX < SCREEN_W; PosX += 100) Line((float)PosX, 0, (float)PosX, (float)SCREEN_H, 1.0f, RGB(0, 140, 160));
  for (int32_t PosY = 40; PosY < SCREEN_H; PosY += 100) Line(0, (float)PosY, (float)SCREEN_W, (float)PosY, 1.0f, RGB(0, 140, 160));
  Line(0, ZERO_Y, SCREEN_W, ZERO_Y, 1.5f, RGB(120, 220, 220));
}


//=============================================================================
// The trace and the gap in front of the writing point
//=============================================================================
static void DrawTrace(void)
{
  CMDS(FT8XX_COLOR_RGB(80, 255, 80), FT8XX_LINE_WIDTH(24));
  const int32_t Gap = 10 / Rate + 2;
  const int32_t Points = PointsCount();
  Trace(0, WriteIndex);
  Trace((WriteIndex + Gap < Points) ? WriteIndex + Gap : Points, Points);
  Disc((float)(WriteIndex * Rate), (float)(ZERO_Y - Samples[(WriteIndex > 0) ? WriteIndex - 1 : 0]), 5, RGB(255, 255, 255));
}


//=============================================================================
// Menu on the right
//=============================================================================
static void DrawMenu(void)
{
  if (MenuX >= MENU_HIDDEN) return;
  const int32_t PosX = SCREEN_W - 120 + (int32_t)MenuX;
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  CMDS(FT8XX_TAG(TAG_RATE_UP));
  Button(PosX, 40, 110, 50, 28, FT8XX_OBJECT_OPT_3D, "Rate +");
  CMDS(FT8XX_TAG(TAG_RATE_DOWN));
  Button(PosX, 100, 110, 50, 28, FT8XX_OBJECT_OPT_3D, "Rate -");
  CMDS(FT8XX_TAG(TAG_SINE));
  Button(PosX, 180, 110, 50, 28, FT8XX_OBJECT_OPT_3D, "Sine");
  CMDS(FT8XX_TAG(TAG_SAW));
  Button(PosX, 240, 110, 50, 28, FT8XX_OBJECT_OPT_3D, "Sawtooth");
  CMDS(FT8XX_TAG(TAG_TRIANGLE));
  Button(PosX, 300, 110, 50, 28, FT8XX_OBJECT_OPT_3D, "Triangle");
  CMDS(FT8XX_TAG(TAG_ECG));
  Button(PosX, 360, 110, 50, 28, FT8XX_OBJECT_OPT_3D, "ECG");
  CMDS(FT8XX_TAG(0));
  White();
  Text(PosX + 55, 20, 26, FT8XX_TEXT_OPT_CENTER, "%d px/sample", (int)Rate);
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppSignals", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  ClearTrace();
  LastTouchMs = millis();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  ProcessTouch();
  NewSamples();

  FrameBegin(0, 0, 0);
  DrawBackground();
  DrawTrace();
  DrawMenu();
  FrameEnd();
  AppPoll();
}
