/*!*****************************************************************************
 * @file    PwmAnalysis.cpp
 * @brief   Frequency and amplitude of the audio of a 1-bit PWM stream (see PwmAnalysis.h)
 ******************************************************************************/

//-----------------------------------------------------------------------------
#include "PwmAnalysis.h"
//-----------------------------------------------------------------------------





//=============================================================================
// Value of the audio at the window 'index': 3-point moving average of the counts (removes the one-window noise)
//=============================================================================
static float PwmSmooth(const uint16_t* pDuty, size_t index)
{
  return ((float)pDuty[index - 1] + (float)pDuty[index] + (float)pDuty[index + 1]) * (1.0f / 3.0f);
}


//=============================================================================
// Analyze a tone
//=============================================================================
ToneResult AnalyzeTone(const uint16_t* pDuty, size_t count, float windowsPerSecond, uint32_t samplesPerWindow)
{
  ToneResult Result = { 0.0f, 0.0f, 0.0f, 0 };
  if (count < PWM_MIN_WINDOWS) return Result;

  //--- Mean and peak to peak ---------------------------
  float Mean = 0.0f;
  float Min  = 1e30f;
  float Max  = -1e30f;
  for (size_t z = 0; z < count; ++z) Mean += (float)pDuty[z];
  Mean /= (float)count;
  for (size_t z = 1; z + 1 < count; ++z)
  {
    const float Value = PwmSmooth(pDuty, z);
    if (Value < Min) Min = Value;
    if (Value > Max) Max = Value;
  }
  Result.Mean       = Mean / (float)samplesPerWindow;
  Result.PeakToPeak = (Max - Min) / (float)samplesPerWindow;
  if (Result.PeakToPeak < PWM_SILENCE_LEVEL) return Result;

  //--- Rising crossings of the middle ------------------
  const float Middle     = (Max + Min) * 0.5f;
  const float Hysteresis = (Max - Min) * PWM_HYSTERESIS_RATIO;
  bool Armed = false;
  uint32_t Crossings = 0;
  float FirstTime = 0.0f;
  float LastTime  = 0.0f;
  for (size_t z = 1; z + 1 < count; ++z)
  {
    const float Value = PwmSmooth(pDuty, z);
    if (Value < Middle - Hysteresis) Armed = true;
    else if (Armed && (Value > Middle + Hysteresis))
    {
      Armed = false;
      size_t Index = z;                                                      // Go back to the window where the signal crossed the middle: interpolate between Index-1 and Index
      while ((Index > 2) && (PwmSmooth(pDuty, Index - 1) > Middle)) --Index;
      const float Before = PwmSmooth(pDuty, Index - 1);
      const float After  = PwmSmooth(pDuty, Index);
      const float Time = (float)(Index - 1) + ((After != Before) ? (Middle - Before) / (After - Before) : 0.0f);
      if (Crossings == 0) FirstTime = Time;
      LastTime = Time;
      ++Crossings;
    }
  }
  if (Crossings < PWM_MIN_CROSSINGS) return Result;                          // Not enough periods in the capture
  Result.Periods = Crossings - 1;
  Result.FreqHz  = (float)(Crossings - 1) / (LastTime - FirstTime) * windowsPerSecond;
  return Result;
}
