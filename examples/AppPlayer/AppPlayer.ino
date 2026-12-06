/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the song.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppPlayer.ino
 * @brief   Application note AN_267 "FT_App_Player", adapted to the driver and to the 800x480 display
 * @details A music player with a bar-graph visualizer. The "song" is a tune synthesized by the sketch (8-bit linear samples at 8000 Hz, four notes per second over a bass line, 6 s, in the
 *          RAM_G) and played by the sample player of the chip (loop). The bars show the real spectrum of the samples being played: 16 frequency bands (Goertzel filters on the 256 samples
 *          before the read pointer of the player). Buttons: play / pause (a pause writes 0 in REG_PLAYBACK_FREQ: the read pointer
 *          stops and play goes on from there), stop (the next play starts the song again), and a volume slider.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define PI_F              ( 3.14159265f )                        //!< Pi
#define AUDIO_ADDR        ( 0x20000UL )                          //!< RAM_G address of the song
#define SAMPLE_RATE       ( 8000 )                               //!< Sample rate in Hz
#define SONG_SECONDS      ( 6 )                                  //!< Duration of the song in seconds
#define AUDIO_SIZE        ( (uint32_t)SAMPLE_RATE * SONG_SECONDS ) //!< Size of the song: 48000 bytes, a multiple of 8 (the Due has 96 KB of RAM)
#define MELODY_LENGTH     ( 16 )                                 //!< Count of notes of the melody
#define BAND_COUNT        ( 16 )                                 //!< Count of bands of the visualizer
#define GOERTZEL_SAMPLES  ( 256 )                                //!< Count of samples of a band analysis
#define SEGMENT_COUNT     ( 13 )                                 //!< Count of LED segments of a bar

//! Tags
enum
{
  TAG_PLAY   = 1,
  TAG_STOP   = 2,
  TAG_VOLUME = 3,
};

static uint8_t  Samples[AUDIO_SIZE] __attribute__((aligned(4))); //!< Kept in RAM only to compute the spectrum (the chip plays its own copy)
static bool     Playing = false;                                 //!< The song is played
static bool     Paused  = false;                                 //!< The song is stopped at its current position
static uint16_t Volume  = 50000;                                 //!< Value of the volume slider
static uint8_t  LastTag = 0;                                     //!< Tag touched at the previous frame
static float    Bars[BAND_COUNT];                                //!< Levels of the bars

//-----------------------------------------------------------------------------





//=============================================================================
// Frequency of a note from its distance to A4 in semitones
//=============================================================================
static float NoteFreq(int32_t semitonesFromA4)
{
  return 440.0f * powf(2.0f, (float)semitonesFromA4 / 12.0f);
}


//=============================================================================
// Synthesize the song: one note every 1/4 s from a scale pattern, a bass note every 2 s, each note a decaying triangle-ish wave with a second harmonic
//=============================================================================
static void Synthesize(void)
{
  static const int8_t Melody[MELODY_LENGTH] = { 0, 4, 7, 12, 7, 4, 0, 4, 2, 5, 9, 14, 9, 5, 2, 5 };
  for (uint32_t z = 0; z < AUDIO_SIZE; ++z)
  {
    const float Time = (float)z / SAMPLE_RATE;
    const int32_t Step = (int32_t)(Time * 4.0f);
    const float NoteTime = Time - (float)Step / 4.0f;                                   // Time since the note start
    const float Freq = NoteFreq(Melody[Step % MELODY_LENGTH] - 9);                       // C4 = A4 - 9
    const float Envelope = expf(-NoteTime * 9.0f);
    float Value = Envelope * (sinf(2.0f * PI_F * Freq * Time) + 0.4f * sinf(4.0f * PI_F * Freq * Time));
    const float BassTime = fmodf(Time, 2.0f);
    const float BassFreq = NoteFreq((((Step / 8) % 2) != 0) ? -17 : -21);                // Bass: C3 then A2... one octave and a half under
    Value += 0.8f * expf(-BassTime * 1.5f) * sinf(2.0f * PI_F * BassFreq * Time);
    int32_t Sample = (int32_t)(Value * 55.0f);
    if (Sample > 127) Sample = 127;
    if (Sample < -128) Sample = -128;
    Samples[z] = (uint8_t)(int8_t)Sample;
  }
}


//=============================================================================
// Energy of the band centered on 'freq' (Hz) in the GOERTZEL_SAMPLES samples ending at 'end' (Goertzel)
//=============================================================================
static float Goertzel(uint32_t end, float freq)
{
  const float Coefficient = 2.0f * cosf(2.0f * PI_F * freq / SAMPLE_RATE);
  float S0 = 0, S1 = 0, S2 = 0;
  for (uint32_t z = 0; z < GOERTZEL_SAMPLES; ++z)
  {
    S0 = (float)(int8_t)Samples[(end + AUDIO_SIZE - GOERTZEL_SAMPLES + z) % AUDIO_SIZE] + Coefficient * S1 - S2;
    S2 = S1;
    S1 = S0;
  }
  return sqrtf(S1 * S1 + S2 * S2 - Coefficient * S1 * S2) / (float)GOERTZEL_SAMPLES;
}


//=============================================================================
// Set the volume of the sample player from the slider
//=============================================================================
static void SetVolume(void)
{
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, (uint8_t)(Volume >> 8), 200), "SetVolume");
}


