// Host test of PwmAnalysis.h / PwmAnalysis.cpp of the example AudioCapture with synthetic 1-bit PWM streams (no board needed). Give the folder of the example to the compiler:
//   sources of the driver, from Examples/Tools:  g++ -O2 -Wall -Wextra -I ../AudioCapture -o pwm_analysis_test pwm_analysis_test.cpp ../AudioCapture/PwmAnalysis.cpp
//   Arduino library, from extras/Tools:          g++ -O2 -Wall -Wextra -I ../../examples/AudioCapture -o pwm_analysis_test pwm_analysis_test.cpp ../../examples/AudioCapture/PwmAnalysis.cpp
#include <cstdio>
#include <cmath>
#include <vector>
#include <cstdlib>
#include "PwmAnalysis.h"

enum Shape { SINE, SQUARE, TRIANGLE, SAW };
static double Wave(Shape s, double ph)           // -1..1, ph in periods
{
  ph -= std::floor(ph);
  switch (s) { case SINE: return std::sin(6.283185307 * ph); case SQUARE: return ph < 0.5 ? 1.0 : -1.0;
               case TRIANGLE: return ph < 0.5 ? 4 * ph - 1 : 3 - 4 * ph; default: return 2 * ph - 1; }
}

// Samples a PWM stream (carrier carrierHz, duty = 0.5 + amp * wave) at sampleRate, counts the ones by windows of spw samples
static std::vector<uint16_t> Capture(Shape s, double freq, double amp, double carrierHz, double sampleRate, uint32_t spw, size_t windows, double noise)
{
  std::vector<uint16_t> d(windows);
  double t = 0.0, dt = 1.0 / sampleRate;
  for (size_t w = 0; w < windows; ++w)
  {
    uint32_t c = 0;
    for (uint32_t i = 0; i < spw; ++i, t += dt)
    {
      const double duty = 0.5 + amp * Wave(s, t * freq);
      const double cph = t * carrierHz - std::floor(t * carrierHz);
      c += (cph < duty) ? 1 : 0;
    }
    int v = (int)c + (noise > 0 ? (int)((std::rand() / (double)RAND_MAX - 0.5) * noise) : 0);
    d[w] = (uint16_t)(v < 0 ? 0 : v);
  }
  return d;
}

int main()
{
  const double sampleRate = 40e6, carrier = 117187.5; const uint32_t spw = 1024; const size_t windows = 2048;
  const double wps = sampleRate / spw;
  int bad = 0, n = 0;
  const double freqs[] = { 261.63, 440.0, 1046.5, 2093.0, 500.0, 1000.0 };
  const char* names[] = { "sine", "square", "triangle", "sawtooth" };
  for (int s = 0; s < 4; ++s)
    for (double f : freqs)
    {
      const std::vector<uint16_t> d = Capture((Shape)s, f, 0.3, carrier, sampleRate, spw, windows, 8.0);
      const ToneResult r = AnalyzeTone(d.data(), d.size(), (float)wps, spw);
      const double err = std::fabs(r.FreqHz - f) / f * 100.0, ppExpected = (s == 1 ? 0.6 : 0.6);
      const bool ok = err < 1.0 && std::fabs(r.PeakToPeak - ppExpected) < 0.12 && std::fabs(r.Mean - 0.5) < 0.05;
      ++n; if (!ok) ++bad;
      std::printf("%-8s %7.1f Hz -> %8.2f Hz (%.2f %%), p-p %.2f, mean %.2f, %u periods %s\n", names[s], f, r.FreqHz, err, r.PeakToPeak, r.Mean, (unsigned)r.Periods, ok ? "ok" : "FAIL");
    }
  // Silence: constant 50 % duty, and a stream with a very small tone (below 3 %) must read as "no tone"
  { const std::vector<uint16_t> d = Capture(SINE, 440, 0.0, carrier, sampleRate, spw, windows, 8.0);
    const ToneResult r = AnalyzeTone(d.data(), d.size(), (float)wps, spw); ++n; const bool ok = r.FreqHz == 0.0f && std::fabs(r.Mean - 0.5) < 0.02;
    if (!ok) { ++bad; }
    std::printf("silence: freq %.1f, mean %.3f %s\n", r.FreqHz, r.Mean, ok ? "ok" : "FAIL"); }
  { const std::vector<uint16_t> d = Capture(SINE, 440, 0.012, carrier, sampleRate, spw, windows, 0.0);
    const ToneResult r = AnalyzeTone(d.data(), d.size(), (float)wps, spw); ++n; const bool ok = r.FreqHz == 0.0f && r.PeakToPeak > 0.02f;
    if (!ok) { ++bad; }
    std::printf("tone of 2.4 %% peak to peak: p-p %.3f, freq %.1f %s\n", r.PeakToPeak, r.FreqHz, ok ? "ok" : "FAIL"); }
  // Amplitude proportional to the volume
  for (double a : { 0.4, 0.2, 0.1 })
  { const std::vector<uint16_t> d = Capture(SINE, 440, a, carrier, sampleRate, spw, windows, 8.0);
    const ToneResult r = AnalyzeTone(d.data(), d.size(), (float)wps, spw); ++n; const bool ok = std::fabs(r.PeakToPeak - 2 * a) < 0.05 && std::fabs(r.FreqHz - 440) < 4.4;
    if (!ok) { ++bad; }
    std::printf("amplitude %.2f: p-p %.3f, %.1f Hz %s\n", a, r.PeakToPeak, r.FreqHz, ok ? "ok" : "FAIL"); }
  // Slower sampling (20 MS/s) and a short capture (3 periods of 261 Hz are 11 ms)
  { const std::vector<uint16_t> d = Capture(SINE, 261.63, 0.3, carrier, 20e6, spw, 1024, 8.0);
    const ToneResult r = AnalyzeTone(d.data(), d.size(), (float)(20e6 / spw), spw); ++n; const bool ok = std::fabs(r.FreqHz - 261.63) < 3.0;
    if (!ok) { ++bad; }
    std::printf("20 MS/s, 1024 windows: %.1f Hz (%u periods) %s\n", r.FreqHz, (unsigned)r.Periods, ok ? "ok" : "FAIL"); }
  std::printf("%d / %d ok\n", n - bad, n);
  return bad ? 1 : 0;
}
