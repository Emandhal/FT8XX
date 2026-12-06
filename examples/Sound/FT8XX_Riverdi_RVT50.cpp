/*!*****************************************************************************
 * @file    FT8XX_Riverdi_RVT50.cpp
 * @brief   Pins of the Riverdi Arduino TFT shield and driver configuration of the RVT50AQFFWR00 display (see FT8XX_Riverdi_RVT50.h)
 * @details With a new screen, the example ScreenOffsets gives the values of DisplayConfig.Hoffset, Hsync1, Voffset and Vsync1 to put here.
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "FT8XX_Riverdi_RVT50.h"
//-----------------------------------------------------------------------------

#define SD_RELEASE_CLOCKS  ( 400000ul ) //!< Most clocks sent to free MISO (a data transfer of the card ends within them)
#define SD_FREE_CLOCKS     ( 1000u )    //!< Clocks with MISO high which show that the line is free
#define SD_CMD0_TRIES      ( 5u )       //!< Count of tries of CMD0
#define SD_ANSWER_BYTES    ( 16u )      //!< Bytes read to get the answer of a command
#define SD_IN_IDLE_STATE   ( 0x01u )    //!< Answer of CMD0 of a card in SPI mode





//=============================================================================
// [STATIC] One byte to the micro-SD card, SPI mode 0 at 500 kHz at most, with the pins as GPIO
//=============================================================================
static uint8_t SDcardByte(uint8_t out)
{
  uint8_t In = 0;
  for (int8_t z = 7; z >= 0; --z)
  {
    digitalWrite(RIVERDI_PIN_MOSI, ((out >> z) & 1) ? HIGH : LOW);
    delayMicroseconds(1);
    digitalWrite(RIVERDI_PIN_SCK, HIGH);
    delayMicroseconds(1);
    In = (uint8_t)((In << 1) | ((digitalRead(RIVERDI_PIN_MISO) == HIGH) ? 1 : 0));
    digitalWrite(RIVERDI_PIN_SCK, LOW);
  }
  return In;
}


//=============================================================================
// Put the micro-SD card of the shield in SPI mode
//=============================================================================
bool Riverdi_SDcardRelease(void)
{
  pinMode(RIVERDI_PIN_SD_CS, OUTPUT);
  digitalWrite(RIVERDI_PIN_SD_CS, HIGH);
  pinMode(RIVERDI_PIN_CS, OUTPUT);
  digitalWrite(RIVERDI_PIN_CS, HIGH);      // The display ignores the bus
  pinMode(RIVERDI_PIN_MOSI, OUTPUT);
  digitalWrite(RIVERDI_PIN_MOSI, HIGH);
  pinMode(RIVERDI_PIN_SCK, OUTPUT);
  digitalWrite(RIVERDI_PIN_SCK, LOW);
  pinMode(RIVERDI_PIN_MISO, INPUT_PULLUP); // A free line reads 1

  //--- Free MISO ---------------------------------------
  uint32_t HighClocks = 0;
  for (uint32_t Clocks = 0; (Clocks < SD_RELEASE_CLOCKS) && (HighClocks < SD_FREE_CLOCKS); Clocks += 8)
    HighClocks = (SDcardByte(0xFF) == 0xFF) ? (HighClocks + 8) : 0;

  //--- SPI mode: CMD0 with the chip select low ---------
  static const uint8_t Cmd0[6] = { 0x40, 0x00, 0x00, 0x00, 0x00, 0x95 };
  bool Answered = false;
  for (uint8_t Try = 0; (Try < SD_CMD0_TRIES) && (Answered == false); ++Try)
  {
    digitalWrite(RIVERDI_PIN_SD_CS, LOW);
    (void)SDcardByte(0xFF);
    for (uint8_t z = 0; z < sizeof(Cmd0); ++z) (void)SDcardByte(Cmd0[z]);
    for (uint8_t z = 0; (z < SD_ANSWER_BYTES) && (Answered == false); ++z) Answered = (SDcardByte(0xFF) == SD_IN_IDLE_STATE);
    digitalWrite(RIVERDI_PIN_SD_CS, HIGH);
    (void)SDcardByte(0xFF);                // The card releases MISO after some clocks
  }

  pinMode(RIVERDI_PIN_MOSI, INPUT);        // The pins are given back to the SPI (Due: the same nets as its SPI header)
  pinMode(RIVERDI_PIN_SCK, INPUT);
  pinMode(RIVERDI_PIN_MISO, INPUT);
  return Answered;
}


//=============================================================================
// Put the pins of the shield in a known state before talking to the chip
//=============================================================================
void Riverdi_PinsInit(bool audioAmplifierOn)
{
  (void)Riverdi_SDcardRelease();         // The SD card shares the bus. SD and display chip selects are left high
  pinMode(RIVERDI_PIN_AUDIO_SHDN, OUTPUT);
  digitalWrite(RIVERDI_PIN_AUDIO_SHDN, audioAmplifierOn ? HIGH : LOW);
  pinMode(RIVERDI_PIN_MODE, INPUT);
  pinMode(RIVERDI_PIN_INT, INPUT);
}


//=============================================================================
// Driver configuration of the RVT50AQFFWR00: 800x480, Th = 928, Tv = 525, pixel clock 30 MHz = 60 MHz / 2 (Riverdi datasheet Rev 1.4, 9.2).
// The offsets are the ones found with the example ScreenOffsets on the tested module: with the ones of the datasheet (Thb = 88, Tvb = 32) the picture is 42 pixels to the right and 10 lines
// too low. The horizontal synchronization pulse (48 in the datasheet) is shortened to end before the first pixel
//=============================================================================
FT8XX_Config Riverdi_RVT50_Config(void)
{
  FT8XX_Config Conf;
  memset(&Conf, 0, sizeof Conf);
  Conf.Family               = FT8XX_FAMILY_FT81X;
  Conf.OscSource            = FT8XX_INTERNAL_OSC;             // This module has NO crystal: the external clock source stops the chip
  Conf.FclkClockFrequency   = FT8XX_FCLK_60MHz;
  Conf.SPIbitWidth          = FT8XX_1bitSPI_STANDARD;
  Conf.DummyByteReadCount   = FT8XX_ONE_DUMMY_BYTE_ON_READ;
  Conf.SysInterruptFlags    = (setFT8XX_InterruptEvents)0;    // No interrupt in the examples (polling)
  Conf.StartupPinsDirection = 0x00;
  Conf.StartupPinsLevel     = 0x00;

  //--- Display -----------------------------------------
  Conf.DisplayConfig.Hsize          = 800;
  Conf.DisplayConfig.Hcycle         = 928;
  Conf.DisplayConfig.Hoffset        = 46;
  Conf.DisplayConfig.Hsync0         = 0;
  Conf.DisplayConfig.Hsync1         = 40;
  Conf.DisplayConfig.Vsize          = 480;
  Conf.DisplayConfig.Vcycle         = 525;
  Conf.DisplayConfig.Voffset        = 22;
  Conf.DisplayConfig.Vsync0         = 0;
  Conf.DisplayConfig.Vsync1         = 3;
  Conf.DisplayConfig.Swizzle        = 0;
  Conf.DisplayConfig.PCLKdiv        = 2;
  Conf.DisplayConfig.PCLKpolarity   = FT8XX_PCLK_FALLING_EDGE;
  Conf.DisplayConfig.ClkSpreadTime  = FT8XX_CSPREAD_ADJUSTED_TIME;
  Conf.DisplayConfig.EnableDither   = true;
  Conf.DisplayConfig.ScreenRotation = FT8XX_ROTATE_LANDSCAPE;

  //--- Touch: 4-wire resistive panel -------------------
  Conf.TouchConfig.TouchCtrl                    = FT8XX_TOUCH_DEFAULT;
  Conf.TouchConfig.Mode                         = FT8XX_RES_TOUCH_CONTINUOUS;
  Conf.TouchConfig.Resistive.ADCmode            = FT8XX_ADC_DIFFERENTIAL_MODE;
  Conf.TouchConfig.Resistive.ChargeTime         = 6000;
  Conf.TouchConfig.Resistive.SettleTime         = 3;
  Conf.TouchConfig.Resistive.ResThreshold       = 3000;  // A touch with a greater resistance (a lighter press) is ignored: with the typical 1200 the light drags of the tested module are cut in pieces
  Conf.TouchConfig.Resistive.Oversample         = 7;
  Conf.TouchConfig.Resistive.IgnoreShortCircuit = false;
  Conf.TouchConfig.Resistive.SamplerClock       = 1;

#if defined(FT8XX_RIVERDI_CAPACITIVE_TOUCH)
  //--- Capacitive module (FT811 / FT813 / FT801 chip) --
  // Multi-touch, up to 5 points. NOT TESTED: the RVT50AQFFWR00 of the tests has a resistive panel
  Conf.TouchConfig.TouchCtrl                 = FT8XX_TOUCH_DEFAULT;
  Conf.TouchConfig.Mode                      = FT8XX_CAPA_TOUCH_CONTINUOUS;
  Conf.TouchConfig.Capacitive.UseMultiTouch  = true;
  Conf.TouchConfig.Capacitive.I2Caddress     = FT8XX_TOUCH_CONFIG_I2CADDR_DEFAULT_VALUE;
  Conf.TouchConfig.Capacitive.Suppress300ms  = false;
  Conf.TouchConfig.Capacitive.EnableLowPower = false;
#endif

  //--- Backlight ---------------------------------------
  // The backlight supply comes from a jumper on CN4 (3V3 or 5V) or from the resistor R5 (when fitted instead of R2)
  Conf.BacklightPWMfreqHz    = 1000;
  Conf.BacklightPWMdutyCycle = 100;
  return Conf;
}
