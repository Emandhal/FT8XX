/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect the probe of a logic analyzer or of an oscilloscope on pin 10 of CN2 of the shield (AUDIO_OUT), and its ground on a GND pin of CN2 (2, 19 or 20).
 *    Do not touch the BLVDD pins 17 and 18.
 * 5) Optional: connect a speaker (8 ohms, 1 W) to CN1 of the shield.
 * 6) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 7) Connect a terminal at 115200 bauds to see the start of each step.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AudioTone.ino
 * @brief   Steady tones on the FT81x AUDIO_OUT pin, to measure them with a logic analyzer or an oscilloscope
 * @details Unlike the Sound example (one short sequence), this sketch repeats forever a list of steps of 4 seconds each, so that a capture can be started at any time.
 *          Each step is announced on the serial port with the time of its start, in milliseconds:
 *            1. silence (idle stream)       2. sine 440 Hz, volume 255     3. sine 440 Hz, volume 128     4. sine 1046.5 Hz (C6), volume 255
 *            5. square 440 Hz, volume 255   6. sample player: 500 Hz sine (16 samples at 8000 Hz), volume 255
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define PI_F            ( 3.14159265f ) //!< Pi
#define STEP_MS         ( 4000 )        //!< Duration of a step in milliseconds
#define AUDIO_ADDR      ( 0x30000UL )   //!< RAM_G address of the sample (multiple of 8 bytes)
#define AUDIO_SIZE      ( 1024UL )      //!< Size of the sample in bytes (multiple of 8 bytes)
#define SAMPLES_PERIOD  ( 16 )          //!< Count of samples of a period of the sine
#define SAMPLE_RATE     ( 8000 )        //!< Sample rate of the player in Hz

static FT8XX Dev; //!< The driver structure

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
// Announce a step on the serial port
//=============================================================================
static void Announce(const char* text)
{
  Serial.print(millis());
  Serial.print(" ms: ");
  Serial.println(text);
}


//=============================================================================
// Play a tone of the synthesizer
//=============================================================================
static void SynthTone(eFT8XX_ANSInoteEffect note, eFT8XX_SoundEffect wave, uint8_t volume)
{
  Check(FT8XX_AUDIO_StopAudio(&Dev), "StopAudio");
  Check(FT8XX_AUDIO_SetVolume(&Dev, 255, volume), "SetVolume"); // Sample player volume, synthesizer volume
  Check(FT8XX_AUDIO_SetANSIsound(&Dev, note, wave), "SetANSIsound");
  Check(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}


//=============================================================================
// Stop all the sounds
//=============================================================================
static void Silence(void)
{
  Check(FT8XX_AUDIO_StopAudio(&Dev), "StopAudio");
  Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
}


//=============================================================================
// Show the name of the example on the screen
//=============================================================================
static void DrawTitle(void)
{
  const uint32_t Commands[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 0), FT8XX_CLEAR(1, 1, 1), FT8XX_COLOR_RGB(255, 255, 255),
                                FT8XX_DRAW_TEXT_START(400, 240, 31, FT8XX_TEXT_OPT_CENTER), FT8XX_TEXT_16("AudioTone"), FT8XX_DRAW_TEXT_END };
  Check(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  Check(FT8XX_CMD_SendCommands(&Dev, Commands, sizeof Commands / sizeof Commands[0]), "frame");
  Check(FT8XX_EndDisplayList(&Dev), "EndDisplayList");
  Check(FT8XX_SwapDisplayList(&Dev), "SwapDisplayList");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
}


//=============================================================================
// Write the sample of the step 6 in the RAM_G: 8-bit signed sine
//=============================================================================
static void LoadSample(void)
{
  uint8_t Samples[AUDIO_SIZE];
  for (uint32_t z = 0; z < AUDIO_SIZE; ++z) Samples[z] = (uint8_t)(int8_t)(100.0f * sinf(2.0f * PI_F * (float)(z % SAMPLES_PERIOD) / (float)SAMPLES_PERIOD));
  for (uint32_t z = 0; z < AUDIO_SIZE; z += 4)
  {
    const uint32_t Word = (uint32_t)Samples[z] | ((uint32_t)Samples[z + 1] << 8) | ((uint32_t)Samples[z + 2] << 16) | ((uint32_t)Samples[z + 3] << 24);
    Check(FT8XX_WriteRegister(&Dev, (eFT8XX_Registers)(FT8XX_REG_BITS(32) (AUDIO_ADDR + z)), Word), "write RAM_G");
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
  Serial.println("FT8XX AudioTone on " PORT_NAME);

  //--- Start the chip ----------------------------------
  Port_Begin(true);                  // Amplifier of the shield ON (the AUDIO_OUT pin is not affected by it)
  Port_Attach(&Dev);
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");
  DrawTitle();
  LoadSample();

  //--- Steps, forever ----------------------------------
  while (true)
  {
    Announce("1. silence");
    Silence();
    delay(STEP_MS);
    Announce("2. sine 440 Hz, volume 255");
    SynthTone(FT8XX_ANSI_EFFECT_A4, FT8XX_SOUND_SINE_WAVE, 255);
    delay(STEP_MS);
    Announce("3. sine 440 Hz, volume 128");
    SynthTone(FT8XX_ANSI_EFFECT_A4, FT8XX_SOUND_SINE_WAVE, 128);
    delay(STEP_MS);
    Announce("4. sine 1046.5 Hz (C6), volume 255");
    SynthTone(FT8XX_ANSI_EFFECT_C6, FT8XX_SOUND_SINE_WAVE, 255);
    delay(STEP_MS);
    Announce("5. square 440 Hz, volume 255");
    SynthTone(FT8XX_ANSI_EFFECT_A4, FT8XX_SOUND_SQUARE_WAVE, 255);
    delay(STEP_MS);
    Announce("6. sample player 500 Hz, volume 255");
    Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
    Check(FT8XX_AUDIO_SetVolume(&Dev, 255, 255), "SetVolume");
    Check(FT8XX_AUDIO_PlayAudio(&Dev, AUDIO_ADDR, AUDIO_SIZE, SAMPLE_RATE, FT8XX_AUDIO_FORMAT_LINEAR, true), "PlayAudio");
    delay(STEP_MS);
  }
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
}
