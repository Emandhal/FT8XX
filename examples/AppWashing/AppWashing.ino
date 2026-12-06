/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the sounds.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppWashing.ino
 * @brief   Application note AN_309 "FT800 Washing Machine Application", adapted to the driver and to the 800x480 display
 * @details A washing machine panel: five programs (Cotton, Synthetics, Delicates, Wool, Quick) that set the temperature and the spin speed, buttons to change them, a start / stop button, and an
 *          animated drum (the laundry is a set of colored discs that tumble) with the water level, the phase (Wash, Rinse, Spin) and the time left. One minute of the program lasts one second
 *          here. The animation of bitmaps of the original is replaced by primitives. A tone is played when the program ends.
 *          The touch is not calibrated: the tags give the touched button whatever the matrix is. Tags: programs 10 to 14, temperature 2 and 3, spin 4 and 5, Start 1.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PROGRAM_COUNT   ( 5 )     //!< Count of programs
#define LAUNDRY_COUNT   ( 9 )     //!< Count of pieces of laundry
#define DRUM_X          ( 230 )   //!< Center of the drum: X
#define DRUM_Y          ( 250 )   //!< Center of the drum: Y
#define DRUM_R          ( 170 )   //!< Radius of the drum
#define TEMP_MIN        ( 20 )    //!< Minimum temperature
#define TEMP_MAX        ( 90 )    //!< Maximum temperature
#define TEMP_STEP       ( 10 )    //!< Step of the temperature
#define SPIN_MIN        ( 400 )   //!< Minimum spin speed
#define SPIN_MAX        ( 1400 )  //!< Maximum spin speed
#define SPIN_STEP       ( 200 )   //!< Step of the spin speed
#define RINSE_FROM      ( 0.5f )  //!< Progress at the start of the rinse
#define SPIN_FROM       ( 0.8f )  //!< Progress at the start of the spin

//! Tags of the buttons
enum
{
  TAG_START     = 1,
  TAG_TEMP_UP   = 2,
  TAG_TEMP_DOWN = 3,
  TAG_SPIN_UP   = 4,
  TAG_SPIN_DOWN = 5,
  TAG_PROG0     = 10,
};

//! A washing program
struct Program
{
  const char* pName; //!< Name of the program
  int32_t Temp;      //!< Temperature in degrees Celsius
  int32_t Spin;      //!< Spin speed in rpm
  int32_t Minutes;   //!< Duration in minutes
};

//! A piece of laundry
struct Laundry
{
  float Angle, Radius, Size; //!< Position in the drum and size
  uint32_t Color;            //!< Color
};

static const Program Programs[PROGRAM_COUNT] =
{
  { "Cotton",     60, 1200, 90 },
  { "Synthetics", 40, 1000, 70 },
  { "Delicates",  30, 600,  50 },
  { "Wool",       20, 400,  45 },
  { "Quick",      30, 800,  20 },
};

static int32_t  Selected   = 0;           //!< Selected program
static int32_t  Temp       = 60;          //!< Temperature
static int32_t  Spin       = 1200;        //!< Spin speed
static bool     Running    = false;       //!< The program runs
static uint32_t RunStart   = 0;           //!< Start of the program
static int32_t  RunMinutes = 0;           //!< Duration of the running program
static uint8_t  LastTag    = 0;           //!< Tag touched at the previous frame
static Laundry  Items[LAUNDRY_COUNT];     //!< The laundry

//-----------------------------------------------------------------------------





//=============================================================================
// Select a program
//=============================================================================
static void Choose(int32_t program)
{
  Selected = program;
  Temp     = Programs[program].Temp;
  Spin     = Programs[program].Spin;
}


//=============================================================================
// Process the button touched
//=============================================================================
static void ButtonPressed(uint8_t tag)
{
  if (tag == TAG_START)
  {
    Running    = (Running == false);
    RunStart   = millis();
    RunMinutes = Programs[Selected].Minutes;
    Note(65, FT8XX_SOUND_SWITCH);
  }
  else if (Running == false)
  {
    if ((tag >= TAG_PROG0) && (tag < TAG_PROG0 + PROGRAM_COUNT)) Choose(tag - TAG_PROG0);
    else if ((tag == TAG_TEMP_UP) && (Temp < TEMP_MAX)) Temp += TEMP_STEP;
    else if ((tag == TAG_TEMP_DOWN) && (Temp > TEMP_MIN)) Temp -= TEMP_STEP;
    else if ((tag == TAG_SPIN_UP) && (Spin < SPIN_MAX)) Spin += SPIN_STEP;
    else if ((tag == TAG_SPIN_DOWN) && (Spin > SPIN_MIN)) Spin -= SPIN_STEP;
  }
}


