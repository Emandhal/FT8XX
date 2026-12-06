/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect the probe of a logic analyzer on pin 10 of CN2 of the shield (AUDIO_OUT), and its ground on a GND pin of CN2 (2, 19 or 20). Do not touch the BLVDD pins 17 and 18.
 * 5) Optional: connect a speaker (8 ohms, 1 W) to CN1 of the shield.
 * 6) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 7) Connect a terminal at 115200 bauds (or run Tools/run_sweep.ps1) and send the letter of a section, or L for the timetable.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AudioSweep.ino
 * @brief   Plays every sound the FT81x can make, on a fixed timetable, to measure them with a logic analyzer
 * @details The sketch waits for a letter on the serial port and plays one section (nothing is printed while it plays):
 *            E = the waveforms (square, sine, sawtooth, triangle, beeping, alarm, warble, carousel) and the 1 to 16 short pips, at the note A4
 *            F = the 12 DTMF tones, the 9 percussive effects (click, switch, cowbell, notch, hihat, kickdrum, pop, clack, chack) and the mute/unmute test
 *            G = the 10 instruments (harp, xylophone, tuba, glockenspiel, organ, trumpet, piano, chimes, music box, bell) at the note A4
 *            P = a sine wave on the notes MIDI 21 to 64 of the synthesizer      Q = the same on the notes MIDI 65 to 108
 *            V = the volume registers: 12 steps for the synthesizer, 12 steps for the sample player
 *            S = the sample player: 7 sample rates, 6 amplitudes, uLaw, ADPCM (both nibble orders), and synthesizer + player mixed
 *            T = follow-up: the undocumented effects 0x09, 0x61 and 0xF0 at 3 notes, and a sine at notes outside MIDI 21-108
 *            W, X, Y, Z = the 256 possible values of the effect byte (0-63, 64-127, 128-191, 192-255), to find what the documentation does not say
 *          Every section starts with 1 s of silence, then a sync beep (sine C6, 0.3 s), then 0.5 s of silence. Each sound then starts at a FIXED time (in ms from the
 *          start of the sync beep), whatever the speed of the board: the timetable does not depend on what happens during the capture.
 *          The letter L prints the timetable of all the sections WITHOUT playing anything, one line per sound:   T <start> <end> <section> <label>   then "DONE".
 *          Tools/analyze_audio_sweep.py reads this timetable and the capture of the AUDIO_OUT pin. Tools/run_sweep.ps1 does it all.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
//-----------------------------------------------------------------------------

#define PI_F               ( 3.14159265f )  //!< Pi
#define AUDIO_ADDR         ( 0x30000UL )    //!< RAM_G address of the samples
#define AUDIO_SIZE         ( 1024UL )       //!< Size of the samples
#define SAMPLES_PERIOD     ( 16 )           //!< Count of samples of a period of the sine
#define LOG_COUNT          ( 128 )          //!< Count of lines of the timetable of a section
#define NOTE_A4            ( 69 )           //!< MIDI note A4
#define NOTE_C6            ( 84 )           //!< MIDI note C6
#define CODES_PER_SECTION  ( 64 )           //!< Count of effect values of the sections W to Z
#define VOLUME_COUNT       ( 12 )           //!< Count of volume steps
#define PERCUSSION_FIRST   ( 46 )           //!< Index of the first percussive effect in Effects[]
#define ADPCM_STEPS        ( 89 )           //!< Count of steps of the IMA ADPCM

//! A line of the timetable
struct LogEntry
{
  uint32_t T0, T1, Value; //!< Start and end in ms from the sync beep, value of the label
  char Section;           //!< Letter of the section
  char Label[26];         //!< Name of the sound
};

//! An effect of the synthesizer
struct EffectEntry
{
  eFT8XX_SoundEffect Effect; //!< Effect
  const char* pName;         //!< Name
  bool Continuous;           //!< The effect plays until it is stopped
};

