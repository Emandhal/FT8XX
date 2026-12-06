/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Plug the shield into an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD): the software SPI on D11-D13 is used.
 * 3) Power the board by connecting a USB cable on its PROGRAMMING port and plugging it into your PC.
 * 4) Connect a terminal at 115200 bauds to see the results.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    SpiInterrupts.ino
 * @brief   The software SPI of the ArduinoSPI class and the interrupts (Arduino Due only: the SAM3X timer is used)
 * @details A timer interrupt (TC0, 20 kHz) counts in IsrCount. The sketch reads REG_ID (0x7C) of the FT81x with the software SPI at 25 kHz (a frame of 5 bytes lasts 1.6 ms,
 *          32 timer interrupts) and checks:
 *            T0  the timer interrupt runs at 20 kHz
 *            T1  interrupts NOT blocked (default): the reads are right and no interrupt is lost during the frames
 *            T2  SPI_BLOCK_INTERRUPTS_ON_TRANSFER: the reads are right and the timer interrupt does not run during a frame (1 or 2 per frame instead of 32: the one pending when they are
 *                enabled again)
 *            T3  a blocked transfer in two packets: the interrupts stay disabled between the two packets and are enabled after the terminating one
 *            T4  interrupts disabled by the caller before a blocked transfer: they are still disabled after it
 *          Results on the serial port, one line per test: PASS or FAIL.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#if !defined(ARDUINO_ARCH_SAM)

//=============================================================================
// Setup
//=============================================================================
void setup()
{
  Serial.begin(115200);
  delay(500);
  Serial.println("SpiInterrupts is for the Arduino Due (timer interrupt of the SAM3X)");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
}

#else

#define TIMER_HZ        ( 20000 )       //!< Rate of the timer interrupt
#define TIMER_CLOCK_HZ  ( 42000000UL )  //!< Clock of the timer: MCK / 2
#define SPI_CLOCK_HZ    ( 25000u )      //!< SPI clock: calibrated, the frames last 1.6 ms
#define READ_COUNT      ( 100 )         //!< Count of reads of the tests T1 and T2
#define REG_ID_VALUE    ( 0x7C )        //!< Value of REG_ID

static ArduinoSPI SpiPort(RIVERDI_PIN_SCK, RIVERDI_PIN_MISO, RIVERDI_PIN_MOSI); //!< Software SPI: SCK, MISO, MOSI
static volatile uint32_t IsrCount = 0;                                          //!< Count of timer interrupts
static int32_t Fails = 0;                                                       //!< Count of failed tests
static char Message[96];                                                        //!< Detail of a result
static const uint8_t AddressRegID[3] = { 0x30, 0x20, 0x00 };                    //!< Address of REG_ID

//-----------------------------------------------------------------------------





//=============================================================================
// Timer interrupt
//=============================================================================
void TC0_Handler(void)
{
  TC_GetStatus(TC0, 0);
  IsrCount = IsrCount + 1u;
}


//=============================================================================
// Start the timer interrupt at 'frequency' Hz
//=============================================================================
static void StartTimer(uint32_t frequency)
{
  pmc_enable_periph_clk(ID_TC0);
  TC_Configure(TC0, 0, TC_CMR_WAVE | TC_CMR_WAVSEL_UP_RC | TC_CMR_TCCLKS_TIMER_CLOCK1); // MCK / 2 = 42 MHz
  TC_SetRC(TC0, 0, TIMER_CLOCK_HZ / frequency);
  TC_Start(TC0, 0);
  TC0->TC_CHANNEL[0].TC_IER = TC_IER_CPCS;
  TC0->TC_CHANNEL[0].TC_IDR = ~TC_IER_CPCS;
  NVIC_EnableIRQ(TC0_IRQn);
}


