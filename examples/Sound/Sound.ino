/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms) to CN1 of the shield: the sketch switches the amplifier on (D4 high).
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the steps. Reset the board to play again.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    Sound.ino
 * @brief   The audio functions of the FT8XX driver
 * @details The FT81x has two audio sources that are mixed to its AUDIO_OUT pin:
 *            - the SYNTHESIZER: notes of an instrument (piano, harp, bell...), waveforms (sine, square...) and sound effects (alarm, DTMF tones...)
 *            - the SAMPLE PLAYER: reads 8-bit samples from the RAM_G (linear PCM, uLaw or ADPCM) at the sample rate you give
 *          What the sketch plays (each step is announced on the serial port):
 *            1. The notes C4 to C5 on a piano
 *            2. The same note with 4 waveforms: sine, square, triangle, sawtooth
 *            3. A few sound effects
 *            4. A 500 Hz sine wave played by the sample player, with its own volume
 *          Measuring: see the AudioCapture example (GIGA R1) which measures what comes out of the AUDIO_OUT pin.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define PI_F            ( 3.14159265f ) //!< Pi
#define SOUND_TIMEOUT   ( 3000 )        //!< Timeout of the end of a sound in milliseconds
#define NOTE_C5         ( 72 )          //!< MIDI note of the effects
#define AUDIO_ADDR      ( 0x30000UL )   //!< RAM_G address of the sample (multiple of 8 bytes)
#define AUDIO_SIZE      ( 1024UL )      //!< Size of the sample in bytes (multiple of 8 bytes)
#define SAMPLES_PERIOD  ( 16 )          //!< Count of samples of a period of the sine
#define SAMPLE_RATE     ( 8000 )        //!< Sample rate of the player in Hz

static FT8XX Dev; //!< The driver structure

//! A waveform of the synthesizer
struct Waveform
{
  eFT8XX_SoundEffect Wave; //!< Sound of the synthesizer
  const char* pName;       //!< Name
};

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
// Is the synthesizer playing? IsSoundPlaying() reads REG_PLAY: 1 while a sound plays, 0 when it is finished
//=============================================================================
static bool SoundPlaying(void)
{
  bool Playing = false;
  (void)FT8XX_AUDIO_IsSoundPlaying(&Dev, &Playing);
  return Playing;
}


//=============================================================================
// Wait for the synthesizer to finish its sound. Instruments (piano, bell...) stop by themselves; waveforms are CONTINUOUS and play until StopSound()
//=============================================================================
static void WaitSoundEnd(uint32_t timeoutMs)
{
  const uint32_t Start = millis();
  while (SoundPlaying() && (millis() - Start < timeoutMs)) { }
}


