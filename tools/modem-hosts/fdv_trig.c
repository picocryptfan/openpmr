/* SPDX-License-Identifier: GPL-3.0-or-later
 * What test/fdv_h7sin.inc turns the modem's sinf and cosf into: the H7 DSP library's, as the radio runs them. */
float arm_sin_f32(float x);
float arm_cos_f32(float x);
float fdvt_sin(float x, const char *file, int line);
float fdvt_cos(float x, const char *file, int line);
float fdvt_sin(float x, const char *file, int line) { (void)file; (void)line; return arm_sin_f32(x); }
float fdvt_cos(float x, const char *file, int line) { (void)file; (void)line; return arm_cos_f32(x); }
