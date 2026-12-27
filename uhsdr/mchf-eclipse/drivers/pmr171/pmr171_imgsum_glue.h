/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: the sum over the whole firmware image (firmware/imgsum). Main loop only; it reads flash and nothing else. */
#ifndef PMR171_IMGSUM_GLUE_H
#define PMR171_IMGSUM_GLUE_H

/* Each main loop pass (Pmr171Fault_LoopRan): the next PMR171_IMGSUM_PASS bytes, until the whole image is read. */
void Pmr171ImgSum_Step(void);
/* 1: the sum is known to be wrong. 0 while it isn't finished, and for an image that carries none. For the screen. */
int Pmr171ImgSum_Wrong(void);
/* A key-up's question: reads what is left, then 0 when the image is whole or carries no sum, PMR171_SUM_WRONG, or
 * PMR171_SUM_BUSY: bank 2 is writing, so it isn't known yet: no key-up now. */
enum { PMR171_SUM_WRONG = 1, PMR171_SUM_BUSY = 2 };
int Pmr171ImgSum_Finish(void);

#endif
