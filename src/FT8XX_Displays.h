/*!*****************************************************************************
 * @file    FT8XX_Displays.h
 * @author  Fabien 'Emandhal' MAILLY
 * @version 2.8.0
 * @date    05/12/2026
 * @brief   Display timings of some screens, to initialize FT8XX_Config.DisplayConfig
 * @details Optional file: include it and copy a preset in the configuration of the device:
 *            static const FT8XX_DisplayConfig Panel = FT8XX_DISPLAY_RIVERDI_RVT50_800x480;
 *            Conf.DisplayConfig = Panel;
 *          The pixel clock is FT8XX_Config.FclkClockFrequency divided by PCLKdiv: each preset says the system clock it is made for. The other settings of the module (clock source, touch screen,
 *          drive strength of the pins, GPIO that powers the panel) are not in these presets.
 *          Only the preset of the Riverdi RVT50 has been tried with this driver. The other values come from the sample application of Bridgetek (FT800 SampleApp 1.0) and from the EVE library of
 *          Rudolph Riedel (FT800-FT813 5.x, MIT license, copyright 2016-2023): check them with the datasheet of the screen. Some panels need a small change of the offsets to center the picture
 ******************************************************************************/
/* @page License
 *
 * Copyright (c) 2020-2026 Fabien MAILLY
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS,
 * IMPLIED OR STATUTORY, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO
 * EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES
 * OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
 * ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *****************************************************************************/
#ifndef FT8XX_DISPLAYS_H_INC
#define FT8XX_DISPLAYS_H_INC
//=============================================================================

//-----------------------------------------------------------------------------
#include "FT8XX.h"
//-----------------------------------------------------------------------------

// Fields in the order of FT8XX_DisplayConfig
#define FT8XX_DISPLAY_PRESET(hsize,hcycle,hoffset,hsync0,hsync1,vsize,vcycle,voffset,vsync0,vsync1,swizzle,pclkdiv,pclkpol,cspread)           \
  { (hsize), (hcycle), (hoffset), (hsync0), (hsync1), (vsize), (vcycle), (voffset), (vsync0), (vsync1), (swizzle), (pclkdiv), (pclkpol), (cspread), \
    true, FT8XX_ROTATE_LANDSCAPE }

//-----------------------------------------------------------------------------
// Sample application of Bridgetek (modules of the FT800 and FT801), system clock of 48 MHz
//-----------------------------------------------------------------------------
//! WQVGA 480x272 (VM800B43, VM800B50...), pixel clock 9.6 MHz
#define FT8XX_DISPLAY_WQVGA_480x272  FT8XX_DISPLAY_PRESET(480, 548, 43, 0, 41, 272, 292, 12, 0, 10, 0, 5, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)
//! QVGA 320x240 (VM800B35...), pixel clock 6 MHz
#define FT8XX_DISPLAY_QVGA_320x240   FT8XX_DISPLAY_PRESET(320, 408, 70, 0, 10, 240, 263, 13, 0, 2, 2, 8, FT8XX_PCLK_RISING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)

//-----------------------------------------------------------------------------
// FT81x modules, system clock of 60 MHz
//-----------------------------------------------------------------------------
//! Riverdi RVT50AQFFWR00, 5.0" 800x480, FT812 (tried with this driver, values of the examples), pixel clock 30 MHz
#define FT8XX_DISPLAY_RIVERDI_RVT50_800x480      FT8XX_DISPLAY_PRESET(800, 928, 46, 0, 40, 480, 525, 22, 0, 3, 0, 2, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)
//! Riverdi RVT70, 7.0" 800x480 (RudolphRiedel: RVT70), pixel clock 30 MHz
#define FT8XX_DISPLAY_RIVERDI_RVT70_800x480      FT8XX_DISPLAY_PRESET(800, 1056, 46, 0, 10, 480, 525, 23, 0, 10, 0, 2, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)
//! Haoyu FT810CB-HY50HD, 5.0" 800x480 (FT810), pixel clock 30 MHz
#define FT8XX_DISPLAY_HAOYU_HY50HD_800x480       FT8XX_DISPLAY_PRESET(800, 952, 64, 0, 20, 480, 525, 13, 0, 2, 0, 2, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)
//! Glyn G-ET0700G0DM6, 7.0" 800x480, pixel clock 30 MHz
#define FT8XX_DISPLAY_GLYN_ET07_800x480          FT8XX_DISPLAY_PRESET(800, 1056, 203, 0, 128, 480, 525, 35, 0, 2, 0, 2, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)
//! Crystalfontz CFAF320240F-035T, 3.5" 320x240 (FT810), pixel clock 7.5 MHz
#define FT8XX_DISPLAY_CRYSTALFONTZ_035_320x240   FT8XX_DISPLAY_PRESET(320, 510, 40, 10, 20, 240, 245, 4, 1, 4, 2, 8, FT8XX_PCLK_RISING_EDGE, FT8XX_CSPREAD_SAME_TIME)
//! Crystalfontz CFA240320EX-024SX, 2.4" 240x320 portrait, pixel clock 10 MHz
#define FT8XX_DISPLAY_CRYSTALFONTZ_024_240x320   FT8XX_DISPLAY_PRESET(240, 458, 68, 38, 48, 320, 337, 16, 8, 12, 3, 6, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_SAME_TIME)
//! Crystalfontz CFAF240400C1-030SC, 3.0" 240x400, pixel clock 12 MHz
#define FT8XX_DISPLAY_CRYSTALFONTZ_030C_240x400  FT8XX_DISPLAY_PRESET(240, 489, 40, 10, 20, 400, 409, 8, 4, 6, 2, 5, FT8XX_PCLK_RISING_EDGE, FT8XX_CSPREAD_SAME_TIME)
//! Crystalfontz CFAF480128A0-039TC, 3.9" 480x128, pixel clock 8.6 MHz
#define FT8XX_DISPLAY_CRYSTALFONTZ_039_480x128   FT8XX_DISPLAY_PRESET(480, 1042, 41, 24, 35, 128, 137, 8, 4, 5, 0, 7, FT8XX_PCLK_FALLING_EDGE, FT8XX_CSPREAD_SAME_TIME)
//! Matrix Orbital EVE2-29A, 2.9" 320x102 (marked untested by its source), pixel clock 6.7 MHz
#define FT8XX_DISPLAY_MATRIXORBITAL_29_320x102   FT8XX_DISPLAY_PRESET(320, 408, 70, 0, 10, 102, 262, 156, 0, 2, 0, 9, FT8XX_PCLK_RISING_EDGE, FT8XX_CSPREAD_ADJUSTED_TIME)

//-----------------------------------------------------------------------------
#endif /* FT8XX_DISPLAYS_H_INC */