//=============================================================================
// Print the result of a test
//=============================================================================
static void Verdict(bool ok, const char* name, const char* detail)
{
  Serial.print(ok ? "PASS " : "FAIL ");
  Serial.print(name);
  Serial.print(": ");
  Serial.println(detail);
  if (ok == false) ++Fails;
}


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
// Packet of the address of REG_ID: the chip select stays low
//=============================================================================
static SPIInterface_Packet AddressPacket(uint16_t config)
{
  SPIInterface_Packet Packet;
  memset(&Packet, 0, sizeof Packet);
  Packet.Config.Value = config;
  Packet.ChipSelect   = RIVERDI_PIN_CS;
  Packet.TxData       = (uint8_t*)AddressRegID;
  Packet.DataSize     = 3;
  Packet.Terminate    = false;
  return Packet;
}


//=============================================================================
// Packet of the read of the dummy byte and of REG_ID
//=============================================================================
static SPIInterface_Packet ReadPacket(uint16_t config, uint8_t* data, bool terminate)
{
  SPIInterface_Packet Packet;
  memset(&Packet, 0, sizeof Packet);
  Packet.Config.Value = (uint16_t)(config | SPI_USE_DUMMYBYTE_FOR_RECEIVE);
  Packet.ChipSelect   = RIVERDI_PIN_CS;
  Packet.RxData       = data;
  Packet.DataSize     = 2;
  Packet.Terminate    = terminate;
  return Packet;
}


//=============================================================================
// Read REG_ID with 2 packets (address, then the read): config = SPI_BLOCK_INTERRUPTS_ON_TRANSFER or 0. Returns the value read
//=============================================================================
static uint8_t ReadRegId(uint16_t config)
{
  uint8_t Data[2] = { 0, 0 };
  SPIInterface_Packet First  = AddressPacket(config);
  SPIInterface_Packet Second = ReadPacket(config, Data, true);
  Check(SpiPort.Transfer(First), "packet 1");
  Check(SpiPort.Transfer(Second), "packet 2");
  return Data[1];
}


//=============================================================================
// A few milliseconds, with no use of millis() or micros()
//=============================================================================
static void BusyWait(void)
{
  for (volatile uint32_t z = 0; z < 400000u; ++z) { }
}


//=============================================================================
// Are the interrupts disabled?
//=============================================================================
static bool InterruptsMasked(void)
{
  return (__get_PRIMASK() & 1u) != 0u;
}

//-----------------------------------------------------------------------------





//=============================================================================
// T0: the timer interrupt runs at 20 kHz (100 ms measured with micros())
//=============================================================================
static void TestTimer(void)
{
  const uint32_t FirstCount = IsrCount;
  const uint32_t Start = micros();
  delay(100);
  const uint32_t Count = IsrCount - FirstCount;
  const uint32_t Duration = micros() - Start;
  snprintf(Message, sizeof Message, "%lu interrupts in %lu us (%.0f Hz)", (unsigned long)Count, (unsigned long)Duration, 1e6 * Count / Duration);
  Verdict((Count > 1900) && (Count < 2100), "T0 timer at 20 kHz", Message);
}


//=============================================================================
// T1: interrupts not blocked: the reads are right and the interrupts are not lost
//=============================================================================
static void TestNotBlocked(void)
{
  int32_t Bad = 0;
  const uint32_t FirstCount = IsrCount;
  const uint32_t Start = micros();
  for (int32_t z = 0; z < READ_COUNT; ++z)
    if (ReadRegId(0) != REG_ID_VALUE) ++Bad;
  const uint32_t Count = IsrCount - FirstCount;
  const uint32_t Duration = micros() - Start;
  const double Expected = (double)TIMER_HZ * Duration / 1e6;
  snprintf(Message, sizeof Message, "100 reads, %ld wrong, %lu interrupts in %lu us (expected %.0f)", (long)Bad, (unsigned long)Count, (unsigned long)Duration, Expected);
  Verdict((Bad == 0) && (Count > Expected * 0.97) && (Count < Expected * 1.03), "T1 interrupts not blocked", Message);
}


