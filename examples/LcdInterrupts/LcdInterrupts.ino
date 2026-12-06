/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT used as interrupt, D8 PD, D5 SD card chip select).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 5) Connect a terminal at 115200 bauds to see the results.
 * 6) Optional: touch the screen when it shows "Touch me" (test T9).
 */
//=============================================================================

/*!*****************************************************************************
 * @file    LcdInterrupts.ino
 * @brief   The interrupts of the FT81x (INT pin of the LCD module, active low) used as real interrupts of the microcontroller
 * @details The INT pin (D9) is attached to an interrupt of the microcontroller (falling edge). The pin goes low when an enabled event happens and stays low until the flags are read
 *          (the read clears them), so the loop reads the flags after each edge. INT is open drain by default: its slow rising edge, when the read releases it, can be seen
 *          as more falling edges, so the sketch asks for a push-pull output (FT8XX_Config.InterruptPinType). It then checks, with the edges counted by the interrupt routine
 *          and their times:
 *            T1  CMDFLAG now         CMD_INTERRUPT with no delay: one edge, the flag is reported, the pin is released by the read
 *            T2  CMDFLAG after 100 ms   the edge comes after the delay
 *            T3  SWAP                every display list swap gives an edge (at least 20 edges for 20 swaps)
 *            T4  CONVCOMPLETE        the touch conversions end at 2.5 kHz or more (the rate is limited by the SPI reads): the edges are counted for 200 ms while the flags are read after
 *                                    each one (interrupt + SPI together)
 *            T5  SOUND               the edge comes when a short pip ends
 *            T6  PLAYBACK            the edge comes when the sample player reaches the end of a buffer (21 ms at 48 kHz)
 *            T7  mask                an event that is not in the mask gives no edge, but its flag is set
 *            T8  interrupts disabled all the events enabled in the mask but REG_INT_EN = 0: no edge
 *            T9  touch               OPTIONAL, touch the screen within 8 s: the TAG event is counted (not a failure if nobody touches it)
 *          Results on the serial port, one line per test: PASS or FAIL.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define TOUCH_WAIT_MS   ( 8000 )      //!< Duration of the touch test
#define SWAP_COUNT      ( 20 )        //!< Count of swaps of the test T3
#define AUDIO_ADDR      ( 0x30000UL ) //!< RAM_G address of the samples of the test T6
#define AUDIO_SIZE      ( 1024UL )    //!< Size of the samples of the test T6
#define TOUCH_TAG       ( 5 )         //!< Tag of the touch test

static FT8XX Dev;                           //!< The driver structure
static volatile uint32_t Edges      = 0;    //!< Count of falling edges of INT
static volatile uint32_t EdgeTimeUs = 0;    //!< Time of the last edge
static int32_t Fails = 0;                   //!< Count of failed tests
static char Message[120];                   //!< Detail of a result

//-----------------------------------------------------------------------------





//=============================================================================
// Interrupt of the INT pin
//=============================================================================
static void IntIsr(void)
{
  EdgeTimeUs = micros();
  Edges = Edges + 1u;
}


//=============================================================================
// Stop the sketch on the first error of the driver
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
// Read (and clear) the interrupt flags
//=============================================================================
static setFT8XX_InterruptEvents ReadFlags(void)
{
  setFT8XX_InterruptEvents Events = (setFT8XX_InterruptEvents)0;
  Check(FT8XX_GetInterruptEvents(&Dev, &Events), "GetInterruptEvents");
  return Events;
}


//=============================================================================
// Is the INT pin low?
//=============================================================================
static bool IntLow(void)
{
  return (digitalRead(RIVERDI_PIN_INT) == LOW);
}


//=============================================================================
// Enable the events: the flags are cleared and the edges are counted from here
//=============================================================================
static void Enable(setFT8XX_InterruptEvents events)
{
  Check(FT8XX_ConfigureInterrupt(&Dev, events), "ConfigureInterrupt");
  (void)ReadFlags();
  Edges = 0;
}


//=============================================================================
// Wait for 'count' edges (or the timeout). Returns the time of the last edge in ms from 'startUs' (micros), or -1
//=============================================================================
static int32_t WaitEdges(uint32_t count, uint32_t timeoutMs, uint32_t startUs)
{
  const uint32_t Start = millis();
  while ((Edges < count) && (millis() - Start < timeoutMs)) { }
  return (Edges >= count) ? (int32_t)((EdgeTimeUs - startUs) / 1000u) : -1;
}


//=============================================================================
// Count the events for 'durationMs', the flags are read after each edge
//=============================================================================
static uint32_t HandleEdges(uint32_t durationMs)
{
  uint32_t Handled = 0;
  uint32_t Last = Edges;
  const uint32_t Start = millis();
  while (millis() - Start < durationMs)
    if (Edges != Last)
    {
      Last = Edges;
      (void)ReadFlags();
      ++Handled;
    }
  return Handled;
}


//=============================================================================
// Show a display list made of commands, then wait for its swap if asked
//=============================================================================
static void ShowFrame(const uint32_t* commands, size_t count, bool wait)
{
  Check(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  Check(FT8XX_CMD_SendCommands(&Dev, commands, count), "frame");
  Check(FT8XX_EndDisplayList(&Dev), "EndDisplayList");
  Check(FT8XX_SwapDisplayList(&Dev), "SwapDisplayList");
  if (wait) Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
}


//=============================================================================
// Swap a blue frame
//=============================================================================
static void Swap(void)
{
  const uint32_t Commands[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 64), FT8XX_CLEAR(1, 1, 1) };
  ShowFrame(Commands, sizeof Commands / sizeof Commands[0], false);
}

//-----------------------------------------------------------------------------





//=============================================================================
// T1: CMD_INTERRUPT with no delay
//=============================================================================
static void TestFlagNow(void)
{
  Enable(FT8XX_INT_CMDFLAG_EVENT);
  const uint32_t Start = micros();
  Check(FT8XX_TriggerInterrupt(&Dev, 0), "TriggerInterrupt");
  const int32_t Ms = WaitEdges(1, 100, Start);
  const bool Low = IntLow();
  const setFT8XX_InterruptEvents Events = ReadFlags();
  snprintf(Message, sizeof Message, "%lu edge after %ld ms, INT low before the read: %d, flag 0x%02X, INT low after the read: %d", (unsigned long)Edges, (long)Ms, Low, (unsigned)Events, IntLow());
  Verdict((Edges == 1) && (Ms >= 0) && (Ms < 50) && Low && ((Events & FT8XX_INT_CMDFLAG_EVENT) != 0) && (IntLow() == false), "T1 CMDFLAG now", Message);
}


//=============================================================================
// T2: CMD_INTERRUPT with a delay of 100 ms
//=============================================================================
static void TestFlagDelayed(void)
{
  Enable(FT8XX_INT_CMDFLAG_EVENT);
  const uint32_t Start = micros();
  Check(FT8XX_TriggerInterrupt(&Dev, 100), "TriggerInterrupt");
  const int32_t Ms = WaitEdges(1, 400, Start);
  (void)ReadFlags();
  snprintf(Message, sizeof Message, "edge after %ld ms (100 ms asked)", (long)Ms);
  Verdict((Ms >= 95) && (Ms < 250), "T2 CMDFLAG after 100 ms", Message);
}


//=============================================================================
// T3: one edge per swap (the flags are read after each swap: the pin goes high again). Every swap is given 40 ms to produce its edge(s)
//=============================================================================
static void TestSwap(void)
{
  Enable(FT8XX_INT_SWAP_EVENT);
  int32_t None = 0, Twice = 0;
  uint32_t Total = 0;
  for (int32_t z = 0; z < SWAP_COUNT; ++z)
  {
    const uint32_t Before = Edges;
    Swap();
    delay(40);
    const uint32_t Count = Edges - Before;
    Total += Count;
    if (Count == 0) ++None;
    else if (Count > 1) ++Twice;
    (void)ReadFlags();
  }
  snprintf(Message, sizeof Message, "20 swaps: %lu edges, %ld swaps without edge, %ld swaps with more than one", (unsigned long)Total, (long)None, (long)Twice);
  Verdict((None == 0) && (Total >= SWAP_COUNT), "T3 SWAP", Message);
}


//=============================================================================
// T4: CONVCOMPLETE every millisecond, the flags are read after each edge
//=============================================================================
static void TestConversions(void)
{
  Enable(FT8XX_INT_CONVCOMPLETE_EVENT);
  const uint32_t Handled = HandleEdges(200);
  snprintf(Message, sizeof Message, "%lu edges in 200 ms, %lu handled (interrupt + SPI read of the flags)", (unsigned long)Edges, (unsigned long)Handled);
  Verdict((Edges >= 100) && (Handled >= Edges * 9 / 10), "T4 CONVCOMPLETE", Message);
}


//=============================================================================
// T5: the end of a sound effect (1 short pip, about 25 ms)
//=============================================================================
static void TestSound(void)
{
  Enable(FT8XX_INT_SOUND_EVENT);
  Check(FT8XX_AUDIO_SetVolume(&Dev, 100, 100), "SetVolume");
  const uint32_t Start = micros();
  Check(FT8XX_AUDIO_SetMIDIsound(&Dev, (FT8XX_MIDInoteEffect)69, FT8XX_SOUND_1_SHORT_PIP), "SetMIDIsound");
  Check(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
  const int32_t Ms = WaitEdges(1, 500, Start);
  const setFT8XX_InterruptEvents Events = ReadFlags();
  (void)FT8XX_AUDIO_StopSound(&Dev);
  snprintf(Message, sizeof Message, "edge %ld ms after the start of a 1 pip effect (about 25 ms), flag 0x%02X", (long)Ms, (unsigned)Events);
  Verdict((Ms >= 10) && (Ms < 150) && ((Events & FT8XX_INT_SOUND_EVENT) != 0), "T5 SOUND", Message);
}


//=============================================================================
// T6: the end of a sample buffer: 1024 samples at 48000 Hz = 21.3 ms
//=============================================================================
static void TestPlayback(void)
{
  Enable(FT8XX_INT_PLAYBACK_EVENT);
  const uint32_t Start = micros();
  Check(FT8XX_AUDIO_PlayAudio(&Dev, AUDIO_ADDR, AUDIO_SIZE, 48000, FT8XX_AUDIO_FORMAT_LINEAR, false), "PlayAudio");
  const int32_t Ms = WaitEdges(1, 500, Start);
  const setFT8XX_InterruptEvents Events = ReadFlags();
  (void)FT8XX_AUDIO_StopAudio(&Dev);
  snprintf(Message, sizeof Message, "edge %ld ms after the start of 1024 samples at 48 kHz (21 ms), flag 0x%02X", (long)Ms, (unsigned)Events);
  Verdict((Ms >= 10) && (Ms < 150) && ((Events & FT8XX_INT_PLAYBACK_EVENT) != 0), "T6 PLAYBACK", Message);
}


//=============================================================================
// T7: the mask: only SWAP is enabled, CMD_INTERRUPT must not drive the pin, but its flag is set
//=============================================================================
static void TestMask(void)
{
  Enable(FT8XX_INT_SWAP_EVENT);
  Check(FT8XX_TriggerInterrupt(&Dev, 0), "TriggerInterrupt");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
  delay(30);
  const bool Low = IntLow();
  const setFT8XX_InterruptEvents Events = ReadFlags();
  snprintf(Message, sizeof Message, "%lu edges, INT low: %d, flag 0x%02X", (unsigned long)Edges, Low, (unsigned)Events);
  Verdict((Edges == 0) && (Low == false) && ((Events & FT8XX_INT_CMDFLAG_EVENT) != 0), "T7 mask", Message);
}


//=============================================================================
// T8: all the events in the mask but the interrupts are disabled (REG_INT_EN = 0): FT8XX_INT_DISABLE_INTERRUPT
//=============================================================================
static void TestDisabled(void)
{
  Enable(FT8XX_INT_DISABLE_INTERRUPT);
  Check(FT8XX_TriggerInterrupt(&Dev, 0), "TriggerInterrupt");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
  Swap();
  delay(50);
  const bool Low = IntLow();
  const setFT8XX_InterruptEvents Events = ReadFlags();
  snprintf(Message, sizeof Message, "%lu edges, INT low: %d, flags 0x%02X", (unsigned long)Edges, Low, (unsigned)Events);
  Verdict((Edges == 0) && (Low == false), "T8 interrupts disabled", Message);
}


//=============================================================================
// T9: touch (optional): a full-screen tag, the TAG event is counted
//=============================================================================
static void TestTouch(void)
{
  const uint32_t Commands[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 0), FT8XX_CLEAR(1, 1, 1), FT8XX_COLOR_RGB(255, 255, 255), FT8XX_TAG(TOUCH_TAG),
                                FT8XX_BEGIN(FT8XX_PRIM_OP_RECTS), FT8XX_VERTEX2F_PX(0, 0), FT8XX_VERTEX2F_PX(799, 479), FT8XX_END,
                                FT8XX_TAG(0), FT8XX_COLOR_RGB(0, 0, 0), FT8XX_DRAW_TEXT_START(400, 240, 31, FT8XX_TEXT_OPT_CENTER), FT8XX_TEXT_16("Touch me"), FT8XX_DRAW_TEXT_END };
  ShowFrame(Commands, sizeof Commands / sizeof Commands[0], true);
  Enable(FT8XX_INT_TAG_EVENT);
  const uint32_t Handled = HandleEdges(TOUCH_WAIT_MS);
  if (Handled == 0) Serial.println("INFO T9 touch: nobody touched the screen in 8 s, not tested (it is not a failure)");
  else
  {
    snprintf(Message, sizeof Message, "%lu TAG events (touch and release) in 8 s", (unsigned long)Handled);
    Verdict(Handled >= 2, "T9 touch", Message);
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
  Serial.println("FT8XX LcdInterrupts on " PORT_NAME);

  //--- Start the chip ----------------------------------
  Port_Begin(false);
  Port_Attach(&Dev);
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  Conf.InterruptPinType = FT8XX_INT_N_PUSH_PULL;          // Only D9 is on the INT line: nothing else drives it
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");
  Swap();
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
  attachInterrupt(digitalPinToInterrupt(RIVERDI_PIN_INT), IntIsr, FALLING);
  Enable((setFT8XX_InterruptEvents)0);

  //--- Tests -------------------------------------------
  TestFlagNow();
  TestFlagDelayed();
  TestSwap();
  TestConversions();
  TestSound();
  TestPlayback();
  TestMask();
  TestDisabled();
  TestTouch();

  Enable((setFT8XX_InterruptEvents)0);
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
