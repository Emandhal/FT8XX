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
 * @file    AppGraph.ino
 * @brief   Application note AN_335 "FT801_Graph_Application", adapted to the driver, to the 800x480 display and to a resistive touch screen
 * @details A power graph over a day (1440 samples, one per minute, kW) with a grid and labels. The original zooms with two fingers (multi-touch of the FT801: capacitive touch, up to
 *          5 points). The RVT50 panel is resistive and detects ONE touch point, so here:
 *            - drag the graph left or right to move the visible window,
 *            - the buttons "Zoom +" and "Zoom -" halve or double the visible time span (from 24 h down to 1 h 30), the button "Full" shows the whole day.
 *          The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define SAMPLE_COUNT  ( 1440 )  //!< One day, one sample per minute
#define SPAN_MIN      ( 90.0f ) //!< Minimum visible time span in minutes
#define PLOT_X0       ( 90 )    //!< Plot area: left
#define PLOT_X1       ( 780 )   //!< Plot area: right
#define PLOT_Y0       ( 60 )    //!< Plot area: top
#define PLOT_Y1       ( 380 )   //!< Plot area: bottom
#define KW_MAX        ( 4.0f )  //!< Top of the scale in kW
#define CURVE_STEP    ( 3 )     //!< Horizontal step of the curve in pixels
#define VERTEX_COUNT  ( 100 )   //!< Count of vertices of a call of FT8XX_CMD_SendCommands()

//! Tags
enum
{
  TAG_GRAPH    = 1,
  TAG_ZOOM_IN  = 2,
  TAG_ZOOM_OUT = 3,
  TAG_FULL     = 4,
};

static float   Start   = 0.0f;                //!< Start of the visible window in minutes
static float   Span    = (float)SAMPLE_COUNT; //!< Width of the visible window in minutes
static int16_t LastX   = FT8XX_NO_TOUCH;      //!< Position of the finger at the previous frame
static uint8_t LastTag = 0;                   //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Pseudo random number of 'n' from 0 to 1, always the same for the same 'n'
//=============================================================================
static float Hash(uint32_t n)
{
  n = n * 2654435761u;
  n ^= n >> 15;
  n *= 2246822519u;
  n ^= n >> 13;
  return (float)(n & 0xFFFFu) / 65535.0f;
}


//=============================================================================
// Deterministic "power" curve: a base load, a morning peak, an evening peak, and a few spikes
//=============================================================================
static float Power(float minute)
{
  const uint32_t Index = (uint32_t)minute;
  const float Fraction = minute - (float)Index;
  float Values[2] = { 0.0f, 0.0f };
  for (int32_t z = 0; z < 2; ++z)
  {
    const uint32_t Sample = (Index + (uint32_t)z) % SAMPLE_COUNT;
    const float Hour = (float)Sample / 60.0f;
    float Value = 0.5f + 0.25f * Hash(Sample / 5u)                          // Base load with a slow noise
                + 1.4f * expf(-(Hour - 7.5f) * (Hour - 7.5f) / 1.5f)        // Morning peak
                + 1.9f * expf(-(Hour - 19.5f) * (Hour - 19.5f) / 3.0f)      // Evening peak
                + 0.35f * Hash(Sample * 7u);                                // Fast noise
    if (Hash(Sample / 9u + 1000u) > 0.93f) Value += 1.2f;                   // Spikes (an appliance)
    Values[z] = Value;
  }
  return Values[0] + (Values[1] - Values[0]) * Fraction;
}


//=============================================================================
// Keep the visible window inside the day
//=============================================================================
static void ClampWindow(void)
{
  if (Span > SAMPLE_COUNT) Span = SAMPLE_COUNT;
  if (Span < SPAN_MIN) Span = SPAN_MIN;
  if (Start < 0.0f) Start = 0.0f;
  if (Start + Span > SAMPLE_COUNT) Start = SAMPLE_COUNT - Span;
}


//=============================================================================
// Touch: a drag in the plot area moves the window, the tags of the buttons zoom
//=============================================================================
static void ProcessTouch(void)
{
  int16_t TouchX, TouchY;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const uint8_t Tag = TouchTag();
  if (Touched && (Tag == TAG_GRAPH))
  {
    if (LastX != FT8XX_NO_TOUCH) Start -= (float)(TouchX - LastX) * Span / (float)(PLOT_X1 - PLOT_X0);
    LastX = TouchX;
  }
  else LastX = FT8XX_NO_TOUCH;
  if (Tag != LastTag)
  {
    const float Centre = Start + Span / 2.0f;
    if (Tag == TAG_ZOOM_IN)
    {
      Span /= 2.0f;
      Start = Centre - Span / 2.0f;
    }
    else if (Tag == TAG_ZOOM_OUT)
    {
      Span *= 2.0f;
      Start = Centre - Span / 2.0f;
    }
    else if (Tag == TAG_FULL)
    {
      Span  = SAMPLE_COUNT;
      Start = 0.0f;
    }
    LastTag = Tag;
  }
  ClampWindow();
}


