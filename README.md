# FT8XX
FT8XX is a fully hardware independent **Driver** primarily aimed at embedded world, for the Embedded Video Engine (EVE) chips FT800, FT801, FT810, FT811, FT812 and FT813

![Gauges](docs/images/AppGauges.png) ![Washing machine](docs/images/AppWashing.png) ![Big scene](docs/images/AppBigScene.png)

# Presentation
An EVE chip draws the display, reads the touch screen and plays the audio by itself: the host only sends it commands. This driver takes care of the start of the chip, of the formatting of the commands and of the access to the registers and to the memories. That means it does not directly take care of the physical communication, there are hooks for that (SPI, I2C for the FT800/FT801, the PD pin and the time functions), which keeps the driver independent of the microcontroller and of the board.
Each driver's functions need a device structure that indicate with which device it must threat and communicate. Each device can have its own configuration and its own interface.

The driver is also an Arduino library (`src/`, `examples/`) with ports for the **Arduino Due** and the **Arduino GIGA R1** on the **Riverdi Arduino TFT shield** and its RVT50AQFFWR00 display (FT812, 800x480, resistive touch).

## Feature

This driver has been designed to:
* Start and configure the chip: clock source (internal oscillator with trimming or external), PLL, display timings, backlight, pin drive strength, touch, detection of the connected chip
* Send display lists and co-processor commands through the command FIFO of 4096 bytes, with flow control and a recovery of the co-processor after an error (with a callback)
* Draw: points, lines, rectangles, circles, line strips, text with a `printf` format, bitmaps and images
* Draw the **widgets** of the co-processor (button, toggle, keys, gauge, clock, dial, slider, progress, scrollbar, number, gradient, spinner) and apply the matrix commands, as functions (compiled only on request)
* Manage the touch: resistive (with the calibration, and the **touch matrix kept per screen**: `TouchConfig.Transform` is written by `Init_FT8XX()`, so each device has its own calibration), capacitive (single and multi-touch; Goodix, FocalTech FT6xx6 and host touch mode with the code of the AN336), trackers and tags
* Manage the audio: synthesizer (notes, instruments, effects) and sample player
* Play AVI videos (motion JPEG), whole or picture by picture (FT81x, see [Video](#video-ft810-to-ft813)), and decompress zlib data into the RAM_G
* Access the memories with the host (`FT8XX_ReadMemory()`, `FT8XX_WriteMemory()`, `FT8XX_WriteDisplayList()`) and with the co-processor (see [Memory commands of the co-processor](#memory-commands-of-the-co-processor)), copy the screen into the RAM_G, manage the interrupts and the GPIOs of the chip
* Move the large blocks without blocking, with a DMA: memory writes and reads, command buffer and media FIFO (see [Transfers with DMA](#transfers-with-dma))
* Give a function to the other commands of the co-processor: custom fonts, screensaver, sketch, logo, calibration... (see [Other commands](#other-commands-of-the-co-processor)), and display presets for some screens
* Protect against the overflow of the display list and give its usage
* Manage devices completely independently, SPI or I2C (FT800/FT801), and compile without warning with gcc, clang, ARM Cortex-M0 to M7, AArch64, RISC-V, MIPS and s390x (big endian)

## Status

| What | How |
|---|---|
| FT812 on an Arduino Due and an Arduino GIGA R1, Riverdi Arduino TFT shield, RVT50AQFFWR00 | hardware tests: 846 checks with the screen read back by `CMD_SNAPSHOT2`, interrupts, audio measured with a logic analyzer; every example compiles for both boards and the screen of the `App*` examples was checked on the Due |
| Transfers with DMA, FT812 on the Arduino GIGA R1 (`SPI1`) | 68 checks with the DMA of `SPI_Interface_Arduino.cpp`: writes and reads up to 131 072 bytes checked by the CRC of the chip and read back, buffers not aligned, full duplex transfers, commands inside and outside an update, 1000 frames, screen read back, SPI clocks of 8 and 20 MHz requested. The call returns after about 50 µs; 131 072 bytes take 158 ms instead of 250 ms with `FT8XX_WriteMemory()` at 8 MHz |
| `FT8XX_MemWrite()`, `FT8XX_RegRead()` and `FT8XX_GetPtr()`, FT812 on the Arduino GIGA R1 | 80 checks, SPI clocks of 8 and 20 MHz requested: writes of 1 to 100 000 bytes at any address, inside and outside an update, a register, the registers read by the co-processor compared with the ones read by the host, 1500 reads in a row, the end address after `CMD_INFLATE`, results asked just after a transfer of commands with DMA |
| `FT8XX_Inflate()` and the video functions, FT812 on the Arduino GIGA R1 | zlib blocks at once, by parts, in an update, wrong and cut short; videos through the command buffer and a media FIFO of 40000 bytes, with and without index, stopped, wrong; picture by picture: the pictures decoded are read back in the RAM_G. A video played full screen with its sound was watched and heard |
| Other commands, media FIFO with DMA and the preset of the RVT50, FT812 on the Arduino GIGA R1 | 23 checks: what is drawn is read back (number in base 16, custom fonts, bitmap, copy of the screen), matrix, screensaver, logo, calibration without touch, a video fed to the media FIFO with the DMA. With a finger: the logo, the calibration by the chip and the sketch |
| All the chips, SPI and I2C | a **fake EVE chip** in `tests/`: 408 checks, 636 with every option (the transfers with DMA are simulated), mutation tested; 15 checks of the driver built with `FT8XX_ONLY_FT80X` |

Not tested on real hardware: the FT800, FT801, FT810, FT811 and FT813 (fake chip only), the capacitive touch (Goodix, FocalTech, multi-touch), the I2C interface (and so the transfers with DMA over the I2C), the DMA of the Arduino Due (compiled only). The resistive touch (position, pressure, tags, trackers) was checked with a finger on the Due and on the GIGA with `AppTouchTest`, and on the GIGA the controls and the sounds of every example that has some (see `extras/Examples_README.md`).

# Usage

## Installation

### Get the sources
Get and add the following files to your project (the files are in `src/`)
```
FT8XX.c
FT8XX.h
FT81X.c
FT81X.h
FT8XX_Conf.h
FT8XX_Displays.h    (optional: display presets)
ErrorsDef.h
GPIO_Interface.h
SPI_Interface.h
```
For the FT800 and FT801 (option `FT8XX_USE_FT80X`) add also `FT80X.c`, `FT80X.h` and, to use the I2C, `I2C_Interface.h`.
For the FT800 and FT801 only (option `FT8XX_ONLY_FT80X`), `FT81X.c` and `FT81X.h` are not needed.
Edit the file `FT8XX_Conf.h`, keep the options you need... Et voila!

Then write the functions that the driver calls (SPI transfer, PD pin, millisecond counter) for your board. The files `SPI_Interface_Arduino.cpp`/`.h` (in `src/`) and `FT8XX_Port_Due`/`FT8XX_Port_Giga` (`.h` and `.cpp`, in each example folder) are examples for the Arduino Due and the Arduino GIGA R1.

### Arduino library
Copy this folder in the `libraries` folder of your sketchbook. The examples are in *File > Examples > FT8XX*: each folder has its sketch, the port of the board, the configuration of the display and the helpers that it uses. The Arduino cores define `__has_include(x)` as 0: the driver includes `FT8XX_Conf.h` as soon as `ARDUINO` is defined, keep this file.

## Options
They are in `FT8XX_Conf.h` or in the options of the compiler.

| Option | Effect |
|---|---|
| `FT8XX_USE_WIDGETS` | compile the functions of the widgets and of the matrix commands |
| `FT8XX_CHECK_DL_OVERFLOW` | `FT8XX_CMD_SendCommands()` refuses the command that does not fit in the display list (`ERR__OVERFLOW`) |
| `CHECK_NULL_PARAM` | NULL pointer checks on every function |
| `FT8XX_USE_INTEGER_PRINTF` | the functions with a text format use `vsniprintf()` of newlib instead of `vsnprintf()`: no `%f`, `%e`, `%g` (see [its effect on the size](#ft8xx_use_integer_printf)) |
| `USE_DYNAMIC_INTERFACE` | the interfaces (SPI, I2C, GPIO) are given by pointer instead of being embedded in the device structure |
| `FT8XX_USE_FT80X` | add the FT800/FT801 support to the FT810-FT813 one, with the I2C host interface |
| `FT8XX_ONLY_FT80X` | FT800/FT801 only: the code of the FT810-FT813 is removed (`FT81X.c` / `.h` not needed) |
| `FT8XX_ONLY_SPI`, `FT8XX_ONLY_I2C` | remove the I2C or the SPI code; `FT8XX_ONLY_I2C` implies `FT8XX_ONLY_FT80X` |
| `FT8XX_USE_GOODIX_TOUCH`, `FT8XX_USE_FOCALTECH_TOUCH`, `FT8XX_USE_EXTERNAL_TOUCH`, `FT8XX_USE_ALL_TOUCH` | capacitive touch controllers and host touch mode |
| `FT8XX_MEMORY_CHUNK_SIZE`, `FT8XX_TEXT_BUFFER_SIZE`, `FT8XX_GPU_PROCESS_TIMEOUT_MS`... | sizes and timeouts |

## Size on Arduino
Bytes of the driver (`FT8XX.c`, `FT81X.c`, `FT80X.c`) built by the Arduino cores of the Due (`arduino:sam`) and of the GIGA R1 (`arduino:mbed_giga`), without the functions of the SPI, I2C and GPIO interfaces and without the C library. Each row is the driver without any option plus the options named.

* **Application**: flash used by the driver in a small sketch (`Init_FT8XX()`, a frame with a text of `FT8XX_DrawText()`, a touch read). The linker removes the functions that are not used.
* **All functions**: flash used if every function of the configuration is used.
* **RAM**: the driver has no static variable. Each device uses one `FT8XX` structure.

| Options | Due: application | Due: all functions | GIGA: application | GIGA: all functions | RAM per device |
|---|---:|---:|---:|---:|---:|
| none (FT810 to FT813, SPI) | 4 518 | 9 840 | 4 624 | 10 038 | 108 |
| `FT8XX_USE_WIDGETS` | 4 518 | 11 022 | 4 624 | 11 198 | 108 |
| `FT8XX_CHECK_DL_OVERFLOW` | 4 660 | 9 958 | 4 774 | 10 210 | 108 |
| `CHECK_NULL_PARAM` | 4 774 | 10 286 | 4 878 | 10 492 | 108 |
| `USE_ERROR_CONTEXT` | 4 752 | 10 238 | 4 844 | 10 394 | 108 |
| `USE_DYNAMIC_INTERFACE` | 4 548 | 9 836 | 4 634 | 10 018 | 68 |
| `FT8XX_USE_EXTERNAL_TOUCH` | 5 088 | 10 642 | 5 194 | 10 832 | 108 |
| `FT8XX_USE_FOCALTECH_TOUCH` | 5 788 | 11 110 | 5 898 | 11 312 | 108 |
| `FT8XX_USE_GOODIX_TOUCH` | 5 996 | 11 318 | 6 106 | 11 520 | 108 |
| `FT8XX_USE_ALL_TOUCH` | 6 588 | 12 142 | 6 702 | 12 340 | 108 |
| `FT8XX_USE_FT80X` (FT800 to FT813, SPI and I2C) | 6 088 | 11 936 | 6 052 | 11 972 | 112 |
| `FT8XX_USE_FT80X` + `FT8XX_ONLY_SPI` (FT800 to FT813, SPI) | 5 546 | 11 136 | 5 562 | 11 224 | 108 |
| `FT8XX_ONLY_FT80X` (FT800/FT801, SPI and I2C) | 5 274 | 10 896 | 5 304 | 10 994 | 112 |
| `FT8XX_ONLY_FT80X` + `FT8XX_ONLY_SPI` (FT800/FT801, SPI) | 4 736 | 10 092 | 4 798 | 10 230 | 108 |
| `FT8XX_ONLY_I2C` (FT800/FT801, I2C) | 4 912 | 10 338 | 4 932 | 10 440 | 104 |
| `FT8XX_USE_WIDGETS`, `FT8XX_CHECK_DL_OVERFLOW`, `CHECK_NULL_PARAM`, `USE_ERROR_CONTEXT`, `FT8XX_USE_ALL_TOUCH`, `FT8XX_USE_FT80X` | 9 494 | 17 330 | 9 620 | 17 518 | 112 |

* `FT8XX_Conf.h` of this library defines `FT8XX_USE_WIDGETS`: the widgets that a sketch does not use cost nothing.
* With `USE_DYNAMIC_INTERFACE` the structure is smaller because the interface descriptors are variables of the application.
* `FT8XX_DrawText()`, `FT8XX_DrawButton()` and the other functions with a format use `vsnprintf` of the C library. On the Due it adds about 19 KB to a sketch that does not use it already (a sketch with the text: 19 568 bytes more than without, 474 of them in the driver). On the GIGA the core has it already: 520 bytes more.

### `FT8XX_USE_INTEGER_PRINTF`
The option does not change the size of the driver: it changes the function of the C library that formats the texts. It **reduces a program only on the Due, and only if nothing else in it uses the complete printf** (`snprintf()`, `vsnprintf()`...);
otherwise the program has both functions and grows. Bytes of the whole program, without → with the option:

| Program | Due | GIGA R1 |
|---|---:|---:|
| the small sketch of the table above | 34 528 → 23 776 (−10 752) | 122 928 → 125 768 (+2 840) |
| `HelloScreen` | 44 992 → 34 232 (−10 760) | 131 112 → 133 960 (+2 848) |
| `AppDials`, which calls `vsnprintf()` itself | 43 152 → 46 280 (+3 128) | 130 560 → 133 536 (+2 976) |

## Others directories

### examples\ directory
The examples for the Arduino Due and the Arduino GIGA R1 with the Riverdi Arduino TFT shield: start of the chip (`HelloScreen`), SPI class, sound, audio measures, interrupts, the display list limit (`DisplayListLimit`) and the `App*` examples, the applications of the Bridgetek application notes (AN_261 to AN_424) rewritten for the driver with the fonts of the chip and no external file, plus `AppBigScene`. The folder of an application has its helpers (`FT8XX_App.h` / `.cpp`). `extras/Examples_README.md` explains the files of an example, the port, the wiring and the hardware notes.

| | | |
|---|---|---|
| ![AppGauges](docs/images/AppGauges.png) `AppGauges` | ![AppClocks](docs/images/AppClocks.png) `AppClocks` | ![AppGradient](docs/images/AppGradient.png) `AppGradient` |
| ![AppDials](docs/images/AppDials.png) `AppDials` | ![AppSketch](docs/images/AppSketch.png) `AppSketch` | ![AppSignals](docs/images/AppSignals.png) `AppSignals` |
| ![AppMeter](docs/images/AppMeter.png) `AppMeter` | ![AppKeyboard](docs/images/AppKeyboard.png) `AppKeyboard` | ![AppGraph](docs/images/AppGraph.png) `AppGraph` |
| ![AppMetaballs](docs/images/AppMetaballs.png) `AppMetaballs` | ![AppLift](docs/images/AppLift.png) `AppLift` | ![AppMusic](docs/images/AppMusic.png) `AppMusic` |
| ![AppPlayer](docs/images/AppPlayer.png) `AppPlayer` | ![AppJackpot](docs/images/AppJackpot.png) `AppJackpot` | ![AppMainmenu](docs/images/AppMainmenu.png) `AppMainmenu` |
| ![AppRestaurant](docs/images/AppRestaurant.png) `AppRestaurant` | ![AppWashing](docs/images/AppWashing.png) `AppWashing` | ![AppRefrigerator](docs/images/AppRefrigerator.png) `AppRefrigerator` |
| ![AppImageviewer](docs/images/AppImageviewer.png) `AppImageviewer` | ![AppLogos](docs/images/AppLogos.png) `AppLogos` | ![AppPolygon](docs/images/AppPolygon.png) `AppPolygon` |
| ![AppBigScene](docs/images/AppBigScene.png) `AppBigScene` | | |

### tests\ directory
`test_FT8XX.c` runs the driver against a **fake EVE chip** (SPI and I2C transactions, the command FIFO that wraps, the co-processor that executes the commands and goes in error, the display list of 2048 commands, the touch engines, the audio, the widgets, the memory functions). It is built without option and with the options of its `TEST-VARIANTS` line.
```
python3 tests/run_tests.py [--cc gcc|clang] [--verbose]
```
The continuous integration (`.github/workflows/ci.yml`) runs it with gcc and clang and compiles every example for the Arduino Due and the Arduino GIGA R1.

### docs\ and extras\ directories
`docs` has the driver library guide (PDF and Word) and `docs\images` a screen copy of each `App*` example. `extras\Tools` has the scripts that analyze the audio and SPI measures of the examples and convert a screen copy (`snap2png.py`).

## First start with a new screen (Arduino examples)
The position of the picture and the touch matrix depend on the panel. **Run the example `ScreenOffsets` first**, before any other one:

1. Upload it and open a terminal at 115200 bauds.
2. Tap the three dots of the touch calibration.
3. Move the picture with the four arrows until the white frame is seen on the four sides.
4. Modify these files with the **last** settings printed on the serial port, in the folder of every example used with this screen (each example has its own files; in the Arduino IDE, save your copy of the example first), then build again:

| File | What to modify |
|---|---|
| `FT8XX_Riverdi_RVT50.cpp` | `Conf.DisplayConfig.Hoffset`, `Conf.DisplayConfig.Hsync1`, `Conf.DisplayConfig.Voffset` and `Conf.DisplayConfig.Vsync1` in `Riverdi_RVT50_Config()` |
| `FT8XX_TouchMatrix.h` | the line of the screen in `APP_TOUCH_MATRICES` (index `APP_SCREEN_INDEX`, 0 by default) |

# Configuration
To set up one or more devices in the project, you must:
* Configure the driver (`FT8XX_Conf.h`) which will be the same for all devices but modify only its behavior in the project
* Create and define the configuration of as many device structures (`FT8XX`) as there are devices to use: the SPI (or I2C) interface and its clock, the PD pin, the time functions (a callback `fnCoprocessorError` and a yield function are optional)
* Create and define the configuration (`FT8XX_Config`) of each device: family, oscillator, display timings, touch, backlight. Multiple devices can share the same configuration
* Initialize the device with `Init_FT8XX()`

**All is explained in the [FT8XX driver library guide](docs/FT8XX%20driver%20library%20guide.pdf)**

# Driver usage

## Things to know
* **A display list holds 2048 commands** (RAM_DL of 8 KB, the final `DISPLAY` included; measured on a FT812). A longer frame puts the co-processor in error: the driver resets it and returns `ERR__COPROCESSOR_ERROR`, the frame is lost. `FT8XX_GetDisplayListUsage()` gives the usage and `FT8XX_CHECK_DL_OVERFLOW` refuses the command that does not fit. The parts that repeat can be subroutines at the end of RAM_DL (`FT8XX_WriteDisplayList()`, `FT8XX_CALL()`, `FT8XX_VERTEX_TRANSLATE_X/Y()`): the list is shorter and less data is sent. The display list memory is **double**: write them in both, in two successive frames. See `AppBigScene`.
* **A line of the screen has a limited time**: the chip builds it during the scan and executes one command per clock, subroutines included (1856 clocks with the timings of the RVT50; measured: correct up to 1720 commands per line on a screen with a few widgets, artifacts from 1730). A scene that needs more shows artifacts, which a copy of the screen (`CMD_SNAPSHOT2`) does not show.
* **`CMD_LOGO`** (2.5 s): the host must not access the chip during the animation, then the pointers cached by the driver (`Cache.ReadBufferPointer` and `Cache.WriteBufferPointer`) must be set to 0: see `PlayChipLogo()` in `FT8XX_App.cpp` of the `App*` examples.
* **`CMD_GRADIENT`** paints only between the two lines perpendicular to its axis through its two points.
* The vendor of a capacitive touch screen is FocalTech unless `Capacitive.Azoteq` is true.

## Memory commands of the co-processor
These commands go through the command FIFO: they are executed at their place among the other commands (after a swap for example).

| Function | Command | Note |
|---|---|---|
| `FT8XX_MemWrite()` | `CMD_MEMWRITE` | writes a memory or a register. Outside an update the data can be longer than the command buffer; inside an update 4080 bytes at most, which have to fit in its free space |
| `FT8XX_RegRead()` | `CMD_REGREAD` | reads a register at this place of the commands (`REG_CLOCK` gives the time at which the previous ones are done). Not in an update |
| `FT8XX_GetPtr()` | `CMD_GETPTR` | gives the address that follows the data decompressed by the last `CMD_INFLATE`. Not in an update |
| `FT8XX_MemZero()`, `FT8XX_MemSet()`, `FT8XX_MemCopy()`, `FT8XX_MemCRC()` | `CMD_MEMZERO`... | clear, fill, copy and CRC-32 of a memory block |

`FT8XX_Inflate()` (`CMD_INFLATE`) decompresses zlib data into the RAM_G:

```c
// 'Packed' is zlib data: decompressed at the start of the RAM_G, 'End' receives the address after the last byte
uint32_t End = 0;
eERRORRESULT Error = FT8XX_Inflate(&Dev, RamFT8XX_RAM_G_StartAddress, Packed, sizeof Packed, &End);

// Data that comes by parts (from a SD card...): every part but the last is a multiple of 4 bytes
Error = FT8XX_Inflate(&Dev, RamFT8XX_RAM_G_StartAddress, NULL, 0, NULL);     // The command alone
while ((Error == ERR_NONE) && ReadPart(Part, &Size)) Error = FT8XX_CMD_SendData(&Dev, Part, Size);
if (Error == ERR_NONE) Error = FT8XX_GetPtr(&Dev, &End);                      // 0xFFFFFFFF if the stream is cut short
```

* The data does not need to be aligned and can be longer than the command buffer. In an update: 4084 bytes at most.
* Data that is not a zlib stream: `ERR__COPROCESSOR_ERROR`, the driver resets the co-processor.
* Data cut short: the chip gives no error, it looks idle, waits for the rest and takes the next commands as data. With the end address, `FT8XX_Inflate()` sees it, resets the co-processor and returns `ERR__BAD_DATA`.

## Video (FT810 to FT813)
| Function | Command | Note |
|---|---|---|
| `FT8XX_PlayVideo()` | `CMD_PLAYVIDEO` | plays an AVI file (motion JPEG; sound IMA ADPCM, PCM 8 bits signed or u-law) through the command buffer or the media FIFO, with the options full screen, no tearing, sound |
| `FT8XX_VideoStart()`, `FT8XX_VideoFrame()` | `CMD_VIDEOSTART`, `CMD_VIDEOFRAME` | decodes the video of the media FIFO one picture at a time into the RAM_G |
| `FT8XX_RAMG_GetFreeSpace()` | | free space of the media FIFO |
| `FT8XX_CMD_ResetCoprocessor()` | | stops a video or a decompression; the media FIFO is configured again |

```c
// The whole video through the media FIFO (FT8XX_Config.RAM_G_FIFOsize), with its sound
Error = FT8XX_AUDIO_SetVolume(&Dev, 255, 255);
const setFT8XX_PlayvideoOptParam Options = (setFT8XX_PlayvideoOptParam)(FT8XX_PLAYVIDEO_OPT_MEDIAFIFO | FT8XX_PLAYVIDEO_OPT_SOUND | FT8XX_PLAYVIDEO_OPT_NOTEAR);
Error = FT8XX_PlayVideo(&Dev, Options, Video, sizeof Video);                  // Returns when the data is sent
if (Error == ERR_NONE) Error = FT8XX_CMD_WaitEndGPUprocessTimeout(&Dev, 10000); // Ends with the video

// Frame by frame: the application draws each picture (RGB565 at PICTURE) with its own display list
FillTheFifo();                       // FT8XX_RAMG_GetFreeSpace(), FT8XX_RAMG_SendData() with parts multiple of 4
Error = FT8XX_VideoStart(&Dev, true);
bool More = true;
while (More && (Error == ERR_NONE))  // No call after 'More' is false
{
  FillTheFifo();                     // The FIFO holds a whole frame before the call
  Error = FT8XX_VideoFrame(&Dev, PICTURE, RESULT_WORD, &More);
  DrawThePicture();
}
```

Seen on a FT812, not said by the programmer guide:
* The video uses the RAM_G **from the address 0**: width x height x 2 bytes for the picture, then 32 KB for the sound. The media FIFO, at the end of the RAM_G, must stay out of this area.
* Through the media FIFO, the co-processor frees the video command **before the end** of the video: `FT8XX_PlayVideo()` queues a read of `REG_ID` behind it, so `FT8XX_CMD_WaitEndGPUprocess()` waits for the video.
* The completion word of `CMD_VIDEOFRAME` is not 1 but the count of bytes of the file not yet read (0 at the end). With an index after the frames, one more call than there are pictures gives `false` and leaves the picture unchanged. **A call after that blocks the co-processor.**
* A file that is not an AVI, or cut short, gives no error: the video does not end.
* After `FT8XX_CMD_ResetCoprocessor()` the sound of the stopped video keeps playing in a loop: `FT8XX_AUDIO_StopAudio()`.

## Other commands of the co-processor
| Function | Command | Note |
|---|---|---|
| `FT8XX_SetFont()`, `FT8XX_SetFont2()` (FT81x) | `CMD_SETFONT`, `CMD_SETFONT2` | custom fonts, from a metrics block `FT8XX_FontMetrics` in the RAM_G. With `SetFont2` the chip sets the bitmap and the glyphs start at the first character given |
| `FT8XX_SetBitmap()` (FT81x) | `CMD_SETBITMAP` | writes `BITMAP_SOURCE`, `BITMAP_LAYOUT` and `BITMAP_SIZE` of a bitmap of the RAM_G |
| `FT8XX_StartScreensaver()`, `FT8XX_StartSketch()`, `FT8XX_StopProcess()` | `CMD_SCREENSAVER`, `CMD_SKETCH`, `CMD_STOP` | animation and finger drawing made by the chip; `CMD_STOP` also stops a spinner. `FT8XX_StartCSketch()` is the deprecated command of the FT801 |
| `FT8XX_SnapshotScreen()` | `CMD_SNAPSHOT` | the whole screen in ARGB4, on all the chips; the pixel clock is stopped during the copy |
| `FT8XX_ColdStart()` | `CMD_COLDSTART` | default colors, matrix, base... The media FIFO is configured again |
| `FT8XX_PlayLogo()` | `CMD_LOGO` | waits the 2.6 s of the animation without any access, then resets the pointers of the driver |
| `FT8XX_TOUCH_CalibrateByChip()` | `CMD_CALIBRATE` | calibration of the chip with a time limit; `FT8XX_TOUCH_Calibrate()` is the one of the driver |
| `FT8XX_SetBase()`, `FT8XX_SetScratch()` (FT81x), `FT8XX_GetMatrix()` | `CMD_SETBASE`, `CMD_SETSCRATCH`, `CMD_GETMATRIX` | with `FT8XX_USE_WIDGETS` |

```c
// A custom font: its metrics (FT8XX_FontMetrics) at METRICS and its glyphs in the RAM_G, here from the character ' ', on the bitmap handle 1
Error = FT8XX_SetFont2(&Dev, 1, METRICS, ' ');                               // In the display list under construction
Error = FT8XX_DrawText(&Dev, 100, 100, 1, FT8XX_TEXT_OPT_CENTERX, "Hello");
```

Seen on a FT812: `FT8XX_GetMatrix()` gives the coefficients in 16.16 fixed point, and they are those of the bitmap transform (the inverse): after a scale of 2, A is 32768.

## Display presets
`FT8XX_Displays.h` (optional) has the timings of some screens, to copy in `FT8XX_Config.DisplayConfig`:

```c
#include "FT8XX_Displays.h"
static const FT8XX_DisplayConfig Panel = FT8XX_DISPLAY_RIVERDI_RVT70_800x480;
Conf.DisplayConfig = Panel;                                                  // Before Init_FT8XX()
```

WQVGA 480x272 and QVGA 320x240 (sample application of Bridgetek, FT800/FT801 modules), Riverdi RVT50 and RVT70, Haoyu HY50HD, Glyn ET07, Crystalfontz 2.4", 3.0", 3.5" and 3.9", Matrix Orbital 2.9" (the ones of Rudolph Riedel's EVE library). **Only the RVT50 has been tried**: check the others with the datasheet of the screen.

## Transfers with DMA
Four functions ask the interface a **non-blocking transfer** of the data and return while it runs:

| Function | Same as, but |
|---|---|
| `FT8XX_WriteMemoryWithDMA()` | `FT8XX_WriteMemory()`, one transaction of any size |
| `FT8XX_ReadMemoryWithDMA()` | `FT8XX_ReadMemory()`, one transaction of any size |
| `FT8XX_CMD_SendCommandsWithDMA()` | `FT8XX_CMD_SendCommands()`, inside or outside an update; the write pointer of the command buffer is updated at the end of the transfer, the co-processor executes the commands then |
| `FT8XX_RAMG_SendDataWithDMA()` | `FT8XX_RAMG_SendData()` (media FIFO): takes what fits in one transfer (free space, end of the FIFO) and tells how much, without waiting; the write pointer of the FIFO moves at the end of the transfer. For a video: call it again with the rest |

```c
static const uint8_t Picture[PICTURE_SIZE] = { /* ... */ };   // Shall stay valid and unchanged up to the end of the transfer

eERRORRESULT Error = FT8XX_WriteMemoryWithDMA(&Dev, RamFT8XX_RAM_G_StartAddress, &Picture[0], sizeof(Picture));
while (FT8XX_IS_DMA_TRANSFER_IN_PROGRESS(Dev.InternalConfig))
{
  DoSomethingElse();
  Error = FT8XX_CheckDMA(&Dev);                               // ERR__SPI_BUSY while in progress, ERR_NONE at the end
}
if (Error != ERR_NONE) { /* the transfer failed */ }
```

* These functions return `ERR__SPI_BUSY` (`ERR__I2C_BUSY`) when the transfer is started, `ERR_NONE` when the interface made it blocking, `ERR__SPI_OTHER_BUSY` (`ERR__I2C_OTHER_BUSY`) when nothing is started because a transfer is in progress: call them again later.
* While a transfer is in progress, the other functions that use the bus do nothing and return `ERR__SPI_BUSY`. The first call made after the end of the transfer (`FT8XX_CheckDMA()` or another function) finishes it: if it failed, that call returns its error.
* `SPI_Interface_Arduino.cpp` (in `src/`) does it on the **GIGA R1** (`SPI` and `SPI1`, DMA2) and on the **Due** (DMA controller): a non-blocking packet of 32 bytes or more starts the DMA (see the head of the file for the other cases that stay blocking and for the options, `SPI_INTERFACE_ARDUINO_NO_DMA` removes it). Tested on the `SPI1` of a GIGA R1 only.
* With another interface, the DMA is the job of **your interface function**. With `SPI_USE_NON_BLOCKING` in the packet: start the transfer, write a transaction number in the packet and return `ERR__SPI_BUSY` (`ERR__SPI_OTHER_BUSY` if the DMA is taken); at the end of the transfer release the chip select only if `Terminate` is true (it stays active for the commands sent inside an update). A packet without data asks the state of the transaction: `ERR__SPI_BUSY` or `ERR_NONE`. On a MCU with a data cache, the interface also maintains it.

**All is explained in the [FT8XX driver library guide](docs/FT8XX%20driver%20library%20guide.pdf)**
