/* The symbol check's second negative test (tools/build-uhsdr.sh legacyneg), linked with the C library: calls
 * that bring strtod and the double pow, log and log10 in, two of them by another name (atof, pow10). Never
 * linked into the firmware. */
#define _GNU_SOURCE
#include <math.h>
#include <stdlib.h>
volatile double x = 2.0;
const char *volatile s = "1.5";
void Reset(void);
#ifdef FLOAT_ONLY   /* the float ones the firmware may use: none is on the list */
void Reset(void) { x = powf(x, 1.5f) + logf(x) + log10f(x) + pow10f(x) + sqrt(x) + sin(x) + strtol(s, NULL, 10); }
#else
void Reset(void) { x = pow10(x) + log10(x) + atof(s); }
#endif
