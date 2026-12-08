/* The legacy symbol check's negative test (tools/build-uhsdr.sh legacyneg): a global and a static
 * named on tools/legacy-symbols.txt. The check must fail on this and name both. Never linked into
 * the firmware. */
void Si570_Init(void) { }
__attribute__((used)) static void UiDriver_HandleTouchScreen(void) { }
__attribute__((used)) static void UiSpectrum_DrawWaterfall(void) { }   /* a D7s line: the default build's list keeps it */
void Reset(void) { Si570_Init(); }
