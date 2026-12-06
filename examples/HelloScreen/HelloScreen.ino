/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the messages.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    HelloScreen.ino
 * @brief   The first example of the FT8XX driver
 * @details What it shows:
 *            1. Port_Begin() + Port_Attach() + Init_FT8XX(): how the driver is started (see FT8XX_Port_Due.cpp and FT8XX_Port_Giga.cpp for the SPI, PD pin and time functions)
 *            2. A frame drawn with the driver FUNCTIONS: one call = one command sent to the co-processor
 *            3. A frame drawn with the command MACROS: the commands are put in an array and sent in one go
 *            4. How to read the screen back (CMD_SNAPSHOT2) to check what was really drawn, without looking at the screen
 *            5. A small animation with a text that changes at each frame (printf format)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define SCREEN_W    ( 800 )       //!< Width of the screen
#define SCREEN_H    ( 480 )       //!< Height of the screen
#define SNAP_ADDR   ( 0x44800UL ) //!< At the end of the 1 MB of RAM_G (800 x 480 x 2 = 768000 bytes)
#define PI_F        ( 3.14159265f ) //!< Pi

static FT8XX Dev; //!< The driver structure: SPI, PD pin, time functions, chip state

//-----------------------------------------------------------------------------





//=============================================================================
// Error handling: every function of the driver returns an eERRORRESULT (ERR_NONE = 0 when everything is fine)
//=============================================================================
static void Check(eERRORRESULT error, const char* what)
{
  if (error == ERR_NONE) return;
  Serial.print("ERROR in ");
  Serial.print(what);
  Serial.print(": 0x");
  Serial.println((unsigned long)error, HEX);
  while (true) delay(1000);                     // Stop here: nothing useful can be done without the chip
}


//=============================================================================
// Start of a frame. A frame is a display list: StartDisplayList() ... commands ... EndDisplayList() + SwapDisplayList()
//=============================================================================
static void FrameBegin(uint8_t red, uint8_t green, uint8_t blue)
{
  const uint32_t Clear[] = { FT8XX_CLEAR_COLOR_RGB(red, green, blue), FT8XX_CLEAR(1, 1, 1) }; // Background color, then clear the color, stencil and tag buffers
  Check(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  Check(FT8XX_CMD_SendCommands(&Dev, Clear, sizeof Clear / sizeof Clear[0]), "clear");
}


//=============================================================================
// End of a frame. The screen shows the new list when the swap is done. WaitEndGPUprocess() waits for the co-processor to have executed everything
//=============================================================================
static void FrameEnd(void)
{
  Check(FT8XX_EndDisplayList(&Dev), "EndDisplayList");
  Check(FT8XX_SwapDisplayList(&Dev), "SwapDisplayList");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "WaitEndGPUprocess");
}


//=============================================================================
// Read the screen back: CMD_SNAPSHOT2 copies the displayed image in the RAM_G (RGB565, 2 bytes per pixel)
//=============================================================================
static void Snapshot(void)
{
  delay(100);                                   // The snapshot is taken at the next frame: wait a few frames (60 Hz) after the swap
  const uint32_t Commands[] = { FT8XX_CMD(FT8XX_CMD_SNAPSHOT2), FT8XX_PARAM_TO_UINT32(7 /* RGB565 */), FT8XX_PARAM_TO_UINT32(SNAP_ADDR),
                                FT8XX_2PARAM_TO_UINT32(0, 0), FT8XX_2PARAM_TO_UINT32(SCREEN_W, SCREEN_H) }; // x, y, width, height
  Check(FT8XX_CMD_SendCommands(&Dev, Commands, sizeof Commands / sizeof Commands[0]), "CMD_SNAPSHOT2");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "snapshot");
}


//=============================================================================
// Pixel of the snapshot in the RAM_G
//=============================================================================
static uint16_t PixelRGB565(uint16_t x, uint16_t y)
{
  const uint32_t Address = SNAP_ADDR + ((uint32_t)y * SCREEN_W + x) * 2u;
  uint32_t Word = 0;                            // The address of a register carries its size: FT8XX_REG_BITS(32)
  Check(FT8XX_ReadRegister(&Dev, (eFT8XX_Registers)(FT8XX_REG_BITS(32) (Address & ~3UL)), &Word), "read RAM_G");
  return (uint16_t)(((Address & 2u) != 0) ? (Word >> 16) : (Word & 0xFFFFu));
}