//=============================================================================
// Draw the drum: door ring, water, laundry and phase
//=============================================================================
static void DrawDrum(float progress, float drumAngle, const char* phase)
{
  Disc(DRUM_X, DRUM_Y, DRUM_R + 18, RGB(200, 205, 210));
  Disc(DRUM_X, DRUM_Y, DRUM_R + 4, RGB(90, 95, 105));
  Disc(DRUM_X, DRUM_Y, DRUM_R, RGB(15, 25, 40));
  if (Running && (progress < SPIN_FROM))                         // Water, at one third of the height, clipped in the door
  {
    CMDS(FT8XX_SCISSOR_XY(DRUM_X - DRUM_R, DRUM_Y + 20), FT8XX_SCISSOR_SIZE(2 * DRUM_R, DRUM_R - 20));
    Disc(DRUM_X, DRUM_Y, DRUM_R - 2, RGB(40, 110, 200));
    CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  }
  for (int32_t z = 0; z < LAUNDRY_COUNT; ++z)
  {
    const float Angle  = Items[z].Angle + drumAngle * (1.0f - 0.08f * z);
    const float Radius = Items[z].Radius + ((progress >= SPIN_FROM) ? 40.0f : 0.0f) + 40.0f;
    Disc(DRUM_X + (Radius + 20.0f) * cosf(Angle) * 0.9f, DRUM_Y + (Radius + 20.0f) * sinf(Angle) * 0.9f, Items[z].Size + 14.0f, Items[z].Color);
  }
  White();
  Text(DRUM_X, DRUM_Y + DRUM_R + 40, 29, FT8XX_TEXT_OPT_CENTER, "%s", phase);
}


//=============================================================================
// Draw the programs, the temperature, the spin speed, the progress and the start button
//=============================================================================
static void DrawPanel(float progress, int32_t timeLeft)
{
  BgColor(RGB(30, 50, 80));
  for (int32_t z = 0; z < PROGRAM_COUNT; ++z)
  {
    CMDS(FT8XX_TAG(TAG_PROG0 + z));
    FgColor((z == Selected) ? RGB(220, 120, 20) : RGB(50, 80, 140));
    Button(470, 55 + z * 52, 150, 44, 28, FT8XX_OBJECT_OPT_3D, Programs[z].pName);
  }
  CMDS(FT8XX_TAG(0));
  White();
  Text(640, 80, 27, 0, "Temperature");
  Text(640, 112, 30, 0, "%d C", (int)Temp);
  Text(640, 190, 27, 0, "Spin (rpm)");
  Text(640, 222, 30, 0, "%d", (int)Spin);
  FgColor(RGB(50, 80, 140));
  CMDS(FT8XX_TAG(TAG_TEMP_UP));
  Button(745, 112, 40, 36, 28, FT8XX_OBJECT_OPT_3D, "+");
  CMDS(FT8XX_TAG(TAG_TEMP_DOWN));
  Button(745, 152, 40, 36, 28, FT8XX_OBJECT_OPT_3D, "-");
  CMDS(FT8XX_TAG(TAG_SPIN_UP));
  Button(745, 222, 40, 36, 28, FT8XX_OBJECT_OPT_3D, "+");
  CMDS(FT8XX_TAG(TAG_SPIN_DOWN));
  Button(745, 262, 40, 36, 28, FT8XX_OBJECT_OPT_3D, "-");
  CMDS(FT8XX_TAG(0));
  White();
  Text(640, 300, 27, 0, "Time left");
  Text(640, 332, 30, 0, "%d min", (int)(Running ? timeLeft : Programs[Selected].Minutes));
  Progress(470, 380, 315, 18, FT8XX_OBJECT_OPT_3D, (uint16_t)(progress * 1000.0f), 1000);
  FgColor(Running ? RGB(200, 50, 40) : RGB(40, 160, 60));
  CMDS(FT8XX_TAG(TAG_START));
  Button(470, 410, 315, 52, 30, FT8XX_OBJECT_OPT_3D, Running ? "Stop" : "Start");
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppWashing", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  Choose(0);
  static const uint32_t Colors[4] = { RGB(220, 60, 60), RGB(60, 120, 230), RGB(240, 200, 50), RGB(80, 190, 90) };
  for (int32_t z = 0; z < LAUNDRY_COUNT; ++z)
  {
    Items[z].Angle  = z * 0.7f;
    Items[z].Radius = 25.0f + (z % 3) * 22.0f;
    Items[z].Size   = 16.0f + (z % 4) * 4.0f;
    Items[z].Color  = Colors[z % 4];
  }
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Buttons -----------------------------------------
  const uint8_t Tag = TouchTag();
  if ((Tag != LastTag) && (Tag != 0)) ButtonPressed(Tag);
  LastTag = Tag;

  //--- Progress: one minute of the program = one second
  float ProgressRatio = 0.0f;
  int32_t TimeLeft = 0;
  const char* pPhase = "Ready";
  if (Running)
  {
    const float Elapsed = (float)(millis() - RunStart) / 1000.0f;
    ProgressRatio = Elapsed / (float)RunMinutes;
    TimeLeft = RunMinutes - (int32_t)Elapsed;
    if (ProgressRatio >= 1.0f)
    {
      Running = false;
      ProgressRatio = 0.0f;
      TimeLeft = 0;
      Note(84, FT8XX_SOUND_CHIMES);
    }
    else pPhase = (ProgressRatio < RINSE_FROM) ? "Wash" : (ProgressRatio < SPIN_FROM) ? "Rinse" : "Spin";
  }

  //--- Rotation of the drum ----------------------------
  const float Speed = (Running == false) ? 0.0f : (ProgressRatio >= SPIN_FROM) ? 14.0f : 3.0f; // Radians per second
  static uint32_t LastMs = 0;
  const uint32_t Now = millis();
  const float Delta = ((LastMs != 0) ? (Now - LastMs) : 16) / 1000.0f;
  LastMs = Now;
  static float DrumAngle = 0.0f;
  DrumAngle += Speed * Delta;

  FrameBegin(20, 30, 45);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "Washing machine");
  DrawDrum(ProgressRatio, DrumAngle, pPhase);
  DrawPanel(ProgressRatio, TimeLeft);
  FrameEnd();
  AppPoll();
}
