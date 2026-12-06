/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the clicks and the door alarm.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppRefrigerator.ino
 * @brief   Application note AN_310 "FT800 Refrigerator Application", adapted to the driver and to the 800x480 display
 * @details A smart refrigerator panel: two zones (fridge 2 to 8 C, freezer -24 to -14 C), each with a thermometer drawn with the STENCIL (the shape of the tube is written in the stencil
 *          buffer, the colored gradient is drawn only where the stencil is set, and a scissor cuts the gradient at the level of the temperature), "+" and "-" buttons for the set point, a
 *          door alarm (the button "Door" opens the door: after 5 s a beep sounds every 2 s until the door is closed) and an "Eco" toggle. The real temperature moves slowly toward the set
 *          point. After 20 s without touch a screensaver (a ball bouncing on a black screen) starts; a touch stops it. The screensaver bitmap of the original is replaced by the ball.
 *          The touch is not calibrated: the tags give the touched button. Tags: fridge 2 / 3, freezer 4 / 5, Door 6, Eco 7.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define TUBE_W          ( 36 )    //!< Width of the tube of a thermometer
#define BULB_R          ( 34 )    //!< Radius of the bulb of a thermometer
#define STENCIL_ALWAYS  ( 7 )     //!< Stencil test: always
#define STENCIL_EQUAL   ( 5 )     //!< Stencil test: equal
#define FRIDGE_MIN      ( 2 )     //!< Minimum set point of the fridge
#define FRIDGE_MAX      ( 8 )     //!< Maximum set point of the fridge
#define FREEZER_MIN     ( -24 )   //!< Minimum set point of the freezer
#define FREEZER_MAX     ( -14 )   //!< Maximum set point of the freezer
#define ALARM_DELAY_MS  ( 5000 )  //!< Time of the door open before the alarm
#define ALARM_PERIOD_MS ( 2000 )  //!< Period of the alarm
#define SAVER_DELAY_MS  ( 20000 ) //!< Time without touch before the screensaver
#define BALL_MARGIN     ( 30 )    //!< Distance of the ball to the edges when it bounces

//! Tags of the buttons
enum
{
  TAG_F_UP   = 2,
  TAG_F_DOWN = 3,
  TAG_Z_UP   = 4,
  TAG_Z_DOWN = 5,
  TAG_DOOR   = 6,
  TAG_ECO    = 7,
};

static float    FridgeSet     = 4.0f;   //!< Set point of the fridge
static float    FreezerSet    = -18.0f; //!< Set point of the freezer
static float    FridgeNow     = 8.0f;   //!< Temperature of the fridge
static float    FreezerNow    = -10.0f; //!< Temperature of the freezer
static bool     DoorOpen      = false;  //!< The door is open
static bool     Eco           = false;  //!< Eco mode
static uint32_t DoorSince     = 0;      //!< Time of the opening of the door
static uint32_t LastBeep      = 0;      //!< Time of the last beep of the alarm
static uint32_t LastActivity  = 0;      //!< Time of the last touch
static uint8_t  LastTag       = 0;      //!< Tag touched at the previous frame
static float    BallX = 200, BallY = 120;        //!< Position of the ball of the screensaver
static float    BallSpeedX = 3.5f, BallSpeedY = 2.5f; //!< Speed of the ball in pixels per frame

//-----------------------------------------------------------------------------





