/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 * 4) Connect a wire from pin 10 of the CN2 header of the shield (AUDIO_OUT, 3.3 V logic) to D2 of the GIGA. CN2 is the 2x10 header (pin 1 = VDD, pin 2 = GND...).
 *    The grounds are common through the shield: nothing else to connect. Do NOT touch pins 17 and 18 (BLVDD).
 * 5) Optional: connect a speaker (8 ohms, 1 W) to CN1 of the shield (the sketch switches the amplifier on).
 * 6) Power the board by connecting a USB cable and plugging it into your PC.
 * 7) Connect a terminal at 115200 bauds to see the results.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AudioCapture.ino
 * @brief   Measures the audio that comes out of the AUDIO_OUT pin of the FT81x
 * @details How it measures:
 *            AUDIO_OUT is not an analog signal: it is a fast 1-bit stream (PWM) whose density of ones follows the audio waveform.
 *            The sketch reads the pin as fast as it can (about 40 million samples per second) and counts the ones in windows of 1024 samples:
 *            that gives the audio waveform itself (about 40 000 points per second), then PwmAnalysis.h finds its frequency and amplitude.
 *            (PwmAnalysis.cpp is tested on the PC with synthetic streams: pwm_analysis_test.cpp in the folder Tools of the examples.)
 *          What it checks:
 *            1. the carrier of the PWM and the level of the silence
 *            2. the frequency of the synthesizer notes (MIDI notes C4, A4, C6, C7)
 *            3. the frequency of the 4 waveforms
 *            4. the amplitude against the synthesizer volume
 *            5. the sample player: a sine wave read from the RAM_G at 8 kHz and at 16 kHz sample rate
 *          The expected frequency of a MIDI note n is 440 x 2^((n-69)/12). The tolerance is TOLERANCE_PERCENT (the frequencies follow the internal oscillator of the chip).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "PwmAnalysis.h"
//-----------------------------------------------------------------------------

#if !defined(ARDUINO_ARCH_MBED)
#  error "AudioCapture needs the GIGA R1: it samples the pin with the registers of the STM32H747"
#endif

#define PI_F               ( 3.14159265f ) //!< Pi
#define AUDIO_IN_PIN       ( 2 )           //!< D2 <- AUDIO_OUT (CN2 pin 10 of the shield)
#define WINDOW_SAMPLES     ( 1024u )       //!< Samples per window
#define WINDOW_COUNT       ( 2048u )       //!< Windows per capture (about 50 ms)
#define CARRIER_SAMPLES    ( 400000u )     //!< Samples of the measure of the carrier
#define TOLERANCE_PERCENT  ( 2.0f )        //!< Tolerance of the frequencies
#define AUDIO_ADDR         ( 0x30000UL )   //!< RAM_G address of the sample
#define AUDIO_SIZE         ( 1024UL )      //!< Size of the sample
#define SAMPLES_PERIOD     ( 16 )          //!< Count of samples of a period of the sine
#define NOTE_A4            ( 69 )          //!< MIDI note A4
#define A4_HZ              ( 440.0f )      //!< Frequency of A4

//! A waveform of the synthesizer
struct Waveform
{
  eFT8XX_SoundEffect Wave; //!< Sound of the synthesizer
  const char* pName;       //!< Name
};

//! A test of the sample player
struct SampleRateTest
{
  uint16_t Rate;     //!< Sample rate in Hz
  const char* pName; //!< Name
};

static FT8XX Dev;                           //!< The driver structure
static uint16_t Duty[WINDOW_COUNT];         //!< Number of ones in each window
static volatile uint32_t* pPinPort;         //!< Input data register of the pin (GPIOx->IDR)
static uint32_t PinShift;                   //!< Bit of the pin in the register
static int32_t Passed = 0;                  //!< Count of checks passed
static int32_t Failed = 0;                  //!< Count of checks failed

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
// Fast pin reading: the pin name of the Arduino pin gives the port and the bit; the input data register is read directly (a digitalRead is 100 times slower)
//=============================================================================
static void PinSetup(void)
{
  pinMode(AUDIO_IN_PIN, INPUT);
  const PinName Name = digitalPinToPinName(AUDIO_IN_PIN);
  pPinPort = (volatile uint32_t*)((uintptr_t)GPIOA_BASE + (uintptr_t)STM_PORT(Name) * (GPIOB_BASE - GPIOA_BASE) + offsetof(GPIO_TypeDef, IDR));
  PinShift = (uint32_t)STM_PIN(Name);
}


//=============================================================================
// Count the ones in WINDOW_COUNT windows. Returns the capture duration in microseconds. Interrupts are off during the capture (about 50 ms)
//=============================================================================
static uint32_t CaptureDuty(void)
{
  volatile uint32_t* const pRegister = pPinPort;
  const uint32_t Shift = PinShift;
  noInterrupts();
  const uint32_t Start = micros();
  for (uint32_t Window = 0; Window < WINDOW_COUNT; ++Window)
  {
    uint32_t Ones = 0;
    for (uint32_t z = 0; z < WINDOW_SAMPLES; ++z) Ones += (*pRegister >> Shift) & 1u;
    Duty[Window] = (uint16_t)Ones;
  }
  const uint32_t End = micros();
  interrupts();
  return End - Start;
}


