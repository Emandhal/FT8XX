/*!*****************************************************************************
 * @file    FT8XX_App.cpp
 * @brief   Helpers of the example (see FT8XX_App.h)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Port.h"
#include "FT8XX_App.h"
#include "FT8XX_TouchMatrix.h" // Calibration of the touch screen kept by the example
//-----------------------------------------------------------------------------

FT8XX Dev; //!< The driver structure

static const int32_t AppTouchMatrices[][CALIBRATE_LINE] = { APP_TOUCH_MATRICES }; //!< Touch matrices of the screens
#define APP_TOUCH_MATRIX_COUNT  ( sizeof AppTouchMatrices / sizeof AppTouchMatrices[0] )

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Error handling and frames
//********************************************************************************************************************
//=============================================================================
// Show an error. A co-processor error (a frame with more than 2048 display list commands, for example) is not fatal: the driver has already reset the co-processor,
// the frame is lost and the next one is drawn
//=============================================================================
void AppCheck(eERRORRESULT error, const char* what)
{
  if (error == ERR_NONE) return;
  if (ERR_ERROR_Get(error) == ERR__COPROCESSOR_ERROR)
  {
    Serial.print("Co-processor error in ");
    Serial.print(what);
    Serial.println(" (display list too long?): reset by the driver, frame dropped");
    return;
  }
  Serial.print("ERROR in ");
  Serial.print(what);
  Serial.print(": 0x");
  Serial.println((unsigned long)error, HEX);
  while (true) delay(1000);
}


//=============================================================================
// Send commands to the co-processor
//=============================================================================
void Cmds(const uint32_t* cmds, size_t count)
{
  AppCheck(FT8XX_CMD_SendCommands(&Dev, cmds, count), "SendCommands");
}


//=============================================================================
// Start of a frame: FrameBegin() ... widgets, drawing ... FrameEnd()
//=============================================================================
void FrameBegin(uint8_t red, uint8_t green, uint8_t blue)
{
  AppCheck(FT8XX_StartDisplayList(&Dev), "StartDisplayList");
  CMDS(FT8XX_CLEAR_COLOR_RGB(red, green, blue), FT8XX_CLEAR(1, 1, 1), FT8XX_COLOR_RGB(255, 255, 255));
}


//=============================================================================
// End of a frame
//=============================================================================
void FrameEnd(void)
{
  AppCheck(FT8XX_EndDisplayList(&Dev), "EndDisplayList");
  AppCheck(FT8XX_SwapDisplayList(&Dev), "SwapDisplayList");
  AppCheck(FT8XX_CMD_WaitEndGPUprocess(&Dev), "WaitEndGPUprocess");
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Widgets of the co-processor: the functions of the driver (FT8XX_USE_WIDGETS), with the error check of the examples. Colors are 0xRRGGBB.
// The parameters are the ones of the commands CMD_xxx (see the programmer's guide of the chip)
//********************************************************************************************************************
//=============================================================================
// Gauge
//=============================================================================
void Gauge(int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t major, uint16_t minor, uint16_t value, uint16_t range)
{
  AppCheck(FT8XX_DrawGauge(&Dev, x, y, radius, options, major, minor, value, range), "DrawGauge");
}


//=============================================================================
// Clock
//=============================================================================
void Clock(int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t hours, uint16_t minutes, uint16_t seconds, uint16_t milliseconds)
{
  AppCheck(FT8XX_DrawClock(&Dev, x, y, radius, options, hours, minutes, seconds, milliseconds), "DrawClock");
}


//=============================================================================
// Dial
//=============================================================================
void Dial(int16_t x, int16_t y, uint16_t radius, uint16_t options, uint16_t value)
{
  AppCheck(FT8XX_DrawDial(&Dev, x, y, radius, options, value), "DrawDial");
}


//=============================================================================
// Color gradient
//=============================================================================
void Gradient(int16_t x0, int16_t y0, uint32_t rgb0, int16_t x1, int16_t y1, uint32_t rgb1)
{
  AppCheck(FT8XX_DrawGradient(&Dev, x0, y0, rgb0, x1, y1, rgb1), "DrawGradient");
}


//=============================================================================
// Slider
//=============================================================================
void Slider(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint16_t range)
{
  AppCheck(FT8XX_DrawSlider(&Dev, x, y, width, height, options, value, range), "DrawSlider");
}


//=============================================================================
// Progress bar
//=============================================================================
void Progress(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t options, uint16_t value, uint16_t range)
{
  AppCheck(FT8XX_DrawProgress(&Dev, x, y, width, height, options, value, range), "DrawProgress");
}


//=============================================================================
// Number
//=============================================================================
void Number(int16_t x, int16_t y, uint16_t font, uint16_t options, int32_t number)
{
  AppCheck(FT8XX_DrawNumber(&Dev, x, y, (uint8_t)font, options, number), "DrawNumber");
}


//=============================================================================
// Tracker of the touch engine
//=============================================================================
void Track(int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t tag)
{
  AppCheck(FT8XX_TOUCH_SetTracker(&Dev, x, y, width, height, tag), "SetTracker");
}


//=============================================================================
// Foreground color of the widgets
//=============================================================================
void FgColor(uint32_t rgb)
{
  AppCheck(FT8XX_SetForeColor(&Dev, (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb), "SetForeColor");
}


//=============================================================================
// Background color of the widgets
//=============================================================================
void BgColor(uint32_t rgb)
{
  AppCheck(FT8XX_SetBackColor(&Dev, (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb), "SetBackColor");
}


//=============================================================================
// Color of the 3D effect gradient of the widgets
//=============================================================================
void GradColor(uint32_t rgb)
{
  AppCheck(FT8XX_SetGradientColor(&Dev, (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb), "SetGradientColor");
}


//=============================================================================
// Button: the label of the driver is a printf format, the text is given as an argument
//=============================================================================
void Button(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t font, uint16_t options, const char* text)
{
  AppCheck(FT8XX_DrawButton(&Dev, x, y, width, height, (uint8_t)font, options, "%s", text), "DrawButton");
}


//=============================================================================
// Row of keys: the tag of each key is its character; options = style | the character drawn as pressed
//=============================================================================
void Keys(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t font, uint16_t options, const char* keys)
{
  AppCheck(FT8XX_DrawKeys(&Dev, x, y, width, height, (uint8_t)font, options, keys), "DrawKeys");
}


//=============================================================================
// Toggle: the two labels are separated by the character 0xFF in 'text', e.g. "off\xFF" "on"
//=============================================================================
void Toggle(int16_t x, int16_t y, uint16_t width, uint16_t font, uint16_t options, uint16_t state, const char* text)
{
  char LabelOff[24], LabelOn[24];
  const char* pSeparator = strchr(text, '\xFF');
  if (pSeparator == NULL)
  {
    snprintf(LabelOff, sizeof LabelOff, "%s", text);
    LabelOn[0] = 0;
  }
  else
  {
    snprintf(LabelOff, sizeof LabelOff, "%.*s", (int)(pSeparator - text), text);
    snprintf(LabelOn, sizeof LabelOn, "%s", pSeparator + 1);
  }
  AppCheck(FT8XX_DrawToggle(&Dev, x, y, width, (uint8_t)font, options, state, LabelOff, LabelOn), "DrawToggle");
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Drawing, text, logo, memory and sound
//********************************************************************************************************************
//=============================================================================
// Line from (x0,y0) to (x1,y1) in pixels, width in pixels (the chip draws it with 1/16 pixel units)
//=============================================================================
// noclone: arm-none-eabi-gcc 7.2 (Arduino GIGA) can replace a float parameter of a cloned function by an integer constant, not converted (read as about 0)
__attribute__((noclone)) void Line(float x0, float y0, float x1, float y1, float width, uint32_t rgb)
{
  CMDS(FT8XX_COLOR_RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF), FT8XX_LINE_WIDTH((int32_t)(width * 16.0f)), FT8XX_BEGIN(FT8XX_PRIM_OP_LINES),
       FT8XX_VERTEX2F((int32_t)(x0 * 16.0f), (int32_t)(y0 * 16.0f)), FT8XX_VERTEX2F((int32_t)(x1 * 16.0f), (int32_t)(y1 * 16.0f)), FT8XX_END);
}


//=============================================================================
// Filled rectangle (pixels)
//=============================================================================
void Rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t rgb)
{
  CMDS(FT8XX_COLOR_RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF), FT8XX_BEGIN(FT8XX_PRIM_OP_RECTS), FT8XX_VERTEX2F(x0 * 16, y0 * 16), FT8XX_VERTEX2F(x1 * 16, y1 * 16), FT8XX_END);
}


//=============================================================================
// Filled disc (pixels)
//=============================================================================
// noclone: arm-none-eabi-gcc 7.2 (Arduino GIGA) can replace a float parameter of a cloned function by an integer constant, not converted (read as about 0)
__attribute__((noclone)) void Disc(float x, float y, float radius, uint32_t rgb)
{
  CMDS(FT8XX_COLOR_RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF), FT8XX_POINT_SIZE((int32_t)(radius * 16.0f)), FT8XX_BEGIN(FT8XX_PRIM_OP_POINTS),
       FT8XX_VERTEX2F((int32_t)(x * 16.0f), (int32_t)(y * 16.0f)), FT8XX_END);
}


//=============================================================================
// White color for the following widgets and texts
//=============================================================================
void White(void)
{
  CMDS(FT8XX_COLOR_RGB(255, 255, 255));
}


//=============================================================================
// Text with a printf format (driver function)
//=============================================================================
void Text(int16_t x, int16_t y, uint8_t font, uint16_t options, const char* format, ...)
{
  char Buffer[100];
  va_list Args;
  va_start(Args, format);
  vsnprintf(Buffer, sizeof Buffer, format, Args);
  va_end(Args);
  AppCheck(FT8XX_DrawText(&Dev, x, y, font, (setFT8XX_TextOptParam)options, "%s", Buffer), "DrawText");
}


//=============================================================================
// CMD_LOGO: the co-processor plays the logo animation for 2.5 s
//=============================================================================
// During this time the host must not access the chip (the reads of REG_CMD_READ of the driver included); at the end the co-processor writes 0 in REG_CMD_READ and
// REG_CMD_WRITE and waits for the next command at the start of RAM_CMD: the pointers cached by the driver are set to 0 too
void PlayChipLogo(void)
{
  CMDS(FT8XX_CMD(FT8XX_CMD_LOGO));
  delay(2700);                       // No bus access during the animation
  uint32_t ReadPointer = 0xFFFF, WritePointer = 0xFFFF;
  AppCheck(FT8XX_ReadRegister(&Dev, RegFT8XX_REG_CMD_READ, &ReadPointer), "REG_CMD_READ");
  AppCheck(FT8XX_ReadRegister(&Dev, RegFT8XX_REG_CMD_WRITE, &WritePointer), "REG_CMD_WRITE");
  Serial.print("After CMD_LOGO: REG_CMD_READ = ");
  Serial.print(ReadPointer);
  Serial.print(", REG_CMD_WRITE = ");
  Serial.println(WritePointer);
  Dev.Cache.ReadBufferPointer  = 0;
  Dev.Cache.WriteBufferPointer = 0;
}


//=============================================================================
// Copy bytes into the RAM_G with the host (the driver writes them by transactions of FT8XX_MEMORY_CHUNK_SIZE bytes)
//=============================================================================
void RamgWrite(uint32_t address, const uint8_t* data, uint32_t size)
{
  AppCheck(FT8XX_WriteMemory(&Dev, address, data, size), "WriteMemory");
}


//=============================================================================
// A note of the synthesizer: MIDI note (60 = middle C) and instrument
//=============================================================================
void Note(uint8_t midi, eFT8XX_SoundEffect instrument)
{
  AppCheck(FT8XX_AUDIO_SetMIDIsound(&Dev, midi, instrument), "SetMIDIsound");
  AppCheck(FT8XX_AUDIO_PlaySound(&Dev), "PlaySound");
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Touch
//********************************************************************************************************************
//=============================================================================
// Position of the touch (screen coordinates after the touch matrix), true if the screen is touched. A touch lost for less than APP_TOUCH_HOLD_MS keeps its last position
//=============================================================================
bool TouchPoint(int16_t* pX, int16_t* pY)
{
  static int16_t  LastX  = FT8XX_NO_TOUCH;
  static int16_t  LastY  = FT8XX_NO_TOUCH;
  static uint32_t SeenMs = 0;
  AppCheck(FT8XX_TOUCH_GetPoint(&Dev, 0, pX, pY, NULL, NULL, NULL), "TOUCH_GetPoint");
  if (*pX != FT8XX_NO_TOUCH)
  {
    LastX  = *pX;
    LastY  = *pY;
    SeenMs = millis();
  }
  else if ((LastX != FT8XX_NO_TOUCH) && (millis() - SeenMs < APP_TOUCH_HOLD_MS))
  {
    *pX = LastX;
    *pY = LastY;
  }
  else LastX = FT8XX_NO_TOUCH;
  return *pX != FT8XX_NO_TOUCH;
}


//=============================================================================
// Tag of the object under the finger. A tag lost for less than APP_TOUCH_HOLD_MS is kept
//=============================================================================
uint8_t TouchTag(void)
{
  static uint8_t  LastTag = 0;
  static uint32_t SeenMs  = 0;
  uint8_t Tag = 0;
  AppCheck(FT8XX_TOUCH_GetPoint(&Dev, 0, NULL, NULL, &Tag, NULL, NULL), "TOUCH_GetPoint");
  if (Tag != 0)
  {
    LastTag = Tag;
    SeenMs  = millis();
  }
  else if ((LastTag != 0) && (millis() - SeenMs < APP_TOUCH_HOLD_MS)) Tag = LastTag;
  else LastTag = 0;
  return Tag;
}


//=============================================================================
// Pressure of the finger (REG_TOUCH_RZ: 32767 = no touch, small value = hard press)
//=============================================================================
uint16_t TouchPressure(void)
{
  uint32_t Resistance = 0;
  AppCheck(FT8XX_ReadRegister(&Dev, RegFT8XX_REG_TOUCH_RZ, &Resistance), "REG_TOUCH_RZ");
  return (uint16_t)Resistance;
}


//=============================================================================
// Value of a tracker (CMD_TRACK): 16 bits, the object it follows says what it means (dial: angle 0..65535, slider: position). A tracker lost for less than
// APP_TOUCH_HOLD_MS is kept with its last value
//=============================================================================
uint16_t TrackerValue(uint8_t* pTag)
{
  static uint8_t  LastTag   = 0;
  static uint16_t LastValue = 0;
  static uint32_t SeenMs    = 0;
  uint16_t Value = 0;
  uint8_t Tag = 0;
  AppCheck(FT8XX_TOUCH_GetTracker(&Dev, 0, &Tag, &Value), "TOUCH_GetTracker");
  if (Tag != 0)
  {
    LastTag   = Tag;
    LastValue = Value;
    SeenMs    = millis();
  }
  else if ((LastTag != 0) && (millis() - SeenMs < APP_TOUCH_HOLD_MS))
  {
    Tag   = LastTag;
    Value = LastValue;
  }
  else LastTag = 0;
  if (pTag != NULL) *pTag = Tag;
  return Value;
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Touch matrix kept for each screen: the table APP_TOUCH_MATRICES of FT8XX_TouchMatrix.h (one line per screen, the index is APP_SCREEN_INDEX, 0 by default).
// A screen that has its line gets its matrix from the driver at Init_FT8XX() (FT8XX_TouchConfig.Transform), the three dots are not asked.
//********************************************************************************************************************
//=============================================================================
// The matrix of the screen 'screen' in 'pMatrix': true if its line exists and is not all zero (zero = not calibrated yet)
//=============================================================================
bool AppStoredMatrix(uint8_t screen, FT8XX_TouchTransform* pMatrix)
{
  if (screen >= APP_TOUCH_MATRIX_COUNT) return false;
  uint32_t Any = 0;
  for (int32_t z = 0; z < CALIBRATE_LINE; ++z)
  {
    pMatrix->TRANSFORM[z] = (uint32_t)AppTouchMatrices[screen][z];
    Any |= pMatrix->TRANSFORM[z];
  }
  return Any != 0;
}


//=============================================================================
// Calibration of the screen 'screen' (three dots, 30 s each), then the line to put in FT8XX_TouchMatrix.h is printed
//=============================================================================
void AppCalibrate(FT8XX* pDev, const FT8XX_Config* pConf, uint8_t screen)
{
  FT8XX_TouchTransform Matrix;
  if (FT8XX_TOUCH_Calibrate(pDev, &pConf->DisplayConfig, &Matrix) != ERR_NONE)
  {
    Serial.println("Touch calibration skipped (no touch): default matrix");
    return;
  }
  AppCheck(FT8XX_TOUCH_SetMatrixTransform(pDev, &Matrix), "SetMatrixTransform");
  Serial.print("Touch calibrated. Line ");
  Serial.print(screen);
  Serial.println(" of APP_TOUCH_MATRICES in FT8XX_TouchMatrix.h (no calibration next time):");
  Serial.print("  { ");
  for (int32_t z = 0; z < CALIBRATE_LINE; ++z)
  {
    Serial.print((long)(int32_t)Matrix.TRANSFORM[z]);
    Serial.print((z < CALIBRATE_LINE - 1) ? ", " : " }");
  }
  Serial.println();
}

//-----------------------------------------------------------------------------





//********************************************************************************************************************
// Start of the application and screen copy
//********************************************************************************************************************
//=============================================================================
// Start the chip. calibrate = true: the three dots of the touch calibration (30 s per dot, the default matrix is kept when nobody touches) unless the screen has its
// matrix in FT8XX_TouchMatrix.h
//=============================================================================
void AppStart(const char* name, bool audio, bool calibrate)
{
  //--- Setup serial port -------------------------------
  Serial.begin(115200);
  const uint32_t Start = millis();
  while ((Serial == false) && (millis() - Start < 2000)) { }
  Serial.print(name);
  Serial.println(" on " PORT_NAME);

  //--- Start the chip ----------------------------------
  Port_Begin(audio);
  Port_Attach(&Dev);
  FT8XX_Config Conf = Riverdi_RVT50_Config();
  FT8XX_TouchTransform Stored;
  const bool HasMatrix = AppStoredMatrix(APP_SCREEN_INDEX, &Stored);
  if (HasMatrix) Conf.TouchConfig.Transform = &Stored; // The driver writes it in the chip during Init_FT8XX()
  AppCheck(Init_FT8XX(&Dev, &Conf), "Init_FT8XX");

  //--- Touch matrix ------------------------------------
#if defined(APP_NO_CALIBRATION)
  calibrate = false;                                   // -DAPP_NO_CALIBRATION: never wait for the three taps
#endif
  if (HasMatrix)
  {
    Serial.print("Touch matrix of the screen ");
    Serial.print(APP_SCREEN_INDEX);
    Serial.println(" from FT8XX_TouchMatrix.h");
  }
  else if (calibrate) AppCalibrate(&Dev, &Conf, APP_SCREEN_INDEX);
  Serial.println("Send 's' on the serial port to get a copy of the screen (Arduino/snap.ps1)");
}


//=============================================================================
// Screen copy: FT8XX_Snapshot() (CMD_SNAPSHOT2) into the end of the RAM_G (RGB565), read with FT8XX_ReadMemory(), dumped as text: SNAP_BEGIN w h, runs
// "count(16 bits) value(16 bits)" in hex, SNAP_END sum
//=============================================================================
void DumpSnapshot(void)
{
  delay(100);
  AppCheck(FT8XX_Snapshot(&Dev, FT8XX_BMP_FORMAT_RGB565, APP_SNAP_ADDR, 0, 0, SCREEN_W, SCREEN_H), "Snapshot");
  Serial.print("SNAP_BEGIN ");
  Serial.print(SCREEN_W);
  Serial.print(' ');
  Serial.println(SCREEN_H);
  uint32_t Sum = 0;
  uint16_t Run = 0, Value = 0;
  char TextLine[96];
  size_t Length = 0;
  static uint8_t Row[SCREEN_W * 2];
  for (uint32_t y = 0; y < SCREEN_H; ++y)
  {
    AppCheck(FT8XX_ReadMemory(&Dev, APP_SNAP_ADDR + y * SCREEN_W * 2u, Row, sizeof Row), "ReadMemory");
    for (uint32_t x = 0; x < SCREEN_W; ++x)
    {
      const uint16_t Color = (uint16_t)(Row[2 * x] | ((uint16_t)Row[2 * x + 1] << 8));
      Sum += Color;
      if ((Run > 0) && (Color == Value) && (Run < 0xFFFF))
      {
        ++Run;
        continue;
      }
      if (Run > 0)
      {
        Length += (size_t)snprintf(TextLine + Length, sizeof TextLine - Length, "%04X%04X", Run, Value);
        if (Length > 80)
        {
          TextLine[Length] = 0;
          Serial.println(TextLine);
          Length = 0;
        }
      }
      Run = 1;
      Value = Color;
    }
  }
  if (Run > 0) Length += (size_t)snprintf(TextLine + Length, sizeof TextLine - Length, "%04X%04X", Run, Value);
  if (Length > 0)
  {
    TextLine[Length] = 0;
    Serial.println(TextLine);
  }
  Serial.print("SNAP_END ");
  Serial.println(Sum);
}


//=============================================================================
// Process the serial port: call it in loop()
//=============================================================================
void AppPoll(void)
{
  while (Serial.available())
  {
    if (Serial.read() == 's') DumpSnapshot();
  }
}
