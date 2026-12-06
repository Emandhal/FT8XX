/*
 * Hardware setup:
 *
 * 1) Connect the Riverdi RVT50AQFFWR00 display (FT812, 800x480, resistive touch) to the FPC connector of the Riverdi Arduino TFT shield.
 * 2) Backlight supply: put a jumper on CN4 of the shield (top pair = 3V3, bottom pair = 5V). Not needed if the resistor R5 is fitted instead of R2.
 * 3) Plug the shield into an Arduino GIGA R1 or an Arduino Due (D13 SCK, D12 MISO, D11 MOSI, D10 CS, D9 INT, D8 PD, D5 SD card chip select, D4 audio amplifier).
 *    The Due uses the hardware SPI of its 6-pin header, wired by the shield to D11-D13 (software SPI on D11-D13 with -DFT8XX_DUE_SOFTWARE_SPI).
 * 4) Connect a speaker (8 ohms, 1 W) to CN1 of the shield to hear the clicks.
 * 5) Power the board by connecting a USB cable (Due: PROGRAMMING port) and plugging it into your PC.
 * 6) Connect a terminal at 115200 bauds to see the messages. Send 's' to get a copy of the screen.
 * 7) At the start, tap the three dots of the touch calibration (30 s each) unless FT8XX_TouchMatrix.h has the line of the screen.
 */
//=============================================================================

