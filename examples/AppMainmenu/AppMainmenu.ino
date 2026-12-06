/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Optional: connect a speaker (8 ohms, 1 W) to CN1 of the shield.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 * 7) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppMainmenu.ino
 * @brief   Application note AN_265 "FT_App_Mainmenu", adapted to the driver and to the 800x480 display
 * @details A "desktop" with twelve tiles that scroll with the finger, in three menu styles (the button "Style" at the top changes it):
 *            0 = scrolling menu: one row of big tiles with a gradient,
 *            1 = Android style: pages of 3 x 2 icons with the name under each icon and page dots, the pages snap when the finger is released,
 *            2 = Windows 8 style: flat tiles on two rows with the name inside.
 *          Drag to scroll, tap a tile to open it: the detail screen shows a bigger version of the tile (the original shows a JPEG image) and a "Back" button.
 *          The JPEG icons of the original are replaced by colored tiles with a drawn glyph. Tags: tiles 10 to 21, Style 1, Back 2. A tap is a touch that stays within 20 pixels of its first point.
 *          The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define TILE_COUNT   ( 12 )    //!< Count of tiles
#define TILES_PAGE   ( 6 )     //!< Count of tiles of a page
#define TAP_MOVE     ( 20.0f ) //!< Distance from the first point under which a touch is a tap, in pixels

//! Tags
enum
{
  TAG_STYLE = 1,
  TAG_BACK  = 2,
  TAG_TILE0 = 10,
};

//! Styles of the menu
enum
{
  STYLE_SCROLL,
  STYLE_PAGES,
  STYLE_TILES,
  STYLE_COUNT,
};

//! A tile of the menu
struct Tile
{
  const char* pName; //!< Name of the tile
  uint32_t Color;    //!< Color of the tile
};

//! Position and size of a tile
struct Area
{
  int32_t X, Y, Width, Height;
};

static const Tile Tiles[TILE_COUNT] =
{
  { "Phone",    RGB(40, 170, 80) },
  { "Mail",     RGB(60, 120, 220) },
  { "Camera",   RGB(90, 90, 100) },
  { "Music",    RGB(230, 90, 60) },
  { "Maps",     RGB(60, 180, 160) },
  { "Clock",    RGB(150, 80, 200) },
  { "Games",    RGB(220, 160, 30) },
  { "Settings", RGB(110, 120, 140) },
  { "Photos",   RGB(220, 70, 120) },
  { "Notes",    RGB(200, 190, 60) },
  { "Weather",  RGB(70, 150, 230) },
  { "Store",    RGB(30, 130, 90) },
};

static int32_t Style  = STYLE_SCROLL; //!< Style of the menu
static int32_t Opened = -1;           //!< Tile opened, -1 = none
static float   Offset = 0.0f;         //!< Scroll in pixels
static bool    Down   = false;        //!< A finger was on the screen at the previous frame
static int16_t StartX, LastX;         //!< Position of the finger at the start of the touch and at the previous frame
static int32_t StartTag;              //!< Tag at the start of the touch
static float   Moved;                 //!< Farthest horizontal distance of the finger from its first point
static uint8_t LastTag = 0;           //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Position of the tile 'index' in the content of the style (before the scroll)
//=============================================================================
static Area Place(int32_t index, int32_t style)
{
  Area Result;
  if (style == STYLE_SCROLL) Result = { 40 + index * 200, 150, 180, 180 };
  else if (style == STYLE_PAGES)
  {
    const int32_t Page = index / TILES_PAGE;
    const int32_t Cell = index % TILES_PAGE;
    Result = { Page * SCREEN_W + 100 + (Cell % 3) * 220, 100 + (Cell / 3) * 190, 130, 130 };
  }
  else Result = { 30 + (index / 2) * 200, 90 + (index % 2) * 190, 180, 180 };
  return Result;
}


//=============================================================================
// Width of the content of a style
//=============================================================================
static int32_t ContentWidth(int32_t style)
{
  if (style == STYLE_SCROLL) return 40 + TILE_COUNT * 200;
  if (style == STYLE_PAGES) return 2 * SCREEN_W;
  return 30 + (TILE_COUNT / 2) * 200;
}