//=============================================================================
// Grid and labels: horizontal lines every 1 kW, vertical lines every "Step" minutes (the step follows the span)
//=============================================================================
static void DrawGrid(void)
{
  Rect(PLOT_X0, PLOT_Y0, PLOT_X1, PLOT_Y1, RGB(5, 10, 20));
  for (int32_t Kilowatt = 0; Kilowatt <= 4; ++Kilowatt)
  {
    const float PosY = PLOT_Y1 - (PLOT_Y1 - PLOT_Y0) * (float)Kilowatt / KW_MAX;
    Line(PLOT_X0, PosY, PLOT_X1, PosY, 1.0f, RGB(60, 70, 90));
    White();
    Text(PLOT_X0 - 10, (int16_t)PosY, 26, FT8XX_TEXT_OPT_CENTERY | FT8XX_TEXT_OPT_RIGHTX, "%d", (int)Kilowatt);
  }
  const int32_t Step = (Span > 720) ? 240 : (Span > 360) ? 120 : (Span > 180) ? 60 : 30; // Minutes between two vertical lines
  for (int32_t Minute = ((int32_t)Start / Step) * Step; Minute <= (int32_t)(Start + Span) + Step; Minute += Step)
  {
    const float PosX = PLOT_X0 + (float)(PLOT_X1 - PLOT_X0) * ((float)Minute - Start) / Span;
    if ((PosX < PLOT_X0) || (PosX > PLOT_X1)) continue;
    Line(PosX, PLOT_Y0, PosX, PLOT_Y1, 1.0f, RGB(60, 70, 90));
    White();
    Text((int16_t)PosX, PLOT_Y1 + 18, 26, FT8XX_TEXT_OPT_CENTER, "%d:%02d", (int)(Minute / 60), (int)(Minute % 60));
  }
}


//=============================================================================
// The curve, a point every CURVE_STEP pixels, inside the plot area
//=============================================================================
static void DrawCurve(void)
{
  CMDS(FT8XX_SCISSOR_XY(PLOT_X0, PLOT_Y0), FT8XX_SCISSOR_SIZE(PLOT_X1 - PLOT_X0, PLOT_Y1 - PLOT_Y0));
  CMDS(FT8XX_COLOR_RGB(255, 190, 40), FT8XX_LINE_WIDTH(28), FT8XX_BEGIN(FT8XX_PRIM_OP_LINE_STRIP));
  uint32_t Buffer[VERTEX_COUNT];
  int32_t Count = 0;
  for (int32_t PosX = PLOT_X0; PosX <= PLOT_X1; PosX += CURVE_STEP)
  {
    const float Minute = Start + Span * (float)(PosX - PLOT_X0) / (float)(PLOT_X1 - PLOT_X0);
    const float PosY = PLOT_Y1 - (PLOT_Y1 - PLOT_Y0) * Power(Minute) / KW_MAX;
    Buffer[Count++] = FT8XX_VERTEX2F(PosX * 16, (int32_t)(PosY * 16.0f));
    if (Count == VERTEX_COUNT)
    {
      Cmds(Buffer, Count);
      Count = 0;
    }
  }
  if (Count != 0) Cmds(Buffer, (size_t)Count);
  CMDS(FT8XX_END, FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
}


//=============================================================================
// Touch area of the graph (invisible: alpha 0), buttons and span of the window
//=============================================================================
static void DrawControls(void)
{
  CMDS(FT8XX_TAG(TAG_GRAPH), FT8XX_COLOR_A(0));
  Rect(PLOT_X0, PLOT_Y0, PLOT_X1, PLOT_Y1, RGB(0, 0, 0));
  CMDS(FT8XX_COLOR_A(255));
  White();
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  CMDS(FT8XX_TAG(TAG_ZOOM_IN));
  Button(PLOT_X0, 420, 150, 50, 29, FT8XX_OBJECT_OPT_3D, "Zoom +");
  CMDS(FT8XX_TAG(TAG_ZOOM_OUT));
  Button(PLOT_X0 + 170, 420, 150, 50, 29, FT8XX_OBJECT_OPT_3D, "Zoom -");
  CMDS(FT8XX_TAG(TAG_FULL));
  Button(PLOT_X0 + 340, 420, 150, 50, 29, FT8XX_OBJECT_OPT_3D, "Full");
  CMDS(FT8XX_TAG(0));
  White();
  Text(PLOT_X1, 445, 27, FT8XX_TEXT_OPT_CENTERY | FT8XX_TEXT_OPT_RIGHTX, "window %d h %02d", (int)(Span / 60.0f), (int)Span % 60);
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppGraph", false, true);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  ProcessTouch();

  FrameBegin(15, 20, 30);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "Power graph (kW over the day)");
  DrawGrid();
  DrawCurve();
  DrawControls();
  FrameEnd();
  AppPoll();
}
