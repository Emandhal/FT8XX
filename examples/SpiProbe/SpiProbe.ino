/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D7 MODE).
 *    The Due uses the software SPI on D11-D13 for this example.
 * 3) Connect the probes of a logic analyzer on CS_DISP_3V3, SCK_3V3, MISO_3V3 and MOSI_3V3 (and PD_3V3, INT_3V3, MODE_3V3 for the context), on the 3.3 V side of the shield, and its
 *    ground on a GND of the shield.
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds: send 'G' to send the frames, 'L' to list them.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    SpiProbe.ino
 * @brief   Checks the SPI of the ArduinoSPI class on the wires, with a logic analyzer
 * @details The sketch waits for a letter on the serial port:
 *            G = go: sends the frames below, one every 50 ms, then stops
 *            If no letter arrives, the frames are sent once by themselves 7 s after the reset (so that a capture can be started without any serial traffic: the old USB
 *            analyzer used here fails when a serial port is open during the capture)
 *            L = list the frames (nothing is sent): one line per frame   F <index> <mode> <lsb> <clock Hz> <kind> <MOSI bytes in hex> <MISO offset> <MISO bytes in hex>
 *          Part 1, the FT81x is held in power down (PD low: it ignores the bus), so every SPI mode can be sent: the 4 modes, MSB first and LSB first, at 4 clock settings.
 *          One frame = Write(A5 3C 81, keep the chip select low) then Write(0F F0): the chip select must stay low for the 5 bytes.
 *          Part 2, the FT81x is awake (PD high, mode 0 MSB first, the only mode it speaks): ACTIVE command, then REG_ID (0x7C) and REG_CHIP_ID (0x00011208) reads, to see the
 *          answer on MISO and where the master samples it.
 *          Tools/analyze_spi_probe.py reads the list and the capture and checks every frame. Tools/run_spiprobe.ps1 does it all.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define AUTO_START_MS  ( 7000 )    //!< Time after the reset before the frames are sent by themselves
#define FRAME_GAP_MS   ( 50 )      //!< Time between two frames
#define SPI_FULL_HZ    ( 8000000u ) //!< Full speed clock
#define SPI_SLOW_HZ    ( 100000u )  //!< Slow clock

#if defined(ARDUINO_ARCH_SAM)
static ArduinoSPI SpiPort(RIVERDI_PIN_SCK, RIVERDI_PIN_MISO, RIVERDI_PIN_MOSI); //!< Software SPI: SCK, MISO, MOSI
#else
static ArduinoSPI SpiPort(SPI1);                                                //!< Hardware SPI1 (D11-D13 of the GIGA)
#endif

static const eSPIInterface_Mode ModesMsb[4] = { STD_SPI_MODE0, STD_SPI_MODE1, STD_SPI_MODE2, STD_SPI_MODE3 };
static const eSPIInterface_Mode ModesLsb[4] = { STD_SPI_MODE0_LSB_FIRST, STD_SPI_MODE1_LSB_FIRST, STD_SPI_MODE2_LSB_FIRST, STD_SPI_MODE3_LSB_FIRST };

//! Kinds of frames
enum
{
  KIND_PATTERN,
  KIND_ACTIVE,
  KIND_REGID,
  KIND_CHIPID,
};

static const char* const KindNames[] = { "PATTERN", "ACTIVE", "REGID", "CHIPID" };

static const uint8_t Pattern1[3]  = { 0xA5, 0x3C, 0x81 };                                     //!< First part of a pattern frame
static const uint8_t Pattern2[2]  = { 0x0F, 0xF0 };                                           //!< Second part of a pattern frame
static const uint8_t Active[3]    = { 0x00, 0x00, 0x00 };                                     //!< Host command ACTIVE
static const uint8_t RegID[3]     = { 0x30, 0x20, 0x00 };                                     //!< Address of REG_ID
static const uint8_t ChipID[8]    = { 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };       //!< Read of REG_CHIP_ID

static bool     Dry        = false; //!< true: only list the frames
static bool     Used       = false; //!< A letter was received, or the frames were sent by themselves
static uint32_t FrameIndex = 0;     //!< Index of the frame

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
// Print bytes in hexadecimal
//=============================================================================
static void PrintHex(const uint8_t* data, size_t size)
{
  for (size_t z = 0; z < size; ++z)
  {
    if (data[z] < 16) Serial.print('0');
    Serial.print(data[z], HEX);
  }
}


