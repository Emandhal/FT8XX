/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the reels.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the results. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppJackpot.ino
 * @brief   Application note AN_306 "FT800_Jackpot_Application", adapted to the driver and to the 800x480 display
 * @details A slot machine: three reels, each a strip of eight symbols drawn with primitives (cherry, lemon, bell, BAR, seven, star, diamond, clover) and scrolled inside a scissor window.
 *          The button "SPIN" (a tap) costs 5 credits; the reels spin one after another, slow down and stop on a symbol drawn at random (the result is chosen before the spin, the reels are
 *          stopped on it). Three identical symbols pay 10 times the bet (20 times for the BAR, 50 times for the seven), two cherries pay 2 times. A tick is played for each symbol that goes by
 *          and a tune on a win. -DAPP_JACKPOT_AUTOSPIN spins by itself (a test without touch).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F             ( 3.14159265f )   //!< Pi
#define SYMBOL_COUNT     ( 8 )             //!< Count of symbols of a reel
#define REEL_COUNT       ( 3 )             //!< Count of reels
#define CELL             ( 110 )           //!< Height of a symbol on the reel
#define REEL_W           ( 150 )           //!< Width of a reel
#define REEL_Y           ( 80 )            //!< Top of the reels
#define REEL_H           ( 3 * CELL - 30 ) //!< Window: 2.7 symbols
#define BET              ( 5 )             //!< Credits of a spin
#define START_CREDITS    ( 100 )           //!< Credits at the start
#define WIN_PERCENT      ( 30 )            //!< Spins that are a three of a kind
#define SPIN_MS          ( 1400 )          //!< Time of the spin of the first reel
#define REEL_DELAY_MS    ( 700 )           //!< Delay between the stops of two reels
#define SPIN_SPEED       ( 18.0f )         //!< Speed of the reels in symbols per second
#define BRAKE_SPEED_MIN  ( 1.5f )          //!< Minimum speed of the braking
#define AUTOSPIN_MS      ( 3000 )          //!< Pause between two automatic spins

//! Symbols
enum
{
  SYMBOL_CHERRY,
  SYMBOL_LEMON,
  SYMBOL_BELL,
  SYMBOL_BAR,
  SYMBOL_SEVEN,
  SYMBOL_STAR,
  SYMBOL_DIAMOND,
  SYMBOL_CLOVER,
};

//! Tags
enum
{
  TAG_SPIN = 1,
};

//! A reel
struct Reel
{
  float Position;     //!< Position in symbols
  float Speed;        //!< Speed in symbols per second
  int32_t StopAt;     //!< Symbol where the reel stops
  bool Spinning;      //!< The reel turns
  bool Braking;       //!< The reel slows down
  float Target;       //!< Position of the stop
  uint32_t StopTime;  //!< Start of the braking
  int32_t LastTick;   //!< Last symbol that played its tick
};

static Reel     Reels[REEL_COUNT];                //!< The reels
static int32_t  Credits   = START_CREDITS;        //!< Credits of the player
static int32_t  LastWin   = 0;                    //!< Win of the last spin
static uint32_t SpinStart = 0;                    //!< Start of the spin
static bool     Running   = false;                //!< A spin is in progress
static uint8_t  LastTag   = 0;                    //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Five-pointed star
//=============================================================================
static void DrawStar(float centerX, float centerY, float radius, uint32_t rgb)
{
  for (int32_t z = 0; z < 5; ++z)
  {
    const float Angle0 = -1.5708f + z * 2.0f * PI_F / 5.0f * 2.0f;
    const float Angle1 = -1.5708f + (z + 1) * 2.0f * PI_F / 5.0f * 2.0f;
    Line(centerX + radius * cosf(Angle0), centerY + radius * sinf(Angle0), centerX + radius * cosf(Angle1), centerY + radius * sinf(Angle1), 7, rgb);
  }
}


