/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the values. Send 'h' / 'H' or 'v' / 'V' to move the picture without the touch, 's' to get a copy of the screen.
 * 6) At the start, tap the three dots of the touch calibration (30 s each), then move the picture.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    ScreenOffsets.ino
 * @brief   First example to run with a new screen: touch calibration, then the horizontal and vertical offsets of the display
 * @details When the offsets (FT8XX_Config.DisplayConfig.Hoffset and Voffset) do not fit the panel, the picture is shifted: one side is cut and a dark band is seen on the other side.
 *          The screen copies cannot show it, only the panel.
 *            1. Touch calibration: tap the three dots. It comes first, so that the arrows of the next page can be touched on any screen (it is skipped when nobody touches).
 *            2. Offsets: five frames are drawn from the edges of the picture to the center: white (on the edge), red, green, blue and yellow, 10 pixels apart. Four arrows move the
 *               picture one pixel at each touch, and again while they are held. The offsets are correct when the white frame is seen on the four sides.
 *            3. Settings to copy in the files of each example used with this screen, printed on the serial port at each change (the last ones are the good ones):
 *                 FT8XX_Riverdi_RVT50.cpp : Conf.DisplayConfig.Hoffset, Hsync1, Voffset and Vsync1
 *                 FT8XX_TouchMatrix.h     : the line of the screen (APP_SCREEN_INDEX), the matrix of the calibration moved by the same offsets as the picture
 *          The synchronization pulses must end before the first pixel: Hsync1 and Vsync1 are lowered when the offsets come close to them.
 *          The touch follows the picture: the moved matrix is written in the chip when the screen is released. The 'h', 'H', 'v' and 'V' commands of the serial port move the picture
 *          when the touch cannot be used. The display is used in landscape (ScreenRotation of FT8XX_Riverdi_RVT50.cpp).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define FRAME_COUNT       ( 5 )   //!< Count of frames
#define FRAME_STEP        ( 10 )  //!< Distance between two frames in pixels
#define FRAME_WIDTH       ( 4 )   //!< Width of the lines of a frame in pixels
#define BUTTON_W          ( 110 ) //!< Width of an arrow button
#define BUTTON_H          ( 90 )  //!< Height of an arrow button
#define CHEVRON_DEPTH     ( 14 )  //!< Half depth of the arrow of a button
#define CHEVRON_SIZE      ( 22 )  //!< Half width of the arrow of a button
#define HSYNC_MARGIN      ( 6 )   //!< Pixel clocks kept between the end of the horizontal synchronization pulse and the first pixel
#define VSYNC_MARGIN      ( 1 )   //!< Lines kept between the end of the vertical synchronization pulse and the first line
#define REPEAT_DELAY_MS   ( 500 ) //!< Time of a hold before the arrow repeats
#define REPEAT_PERIOD_MS  ( 100 ) //!< Period of the repetition of a held arrow

//! Tags of the arrows
enum
{
  TAG_LEFT  = 1,
  TAG_RIGHT = 2,
  TAG_UP    = 3,
  TAG_DOWN  = 4,
};

//! An arrow button
struct Arrow
{
  uint8_t Tag;          //!< Tag of the button
  int16_t X, Y;         //!< Center of the button
  int16_t DirX, DirY;   //!< Direction of the arrow
};

static const uint32_t FrameColors[FRAME_COUNT] = { 0xFFFFFF, 0xFF2020, 0x20E020, 0x30A0FF, 0xFFE000 }; //!< White, red, green, blue, yellow

static const Arrow Arrows[] =
{
  { TAG_LEFT , 240, 240, -1,  0 },
  { TAG_RIGHT, 560, 240,  1,  0 },
  { TAG_UP   , 400, 140,  0, -1 },
  { TAG_DOWN , 400, 340,  0,  1 },
};

static FT8XX_DisplayConfig Display;          //!< Configuration of the display, the offsets are changed by the sketch
static int32_t  HOffset      = 0;            //!< Horizontal offset shown
static int32_t  VOffset      = 0;            //!< Vertical offset shown
static uint8_t  LastTag      = 0;            //!< Tag touched at the previous frame
static uint32_t NextRepeatMs = 0;            //!< Time of the next repetition of a held arrow
static FT8XX_TouchTransform Calibrated;      //!< Touch matrix at the offsets of Riverdi_RVT50_Config() (the calibration)
static bool     HasMatrix    = false;        //!< The screen has a matrix: calibrated now, or kept in FT8XX_TouchMatrix.h
static bool     MatrixToMove = false;        //!< The offsets changed since the matrix was written in the chip

//-----------------------------------------------------------------------------





//=============================================================================
// Limit a value
//=============================================================================
static int32_t Limit(int32_t value, int32_t minimum, int32_t maximum)
{
  if (value < minimum) return minimum;
  if (value > maximum) return maximum;
  return value;
}


