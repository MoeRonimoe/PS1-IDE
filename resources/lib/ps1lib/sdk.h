/*
 * sdk.h - PSYQ oder PSn00bSDK (Teil von ps1lib, PS1 IDE)
 *
 * ps1lib und die Vorlagen laufen mit beiden SDKs. Die IDE setzt in PSn00bSDK-Projekten
 * PSN00BSDK=1. Dieser Header bindet dann die passenden SDK-Header ein und ergaenzt die
 * PSYQ-Namen, die ps1lib und die Vorlagen benutzen (Tasten PADstart ..., SetRotMatrix,
 * ratan2 ...). Alle Header von ps1lib binden ihn ein; eigener Code braucht ihn nicht direkt.
 *
 * Unterschiede, die er nicht ausgleichen kann:
 *   - FntPrint braucht unter PSn00bSDK immer die Stream-ID (gfx_text_open / gfx_text_debug).
 *   - u_long ist bei beiden 32 Bit; Ordering Tables sind u_long * (PSn00bSDK: uint32_t *).
 * Lizenz: MIT
 */
#ifndef PS1LIB_SDK_H
#define PS1LIB_SDK_H

/* ausserhalb der IDE (eigenes Makefile/CMake) am Header erkennen */
#if !defined(PSN00BSDK) && defined(__has_include)
#if __has_include(<psxgpu.h>) && !__has_include(<libgpu.h>)
#define PSN00BSDK 1
#endif
#endif

#include <sys/types.h>

#ifdef PSN00BSDK

#include <stdint.h>
#include <psxgte.h>
#include <psxgpu.h>
#include <psxetc.h>
#include <psxapi.h>
#include <inline_c.h>

/* Controller-Tasten wie in PSYQ (libetc.h): gesetztes Bit = gedrueckt */
#define PADL2     (1 << 0)
#define PADR2     (1 << 1)
#define PADL1     (1 << 2)
#define PADR1     (1 << 3)
#define PADRup    (1 << 4)    /* Dreieck */
#define PADRright (1 << 5)    /* Kreis   */
#define PADRdown  (1 << 6)    /* X       */
#define PADRleft  (1 << 7)    /* Viereck */
#define PADselect (1 << 8)
#define PADstart  (1 << 11)
#define PADLup    (1 << 12)
#define PADLright (1 << 13)
#define PADLdown  (1 << 14)
#define PADLleft  (1 << 15)

/* GTE-Funktionen, die es in PSn00bSDK nur als Makro gibt */
#define SetRotMatrix(m)          gte_SetRotMatrix(m)
#define SetTransMatrix(m)        gte_SetTransMatrix(m)
#define SetGeomScreen(h)         gte_SetGeomScreen(h)
#define SetGeomOffset(x, y)      gte_SetGeomOffset(x, y)
#define SetFarColor(r, g, b)     gte_SetFarColor(r, g, b)
#define SetBackColor(r, g, b)    gte_SetBackColor(r, g, b)

/* Winkel von (x, y) wie ratan2 aus libgte: 4096 = 360 Grad, Ergebnis -2048..2048 */
int ratan2(int y, int x);

/* CompMatrixLV und ApplyMatrixLV von PSn00bSDK laden den 32-Bit-Vektor direkt in die
   16-Bit-Register der GTE: ab 32768 Einheiten (327 m bei 1 cm je Einheit) laeuft die
   Verschiebung ueber, und das Ergebnis von ApplyMatrixLV ist auf 16 Bit begrenzt. PSYQ rechnet
   mit 32 Bit; diese Fassungen aus sdk.c auch. */
MATRIX *ps1_comp_matrix_lv(const MATRIX *a, const MATRIX *b, MATRIX *c);
VECTOR *ps1_apply_matrix_lv(const MATRIX *m, const VECTOR *v, VECTOR *out);
#define CompMatrixLV(a, b, c)    ps1_comp_matrix_lv(a, b, c)
#define ApplyMatrixLV(m, v, o)   ps1_apply_matrix_lv(m, v, o)

#else

#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>

#endif

#endif
