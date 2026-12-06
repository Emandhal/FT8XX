/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the instruments.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppMusic.ino
 * @brief   Application note AN_266 "FT_App_Music", adapted to the driver and to the 800x480 display
 * @details A music synthesizer: a menu of ten instruments (the instruments of the synthesizer of the chip: harp, xylophone, tuba, glockenspiel, organ, trumpet, piano, chimes, music box,
 *          bell) and a two-octave keyboard (white and black keys, C4 to B5) drawn with rectangles whose tags are the notes. A key lights up while it is touched and plays the note of the
 *          selected instrument (MIDI note, 60 = middle C). The volume slider sets the volume of the synthesizer.
 *          The touch is not calibrated: the tags give the touched key whatever the matrix is.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define INSTRUMENT_COUNT  ( 10 )  //!< Count of instruments
#define NOTES_PER_OCTAVE  ( 12 )  //!< Count of notes of an octave
#define FIRST_NOTE        ( 60 )  //!< MIDI note of the first key (middle C)
#define NOTE_COUNT        ( 24 )  //!< Count of keys (two octaves)
#define KEYS_X            ( 20 )  //!< Keyboard: left
#define KEYS_Y            ( 215 ) //!< Keyboard: top
#define WHITE_W           ( 54 )  //!< Width of a white key
#define WHITE_H           ( 255 ) //!< Height of a white key
#define BLACK_W           ( 34 )  //!< Width of a black key
#define BLACK_H           ( 150 ) //!< Height of a black key

//! An instrument of the synthesizer
struct Instrument
{
  const char* pName;           //!< Name shown on the button
  eFT8XX_SoundEffect Effect;   //!< Sound of the synthesizer
};

static const Instrument Instruments[INSTRUMENT_COUNT] =
{
  { "Harp",         FT8XX_SOUND_HARP },
  { "Xylophone",    FT8XX_SOUND_XYLOPHONE },
  { "Tuba",         FT8XX_SOUND_TUBA },
  { "Glockenspiel", FT8XX_SOUND_GLOCKENSPIEL },
  { "Organ",        FT8XX_SOUND_ORGAN },
  { "Trumpet",      FT8XX_SOUND_TRUMPET },
  { "Piano",        FT8XX_SOUND_PIANO },
  { "Chimes",       FT8XX_SOUND_CHIMES },
  { "Music box",    FT8XX_SOUND_MUSIC_BOX },
  { "Bell",         FT8XX_SOUND_BELL },
};

//! Tags (the tags of the keys are the MIDI notes)
enum
{
  TAG_INSTRUMENT0 = 100,
  TAG_VOLUME      = 150,
};

static const bool IsBlack[NOTES_PER_OCTAVE] = { false, true, false, true, false, false, true, false, true, false, true, false }; //!< C C# D D# E F F# G G# A A# B

static int32_t  Selected = 6;     //!< Selected instrument (piano)
static uint16_t Volume   = 40000; //!< Volume of the synthesizer (value of the slider)
static uint8_t  LastTag  = 0;     //!< Tag touched at the previous frame
static uint8_t  Pressed  = 0;     //!< MIDI note of the pressed key, 0 = none

//-----------------------------------------------------------------------------





//=============================================================================
// Set the volume of the synthesizer from the slider
//=============================================================================
static void SetVolume(void)
{
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 255, (uint8_t)(Volume >> 8)), "SetVolume");
}


//=============================================================================
// Draw the instruments: two rows of five buttons
//=============================================================================
static void DrawInstruments(void)
{
  BgColor(RGB(30, 40, 70));
  FgColor(RGB(50, 80, 140));
  for (int32_t z = 0; z < INSTRUMENT_COUNT; ++z)
  {
    CMDS(FT8XX_TAG(TAG_INSTRUMENT0 + z));
    if (z == Selected) FgColor(RGB(220, 120, 20));
    else FgColor(RGB(50, 80, 140));
    Button(20 + (z % 5) * 150, 50 + (z / 5) * 56, 140, 48, 27, FT8XX_OBJECT_OPT_3D, Instruments[z].pName);
  }
  CMDS(FT8XX_TAG(0));
}


//=============================================================================
// Draw the keyboard: the white keys, then the black keys on top
//=============================================================================
static void DrawPiano(void)
{
  int32_t WhiteIndex = 0;
  for (int32_t NoteIndex = 0; NoteIndex < NOTE_COUNT; ++NoteIndex)
  {
    if (IsBlack[NoteIndex % NOTES_PER_OCTAVE]) continue;
    const uint8_t Midi = (uint8_t)(FIRST_NOTE + NoteIndex);
    CMDS(FT8XX_TAG(Midi));
    Rect(KEYS_X + WhiteIndex * WHITE_W, KEYS_Y, KEYS_X + WhiteIndex * WHITE_W + WHITE_W - 3, KEYS_Y + WHITE_H, (Pressed == Midi) ? RGB(255, 190, 60) : RGB(245, 245, 245));
    ++WhiteIndex;
  }
  WhiteIndex = 0;
  for (int32_t NoteIndex = 0; NoteIndex < NOTE_COUNT; ++NoteIndex)
  {
    if (IsBlack[NoteIndex % NOTES_PER_OCTAVE] == false)
    {
      ++WhiteIndex;
      continue;
    }
    const uint8_t Midi = (uint8_t)(FIRST_NOTE + NoteIndex);
    CMDS(FT8XX_TAG(Midi));
    Rect(KEYS_X + WhiteIndex * WHITE_W - BLACK_W / 2 - 1, KEYS_Y, KEYS_X + WhiteIndex * WHITE_W + BLACK_W / 2 - 2, KEYS_Y + BLACK_H, (Pressed == Midi) ? RGB(255, 140, 20) : RGB(15, 15, 20));
  }
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppMusic", true, false);
  SetVolume();
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  //--- Touch -------------------------------------------
  uint8_t TrackTag = 0;
  const uint16_t TrackValue = TrackerValue(&TrackTag);
  const uint8_t Tag = TouchTag();
  const bool IsKey = (Tag >= FIRST_NOTE) && (Tag < FIRST_NOTE + NOTE_COUNT);
  Pressed = IsKey ? Tag : 0;
  if (Tag != LastTag)
  {
    if (IsKey) Note(Tag, Instruments[Selected].Effect);
    else if ((Tag >= TAG_INSTRUMENT0) && (Tag < TAG_INSTRUMENT0 + INSTRUMENT_COUNT)) Selected = Tag - TAG_INSTRUMENT0;
    LastTag = Tag;
  }
  if (TrackTag == TAG_VOLUME)
  {
    Volume = TrackValue;
    SetVolume();
  }

  FrameBegin(20, 20, 30);
  Text(SCREEN_W / 2, 22, 30, FT8XX_TEXT_OPT_CENTER, "Music synthesizer: %s", Instruments[Selected].pName);
  DrawInstruments();

  //--- Volume ------------------------------------------
  White();
  Text(30, 158, 26, 0, "Volume");
  CMDS(FT8XX_TAG(TAG_VOLUME));                           // Before the slider: its pixels carry the tag that the tracker follows
  Slider(30, 175, 740, 14, FT8XX_OBJECT_OPT_3D, Volume, 65535);
  Track(30, 165, 740, 34, TAG_VOLUME);
  CMDS(FT8XX_TAG(0));

  DrawPiano();
  White();
  FrameEnd();
  AppPoll();
}