/*!*****************************************************************************
 * @file    AppKeyboard.ino
 * @brief   Application note AN_420 "FT_App_Keyboard", adapted to the driver and to the 800x480 display
 * @details A multiline editor and an on-screen keyboard built with CMD_KEYS (a row of keys; the tag of each key is its character, read in REG_TOUCH_TAG) and CMD_BUTTON.
 *          Keys: letters, "a^" = caps lock, "12*" = numbers and symbols layout ("abc" goes back), "<-" = backspace, "Clear", "Space". A click is played for each key.
 *          The touch is calibrated at the start (-DAPP_NO_CALIBRATION keeps the default matrix).
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
//-----------------------------------------------------------------------------

#define TEXT_MAX        ( 240 ) //!< Count of characters of the editor
#define CHARS_PER_LINE  ( 40 )  //!< Count of characters of a line
#define LINE_COUNT      ( 6 )   //!< Count of lines shown
#define CURSOR_BLINK    ( 500 ) //!< Half period of the cursor in milliseconds

//! Tags of the special keys
enum
{
  TAG_CAPS      = 1,
  TAG_MODE      = 2,
  TAG_CLEAR     = 3,
  TAG_BACKSPACE = 8,
  TAG_SPACE     = ' ',
};

//! Layouts of the keyboard
enum Layout
{
  LAYOUT_LOWER,
  LAYOUT_UPPER,
  LAYOUT_NUMBERS,
};

static char   Buffer[TEXT_MAX + 1] = "";            //!< Text of the editor
static size_t Length               = 0;             //!< Length of the text
static Layout Mode                 = LAYOUT_LOWER;  //!< Layout of the keyboard
static uint8_t LastTag             = 0;             //!< Tag touched at the previous frame

//-----------------------------------------------------------------------------





//=============================================================================
// Play the click of a key
//=============================================================================
static void Click(void)
{
  AppCheck(FT8XX_AUDIO_SetMIDIsound(&Dev, 60, FT8XX_SOUND_CLICK), "SetMIDIsound");
  AppCheck(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}


//=============================================================================
// Process a key (its tag is its character)
//=============================================================================
static void KeyPressed(uint8_t tag)
{
  if (tag == TAG_CAPS) Mode = (Mode == LAYOUT_UPPER) ? LAYOUT_LOWER : LAYOUT_UPPER;
  else if (tag == TAG_MODE) Mode = (Mode == LAYOUT_NUMBERS) ? LAYOUT_LOWER : LAYOUT_NUMBERS;
  else if (tag == TAG_CLEAR)
  {
    Length    = 0;
    Buffer[0] = 0;
  }
  else if (tag == TAG_BACKSPACE)
  {
    if (Length > 0) Buffer[--Length] = 0;
  }
  else if ((tag >= ' ') && (tag < 127) && (Length < TEXT_MAX))
  {
    Buffer[Length++] = (char)tag;
    Buffer[Length]   = 0;
  }
  else return;
  Click();
}


//=============================================================================
// Draw the editor: the text is cut every CHARS_PER_LINE characters, a cursor blinks at the end
//=============================================================================
static void DrawEditor(void)
{
  Rect(10, 10, 790, 215, RGB(255, 255, 255));
  char LineText[CHARS_PER_LINE + 2];
  size_t Position = 0;
  int32_t Row = 0;
  CMDS(FT8XX_COLOR_RGB(0, 0, 0));
  do
  {
    size_t Count = Length - Position;
    if (Count > CHARS_PER_LINE) Count = CHARS_PER_LINE;
    memcpy(LineText, &Buffer[Position], Count);
    LineText[Count] = 0;
    if ((Position + Count >= Length) && (((millis() / CURSOR_BLINK) & 1) != 0)) // Cursor
    {
      LineText[Count]     = '_';
      LineText[Count + 1] = 0;
    }
    Text(20, 20 + Row * 32, 28, 0, "%s", LineText);
    Position += Count;
    ++Row;
  } while ((Position < Length) && (Row < LINE_COUNT));
  White();
}


//=============================================================================
// Draw the keyboard, the key 'tag' is shown pressed
//=============================================================================
static void DrawKeyboard(uint8_t tag)
{
  BgColor(RGB(20, 50, 90));
  FgColor(RGB(30, 90, 160));
  const bool Numbers = (Mode == LAYOUT_NUMBERS);
  const char* pRow1 = Numbers ? "1234567890" : (Mode == LAYOUT_UPPER) ? "QWERTYUIOP" : "qwertyuiop";
  const char* pRow2 = Numbers ? "-/:;()$&@\"" : (Mode == LAYOUT_UPPER) ? "ASDFGHJKL" : "asdfghjkl";
  const char* pRow3 = Numbers ? ".,?!'_" : (Mode == LAYOUT_UPPER) ? "ZXCVBNM" : "zxcvbnm";
  Keys(10, 228, 780, 56, 29, FT8XX_OBJECT_OPT_3D | tag, pRow1);
  Keys(10 + (Numbers ? 0 : 39), 290, Numbers ? 780 : 702, 56, 29, FT8XX_OBJECT_OPT_3D | tag, pRow2);
  CMDS(FT8XX_TAG(TAG_CAPS));
  Button(10, 352, 92, 56, 29, FT8XX_OBJECT_OPT_3D, "a^");
  Keys(110, 352, Numbers ? 400 : 570, 56, 29, FT8XX_OBJECT_OPT_3D | tag, pRow3);
  CMDS(FT8XX_TAG(TAG_BACKSPACE));
  Button(690, 352, 100, 56, 29, FT8XX_OBJECT_OPT_3D, "<-");
  CMDS(FT8XX_TAG(TAG_MODE));
  Button(10, 414, 130, 56, 29, FT8XX_OBJECT_OPT_3D, Numbers ? "abc" : "12*");
  CMDS(FT8XX_TAG(TAG_SPACE));
  Button(150, 414, 480, 56, 29, FT8XX_OBJECT_OPT_3D, "Space");
  CMDS(FT8XX_TAG(TAG_CLEAR));
  Button(640, 414, 150, 56, 29, FT8XX_OBJECT_OPT_3D, "Clear");
  CMDS(FT8XX_TAG(0));
}

//-----------------------------------------------------------------------------





//=============================================================================
// Setup
//=============================================================================
void setup()
{
  AppStart("AppKeyboard", true, true);
  AppCheck(FT8XX_AUDIO_SetVolume(&Dev, 150, 150), "SetVolume");
}


//=============================================================================
// Main loop
//=============================================================================
void loop()
{
  const uint8_t Tag = TouchTag();
  if ((Tag != LastTag) && (Tag != 0)) KeyPressed(Tag);
  LastTag = Tag;

  FrameBegin(0, 20, 40);
  DrawEditor();
  DrawKeyboard(Tag);
  FrameEnd();
  AppPoll();
}
