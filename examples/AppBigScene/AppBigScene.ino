/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the log. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppBigScene.ino
 * @brief   Subroutines of a display list with CALL / RETURN and VERTEX_TRANSLATE, and the two limits that they do not remove
 * @details A glowing ball is five stacked points (five POINT_SIZE + VERTEX2F + alpha). Drawn directly it takes 18 commands of the display list. Here the five points are written in a
 *          subroutine at the END of the display list memory (RAM_DL, where the co-processor does not write: it fills the list from the start), and each ball only costs 4 commands in the
 *          main list: COLOR_RGB, VERTEX_TRANSLATE_X, VERTEX_TRANSLATE_Y and CALL. The host sends 4 commands per ball instead of 18. CALL takes the offset in commands (4 bytes each) from
 *          the start of RAM_DL. Two limits (checked on a FT812):
 *            - the display list memory is double: RAM_DL is the memory that is not displayed, and the two memories are exchanged at each swap. The subroutines are written in both, in two
 *              successive frames of setup(). Written once, they are missing every other frame and the screen flickers;
 *            - the graphics engine builds each line of the screen during the scan and executes one command per clock, the commands of the subroutines included: a subroutine saves memory
 *              and transfers, not time. With the timings of this screen a line lasts 1856 clocks (HCYCLE 928 x PCLK divider 2): measured, about 1700 commands per line at most, about 75 balls of 22 commands. 450 balls give visible
 *              artifacts, which the screen copy (CMD_SNAPSHOT2, made outside of the scan) does not show. The 60 balls of this example are drawn correctly.
 *            Three subroutines: small, medium and large balls. Touch: the balls follow the finger.
 *            -DAPP_BIGSCENE_BALLS=n sets the count (default 60), -DAPP_BIGSCENE_NAIVE draws every point directly: the display list overflows from 117 balls, the driver reports it.
 *            The screen shows the count of balls, the commands used in the display list (REG_CMD_DL after the frame) and the frame rate.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#if !defined(APP_BIGSCENE_BALLS)
#  define APP_BIGSCENE_BALLS  60
#endif
#define BALL_COUNT       ( APP_BIGSCENE_BALLS )                                  //!< Count of balls
#define LAYERS           ( 5 )                                                   //!< Count of stacked points of a ball
#define SUB_WORDS        ( 1 + LAYERS * 3 + 2 )                                  //!< Commands of a subroutine: BEGIN, LAYERS x (COLOR_A, POINT_SIZE, VERTEX2F), END, RETURN
#define SUB_COUNT        ( 3 )                                                   //!< Count of subroutines
#define SUB_BASE_BYTES   ( (FT8XX_DL_MAX_ENTRIES - SUB_COUNT * SUB_WORDS) * 4 )  //!< The subroutines are at the end of RAM_DL
#define BUFFER_WORDS     ( 64 )                                                  //!< Count of commands of a call of FT8XX_CMD_SendCommands()
#if defined(APP_BIGSCENE_NAIVE)
#  define BALL_WORDS     ( 3 + LAYERS * 3 )                                      //!< Commands of a ball drawn directly
#else
#  define BALL_WORDS     ( 4 )                                                   //!< Commands of a ball drawn with a CALL
#endif
#define LOG_PERIOD_MS    ( 3000 )                                                //!< Period of the log

//! A ball of the scene
struct Ball
{
  float AmplitudeX, AmplitudeY; //!< Amplitudes of the path in pixels
  float SpeedX, SpeedY;         //!< Angular speeds of the path in radians per second
  float PhaseX, PhaseY;         //!< Phases of the path in radians
  uint8_t Size;                 //!< Subroutine of the ball
  uint8_t Red, Green, Blue;     //!< Color
};

static Ball  Balls[BALL_COUNT];                                 //!< The balls
static float OriginX = SCREEN_W / 2;                            //!< Origin of the balls: X
static float OriginY = SCREEN_H / 2;                            //!< Origin of the balls: Y
static const float Radius[SUB_COUNT] = { 10.0f, 16.0f, 24.0f }; //!< Radius of the biggest point of each subroutine, pixels

//-----------------------------------------------------------------------------