//=============================================================================
// Rising edges per second of the stream: the frequency of the PWM carrier
//=============================================================================
static float MeasureCarrierHz(void)
{
  volatile uint32_t* const pRegister = pPinPort;
  const uint32_t Shift = PinShift;
  uint32_t Edges = 0;
  uint32_t Previous = (*pRegister >> Shift) & 1u;
  noInterrupts();
  const uint32_t Start = micros();
  for (uint32_t z = 0; z < CARRIER_SAMPLES; ++z)
  {
    const uint32_t Value = (*pRegister >> Shift) & 1u;
    Edges += Value & ~Previous;
    Previous = Value;
  }
  const uint32_t End = micros();
  interrupts();
  return (float)Edges / ((float)(End - Start) * 1e-6f);
}


//=============================================================================
// Capture and analysis
//=============================================================================
static ToneResult Measure(float* pSamplesPerSecond = NULL)
{
  const uint32_t Duration = CaptureDuty();
  const float SamplesPerSecond = (float)WINDOW_COUNT * (float)WINDOW_SAMPLES / ((float)Duration * 1e-6f);
  if (pSamplesPerSecond != NULL) *pSamplesPerSecond = SamplesPerSecond;
  return AnalyzeTone(Duty, WINDOW_COUNT, SamplesPerSecond / (float)WINDOW_SAMPLES, WINDOW_SAMPLES);
}


//=============================================================================
// Count a result and print its mark
//=============================================================================
static void Count(bool ok)
{
  if (ok) ++Passed;
  else ++Failed;
  Serial.print(ok ? "[ok]   " : "[FAIL] ");
}


//=============================================================================
// Result of a frequency measure
//=============================================================================
static void Verdict(const char* what, const ToneResult& result, float expectedHz)
{
  Count(fabsf(result.FreqHz - expectedHz) <= expectedHz * TOLERANCE_PERCENT / 100.0f);
  Serial.print(what);
  Serial.print(": measured ");
  Serial.print(result.FreqHz, 1);
  Serial.print(" Hz (expected ");
  Serial.print(expectedHz, 1);
  Serial.print("), amplitude ");
  Serial.print(result.PeakToPeak * 100.0f, 0);
  Serial.print(" % of the full scale, ");
  Serial.print(result.Periods);
  Serial.println(" periods");
}


//=============================================================================
// Frequency of a MIDI note
//=============================================================================
static float MidiHz(int32_t note)
{
  return A4_HZ * powf(2.0f, (float)(note - NOTE_A4) / 12.0f);
}