//=============================================================================
// Thermometer: the tube is a rounded bar (rectangle + disc), the mercury a gradient seen through the stencil, cut by a scissor at the level
//=============================================================================
static void Thermometer(int32_t x, int32_t top, int32_t bottom, float fraction, uint32_t cold, uint32_t hot)
{
  //--- Plate -------------------------------------------
  Rect(x - TUBE_W / 2 - 6, top, x + TUBE_W / 2 + 6, bottom + 4, RGB(60, 70, 90));
  Disc((float)x, (float)top, TUBE_W / 2.0f + 6, RGB(60, 70, 90));
  Disc((float)x, (float)bottom + 4, (float)BULB_R + 6, RGB(60, 70, 90));

  // Write the shape of the tube in the stencil: 1 wherever a shape is drawn, even where two overlap (nothing is drawn: alpha 0)
  CMDS(FT8XX_CLEAR(0, 1, 0), FT8XX_STENCIL_FUNC(STENCIL_ALWAYS, 1, 255), FT8XX_STENCIL_OP(FT8XX_STENCIL_REPLACE, FT8XX_STENCIL_REPLACE), FT8XX_COLOR_A(0));
  Rect(x - TUBE_W / 2, top, x + TUBE_W / 2, bottom + 4, RGB(255, 255, 255));
  Disc((float)x, (float)top, TUBE_W / 2.0f, RGB(255, 255, 255));
  Disc((float)x, (float)bottom + 4, (float)BULB_R, RGB(255, 255, 255));

  //--- From now on, only where the stencil is 1 --------
  CMDS(FT8XX_COLOR_A(255), FT8XX_STENCIL_OP(FT8XX_STENCIL_KEEP, FT8XX_STENCIL_KEEP), FT8XX_STENCIL_FUNC(STENCIL_EQUAL, 1, 255));
  Rect(x - TUBE_W, top - TUBE_W, x + TUBE_W, bottom + BULB_R + 10, RGB(15, 20, 30));                         // Empty tube
  const int32_t Level = top + (int32_t)((float)(bottom - top) * (1.0f - fraction));
  CMDS(FT8XX_SCISSOR_XY(x - TUBE_W, Level), FT8XX_SCISSOR_SIZE(2 * TUBE_W, bottom + BULB_R + 10 - Level));   // The mercury: the gradient below the level
  Gradient(x, top, hot, x, bottom + BULB_R, cold);
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H), FT8XX_STENCIL_FUNC(STENCIL_ALWAYS, 0, 255));
}


//=============================================================================
// Process the button touched
//=============================================================================
static void ButtonPressed(uint8_t tag, uint32_t now)
{
  if ((tag == TAG_F_UP) && (FridgeSet < FRIDGE_MAX)) FridgeSet += 1;
  else if ((tag == TAG_F_DOWN) && (FridgeSet > FRIDGE_MIN)) FridgeSet -= 1;
  else if ((tag == TAG_Z_UP) && (FreezerSet < FREEZER_MAX)) FreezerSet += 1;
  else if ((tag == TAG_Z_DOWN) && (FreezerSet > FREEZER_MIN)) FreezerSet -= 1;
  else if (tag == TAG_DOOR)
  {
    DoorOpen  = (DoorOpen == false);
    DoorSince = now;
  }
  else if (tag == TAG_ECO) Eco = (Eco == false);
  Note(60, FT8XX_SOUND_CLICK);
}


//=============================================================================
// Temperatures moving toward the set points, and door alarm
//=============================================================================
static void UpdateTemperatures(uint32_t now)
{
  static uint32_t LastMs = 0;
  const float Delta = ((LastMs != 0) ? (now - LastMs) : 16) / 1000.0f;
  LastMs = now;
  const float Speed = (Eco ? 0.15f : 0.3f) * Delta * (DoorOpen ? 0.2f : 1.0f); // Degrees per second
  FridgeNow  += (FridgeSet - FridgeNow) * Speed + (DoorOpen ? 0.02f * Delta : 0.0f);
  FreezerNow += (FreezerSet - FreezerNow) * Speed;
  if (DoorOpen && (now - DoorSince > ALARM_DELAY_MS) && (now - LastBeep > ALARM_PERIOD_MS)) // Door alarm
  {
    Note(84, FT8XX_SOUND_NOTCH);
    LastBeep = now;
  }
}


//=============================================================================
// Screensaver: a ball bouncing on a black screen
//=============================================================================
static void Screensaver(void)
{
  BallX += BallSpeedX;
  BallY += BallSpeedY;
  if ((BallX < BALL_MARGIN) || (BallX > SCREEN_W - BALL_MARGIN)) BallSpeedX = -BallSpeedX;
  if ((BallY < BALL_MARGIN) || (BallY > SCREEN_H - BALL_MARGIN)) BallSpeedY = -BallSpeedY;
  FrameBegin(0, 0, 0);
  Disc(BallX, BallY, 28, RGB(60, 200, 255));
  Disc(BallX - 8, BallY - 8, 8, RGB(210, 245, 255));
  FrameEnd();
}