//=============================================================================
// Write the subroutines: five points of decreasing size, drawn at (0, 0): the position comes from VERTEX_TRANSLATE
//=============================================================================
static __attribute__((unused)) void WriteSubroutines(void)
{
  for (int32_t Sub = 0; Sub < SUB_COUNT; ++Sub)
  {
    uint32_t Words[SUB_WORDS];
    int32_t Count = 0;
    Words[Count++] = FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS);
    for (int32_t Layer = 0; Layer < LAYERS; ++Layer)
    {
      Words[Count++] = FT8XX_COLOR_A(60);
      Words[Count++] = FT8XX_POINT_SIZE((int32_t)(Radius[Sub] * 16.0f * (1.0f - (float)Layer / LAYERS)));
      Words[Count++] = FT8XX_VERTEX2F(0, 0);
    }
    Words[Count++] = FT8XX_END;
    Words[Count++] = FT8XX_RETURN;
    AppCheck(FT8XX_WriteDisplayList(&Dev, (uint16_t)(SUB_BASE_BYTES / 4 + Sub * SUB_WORDS), Words, SUB_WORDS), "WriteDisplayList");
  }
}


//=============================================================================
// Write the subroutines in the two memories of the display list: after each swap the host gets the other one, so they are written in two successive frames
//=============================================================================
static __attribute__((unused)) void WriteSubroutinesInBothMemories(void)
{
  for (int32_t Memory = 0; Memory < 2; ++Memory)
  {
    FrameBegin(0, 0, 0);
    AppCheck(FT8XX_CMD_WaitEndGPUprocess(&Dev), "WaitEndGPUprocess"); // CMD_DLSTART is executed: the previous swap is done, RAM_DL is the memory that is not displayed
    WriteSubroutines();
    FrameEnd();
  }
}


//=============================================================================
// Add the commands of a ball at (x, y) in the buffer
//=============================================================================
static void AddBall(uint32_t* buffer, int32_t* pCount, const Ball& ball, int32_t x, int32_t y)
{
  int32_t Count = *pCount;
#if !defined(APP_BIGSCENE_NAIVE)
  buffer[Count++] = FT8XX_COLOR_RGB(ball.Red, ball.Green, ball.Blue);
  buffer[Count++] = FT8XX_VERTEX_TRANSLATE_X(x * 16);
  buffer[Count++] = FT8XX_VERTEX_TRANSLATE_Y(y * 16);
  buffer[Count++] = FT8XX_CALL(SUB_BASE_BYTES / 4 + (uint32_t)ball.Size * SUB_WORDS); // CALL takes a count of commands (the address in RAM_DL divided by 4)
#else
  buffer[Count++] = FT8XX_COLOR_RGB(ball.Red, ball.Green, ball.Blue);
  buffer[Count++] = FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS);
  for (int32_t Layer = 0; Layer < LAYERS; ++Layer)
  {
    buffer[Count++] = FT8XX_COLOR_A(60);
    buffer[Count++] = FT8XX_POINT_SIZE((int32_t)(Radius[ball.Size] * 16.0f * (1.0f - (float)Layer / LAYERS)));
    buffer[Count++] = FT8XX_VERTEX2F(x * 16, y * 16);
  }
  buffer[Count++] = FT8XX_END;
#endif
  *pCount = Count;
}


//=============================================================================
// Send the balls, return the first error and the count of balls drawn
//=============================================================================
static eERRORRESULT SendBalls(float time, int32_t* pDrawn)
{
  const uint32_t Start[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 0), FT8XX_CLEAR(1, 1, 1), FT8XX_BLEND_FUNC(FT8XX_BLENDER_SRC_ALPHA, FT8XX_BLENDER_ONE), FT8XX_VERTEX_FORMAT(4) };
  eERRORRESULT Error = FT8XX_CMD_SendCommands(&Dev, Start, 4);
  uint32_t Buffer[BUFFER_WORDS];
  int32_t Count = 0;
  for (int32_t z = 0; (z < BALL_COUNT) && (Error == ERR_NONE); ++z)
  {
    const Ball& CurrBall = Balls[z];
    const int32_t PosX = (int32_t)(OriginX + CurrBall.AmplitudeX * sinf(time * CurrBall.SpeedX + CurrBall.PhaseX));
    const int32_t PosY = (int32_t)(OriginY + CurrBall.AmplitudeY * sinf(time * CurrBall.SpeedY + CurrBall.PhaseY));
    if (Count > BUFFER_WORDS - BALL_WORDS)
    {
      Error = FT8XX_CMD_SendCommands(&Dev, Buffer, (size_t)Count);
      Count = 0;
      if (Error != ERR_NONE) break;
    }
    AddBall(Buffer, &Count, CurrBall, PosX, PosY);
    ++(*pDrawn);
  }
  if ((Count != 0) && (Error == ERR_NONE)) Error = FT8XX_CMD_SendCommands(&Dev, Buffer, (size_t)Count);
  if (Error == ERR_NONE) // The final state, for the count on the screen
  {
    const uint32_t End[] = { FT8XX_VERTEX_TRANSLATE_X(0), FT8XX_VERTEX_TRANSLATE_Y(0), FT8XX_BLEND_FUNC(FT8XX_BLENDER_SRC_ALPHA, FT8XX_BLENDER_ONE_MINUS_SRC_ALPHA), FT8XX_COLOR_A(255), FT8XX_COLOR_RGB(255, 255, 255) };
    Error = FT8XX_CMD_SendCommands(&Dev, End, 5);
  }
  return Error;
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppBigScene", false, false);
  randomSeed(analogRead(A0));
