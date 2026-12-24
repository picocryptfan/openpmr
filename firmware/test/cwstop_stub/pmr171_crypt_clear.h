/* Host stub: Crypt off, nothing refused (test_cwtext_glue has Crypt on) */
#ifndef PMR171_CRYPT_CLEAR_H
#define PMR171_CRYPT_CLEAR_H
#define PMR171_CRYPT_NO_FT8 "Crypt: no text"
#define PMR171_CRYPT_NO_DIGI "Crypt: no digi"
static inline int Pmr171Crypt_ClearRefuse(const char *why) { (void)why; return 0; }
#endif
