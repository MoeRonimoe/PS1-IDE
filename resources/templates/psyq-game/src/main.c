/*
 * STAR CATCHER - Spiel-Grundgeruest fuer die PlayStation (ps1lib, laeuft mit PSYQ und PSn00bSDK)
 *
 * Zeigt den typischen Aufbau eines Spiels:
 *   - Zustaende (Titel, Optionen, Credits, Spiel, Pause)
 *   - Menues mit ps1lib/menu (inkl. Optionswerten)
 *   - Sprites aus PNG-Dateien: Die IDE wandelt assets/*.png beim Bauen in TIM
 *     um, legt sie im VRAM ab und erzeugt build/gen/assets.h (ASSET_PLAYER ...)
 *   - Soundeffekte aus WAV-Dateien: werden beim Bauen zu VAG (SPU-ADPCM) und
 *     beim Start in den Soundspeicher geladen (ps1lib/sound)
 *   - Musik aus einer WAV-Datei: wird beim Bauen zu XA und liegt als MUSIC.XA auf
 *     der CD. ps1lib/music streamt sie waehrend des Spiels (nur mit CD-Image)
 *   - Intro-Video aus einer MP4-Datei: wird beim Bauen zu STR (INTRO.STR auf der CD)
 *     und beim Start mit ps1lib/video abgespielt (X oder START ueberspringt es)
 *   - Spielstand auf der Memory Card (ps1lib/card): Rekord und Optionen werden beim
 *     Start geladen und nach einem neuen Rekord oder geaenderten Optionen gespeichert
 *
 * Steuerung: Steuerkreuz bewegen, START = Pause, X = Auswahl, Kreis = zurueck
 */
#include <sys/types.h>

#include "ps1lib/gfx.h"
#include "ps1lib/pad.h"
#include "ps1lib/menu.h"
#include "ps1lib/sound.h"
#include "ps1lib/music.h"
#include "ps1lib/video.h"
#include "ps1lib/card.h"
#include "assets.h"

typedef enum { STATE_TITLE, STATE_OPTIONS, STATE_CREDITS, STATE_GAME, STATE_PAUSE, STATE_GAMEOVER } GameState;

#define MAX_STARS 10
#define GROUND_Y  208

typedef struct {
    int x, y, vy;
    int land;          /* Spielbild, in dem der Stern die Hoehe des Spielers erreicht */
    int active;
} Star;

static GameState  state = STATE_TITLE;
static GfxTexture texPlayer, texStar;
static SoundSample sndMove, sndSelect, sndCollect, sndGameOver, sndMiss;
static const XaTrack song = XATRACK_MUSIC;   /* aus assets.h: Datei, XA-File/-Channel, Laenge */
static const VideoFile intro = VIDEO_INTRO;  /* aus assets.h: Datei, Groesse, Anzahl Bilder     */

/* ---- Optionen ------------------------------------------------------------------ */
static int difficulty = 1;
static int speed      = 3;
static int soundOn    = 1;
static int musicOn    = 1;
static const char *const difficultyNames[] = { "EASY", "NORMAL", "HARD" };
static const char *const onOffNames[]      = { "OFF", "ON" };

/* ---- Menues --------------------------------------------------------------------- */
static const MenuItem titleItems[] = {
    { "START GAME" },
    { "OPTIONS" },
    { "CREDITS" },
};
static const MenuItem optionItems[] = {
    { "DIFFICULTY", &difficulty, 0, 2, difficultyNames },
    { "SPEED",      &speed,      1, 5, 0 },
    { "SOUND",      &soundOn,    0, 1, onOffNames },
    { "MUSIC",      &musicOn,    0, 1, onOffNames },
    { "BACK" },
};
static const MenuItem pauseItems[] = {
    { "RESUME" },
    { "QUIT TO TITLE" },
};
static Menu titleMenu, optionMenu, pauseMenu;
static int  titleStream, msgStream;

/* ---- Spielzustand --------------------------------------------------------------- */
static Star   stars[MAX_STARS];
static int    px, py;
static int    score, lives, best, spawnTimer, gameFrame;
static u_long seed = 0x1234567;

/* ---- Spielstand (Memory Card) ----------------------------------------------------- */
typedef struct {
    int    best;
    u_char difficulty, speed, soundOn, musicOn;
} SaveData;