//=============================================================================
// Print the line of a frame: its configuration, the bytes sent and the bytes expected
//=============================================================================
static void ListFrame(uint8_t mode, bool lsb, uint32_t clockHz, uint8_t kind)
{
  uint8_t Mosi[8];
  size_t Size = 0;
  int32_t MisoOffset = -1;
  const char* pMisoHex = "-";
  switch (kind)
  {
    case KIND_PATTERN:
      memcpy(Mosi, Pattern1, 3);
      memcpy(Mosi + 3, Pattern2, 2);
      Size = 5;
      break;
    case KIND_ACTIVE:
      memcpy(Mosi, Active, 3);
      Size = 3;
      break;
    case KIND_REGID:                // Address, dummy byte, REG_ID
      memcpy(Mosi, RegID, 3);
      Mosi[3] = 0;
      Mosi[4] = 0;
      Size = 5;
      MisoOffset = 4;
      pMisoHex = "7C";
      break;
    default:                        // Address, dummy byte, REG_CHIP_ID
      memcpy(Mosi, ChipID, 8);
      Size = 8;
      MisoOffset = 4;
      pMisoHex = "08120100";
      break;
  }
  Serial.print("F ");
  Serial.print(FrameIndex);
  Serial.print(' ');
  Serial.print(mode);
  Serial.print(' ');
  Serial.print(lsb ? 1 : 0);
  Serial.print(' ');
  Serial.print(clockHz);
  Serial.print(' ');
  Serial.print(KindNames[kind]);
  Serial.print(' ');
  PrintHex(Mosi, Size);
  Serial.print(' ');
  Serial.print(MisoOffset);
  Serial.print(' ');
  Serial.println(pMisoHex);
}


//=============================================================================
// Configure the SPI and send the bytes of a frame
//=============================================================================
static void SendFrame(uint8_t mode, bool lsb, uint32_t clockHz, uint8_t kind)
{
  Check(SpiPort.Init(RIVERDI_PIN_CS, lsb ? ModesLsb[mode] : ModesMsb[mode], clockHz), "Init");
  uint8_t Received[8];
  switch (kind)
  {
    case KIND_PATTERN:              // CS stays low between the calls
      Check(SpiPort.Write(Pattern1, 3, false), "Write 1");
      Check(SpiPort.Write(Pattern2, 2, true), "Write 2");
      break;
    case KIND_ACTIVE:
      Check(SpiPort.Write(Active, 3), "ACTIVE");
      break;
    case KIND_REGID:
      Check(SpiPort.Write(RegID, 3, false), "address");
      Check(SpiPort.Read(Received, 2), "read");
      break;
    default:
      Check(SpiPort.WriteRead(ChipID, Received, 8), "REG_CHIP_ID");
      break;
  }
  delay(FRAME_GAP_MS);
}


//=============================================================================
// One frame: sends it, or lists it when Dry
//=============================================================================
static void Frame(uint8_t mode, bool lsb, uint32_t clockHz, uint8_t kind)
{
  if (Dry) ListFrame(mode, lsb, clockHz, kind);
  else SendFrame(mode, lsb, clockHz, kind);
  ++FrameIndex;
}


//=============================================================================
// All the frames
//=============================================================================
static void AllFrames(void)
{
  static const uint32_t Clocks[4] = { SPI_FULL_HZ, 400000u, SPI_SLOW_HZ, 25000u }; // Full speed (the code does about 440 kHz), then the calibrated waits
  FrameIndex = 0;

  //--- Part 1: the FT81x is in power down --------------
  if (Dry == false)
  {
    digitalWrite(RIVERDI_PIN_PD, LOW);
    delay(50);
  }
  for (size_t Clock = 0; Clock < 4; ++Clock)
    for (int32_t Lsb = 0; Lsb < 2; ++Lsb)
      for (uint8_t Mode = 0; Mode < 4; ++Mode) Frame(Mode, Lsb != 0, Clocks[Clock], KIND_PATTERN);

  //--- Part 2: the FT81x is awake ----------------------
  if (Dry == false)
  {
    digitalWrite(RIVERDI_PIN_PD, HIGH);
    delay(20);
  }
  Frame(0, false, SPI_FULL_HZ, KIND_ACTIVE);
  if (Dry == false) delay(100);
  Frame(0, false, SPI_FULL_HZ, KIND_REGID);
  Frame(0, false, SPI_FULL_HZ, KIND_CHIPID);
  Frame(0, false, SPI_SLOW_HZ, KIND_REGID);
  Frame(0, false, SPI_SLOW_HZ, KIND_CHIPID);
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
  Serial.println("FT8XX SpiProbe on " PORT_NAME);

  Port_Begin(false);                // Pins of the shield, PD low
  Serial.println("READY: send G to send the frames, L to list them");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  if (Serial.available() == false)
  {
    if ((Used == false) && (millis() > AUTO_START_MS)) // Nobody asked for anything: send the frames once
    {
      Used = true;
      AllFrames();
    }
    return;
  }
  const char Letter = (char)Serial.read();
  Used = true;
  if (Letter == 'L')
  {
    Dry = true;
    AllFrames();
    Dry = false;
    Serial.println("DONE");
  }
  else if (Letter == 'G') AllFrames();
}