#define SFX(name, continuous) { FT8XX_SOUND_##name, #name, continuous }
static const EffectEntry Effects[] =
{
  SFX(SQUARE_WAVE, true), SFX(SINE_WAVE, true), SFX(SAWTOOTH_WAVE, true), SFX(TRIANGLE_WAVE, true), SFX(BEEPING, true), SFX(ALARM, true), SFX(WARBLE, true), SFX(CAROUSEL, true),
  SFX(1_SHORT_PIP, false), SFX(2_SHORT_PIPS, false), SFX(3_SHORT_PIPS, false), SFX(4_SHORT_PIPS, false), SFX(5_SHORT_PIPS, false), SFX(6_SHORT_PIPS, false), SFX(7_SHORT_PIPS, false),
  SFX(8_SHORT_PIPS, false), SFX(9_SHORT_PIPS, false), SFX(10_SHORT_PIPS, false), SFX(11_SHORT_PIPS, false), SFX(12_SHORT_PIPS, false), SFX(13_SHORT_PIPS, false),
  SFX(14_SHORT_PIPS, false), SFX(15_SHORT_PIPS, false), SFX(16_SHORT_PIPS, false),
  SFX(DTMF_HASH, true), SFX(DTMF_STAR, true), SFX(DTMF_0, true), SFX(DTMF_1, true), SFX(DTMF_2, true), SFX(DTMF_3, true), SFX(DTMF_4, true), SFX(DTMF_5, true), SFX(DTMF_6, true),
  SFX(DTMF_7, true), SFX(DTMF_8, true), SFX(DTMF_9, true),
  SFX(HARP, false), SFX(XYLOPHONE, false), SFX(TUBA, false), SFX(GLOCKENSPIEL, false), SFX(ORGAN, false), SFX(TRUMPET, false), SFX(PIANO, false), SFX(CHIMES, false),
  SFX(MUSIC_BOX, false), SFX(BELL, false),
  SFX(CLICK, false), SFX(SWITCH, false), SFX(COWBELL, false), SFX(NOTCH, false), SFX(HIHAT, false), SFX(KICKDRUM, false), SFX(POP, false), SFX(CLACK, false), SFX(CHACK, false),
};

static const uint8_t Volumes[VOLUME_COUNT] = { 0, 8, 16, 32, 48, 64, 96, 128, 160, 192, 224, 255 };

static FT8XX    Dev;                      //!< The driver structure
static uint32_t TSync  = 0;               //!< millis() at the start of the sync beep
static uint32_t Cursor = 0;               //!< Start time (ms from the sync beep) of the next sound
static bool     Dry    = false;           //!< true: only build the timetable, play nothing and wait for nothing
static LogEntry LogTable[LOG_COUNT];      //!< Timetable of a section
static size_t   LogCount = 0;             //!< Count of lines of the timetable
static uint8_t  SampleBuffer[AUDIO_SIZE]; //!< Samples to write in the RAM_G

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
// Time from the start of the sync beep in milliseconds
//=============================================================================
static uint32_t Now(void)
{
  return millis() - TSync;
}


//=============================================================================
// Wait for a time of the timetable
//=============================================================================
static void At(uint32_t time)
{
  if (Dry) return;
  while (Now() < time) { }
}


//=============================================================================
// Add a line to the timetable
//=============================================================================
static void Log(uint32_t t0, uint32_t t1, char section, const char* label, uint32_t value = 0)
{
  if (LogCount >= LOG_COUNT) return;
  LogEntry& Entry = LogTable[LogCount++];
  Entry.T0      = t0;
  Entry.T1      = t1;
  Entry.Value   = value;
  Entry.Section = section;
  strncpy(Entry.Label, label, sizeof Entry.Label - 1);
  Entry.Label[sizeof Entry.Label - 1] = 0;
}


//=============================================================================
// Stop all the sounds
//=============================================================================
static void Quiet(void)
{
  if (Dry) return;
  Check(FT8XX_AUDIO_StopAudio(&Dev), "StopAudio");
  Check(FT8XX_AUDIO_StopSound(&Dev), "StopSound");
}