//=============================================================================
// Step 1: the three dots of the touch calibration, with the offsets of Riverdi_RVT50_Config()
//=============================================================================
static void CalibrateTouch(const FT8XX_Config* pConf)
{
  FT8XX_TouchTransform Matrix;
  Serial.println("Step 1: tap the three dots of the touch calibration");
  HasMatrix = AppStoredMatrix(APP_SCREEN_INDEX, &Matrix); // Written in the chip by the initialization if the screen has its line
  if (FT8XX_TOUCH_Calibrate(&Dev, &pConf->DisplayConfig, &Matrix) == ERR_NONE)
  {
    AppCheck(FT8XX_TOUCH_SetMatrixTransform(&Dev, &Matrix), "SetMatrixTransform");
    HasMatrix = true;
    Serial.println("Touch calibrated");
  }
  else Serial.println("Touch calibration skipped (no touch)");
  AppCheck(FT8XX_TOUCH_GetMatrixTransform(&Dev, &Calibrated), "GetMatrixTransform");
  Serial.println("Step 2: move the picture until the white frame is seen on the 4 sides");
}


//=============================================================================
// The matrix of the calibration for the offsets shown: the picture moved, the coordinates of a point of the panel move the other way
//=============================================================================
static FT8XX_TouchTransform MovedMatrix(void)
{
  FT8XX_TouchTransform Matrix = Calibrated;
  Matrix.TRANSFORM[2] = (uint32_t)((int32_t)Calibrated.TRANSFORM[2] - (HOffset - (int32_t)Display.Hoffset) * 65536); // C: horizontal shift (16.16 fixed point)
  Matrix.TRANSFORM[5] = (uint32_t)((int32_t)Calibrated.TRANSFORM[5] - (VOffset - (int32_t)Display.Voffset) * 65536); // F: vertical shift
  return Matrix;
}


//=============================================================================
// Print the settings to copy in the files of the examples
//=============================================================================
static void PrintSettings(int32_t hSync1, int32_t vSync1)
{
  char Line[200];
  snprintf(Line, sizeof Line, "FT8XX_Riverdi_RVT50.cpp : Conf.DisplayConfig.Hoffset = %d; Conf.DisplayConfig.Hsync1 = %d; Conf.DisplayConfig.Voffset = %d; Conf.DisplayConfig.Vsync1 = %d;",
           (int)HOffset, (int)hSync1, (int)VOffset, (int)vSync1);
  Serial.println(Line);
  if (HasMatrix == false)
  {
    Serial.println("FT8XX_TouchMatrix.h     : touch not calibrated, restart and tap the three dots");
    return;
  }
  const FT8XX_TouchTransform Matrix = MovedMatrix();
  snprintf(Line, sizeof Line, "FT8XX_TouchMatrix.h     : { %ld, %ld, %ld, %ld, %ld, %ld },  /* screen %d */",
           (long)(int32_t)Matrix.TRANSFORM[0], (long)(int32_t)Matrix.TRANSFORM[1], (long)(int32_t)Matrix.TRANSFORM[2],
           (long)(int32_t)Matrix.TRANSFORM[3], (long)(int32_t)Matrix.TRANSFORM[4], (long)(int32_t)Matrix.TRANSFORM[5], (int)APP_SCREEN_INDEX);
  Serial.println(Line);
}


//=============================================================================
// Write the offsets in the chip and print the settings
//=============================================================================
static void ApplyOffsets(void)
{
  HOffset = Limit(HOffset, Display.Hsync0 + 1 + HSYNC_MARGIN, Display.Hcycle - Display.Hsize); // After the pulse, and the line must end before the cycle
  VOffset = Limit(VOffset, Display.Vsync0 + 1 + VSYNC_MARGIN, Display.Vcycle - Display.Vsize);
  const int32_t HSync1 = Limit(Display.Hsync1, 0, HOffset - HSYNC_MARGIN);                     // The configured end of the pulse, lowered if it is too close to the first pixel
  const int32_t VSync1 = Limit(Display.Vsync1, 0, VOffset - VSYNC_MARGIN);
  AppCheck(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_HSYNC1 , (uint32_t)HSync1 ), "REG_HSYNC1");
  AppCheck(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_VSYNC1 , (uint32_t)VSync1 ), "REG_VSYNC1");
  AppCheck(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_HOFFSET, (uint32_t)HOffset), "REG_HOFFSET");
  AppCheck(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_VOFFSET, (uint32_t)VOffset), "REG_VOFFSET");
  MatrixToMove = true;
  PrintSettings(HSync1, VSync1);
}


//=============================================================================
// Move the picture one pixel in the direction of an arrow
//=============================================================================
static void Move(uint8_t tag)
{
  for (size_t z = 0; z < sizeof Arrows / sizeof Arrows[0]; ++z)
  {
    if (Arrows[z].Tag != tag) continue;
    HOffset += Arrows[z].DirX; // A greater offset moves the picture to the right (horizontal) or down (vertical)
    VOffset += Arrows[z].DirY;
    ApplyOffsets();
  }
}


