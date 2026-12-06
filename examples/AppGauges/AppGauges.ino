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
 * @file    AppGauges.ino
 * @brief   Application note AN_263 "FT_App_Gauges", adapted to the driver and to the 800x480 display
 * @details Two analogue gauges built with lines and rectangles (not with CMD_GAUGE): scale marks green from 0 to 60, yellow from 60 to 80 and red from 80 to 90, a needle, and the same value
 *          as a number under each gauge.
 *            - the left gauge shows a random value that moves smoothly,
 *            - the right gauge shows the pressure of the finger on the resistive touch screen (REG_TOUCH_RZ: the harder the press, the higher the value).
 *          The custom 2-digit font of the original (compressed bitmap loaded with CMD_INFLATE) is replaced by the ROM font 31 of the chip.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F             ( 3.14159265f ) //!< Pi
#define GAUGE_MAX        ( 90 )          //!< End of the scale
#define GAUGE_R          ( 150 )         //!< Radius of the gauges
#define GAUGE_Y          ( 230 )         //!< Center of the gauges
#define TOUCH_THRESHOLD  ( 1200 )        //!< Resistance of the lightest press that moves the gauge
#define TARGET_PERIOD    ( 1200 )        //!< Period of the random targets in milliseconds

static const int32_t GaugeX[2] = { 210, 590 }; //!< Centers of the two gauges

//-----------------------------------------------------------------------------





//=============================================================================
// Angle of a value in radians: 135 deg (bottom left) to 405 deg (bottom right), clockwise on the screen
//=============================================================================
static float Angle(float value)
{
  return (135.0f + 270.0f * value / GAUGE_MAX) * PI_F / 180.0f;
}


//=============================================================================
// Draw a gauge with its needle, its value and its title
//=============================================================================
static void DrawGauge(int32_t centerX, int32_t centerY, float value, const char* title)
{
  Disc(centerX, centerY, GAUGE_R + 22, RGB(30, 30, 30));
  Disc(centerX, centerY, GAUGE_R + 14, RGB(0, 0, 0));

  //--- Scale marks, long every 10 ----------------------
  for (int32_t Mark = 0; Mark <= GAUGE_MAX; Mark += 2)
  {
    const float MarkAngle = Angle((float)Mark);
    const float Cos = cosf(MarkAngle);
    const float Sin = sinf(MarkAngle);
    const float Radius0 = (Mark % 10 == 0) ? GAUGE_R - 34 : GAUGE_R - 20;
    const float Radius1 = (float)GAUGE_R;
    const uint32_t Color = (Mark < 60) ? RGB(0, 220, 0) : (Mark < 80) ? RGB(240, 220, 0) : RGB(240, 0, 0);
    Line(centerX + Radius0 * Cos, centerY + Radius0 * Sin, centerX + Radius1 * Cos, centerY + Radius1 * Sin, (Mark % 10 == 0) ? 5.0f : 2.5f, Color);
  }

  //--- Numbers of the scale ----------------------------
  for (int32_t Mark = 0; Mark <= GAUGE_MAX; Mark += 10)
  {
    const float MarkAngle = Angle((float)Mark);
    White();
    Text((int16_t)(centerX + (GAUGE_R - 58) * cosf(MarkAngle)), (int16_t)(centerY + (GAUGE_R - 58) * sinf(MarkAngle)), 26, FT8XX_TEXT_OPT_CENTER, "%d", (int)Mark);
  }

  //--- Needle ------------------------------------------
  const float NeedleAngle = Angle((value < 0) ? 0 : ((value > GAUGE_MAX) ? GAUGE_MAX : value));
  Line(centerX, centerY, centerX + (GAUGE_R - 30) * cosf(NeedleAngle), centerY + (GAUGE_R - 30) * sinf(NeedleAngle), 6.0f, RGB(255, 255, 255));
  Disc(centerX, centerY, 12, RGB(200, 200, 200));
  White();

  //--- Numeric display and title -----------------------
  Rect(centerX - 60, centerY + GAUGE_R + 28, centerX + 60, centerY + GAUGE_R + 86, RGB(25, 25, 25));
  White();
  Number(centerX, centerY + GAUGE_R + 57, 31, FT8XX_NUMBER_OPT_CENTER, (int32_t)(value + 0.5f));
  Text(centerX, centerY - GAUGE_R - 38, 29, FT8XX_TEXT_OPT_CENTER, "%s", title);
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppGauges", false, false);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  static float RandomValue = 40.0f;
  static float Target      = 40.0f;
  static float Pressure    = 0.0f;
  static uint32_t LastTargetMs = 0;

  //--- Smooth move toward a new random value -----------
  if (millis() - LastTargetMs > TARGET_PERIOD)
  {
    Target = (float)random(0, GAUGE_MAX + 1);
    LastTargetMs = millis();
  }
  RandomValue += (Target - RandomValue) * 0.08f;

  //--- Pressure of the finger --------------------------
  const uint16_t Resistance = TouchPressure(); // 32767 = no touch
  const float Press = (Resistance < TOUCH_THRESHOLD) ? (float)(TOUCH_THRESHOLD - Resistance) * GAUGE_MAX / 1000.0f : 0.0f; // The resistance of the touch falls when the finger presses harder
  Pressure += (Press - Pressure) * 0.3f;

  FrameBegin(55, 55, 55);
  DrawGauge(GaugeX[0], GAUGE_Y, RandomValue, "Random");
  DrawGauge(GaugeX[1], GAUGE_Y, Pressure, "Touch pressure");
  FrameEnd();
  AppPoll();
}