//=============================================================================
// Buttons and volume slider
//=============================================================================
static void ProcessTouch(void)
{
  uint8_t TrackTag = 0;
  const uint16_t TrackValue = TrackerValue(&TrackTag);
  const uint8_t Tag = TouchTag();
  if (Tag != LastTag)
  {
    if (Tag == TAG_PLAY)
    {
      if (Playing)     AppCheck(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PLAYBACK_FREQ, 0), "pause");            // A sampling frequency of 0 stops the read pointer
      else if (Paused) AppCheck(FT8XX_WriteRegister(&Dev, RegFT8XX_REG_PLAYBACK_FREQ, SAMPLE_RATE), "resume");
      else             AppCheck(FT8XX_AUDIO_PlayAudio(&Dev, AUDIO_ADDR, AUDIO_SIZE, SAMPLE_RATE, FT8XX_AUDIO_FORMAT_LINEAR, true), "PlayAudio");
      Paused  = Playing;
      Playing = (Playing == false);
    }
    else if (Tag == TAG_STOP)
    {
      AppCheck(FT8XX_AUDIO_StopAudio(&Dev), "StopAudio");
      Playing = false;
      Paused  = false;
    }
    LastTag = Tag;
  }
  if (TrackTag == TAG_VOLUME)
  {
    Volume = TrackValue;
    SetVolume();
  }
}


//=============================================================================
// Bars of the spectrum at the position 'position' of the song: bands from 100 Hz to 3.5 kHz, spaced like notes
//=============================================================================
static void UpdateBars(uint32_t position)
{
  for (int32_t Band = 0; Band < BAND_COUNT; ++Band)
  {
    const float Freq = 100.0f * powf(35.0f, (float)Band / (BAND_COUNT - 1));
    const float Target = Playing ? Goertzel(position, Freq) * 4.0f : 0.0f;
    Bars[Band] += (Target - Bars[Band]) * ((Target > Bars[Band]) ? 0.6f : 0.15f);
  }
}


//=============================================================================
// Draw the bars: LED segments, green then yellow then red
//=============================================================================
static void DrawBars(void)
{
  for (int32_t Band = 0; Band < BAND_COUNT; ++Band)
  {
    float Height = Bars[Band] * 3.0f;
    if (Height > 260.0f) Height = 260.0f;
    const int32_t PosX = 60 + Band * 42;
    for (int32_t Segment = 0; Segment < SEGMENT_COUNT; ++Segment)
    {
      const bool Lit = (float)Segment * 20.0f < Height;
      const uint32_t ColorOn = (Segment < 8) ? RGB(40, 230, 60) : (Segment < 11) ? RGB(240, 220, 40) : RGB(240, 50, 40);
      Rect(PosX, 330 - Segment * 20 - 16, PosX + 32, 330 - Segment * 20, Lit ? ColorOn : RGB(35, 35, 45));
    }
  }
}


//=============================================================================
// Draw the buttons and the volume slider
//=============================================================================
static void DrawControls(void)
{
  BgColor(RGB(30, 40, 70));
  FgColor(RGB(50, 80, 140));
  CMDS(FT8XX_TAG(TAG_PLAY));
  Button(60, 395, 140, 55, 29, FT8XX_OBJECT_OPT_3D, Playing ? "Pause" : "Play");
  CMDS(FT8XX_TAG(TAG_STOP));
  Button(215, 395, 140, 55, 29, FT8XX_OBJECT_OPT_3D, "Stop");
  CMDS(FT8XX_TAG(TAG_VOLUME));
  FgColor(RGB(220, 120, 20));
  Slider(420, 412, 320, 20, FT8XX_OBJECT_OPT_3D, Volume, 65535);
  Track(420, 402, 320, 40, TAG_VOLUME);
  CMDS(FT8XX_TAG(0));
  White();
  Text(580, 385, 26, FT8XX_TEXT_OPT_CENTER, "Volume");
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppPlayer", true, false);
  Serial.println("Synthesizing the song (6 s)...");
  Synthesize();
  for (uint32_t z = 0; z < AUDIO_SIZE; z += 4) // Copy in the RAM_G
  {
    const uint32_t Word = (uint32_t)Samples[z] | ((uint32_t)Samples[z + 1] << 8) | ((uint32_t)Samples[z + 2] << 16) | ((uint32_t)Samples[z + 3] << 24);
    AppCheck(FT8XX_WriteRegister(&Dev, (eFT8XX_Registers)(FT8XX_REG_BITS(32) (AUDIO_ADDR + z)), Word), "write RAM_G");
  }
  SetVolume();
  Serial.println("Song loaded");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  ProcessTouch();

  //--- Position of the player --------------------------
  uint32_t Position = 0;
  if (Playing || Paused) AppCheck(FT8XX_AUDIO_GetAudioReadPointer(&Dev, &Position), "GetAudioReadPointer");
  Position = ((Position >= AUDIO_ADDR) && (Position < AUDIO_ADDR + AUDIO_SIZE)) ? Position - AUDIO_ADDR : 0;
  UpdateBars(Position);

  FrameBegin(15, 15, 25);
  Text(SCREEN_W / 2, 24, 30, FT8XX_TEXT_OPT_CENTER, "Player");
  DrawBars();
  White();
  Text(SCREEN_W / 2, 360, 28, FT8XX_TEXT_OPT_CENTER, "%02lu:%02lu / 00:%02d", (unsigned long)(Position / SAMPLE_RATE) / 60, (unsigned long)(Position / SAMPLE_RATE) % 60, SONG_SECONDS);
  DrawControls();
  FrameEnd();
  AppPoll();
}
