/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the chimes.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppLift.ino
 * @brief   Application note AN_288 "FT800_App_Lift", adapted to the driver and to the 800x480 display
 * @details A lift display: a starry background, the floor number as a big seven-segment digit, an arrow that turns over when the lift changes direction (a flip is a scale of -1 on one axis:
 *          the arrow is drawn here with lines, scaled and rotated by the sketch), the date and time as text and a running text at the bottom. A tone of the synthesizer is played when
 *          the lift reaches a floor, a double tone when the doors open. The lift goes up to the floor 9 and down to the floor 0, forever, waiting 2.5 s at each floor.
 *          The bitmaps of the original (floor numbers, arrows, stars, logo) are replaced by primitives. Touch: a tap on the screen calls the lift to another floor.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define FLOOR_COUNT     ( 10 )    //!< Count of floors
#define STAR_COUNT      ( 60 )    //!< Count of stars
#define SEGMENT_COUNT   ( 7 )     //!< Count of segments of a digit
#define DOOR_MS         ( 2500 )  //!< Time of wait at a floor in milliseconds
#define LIFT_SPEED      ( 1.5f )  //!< Speed of the lift in floors per second
#define CALL_PERIOD     ( 1000 )  //!< Minimum time between two calls in milliseconds
#define ARROW_X         ( 560 )   //!< Center of the arrow: X
#define ARROW_Y         ( 240 )   //!< Center of the arrow: Y
#define ARROW_SIZE      ( 110 )   //!< Half height of the arrow

//! A star of the background
struct Star
{
  int16_t X, Y;        //!< Position
  uint8_t Phase, Size; //!< Phase of the twinkle and radius
};

//! A rectangle
struct Area
{
  int32_t X0, Y0, X1, Y1; //!< Corners
};

//! Segments a to g of the digits 0 to 9, bits 0 to 6
static const uint8_t Segments[FLOOR_COUNT] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };

static Star     Stars[STAR_COUNT];      //!< The stars
static int32_t  Floor    = 0;           //!< Floor of the lift
static int32_t  Target   = 9;           //!< Floor called
static float    Position = 0.0f;        //!< Floor and fraction of floor
static float    ArrowFlip       = 1.0f; //!< +1 = up, -1 = down, in between while the arrow turns over
static float    ArrowFlipTarget = 1.0f; //!< Direction of the lift
static uint32_t DoorUntil = 0;          //!< End of the wait at the floor
static uint32_t LastTouch = 0;          //!< Time of the last call

//-----------------------------------------------------------------------------





//=============================================================================
// Draw a seven-segment digit of 'width' x 'height' pixels, segments of 'thickness' pixels
//=============================================================================
static void Digit(int32_t x, int32_t y, int32_t width, int32_t height, int32_t thickness, int32_t digit, uint32_t colorOn, uint32_t colorOff)
{
  const int32_t Half = height / 2;
  const Area Parts[SEGMENT_COUNT] =
  {
    { x + thickness,         y,                         x + width - thickness, y + thickness },
    { x + width - thickness, y + thickness,             x + width,             y + Half - thickness / 2 },
    { x + width - thickness, y + Half + thickness / 2,  x + width,             y + height - thickness },
    { x + thickness,         y + height - thickness,    x + width - thickness, y + height },
    { x,                     y + Half + thickness / 2,  x + thickness,         y + height - thickness },
    { x,                     y + thickness,             x + thickness,         y + Half - thickness / 2 },
    { x + thickness,         y + Half - thickness / 2,  x + width - thickness, y + Half + thickness / 2 },
  };
  for (int32_t z = 0; z < SEGMENT_COUNT; ++z)
    Rect(Parts[z].X0, Parts[z].Y0, Parts[z].X1, Parts[z].Y1, (((Segments[digit] >> z) & 1) != 0) ? colorOn : colorOff);
}


