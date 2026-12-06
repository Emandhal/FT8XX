/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 * 6) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppSketch.ino
 * @brief   Application note AN_270 "FT_App_Sketch", adapted to the driver and to the 800x480 display
 * @details Draw with a finger. CMD_SKETCH makes the co-processor write the touch points as lines in a bitmap of the RAM_G (L8 format: 1 byte per pixel, 640 x 320 = 200 KB),
 *          and the display list shows this bitmap as a mask colored by COLOR_RGB. The buttons change the color of the ink and clear the bitmap (CMD_MEMZERO).
 *          The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PAD_X      ( 80 )                    //!< Drawing area on the screen: left
#define PAD_Y      ( 60 )                    //!< Drawing area on the screen: top
#define PAD_W      ( 640 )                   //!< Drawing area on the screen: width
#define PAD_H      ( 320 )                   //!< Drawing area on the screen: height
#define PAD_ADDR   ( 0UL )                   //!< RAM_G address of the bitmap (the screen copy of 's' is at the end of the RAM_G: no overlap)
#define PAD_SIZE   ( (uint32_t)PAD_W * PAD_H ) //!< Size of the bitmap in bytes
#define INK_COUNT  ( 5 )                     //!< Count of the inks

//! Tags of the buttons
enum
{
  TAG_CLEAR  = 10,
  TAG_COLOR0 = 20,
};

static const uint32_t Inks[INK_COUNT] = { 0xFFFF00, 0x00FF00, 0xFF4040, 0x40C0FF, 0xFFFFFF }; //!< Colors of the inks
static uint32_t Ink     = 0xFFFF00;                                                         //!< Color of the ink
static uint8_t  LastTag = 0;                                                                //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Clear the bitmap of the drawing area
//=============================================================================
static void ClearPad(void)
{
  CMDS(FT8XX_CMD(FT8XX_CMD_MEMZERO), FT8XX_PARAM_TO_UINT32(PAD_ADDR), FT8XX_PARAM_TO_UINT32(PAD_SIZE));
}


//=============================================================================
// Clear the bitmap and start the sketch of the co-processor in it
//=============================================================================
static void StartSketch(void)
{
  ClearPad();
  CMDS(FT8XX_CMD(FT8XX_CMD_SKETCH), FT8XX_2PARAM_TO_UINT32(PAD_X, PAD_Y), FT8XX_2PARAM_TO_UINT32(PAD_W, PAD_H), FT8XX_PARAM_TO_UINT32(PAD_ADDR), FT8XX_PARAM_TO_UINT32(FT8XX_BMP_FORMAT_L8));
  AppCheck(FT8XX_CMD_WaitEndGPUprocess(&Dev), "sketch");
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppSketch", false, true);
  StartSketch();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Buttons -----------------------------------------
  const uint8_t Tag = TouchTag();
  if (Tag != LastTag)
  {
    if (Tag == TAG_CLEAR) ClearPad();
    else if ((Tag >= TAG_COLOR0) && (Tag < TAG_COLOR0 + INK_COUNT)) Ink = Inks[Tag - TAG_COLOR0];
    LastTag = Tag;
  }

  FrameBegin(30, 30, 30);
  Rect(PAD_X - 2, PAD_Y - 2, PAD_X + PAD_W + 2, PAD_Y + PAD_H + 2, RGB(90, 90, 90));
  Rect(PAD_X, PAD_Y, PAD_X + PAD_W, PAD_Y + PAD_H, RGB(0, 0, 0));

  //--- The bitmap is a mask (L8) in the color of the ink
  CMDS(FT8XX_BITMAP_SOURCE(PAD_ADDR), FT8XX_BITMAP_LAYOUT(FT8XX_BMP_FORMAT_L8, PAD_W, PAD_H), FT8XX_BITMAP_LAYOUT_H(PAD_W >> 10, PAD_H >> 9),
       FT8XX_BITMAP_SIZE(0, 0, 0, PAD_W & 0x1FF, PAD_H & 0x1FF), FT8XX_BITMAP_SIZE_H(PAD_W >> 9, PAD_H >> 9),
       FT8XX_COLOR_RGB((Ink >> 16) & 0xFF, (Ink >> 8) & 0xFF, Ink & 0xFF), FT8XX_BEGIN(FT8XX_PRIM_OP_BITMAPS), FT8XX_VERTEX2F(PAD_X * 16, PAD_Y * 16), FT8XX_END);
  White();
  Text(SCREEN_W / 2, 30, 30, FT8XX_TEXT_OPT_CENTER, "Sketch: draw with your finger");

  //--- Inks and clear button ---------------------------
  for (int32_t z = 0; z < INK_COUNT; ++z)
  {
    CMDS(FT8XX_TAG(TAG_COLOR0 + z));
    Rect(PAD_X + z * 70, PAD_Y + PAD_H + 22, PAD_X + z * 70 + 56, PAD_Y + PAD_H + 62, Inks[z]);
  }
  CMDS(FT8XX_TAG(TAG_CLEAR));
  Button(PAD_X + PAD_W - 140, PAD_Y + PAD_H + 22, 140, 40, 29, FT8XX_OBJECT_OPT_3D, "Clear");
  CMDS(FT8XX_TAG(0));
  FrameEnd();
  AppPoll();
}
