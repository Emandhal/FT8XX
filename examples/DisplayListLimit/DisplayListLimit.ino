/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the results.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    DisplayListLimit.ino
 * @brief   What happens when a frame has more display list commands than the chip can hold
 * @details The display list memory (RAM_DL) is 8 KB = 2048 commands (FT8XX_DL_MAX_ENTRIES, the final DISPLAY included). A longer frame puts the co-processor in error: the driver resets it
 *          and returns ERR__COPROCESSOR_ERROR (0x38), the frame is lost and the next one is drawn normally. With -DFT8XX_CHECK_DL_OVERFLOW the driver refuses the command that does not fit
 *          (ERR__OVERFLOW, nothing is sent) and the frame in progress is finished with what it holds: FT8XX_EndDisplayList() and FT8XX_SwapDisplayList() are never refused.
 *          This example sends frames of 500 to 6000 point vertices (1 vertex = 1 command) and for each one prints the errors returned, FT8XX_GetDisplayListUsage() (REG_CMD_DL, in bytes:
 *          4 per command, saturated at 8191), the number of commands accepted and whether the chip still answers (REG_ID). This example is about the size of the display list: a long frame that
 *          fits can still exceed the time of a line of the screen (about 1700 commands with the timings of the RVT50) and show artifacts. Compare the two builds:
 *            .\\examples.ps1 flash DisplayListLimit due COM3                                   (unchecked: ERR__COPROCESSOR_ERROR)
 *            .\\examples.ps1 flash DisplayListLimit due COM3 -Defines FT8XX_CHECK_DL_OVERFLOW  (checked: ERR__OVERFLOW, the frame is finished)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define VERTICES_PER_SEND  ( 64 ) //!< Count of vertices of a call of FT8XX_CMD_SendCommands()

//-----------------------------------------------------------------------------





//=============================================================================
// Read a register of the chip
//=============================================================================
static uint32_t ReadReg(eFT8XX_Registers address)
{
  uint32_t Value = 0;
  (void)FT8XX_ReadRegister(&Dev, address, &Value);
  return Value;
}


//=============================================================================
// Print an error in hexadecimal after a label
//=============================================================================
static void PrintError(const char* label, eERRORRESULT error)
{
  Serial.print(label);
  Serial.print((unsigned long)error, HEX);
}


//=============================================================================
// Send a frame of 'vertices' point vertices and print the results
//=============================================================================
static void Frame(uint32_t vertices)
{
  //--- Start of the frame ------------------------------
  eERRORRESULT Error = FT8XX_StartDisplayList(&Dev);
  if (Error == ERR_NONE)
  {
    const uint32_t Start[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 0), FT8XX_CLEAR(1, 1, 1), FT8XX_COLOR_RGB(255, 255, 255), FT8XX_POINT_SIZE(16 * 2), FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS) };
    Error = FT8XX_CMD_SendCommands(&Dev, Start, 5);
  }

  //--- Vertices ----------------------------------------
  uint32_t Sent = 0;
  while ((Error == ERR_NONE) && (Sent < vertices))
  {
    uint32_t Buffer[VERTICES_PER_SEND];
    const uint32_t Count = (vertices - Sent > VERTICES_PER_SEND) ? VERTICES_PER_SEND : (vertices - Sent);
    for (uint32_t z = 0; z < Count; ++z) Buffer[z] = FT8XX_VERTEX2F(((Sent + z) % 780 + 10) * 16, (((Sent + z) / 780) % 460 + 10) * 16);
    Error = FT8XX_CMD_SendCommands(&Dev, Buffer, Count);
    if (Error == ERR_NONE) Sent += Count;
  }
  const eERRORRESULT SendError = Error;
  if (Error == ERR_NONE)
  {
    const uint32_t End[] = { FT8XX_END };
    Error = FT8XX_CMD_SendCommands(&Dev, End, 1);
  }

  //--- End of the frame (never refused by the overflow check)
  const eERRORRESULT EndError  = FT8XX_EndDisplayList(&Dev);
  const eERRORRESULT SwapError = FT8XX_SwapDisplayList(&Dev);
  const eERRORRESULT WaitError = FT8XX_CMD_WaitEndGPUprocess(&Dev);
  uint16_t Used = 0;
  (void)FT8XX_GetDisplayListUsage(&Dev, &Used);

  //--- Results -----------------------------------------
  Serial.print(vertices);
  PrintError(" vertices: send 0x", SendError);
  PrintError(", end 0x", EndError);
  PrintError(", swap 0x", SwapError);
  PrintError(", wait 0x", WaitError);
  Serial.print(", accepted ");
  Serial.print(Sent);
  Serial.print(", usage ");
  Serial.print(Used);
  Serial.print(" bytes (= ");
  Serial.print(Used / 4);
  Serial.print(" commands), REG_ID = 0x");
  Serial.println(ReadReg(RegFT8XX_REG_ID), HEX);
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("DisplayListLimit", false, false);
#ifdef FT8XX_CHECK_DL_OVERFLOW
  Serial.println("Built with FT8XX_CHECK_DL_OVERFLOW: a command that does not fit is refused (ERR__OVERFLOW = 0x" + String((unsigned long)ERR__OVERFLOW, HEX) + ")");
#else
  Serial.println("Built without FT8XX_CHECK_DL_OVERFLOW: the co-processor goes in error (ERR__COPROCESSOR_ERROR = 0x38)");
#endif
  static const uint32_t Counts[] = { 500, 1000, 2000, 2040, 2041, 2042, 2100, 3000, 6000 };
  for (size_t z = 0; z < sizeof Counts / sizeof Counts[0]; ++z)
  {
    Frame(Counts[z]);
    delay(200);
  }
  Frame(100);
  Serial.println("=== done ===");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  AppPoll();
}