//=============================================================================
// One symbol centered on (centerX, centerY)
//=============================================================================
static void Symbol(int32_t symbol, float centerX, float centerY)
{
  switch (symbol)
  {
    case SYMBOL_CHERRY:
      Line(centerX - 14, centerY - 40, centerX - 24, centerY + 14, 4, RGB(30, 150, 30));
      Line(centerX + 14, centerY - 40, centerX + 24, centerY + 14, 4, RGB(30, 150, 30));
      Line(centerX - 14, centerY - 40, centerX + 14, centerY - 40, 4, RGB(30, 150, 30));
      Disc(centerX - 26, centerY + 24, 20, RGB(220, 20, 40));
      Disc(centerX + 26, centerY + 24, 20, RGB(220, 20, 40));
      break;
    case SYMBOL_LEMON:
      Disc(centerX, centerY, 38, RGB(250, 230, 40));
      Disc(centerX + 36, centerY, 12, RGB(250, 230, 40));
      Disc(centerX - 36, centerY, 12, RGB(250, 230, 40));
      break;
    case SYMBOL_BELL:
      Disc(centerX, centerY - 6, 36, RGB(240, 190, 30));
      Rect((int32_t)centerX - 36, (int32_t)centerY - 6, (int32_t)centerX + 36, (int32_t)centerY + 24, RGB(240, 190, 30));
      Disc(centerX, centerY + 32, 10, RGB(120, 80, 10));
      break;
    case SYMBOL_BAR:
      Rect((int32_t)centerX - 55, (int32_t)centerY - 25, (int32_t)centerX + 55, (int32_t)centerY + 25, RGB(20, 20, 20));
      Rect((int32_t)centerX - 50, (int32_t)centerY - 20, (int32_t)centerX + 50, (int32_t)centerY + 20, RGB(230, 230, 230));
      White();
      CMDS(FT8XX_COLOR_RGB(0, 0, 0));
      Text((int16_t)centerX, (int16_t)centerY, 31, FT8XX_TEXT_OPT_CENTER, "BAR");
      break;
    case SYMBOL_SEVEN:
      Line(centerX - 30, centerY - 40, centerX + 30, centerY - 40, 14, RGB(230, 30, 30));
      Line(centerX + 30, centerY - 40, centerX - 15, centerY + 42, 14, RGB(230, 30, 30));
      break;
    case SYMBOL_STAR:
      DrawStar(centerX, centerY, 44, RGB(250, 200, 20));
      break;
    case SYMBOL_DIAMOND:
      Line(centerX, centerY - 46, centerX + 34, centerY, 8, RGB(60, 200, 250));
      Line(centerX + 34, centerY, centerX, centerY + 46, 8, RGB(60, 200, 250));
      Line(centerX, centerY + 46, centerX - 34, centerY, 8, RGB(60, 200, 250));
      Line(centerX - 34, centerY, centerX, centerY - 46, 8, RGB(60, 200, 250));
      break;
    default:                                                      // Clover
      Disc(centerX - 18, centerY - 14, 18, RGB(30, 170, 60));
      Disc(centerX + 18, centerY - 14, 18, RGB(30, 170, 60));
      Disc(centerX, centerY + 18, 18, RGB(30, 170, 60));
      Line(centerX, centerY + 18, centerX + 10, centerY + 46, 5, RGB(20, 110, 40));
      break;
  }
}


//=============================================================================
// Win of three symbols: three of a kind (BAR 20x, seven 50x, other 10x), or two cherries
//=============================================================================
static int32_t Pay(int32_t first, int32_t second, int32_t third)
{
  if ((first == second) && (second == third)) return BET * ((first == SYMBOL_BAR) ? 20 : (first == SYMBOL_SEVEN) ? 50 : 10);
  if ((first == SYMBOL_CHERRY) + (second == SYMBOL_CHERRY) + (third == SYMBOL_CHERRY) >= 2) return BET * 2;
  return 0;
}


//=============================================================================
// Start a spin: the result is chosen before the reels turn
//=============================================================================
static void StartSpin(void)
{
  if (Running || (Credits < BET)) return;
  Credits  -= BET;
  LastWin   = 0;
  Running   = true;
  SpinStart = millis();
  const bool Win = (random(0, 100) < WIN_PERCENT);
  const int32_t WinSymbol = random(0, SYMBOL_COUNT);
  for (int32_t z = 0; z < REEL_COUNT; ++z)
  {
    Reels[z].Spinning = true;
    Reels[z].Braking  = false;
    Reels[z].Speed    = SPIN_SPEED;
    Reels[z].StopAt   = Win ? WinSymbol : random(0, SYMBOL_COUNT);
    Reels[z].StopTime = SpinStart + SPIN_MS + (uint32_t)z * REEL_DELAY_MS;
    Reels[z].LastTick = -1;
  }
  Note(60, FT8XX_SOUND_SWITCH);
}


//=============================================================================
// Move a reel: fast, then after the stop time it slows down and stops on its symbol
//=============================================================================
static void MoveReel(int32_t index, uint32_t now, float elapsed)
{
  Reel& CurrReel = Reels[index];
  if (now < CurrReel.StopTime) CurrReel.Position += CurrReel.Speed * elapsed;
  else
  {
    if (CurrReel.Braking == false)  // First frame of the braking: the target is the next position of the wanted symbol, at least 2 symbols ahead
    {
      float Distance = (float)CurrReel.StopAt - fmodf(CurrReel.Position, (float)SYMBOL_COUNT);
      if (Distance < 0.0f) Distance += SYMBOL_COUNT;
      if (Distance < 2.0f) Distance += SYMBOL_COUNT;
      CurrReel.Target  = CurrReel.Position + Distance;
      CurrReel.Braking = true;
    }
    float Speed = (CurrReel.Target - CurrReel.Position) * 3.0f;       // Slows down toward the target
    if (Speed < BRAKE_SPEED_MIN) Speed = BRAKE_SPEED_MIN;
    if (Speed > CurrReel.Speed) Speed = CurrReel.Speed;
    CurrReel.Position += Speed * elapsed;
    if (CurrReel.Position >= CurrReel.Target)
    {
      CurrReel.Position = CurrReel.Target;
      CurrReel.Spinning = false;
      Note(64, FT8XX_SOUND_CLACK);
      return;
    }
  }
  const int32_t Tick = (int32_t)CurrReel.Position;
  if (Tick != CurrReel.LastTick)
  {
    CurrReel.LastTick = Tick;
    if (index == 0) Note(72, FT8XX_SOUND_CLICK);
  }
}


