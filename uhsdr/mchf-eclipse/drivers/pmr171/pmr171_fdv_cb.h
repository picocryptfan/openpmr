/* SPDX-License-Identifier: GPL-3.0-or-later
 * PMR-171: FreeDV 700D's two codebooks, packed in the flash (tools/freedv/pack_newamp1.py) and unpacked to RAM while
 * 700D is on (pmr171_fdv700.c). newamp1vq_cb, which the codec reads, points at the RAM only then, else at NULL. */
#ifndef PMR171_FDV_CB_H
#define PMR171_FDV_CB_H
#define FDV_CB_VALUES 20480u   /* 2 books x 512 rows x 20 */
#define FDV_CB_BYTES  (FDV_CB_VALUES * 4u)
/* Unpacks both books to out, FDV_CB_VALUES floats: 1 when every bit is right, 0 when the sum is not (not to be used). */
int  Pmr171FdvCb_Unpack(float *out);
/* The codec's books: at tables, or none (NULL). The main loop only; nothing may be decoding. */
void Pmr171FdvCb_Set(const float *tables);
int  Pmr171FdvCb_IsSet(void);
#endif
