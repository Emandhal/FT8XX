/*!*****************************************************************************
 * @file    FT8XX_Port_Due.cpp
 * @brief   Functions of the Arduino Due port of the FT8XX driver (see FT8XX_Port_Due.h)
 * @details Compiled only for this board: the file is empty for the other one.
 ******************************************************************************/
#if defined(ARDUINO_ARCH_SAM)

//-----------------------------------------------------------------------------
#include "FT8XX_Port_Due.h"
//-----------------------------------------------------------------------------





//=============================================================================
// Set the state of a pin (GPIO interface of the driver)
//=============================================================================
static eERRORRESULT PortPinSetState(GPIO_Interface *pIntDev, const eGPIO_State pinState)
{
  const uint32_t Pin = (uint32_t)(uintptr_t)pIntDev->InterfaceDevice;
  switch (pinState)
  {
    case GPIO_STATE_OUTPUT: pinMode(Pin, OUTPUT); break;
    case GPIO_STATE_INPUT : pinMode(Pin, INPUT); break;
    case GPIO_STATE_RESET : digitalWrite(Pin, LOW); break;
    case GPIO_STATE_SET   : digitalWrite(Pin, HIGH); break;
    case GPIO_STATE_TOGGLE: digitalWrite(Pin, (digitalRead(Pin) == LOW) ? HIGH : LOW); break;
    default: return ERR__NOT_SUPPORTED;
  }
  return ERR_NONE;
}


//=============================================================================
// Millisecond counter of the driver
//=============================================================================
static uint32_t PortGetms(void)
{
  return millis();
}


//=============================================================================
// Delay in microseconds of the driver
//=============================================================================
static void PortDelayus(uint32_t us)
{
  delayMicroseconds(us);
}


//=============================================================================
// Pins of the shield. Call it and Port_Attach() before Init_FT8XX()
//=============================================================================
void Port_Begin(bool audioAmplifierOn)
{
  Riverdi_PinsInit(audioAmplifierOn);
  pinMode(RIVERDI_PIN_PD, OUTPUT);
  digitalWrite(RIVERDI_PIN_PD, LOW); // The SPI pins are set by the SPI library (hardware) or by Interface_SoftSPIinit()
}


//=============================================================================
// Give the functions of the board to the driver
//=============================================================================
void Port_Attach(FT8XX* pDev)
{
  memset(pDev, 0, sizeof *pDev);
#if defined(FT8XX_DUE_SOFTWARE_SPI)
  pDev->SPI                 = ArduinoSoftwareSPI(RIVERDI_PIN_SCK, RIVERDI_PIN_MISO, RIVERDI_PIN_MOSI); // Software SPI on D13 (SCK), D12 (MISO), D11 (MOSI)
  pDev->InterfaceClockSpeed = 8000000u;                             // Not limited: the software SPI runs as fast as the pins access (about 540 kHz on a Due), the lower clock speeds are calibrated
#else
  pDev->SPI                 = ArduinoHardwareSPI(SPI);              // Hardware SPI of the Due: MISO, MOSI and SCK of the 6-pin header. The chip select (D10) is a normal pin
  pDev->InterfaceClockSpeed = PORT_SPI_CLOCK_HZ;
#endif
  pDev->PD.InterfaceDevice  = (void*)(uintptr_t)RIVERDI_PIN_PD;     // The driver toggles PD to reset the chip
  pDev->PD.fnGPIO_SetState  = PortPinSetState;
  pDev->SPIchipSelect       = RIVERDI_PIN_CS;
  pDev->fnGetCurrentms      = PortGetms;
  pDev->fnDelayus           = PortDelayus;
}

#endif // #if defined(ARDUINO_ARCH_SAM)