//=============================================================================
// A simple drawn glyph per tile, of size 'size'
//=============================================================================
static void Glyph(int32_t index, float centerX, float centerY, float size, uint32_t rgb)
{
  switch (index % 6)
  {
    case 0:
      Disc(centerX, centerY, size, rgb);
      break;
    case 1:
      Rect((int32_t)(centerX - size), (int32_t)(centerY - size * 0.7f), (int32_t)(centerX + size), (int32_t)(centerY + size * 0.7f), rgb);
      break;
    case 2:
      Line(centerX - size, centerY + size, centerX, centerY - size, size * 0.35f, rgb);
      Line(centerX, centerY - size, centerX + size, centerY + size, size * 0.35f, rgb);
      break;
    case 3:
      Line(centerX - size, centerY, centerX + size, centerY, size * 0.35f, rgb);
      Line(centerX, centerY - size, centerX, centerY + size, size * 0.35f, rgb);
      break;
    case 4:
      Disc(centerX - size * 0.5f, centerY, size * 0.6f, rgb);
      Disc(centerX + size * 0.5f, centerY, size * 0.6f, rgb);
      break;
    default:
      Line(centerX - size, centerY - size, centerX + size, centerY + size, size * 0.35f, rgb);
      Line(centerX - size, centerY + size, centerX + size, centerY - size, size * 0.35f, rgb);
      break;
  }
}


//=============================================================================
// Touch on the menu: drag to scroll, tap to open
//=============================================================================
static void ProcessMenuTouch(bool touched, int16_t touchX, uint8_t tag)
{
  if (touched && (Down == false))                   // Touch down
  {
    Down     = true;
    StartX   = LastX = touchX;
    StartTag = tag;
    Moved    = 0;
  }
  else if (touched && Down)                         // Drag
  {
    if (StartTag == 0) StartTag = tag;              // The tag of a new touch comes one frame after its position
    Offset -= (float)(touchX - LastX);
    const float Distance = fabsf((float)(touchX - StartX));
    if (Distance > Moved) Moved = Distance;         // Not a sum of the moves: the noise of a still finger does not add up
    LastX   = touchX;
  }
  else if ((touched == false) && Down)              // Release
  {
    Down = false;
    if (Moved < TAP_MOVE)
    {
      if (StartTag == TAG_STYLE)
      {
        Style  = (Style + 1) % STYLE_COUNT;
        Offset = 0;
      }
      else if ((StartTag >= TAG_TILE0) && (StartTag < TAG_TILE0 + TILE_COUNT)) Opened = StartTag - TAG_TILE0;
    }
    else if (Style == STYLE_PAGES) Offset = (float)((int32_t)(Offset / SCREEN_W + 0.5f) * SCREEN_W); // Pages snap
  }
  float OffsetMax = (float)(ContentWidth(Style) - SCREEN_W);
  if (OffsetMax < 0) OffsetMax = 0;
  if (Offset < 0) Offset = 0;
  if (Offset > OffsetMax) Offset = OffsetMax;
}


//=============================================================================
// Draw a tile in the current style
//=============================================================================
static void DrawTile(int32_t index, int32_t x, int32_t y, int32_t width, int32_t height)
{
  CMDS(FT8XX_TAG(TAG_TILE0 + index));
  if (Style == STYLE_SCROLL)
  {
    CMDS(FT8XX_SCISSOR_XY(x, y), FT8XX_SCISSOR_SIZE(width, height));
    Gradient(x, y, Tiles[index].Color, x + width, y + height, RGB(0, 0, 0));
    CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
    Glyph(index, x + width / 2.0f, y + height / 2.0f - 15, 40, RGB(255, 255, 255));
    White();
    Text(x + width / 2, y + height - 22, 28, FT8XX_TEXT_OPT_CENTER, "%s", Tiles[index].pName);
  }
  else if (Style == STYLE_PAGES)
  {
    Rect(x, y, x + width, y + height, Tiles[index].Color);
    Glyph(index, x + width / 2.0f, y + height / 2.0f, 34, RGB(255, 255, 255));
    White();
    Text(x + width / 2, y + height + 22, 27, FT8XX_TEXT_OPT_CENTER, "%s", Tiles[index].pName);
  }
  else
  {
    Rect(x, y, x + width, y + height, Tiles[index].Color);
    Glyph(index, x + width / 2.0f, y + height / 2.0f - 15, 34, RGB(255, 255, 255));
    White();
    Text(x + 10, y + height - 24, 28, FT8XX_TEXT_OPT_CENTERY, "%s", Tiles[index].pName);
  }
  CMDS(FT8XX_TAG(0));                               // After the glyph and the name: a touch on them is a touch on the tile
}


