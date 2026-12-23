/* test_fdv: put before every FreeDV source (-include), in place of drivers/freedv/fdv_arm_math.h: the sine and cosine are
 * the H7 library's own, as in the image, and each result is checked by the test (test_fdv.c). The FFT stays FreeDV's own. */
#ifndef __FDV_ARM_MATH__
#define __FDV_ARM_MATH__
float fdvt_sin(float x, const char *file, int line);
float fdvt_cos(float x, const char *file, int line);
#define SINF(a) fdvt_sin((float)(a), __FILE__, __LINE__)
#define COSF(a) fdvt_cos((float)(a), __FILE__, __LINE__)
#endif
