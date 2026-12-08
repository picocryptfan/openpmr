/* The legacy symbol check's negative test (tools/build-uhsdr.sh legacyneg): a global and a static
 * named on tools/legacy-symbols.txt. The check must fail on this and name both. Never linked into
 * the firmware. */
void Si570_Init(void) { }
int hi2c1 = 1;   /* a listed data global: the I2C1 handle the PMR-171 must not link (H3) */
__attribute__((used)) static void UiDriver_HandleTouchScreen(void) { }
__attribute__((used)) static void UiSpectrum_DrawWaterfall(void) { }   /* a D7s line: the default build's list keeps it */
void Reset(void) { Si570_Init(); }