//=============================================================================
// Draw the menu: visible tiles, page dots and style button
//=============================================================================
static void DrawMenu(void)
{
  for (int32_t z = 0; z < TILE_COUNT; ++z)
  {
    Area Position = Place(z, Style);
    Position.X -= (int32_t)Offset;
    if ((Position.X + Position.Width < 0) || (Position.X > SCREEN_W)) continue;
    DrawTile(z, Position.X, Position.Y, Position.Width, Position.Height);
  }
  if (Style == STYLE_PAGES)                         // Page dots
    for (int32_t Page = 0; Page < 2; ++Page)
      Disc(SCREEN_W / 2.0f - 15 + Page * 30, 440, 6, ((int32_t)(Offset / SCREEN_W + 0.5f) == Page) ? RGB(255, 255, 255) : RGB(90, 90, 110));
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  CMDS(FT8XX_TAG(TAG_STYLE));
  Button(20, 15, 150, 50, 28, FT8XX_OBJECT_OPT_3D, (Style == STYLE_SCROLL) ? "Style: scroll" : (Style == STYLE_PAGES) ? "Style: pages" : "Style: tiles");
  CMDS(FT8XX_TAG(0));
  White();
  Text(SCREEN_W - 20, 40, 27, FT8XX_TEXT_OPT_CENTERY | FT8XX_TEXT_OPT_RIGHTX, "drag to scroll, tap to open");
}


//=============================================================================
// Draw the detail screen of the opened tile
//=============================================================================
static void DrawDetail(void)
{
  CMDS(FT8XX_SCISSOR_XY(150, 60), FT8XX_SCISSOR_SIZE(500, 340));
  Gradient(150, 60, Tiles[Opened].Color, 650, 400, RGB(0, 0, 0));
  CMDS(FT8XX_SCISSOR_XY(0, 0), FT8XX_SCISSOR_SIZE(SCREEN_W, SCREEN_H));
  Glyph(Opened, 400, 200, 90, RGB(255, 255, 255));
  White();
  Text(400, 340, 31, FT8XX_TEXT_OPT_CENTER, "%s", Tiles[Opened].pName);
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  CMDS(FT8XX_TAG(TAG_BACK));
  Button(325, 415, 150, 50, 29, FT8XX_OBJECT_OPT_3D, "Back");
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppMainmenu", true, true);
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Touch -------------------------------------------
  int16_t TouchX, TouchY;
  const bool Touched = TouchPoint(&TouchX, &TouchY);
  const uint8_t Tag = TouchTag();
  if (Opened < 0) ProcessMenuTouch(Touched, TouchX, Tag);
  else
  {
    if ((Tag != LastTag) && (Tag == TAG_BACK))
    {
      Opened   = -1;
      Down     = true;                              // The touch of "Back" ends on the menu: it must not open the tile under the finger
      StartTag = TAG_BACK;
      StartX   = LastX = TouchX;
      Moved    = 0;
    }
    LastTag = Tag;
  }

  const bool Windows = (Style == STYLE_TILES);
  FrameBegin(Windows ? 30 : 15, Windows ? 30 : 20, Windows ? 60 : 40);
  if (Opened < 0) DrawMenu();
  else DrawDetail();
  FrameEnd();
  AppPoll();
}