//=============================================================================
// Play one note: choose the note and the instrument or waveform, then start it
//=============================================================================
static void PlayNote(eFT8XX_ANSInoteEffect note, eFT8XX_SoundEffect instrument)
{
  Check(FT8XX_AUDIO_SetANSIsound(&Dev, note, instrument), "SetANSIsound"); // SetANSIsound takes a note name, SetMIDIsound a MIDI note (21 to 108)
  Check(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}


//=============================================================================
// Start a sound effect
//=============================================================================
static void PlayEffect(eFT8XX_SoundEffect effect)
{
  Check(FT8XX_AUDIO_SetMIDIsound(&Dev, NOTE_C5, effect), "SetMIDIsound");
  Check(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}


//=============================================================================
// Show the name of the example, so that the chip is visibly alive
//=============================================================================
static void DrawTitle(void)
{
  const uint32_t Commands[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 0), FT8XX_CLEAR(1, 1, 1), FT8XX_COLOR_RGB(255, 255, 255),
                                FT8XX_DRAW_TEXT_START(400, 240, 31, FT8XX_TEXT_OPT_CENTER), FT8XX_TEXT_16("Sound example"), FT8XX_DRAW_TEXT_END };
  Check(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  Check(FT8XX_CMD_SendCommands(&Dev, Commands, sizeof Commands / sizeof Commands[0]), "frame");
  Check(FT8XX_EndDisplayList(&Dev), "EndDisplayList");
  Check(FT8XX_SwapDisplayList(&Dev), "SwapDisplayList");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
}

//-----------------------------------------------------------------------------





//=============================================================================
// 1. A scale on a piano
//=============================================================================
static void PlayScale(void)
{
  Serial.println("1. Scale C4 to C5 on the piano");
  static const eFT8XX_ANSInoteEffect Scale[] = { FT8XX_ANSI_EFFECT_C4, FT8XX_ANSI_EFFECT_D4, FT8XX_ANSI_EFFECT_E4, FT8XX_ANSI_EFFECT_F4,
                                                 FT8XX_ANSI_EFFECT_G4, FT8XX_ANSI_EFFECT_A4, FT8XX_ANSI_EFFECT_B4, FT8XX_ANSI_EFFECT_C5 };
  for (size_t z = 0; z < sizeof Scale / sizeof Scale[0]; ++z)
  {
    PlayNote(Scale[z], FT8XX_SOUND_PIANO);
    delay(10);                                              // REG_PLAY rises within a few ms, then the piano note decays by itself
    WaitSoundEnd(SOUND_TIMEOUT);
  }
}


//=============================================================================
// 2. The same note (A4 = 440 Hz) with 4 waveforms
//=============================================================================
static void PlayWaveforms(void)
{
  static const Waveform Waves[] =
  {
    { FT8XX_SOUND_SINE_WAVE,     "sine" },
    { FT8XX_SOUND_SQUARE_WAVE,   "square" },
    { FT8XX_SOUND_TRIANGLE_WAVE, "triangle" },
    { FT8XX_SOUND_SAWTOOTH_WAVE, "sawtooth" },
  };
  for (size_t z = 0; z < sizeof Waves / sizeof Waves[0]; ++z)
  {
    Serial.print("2. A4 (440 Hz), ");
    Serial.println(Waves[z].pName);
    PlayNote(FT8XX_ANSI_EFFECT_A4, Waves[z].Wave);
    delay(1000);                                            // A waveform plays until it is stopped
    Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");        // StopSound selects the silence (also a continuous sound: REG_PLAY stays at 1)
    delay(300);
  }
}


//=============================================================================
// 3. Sound effects
//=============================================================================
static void PlayEffects(void)
{
  Serial.println("3. Effects: 3 pips, alarm, DTMF '5', click");
  PlayEffect(FT8XX_SOUND_3_SHORT_PIPS);
  delay(10);
  WaitSoundEnd(SOUND_TIMEOUT);
  delay(300);
  PlayEffect(FT8XX_SOUND_ALARM);
  delay(1500);
  Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
  delay(300);
  PlayEffect(FT8XX_SOUND_DTMF_5);
  delay(800);
  Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
  delay(300);
  PlayEffect(FT8XX_SOUND_CLICK);
  delay(10);
  WaitSoundEnd(SOUND_TIMEOUT);
}


//=============================================================================
// 4. The sample player: a sine wave computed here and stored in the RAM_G
//=============================================================================
static void PlaySamples(void)
{
  // 8-bit signed samples (linear PCM). SAMPLES_PERIOD samples per period at SAMPLE_RATE Hz = 500 Hz
  Serial.println("4. Sample player: 500 Hz sine from the RAM_G, 2 seconds, playback volume 255 (the synthesizer volume is separate)");
  uint8_t Samples[AUDIO_SIZE];
  for (uint32_t z = 0; z < AUDIO_SIZE; ++z) Samples[z] = (uint8_t)(int8_t)(100.0f * sinf(2.0f * PI_F * (float)(z % SAMPLES_PERIOD) / (float)SAMPLES_PERIOD));
  // Copy the samples in the RAM_G, one 32-bit word per write (the address of a register carries its size: FT8XX_REG_BITS(32)).
  // For big data (images, videos) use the RAM_G FIFO instead: FT8XX_RAMG_SendData().
  for (uint32_t z = 0; z < AUDIO_SIZE; z += 4)
  {
    const uint32_t Word = (uint32_t)Samples[z] | ((uint32_t)Samples[z + 1] << 8) | ((uint32_t)Samples[z + 2] << 16) | ((uint32_t)Samples[z + 3] << 24);
    Check(FT8XX_WriteRegister(&Dev, (eFT8XX_Registers)(FT8XX_REG_BITS(32) (AUDIO_ADDR + z)), Word), "write RAM_G");
  }
  Check(FT8XX_AUDIO_SetVolume(&Dev, 255, 200), "SetVolume");
  Check(FT8XX_AUDIO_PlayAudio(&Dev, AUDIO_ADDR, AUDIO_SIZE, SAMPLE_RATE, FT8XX_AUDIO_FORMAT_LINEAR, true /* loop */), "PlayAudio");
  delay(2000);
  bool Playing = false;
  Check(FT8XX_AUDIO_IsAudioPlaying(&Dev, &Playing), "IsAudioPlaying");
  uint32_t ReadPointer = 0;
  Check(FT8XX_AUDIO_GetAudioReadPointer(&Dev, &ReadPointer), "GetAudioReadPointer");
  Serial.print("   playing: ");
  Serial.print(Playing ? "yes" : "no");
  Serial.print(", read pointer inside the buffer: ");
  Serial.println(ReadPointer - AUDIO_ADDR);
  Check(FT8XX_AUDIO_StopAudio(&Dev), "StopAudio");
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
  Serial.println("FT8XX Sound on " PORT_NAME);

  //--- Start the chip ----------------------------------
  Port_Begin(true);                                         // true: amplifier of the shield ON (pin D4 high)
  Port_Attach(&Dev);
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");
  DrawTitle();
  Check(FT8XX_AUDIO_SetVolume(&Dev, 200, 200), "SetVolume"); // Volumes: 0..255 for the sample player and for the synthesizer
  delay(500);

  //--- Play --------------------------------------------
  PlayScale();
  delay(500);
  PlayWaveforms();
  PlayEffects();
  delay(500);
  PlaySamples();
  Serial.println("Done. The amplifier stays on; reset the board to play again.");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
}
