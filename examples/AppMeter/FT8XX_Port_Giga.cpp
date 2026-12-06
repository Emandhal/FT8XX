/*!*****************************************************************************
 * @file    FT8XX_Port_Giga.cpp
 * @brief   Functions of the Arduino GIGA R1 port of the FT8XX driver (see FT8XX_Port_Giga.h)
 * @details Compiled only for this board: the file is empty for the other one.
 ******************************************************************************/
#if !defined(ARDUINO_ARCH_SAM) && (defined(ARDUINO_ARCH_MBED) || defined(ARDUINO_GIGA))

//-----------------------------------------------------------------------------
#include "FT8XX_Port_Giga.h"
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
  digitalWrite(RIVERDI_PIN_PD, LOW); // SPI1.begin() is called by Interface_SPIinit()
}


//=============================================================================
// Give the functions of the board to the driver
//=============================================================================
void Port_Attach(FT8XX* pDev)
{
  memset(pDev, 0, sizeof *pDev);
  pDev->SPI                 = ArduinoHardwareSPI(SPI1);                  // Hardware SPI1 = D11 MOSI, D12 MISO, D13 SCK on the GIGA
  pDev->PD.InterfaceDevice  = (void*)(uintptr_t)RIVERDI_PIN_PD;          // The driver toggles PD to reset the chip
  pDev->PD.fnGPIO_SetState  = PortPinSetState;
  pDev->SPIchipSelect       = RIVERDI_PIN_CS;
  pDev->InterfaceClockSpeed = PORT_SPI_CLOCK_HZ;
  pDev->fnGetCurrentms      = PortGetms;
  pDev->fnDelayus           = PortDelayus;
}

#endif // #if !defined(ARDUINO_ARCH_SAM) && (defined(ARDUINO_ARCH_MBED) || defined(ARDUINO_GIGA))