/* Dateiname auf der Karte, Titel und Icon im Memory-Card-Menue der PlayStation */
static const CardSave saveFile = { "BESLES-99999STARCTCH", "STAR CATCHER", (u_long *)ASSET_STAR };
static int  savedBest;               /* Rekord, der zuletzt auf der Karte gelandet ist */
static int  savedOptions;            /* Optionen beim Betreten des Optionsmenues        */
static char cardText[40];            /* Meldung am unteren Bildrand                     */
static int  cardTextTimer;

/* Soundeffekt abspielen (wenn in den Optionen eingeschaltet) */
static void sfx(const SoundSample *s)
{
    if (soundOn) sound_fx(s, 0x3000);
}

/* Musik passend zur Option starten oder anhalten */
static void music_apply(void)
{
    if (musicOn && !music_playing()) music_play(&song, 1);
    if (!musicOn) music_stop();
}

/* Menue-Geraeusche: Cursor bewegt / Wert geaendert / Auswahl */
static int menu_input(Menu *m)
{
    int choice = menu_update(m);
    if (m->moved || m->changed) sfx(&sndMove);
    if (choice >= 0) sfx(&sndSelect);
    return choice;
}

/* ---- Memory Card -------------------------------------------------------------------- */
static void card_text(const char *text)
{
    int n = 0, pad, i = 0;
    while (text[n]) n++;
    pad = n < 36 ? (36 - n) / 2 : 0;        /* 36 Zeichen passen in die Zeile: zentrieren */
    while (i < pad) cardText[i++] = ' ';
    while (*text && i < (int)sizeof cardText - 1) cardText[i++] = *text++;
    cardText[i] = 0;
    cardTextTimer = 180;                     /* drei Sekunden */
}

/* Text sofort zeigen: Kartenzugriffe halten das Programm kurz an */
static void show_message(const char *text)
{
    int i;
    card_text(text);
    for (i = 0; i < 2; i++) {                /* zwei Bilder: Doppelpuffer */
        FntPrint(msgStream, "%s", cardText);
        gfx_frame_end();
    }
}

static int options_packed(void)
{
    return difficulty | (speed << 2) | (soundOn << 5) | (musicOn << 6);
}

static void save_game(void)
{
    SaveData d;
    int r;

    d.best       = best;
    d.difficulty = difficulty;
    d.speed      = speed;
    d.soundOn    = soundOn;
    d.musicOn    = musicOn;
    show_message("SAVING...");
    r = card_save(CARD_SLOT1, &saveFile, &d, sizeof d);
    if (r == CARD_OK) savedBest = best;
    card_text(r == CARD_OK ? "SAVED" : card_message(r));
}

static void load_game(void)
{
    SaveData d;
    int r;

    show_message("CHECKING MEMORY CARD...");
    card_init();
    r = card_load(CARD_SLOT1, &saveFile, &d, sizeof d);
    if (r == CARD_OK) {
        best       = d.best > 0 ? d.best : 0;
        difficulty = d.difficulty <= 2 ? d.difficulty : 1;
        speed      = d.speed >= 1 && d.speed <= 5 ? d.speed : 3;
        soundOn    = d.soundOn != 0;
        musicOn    = d.musicOn != 0;
        savedBest  = best;
        card_text("SAVE DATA LOADED");
    } else if (r == CARD_NOT_FOUND) {
        cardTextTimer = 0;                   /* erster Start: nichts zu melden */
    } else {
        card_text(card_message(r));          /* z. B. NO MEMORY CARD */
    }
}

static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % (u_long)n);
}

static void game_start(void)
{
    int i;
    px = (GFX_SCREEN_W - texPlayer.w) / 2;
    py = GROUND_Y - texPlayer.h;
    score = 0;
    lives = 3;
    spawnTimer = 30;
    gameFrame = 0;
    for (i = 0; i < MAX_STARS; i++) stars[i].active = 0;
    state = STATE_GAME;
}

/*
 * Fairness: der Spieler laeuft hoechstens (1 + speed) Pixel pro Bild. Ein neuer Stern darf nur
 * dort landen, wo man ihn von jeder anderen Landung aus rechtzeitig erreicht - sonst fallen ein
 * langsamer und ein schneller Stern gleichzeitig an beiden Bildschirmraendern und einer ist
 * sicher verloren.
 */