//=============================================================================
// T2: blocked: the reads are right, the timer interrupt does not run during the frames (at most the pending one per frame)
//=============================================================================
static void TestBlocked(void)
{
  int32_t Bad = 0;
  const uint32_t FirstCount = IsrCount;
  for (int32_t z = 0; z < READ_COUNT; ++z)
    if (ReadRegId(SPI_BLOCK_INTERRUPTS_ON_TRANSFER) != REG_ID_VALUE) ++Bad;
  const uint32_t Count = IsrCount - FirstCount;
  snprintf(Message, sizeof Message, "100 reads of 1.6 ms, %ld wrong, %lu interrupts (3200 if they were not blocked)", (long)Bad, (unsigned long)Count);
  Verdict((Bad == 0) && (Count <= 250), "T2 interrupts blocked", Message); // The pending one runs when they are enabled again: 1 or 2 per frame
}


//=============================================================================
// T3: blocked transfer in 2 packets: still disabled between the packets, enabled after the last one
//=============================================================================
static void TestTwoPackets(void)
{
  const uint32_t Count0 = IsrCount;
  SPIInterface_Packet First = AddressPacket(SPI_BLOCK_INTERRUPTS_ON_TRANSFER);
  Check(SpiPort.Transfer(First), "T3 packet 1");
  const bool Masked = InterruptsMasked();
  const uint32_t Count1 = IsrCount;
  BusyWait();
  const uint32_t Count2 = IsrCount;
  uint8_t Data[2];
  SPIInterface_Packet Second = ReadPacket(SPI_BLOCK_INTERRUPTS_ON_TRANSFER, Data, true);
  Check(SpiPort.Transfer(Second), "T3 packet 2");
  const bool MaskedAfter = InterruptsMasked();
  const uint32_t Count3 = IsrCount;
  BusyWait();
  const uint32_t Count4 = IsrCount;
  snprintf(Message, sizeof Message, "masked after packet 1: %d, interrupts while waiting %lu; masked after packet 2: %d, interrupts while waiting %lu, read 0x%02X",
           Masked, (unsigned long)(Count2 - Count1), MaskedAfter, (unsigned long)(Count4 - Count3), Data[1]);
  Verdict(Masked && (Count2 == Count1) && (MaskedAfter == false) && ((Count4 - Count3) > 20) && (Data[1] == REG_ID_VALUE) && ((Count1 - Count0) <= 1), "T3 two packets", Message);
}


//=============================================================================
// T4: the caller had disabled the interrupts: they must still be disabled after the blocked transfer
//=============================================================================
static void TestCallerDisabled(void)
{
  noInterrupts();
  const uint32_t FirstCount = IsrCount;
  const uint8_t Value = ReadRegId(SPI_BLOCK_INTERRUPTS_ON_TRANSFER);
  const bool Masked = InterruptsMasked();
  BusyWait();
  const uint32_t Disabled = IsrCount - FirstCount;
  interrupts();
  BusyWait();
  const uint32_t After = IsrCount - FirstCount;
  snprintf(Message, sizeof Message, "read 0x%02X, masked after the transfer: %d, interrupts run while still disabled by the caller: %lu, after interrupts(): %lu",
           Value, Masked, (unsigned long)Disabled, (unsigned long)After);
  Verdict((Value == REG_ID_VALUE) && Masked && (Disabled == 0) && (After > 20), "T4 interrupts disabled by the caller", Message);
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
  Serial.println("FT8XX SpiInterrupts on " PORT_NAME);

  //--- Wake the chip -----------------------------------
  Port_Begin(false);
  Check(SpiPort.Init(RIVERDI_PIN_CS, STD_SPI_MODE0, SPI_CLOCK_HZ), "Init");
  digitalWrite(RIVERDI_PIN_PD, HIGH);
  delay(20);
  const uint8_t Active[3] = { 0, 0, 0 };
  Check(SpiPort.Write(Active, 3), "ACTIVE");
  delay(100);
  Verdict(ReadRegId(0) == REG_ID_VALUE, "REG_ID", "the FT81x answers 0x7C");
  StartTimer(TIMER_HZ);

  //--- Tests -------------------------------------------
  TestTimer();
  TestNotBlocked();
  TestBlocked();
  TestTwoPackets();
  TestCallerDisabled();

  Serial.print("=== RESULT: ");
  Serial.print((Fails == 0) ? "all passed" : "FAILED");
  Serial.println(" ===");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
}

#endif // #if !defined(ARDUINO_ARCH_SAM)