//=============================================================================
// An arrow moves the picture when it is touched, then repeats while it is held. The touch matrix is moved once the screen is released, so a held arrow keeps its tag
//=============================================================================
static void ProcessTouch(void)
{
  const uint8_t Tag = TouchTag();
  const uint32_t Now = millis();
  if ((Tag == 0) && MatrixToMove && HasMatrix)
  {
    const FT8XX_TouchTransform Matrix = MovedMatrix();
    AppCheck(FT8XX_TOUCH_SetMatrixTransform(&Dev, &Matrix), "SetMatrixTransform");
    MatrixToMove = false;
  }
  if (Tag != LastTag)
  {
    LastTag = Tag;
    if (Tag == 0) return;
    Move(Tag);
    NextRepeatMs = Now + REPEAT_DELAY_MS;
  }
  else if ((Tag != 0) && ((int32_t)(Now - NextRepeatMs) >= 0))
  {
    Move(Tag);
    NextRepeatMs = Now + REPEAT_PERIOD_MS;
  }
}


//=============================================================================
// Commands of the serial port: h H v V move the picture, s copies the screen
//=============================================================================
static void ProcessSerial(void)
{
  while (Serial.available())
  {
    switch (Serial.read())
    {
      case 'h': Move(TAG_LEFT);  break;
      case 'H': Move(TAG_RIGHT); break;
      case 'v': Move(TAG_UP);    break;
      case 'V': Move(TAG_DOWN);  break;
      case 's': DumpSnapshot();  break;
      default: break;
    }
  }
}


//=============================================================================
// Draw the frames, from the edges of the picture to the center
//=============================================================================
static void DrawFrames(void)
{
  for (int32_t z = 0; z < FRAME_COUNT; ++z)
  {
    const int32_t Inset = z * FRAME_STEP;
    Rect(Inset, Inset, SCREEN_W - Inset, Inset + FRAME_WIDTH, FrameColors[z]);                       // Top
    Rect(Inset, SCREEN_H - Inset - FRAME_WIDTH, SCREEN_W - Inset, SCREEN_H - Inset, FrameColors[z]); // Bottom
    Rect(Inset, Inset, Inset + FRAME_WIDTH, SCREEN_H - Inset, FrameColors[z]);                       // Left
    Rect(SCREEN_W - Inset - FRAME_WIDTH, Inset, SCREEN_W - Inset, SCREEN_H - Inset, FrameColors[z]); // Right
  }
}


//=============================================================================
// Draw the arrow buttons: a button with a chevron, both with the tag of the arrow
//=============================================================================
static void DrawArrows(uint8_t tag)
{
  for (size_t z = 0; z < sizeof Arrows / sizeof Arrows[0]; ++z)
  {
    const Arrow& Item = Arrows[z];
    BgColor(RGB(20, 20, 70));
    FgColor((tag == Item.Tag) ? RGB(240, 140, 20) : RGB(40, 100, 180));
    CMDS(FT8XX_TAG(Item.Tag));
    White();
    Button(Item.X - BUTTON_W / 2, Item.Y - BUTTON_H / 2, BUTTON_W, BUTTON_H, 27, FT8XX_OBJECT_OPT_3D, "");
    const int32_t TipX  = Item.X + Item.DirX * CHEVRON_DEPTH;
    const int32_t TipY  = Item.Y + Item.DirY * CHEVRON_DEPTH;
    const int32_t BackX = Item.X - Item.DirX * CHEVRON_DEPTH;
    const int32_t BackY = Item.Y - Item.DirY * CHEVRON_DEPTH;
    Line(BackX + Item.DirY * CHEVRON_SIZE, BackY + Item.DirX * CHEVRON_SIZE, TipX, TipY, 5.0f, 0xFFFFFF);
    Line(BackX - Item.DirY * CHEVRON_SIZE, BackY - Item.DirX * CHEVRON_SIZE, TipX, TipY, 5.0f, 0xFFFFFF);
  }
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("ScreenOffsets", false, false);          // The calibration is done below, even if the screen has its matrix
  const FT8XX_Config Conf = Riverdi_RVT50_Config(); // Its offsets are the starting values
  Display = Conf.DisplayConfig;
  HOffset = Display.Hoffset;
  VOffset = Display.Voffset;
  CalibrateTouch(&Conf);
  ApplyOffsets();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  ProcessSerial();
  ProcessTouch();

  FrameBegin(20, 20, 70);
  DrawFrames();
  DrawArrows(LastTag);
  White();
  Text(SCREEN_W / 2, 70, 29, FT8XX_TEXT_OPT_CENTER, "Screen offsets");
  Text(SCREEN_W / 2, 220, 31, FT8XX_TEXT_OPT_CENTER, "H %d", (int)HOffset);
  Text(SCREEN_W / 2, 265, 31, FT8XX_TEXT_OPT_CENTER, "V %d", (int)VOffset);
  Text(SCREEN_W / 2, 412, 27, FT8XX_TEXT_OPT_CENTER, "Move the picture until the white frame is seen on the 4 sides");
  FrameEnd();
}
