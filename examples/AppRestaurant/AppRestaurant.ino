/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the click of an order.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 * 7) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppRestaurant.ino
 * @brief   Application note AN_307 "FT800 Restaurant Application", adapted to the driver and to the 800x480 display
 * @details A menu whose items turn on a circle (a carousel seen from above and a bit from the front: the front item is the biggest). The carousel turns slowly by itself; when a finger
 *          drags it, it follows the finger and when the finger is released it settles on the nearest item. A tap on the front item adds it to the order list on the right, with the total.
 *          The bitmaps of the dishes (read from an SD card in the Arduino version of the original) are replaced by colored discs with a drawn glyph. Tags: items 10 to 17, "Clear" 2.
 *          The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F         ( 3.14159265f )                  //!< Pi
#define ITEM_COUNT   ( 8 )                            //!< Count of dishes
#define ITEM_STEP    ( 2.0f * PI_F / ITEM_COUNT )     //!< Angle between two dishes in radians
#define CENTER_X     ( 270 )                          //!< Center of the carousel: X
#define CENTER_Y     ( 270 )                          //!< Center of the carousel: Y
#define RADIUS       ( 140 )                          //!< Radius of the carousel
#define TAP_MOVE     ( 20.0f )                        //!< Distance from the first point under which a touch is a tap, in pixels
#define IDLE_MS      ( 3000 )                         //!< Time without touch before the carousel turns by itself

//! A dish of the menu
struct Dish
{
  const char* pName; //!< Name of the dish
  int32_t Price;     //!< Price in euros
  uint32_t Color;    //!< Color of its disc
};

static const Dish Dishes[ITEM_COUNT] =
{
  { "Pizza",   9,  RGB(230, 150, 50) },
  { "Pasta",   8,  RGB(240, 210, 110) },
  { "Burger",  11, RGB(170, 100, 50) },
  { "Salad",   6,  RGB(70, 190, 80) },
  { "Soup",    5,  RGB(220, 90, 50) },
  { "Steak",   17, RGB(150, 50, 50) },
  { "Fish",    14, RGB(90, 160, 220) },
  { "Dessert", 7,  RGB(220, 110, 170) },
};

//! Tags
enum
{
  TAG_CLEAR = 2,
  TAG_ITEM0 = 10,
};

static float    Rotation = 0.0f;       //!< Angle of the carousel in radians (the dish i is at the front when Rotation = -i * ITEM_STEP)
static int32_t  Order[ITEM_COUNT];     //!< Count of each dish ordered
static bool     Down      = false;     //!< A finger was on the screen at the previous frame
static int16_t  StartX, LastX;         //!< Position of the finger at the start of the touch and at the previous frame
static float    Moved;                 //!< Farthest horizontal distance of the finger from its first point
static int32_t  StartTag;              //!< Tag at the start of the touch
static uint32_t IdleSince = 0;         //!< Time of the last touch

//-----------------------------------------------------------------------------





//=============================================================================
// Dish at the front of the carousel
//=============================================================================
static int32_t Front(void)
{
  const int32_t Index = (int32_t)floorf(-Rotation / ITEM_STEP + 0.5f); // floorf(): the angle can be of both signs
  return ((Index % ITEM_COUNT) + ITEM_COUNT) % ITEM_COUNT;
}


//=============================================================================
// Follow the finger: drag of the carousel, tap, automatic rotation
//=============================================================================
static void UpdateCarousel(void)
{
  int16_t TouchX, TouchY;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const uint8_t Tag = TouchTag();
  if (Touched && (Down == false))
  {
    Down     = true;
    StartX   = LastX = TouchX;
    Moved    = 0;
    StartTag = Tag;
  }
  else if (Touched && Down)
  {
    if (StartTag == 0) StartTag = Tag;                          // The tag of a new touch comes one frame after its position
    Rotation += (float)(TouchX - LastX) * 0.012f;
    const float Distance = fabsf((float)(TouchX - StartX));
    if (Distance > Moved) Moved = Distance;                     // Not a sum of the moves: the noise of a still finger does not add up
    LastX     = TouchX;
    IdleSince = millis();
  }
  else if ((Touched == false) && Down)                          // Release: a tap or the end of a drag
  {
    Down      = false;
    IdleSince = millis();
    if (Moved < TAP_MOVE)
    {
      if (StartTag == TAG_CLEAR) memset(Order, 0, sizeof Order);
      else if (StartTag == TAG_ITEM0 + Front())
      {
        ++Order[Front()];
        Note(76, FT8XX_SOUND_CLICK);
      }
    }
  }
  if (Down == false)
  {
    if (millis() - IdleSince > IDLE_MS) Rotation -= 0.006f;     // Without touch the carousel turns by itself
    else Rotation += (roundf(Rotation / ITEM_STEP) * ITEM_STEP - Rotation) * 0.12f; // Otherwise it settles on the nearest dish, in the turn where it is
  }
}