//=============================================================================
// Start a sound of the synthesizer
//=============================================================================
static void Synth(uint8_t midiNote, eFT8XX_SoundEffect effect)
{
  if (Dry) return;
  Check(FT8XX_AUDIO_SetMIDIsound(&Dev, (FT8XX_MIDInoteEffect)midiNote, effect), "SetMIDIsound");
  Check(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}


//=============================================================================
// Set the volumes
//=============================================================================
static void SetVolume(uint8_t player, uint8_t synth)
{
  if (Dry == false) Check(FT8XX_AUDIO_SetVolume(&Dev, player, synth), "SetVolume");
}


//=============================================================================
// Wait for the slot of a sound ('slotMs' is the time reserved to it), returns its start
//=============================================================================
static uint32_t Begin(uint32_t slotMs)
{
  const uint32_t Start = Cursor;
  Cursor += slotMs;
  At(Start);
  return Start;
}


//=============================================================================
// Wait for the length of the sound, stop it and log it
//=============================================================================
static void End(uint32_t start, uint32_t playMs, char section, const char* label, uint32_t value = 0)
{
  At(start + playMs);
  Quiet();
  Log(start, start + playMs, section, label, value);
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Samples in the RAM_G
//********************************************************************************************************************
//=============================================================================
// Write the samples in the RAM_G: one 32-bit word per write (address and size are multiples of 8)
//=============================================================================
static void LoadSamples(void)
{
  if (Dry) return;
  for (uint32_t z = 0; z < AUDIO_SIZE; z += 4)
  {
    const uint32_t Word = (uint32_t)SampleBuffer[z] | ((uint32_t)SampleBuffer[z + 1] << 8) | ((uint32_t)SampleBuffer[z + 2] << 16) | ((uint32_t)SampleBuffer[z + 3] << 24);
    Check(FT8XX_WriteRegister(&Dev, (eFT8XX_Registers)(FT8XX_REG_BITS(32) (AUDIO_ADDR + z)), Word), "write RAM_G");
  }
}


//=============================================================================
// Sample of a sine of SAMPLES_PERIOD samples per period
//=============================================================================
static int16_t SineSample(uint32_t index, int16_t peak)
{
  return (int16_t)((float)peak * sinf(2.0f * PI_F * (float)(index % SAMPLES_PERIOD) / (float)SAMPLES_PERIOD));
}


//=============================================================================
// Linear samples
//=============================================================================
static void FillLinear(int8_t peak)
{
  if (Dry) return;
  for (uint32_t z = 0; z < AUDIO_SIZE; ++z) SampleBuffer[z] = (uint8_t)(int8_t)SineSample(z, peak);
}


//=============================================================================
// G.711 uLaw encoding
//=============================================================================
static uint8_t UlawEncode(int16_t pcm)
{
  int32_t Value = pcm;
  const int32_t Sign = (Value >> 8) & 0x80;
  if (Sign != 0) Value = -Value;
  if (Value > 32635) Value = 32635;
  Value += 0x84;
  int32_t Exponent = 7;
  for (int32_t Mask = 0x4000; ((Value & Mask) == 0) && (Exponent > 0); Mask >>= 1) Exponent--;
  return (uint8_t)~(Sign | (Exponent << 4) | ((Value >> (Exponent + 3)) & 0x0F));
}


//=============================================================================
// uLaw samples
//=============================================================================
static void FillUlaw(int16_t peak)
{
  if (Dry) return;
  for (uint32_t z = 0; z < AUDIO_SIZE; ++z) SampleBuffer[z] = UlawEncode(SineSample(z, peak));
}


//=============================================================================
// IMA ADPCM samples, 4 bits per sample (which nibble holds the first sample of a pair is tested both ways)
//=============================================================================
static void FillAdpcm(int16_t peak, bool highNibbleFirst)
{
  if (Dry) return;
  static const int16_t Steps[ADPCM_STEPS] =
  { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449,
    494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
    7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
  static const int8_t IndexAdjust[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
  int32_t Predicted = 0, Index = 0;
  for (uint32_t z = 0; z < AUDIO_SIZE * 2; ++z)
  {
    int32_t Difference = SineSample(z, peak) - Predicted;
    int32_t Code = 0;
    int32_t Step = Steps[Index];
    int32_t Delta = Step >> 3;
    if (Difference < 0)
    {
      Code = 8;
      Difference = -Difference;
    }
    if (Difference >= Step)
    {
      Code |= 4;
      Difference -= Step;
      Delta += Step;
    }
    Step >>= 1;
    if (Difference >= Step)
    {
      Code |= 2;
      Difference -= Step;
      Delta += Step;
    }
    Step >>= 1;
    if (Difference >= Step)
    {
      Code |= 1;
      Delta += Step;
    }
    Predicted += ((Code & 8) != 0) ? -Delta : Delta;
    if (Predicted > 32767) Predicted = 32767;
    if (Predicted < -32768) Predicted = -32768;
    Index += IndexAdjust[Code & 7];
    if (Index < 0) Index = 0;
    if (Index > ADPCM_STEPS - 1) Index = ADPCM_STEPS - 1;
    const uint8_t Nibble = (((z & 1u) != 0u) != highNibbleFirst) ? (uint8_t)(Code << 4) : (uint8_t)Code;
    if ((z & 1u) != 0u) SampleBuffer[z >> 1] |= Nibble;
    else SampleBuffer[z >> 1] = Nibble;
  }
}


//=============================================================================
// Play the samples of the RAM_G in a loop
//=============================================================================
static void PlaySamples(uint16_t rateHz, eFT8XX_AudioFormat format)
{
  if (Dry == false) Check(FT8XX_AUDIO_PlayAudio(&Dev, AUDIO_ADDR, AUDIO_SIZE, rateHz, format, true), "PlayAudio");
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// The sections
//********************************************************************************************************************
//=============================================================================
// 1 s of silence, the sync beep (C6, 0.3 s), then 0.5 s of silence
//=============================================================================
static void SyncBeep(void)
{
  if (Dry == false)
  {
    Quiet();
    Check(FT8XX_AUDIO_SetVolume(&Dev, 255, 255), "SetVolume");
    delay(1000);
    Synth(NOTE_C6, FT8XX_SOUND_SINE_WAVE);
    TSync = millis();
    delay(300);
    Quiet();
  }
  Cursor = 800;                            // 0.3 s of beep and 0.5 s of silence
}


//=============================================================================
// Effects 'from' to 'to'-1: a continuous effect or a percussion plays 1.2 s (slot 1.5 s); pips and instruments 3.5 s (slot 4 s, they stop by themselves when they are shorter)
//=============================================================================
static void PlayEffects(char section, size_t from, size_t to)
{
  for (size_t z = from; z < to; ++z)
  {
    const bool ShortSlot = Effects[z].Continuous || (z >= PERCUSSION_FIRST);
    const uint32_t Start = Begin(ShortSlot ? 1500 : 4000);
    Synth(NOTE_A4, Effects[z].Effect);     // The pitch is ignored by the effects without pitch adjust
    End(Start, ShortSlot ? 1200 : 3500, section, Effects[z].pName);
  }
}


//=============================================================================
// A sine, then MUTE and a sine (silent?), then UNMUTE and a sine. The MUTE / UNMUTE effects are started 0.1 s before the sine
//=============================================================================
static void MuteTest(void)
{
  static const eFT8XX_SoundEffect Before[3] = { FT8XX_SOUND_SILENCE, FT8XX_SOUND_MUTE, FT8XX_SOUND_UNMUTE };
  static const char* const Labels[3] = { "SINE_BEFORE", "SINE_AFTER_MUTE", "SINE_AFTER_UNMUTE" };
  for (size_t z = 0; z < 3; ++z)
  {
    const uint32_t Start = Begin(1500);
    if (Before[z] != FT8XX_SOUND_SILENCE)
    {
      Synth(NOTE_A4, Before[z]);
      At(Start + 50);
      Quiet();
    }
    At(Start + 100);
    Synth(NOTE_A4, FT8XX_SOUND_SINE_WAVE);
    End(Start + 100, 1000, 'F', Labels[z]);
  }
}


//=============================================================================
// A sine on the notes 'first' to 'last'
//=============================================================================
static void SectionPitch(char section, uint8_t first, uint8_t last)
{
  for (uint8_t NoteIndex = first; NoteIndex <= last; ++NoteIndex)
  {
    const uint32_t Start = Begin(500);
    Synth(NoteIndex, FT8XX_SOUND_SINE_WAVE);
    End(Start, 400, section, "NOTE", NoteIndex);
  }
}


//=============================================================================
// Every possible value of the effect byte (0 to 255), 64 per section. Slot 0.8 s, 0.6 s played at the note A4
//=============================================================================
static void SectionCodes(char section, uint16_t first)
{
  for (uint16_t Code = first; Code < first + CODES_PER_SECTION; ++Code)
  {
    const uint32_t Start = Begin(800);
    Synth(NOTE_A4, (eFT8XX_SoundEffect)Code);
    End(Start, 600, section, "CODE", Code);
  }
}


//=============================================================================
// Follow-up of the scan of the effect byte: does the pitch change the undocumented effects 0x09, 0x61 and 0xF0? Which notes outside MIDI 21-108 make a sound?
//=============================================================================
static void SectionOdd(void)
{
  static const uint8_t Codes[3] = { 0x09, 0x61, 0xF0 };
  static const char* const Labels[3] = { "CODE09_NOTE", "CODE61_NOTE", "CODEF0_NOTE" };
  static const uint8_t Notes[3] = { 40, NOTE_A4, 100 };
  for (size_t Code = 0; Code < 3; ++Code)
    for (size_t NoteIndex = 0; NoteIndex < 3; ++NoteIndex)
    {
      const uint32_t Start = Begin(800);
      Synth(Notes[NoteIndex], (eFT8XX_SoundEffect)Codes[Code]);
      End(Start, 600, 'T', Labels[Code], Notes[NoteIndex]);
    }
  static const uint8_t Wide[10] = { 0, 10, 20, 109, 110, 120, 127, 128, 200, 255 };
  for (size_t z = 0; z < 10; ++z)
  {
    const uint32_t Start = Begin(800);
    Synth(Wide[z], FT8XX_SOUND_SINE_WAVE);
    End(Start, 600, 'T', "SINE_NOTE", Wide[z]);
  }
}


//=============================================================================
// Volume registers of the synthesizer and of the sample player
//=============================================================================
static void SectionVolume(void)
{
  for (size_t z = 0; z < VOLUME_COUNT; ++z)       // Synthesizer volume, sine A4
  {
    SetVolume(255, Volumes[z]);
    const uint32_t Start = Begin(600);
    Synth(NOTE_A4, FT8XX_SOUND_SINE_WAVE);
    End(Start, 500, 'V', "SYNTH_VOL", Volumes[z]);
  }
  Cursor += 500;                                  // Time to load the samples
  FillLinear(100);
  LoadSamples();
  for (size_t z = 0; z < VOLUME_COUNT; ++z)       // Sample player volume, 500 Hz sine at 8000 Hz
  {
    SetVolume(Volumes[z], 255);
    const uint32_t Start = Begin(600);
    PlaySamples(8000, FT8XX_AUDIO_FORMAT_LINEAR);
    End(Start, 500, 'V', "PLAYER_VOL", Volumes[z]);
  }
}


//=============================================================================
// A sound of the sample player: slot 1.5 s, 0.7 s played
//=============================================================================
static void SampleSlot(uint16_t rateHz, eFT8XX_AudioFormat format, const char* label, uint32_t value)
{
  const uint32_t Start = Begin(1500);
  PlaySamples(rateHz, format);
  End(Start, 700, 'S', label, value);
}


//=============================================================================
// Sample player: rates, amplitudes, formats and both sources together
//=============================================================================
static void SectionSamples(void)
{
  SetVolume(255, 255);
  Cursor = 1500;                                  // The first load of the samples takes about 0.3 s
  static const uint16_t Rates[7] = { 8000, 11025, 16000, 22050, 32000, 44100, 48000 };
  FillLinear(100);
  LoadSamples();
  for (size_t z = 0; z < 7; ++z) SampleSlot(Rates[z], FT8XX_AUDIO_FORMAT_LINEAR, "LINEAR_RATE", Rates[z]);
  static const int8_t Peaks[6] = { 8, 16, 32, 64, 100, 127 };
  for (size_t z = 0; z < 6; ++z)                  // Same sine, 6 amplitudes (the next samples are loaded in the gap before the slot)
  {
    FillLinear(Peaks[z]);
    LoadSamples();
    SampleSlot(16000, FT8XX_AUDIO_FORMAT_LINEAR, "LINEAR_PEAK", (uint32_t)Peaks[z]);
  }
  FillUlaw(12700);
  LoadSamples();
  SampleSlot(16000, FT8XX_AUDIO_FORMAT_ULAW, "ULAW_RATE", 16000);
  for (int32_t HighFirst = 0; HighFirst < 2; ++HighFirst)
  {
    FillAdpcm(12700, HighFirst != 0);
    LoadSamples();
    SampleSlot(16000, FT8XX_AUDIO_FORMAT_ADPCM, (HighFirst != 0) ? "ADPCM_HIGH_NIBBLE_FIRST" : "ADPCM_LOW_NIBBLE_FIRST", 0);
  }
  FillLinear(100);                                // Both sources at the same time: sine 440 Hz (synthesizer) + 1000 Hz (player: 16000 / 16)
  LoadSamples();
  const uint32_t Start = Begin(1500);
  PlaySamples(16000, FT8XX_AUDIO_FORMAT_LINEAR);
  Synth(NOTE_A4, FT8XX_SOUND_SINE_WAVE);
  End(Start, 1000, 'S', "MIX_440_AND_1000");
}


//=============================================================================
// Play (or list when Dry) the section 'letter'
//=============================================================================
static void RunSection(char letter)
{
  LogCount = 0;
  SyncBeep();
  switch (letter)
  {
    case 'E': PlayEffects('E', 0, 24); break;                     // Waveforms and pips
    case 'F':                                                     // DTMF, percussion, mute test
      PlayEffects('F', 24, 36);
      PlayEffects('F', PERCUSSION_FIRST, 55);
      MuteTest();
      break;
    case 'G': PlayEffects('G', 36, PERCUSSION_FIRST); break;      // Instruments
    case 'P': SectionPitch('P', 21, 64); break;
    case 'Q': SectionPitch('Q', 65, 108); break;
    case 'V': SectionVolume(); break;
    case 'T': SectionOdd(); break;
    case 'W': case 'X': case 'Y': case 'Z':                       // The 256 values of the effect byte
      SectionCodes(letter, (uint16_t)(letter - 'W') * CODES_PER_SECTION);
      break;
    default: SectionSamples(); break;
  }
  Quiet();
}


//=============================================================================
// Dry run of all the sections: no hardware access, same code, same times
//=============================================================================
static void SendTimetable(void)
{
  Dry = true;
  for (const char* pLetter = "EFGPQVSWXYZT"; *pLetter != '\0'; ++pLetter)
  {
    RunSection(*pLetter);
    for (size_t z = 0; z < LogCount; ++z)
    {
      const LogEntry& Entry = LogTable[z];
      Serial.print("T ");
      Serial.print(Entry.T0);
      Serial.print(' ');
      Serial.print(Entry.T1);
      Serial.print(' ');
      Serial.print(Entry.Section);
      Serial.print(' ');
      Serial.print(Entry.Label);
      if (Entry.Value != 0)
      {
        Serial.print('_');
        Serial.print(Entry.Value);
      }
      Serial.println();
    }
  }
  Serial.println("DONE");
  Dry = false;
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
  Serial.println("FT8XX AudioSweep on " PORT_NAME);

  //--- Start the chip ----------------------------------
  Port_Begin(true);
  Port_Attach(&Dev);
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  Check(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");
  const uint32_t Commands[] = { FT8XX_CLEAR_COLOR_RGB(0, 0, 0), FT8XX_CLEAR(1, 1, 1), FT8XX_COLOR_RGB(255, 255, 255),
                                FT8XX_DRAW_TEXT_START(400, 240, 31, FT8XX_TEXT_OPT_CENTER), FT8XX_TEXT_16("AudioSweep"), FT8XX_DRAW_TEXT_END };
  Check(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  Check(FT8XX_CMD_SendCommands(&Dev, Commands, sizeof Commands / sizeof Commands[0]), "frame");
  Check(FT8XX_EndDisplayList(&Dev), "EndDisplayList");
  Check(FT8XX_SwapDisplayList(&Dev), "SwapDisplayList");
  Check(FT8XX_CMD_WaitEndGPUprocess(&Dev), "wait");
  Serial.println("READY: send E, F, G, P, Q, V, S, W, X, Y or Z to play a section, L for the timetable");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  if (Serial.available() == false) return;
  const char Letter = (char)Serial.read();
  if (Letter == 'L')
  {
    SendTimetable();
    return;
  }
  if ((Letter == 0) || (strchr("EFGPQVSWXYZT", Letter) == NULL)) return;
  RunSection(Letter);                             // Nothing is printed while a section plays
}