//=============================================================================
// End of a spin: pay the win
//=============================================================================
static void EndSpin(void)
{
  Running = false;
  const int32_t First  = ((int32_t)(Reels[0].Position + 0.5f)) % SYMBOL_COUNT;
  const int32_t Second = ((int32_t)(Reels[1].Position + 0.5f)) % SYMBOL_COUNT;
  const int32_t Third  = ((int32_t)(Reels[2].Position + 0.5f)) % SYMBOL_COUNT;
  LastWin  = Pay(First, Second, Third);
  Credits += LastWin;
  if (LastWin > 0) Note(84, FT8XX_SOUND_BELL);
  Serial.print("Result ");
  Serial.print(First);
  Serial.print(' ');
  Serial.print(Second);
  Serial.print(' ');
  Serial.print(Third);
  Serial.print(" win ");
  Serial.println(LastWin);
}


//=============================================================================
// Move the reels
//=============================================================================
static void UpdateReels(void)
{
  static uint32_t LastMs = 0;
  const uint32_t Now = millis();
  const float Elapsed = ((LastMs != 0) ? (Now - LastMs) : 16) / 1000.0f;
  LastMs = Now;
  bool Any = false;
  for (int32_t z = 0; z < REEL_COUNT; ++z)
  {
    if (Reels[z].Spinning == false) continue;
    Any = true;
    MoveReel(z, Now, Elapsed);
  }
  if (Running && (Any == false)) EndSpin();
}


//=============================================================================
// Draw the reels and the pay line
//=============================================================================
static void DrawReels(void)
{
  Rect(130, REEL_Y - 20, 670, REEL_Y + REEL_H + 20, RGB(200, 160, 30));
  White();
  for (int32_t z = 0; z < REEL_COUNT; ++z)
  {
    const int32_t ReelX = 155 + z * (REEL_W + 20);
    CMDS(FT8XX_SCISSOR_XY(ReelX, REEL_Y), FT8XX_SCISSOR_SIZE(REEL_W, REEL_H));
    Rect(ReelX, REEL_Y, ReelX + REEL_W, REEL_Y + REEL_H, RGB(245, 245, 235));
    const float Position = fmodf(Reels[z].Position, (float)SYMBOL_COUNT);
    const int32_t Base = (int32_t)Position;
    const float Fraction = Position - (float)Base;
    for (int32_t Neighbour = -2; Neighbour <= 2; ++Neighbour)         // The symbol at the center line and its neighbours
    {
      const int32_t Id = ((Base + Neighbour) % SYMBOL_COUNT + SYMBOL_COUNT) % SYMBOL_COUNT;
      Symbol(Id, ReelX + REEL_W / 2.0f, REEL_Y + REEL_H / 2.0f + (Fraction - (float)Neighbour) * (float)CELL); // The strip moves down when the position increases
    }
    CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  }
  Line(130, REEL_Y + REEL_H / 2.0f, 670, REEL_Y + REEL_H / 2.0f, 3, RGB(230, 30, 30)); // Pay line
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppJackpot", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  randomSeed(analogRead(A0));
  for (int32_t z = 0; z < REEL_COUNT; ++z) Reels[z].Position = (float)random(0, SYMBOL_COUNT);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Spin button -------------------------------------
  const uint8_t Tag = TouchTag();
  if (Tag != LastTag)
  {
    if (Tag == TAG_SPIN) StartSpin();
    LastTag = Tag;
  }
#if defined(APP_JACKPOT_AUTOSPIN)
  static uint32_t LastEnd = 0;             // Test without touch: a spin once the reels are stopped
  if (Running) LastEnd = millis();
  else if (millis() - LastEnd > AUTOSPIN_MS) StartSpin();
#endif
  UpdateReels();

  FrameBegin(40, 10, 10);
  DrawReels();
  White();
  Text(SCREEN_W / 2, 36, 31, FT8XX_TEXT_OPT_CENTER, "JACKPOT");
  Text(140, 445, 29, FT8XX_TEXT_OPT_CENTERY, "Credits: %d", (int)Credits);
  Text(140, 418, 27, FT8XX_TEXT_OPT_CENTERY, (LastWin > 0) ? "You win %d!" : "Bet %d", (int)((LastWin > 0) ? LastWin : BET));
  BgColor(RGB(120, 20, 20));
  FgColor(RGB(220, 40, 40));
  CMDS(FT8XX_TAG(TAG_SPIN));
  Button(520, 415, 150, 56, 31, FT8XX_OBJECT_OPT_3D, (Credits >= BET) ? "SPIN" : "EMPTY");
  CMDS(FT8XX_TAG(0));
  FrameEnd();
  AppPoll();
}
