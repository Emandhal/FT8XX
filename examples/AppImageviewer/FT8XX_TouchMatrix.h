/*!*****************************************************************************
 * @file    FT8XX_TouchMatrix.h
 * @brief   Calibration of the touch screens kept by the example: one line per screen, calibrate once, the three dots are never asked
 * @details The sketch calibrates the touch at the start (three dots, 30 s each) when its screen has no matrix, then prints the line to add:  { A, B, C, D, E, F }
 *          Put it in the table below at the index of the screen: the sketch uses the line APP_SCREEN_INDEX (0 by default, -DAPP_SCREEN_INDEX=1 for the second screen).
 *          The driver writes this matrix in the chip during Init_FT8XX() (FT8XX_TouchConfig.Transform), so the sketch only reads its line of the table.
 *          Each example folder has its own copy of this file: put the line of a screen in every example used with it.
 *          With a new screen, run the example ScreenOffsets first: it calibrates the touch, finds the offsets of the picture and prints the line of the matrix that goes with them.
 *          A line with six zeros means "not calibrated yet". The matrix belongs to the display, not to the board: it is valid on the Arduino Due and on the Arduino GIGA R1.
 *          Several screens in the same sketch: give each device its own matrix with  conf.TouchConfig.Transform = &matrixOfThisScreen;  before its Init_FT8XX().
 ******************************************************************************/
#ifndef FT8XX_TOUCHMATRIX_H_INC
#define FT8XX_TOUCHMATRIX_H_INC
//=============================================================================

#define APP_TOUCH_MATRICES                                              \
  { 0, 0, 0, 0, 0, 0 }                               /* screen 0: not calibrated yet */

#endif /* FT8XX_TOUCHMATRIX_H_INC */