//=============================================================================
// Draw the dishes from the back to the front: the depth is cos(angle), the dish with the biggest cos is at the front
//=============================================================================
static void DrawCarousel(void)
{
  int32_t Sorted[ITEM_COUNT];
  float Depth[ITEM_COUNT];
  for (int32_t z = 0; z < ITEM_COUNT; ++z)
  {
    Sorted[z] = z;
    Depth[z]  = cosf(Rotation + z * ITEM_STEP);
  }
  for (int32_t First = 0; First < ITEM_COUNT - 1; ++First)
    for (int32_t Second = First + 1; Second < ITEM_COUNT; ++Second)
      if (Depth[Sorted[First]] > Depth[Sorted[Second]])
      {
        const int32_t Swap = Sorted[First];
        Sorted[First]  = Sorted[Second];
        Sorted[Second] = Swap;
      }

  for (int32_t z = 0; z < ITEM_COUNT; ++z)
  {
    const int32_t Item = Sorted[z];
    const float Angle  = Rotation + Item * ITEM_STEP;
    const float Nearness = cosf(Angle);
    const float PosX   = CENTER_X + RADIUS * sinf(Angle) * 1.2f;
    const float PosY   = CENTER_Y + 40.0f * Nearness - 40.0f;
    const float Radius = 38.0f + 32.0f * (Nearness + 1.0f) / 2.0f;
    CMDS(FT8XX_TAG(TAG_ITEM0 + Item));
    const uint32_t Color = Dishes[Item].Color;
    const float Shade = 0.45f + 0.55f * (Nearness + 1.0f) / 2.0f;
    Disc(PosX, PosY, Radius, RGB((int32_t)(((Color >> 16) & 0xFF) * Shade), (int32_t)(((Color >> 8) & 0xFF) * Shade), (int32_t)((Color & 0xFF) * Shade)));
    Disc(PosX, PosY, Radius * 0.55f, RGB(255, 255, 255));
    Disc(PosX, PosY, Radius * 0.4f, Dishes[Item].Color);
    White();
    Text((int16_t)PosX, (int16_t)(PosY + Radius + 14), (Nearness > 0.5f) ? 28 : 26, FT8XX_TEXT_OPT_CENTER, "%s", Dishes[Item].pName);
    CMDS(FT8XX_TAG(0));                             // After the whole dish: a touch on any part of it is a touch on the dish
  }
  Text(CENTER_X, 430, 29, FT8XX_TEXT_OPT_CENTER, "%s: %d EUR (tap to order)", Dishes[Front()].pName, (int)Dishes[Front()].Price);
}


//=============================================================================
// Draw the order list, the total and the "Clear" button
//=============================================================================
static void DrawOrder(void)
{
  Rect(540, 20, 790, 460, RGB(20, 10, 5));
  White();
  Text(665, 40, 30, FT8XX_TEXT_OPT_CENTER, "Order");
  int32_t PosY  = 80;
  int32_t Total = 0;
  for (int32_t z = 0; z < ITEM_COUNT; ++z)
    if (Order[z] > 0)
    {
      Text(555, PosY, 28, FT8XX_TEXT_OPT_CENTERY, "%dx %s", (int)Order[z], Dishes[z].pName);
      Text(775, PosY, 28, FT8XX_TEXT_OPT_CENTERY | FT8XX_TEXT_OPT_RIGHTX, "%d", (int)(Order[z] * Dishes[z].Price));
      Total += Order[z] * Dishes[z].Price;
      PosY  += 34;
    }
  Text(555, 400, 29, FT8XX_TEXT_OPT_CENTERY, "Total");
  Text(775, 400, 29, FT8XX_TEXT_OPT_CENTERY | FT8XX_TEXT_OPT_RIGHTX, "%d EUR", (int)Total);
  BgColor(RGB(90, 40, 20));
  FgColor(RGB(160, 70, 30));
  CMDS(FT8XX_TAG(TAG_CLEAR));
  Button(600, 420, 130, 34, 27, FT8XX_OBJECT_OPT_3D, "Clear");
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppRestaurant", true, true);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  UpdateCarousel();

  FrameBegin(40, 20, 10);
  Text(CENTER_X, 24, 30, FT8XX_TEXT_OPT_CENTER, "Menu");
  DrawCarousel();
  DrawOrder();
  FrameEnd();
  AppPoll();
}
