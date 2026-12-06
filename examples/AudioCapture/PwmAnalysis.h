/*!*****************************************************************************
 * @file    PwmAnalysis.h
 * @brief   Finds the frequency and the amplitude of the audio carried by a 1-bit PWM / sigma-delta stream (the AUDIO_OUT pin of the FT81x)
 * @details Pure C++ (no Arduino call), in PwmAnalysis.cpp: it is tested on the PC (pwm_analysis_test.cpp in the folder Tools of the examples).
 *
 * The AUDIO_OUT pin of the FT81x is NOT an analog output: it is a fast 1-bit stream whose DENSITY of ones (the duty cycle) follows the audio waveform.
 * To get the audio back the sketch samples the pin very fast and counts the ones in windows of samplesPerWindow samples: that is a low-pass filter
 * and a decimation at once. The result is one number per window, the audio waveform sampled at (samples per second / samplesPerWindow).
 * The frequency is then measured with the rising zero crossings of this waveform (with hysteresis, so that the noise does not count).
 ******************************************************************************/
#ifndef PWM_ANALYSIS_H_INC
#define PWM_ANALYSIS_H_INC
//-----------------------------------------------------------------------------
#include <stdint.h>
#include <stddef.h>
//-----------------------------------------------------------------------------

#define PWM_MIN_WINDOWS       ( 16 )    //!< Count of windows needed for an analysis
#define PWM_SILENCE_LEVEL     ( 0.03f ) //!< Peak to peak under which the signal is flat: silence (AUDIO_OUT in silence measures 2.1 to 2.4 % on a GIGA)
#define PWM_HYSTERESIS_RATIO  ( 0.15f ) //!< Part of the peak to peak under and over the middle that the signal must reach to count one period
#define PWM_MIN_CROSSINGS     ( 3 )     //!< Count of rising crossings needed to give a frequency

//! Result of the analysis of a tone
struct ToneResult
{
  float    FreqHz;     //!< Frequency of the audio, 0 if there is no tone
  float    PeakToPeak; //!< Peak to peak amplitude of the audio, as a fraction of the PWM full scale (0..1)
  float    Mean;       //!< Mean duty cycle of the stream (0.5 when the audio is silent and centred)
  uint32_t Periods;    //!< Number of periods used for the frequency
};

//-----------------------------------------------------------------------------





/*! @brief Find the frequency and the amplitude of the audio of a capture
 *
 * @param[in] *pDuty Number of ones counted in each window
 * @param[in] count Number of windows
 * @param[in] windowsPerSecond Windows per second (= samples per second / samplesPerWindow)
 * @param[in] samplesPerWindow Samples in each window (full scale of pDuty[])
 * @return Returns the result of the analysis
 */
ToneResult AnalyzeTone(const uint16_t* pDuty, size_t count, float windowsPerSecond, uint32_t samplesPerWindow);

#endif /* PWM_ANALYSIS_H_INC */
