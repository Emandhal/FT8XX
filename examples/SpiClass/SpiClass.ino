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
 * @file    SpiClass.ino
 * @brief   The ArduinoSPI class (Interfaces/SPI_Interface_Arduino.h), used in two ways
 * @details   1. DIRECTLY in the sketch, without any driver: wake up the FT81x with a host command, then read its ID register with Write() and Read()
 *            2. Given to the driver: Dev.SPI = SpiPort.Interface();
 *          The same sketch runs on the Due (hardware SPI of the 6-pin header: ArduinoSPI(SPI); software SPI on D11-D13 with -Defines FT8XX_DUE_SOFTWARE_SPI: ArduinoSPI(13, 12, 11))
 *          and on the GIGA R1 (hardware SPI1: ArduinoSPI(SPI1)).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define SPI_CLOCK_HZ    ( 8000000u ) //!< SPI clock of the direct use (the software SPI of the Due does about 540 kHz at most: it gives that)
#define READ_COUNT      ( 2000 )     //!< Count of reads of the speed test
#define REG_ID_VALUE    ( 0x7C )     //!< Value of REG_ID

#if defined(ARDUINO_ARCH_SAM) && defined(FT8XX_DUE_SOFTWARE_SPI)
static ArduinoSPI SpiPort(RIVERDI_PIN_SCK, RIVERDI_PIN_MISO, RIVERDI_PIN_MOSI); //!< Software SPI: SCK, MISO, MOSI
#elif defined(ARDUINO_ARCH_SAM)
static ArduinoSPI SpiPort(SPI);                                                //!< Hardware SPI of the Due: its pins are on the 6-pin SPI header
#else
static ArduinoSPI SpiPort(SPI1);                                               //!< Hardware SPI1 (D11-D13 of the GIGA)
#endif

static FT8XX Dev; //!< The driver structure

static const uint8_t AddressRegID[3] = { 0x30, 0x20, 0x00 }; //!< Read of REG_ID (0x302000): the address on 3 bytes (read: top bits 00)

//-----------------------------------------------------------------------------





//=============================================================================
// Stop the sketch on the first error
//=============================================================================
static void Check(eERRORRESULT error, const char* what)
{
  if (error == ERR_NONE) return;
  Serial.print("ERROR in ");
  Serial.print(what);
  Serial.print(": 0x");
  Serial.println((unsigned long)error, HEX);
  while (true) delay(1000);
}


//=============================================================================
// Direct use of the SPI object: wake the chip, read REG_ID and REG_CHIP_ID
//=============================================================================
static void DirectUse(void)
{
  //--- Initialize the SPI ------------------------------
  Check(SpiPort.Init(RIVERDI_PIN_CS, STD_SPI_MODE0, SPI_CLOCK_HZ), "SpiPort.Init");
  Serial.print("SPI: ");
  Serial.print(SpiPort.IsSoftware() ? "software" : "hardware");
  Serial.print(", chip select pin ");
  Serial.print(SpiPort.ChipSelect());
  Serial.print(", ");
  Serial.print(SpiPort.ClockHz());
  Serial.println(" Hz");

  //--- Wake the chip -----------------------------------
  digitalWrite(RIVERDI_PIN_PD, HIGH);                   // Release the power down pin
  delay(20);
  const uint8_t Active[3] = { 0x00, 0x00, 0x00 };       // Host command ACTIVE: 3 bytes, wakes the chip up
  Check(SpiPort.Write(Active, sizeof Active), "ACTIVE");
  delay(100);

  //--- Read REG_ID: address, one dummy byte, data ------
  uint8_t Received[2] = { 0, 0 };                       // Received[0] = the dummy byte, Received[1] = REG_ID
  Check(SpiPort.Write(AddressRegID, sizeof AddressRegID, false /* keep the chip select low */), "address");
  Check(SpiPort.Read(Received, sizeof Received), "read");
  Serial.print("REG_ID = 0x");
  Serial.print(Received[1], HEX);
  Serial.println((Received[1] == REG_ID_VALUE) ? "  [ok] the FT81x answers" : "  [FAIL] expected 0x7C: check the shield, the wiring and PD");

  //--- Read the 4 bytes of REG_CHIP_ID (0xC0000) -------
  const uint8_t ChipIdCommand[8] = { 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }; // Address, dummy, 4 data bytes
  uint8_t ChipId[8];
  Check(SpiPort.WriteRead(ChipIdCommand, ChipId, sizeof ChipIdCommand), "REG_CHIP_ID"); // WriteRead() sends and receives at the same time
  Serial.print("REG_CHIP_ID = 0x");
  Serial.println(((uint32_t)ChipId[7] << 24) | ((uint32_t)ChipId[6] << 16) | ((uint32_t)ChipId[5] << 8) | ChipId[4], HEX);
}


//=============================================================================
// Give the same SPI object to the driver
//=============================================================================
static void DriverUse(void)
{
  Port_Attach(&Dev);                // Time functions, PD pin and chip select of the shield
  Dev.SPI = SpiPort.Interface();    // The SPI of the driver is the ArduinoSPI object (the driver copies the C structure)
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");
  eFT8XX_Devices DeviceId;
  Check(FT8XX_GetDeviceID(&Dev, &DeviceId), "GetDeviceID");
  static const char* const Names[] = { "FT810", "FT811", "FT812", "FT813", "FT800", "FT801" };
  Serial.print("The driver identifies the chip: ");
  Serial.println(((unsigned)DeviceId < sizeof Names / sizeof Names[0]) ? Names[DeviceId] : "unknown");
}


//=============================================================================
// Speed: reads of REG_ID (5 bytes each) at several clocks, every answer is checked
//=============================================================================
static void SpeedTest(void)
{
  static const uint32_t Clocks[] = { 400000u, 2000000u, 8000000u, 16000000u, 24000000u };
  for (size_t Clock = 0; Clock < sizeof Clocks / sizeof Clocks[0]; ++Clock)
  {
    Check(SpiPort.Init(RIVERDI_PIN_CS, STD_SPI_MODE0, Clocks[Clock]), "Init");
    int32_t Bad = 0;
    const uint32_t Start = micros();
    for (int32_t z = 0; z < READ_COUNT; ++z)
    {
      uint8_t Received[2];
      if ((SpiPort.Write(AddressRegID, sizeof AddressRegID, false) != ERR_NONE) || (SpiPort.Read(Received, sizeof Received) != ERR_NONE) || (Received[1] != REG_ID_VALUE)) ++Bad;
    }
    const uint32_t Duration = micros() - Start;
    Serial.print("clock asked ");
    Serial.print(Clocks[Clock]);
    Serial.print(" Hz: 2000 reads in ");
    Serial.print(Duration / 1000);
    Serial.print(" ms (");
    Serial.print(READ_COUNT * 1000000UL / Duration);
    Serial.print(" reads/s), wrong answers: ");
    Serial.println(Bad);
  }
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
  while ((Serial == false) && (millis() - Start < 2000)) { }
  Serial.println("FT8XX SpiClass on " PORT_NAME);

  Port_Begin(false);                // Pins of the shield (PD low = the chip is in power down)
  DirectUse();
  DriverUse();
  SpeedTest();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
}
