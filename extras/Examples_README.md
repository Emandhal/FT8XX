# FT8XX driver: Arduino examples

Examples for the FT8XX (EVE) driver on **Arduino Due** and **Arduino GIGA R1** with the **Riverdi Arduino TFT shield** and the
**RVT50AQFFWR00** display (FT812, 800x480, resistive touch). The same sketches build for both boards: the board is selected by `FT8XX_Port.h`. Each example folder has all its files but the driver (see [Files of an example](#files-of-an-example)).

| Example | Boards | What it shows |
|---|---|---|
| `HelloScreen` | Due, GIGA | Start the chip. Draw with the driver functions, then with the command macros sent as one array. Read the screen back with `CMD_SNAPSHOT2` and check pixels. Animation with a printf text. |
| `ScreenOffsets` | Due, GIGA | **First example to run with a new screen**: three-dot touch calibration, then the horizontal and vertical offsets of the display (five colored frames on the edges, four touch arrows that move the picture, or `h` / `H` / `v` / `V` on the serial port). It prints the settings to copy in the files of the examples: the offsets and the touch matrix moved with them. See [First start with a new screen](#first-start-with-a-new-screen-run-screenoffsets-first). |
| `SpiClass` | Due, GIGA | The `ArduinoSPI` class (`Interfaces/SPI_Interface_Arduino.h`): used directly in the sketch (wake the chip with a host command, read `REG_ID` and `REG_CHIP_ID`), then given to the driver with `Dev.SPI = SpiPort.Interface();`. |
| `Sound` | Due, GIGA | The synthesizer (notes, instruments, waveforms, effects) and the sample player (RAM_G). A speaker on CN1 of the shield lets you listen. |
| `AudioSweep` | Due, GIGA | Every sound of the chip (all the effects, all the notes, the volume registers, the sample player, all 256 values of the effect byte) on a fixed timetable, to measure it with a logic analyzer: `Tools/run_sweep.ps1` and `Tools/analyze_audio_sweep.py` do the whole measurement. Results in [`AudioMeasurements.md`](AudioMeasurements.md). |
| `SpiProbe` | Due, GIGA | Sends known bytes in the 4 SPI modes (MSB and LSB first, 3 clock settings) and reads `REG_ID` and `REG_CHIP_ID`, to check the SPI of the `ArduinoSPI` class on the wires with a logic analyzer. Result in [`SpiProbeMeasurements.md`](SpiProbeMeasurements.md) (Due: all the frames are correct, the clock of the software SPI is the requested one within a few percent). |
| `LcdInterrupts` | Due, GIGA | The interrupts of the FT81x (INT pin D9) as real microcontroller interrupts (`attachInterrupt`, falling edge): CMD_INTERRUPT now and delayed, display list swaps, touch conversions, end of a sound, end of a sample buffer, the mask and the global enable. One optional test needs a finger (TAG event). |
| `SpiInterrupts` | Due | The software SPI (Due) and the interrupts: a timer interrupt counts while the SPI reads `REG_ID`; checks that the interrupts are not lost by default, that `SPI_BLOCK_INTERRUPTS_ON_TRANSFER` blocks them for the whole transfer (also in two packets) and that interrupts disabled by the caller stay disabled. |
| `AudioTone` | Due, GIGA | Steady tones (silence, sines at 2 volumes and 2 pitches, square, sample player), 4 s each, repeated forever: to measure `AUDIO_OUT` (pin 10 of CN2) with a logic analyzer or an oscilloscope. |
| `AudioCapture` | GIGA | Measures the audio on the `AUDIO_OUT` pin (frequency of the notes, amplitude against the volume, sample rate of the player) with a single wire to D2. |
| `AppGauges` | Due, GIGA | AN_263 *FT_App_Gauges*: two gauges drawn with lines (scale green / yellow / red, needle, number): one random value, one touch pressure. |
| `AppClocks` | Due, GIGA | AN_261 / AN_262 *FT_App_Clocks*, *FT_App_FtClocks*: the analog clock of the co-processor (`CMD_CLOCK`) in four styles, time of the sketch, digits. |
| `AppGradient` | Due, GIGA | AN_264 *FT_App_Gradient*: `CMD_GRADIENT` clipped by the scissor: axis that follows the finger, bands, rotating gradient. |
| `AppDials` | Due, GIGA | AN_311 / AN_424 *App Dials*, *RotaryDial*: rotary dial, slider, toggle and buttons with the trackers and tags of the touch engine (touch calibration at the start). |
| `AppSketch` | Due, GIGA | AN_270 *FT_App_Sketch*: drawing with a finger (`CMD_SKETCH` into an L8 bitmap of the RAM_G), 5 inks, clear button (touch calibration at the start). |
| `AppSignals` | Due, GIGA | AN_268 *FT_App_Signals*: oscilloscope-like trace (sine, sawtooth, triangle, ECG) with a sound at each peak and a menu that slides out (rate, signal). |
| `AppMeter` | Due, GIGA | AN_286 *App_Meter*: knob moved with a rotary tracker, absolute dial or relative dial (`-DAPP_METER_RELATIVE`), glowing output of ten points (touch calibration at the start). |
| `AppKeyboard` | Due, GIGA | AN_420 *FT_App_Keyboard*: multiline editor and on-screen keyboard (`CMD_KEYS`, caps, numbers, backspace, clear), click sound (touch calibration at the start). |
| `AppGraph` | Due, GIGA | AN_335 *FT801_Graph_Application* adapted to a single touch point: power graph over a day, drag to move the window, zoom buttons (the original zooms with two fingers). |
| `AppMetaballs` | Due, GIGA | AN_382 *FT_App_Metaballs*: 80 balls and 3 fireballs with additive blending, the origin follows the finger. |
| `AppLift` | Due, GIGA | AN_288 *FT800_App_Lift*: lift display (seven-segment floor, arrow that turns over, stars, clock, running text, tones); a tap on a column calls the lift to a floor. |
| `AppMusic` | Due, GIGA | AN_266 *FT_App_Music*: synthesizer with ten instruments and a two-octave keyboard (tags = MIDI notes), volume slider. |
| `AppPlayer` | Due, GIGA | AN_267 *FT_App_Player*: sample player (a 6 s tune synthesized by the sketch) with a real 16-band spectrum bar graph (Goertzel filters), play / pause / stop, volume. |
| `AppJackpot` | Due, GIGA | AN_306 *Jackpot*: slot machine with three reels of drawn symbols, credits and pay table (`-DAPP_JACKPOT_AUTOSPIN` spins by itself: a test without touch). |
| `AppMainmenu` | Due, GIGA | AN_265 *FT_App_Mainmenu*: twelve tiles that scroll with the finger in three styles (scroll, Android pages, Windows 8 tiles), detail screen. |
| `AppRestaurant` | Due, GIGA | AN_307 *Restaurant*: carousel of dishes (drag to turn it, tap the front dish to order), order list and total. |
| `AppWashing` | Due, GIGA | AN_309 *Washing Machine*: programs, temperature, spin speed, animated drum with phases and time left. |
| `AppRefrigerator` | Due, GIGA | AN_310 *Refrigerator*: two thermometers drawn with the stencil and the scissor, set points, door alarm, Eco toggle, screensaver after 20 s. |
| `AppImageviewer` | Due, GIGA | AN_423 *FT_App_Imageviewer*: six pictures computed by the sketch and written in the RAM_G, reflection (flipped bitmap, eight alpha bands), slide (`-DAPP_IMAGE_AUTO`, `-DAPP_IMAGE_FIRST=n` for tests). |
| `AppLogos` | Due, GIGA | AN_285 *FT800_App_Logos*: the chip logo animation (`CMD_LOGO`) and four start-up animations drawn with primitives (bars and text, turning squares, bouncing balls, bar graph). |
| `AppPolygon` | Due, GIGA | AN_334 *FT801 Polygon*: the polygon is filled with the stencil (even-odd, one edge strip per edge) and shows the bright picture. With a resistive panel each tap adds a corner (5 at most). `-DAPP_POLYGON_MULTITOUCH -DFT8XX_RIVERDI_CAPACITIVE_TOUCH` is the original behaviour for a capacitive module (FT801 / FT811 / FT813): the corners are the points touched at the same time (compiled only, never run on a capacitive panel). `-DAPP_POLYGON_DEMO` starts with five corners. |
| `DisplayListLimit` | Due, GIGA | What happens when a frame has more display list commands than the chip can hold (2048 commands): errors returned, `FT8XX_GetDisplayListUsage()`, recovery; build it with `-Defines FT8XX_CHECK_DL_OVERFLOW` to see the driver refuse the command that does not fit (`ERR__OVERFLOW`) and the frame finished normally. |
| `AppBigScene` | Due, GIGA | Subroutines of a display list: 60 glowing balls (300 points) with 4 commands each, the subroutines written at the end of the two display list memories and called with `CALL` + `VERTEX_TRANSLATE`. A subroutine saves memory and transfers, not the time of a line: 450 balls give artifacts (`-DAPP_BIGSCENE_NAIVE`: direct drawing, overflows from 117 balls; `-DAPP_BIGSCENE_BALLS=n`). |
| `AppTouchTest` | Due, GIGA | Touch diagnostic: calibration, a cross on the finger sized by the pressure, 8 tagged tiles, a slider and a dial followed by trackers, and a serial log (`T x y pressure tag track ... raw registers`). The calibration prints the line `{ A, B, C, D, E, F }` of the screen: put it in the table `APP_TOUCH_MATRICES` of `FT8XX_TouchMatrix.h` (one line per screen, index `-DAPP_SCREEN_INDEX=n`, 0 by default) of the examples used with this screen, which then do not ask the three dots: the driver writes the matrix of the screen during `Init_FT8XX()` (`FT8XX_TouchConfig.Transform`). The matrix belongs to the display, Due or GIGA. |

### The "App" examples: applications of the Bridgetek application notes

The notes (`Docs/AN_2xx ... AN_4xx`) describe each application and show pieces of code; the full sources and the fonts, images and sounds of the originals are not in the notes. The examples
are rewritten for the driver and for the 800x480 display, with the ROM fonts of the chip and no external asset. `FT8XX_App.h` / `.cpp`, in the folder of each of them, give: start of the chip, frames, short names for the widget functions of the driver (`Gauge`, `Clock`, `Dial`, `Gradient`, `Slider`, `Progress`, `Number`, `Toggle`, `Button`, `Keys`: `FT8XX_DrawGauge()`... checked for errors; the driver compiles them only with `FT8XX_USE_WIDGETS`, defined in `FT8XX_Conf.h`), `Line` / `Rect` / `Disc`, touch reading, `PlayChipLogo()` and the screen copy (`FT8XX_Snapshot()` and `FT8XX_ReadMemory()`): send `s` on the serial port, save the text that comes back and convert it with `Arduino/snap2png.py <text> <png>`. `-Defines APP_NO_CALIBRATION` skips the three-dot touch calibration of the apps that have one. `Screenshots/` has a screen copy of each app.
Checked on the Due by screen copy (display lists, widgets and layout). With a finger on the GIGA (resistive panel, 28 to 30/11/2026), the controls of every example that uses the touch have been tried, and the sounds of the examples that play some have been heard with a speaker on CN1. The defects found this way are fixed: `AppBigScene` (artifacts and flicker that the screen copies do not show), `AppPlayer` (the pause started the song again), `AppRestaurant` (no click, and the carousel went back to its first dish), and before them the late tags and drags of some menus. `FT8XX_App.cpp` keeps a touch lost for less than `APP_TOUCH_HOLD_MS` (50 ms): a resistive panel loses a moving or light touch for a few frames. A screen copy is computed outside of the scan of the screen: it does not show what the panel displays when a line takes too long (see `AppBigScene`). The display list of the chip holds 2048 commands: `AppMetaballs` groups its points under one `BEGIN` for that reason.
The notes about techniques without an application (AN_240, 252, 254, 259, 275, 276, 277, 280, 281, 291, 296, 299, 303, 308, 312, 314, 318, 327, 333, 336, 338, 339, 340, 348, 349, 356, 390, 391) and the capacitive-touch parts of AN_262 / AN_335 (two-finger zoom) are not applications for this panel. `CMD_LOGO` (2.5 s) needs two things: no bus access during the animation, then the pointers cached by the driver set to 0 (the chip writes 0 in `REG_CMD_READ` and `REG_CMD_WRITE`, the driver waits for them to be equal to its cached write pointer): see `PlayChipLogo()` in `FT8XX_App.cpp`.

## Files of an example

| File | Content | In the folder of |
|---|---|---|
| `<Example>.ino` | the sketch | every example |
| `FT8XX_Port.h` | selects the port of the board | every example |
| `FT8XX_Port_Due.h` / `.cpp`, `FT8XX_Port_Giga.h` / `.cpp` | SPI, PD pin and time functions of the board | every example |
| `FT8XX_Riverdi_RVT50.h` / `.cpp` | pins of the shield and configuration of the display | every example |
| `FT8XX_App.h` / `.cpp` | helpers of the applications | `App*`, `DisplayListLimit`, `ScreenOffsets` |
| `FT8XX_TouchMatrix.h` | touch matrix of the screens | `App*`, `DisplayListLimit`, `ScreenOffsets` |
| `PwmAnalysis.h` / `.cpp` | frequency and amplitude of the audio | `AudioCapture` |

Each folder has its own copy of these files: a change made in one example (the settings of a screen for instance) is only seen by this example. The driver, the interfaces and
`FT8XX_Conf.h` are not in the folders: they come from the Arduino library `FT8XX` (`src/` of the GitHub package) or, in the sources of the driver, from `examples.ps1`.

## Build and upload

With the arduino-cli of the Arduino IDE (the script finds it in `C:\Program Files\Arduino IDE`):

```powershell
.\examples.ps1 build HelloScreen due             # or giga, duenative
.\examples.ps1 flash Sound giga COM5              # compile + upload
.\examples.ps1 log COM5 30                        # read the serial port (115200 bauds) for 30 s
```

In the sources of the driver, `examples.ps1` copies into `_build\<Example>`: the folder of the example, the driver (`FT8XX.c/.h`, `FT81X.c/.h`, `FT80X.c/.h`, `FT8XX_Conf.h`) and the
interfaces (`ErrorsDef.h`, `GPIO_Interface.h`, `SPI_Interface.h` and the Arduino SPI: `SPI_Interface_Arduino.h` (C++ classes) and `SPI_Interface_Arduino.cpp`).
The sources of the driver are never modified by the script. With the Arduino IDE, copy the GitHub package into the `libraries` folder of the sketchbook and open the example.

## The port: what the driver needs from the board

The driver is generic C. It needs four things, all given in `Port_Attach()` (`FT8XX_Port_Due.cpp`, `FT8XX_Port_Giga.cpp`):

| Need | Field of `FT8XX` | Due | GIGA |
|---|---|---|---|
| SPI mode 0, 1 bit, chip select driven by the transfer | `SPI.fnSPI_Init`, `SPI.fnSPI_Transfer`, `SPIchipSelect` | hardware `SPI` of the Due (6-pin SPI header, wired by the shield to the same lines as D11-D13), 8 MHz, `ArduinoHardwareSPI(SPI)`; or software SPI on D11-D13 with `-DFT8XX_DUE_SOFTWARE_SPI`: `ArduinoSoftwareSPI(13, 12, 11)` (both from `Interfaces/SPI_Interface_Arduino.h`) | hardware `SPI1` (D11-D13), 8 MHz, `ArduinoHardwareSPI(SPI1)` from `Interfaces/SPI_Interface_Arduino.h` |
| The PD (power-down) pin of the chip | `PD.fnGPIO_SetState`, `PD.InterfaceDevice` | D8 | D8 |
| A millisecond counter | `fnGetCurrentms` | `millis()` | `millis()` |
| A microsecond delay | `fnDelayus` | `delayMicroseconds()` | `delayMicroseconds()` |

`FT8XX_Riverdi_RVT50.h` has the pins of the shield and `FT8XX_Riverdi_RVT50.cpp` the configuration of the display (`Riverdi_RVT50_Config()`): timings, internal oscillator
(**this module has no crystal**, the external clock source stops the chip), 60 MHz system clock.

To use another display, copy `Riverdi_RVT50_Config()` and change the `DisplayConfig` timings from the datasheet of the display.
To use another board, write `FT8XX_Port_<board>.h` / `.cpp` with the same functions (`Port_Begin()`, `Port_Attach()`) and `PORT_NAME`, and add the header to `FT8XX_Port.h`.

## First start with a new screen: run `ScreenOffsets` first

Do this before any other example: the position of the picture and the touch matrix depend on the panel.

1. Build and upload `ScreenOffsets`, open a terminal at 115200 bauds.
2. Tap the three dots of the touch calibration (30 s each).
3. Move the picture with the four arrows until the white frame is seen on the four sides (or send `h` `H` `v` `V`).
4. Modify these two files, in the folder of every example used with this screen, with the **last** settings printed on the serial port:

| File | What to modify |
|---|---|
| `FT8XX_Riverdi_RVT50.cpp` | `Conf.DisplayConfig.Hoffset`, `Conf.DisplayConfig.Hsync1`, `Conf.DisplayConfig.Voffset` and `Conf.DisplayConfig.Vsync1` in `Riverdi_RVT50_Config()` |
| `FT8XX_TouchMatrix.h` | the line of the screen in `APP_TOUCH_MATRICES` (index `APP_SCREEN_INDEX`, 0 by default) |

5. Build the examples again.

The repository has the offsets of the tested module (H 46, V 22; the datasheet of the display gives 88 and 32).

## Hardware notes

- **Backlight**: the supply of the backlight (BLVDD) comes either from the jumper CN4 of the shield (top pair = 3V3, bottom pair = 5V), or from the resistor R5 when it is fitted (and R2 is not). On the tested shield R5 is fitted, so CN4 needs no jumper and the display is lit. If your shield has neither, the display works but stays dark.
- **Picture shifted** (one side cut, a dark band on the other side; the screen copies do not show it): the offsets of `FT8XX_Riverdi_RVT50.cpp` do not fit the panel, see [First start with a new screen](#first-start-with-a-new-screen-run-screenoffsets-first).
- **Audio amplifier**: pin D4 high = amplifier on, low = muted (a pull-down keeps it muted). The examples that play sound switch it on. Speaker: 8 ohms, 1 W, on CN1.
- **SD card** (micro-SD slot of the shield): it shares SCK, MOSI and MISO with the FT81x. A card which is not in SPI mode ignores its chip select (D5): it can take the bytes sent to the display as commands and hold MISO low, the display then seems dead (every register reads 0, `Init_FT8XX()` ends in a device timeout). `Riverdi_PinsInit()` puts the card in SPI mode at the start of every example (`Riverdi_SDcardRelease()`: clocks until MISO is free, then CMD0; nothing is read from nor written in the card) and leaves D5 high. A sketch of your own must do the same before it starts the display.
- **Due R3**: the hardware SPI (`SPI`) is on the 6-pin SPI header, not on D11-D13, and the Riverdi shield wires the FT81x SPI lines to **both** (measured: the FT812 answers on the hardware SPI, 2000 reads of `REG_ID` at 8, 16 and 24 MHz without an error, 3 times the reads per second of the software SPI at 8 MHz). The examples use it by default; `-DFT8XX_DUE_SOFTWARE_SPI` selects the software SPI on D11-D13. Never use both at the same time (two pins of the microcontroller on one line).
- **GIGA R1**: SPI1 is on D11-D13 (`SPI` is on the 6-pin header). The shield has 5 V level shifters (NVT2008): the GIGA is 3.3 V only.

## AudioCapture: wiring and principle

```
Riverdi shield CN2 (2x10 header)           GIGA R1
  pin 10  AUDIO_OUT  ------------------->  D2
  (pins 2, 19, 20 are GND: the grounds are already common through the shield)
```

Do not connect pins 17 and 18 (BLVDD). `AUDIO_OUT` is 3.3 V logic.

`AUDIO_OUT` is not an analog output but a fast 1-bit stream whose density of ones follows the audio waveform. The sketch reads the pin directly in the port
register (about 40 million samples per second), counts the ones in windows of 1024 samples (a low-pass filter plus a decimation) and `PwmAnalysis.cpp` finds the
frequency (rising zero crossings with hysteresis) and the amplitude of the result. `PwmAnalysis.cpp` has no Arduino dependency and is tested on the PC (in the Arduino library, the
folder of the example is `../../examples/AudioCapture`):

```powershell
cd Tools
g++ -O2 -Wall -Wextra -I ../AudioCapture -o pwm_analysis_test pwm_analysis_test.cpp ../AudioCapture/PwmAnalysis.cpp
.\pwm_analysis_test.exe
```

The carrier frequency of the FT81x `AUDIO_OUT` is not documented by FTDI/Bridgetek: the sketch prints the value it measures.

### Measured with a logic analyzer

`AudioSweep` plays every sound of the chip on a fixed timetable and `Tools/run_sweep.ps1` records `AUDIO_OUT` with a Saleae Logic (driven by the MCP server of Logic 2);
`Tools/analyze_audio_sweep.py` measures the result. The full report, with the tables of every effect, every note, the volume registers and the sample player,
is in [`AudioMeasurements.md`](AudioMeasurements.md). In short: `AUDIO_OUT` is a **PWM with a fixed carrier of 114.9 kHz** (duty 0.5 at rest), the frequencies
follow the internal oscillator of the FT812, which was about **2 % slow** during the capture (A4 = 432.6 Hz, sample player 0.9886 of the requested rate; `Init_FT8XX()` keeps the closest step of `REG_TRIM`, about 1.6 % high on this module), the volume registers are linear, and the effect byte has
undocumented sounds (the DTMF star is `0x2A`, the ASCII code of `*`; `0x2C` is silent).

## Tested

| | Due | GIGA R1 |
|---|---|---|
| `SpiClass` build / run | yes / yes (REG_ID = 0x7C, chip identified as FT812) | yes / yes (no wrong answer up to 24 MHz asked) |
| `HelloScreen` build / run | yes / yes (all pixel checks pass, hardware SPI of the 6-pin header and software SPI) | yes / yes (all pixel checks pass) |
| `Sound` build / run | yes / yes (sequence and registers checked, **not heard**) | yes / yes (ran to the end, **not heard**) |
| `AudioTone` build / run | yes / yes (measured with a logic analyzer, see above) | yes / sequence printed (not measured) |
| `SpiProbe` build / run | yes / yes (37 frames checked on the wires with a logic analyzer: all correct) | yes / list of the frames only |
| `LcdInterrupts` build / run | yes / yes (T1 to T8 passed; T9 touch not done yet) | yes / yes (T1 to T9 passed, touch included) |
| `ScreenOffsets` build / run | yes / not run | yes / yes (picture adjusted with the arrows; the calibration at the start not tried with a finger) |
| `SpiInterrupts` build / run | yes / yes (6 tests passed) | prints that it is for the Due |
| `AudioSweep` build / run | yes / yes (all the sections measured, see `AudioMeasurements.md`) | yes / list of the sections only |
| `AudioCapture` build / run | n/a | yes / yes (16 checks passed); analysis tested on the PC with synthetic streams (30 checks) |

The examples build with the default driver options and with `-Defines CHECK_NULL_PARAM,USE_ERROR_CONTEXT`. `USE_DYNAMIC_INTERFACE` needs pointers in `Port_Attach()` (see `Arduino/FT8XX_HwTest/HwCommon.cpp`).