//=============================================================================
// Synthesizer: select a MIDI note and a waveform, start it, wait for the sound to be stable, then measure
//=============================================================================
static ToneResult PlayAndMeasure(int32_t midiNote, eFT8XX_SoundEffect wave)
{
  Check(FT8XX_AUDIO_SetMIDIsound(&Dev, (FT8XX_MIDInoteEffect)midiNote, wave), "SetMIDIsound");
  Check(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
  delay(50);
  return Measure();
}

//-----------------------------------------------------------------------------





//=============================================================================
// 1. The stream in silence
//=============================================================================
static void TestSilence(void)
{
  Serial.println("\n1. The AUDIO_OUT stream in silence");
  float SamplesPerSecond;
  const ToneResult Result = Measure(&SamplesPerSecond);
  Serial.print("   sampling: ");
  Serial.print(SamplesPerSecond / 1e6f, 1);
  Serial.print(" million samples per second, audio sampled at ");
  Serial.print(SamplesPerSecond / WINDOW_SAMPLES, 0);
  Serial.println(" points per second");
  Serial.print("   duty cycle in silence: ");
  Serial.print(Result.Mean * 100.0f, 1);
  Serial.println(" %");
  Serial.print("   rising edges per second: ");
  Serial.print(MeasureCarrierHz() / 1000.0f, 1);
  Serial.println(" kHz  (carrier of the PWM)");
  const bool Ok = (Result.FreqHz == 0.0f) && (Result.PeakToPeak < 0.05f) && (Result.Mean > 0.05f) && (Result.Mean < 0.95f);
  Count(Ok);
  Serial.println(Ok ? "no tone in silence, the stream is alive (it is not stuck at 0 or 1)" : "the stream is stuck or noisy: check the wire on D2 and the common ground");
}


//=============================================================================
// 2. Frequency of the synthesizer notes (sine wave)
//=============================================================================
static void TestNotes(void)
{
  Serial.println("\n2. Frequency of the synthesizer (sine wave)");
  static const int32_t Notes[] = { 60, NOTE_A4, 84, 96 }; // C4, A4, C6, C7
  static const char* const NoteNames[] = { "C4 ", "A4 ", "C6 ", "C7 " };
  for (size_t z = 0; z < sizeof Notes / sizeof Notes[0]; ++z)
  {
    const ToneResult Result = PlayAndMeasure(Notes[z], FT8XX_SOUND_SINE_WAVE);
    Verdict(NoteNames[z], Result, MidiHz(Notes[z]));
    Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
  }
}


//=============================================================================
// 3. The 4 waveforms, same note
//=============================================================================
static void TestWaveforms(void)
{
  Serial.println("\n3. The 4 waveforms at A4 (440 Hz)");
  static const Waveform Waves[] =
  {
    { FT8XX_SOUND_SINE_WAVE,     "sine    " },
    { FT8XX_SOUND_SQUARE_WAVE,   "square  " },
    { FT8XX_SOUND_TRIANGLE_WAVE, "triangle" },
    { FT8XX_SOUND_SAWTOOTH_WAVE, "sawtooth" },
  };
  for (size_t z = 0; z < sizeof Waves / sizeof Waves[0]; ++z)
  {
    const ToneResult Result = PlayAndMeasure(NOTE_A4, Waves[z].Wave);
    Verdict(Waves[z].pName, Result, A4_HZ);
    Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
  }
}


//=============================================================================
// 4. Amplitude against the volume
//=============================================================================
static void TestVolumes(void)
{
  Serial.println("\n4. Amplitude against the synthesizer volume (A4 sine)");
  static const uint8_t Volumes[] = { 255, 128, 64, 32, 0 };
  float Previous = 1e9f;
  for (size_t z = 0; z < sizeof Volumes; ++z)
  {
    Check(FT8XX_AUDIO_SetVolume(&Dev, 255, Volumes[z]), "SetVolume");
    const ToneResult Result = PlayAndMeasure(NOTE_A4, FT8XX_SOUND_SINE_WAVE);
    Count((Result.PeakToPeak <= Previous + 0.02f) && ((Volumes[z] != 0) || (Result.PeakToPeak < 0.05f)) && ((Volumes[z] == 0) || (Result.PeakToPeak > 0.02f)));
    Serial.print("volume ");
    Serial.print(Volumes[z]);
    Serial.print(": amplitude ");
    Serial.print(Result.PeakToPeak * 100.0f, 1);
    Serial.println(" % of the full scale");
    Previous = Result.PeakToPeak;
    Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
  }
  Check(FT8XX_AUDIO_SetVolume(&Dev, 255, 255), "SetVolume");
}


//=============================================================================
// 5. Sample player: a sine of 16 samples per period read from the RAM_G, in a loop
//=============================================================================
static void TestPlayer(void)
{
  Serial.println("\n5. Sample player: a sine of 16 samples per period read from the RAM_G, in a loop");
  uint8_t Samples[AUDIO_SIZE];
  for (uint32_t z = 0; z < AUDIO_SIZE; ++z) Samples[z] = (uint8_t)(int8_t)(100.0f * sinf(2.0f * PI_F * (float)(z % SAMPLES_PERIOD) / (float)SAMPLES_PERIOD));
  for (uint32_t z = 0; z < AUDIO_SIZE; z += 4)
  {
    const uint32_t Word = (uint32_t)Samples[z] | ((uint32_t)Samples[z + 1] << 8) | ((uint32_t)Samples[z + 2] << 16) | ((uint32_t)Samples[z + 3] << 24);
    Check(FT8XX_WriteRegister(&Dev, (eFT8XX_Registers)(FT8XX_REG_BITS(32) (AUDIO_ADDR + z)), Word), "write RAM_G");
  }
  static const SampleRateTest Rates[] = { { 8000, "8 kHz sample rate " }, { 16000, "16 kHz sample rate" } };
  for (size_t z = 0; z < sizeof Rates / sizeof Rates[0]; ++z)
  {
    Check(FT8XX_AUDIO_PlayAudio(&Dev, AUDIO_ADDR, AUDIO_SIZE, Rates[z].Rate, FT8XX_AUDIO_FORMAT_LINEAR, true), "PlayAudio");
    delay(50);
    const ToneResult Result = Measure();
    Verdict(Rates[z].pName, Result, (float)Rates[z].Rate / (float)SAMPLES_PERIOD);
    Check(FT8XX_AUDIO_StopAudio(&Dev), "StopAudio");
    delay(30);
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
  while ((Serial == false) && (millis() - Start < 3000)) { }
  Serial.println("FT8XX AudioCapture on " PORT_NAME);
  Serial.println("Wire: CN2 pin 10 (AUDIO_OUT) of the Riverdi shield -> D2");

  //--- Start the chip ----------------------------------
  Port_Begin(true);                                       // Amplifier on: a speaker on CN1 plays what is measured
  Port_Attach(&Dev);
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");
  Check(FT8XX_AUDIO_SetVolume(&Dev, 255, 255), "SetVolume");
  PinSetup();
  Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");        // Silence
  delay(100);

  //--- Tests -------------------------------------------
  TestSilence();
  TestNotes();
  TestWaveforms();
  TestVolumes();
  TestPlayer();

  Serial.println();
  Serial.print("Result: ");
  Serial.print(Passed);
  Serial.print(" ok, ");
  Serial.print(Failed);
  Serial.println(" failed");
  Serial.println((Failed == 0) ? "The audio chain of the FT81x works as the driver expects." : "A [FAIL] is not always a driver bug: look at the measured values first (wire, ground, level shifter).");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
}
