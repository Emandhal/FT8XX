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
 * @file    AppClocks.ino
 * @brief   Application notes AN_261 "FT_App_Clocks" and AN_262 "FT_App_FtClocks", adapted to the driver and to the 800x480 display
 * @details Analog clocks drawn by the co-processor (CMD_CLOCK) in the styles of the options of the command (3D, flat, no ticks, no hands...), with the time of the sketch (the compile
 *          time at the start, then the millisecond counter) and the time as digits. The original loads bitmaps (backgrounds, logos, hands) from the flash of the MCU: they are not used here.
 *          Top row: four clocks with the options 3D, FLAT, NOTICKS and NOBACK|NOTICKS. Bottom: a big clock with the hours, minutes and seconds in digits, and the milliseconds of the second hand.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define MS_PER_DAY       ( 24UL * 3600UL * 1000UL ) //!< Milliseconds in a day
#define CLOCK_COUNT      ( 4 )                      //!< Count of the clocks of the top row

static uint32_t StartMs;     //!< Millisecond counter at the time StartTimeMs
static uint32_t StartTimeMs; //!< Time of day of the start in milliseconds

//-----------------------------------------------------------------------------





//=============================================================================
// Time of day of the compilation in milliseconds (__TIME__ = "HH:MM:SS")
//=============================================================================
static uint32_t CompileTimeMs(void)
{
  const char* pTime = __TIME__;
  const uint32_t Hours   = (uint32_t)(pTime[0] - '0') * 10u + (pTime[1] - '0');
  const uint32_t Minutes = (uint32_t)(pTime[3] - '0') * 10u + (pTime[4] - '0');
  const uint32_t Seconds = (uint32_t)(pTime[6] - '0') * 10u + (pTime[7] - '0');
  return (Hours * 3600u + Minutes * 60u + Seconds) * 1000u;
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppClocks", false, false);
  StartMs     = millis();
  StartTimeMs = CompileTimeMs();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const uint32_t Now = (StartTimeMs + (millis() - StartMs)) % MS_PER_DAY;
  const uint16_t Hours        = (uint16_t)(Now / 3600000UL);
  const uint16_t Minutes      = (uint16_t)(Now / 60000UL % 60);
  const uint16_t Seconds      = (uint16_t)(Now / 1000UL % 60);
  const uint16_t Milliseconds = (uint16_t)(Now % 1000UL);

  FrameBegin(20, 30, 50);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "Clocks (CMD_CLOCK)");

  //--- Top row: the options of the command -------------
  static const uint16_t Options[CLOCK_COUNT]     = { FT8XX_OBJECT_OPT_3D, FT8XX_OBJECT_OPT_FLAT, FT8XX_OPT_NOTICKS, FT8XX_OPT_NOBACK | FT8XX_OPT_NOTICKS };
  static const char* const Names[CLOCK_COUNT]    = { "3D", "FLAT", "NOTICKS", "NOBACK|NOTICKS" };
  static const uint32_t Backgrounds[CLOCK_COUNT] = { RGB(10, 20, 80), RGB(80, 20, 20), RGB(20, 80, 20), RGB(60, 60, 60) };
  for (int32_t z = 0; z < CLOCK_COUNT; ++z)
  {
    const int32_t CenterX = 100 + z * 200;
    const int32_t CenterY = 130;
    BgColor(Backgrounds[z]);
    FgColor(RGB(255, 255, 255));
    Clock(CenterX, CenterY, 80, Options[z], Hours, Minutes, Seconds, Milliseconds);
    White();
    Text(CenterX, CenterY + 100, 26, FT8XX_TEXT_OPT_CENTER, "%s", Names[z]);
  }

  //--- Bottom: the big clock and the digits ------------
  BgColor(RGB(30, 30, 100));
  Clock(220, 355, 110, FT8XX_OBJECT_OPT_3D, Hours, Minutes, Seconds, Milliseconds);
  White();
  Text(560, 330, 31, FT8XX_TEXT_OPT_CENTER, "%02u:%02u:%02u", Hours, Minutes, Seconds);
  Text(560, 390, 28, FT8XX_TEXT_OPT_CENTER, "%03u ms", Milliseconds);
  Text(560, 440, 26, FT8XX_TEXT_OPT_CENTER, "start: " __TIME__ " (compile time)");
  FrameEnd();
  AppPoll();
}