static int reachable(int x, int land)
{
    int i, dx, dt;
    int catchWidth = (texPlayer.w + texStar.w) / 2;   /* so weit daneben faengt man ihn noch */

    for (i = 0; i < MAX_STARS; i++) {
        const Star *s = &stars[i];
        if (!s->active) continue;
        dx = x - s->x;
        if (dx < 0) dx = -dx;
        dt = land - s->land;
        if (dt < 0) dt = -dt;
        if (dx > dt * (1 + speed) + catchWidth) return 0;
    }
    return 1;
}

/* gibt 1 zurueck, wenn ein Stern erzeugt wurde */
static int spawn_star(void)
{
    int i, tries, x, vy, land;

    for (i = 0; i < MAX_STARS && stars[i].active; i++) ;
    if (i == MAX_STARS) return 0;

    vy   = 1 + difficulty + rnd(2);
    land = gameFrame + (py + 6) / vy;          /* Start bei y = -Hoehe, gefangen ab py + 6 */
    for (tries = 0; tries < 8; tries++) {
        x = 8 + rnd(GFX_SCREEN_W - 16 - texStar.w);
        if (reachable(x, land)) {
            stars[i].active = 1;
            stars[i].x    = x;
            stars[i].y    = -texStar.h;
            stars[i].vy   = vy;
            stars[i].land = land;
            return 1;
        }
    }
    return 0;                                   /* kein fairer Platz: gleich nochmal versuchen */
}

static void game_update(void)
{
    int i, move = 1 + speed;

    if (pad_pressed(0, PADstart)) {
        sfx(&sndSelect);
        pauseMenu.cursor = 0;
        music_volume(0x1000);          /* Musik in der Pause leiser */
        state = STATE_PAUSE;
        return;
    }

    if (pad_held(0, PADLleft))  px -= move;
    if (pad_held(0, PADLright)) px += move;
    if (px < 0) px = 0;
    if (px > GFX_SCREEN_W - texPlayer.w) px = GFX_SCREEN_W - texPlayer.w;

    gameFrame++;
    if (--spawnTimer <= 0) {
        if (spawn_star()) spawnTimer = 45 - difficulty * 12 + rnd(20);
        else              spawnTimer = 4;
    }

    for (i = 0; i < MAX_STARS; i++) {
        Star *s = &stars[i];
        if (!s->active) continue;
        s->y += s->vy;

        /* Kollision: Rechteck gegen Rechteck */
        if (s->x + texStar.w > px + 4 && s->x < px + texPlayer.w - 4 &&
            s->y + texStar.h > py + 6 && s->y < py + texPlayer.h) {
            s->active = 0;
            score++;
            if (score > best) best = score;
            sfx(&sndCollect);
        } else if (s->y > GROUND_Y) {
            s->active = 0;
            if (--lives <= 0) {
                state = STATE_GAMEOVER;
                sfx(&sndGameOver);
                if (best > savedBest) save_game();   /* neuer Rekord */
                return;
            } else {
                sfx(&sndMiss);
            }
        }
    }
}

static void game_draw(void)
{
    int i;
    int bob = (gfx_frame_count() >> 3) & 1;   /* kleine Lauf-Animation */

    for (i = 0; i < MAX_STARS; i++) {
        if (stars[i].active) gfx_sprite(&texStar, stars[i].x, stars[i].y, 3);
    }
    gfx_sprite(&texPlayer, px, py - bob, 2);
    gfx_rect(0, GROUND_Y, GFX_SCREEN_W, GFX_SCREEN_H - GROUND_Y, 60, 40, 110, 10);

    FntPrint(gfx_text_debug(), "SCORE %d   LIVES %d   BEST %d\n", score, lives, best);
}

/* Hintergrund fuer Titel/Optionen: langsam fallende Sterne */
static void draw_background(void)
{
    int i, f = gfx_frame_count();
    for (i = 0; i < 12; i++) {
        int x = (i * 53 + 17) % (GFX_SCREEN_W - 16);
        int y = ((i * 37) + f / (1 + (i & 3))) % (GFX_SCREEN_H + 16) - 16;
        gfx_sprite(&texStar, x, y, 20);
    }
}