//=============================================================================
// Check the color of a pixel of the snapshot
//=============================================================================
static bool ExpectPixel(uint16_t x, uint16_t y, uint8_t red, uint8_t green, uint8_t blue, const char* what)
{
  const uint16_t Expected = (uint16_t)(((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3));
  const uint16_t Got = PixelRGB565(x, y);
  Serial.print((Got == Expected) ? "  [ok]   " : "  [FAIL] ");
  Serial.print("pixel (");
  Serial.print(x);
  Serial.print(",");
  Serial.print(y);
  Serial.print(") ");
  Serial.print(what);
  Serial.print(": 0x");
  Serial.print(Got, HEX);
  if (Got != Expected)
  {
    Serial.print(" (expected 0x");
    Serial.print(Expected, HEX);
    Serial.print(")");
  }
  Serial.println();
  return (Got == Expected);
}

//-----------------------------------------------------------------------------





//=============================================================================
// 1. Start the chip
//=============================================================================
static void StartChip(void)
{
  Port_Begin(false);                                         // Pins of the shield and SPI (false: audio amplifier off)
  Port_Attach(&Dev);                                         // Gives the SPI / PD / time functions of the board to the driver
  FT8XX_Config Conf = Riverdi_RVT50_Config();                // Timings of the display, internal oscillator, 60 MHz, resistive touch
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");              // Reset, clock, display timings, backlight, the first empty frame is shown
  eFT8XX_Devices DeviceId;
  Check(FT8XX_GetDeviceID(&Dev, &DeviceId), "GetDeviceID");
  static const char* const Names[] = { "FT810", "FT811", "FT812", "FT813", "FT800", "FT801" };
  Serial.print("Chip identified: ");
  Serial.println(((unsigned)DeviceId < sizeof Names / sizeof Names[0]) ? Names[DeviceId] : "unknown");
}


//=============================================================================
// 2. A frame with the FUNCTIONS (one call = one command)
//=============================================================================
static void FrameWithFunctions(void)
{
  FrameBegin(0, 0, 64);                                      // Dark blue background
  Check(FT8XX_SetColor(&Dev, 255, 255, 255), "SetColor");    // Drawing color: white
  Check(FT8XX_DrawText(&Dev, SCREEN_W / 2, 40, 31, FT8XX_TEXT_OPT_CENTER, "Hello FT8XX driver"), "DrawText"); // Font 31 is a ROM font, CENTER centers on x,y
  Check(FT8XX_SetColor(&Dev, 255, 0, 0), "SetColor");
  Check(FT8XX_DrawRect(&Dev, 100, 120, 200, 100), "DrawRect"); // x, y, width, height
  Check(FT8XX_SetColor(&Dev, 0, 255, 0), "SetColor");
  Check(FT8XX_DrawCircle(&Dev, 450, 170, 60), "DrawCircle");   // x, y, radius in pixels
  Check(FT8XX_SetLineWidth(&Dev, 16 * 4), "SetLineWidth");     // 1/16 pixel units: 4 pixels
  Check(FT8XX_SetColor(&Dev, 255, 255, 0), "SetColor");
  Check(FT8XX_DrawLine(&Dev, 100, 300, 700, 300), "DrawLine"); // x1, y1, x2, y2
  FrameEnd();
  Serial.println("Frame 1 drawn with the driver functions");
  Snapshot();
  ExpectPixel(150, 150, 255, 0, 0, "inside the red rectangle");
  ExpectPixel(450, 170, 0, 255, 0, "center of the green circle");
  ExpectPixel(400, 300, 255, 255, 0, "on the yellow line");
  ExpectPixel(5, 5, 0, 0, 64, "background");
}


//=============================================================================
// 3. A frame with the MACROS (the commands are in an array, sent at once)
//=============================================================================
static void FrameWithMacros(void)
{
  // The macros build 32-bit commands: no function call, no SPI traffic per command. The array can be kept in flash and sent whenever needed
  FrameBegin(64, 0, 0);                                      // Dark red background
  const uint32_t Commands[] =
  {
    FT8XX_COLOR_RGB(255, 255, 255),
    FT8XX_DRAW_TEXT_START(SCREEN_W / 2, 40, 31, FT8XX_TEXT_OPT_CENTER), FT8XX_TEXT_16("With the macros"), FT8XX_DRAW_TEXT_END, // The text goes by words of 4 characters, FT8XX_TEXT_16 = up to 16 characters
    FT8XX_COLOR_RGB(0, 128, 255), FT8XX_DRAW_RECT(100, 120, 200, 100),
    FT8XX_COLOR_RGB(255, 128, 0), FT8XX_DRAW_CIRCLE(450, 170, 60),
    FT8XX_LINE_WIDTH(16 * 4), FT8XX_COLOR_RGB(0, 255, 255), FT8XX_DRAW_LINE(100, 300, 700, 300),
  };
  Check(FT8XX_CMD_SendCommands(&Dev, Commands, sizeof Commands / sizeof Commands[0]), "send frame 2");
  FrameEnd();
  Serial.println("Frame 2 drawn with the macros");
  Snapshot();
  ExpectPixel(150, 150, 0, 128, 255, "inside the blue rectangle");
  ExpectPixel(450, 170, 255, 128, 0, "center of the orange circle");
  ExpectPixel(400, 300, 0, 255, 255, "on the cyan line");
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  //--- Setup serial port -------------------------------
  Serial.begin(115200);
  const uint32_t Start = millis();
  while ((Serial == false) && (millis() - Start < 2000)) { } // The GIGA and the native port of the Due wait for the terminal
  Serial.println("FT8XX HelloScreen on " PORT_NAME);

  StartChip();
  FrameWithFunctions();
  delay(2000);
  FrameWithMacros();
  delay(2000);
  Serial.println("Animation (frame counter on the screen)...");
}


//=============================================================================
// 5. Animation: a ball and a counter, redrawn at each loop
//=============================================================================
void loop()
{
  static uint32_t FrameCount = 0;
  const int32_t PosX = 60 + (int32_t)(FrameCount * 6u % 680u);
  const int32_t PosY = 240 + (int32_t)(100.0f * sinf((float)FrameCount * 0.1f));
  FrameBegin(0, 0, 0);
  Check(FT8XX_SetColor(&Dev, 255, 255, 255), "SetColor");
  Check(FT8XX_DrawText(&Dev, 20, 20, 29, (setFT8XX_TextOptParam)0, "frame %lu", (unsigned long)FrameCount), "DrawText"); // printf format: the arguments follow
  Check(FT8XX_SetColor(&Dev, 255, 80, 0), "SetColor");
  Check(FT8XX_DrawCircle(&Dev, PosX, PosY, 30), "DrawCircle");
  FrameEnd();
  ++FrameCount;
  delay(16);                                                 // About 60 images per second
}