//=============================================================================
// Draw the thermometers and the temperatures
//=============================================================================
static void DrawZones(void)
{
  const float FridgeLevel  = (FridgeNow - 0.0f) / 12.0f;   // Level of the mercury: 0 to 12 C
  const float FreezerLevel = (FreezerNow + 30.0f) / 20.0f; // -30 to -10 C
  Thermometer(130, 110, 340, (FridgeLevel < 0) ? 0 : ((FridgeLevel > 1) ? 1 : FridgeLevel), RGB(60, 120, 255), RGB(255, 80, 60));
  Thermometer(470, 110, 340, (FreezerLevel < 0) ? 0 : ((FreezerLevel > 1) ? 1 : FreezerLevel), RGB(120, 200, 255), RGB(255, 120, 80));
  White();
  Text(230, 100, 29, FT8XX_TEXT_OPT_CENTERY, "Fridge");
  Text(230, 150, 31, FT8XX_TEXT_OPT_CENTERY, "%.1f C", (double)FridgeNow);
  Text(230, 195, 27, FT8XX_TEXT_OPT_CENTERY, "set %.0f C", (double)FridgeSet);
  Text(570, 100, 29, FT8XX_TEXT_OPT_CENTERY, "Freezer");
  Text(570, 150, 31, FT8XX_TEXT_OPT_CENTERY, "%.1f C", (double)FreezerNow);
  Text(570, 195, 27, FT8XX_TEXT_OPT_CENTERY, "set %.0f C", (double)FreezerSet);
}


//=============================================================================
// Draw the buttons, the toggle and the state of the door
//=============================================================================
static void DrawButtons(uint32_t now)
{
  BgColor(RGB(30, 50, 80));
  FgColor(RGB(50, 80, 140));
  CMDS(FT8XX_TAG(TAG_F_UP));
  Button(230, 230, 60, 50, 29, FT8XX_OBJECT_OPT_3D, "+");
  CMDS(FT8XX_TAG(TAG_F_DOWN));
  Button(300, 230, 60, 50, 29, FT8XX_OBJECT_OPT_3D, "-");
  CMDS(FT8XX_TAG(TAG_Z_UP));
  Button(570, 230, 60, 50, 29, FT8XX_OBJECT_OPT_3D, "+");
  CMDS(FT8XX_TAG(TAG_Z_DOWN));
  Button(640, 230, 60, 50, 29, FT8XX_OBJECT_OPT_3D, "-");
  FgColor(DoorOpen ? RGB(200, 50, 40) : RGB(50, 80, 140));
  CMDS(FT8XX_TAG(TAG_DOOR));
  Button(60, 410, 200, 50, 29, FT8XX_OBJECT_OPT_3D, DoorOpen ? "Close door" : "Open door");
  CMDS(FT8XX_TAG(TAG_ECO));
  Toggle(330, 425, 100, 29, FT8XX_OBJECT_OPT_3D, Eco ? 65535 : 0, "Eco off\xFF" "Eco on");
  CMDS(FT8XX_TAG(0));
  White();
  Text(560, 425, 27, FT8XX_TEXT_OPT_CENTERY, DoorOpen ? ((now - DoorSince > ALARM_DELAY_MS) ? "DOOR OPEN: alarm" : "Door open") : "Door closed");
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppRefrigerator", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  LastActivity = millis();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const uint32_t Now = millis();

  //--- Touch -------------------------------------------
  int16_t TouchX, TouchY;
  if (TouchPoint(&TouchX, &TouchY)) LastActivity = Now;
  const uint8_t Tag = TouchTag();
  if ((Tag != LastTag) && (Tag != 0)) ButtonPressed(Tag, Now);
  LastTag = Tag;

  UpdateTemperatures(Now);
  if (Now - LastActivity > SAVER_DELAY_MS)
  {
    Screensaver();
    AppPoll();
    return;
  }

  FrameBegin(10, 20, 30);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "Refrigerator");
  DrawZones();
  DrawButtons(Now);
  FrameEnd();
  AppPoll();
}