int main(void)
{
    int choice;

    gfx_init(0);                      /* 0 = NTSC, 1 = PAL */
    gfx_set_clear_color(18, 14, 44);
    pad_init();

    gfx_load_tim(ASSET_PLAYER, &texPlayer);
    gfx_load_tim(ASSET_STAR, &texStar);

    sound_init();
    sound_load_vag((u_char *)ASSET_MENU_MOVE, &sndMove);
    sound_load_vag((u_char *)ASSET_MENU_SELECT, &sndSelect);
    sound_load_vag((u_char *)ASSET_COLLECT, &sndCollect);
    sound_load_vag((u_char *)ASSET_GAMEOVER, &sndGameOver);
    sound_load_vag((u_char *)ASSET_LAND, &sndMiss);

    music_init();
    video_play(&intro, PADRdown | PADstart);   /* Intro, kehrt nach dem Video zurueck */

    titleStream = gfx_text_open(116, 56, 96, 16);
    msgStream   = gfx_text_open(16, 220, 288, 16);
    load_game();                               /* Rekord und Optionen von der Memory Card */
    music_apply();

    menu_init(&titleMenu,  "MAIN MENU", titleItems,  3, 104, 120, 112);
    menu_init(&optionMenu, "OPTIONS",   optionItems, 5,  64,  80, 192);
    menu_init(&pauseMenu,  "PAUSE",     pauseItems,  2,  96,  88, 128);

    while (1) {
        pad_update();

        switch (state) {
        case STATE_TITLE:
            choice = menu_input(&titleMenu);
            if (choice == 0) game_start();
            if (choice == 1) { optionMenu.cursor = 0; savedOptions = options_packed(); state = STATE_OPTIONS; }
            if (choice == 2) state = STATE_CREDITS;
            FntPrint(titleStream, "STAR CATCHER");
            menu_draw(&titleMenu);
            gfx_sprite(&texPlayer, 144, 72 + ((gfx_frame_count() >> 4) & 1), 5);
            draw_background();
            break;

        case STATE_OPTIONS:
            choice = menu_input(&optionMenu);
            if (optionMenu.changed) music_apply();
            if (choice == 4 || choice == MENU_BACK) {
                if (options_packed() != savedOptions) save_game();
                state = STATE_TITLE;
            }
            menu_draw(&optionMenu);
            draw_background();
            break;

        case STATE_CREDITS:
            FntPrint(gfx_text_debug(), "\n\n\n      STAR CATCHER\n\n");
            FntPrint(gfx_text_debug(), "  MADE WITH PS1 IDE\n\n");
            FntPrint(gfx_text_debug(), "  CHANGE ME IN src/main.c\n\n\n");
            FntPrint(gfx_text_debug(), "  PRESS ANY BUTTON\n");
            if (pad_pressed(0, PADRdown | PADRright | PADRup | PADRleft | PADstart)) {
                sfx(&sndSelect);
                state = STATE_TITLE;
            }
            draw_background();
            break;

        case STATE_GAME:
            game_update();
            game_draw();
            break;

        case STATE_GAMEOVER:
            game_draw();                       /* schreibt die Punktezeile */
            FntPrint(gfx_text_debug(), "\n\n\n\n\n          GAME OVER\n\n");
            FntPrint(gfx_text_debug(), "       PRESS X TO CONTINUE\n");
            gfx_rect_alpha(56, 56, 208, 40, 0, 0, 0, 1);
            if (pad_pressed(0, PADRdown | PADstart)) {
                sfx(&sndSelect);
                titleMenu.cursor = 0;
                state = STATE_TITLE;
            }
            break;

        case STATE_PAUSE:
            choice = menu_input(&pauseMenu);
            if (choice >= 0 || choice == MENU_BACK) music_volume(0x3fff);
            if (choice == 0 || choice == MENU_BACK) state = STATE_GAME;
            if (choice == 1) { titleMenu.cursor = 0; state = STATE_TITLE; }
            menu_draw(&pauseMenu);
            game_draw();
            break;
        }

        if (cardTextTimer > 0 && state != STATE_GAME) {
            cardTextTimer--;
            FntPrint(msgStream, "%s", cardText);
        }
        music_update();                       /* Ende des Stuecks erkennen, von vorn beginnen */
        gfx_frame_end();
    }
    return 0;
}