//=============================================================================
// Move the lift
//=============================================================================
static void UpdateLift(uint32_t now)
{
  static uint32_t LastMs = 0;
  const float Elapsed = ((LastMs != 0) ? (now - LastMs) : 16) / 1000.0f;
  LastMs = now;
  if (now > DoorUntil)
  {
    const float Goal = (float)Target;
    if (fabsf(Goal - Position) < 0.02f)
    {
      Position = Goal;
      Floor    = Target;
      Note(72, FT8XX_SOUND_CHIMES);
      DoorUntil = now + DOOR_MS;
      Target = (Floor >= FLOOR_COUNT - 1) ? 0 : ((Floor <= 0) ? FLOOR_COUNT - 1 : ((ArrowFlipTarget > 0) ? FLOOR_COUNT - 1 : 0)); // Next trip: the other end
    }
    else
    {
      const float Direction = (Goal > Position) ? 1.0f : -1.0f;
      ArrowFlipTarget = Direction;
      Position += Direction * LIFT_SPEED * Elapsed;
      if (((Direction > 0) && (Position > Goal)) || ((Direction < 0) && (Position < Goal))) Position = Goal;
    }
  }
  ArrowFlip += (ArrowFlipTarget - ArrowFlip) * 0.15f; // The arrow turns over smoothly
}


//=============================================================================
// Draw the stars that twinkle
//=============================================================================
static void DrawStars(uint32_t now)
{
  for (int32_t z = 0; z < STAR_COUNT; ++z)
  {
    const uint8_t Brightness = (uint8_t)(120 + 120 * sinf((float)now / 400.0f + Stars[z].Phase));
    Disc(Stars[z].X, Stars[z].Y, Stars[z].Size, RGB(Brightness, Brightness, Brightness));
  }
}


//=============================================================================
// Draw the arrow: a shaft and a head, scaled in y by the flip (the sign gives the direction, the modulus the "turn over" effect)
//=============================================================================
static void DrawArrow(bool moving)
{
  const float Flip = ArrowFlip;
  const uint32_t Color = moving ? RGB(80, 255, 80) : RGB(80, 100, 80);
  Line(ARROW_X, ARROW_Y + ARROW_SIZE * Flip, ARROW_X, ARROW_Y - ARROW_SIZE * Flip, 16, Color);
  Line(ARROW_X, ARROW_Y - ARROW_SIZE * Flip, ARROW_X - 70, ARROW_Y - ARROW_SIZE * Flip * 0.35f, 16, Color);
  Line(ARROW_X, ARROW_Y - ARROW_SIZE * Flip, ARROW_X + 70, ARROW_Y - ARROW_SIZE * Flip * 0.35f, 16, Color);
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppLift", true, false);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
  randomSeed(analogRead(A0));
  for (int32_t z = 0; z < STAR_COUNT; ++z)
  {
    Stars[z].X     = (int16_t)random(0, SCREEN_W);
    Stars[z].Y     = (int16_t)random(0, SCREEN_H);
    Stars[z].Phase = (uint8_t)random(0, 255);
    Stars[z].Size  = (uint8_t)random(1, 4);
  }
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const uint32_t Now = millis();

  //--- A tap calls the lift: one column per floor ------
  int16_t TouchX, TouchY;
  if (TouchPoint(&TouchX, &TouchY) && (Now - LastTouch > CALL_PERIOD))
  {
    Target    = (int32_t)((TouchX * FLOOR_COUNT) / SCREEN_W);
    LastTouch = Now;
  }

  UpdateLift(Now);
  const int32_t Shown = (int32_t)(Position + 0.5f);
  const bool Moving = (Now > DoorUntil);

  FrameBegin(0, 0, 20);
  DrawStars(Now);
  Rect(40, 40, 330, 440, RGB(20, 20, 40));                          // Floor panel
  Digit(80, 90, 210, 300, 36, Shown, RGB(255, 60, 40), RGB(50, 10, 10));
  DrawArrow(Moving);
  White();
  Text(560, 400, 31, FT8XX_TEXT_OPT_CENTER, Moving ? ((ArrowFlipTarget > 0) ? "Going up" : "Going down") : "Doors open");

  //--- Time, floor and running text --------------------
  const uint32_t Seconds = Now / 1000UL;
  Text(740, 30, 28, FT8XX_TEXT_OPT_CENTER, "%02lu:%02lu:%02lu", (Seconds / 3600UL) % 24, (Seconds / 60UL) % 60, Seconds % 60);
  Text(400, 30, 27, FT8XX_TEXT_OPT_CENTER, "Floor %d", (int)Shown);
  const int32_t RunningX = SCREEN_W - (int32_t)((Now / 8UL) % (SCREEN_W + 500));
  Text((int16_t)RunningX, 466, 28, FT8XX_TEXT_OPT_CENTERY, "Welcome - tap a column of the screen to call the lift to the floor 0 to 9 - FT8XX driver demo");
  FrameEnd();
  AppPoll();
}
