/* atlas.h - Positionen der Bilder in den Texturen von PULSAR.
 * Erzeugt von tools/gen-assets/rhythm-art.js, nicht von Hand aendern. */
#ifndef ATLAS_H
#define ATLAS_H

/* sprites.png (8 bpp): Noten und Ziele sind weiss und werden pro Spur eingefaerbt */
#define S_NOTE_U           0
#define S_NOTE_V           0
#define S_NOTE_W           32
#define S_NOTE_H           32
#define S_NOTE_N           4
#define S_TARGET_U         128
#define S_TARGET_V         0
#define S_TARGET_W         32
#define S_TARGET_H         32
#define S_TARGET_N         4

/* Licht fuer additive Transparenz (schwarz = nichts) */
#define S_GLOW_U           0
#define S_GLOW_V           32
#define S_GLOW_W           32
#define S_GLOW_H           32
#define S_RING_U           32
#define S_RING_V           32
#define S_RING_W           32
#define S_RING_H           32
#define S_FLARE_U          64
#define S_FLARE_V          32
#define S_FLARE_W          32
#define S_FLARE_H          32
#define S_HOLD_U           96
#define S_HOLD_V           32
#define S_HOLD_W           16
#define S_HOLD_H           32
#define S_SPARK_U          112
#define S_SPARK_V          32
#define S_SPARK_W          8
#define S_SPARK_H          8
#define S_SPARK_N          2

/* Bewertungen (fertig eingefaerbt): Breite = echte Textbreite */
#define W_PERFEKT_U        0
#define W_PERFEKT_V        64
#define W_PERFEKT_W        86
#define W_PERFEKT_H        18
#define W_GUT_U            128
#define W_GUT_V            64
#define W_GUT_W            38
#define W_GUT_H            18
#define W_OK_U             0
#define W_OK_V             82
#define W_OK_W             26
#define W_OK_H             18
#define W_DANEBEN_U        128
#define W_DANEBEN_V        82
#define W_DANEBEN_W        86
#define W_DANEBEN_H        18

/* Combo-Ziffern, Combo-Schrift, Noten fuer das Ergebnis (S A B C D) */
#define S_BIGDIG_U         0
#define S_BIGDIG_V         100
#define S_BIGDIG_W         18
#define S_BIGDIG_H         24
#define S_BIGDIG_N         10
#define S_COMBO_U          184
#define S_COMBO_V          104
#define S_COMBO_W          60
#define S_COMBO_H          16
#define S_GRADE_U          0
#define S_GRADE_V          128
#define S_GRADE_W          48
#define S_GRADE_H          48
#define S_GRADE_N          5

/* Punkte-Ziffern, Sterne, Tasten-Symbole */
#define S_DIGIT_U          0
#define S_DIGIT_V          176
#define S_DIGIT_W          12
#define S_DIGIT_H          16
#define S_DIGIT_N          10
#define S_STAR_U           120
#define S_STAR_V           176
#define S_STAR_W           12
#define S_STAR_H           12
#define S_STAR_N           2
#define S_BTN_U            144
#define S_BTN_V            176
#define S_BTN_W            16
#define S_BTN_H            16
#define S_BTN_N            4
#define S_DPAD_U           208
#define S_DPAD_V           176
#define S_DPAD_W           12
#define S_DPAD_H           12
#define S_DPAD_N           4

#endif
