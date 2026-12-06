// Unit test of the option FT8XX_ONLY_FT80X: the driver of the FT800 and FT801 alone, built without FT81X.c, against the fake EVE chip of test_FT8XX.c.
// The driver is compiled inside this file, so the option reaches it. The tests of test_FT8XX.c are not run: only its fake chip and its helpers are used.
// TEST-INCLUDES: ..
#define FT8XX_ONLY_FT80X
#include "FT8XX.c"
#include "FT80X.c"
#define main FT8XXtests_AllFamilies // The main() of test_FT8XX.c is only compiled
#include "test_FT8XX.c"
#undef main


//=============================================================================
// Tests of the driver of the FT800 and FT801 alone
//=============================================================================
int main(void)
{
  eERRORRESULT e;

  //-------------------------------------------------------------------------
  printf("[FT8XX_ONLY_FT80X: family]\n");
  { Chip = 3; Setup(); FT8XX_Config c = Conf(); e = Init_FT8XX(&Dev, &c);
    CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED && SpiCalls == 0, "the FT81X family (the default value of FT8XX_Config.Family) is refused, nothing sent"); }
  CHECK(FT8XX_IS_FT80X(0u), "every device is a FT80X for the driver");

  //-------------------------------------------------------------------------
  for (int bus = 0; bus < FT80X_BUS_COUNT; bus++)
  {
    UseI2C = (bus == 1);
    printf("[FT800 / FT801 over the %s host interface]\n", UseI2C ? "I2C" : "SPI");
    for (int chip = 4; chip <= 5; chip++)
    {
      Chip = chip; Setup(); FT8XX_Config c = Conf80(); BootReads = 2; CpuResetReads = 1; e = Init_FT8XX(&Dev, &c);
      eFT8XX_Devices d = (eFT8XX_Devices)9; (void)FT8XX_GetDeviceID(&Dev, &d);
      CHECK(e == ERR_NONE && d == (chip == 4 ? FT800 : FT801) && BadFrames == 0 && BadHost == 0 && BadDL == 0, "%s detected, only registers and commands of the FT80X used", chip == 4 ? "FT800" : "FT801");
      Flush(); ResetLogs();
      e = FT8XX_StartDisplayList(&Dev);
      if (e == ERR_NONE) e = FT8XX_DrawText(&Dev, 240, 100, 31, FT8XX_TEXT_OPT_CENTER, "FT80X");
      if (e == ERR_NONE) e = FT8XX_EndDisplayList(&Dev);
      if (e == ERR_NONE) e = FT8XX_SwapDisplayList(&Dev);
      Flush();
      CHECK(e == ERR_NONE && BadFrames == 0 && BadDL == 0 && FindCop(0x0C /* CMD_TEXT */, 0) >= 0, "a frame with a text is executed by the co-processor");
      e = FT8XX_Snapshot(&Dev, FT8XX_BMP_FORMAT_RGB565, 0x1000u, 0, 0, 10, 10);
      CHECK(ERR_ERROR_Get(e) == ERR__NOT_SUPPORTED, "CMD_SNAPSHOT2 is a FT81X command, refused");
    }
  }
  UseI2C = false;

  //-------------------------------------------------------------------------
  CHECK(BadPtr == 0, "the interface functions always receive their own interface descriptor (%d mistakes)", BadPtr);
  printf("\n%s (%d failure%s)\n", Fails ? "FAILED" : "ALL PASSED", Fails, Fails > 1 ? "s" : "");
  return Fails != 0;
}