#if !defined(APP_BIGSCENE_NAIVE)
  WriteSubroutinesInBothMemories();
#endif
  for (int32_t z = 0; z < BALL_COUNT; ++z)
  {
    Balls[z].AmplitudeX = 40.0f + (float)random(0, 320);
    Balls[z].AmplitudeY = 30.0f + (float)random(0, 190);
    Balls[z].SpeedX     = 0.2f + (float)random(0, 100) / 80.0f;
    Balls[z].SpeedY     = 0.2f + (float)random(0, 100) / 80.0f;
    Balls[z].PhaseX     = (float)random(0, 628) / 100.0f;
    Balls[z].PhaseY     = (float)random(0, 628) / 100.0f;
    Balls[z].Size       = (uint8_t)random(0, SUB_COUNT);
    Balls[z].Red        = (uint8_t)random(150, 256);
    Balls[z].Green      = (uint8_t)random(30, 160);
    Balls[z].Blue       = (uint8_t)random(0, 60);
  }
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const float Time = (float)millis() / 1000.0f;
  static uint32_t LastFrameMs = 0;
  const uint32_t Now = millis();
  const float FrameRate = (LastFrameMs != 0) ? 1000.0f / (float)(Now - LastFrameMs) : 0.0f;
  LastFrameMs = Now;

  //--- Move the origin ---------------------------------
  int16_t TouchX, TouchY;
  float TargetX = SCREEN_W / 2 + 160.0f * sinf(Time * 0.3f);
  float TargetY = SCREEN_H / 2 + 60.0f * cosf(Time * 0.45f);
  if (TouchPoint(&TouchX, &TouchY))
  {
    TargetX = TouchX;
    TargetY = TouchY;
  }
  OriginX += (TargetX - OriginX) * 0.08f;
  OriginY += (TargetY - OriginY) * 0.08f;

  //--- The frame (always finished) ---------------------
  AppCheck(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  int32_t Drawn = 0;
  const eERRORRESULT SendError = SendBalls(Time, &Drawn);
  uint16_t Used = 0;
  if (SendError == ERR_NONE)
  {
    (void)FT8XX_CMD_WaitEndGPUprocess(&Dev);
    (void)FT8XX_GetDisplayListUsage(&Dev, &Used);
    Text(10, 10, 27, 0, "%d balls, %d points, display list %d / 2048 commands, %.0f fps%s", (int)Drawn, (int)(Drawn * LAYERS), Used / 4, (double)FrameRate,
#if defined(APP_BIGSCENE_NAIVE)
         " (direct drawing)"
#else
         " (CALL)"
#endif
    );
  }
  const eERRORRESULT EndError  = FT8XX_EndDisplayList(&Dev);
  const eERRORRESULT SwapError = FT8XX_SwapDisplayList(&Dev);
  const eERRORRESULT WaitError = FT8XX_CMD_WaitEndGPUprocess(&Dev);

  //--- Log ---------------------------------------------
  static uint32_t LastLog = 0;
  if (Now - LastLog > LOG_PERIOD_MS)
  {
    LastLog = Now;
    Serial.print(Drawn);
    Serial.print(" balls drawn, used ");
    Serial.print(Used / 4);
    Serial.print(" commands, ");
    Serial.print(FrameRate);
    Serial.print(" fps, errors 0x");
    Serial.print((unsigned long)SendError, HEX);
    Serial.print(" 0x");
    Serial.print((unsigned long)EndError, HEX);
    Serial.print(" 0x");
    Serial.print((unsigned long)SwapError, HEX);
    Serial.print(" 0x");
    Serial.println((unsigned long)WaitError, HEX);
  }
  AppPoll();
}
