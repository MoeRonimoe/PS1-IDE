/* world.h - erzeugt von tools/gen-assets/quest-world.js, nicht von Hand aendern:
 * Karten, Figuren, Gegenstaende, Auftraege und Skripte von BRUECKENSCHLAG.
 * Umlaute wie in DIN 66003: { = ae, | = oe, } = ue, [ = Ae, \ = Oe, ] = Ue, ~ = ss */

#define QW_MAPS 8
#define QW_FLAGS 22
#define QW_ITEMS 31
#define QW_QUESTS 8
#define QW_NPCS 23
#define QW_SPEAKERS 24
#define QW_SCRIPTS 43
#define QW_START_MAP 0
#define QW_START_X 3
#define QW_START_Y 16
#define QW_START_DIR 1
#define QW_SOUNDS 8
#define QW_MUSIC 7

/* Breite der Zeichen 32..127 in Pixeln (ohne Abstand) */
static const u_char fontW[96] = {
    2, 1, 3, 4, 5, 5, 5, 1, 2, 2, 3, 3, 1, 3, 1, 3,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 1, 1, 3, 3, 3, 4,
    5, 5, 5, 5, 5, 4, 4, 5, 5, 3, 4, 5, 4, 5, 5, 5,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 4,
    5, 4, 4, 4, 4, 4, 3, 4, 4, 1, 2, 4, 2, 5, 4, 4,
    4, 4, 3, 4, 3, 4, 5, 5, 5, 4, 4, 4, 4, 4, 4, 0,
};

/* Merker (Flags), gespeichert als Bits */
#define F_STEG 0
#define F_BRUECKE 1
#define F_MINKA_DAHEIM 2
#define F_ALWINE_DABEI 3
#define F_EICHE_GERETTET 4
#define F_MINKA_GEFUNDEN 5
#define F_WENDELIN_DA 6
#define F_STROLCH_DAHEIM 7
#define F_BACH 8
#define F_FIPS_DABEI 9
#define F_MOOR_GESEHEN 10
#define F_STROLCH_GEFUNDEN 11
#define F_MONDKRAUT 12
#define F_MOORWICHT_BESIEGT 13
#define F_TRUHE_EICHWALD_16_3 14
#define F_TRUHE_EICHWALD_40_6 15
#define F_TRUHE_EICHWALD_4_31 16
#define F_TRUHE_EICHWALD_39_35 17
#define F_TRUHE_MOOR_16_3 18
#define F_TRUHE_MOOR_3_14 19
#define F_TRUHE_MOOR_40_34 20
#define F_TRUHE_MOOR_26_36 21

/* Gegenstaende */
enum { IT_HEILTRANK, IT_HONIGTEE, IT_WEGERICH, IT_RIECHSALZ, IT_BROTZEIT, IT_GLUTKIESEL, IT_HAMMER, IT_BREITBEIL, IT_BUNDAXT, IT_HASELSTAB, IT_EICHENSTAB, IT_MISTELSTAB, IT_ASTSCHLEUDER, IT_LEDERSCHLEUDER, IT_ESCHENSCHLEUDER, IT_KLUFT, IT_KRAEUTERKLEID, IT_LEDERHOSE, IT_LODENJACKE, IT_LEDERWESTE, IT_FILZMANTEL, IT_EICHELKETTE, IT_WOLFSZAHN, IT_BERNSTEIN, IT_GLOECKCHEN, IT_KLEEBLATT, IT_BRIEF, IT_ANTWORT, IT_HOLZKOHLE, IT_NAEGEL, IT_BALKEN };
static const ItemDef items[31] = {
    { "Heiltrank", "Heilt 80 LP bei einer Person.", 12, IK_USE, 0, SK_TRANK, 0, 0, 0, 0, 7 },
    { "Honigtee", "Gibt einer Person 30 KP zur}ck.", 24, IK_USE, 0, SK_TEE, 0, 0, 0, 0, 7 },
    { "Wegerich", "Heilt Gift und 40 LP bei einer Person.", 8, IK_USE, 0, SK_WEGERICH, 0, 0, 0, 0, 7 },
    { "Riechsalz", "Weckt eine ohnm{chtige Person mit halben LP wieder auf.", 40, IK_USE, 0, SK_RIECHSALZ, 0, 0, 0, 0, 7 },
    { "Brotzeit", "Brot, K{se und Most: heilt 60 LP bei der ganzen Gruppe.", 60, IK_USE, 0, SK_BROTZEIT, 0, 0, 0, 0, 7 },
    { "Glutstein", "Ein gl}hender Stein zum Werfen: Feuer auf einen Gegner.", 30, IK_USE, 0, SK_GLUTSTEIN, 0, 0, 0, 0, 7 },
    { "Zimmermannshammer", "Greta hat ihn seit der Lehre.", 0, IK_EQUIP, 0, -1, 8, 0, 0, 0, 1 },
    { "Breitbeil", "Schwer und scharf, zum Behauen von Balken.", 120, IK_EQUIP, 0, -1, 15, 0, 0, 0, 1 },
    { "Bundaxt", "Die Axt der Meister. Trifft hart.", 340, IK_EQUIP, 0, -1, 24, 0, 0, -1, 1 },
    { "Haselstab", "Alwines Wanderstab aus Haselholz.", 0, IK_EQUIP, 0, -1, 4, 0, 4, 0, 2 },
    { "Eichenstab", "Kr{ftiger Stab, in dem noch der Wald fl}stert.", 150, IK_EQUIP, 0, -1, 8, 0, 10, 0, 2 },
    { "Mistelstab", "Mit einem Mistelzweig gekr|nt. St{rkt Kr{uterkunde.", 360, IK_EQUIP, 0, -1, 11, 0, 18, 0, 2 },
    { "Astschleuder", "Selbst geschnitzt, aus einer Astgabel.", 0, IK_EQUIP, 0, -1, 7, 0, 0, 0, 4 },
    { "Lederschleuder", "Mit Lederband, schie~t weit und genau.", 140, IK_EQUIP, 0, -1, 13, 0, 0, 0, 4 },
    { "Eschenschleuder", "Leicht und z{h. Fips wird noch schneller.", 330, IK_EQUIP, 0, -1, 20, 0, 0, 2, 4 },
    { "Zimmermannskluft", "Schwarzer Cord mit Perlmuttkn|pfen.", 0, IK_EQUIP, 1, -1, 0, 6, 0, 0, 1 },
    { "Kr{uterkleid", "Gr}nes Leinen mit vielen Taschen.", 0, IK_EQUIP, 1, -1, 0, 4, 0, 0, 2 },
    { "Lederhose", "Unverw}stlich. Fips hat sie vom gro~en Bruder.", 0, IK_EQUIP, 1, -1, 0, 4, 0, 0, 4 },
    { "Lodenjacke", "Warm und wasserdicht.", 90, IK_EQUIP, 1, -1, 0, 10, 0, 0, 7 },
    { "Lederweste", "Dickes Rindsleder, h{lt manchen Hieb ab.", 220, IK_EQUIP, 1, -1, 0, 16, 0, 0, 7 },
    { "Filzmantel", "Dicker Filz, gegen Hauer, Krallen und K{lte.", 420, IK_EQUIP, 1, -1, 0, 24, 0, 0, 7 },
    { "Eichelkette", "Eicheln an einer Schnur. Sch}tzt ein wenig.", 100, IK_EQUIP, 2, -1, 0, 4, 4, 0, 7 },
    { "Wolfszahn", "An einem Lederband. Macht mutig.", 260, IK_EQUIP, 2, -1, 6, 0, 0, 0, 7 },
    { "Bernstein", "Warm wie ein Sonnenstrahl. St{rkt Kr{uter und Kniffe.", 260, IK_EQUIP, 2, -1, 0, 0, 8, 0, 7 },
    { "Katzengl|ckchen", "Von Minka. Wer es tr{gt, ist flink.", 0, IK_EQUIP, 2, -1, 0, 0, 0, 5, 7 },
    { "Gl}cksklee", "Vierbl{ttrig und gepresst. Von Lene.", 0, IK_EQUIP, 2, -1, 0, 3, 3, 3, 7 },
    { "Lenes Brief", "Versiegelt, an Jakob in Birkenfeld.", 0, IK_KEY, 0, -1, 0, 0, 0, 0, 7 },
    { "Jakobs Antwort", "Ein Brief an Lene. Er duftet nach Mehl.", 0, IK_KEY, 0, -1, 0, 0, 0, 0, 7 },
    { "Holzkohle", "Ein Sack Holzkohle vom K|hler Veit, f}r Korbinian.", 0, IK_KEY, 0, -1, 0, 0, 0, 0, 7 },
    { "N{gel", "Zweihundert geschmiedete N{gel f}r den Steg.", 0, IK_KEY, 0, -1, 0, 0, 0, 0, 7 },
    { "Eichenbalken", "Tote [ste der Alten Eiche, kerngesund und hart.", 0, IK_KEY, 0, -1, 0, 0, 0, 0, 7 },
};

/* Laeden: was es zu kaufen gibt */
enum { SHOP_LADEN, SHOP_SCHMIEDE, SHOP_KRUG, SHOP_KRUG2 };
static const ShopDef shops[4] = {
    { "Hannes Kramladen", 7, { IT_HEILTRANK, IT_WEGERICH, IT_HONIGTEE, IT_RIECHSALZ, IT_BROTZEIT, IT_LODENJACKE, IT_EICHELKETTE } },
    { "Schmiede", 5, { IT_BREITBEIL, IT_EICHENSTAB, IT_LEDERSCHLEUDER, IT_LEDERWESTE, IT_GLUTKIESEL } },
    { "Birkenkrug", 8, { IT_HEILTRANK, IT_WEGERICH, IT_HONIGTEE, IT_RIECHSALZ, IT_BROTZEIT, IT_BUNDAXT, IT_MISTELSTAB, IT_ESCHENSCHLEUDER } },
    { "Ottokars Truhe", 4, { IT_FILZMANTEL, IT_WOLFSZAHN, IT_BERNSTEIN, IT_GLUTKIESEL } },
};

/* Gegnergruppen (MK_... aus main.c) */
enum { FO_W1, FO_W2, FO_W3, FO_W4, FO_W5, FO_VEIT, FO_BOSS1, FO_M1, FO_M2, FO_M3, FO_M4, FO_M5, FO_STROLCH, FO_BOSS2 };
static const Formation forms[14] = {
    { { MK_FRISCHLING, MK_FRISCHLING, -1, -1 }, AR_WALD, 0 },
    { { MK_KRAEHE, MK_FRISCHLING, MK_KRAEHE, -1 }, AR_WALD, 0 },
    { { MK_BORKENKAEFER, MK_KRAEHE, -1, -1 }, AR_WALD, 0 },
    { { MK_FRISCHLING, MK_KEILER, -1, -1 }, AR_WALD, 0 },
    { { MK_BORKENKAEFER, MK_FRISCHLING, MK_BORKENKAEFER, -1 }, AR_WALD, 0 },
    { { MK_FRISCHLING, MK_KEILER, MK_FRISCHLING, -1 }, AR_WALD, 0 },
    { { MK_BORKENKAEFER, MK_BORKENFUERST, MK_BORKENKAEFER, -1 }, AR_EICHE, 1 },
    { { MK_IRRWISCH, MK_SCHLAMMLING, -1, -1 }, AR_MOOR, 0 },
    { { MK_MOORKROETE, MK_KRAEHE, MK_KRAEHE, -1 }, AR_MOOR, 0 },
    { { MK_SCHLAMMLING, MK_IRRWISCH, MK_SCHLAMMLING, -1 }, AR_MOOR, 0 },
    { { MK_MOORKROETE, MK_IRRWISCH, MK_MOORKROETE, -1 }, AR_MOOR, 0 },
    { { MK_KEILER, MK_SCHLAMMLING, MK_IRRWISCH, -1 }, AR_MOOR, 0 },
    { { MK_SCHLAMMLING, MK_MOORKROETE, MK_SCHLAMMLING, -1 }, AR_MOOR, 0 },
    { { MK_IRRWISCH, MK_MOORWICHT, MK_IRRWISCH, -1 }, AR_DAMM, 1 },
};

/* Sprecher: Name und Bild in bilder.png (-1 = keins) */
static const Speaker speakers[24] = {
    { "Greta", 0 },
    { "Alwine", 1 },
    { "Fips", 2 },
    { "Anselm", 3 },
    { "Rosa", 4 },
    { "Korbinian", 5 },
    { "Hanne", 6 },
    { "Lene", 7 },
    { "Veit", 8 },
    { "Wendelin", 9 },
    { "Jakob", 10 },
    { "Marthe", 11 },
    { "Dorle", 12 },
    { "Ottokar", 13 },
    { "Moorwicht", 14 },
    { "Strolch", 15 },
    { "Sepp", -1 },
    { "Liese", -1 },
    { "Toni", -1 },
    { "Alois", -1 },
    { "Hias", -1 },
    { "Vroni", -1 },
    { "Bertl", -1 },
    { "Minka", -1 },
};

/* Figuren: Sprecher, Mesh (M_...), Koerperbau (FB_...), Haltung, Skript */
enum { NPC_ANSELM, NPC_ROSA, NPC_KORBINIAN, NPC_HANNE, NPC_LENE, NPC_VEIT, NPC_WENDELIN, NPC_JAKOB, NPC_MARTHE, NPC_DORLE, NPC_OTTOKAR, NPC_ALWINE, NPC_FIPS, NPC_MOORWICHT, NPC_SEPP, NPC_LIESE, NPC_TONI, NPC_ALOIS, NPC_HIAS, NPC_VRONI, NPC_BERTL, NPC_STROLCH, NPC_MINKA };
static const NpcDef npcs[23] = {
    { 3, M_ANSELM, FB_DICK, 0, 1 },
    { 4, M_ROSA, FB_FRAU, 0, 7 },
    { 5, M_KORBINIAN, FB_DICK, 1, 9 },
    { 6, M_HANNE, FB_FRAU, 0, 10 },
    { 7, M_LENE, FB_FRAU, 0, 3 },
    { 8, M_VEIT, FB_MANN, 0, 18 },
    { 9, M_WENDELIN, FB_MANN, 0, 24 },
    { 10, M_JAKOB, FB_MANN, 0, 25 },
    { 11, M_MARTHE, FB_FRAU, 1, 29 },
    { 12, M_DORLE, FB_FRAU, 0, 26 },
    { 13, M_OTTOKAR, FB_DICK, 0, 31 },
    { 1, M_ALWINE, FB_FRAU, 1, 20 },
    { 2, M_FIPS, FB_KIND, 0, 27 },
    { 14, M_MOORWICHT, FB_WICHT, 0, 42 },
    { 16, M_KNECHT, FB_MANN, 0, 4 },
    { 17, M_MAGD, FB_FRAU, 0, 5 },
    { 18, M_BUB, FB_KIND, 0, 6 },
    { 19, M_KNECHT, FB_MANN, 0, 8 },
    { 20, M_KNECHT, FB_MANN, 1, 30 },
    { 21, M_MAGD, FB_FRAU, 0, 32 },
    { 22, M_BUB, FB_KIND, 0, 33 },
    { 15, M_STROLCH, FB_TIER, 0, 28 },
    { 23, M_MINKA, FB_TIER, 0, 23 },
};

/* Auftraege im Wanderbuch: Name, Anzahl Schritte, erster Text in questText */
enum { Q_STEG, Q_NAEGEL, Q_BALKEN, Q_BACH, Q_BRUECKE, Q_MINKA, Q_BRIEF, Q_MONDKRAUT };
static const QuestDef quests[8] = {
    { "Ein Steg }ber die Lind", 2, 0 },
    { "N{gel vom Schmied", 4, 2 },
    { "Eichenbalken", 3, 6 },
    { "Der trockene Bach", 6, 9 },
    { "Die neue Br}cke", 2, 15 },
    { "Hannes Katze", 3, 17 },
    { "Ein Brief nach Birkenfeld", 3, 20 },
    { "Mondkraut", 2, 23 },
};
static const u_short questText[25] = { 183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207 };

/* Karten: Felder als Text (Zeile fuer Zeile), Dinge darauf */
static const char map0Tiles[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~;...WW"
    "WW.HHHHHH...........HHHHHH...;~~~~;...WW"
    "WW.HHHHHHP..HHHHH.T.HHHHHH.T.;~~~~;.A.WW"
    "WW.HHHHHH.,.HHHHH...HHHHHH..,;~~~~;...WW"
    "WW.HHHHHH...HHHHH...HHHHHH...;~~~~;...WW"
    "WW.HHHDHH...HHDHHK..HHDHHH...;~~~~;...WW"
    "WW....:..,T...:.,.....:...N..;~~~~;...WW"
    "WWP...:.FF....:.......:....P.;~~~~;..TWW"
    "WW.,..::::::..:....,..:,.....;~~~~;...WW"
    "WW.........:=========L.....,.;~~~~;...WW"
    "WWT........=========U=...,...;~~~~;...WW"
    "WW.,.....B.===========.,...B.;~~~~;...WW"
    "WW.X.......===========.......;~~~~;.B.WW"
    "....,......====XXX====.......;~~~~;...WW"
    ":::::::::::====X.X====:::::::;~~~~;:..WW"
    ".....:.....====XXX====.......;RRRR;:..WW"
    "WW...:...,.===========....,..;~~~~;:..WW"
    "WW...:.....==N=====N==:::::..;~~~~;:..:W"
    "WWT,.:.,...L=========L...,:..;~~~~;:::::"
    "WW...:...P...:.......:..P.:..;~~~~;:..:W"
    "WW.HHDHH.....:...,...:.,..:.,;~~~~;:X.WW"
    "WW.HHHHH.,...:.......:,..K:..;~~~~;:..WW"
    "WW.HHHHH,..HHDHH.T.HHDHHH.:::;~~~~;:..WW"
    "WW,HHHHH.,.HHHHH..,HHHHHH....;~~~~;...WW"
    "WW.....,...HHHHH..,HHHHHH....;~~~~;...WW"
    "WW|||||.||||HHHH...HHHHHH.T..;~~~~;.T.WW"
    "WW|,,,,,,,,|.......HHHHHH.,..;~~~~;...WW"
    "WW|,,,,,,,,|..,,Y,,,,,,,,,,,B;~~~~;..AWW"
    "WW|,,,,,,,,|..,,,,,,,,,,,Y,,.;~~~~;...WW"
    "WW|,,,,,,,,|..,,,,,,,,,,,,,,.;~~~~;...WW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWW;~~~~WWWWWW"
    ;
static const QObj map0Objs[77] = {
    { OB_PROP, 9, 4, 0, 0, M_OBSTBAUM, -20, -14 },
    { OB_PROP, 18, 4, 3, 0, M_WALDBAUM, -13, 28 },
    { OB_PROP, 27, 4, 3, 0, M_WALDBAUM, -5, 15 },
    { OB_PROP, 36, 4, 2, 0, M_WALDTANNE, -17, -14 },
    { OB_DOOR, 6, 7, 2, 0, 1, 2054, 0 },
    { OB_DOOR, 14, 7, 2, 0, 2, 1541, 0 },
    { OB_PROP, 17, 7, 1, 0, M_KISTENSTAPEL, -8, -14 },
    { OB_DOOR, 22, 7, 2, 0, -2, 12, 0 },
    { OB_PROP, 10, 8, 1, 0, M_WALDBAUM, -79, -32 },
    { OB_PROP, 26, 8, 0, 0, M_DORFBANK, 0, 0 },
    { OB_PROP, 2, 9, 3, 0, M_OBSTBAUM, -49, -48 },
    { OB_PROP, 8, 9, 0, 0, M_BIERFASS, -8, 3 },
    { OB_PROP, 9, 9, 0, 0, M_BIERFASS, -28, -34 },
    { OB_PROP, 27, 9, 1, 0, M_OBSTBAUM, -37, -27 },
    { OB_PROP, 37, 9, 1, 0, M_WALDBAUM, 4, 20 },
    { OB_PROP, 21, 11, 3, 0, M_DORFLATERNE, 0, 0 },
    { OB_PROP, 2, 12, 3, 0, M_WALDBAUM, 0, 5 },
    { OB_PROP, 20, 12, 3, 0, M_ZIEHBRUNNEN, 0, 0 },
    { OB_PROP, 9, 13, 1, 0, M_HASEL, -79, -30 },
    { OB_NPC, 19, 13, 2, 0, 15, 5, 2 },
    { OB_PROP, 27, 13, 3, 0, M_HASEL, -85, -55 },
    { OB_NPC, 28, 13, 1, 0, 14, 4, 0 },
    { OB_SHRINE, 3, 14, 1, 0, M_BILDSTOCK, 17, 0 },
    { OB_PROP, 36, 14, 2, 0, M_HASEL, -58, -81 },
    { OB_NPC, 27, 15, 1, 7, 0, 2, 0 },
    { OB_PROP, 30, 15, 0, 2, M_GELAENDER, 0, -58 },
    { OB_PROP, 31, 15, 0, 2, M_GELAENDER, 0, -58 },
    { OB_PROP, 32, 15, 0, 2, M_GELAENDER, 0, -58 },
    { OB_PROP, 33, 15, 0, 2, M_GELAENDER, 0, -58 },
    { OB_WARP, 0, 16, 1, 0, 4, 5162, 3 },
    { OB_PROP, 16, 16, 2, 0, M_LINDE, 0, 0 },
    { OB_ALT, 30, 16, 0, 2, 126, 95, 0 },
    { OB_PROP, 31, 16, 2, -2, M_PFEILERSTUMPF, 0, 0 },
    { OB_ALT, 31, 16, 0, 2, 126, 95, 0 },
    { OB_PROP, 32, 16, 2, -2, M_PFEILERSTUMPF, 0, 0 },
    { OB_ALT, 32, 16, 0, 2, 126, 95, 0 },
    { OB_ALT, 33, 16, 0, 2, 126, 95, 0 },
    { OB_NPC, 27, 17, 1, 7, 6, 2, 0 },
    { OB_PROP, 30, 17, 3, 0, M_BAUMSTUMPF, -30, -36 },
    { OB_PROP, 31, 17, 2, 0, M_BAUMSTUMPF, -5, 18 },
    { OB_PROP, 32, 17, 2, 0, M_BAUMSTUMPF, -38, -64 },
    { OB_PROP, 33, 17, 3, 0, M_BAUMSTUMPF, 15, 24 },
    { OB_NPC, 18, 18, 3, -7, 0, 1, 0 },
    { OB_PROP, 13, 19, 0, 0, M_DORFBANK, 0, 0 },
    { OB_PROP, 19, 19, 2, 0, M_DORFBANK, 0, 0 },
    { OB_PROP, 2, 20, 0, 0, M_WALDBAUM, 19, -20 },
    { OB_PROP, 11, 20, 3, 0, M_DORFLATERNE, 0, 0 },
    { OB_NPC, 14, 20, 2, 0, 16, 6, 3 },
    { OB_PROP, 21, 20, 1, 0, M_DORFLATERNE, 0, 0 },
    { OB_WARP, 39, 20, 3, 0, 5, 5121, 1 },
    { OB_PROP, 9, 21, 1, 0, M_OBSTBAUM, -33, -46 },
    { OB_PROP, 24, 21, 1, 0, M_OBSTBAUM, 15, 6 },
    { OB_DOOR, 5, 22, 0, 0, 3, 1541, 0 },
    { OB_NPC, 13, 22, 2, 0, 4, 3, 0 },
    { OB_PROP, 36, 22, 3, 0, M_WEGWEISER, 0, 0 },
    { OB_LOOK, 36, 22, 2, 0, 16, 16, 0 },
    { OB_PROP, 25, 23, 0, 0, M_KISTENSTAPEL, -3, -7 },
    { OB_DOOR, 13, 24, 0, 0, -2, 13, 0 },
    { OB_PROP, 17, 24, 0, 0, M_WALDBAUM, 12, -14 },
    { OB_DOOR, 21, 24, 0, 0, -2, 14, 0 },
    { OB_LOOK, 30, 24, 2, -1, 15, 15, 0 },
    { OB_ALT, 30, 24, 0, 1, 126, 95, 0 },
    { OB_PROP, 31, 24, 2, 1, M_STEGPFOSTEN, 0, -56 },
    { OB_ALT, 31, 24, 0, 1, 126, 95, 0 },
    { OB_PROP, 32, 24, 2, 1, M_STEGPFOSTEN, 0, -56 },
    { OB_ALT, 32, 24, 0, 1, 126, 95, 0 },
    { OB_PROP, 33, 24, 2, 1, M_STEGPFOSTEN, 0, -56 },
    { OB_ALT, 33, 24, 0, 1, 126, 95, 0 },
    { OB_PROP, 26, 27, 3, 0, M_WALDBAUM, -68, -49 },
    { OB_PROP, 36, 27, 0, 0, M_WALDBAUM, -14, -14 },
    { OB_CRITTER, 4, 29, 2, 0, M_HUHN, 2, 0 },
    { OB_CRITTER, 6, 29, 2, 0, M_HUHN, 2, 0 },
    { OB_PROP, 16, 29, 1, 0, M_WEISSBIRKE, 13, 15 },
    { OB_PROP, 28, 29, 1, 0, M_HASEL, -5, 3 },
    { OB_PROP, 37, 29, 0, 0, M_WALDTANNE, -44, -41 },
    { OB_CRITTER, 8, 30, 2, 0, M_HENNE, 2, 0 },
    { OB_PROP, 25, 30, 3, 0, M_WEISSBIRKE, -41, -49 },
};
static const char map1Tiles[] =
    "############"
    "#FF___X__XX#"
    "#_XXXX_____#"
    "#__________#"
    "#_XXX______#"
    "#__________#"
    "#_____XXX__#"
    "#__________#"
    "#__________#"
    "######_#####"
    ;
static const QObj map1Objs[14] = {
    { OB_PROP, 1, 1, 2, 0, M_BIERFASS, -1, 0 },
    { OB_PROP, 2, 1, 0, 0, M_BIERFASS, -15, -23 },
    { OB_NPC, 4, 1, 2, 0, 1, 7, 0 },
    { OB_PROP, 6, 1, 2, 0, M_KAMIN, 0, 0 },
    { OB_PROP, 9, 1, 2, 0, M_REGAL, 64, 0 },
    { OB_PROP, 3, 2, 2, 0, M_TRESEN, 64, 0 },
    { OB_PROP, 2, 4, 1, 0, M_HOCKER, 0, 0 },
    { OB_PROP, 3, 4, 2, 0, M_WIRTSTISCH, 0, 0 },
    { OB_PROP, 4, 4, 1, 0, M_HOCKER, 0, 0 },
    { OB_NPC, 10, 4, 3, 0, 17, 8, 0 },
    { OB_PROP, 6, 6, 1, 0, M_HOCKER, 0, 0 },
    { OB_PROP, 7, 6, 2, 0, M_WIRTSTISCH, 0, 0 },
    { OB_PROP, 8, 6, 1, 0, M_HOCKER, 0, 0 },
    { OB_WARP, 6, 9, 0, 0, 0, 2054, 2 },
};
static const char map2Tiles[] =
    "##########"
    "#XXX___XX#"
    "#XXX_____#"
    "#___X____#"
    "#________#"
    "#K______F#"
    "#________#"
    "#####_####"
    ;
static const QObj map2Objs[7] = {
    { OB_PROP, 2, 1, 2, 0, M_ESSE, 0, 0 },
    { OB_PROP, 7, 1, 2, 0, M_REGAL, 64, 0 },
    { OB_NPC, 5, 2, 2, 0, 2, 9, 0 },
    { OB_PROP, 4, 3, 1, 0, M_AMBOSS, 0, 0 },
    { OB_PROP, 1, 5, 0, 0, M_KISTENSTAPEL, 1, -6 },
    { OB_PROP, 8, 5, 2, 0, M_BIERFASS, -35, -16 },
    { OB_WARP, 5, 7, 0, 0, 0, 2062, 2 },
};
static const char map3Tiles[] =
    "##########"
    "#XX____XX#"
    "#__XXXX__#"
    "#________#"
    "#________#"
    "#F______K#"
    "#________#"
    "#####_####"
    ;
static const QObj map3Objs[8] = {
    { OB_PROP, 1, 1, 2, 0, M_REGAL, 64, 0 },
    { OB_NPC, 5, 1, 2, 0, 3, 10, 0 },
    { OB_PROP, 7, 1, 2, 0, M_REGAL, 64, 0 },
    { OB_PROP, 4, 2, 2, 0, M_TRESEN, 64, 0 },
    { OB_NPC, 7, 4, 3, 3, 22, 11, 0 },
    { OB_PROP, 1, 5, 0, 0, M_BIERFASS, -9, -6 },
    { OB_PROP, 8, 5, 2, 0, M_KISTENSTAPEL, -10, -9 },
    { OB_WARP, 5, 7, 0, 0, 0, 5381, 0 },
};
static const char map4Tiles[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWWWWWWWWBTWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWBAWWB.....WWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWA..B,.....B..X..WTBWWWATAWWWWWWWWWATWWBTW"
    "WWWW.,,,,,,........W........,,,....W.......W"
    "WWWW,,,,,,,,.......W....,HHHHH,,,..WT......W"
    "WWWW.,,,,,,,,..BWWWW.R,,,HHHHH,,,,.T....X..W"
    "WWWAR,,,,,,:...BWWWW.,,,,HHDHH,,,,.BO......W"
    "WWWT..,,,,,,...WWWWW.,,,,,,,,,,,,,.T....,..W"
    "WWWW.B..,......BBTBW.,,,.\"\":\"\".,,..A....B..W"
    "WWWWWWWWTW:::::::::T.B,,,,,.,,,,,,.WWW:TWWWW"
    "WWWWWWWWWWBBWTTWWW:W.RX.,,,,,,,,...BWB:WWWWW"
    "WWWWWWWWWWWWWWWWWW:T....,,,......BOWWT:TWWWW"
    "WWWWWWWWWWWWWWWWWW:W...............WWW:AWWWW"
    "WWWWWBWTAWAWWTBTWW:WTTWTWTTTWW,TBTWWWW:TWWWW"
    "WWWWA...........WW:AWWWWWWWWWW:AWTTWTW:WWWWW"
    "WWWWT...........WW:WWWWWWWWWWW:...,.,,:R...W"
    "WWWWW...........AB:WWWWWWWWWWW:.,,,,,,,,,..W"
    "WWWWW....T......BW:WWWWWWWWWWW:,,,,,,,,,,..W"
    "WWWWW..O.XXX....WW:ATTWWWWWWTA:,,,,,,,,,,,::"
    "WWWWA....X.X....::::::::::::::::::::::::::::"
    "WWWWA....XXX....WWWW:BWBWAWWWW:,,,,,,,,,,,::"
    "WWWWT......BX...WWWW:WWWWWWWWW:,,,,,,,,,,,.W"
    "WWWWW..BK.......BWWW:TWWWWWWWW:...,,,,,,...W"
    "WWWWA.B....RT...WWWW:BWWWWWWWW:.....,.:R...W"
    "WWWWT......TR...WWWT:WWWWWWWWW:BWWWWTT:WWWWW"
    "WWWWWWAWWWAWTWBWWWWW:WWWTWWWAA:AWAWWWW:AWWWW"
    "WWWBABTABWWWWWWWT...:...,.,,...R....WW:WWWWW"
    "WWB.......TWWWWWA..T:,,,,,,,,,,,....BW:TWWWW"
    "WWW..BR....WWTWWW...:,,,,,,,,,,,,,..WW:WWWWW"
    "WWB...,....::::::::::,,,,,,,,,,,,,,.TW:WWWWW"
    "WWW.XT.....WWABWW.,,,,XXXXXXX,,,,,,BWW:BWWWW"
    "WWW...B....WWWWWW.,,,,XXX,XXX,,,,,.......BWW"
    "WWW...B....WWWWWT,,,,,XXXXXXX,,,,,........WW"
    "WWW..B.....TWWWWT.,,,,,,,,,,,,,,,,B.T.....WW"
    "WWA..B.....WWWWWT..,,,,,,,,,,,,,,,.....X..WW"
    "WWWAWAWAWWWWWWWWB...,.,,,,,,,,,,,.....B...WW"
    "WWWWWWWWWWWWWWWWT...................WWAWWTWW"
    "WWWWWWWWWWWWWWWWWBWWWWWTAWWWWTWWWWAWWWWWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    ;
static const QObj map4Objs[204] = {
    { OB_PROP, 16, 1, 1, 0, M_HASEL, 13, -14 },
    { OB_PROP, 17, 1, 2, 0, M_WALDBAUM, -76, -65 },
    { OB_PROP, 9, 2, 1, 0, M_HASEL, -20, -21 },
    { OB_PROP, 10, 2, 0, 0, M_WALDTANNE, -27, -2 },
    { OB_PROP, 13, 2, 1, 0, M_HASEL, -46, -79 },
    { OB_PROP, 3, 3, 2, 0, M_WALDTANNE, -62, -30 },
    { OB_PROP, 6, 3, 1, 0, M_HASEL, -8, -7 },
    { OB_PROP, 13, 3, 0, 0, M_HASEL, 10, 20 },
    { OB_CHEST, 16, 3, 2, 0, 3, 2, 14 },
    { OB_PROP, 20, 3, 0, 0, M_WALDBAUM, -33, -72 },
    { OB_PROP, 21, 3, 1, 0, M_HASEL, 7, 1 },
    { OB_PROP, 25, 3, 1, 0, M_WALDTANNE, -67, -73 },
    { OB_PROP, 26, 3, 3, 0, M_WALDBAUM, -78, -61 },
    { OB_PROP, 27, 3, 0, 0, M_WALDTANNE, -26, 27 },
    { OB_PROP, 37, 3, 2, 0, M_WALDTANNE, 6, -23 },
    { OB_PROP, 38, 3, 3, 0, M_WALDBAUM, -29, -80 },
    { OB_PROP, 41, 3, 2, 0, M_HASEL, 27, -24 },
    { OB_PROP, 42, 3, 1, 0, M_WALDBAUM, 25, -14 },
    { OB_NPC, 6, 5, 1, -6, 22, 23, 0 },
    { OB_PROP, 36, 5, 0, 0, M_WALDBAUM, -36, -72 },
    { OB_PROP, 15, 6, 3, 0, M_HASEL, -24, -9 },
    { OB_PROP, 21, 6, 2, 0, M_BAUMSTUMPF, 10, -17 },
    { OB_PROP, 35, 6, 1, 0, M_WALDBAUM, 2, -12 },
    { OB_CHEST, 40, 6, 2, 0, 0, 3, 15 },
    { OB_PROP, 3, 7, 2, 0, M_WALDTANNE, 14, 1 },
    { OB_PROP, 4, 7, 3, 0, M_BAUMSTUMPF, 13, 24 },
    { OB_FOE, 11, 7, 2, 0, 1, 2, 0 },
    { OB_PROP, 15, 7, 3, 0, M_HASEL, 5, -7 },
    { OB_DOOR, 27, 7, 2, 0, -2, 21, 0 },
    { OB_PROP, 35, 7, 3, 0, M_HASEL, 5, -26 },
    { OB_PROP, 36, 7, 0, 0, M_FINDLING, 7, -17 },
    { OB_PROP, 3, 8, 1, 0, M_WALDBAUM, -18, 4 },
    { OB_PROP, 35, 8, 1, 0, M_WALDBAUM, -59, -29 },
    { OB_FOE, 40, 8, 2, 0, 4, 2, 0 },
    { OB_PROP, 5, 9, 0, 0, M_HASEL, -7, -4 },
    { OB_PROP, 15, 9, 2, 0, M_HASEL, -9, -2 },
    { OB_PROP, 16, 9, 1, 0, M_HASEL, -25, 1 },
    { OB_PROP, 17, 9, 1, 0, M_WALDBAUM, 1, 19 },
    { OB_PROP, 18, 9, 1, 0, M_HASEL, 16, 1 },
    { OB_PROP, 35, 9, 1, 0, M_WALDTANNE, -76, -79 },
    { OB_PROP, 40, 9, 3, 0, M_HASEL, 4, -1 },
    { OB_PROP, 8, 10, 3, 0, M_WALDBAUM, -19, 14 },
    { OB_PROP, 19, 10, 3, 0, M_WALDBAUM, -19, 14 },
    { OB_PROP, 21, 10, 1, 0, M_HASEL, -29, -2 },
    { OB_NPC, 27, 10, 2, -4, 11, 20, 0 },
    { OB_PROP, 39, 10, 3, 0, M_WALDBAUM, -14, 7 },
    { OB_PROP, 10, 11, 2, 0, M_HASEL, -90, -75 },
    { OB_PROP, 11, 11, 3, 0, M_HASEL, 21, 6 },
    { OB_PROP, 13, 11, 3, 0, M_WALDBAUM, -52, -46 },
    { OB_PROP, 14, 11, 1, 0, M_WALDBAUM, 27, -6 },
    { OB_PROP, 21, 11, 3, 0, M_BAUMSTUMPF, -8, 8 },
    { OB_SHRINE, 22, 11, 2, 0, M_BILDSTOCK, 17, 0 },
    { OB_PROP, 35, 11, 1, 0, M_HASEL, 0, 12 },
    { OB_PROP, 37, 11, 1, 0, M_HASEL, -25, -28 },
    { OB_PROP, 19, 12, 2, 0, M_WALDBAUM, -7, -12 },
    { OB_PROP, 33, 12, 2, 0, M_HASEL, -19, 6 },
    { OB_PROP, 34, 12, 1, 0, M_FINDLING, -52, -39 },
    { OB_PROP, 37, 12, 1, 0, M_WALDBAUM, -67, -58 },
    { OB_PROP, 39, 12, 3, 0, M_WALDBAUM, 10, -2 },
    { OB_PROP, 39, 13, 0, 0, M_WALDTANNE, -25, 18 },
    { OB_PROP, 5, 14, 2, 0, M_HASEL, 3, 4 },
    { OB_PROP, 7, 14, 1, 0, M_WALDBAUM, -27, -9 },
    { OB_PROP, 8, 14, 1, 0, M_WALDTANNE, 4, -16 },
    { OB_PROP, 10, 14, 2, 0, M_WALDTANNE, -76, -59 },
    { OB_PROP, 13, 14, 1, 0, M_WALDBAUM, 19, -21 },
    { OB_PROP, 14, 14, 3, 0, M_HASEL, -54, -32 },
    { OB_PROP, 15, 14, 0, 0, M_WALDBAUM, 12, 16 },
    { OB_FOE, 18, 14, 2, 0, 2, 2, 0 },
    { OB_PROP, 20, 14, 1, 0, M_WALDBAUM, 22, 17 },
    { OB_PROP, 21, 14, 2, 0, M_WALDBAUM, -67, -73 },
    { OB_PROP, 23, 14, 1, 0, M_WALDBAUM, 12, 1 },
    { OB_PROP, 25, 14, 0, 0, M_WALDBAUM, 11, -15 },
    { OB_PROP, 26, 14, 0, 0, M_WALDBAUM, -80, -70 },
    { OB_PROP, 27, 14, 2, 0, M_WALDBAUM, 21, 24 },
    { OB_FOE, 30, 14, 2, 0, 0, 2, 0 },
    { OB_PROP, 31, 14, 0, 0, M_WALDBAUM, -22, 3 },
    { OB_PROP, 32, 14, 2, 0, M_HASEL, 10, -8 },
    { OB_PROP, 33, 14, 2, 0, M_WALDBAUM, -10, 10 },
    { OB_PROP, 39, 14, 1, 0, M_WALDBAUM, 3, -5 },
    { OB_PROP, 4, 15, 2, 0, M_WALDTANNE, 5, 21 },
    { OB_PROP, 19, 15, 2, 0, M_WALDTANNE, -7, -6 },
    { OB_PROP, 31, 15, 2, 0, M_WALDTANNE, 10, 8 },
    { OB_PROP, 33, 15, 2, 0, M_WALDBAUM, -68, -73 },
    { OB_PROP, 34, 15, 3, 0, M_WALDBAUM, 12, 10 },
    { OB_PROP, 36, 15, 2, 0, M_WALDBAUM, 14, 10 },
    { OB_PROP, 4, 16, 3, 0, M_WALDBAUM, -43, -31 },
    { OB_PROP, 39, 16, 1, 0, M_BAUMSTUMPF, -50, -51 },
    { OB_PROP, 16, 17, 0, 0, M_WALDTANNE, -36, -77 },
    { OB_PROP, 17, 17, 2, 0, M_HASEL, -9, 10 },
    { OB_PROP, 9, 18, 2, 0, M_WALDBAUM, -72, -44 },
    { OB_NPC, 13, 18, 3, 0, 5, 18, 0 },
    { OB_PROP, 16, 18, 3, 0, M_HASEL, -70, -43 },
    { OB_FOE, 36, 18, 2, 0, 0, 2, 0 },
    { OB_PROP, 7, 19, 0, 0, M_FINDLING, -37, -31 },
    { OB_PROP, 19, 19, 2, 0, M_WALDTANNE, 21, -6 },
    { OB_PROP, 20, 19, 0, 0, M_WALDBAUM, -48, -42 },
    { OB_PROP, 21, 19, 3, 0, M_WALDBAUM, -58, -65 },
    { OB_PROP, 28, 19, 0, 0, M_WALDBAUM, 7, 22 },
    { OB_PROP, 29, 19, 2, 0, M_WALDTANNE, -2, 24 },
    { OB_PROP, 4, 20, 2, 0, M_WALDTANNE, -10, 22 },
    { OB_PROP, 10, 20, 2, 0, M_MEILER, 0, 0 },
    { OB_FOE, 24, 20, 2, 0, 1, 2, 0 },
    { OB_WARP, 43, 20, 3, 0, 0, 4097, 1 },
    { OB_PROP, 4, 21, 2, 0, M_WALDTANNE, -13, 3 },
    { OB_PROP, 21, 21, 1, 0, M_HASEL, -85, -72 },
    { OB_PROP, 23, 21, 1, 0, M_HASEL, -53, -62 },
    { OB_PROP, 25, 21, 3, 0, M_WALDTANNE, 11, 7 },
    { OB_PROP, 4, 22, 3, 0, M_WALDBAUM, -13, -16 },
    { OB_PROP, 11, 22, 0, 0, M_HASEL, -57, -32 },
    { OB_PROP, 12, 22, 1, 0, M_HOLZSTOSS, 0, 0 },
    { OB_PROP, 7, 23, 3, 0, M_HASEL, 20, 22 },
    { OB_PROP, 8, 23, 0, 0, M_KISTENSTAPEL, 5, -6 },
    { OB_PROP, 16, 23, 0, 0, M_HASEL, -42, -62 },
    { OB_PROP, 21, 23, 0, 0, M_WALDBAUM, -60, -64 },
    { OB_PROP, 4, 24, 1, 0, M_WALDTANNE, -19, 22 },
    { OB_PROP, 6, 24, 3, 0, M_HASEL, -56, -52 },
    { OB_PROP, 11, 24, 3, 0, M_BAUMSTUMPF, -46, -62 },
    { OB_PROP, 12, 24, 3, 0, M_WALDBAUM, -10, 10 },
    { OB_PROP, 21, 24, 1, 0, M_HASEL, -12, -1 },
    { OB_PROP, 39, 24, 2, 0, M_BAUMSTUMPF, -12, 1 },
    { OB_PROP, 4, 25, 3, 0, M_WALDBAUM, 2, -22 },
    { OB_PROP, 11, 25, 3, 0, M_WALDBAUM, -59, -81 },
    { OB_PROP, 12, 25, 1, 0, M_BAUMSTUMPF, -1, 13 },
    { OB_PROP, 19, 25, 1, 0, M_WALDBAUM, -24, 26 },
    { OB_PROP, 31, 25, 0, 0, M_HASEL, -86, -52 },
    { OB_PROP, 36, 25, 0, 0, M_WALDBAUM, 0, 3 },
    { OB_PROP, 37, 25, 3, 0, M_WALDBAUM, -41, -70 },
    { OB_PROP, 6, 26, 2, 0, M_WALDTANNE, 12, -25 },
    { OB_PROP, 10, 26, 3, 0, M_WALDTANNE, 20, 13 },
    { OB_PROP, 12, 26, 3, 0, M_WALDBAUM, 15, -6 },
    { OB_PROP, 14, 26, 0, 0, M_HASEL, -51, -82 },
    { OB_FOE, 20, 26, 2, 0, 2, 2, 0 },
    { OB_PROP, 24, 26, 3, 0, M_WALDBAUM, -4, -15 },
    { OB_PROP, 28, 26, 2, 0, M_WALDTANNE, -3, -17 },
    { OB_PROP, 29, 26, 3, 0, M_WALDTANNE, -72, -29 },
    { OB_PROP, 31, 26, 1, 0, M_WALDTANNE, -77, -57 },
    { OB_PROP, 33, 26, 2, 0, M_WALDTANNE, -8, 24 },
    { OB_PROP, 39, 26, 1, 0, M_WALDTANNE, 16, 14 },
    { OB_PROP, 3, 27, 2, 0, M_HASEL, 5, -9 },
    { OB_PROP, 4, 27, 1, 0, M_WALDTANNE, -12, -26 },
    { OB_PROP, 5, 27, 0, 0, M_HASEL, 24, -9 },
    { OB_PROP, 6, 27, 0, 0, M_WALDBAUM, -27, -1 },
    { OB_PROP, 7, 27, 2, 0, M_WALDTANNE, 4, 20 },
    { OB_PROP, 8, 27, 0, 0, M_HASEL, -25, 8 },
    { OB_PROP, 16, 27, 1, 0, M_WALDBAUM, -24, -24 },
    { OB_PROP, 31, 27, 2, 0, M_BAUMSTUMPF, -44, -65 },
    { OB_PROP, 2, 28, 2, 0, M_HASEL, -47, -31 },
    { OB_PROP, 10, 28, 3, 0, M_WALDBAUM, -10, 1 },
    { OB_PROP, 16, 28, 2, 0, M_WALDTANNE, -1, 19 },
    { OB_PROP, 19, 28, 2, 0, M_WALDBAUM, -50, -38 },
    { OB_PROP, 36, 28, 0, 0, M_HASEL, -19, -10 },
    { OB_PROP, 39, 28, 0, 0, M_WALDBAUM, -7, 10 },
    { OB_PROP, 5, 29, 3, 0, M_HASEL, -70, -36 },
    { OB_PROP, 6, 29, 0, 0, M_BAUMSTUMPF, -4, -16 },
    { OB_PROP, 13, 29, 1, 0, M_WALDBAUM, -11, 21 },
    { OB_STEP, 23, 29, 2, -5, 22, 22, 0 },
    { OB_STEP, 24, 29, 2, -5, 22, 22, 0 },
    { OB_STEP, 25, 29, 2, -5, 22, 22, 0 },
    { OB_STEP, 26, 29, 2, -5, 22, 22, 0 },
    { OB_STEP, 27, 29, 2, -5, 22, 22, 0 },
    { OB_PROP, 2, 30, 1, 0, M_HASEL, 21, 22 },
    { OB_FOE, 6, 30, 2, 0, 3, 2, 0 },
    { OB_STEP, 23, 30, 2, -5, 22, 22, 0 },
    { OB_STEP, 24, 30, 2, -5, 22, 22, 0 },
    { OB_PROP, 25, 30, 0, -5, M_BORKENFUERST, 0, 0 },
    { OB_STEP, 26, 30, 2, -5, 22, 22, 0 },
    { OB_STEP, 27, 30, 2, -5, 22, 22, 0 },
    { OB_FOE, 33, 30, 2, 0, 3, 2, 0 },
    { OB_PROP, 36, 30, 3, 0, M_WALDBAUM, -80, -54 },
    { OB_FOE, 38, 30, 2, 0, 3, 2, 0 },
    { OB_CHEST, 4, 31, 2, 0, -1, 60, 16 },
    { OB_PROP, 5, 31, 1, 0, M_WALDBAUM, -38, -70 },
    { OB_PROP, 13, 31, 1, 0, M_WALDTANNE, 1, -3 },
    { OB_PROP, 14, 31, 1, 0, M_HASEL, -33, -88 },
    { OB_PROP, 35, 31, 0, 0, M_HASEL, -30, -54 },
    { OB_PROP, 39, 31, 3, 0, M_HASEL, 23, 27 },
    { OB_PROP, 6, 32, 2, 0, M_HASEL, -5, 13 },
    { OB_PROP, 25, 32, 2, 0, M_ALTEICHE, 0, 0 },
    { OB_PROP, 41, 32, 0, 0, M_HASEL, -20, -22 },
    { OB_PROP, 6, 33, 2, 0, M_HASEL, 2, 25 },
    { OB_PROP, 16, 33, 3, 0, M_WALDBAUM, -4, 0 },
    { OB_FOE, 18, 33, 2, 0, 4, 2, 0 },
    { OB_PROP, 5, 34, 0, 0, M_HASEL, 14, -7 },
    { OB_PROP, 11, 34, 2, 0, M_WALDBAUM, 25, -5 },
    { OB_PROP, 16, 34, 0, 0, M_WALDBAUM, 3, -27 },
    { OB_PROP, 34, 34, 1, 0, M_HASEL, -69, -53 },
    { OB_PROP, 36, 34, 2, 0, M_WALDBAUM, -50, -62 },
    { OB_PROP, 2, 35, 3, 0, M_WALDTANNE, -1, -19 },
    { OB_PROP, 5, 35, 1, 0, M_HASEL, -85, -78 },
    { OB_PROP, 16, 35, 1, 0, M_WALDBAUM, -27, -7 },
    { OB_CHEST, 39, 35, 2, 0, 18, 1, 17 },
    { OB_PROP, 3, 36, 0, 0, M_WALDTANNE, 26, 23 },
    { OB_PROP, 5, 36, 2, 0, M_WALDTANNE, -60, -64 },
    { OB_PROP, 7, 36, 3, 0, M_WALDTANNE, -82, -38 },
    { OB_PROP, 16, 36, 3, 0, M_HASEL, 3, 21 },
    { OB_PROP, 38, 36, 1, 0, M_HASEL, -67, -86 },
    { OB_PROP, 16, 37, 2, 0, M_WALDBAUM, 13, -1 },
    { OB_PROP, 38, 37, 0, 0, M_WALDTANNE, -39, -43 },
    { OB_PROP, 41, 37, 0, 0, M_WALDBAUM, -15, -15 },
    { OB_PROP, 17, 38, 2, 0, M_HASEL, -78, -87 },
    { OB_PROP, 23, 38, 2, 0, M_WALDBAUM, -81, -77 },
    { OB_PROP, 24, 38, 1, 0, M_WALDTANNE, 26, 10 },
    { OB_PROP, 29, 38, 0, 0, M_WALDBAUM, -53, -51 },
    { OB_PROP, 34, 38, 1, 0, M_WALDTANNE, -16, 27 },
};
static const char map5Tiles[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWWWWWWWWWWWWW.T.HHHHHH........WW"
    "WW......................HHHHHH.B...WWWWW"
    "WW.A.........:::::::::::DHHHHH...:::::::"
    "WW...........:..........HHHHHH...:.WWWWW"
    "WW;;;;;;;;;;;_;;;;;;;;;;;;;;;;;;;_;;;;;;"
    "WW;;;;;;;;;;;_;;;;;;;;;;;;;;;;;;;_;;;;;;"
    "WW...........:................,..:..,.WW"
    "WW.,.....,...:.....,..,..........:.B..WW"
    "WW..HHHHHH...:........P...HHHHH..:....WW"
    "WW..HHHHHHP..:.........,..HHHHH.T:....WW"
    "WW..HHHHHH...:....,...,.K.HHHHH..:....WW"
    "WW..HHHHHH..,:,,,,,,,,,,,.HHDHH..:....WW"
    "WW,.HHHDHH...:,,,,,,,,,,,..,:....:..A,WW"
    "WW.....:::::::,,Y.....Y,,...:....:...,WW"
    "WW,.........:.,,...U....,...:....:....WW"
    "WW.T........:.,,.......,,...:....:,...WW"
    "WW........X.:.,,......,,,...:.,..:..T,WW"
    "....,.,.,...:.,Y...Y...,,...:....:....WW"
    "::::::::::::::::::::::::::::::::::....WW"
    "...B........:.,,,,,,,,,,,:.....FF.....WW"
    "WW..........:...:....,...:.....,......WW"
    "WW....:::::::...:........::::.........WW"
    "WW..HHDHH.....,.:.........HHDHHH.|,||.WW"
    "WW..HHHHH.....HHDHH.......HHHHHH,|,,|.WW"
    "WW.,HHHHH.T...HHHHH.......HHHHHH.|,,|.WW"
    "WW..HHHHH,....HHHHH,..P..,HHHHHH,|,,|.WW"
    "WW.,..........HHHHH.......HHHHHH.||||.WW"
    "WW,,,,,,,T,,Y.......,,,,,,,,,,,,,,,,,AWW"
    "WW,,,,,,,,,,,...,...,,,,,,,,,,,,,,,,,,WW"
    "WW,,,,,,,,,,,...,...,,,,,,,,,,,,,,,,,.WW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    ;
static const QObj map5Objs[115] = {
    { OB_PROP, 22, 2, 1, 0, M_WALDBAUM, -37, -69 },
    { OB_NPC, 21, 3, 2, 0, 7, 25, 0 },
    { OB_PROP, 31, 3, 3, 0, M_HASEL, 21, -4 },
    { OB_PROP, 3, 4, 2, 0, M_WALDTANNE, 10, -8 },
    { OB_DOOR, 24, 4, 3, 0, -2, 38, 0 },
    { OB_NPC, 36, 4, 3, -10, 12, 27, 0 },
    { OB_WARP, 39, 4, 3, 0, 7, 1025, 1 },
    { OB_ALT, 2, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 3, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 4, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 5, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 6, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 7, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 8, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 9, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 10, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 11, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 12, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 14, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 15, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 16, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 17, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 18, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 19, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 20, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 21, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 22, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 23, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 24, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 25, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 26, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 27, 6, 0, 9, 59, 126, 0 },
    { OB_PROP, 28, 6, 1, 0, M_MUEHLRAD, 0, 20 },
    { OB_ALT, 28, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 29, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 30, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 31, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 32, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 34, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 35, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 36, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 37, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 38, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 39, 6, 0, 9, 59, 126, 0 },
    { OB_ALT, 2, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 3, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 4, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 5, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 6, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 7, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 8, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 9, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 10, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 11, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 12, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 14, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 15, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 16, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 17, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 18, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 19, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 20, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 21, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 22, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 23, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 24, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 25, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 26, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 27, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 28, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 29, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 30, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 31, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 32, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 34, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 35, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 36, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 37, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 38, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 39, 7, 0, 9, 59, 126, 0 },
    { OB_PROP, 35, 9, 1, 0, M_HASEL, -87, -71 },
    { OB_PROP, 22, 10, 3, 0, M_OBSTBAUM, 20, 13 },
    { OB_PROP, 10, 11, 2, 0, M_OBSTBAUM, -54, -43 },
    { OB_PROP, 32, 11, 0, 0, M_WALDBAUM, -74, -53 },
    { OB_PROP, 24, 12, 2, 0, M_KISTENSTAPEL, -10, -22 },
    { OB_DOOR, 28, 13, 2, 0, -2, 34, 0 },
    { OB_DOOR, 7, 14, 2, 0, 6, 1798, 0 },
    { OB_PROP, 36, 14, 2, 0, M_WALDTANNE, -59, -67 },
    { OB_PROP, 16, 15, 0, 0, M_WEISSBIRKE, 10, 24 },
    { OB_PROP, 22, 15, 0, 0, M_WEISSBIRKE, 12, 3 },
    { OB_NPC, 27, 15, 2, 0, 9, 26, 0 },
    { OB_NPC, 30, 15, 2, 8, 21, 28, 0 },
    { OB_PROP, 19, 16, 3, 0, M_ZIEHBRUNNEN, 0, 0 },
    { OB_PROP, 3, 17, 1, 0, M_WALDBAUM, -61, -84 },
    { OB_NPC, 18, 17, 2, -7, 6, 24, 0 },
    { OB_SHRINE, 10, 18, 1, 0, M_BILDSTOCK, 17, 0 },
    { OB_PROP, 36, 18, 2, 0, M_WALDBAUM, 2, -2 },
    { OB_PROP, 15, 19, 1, 0, M_WEISSBIRKE, -71, -60 },
    { OB_PROP, 19, 19, 2, 0, M_WEISSBIRKE, 18, 10 },
    { OB_WARP, 0, 20, 1, 0, 0, 5158, 3 },
    { OB_PROP, 3, 21, 2, 0, M_HASEL, 4, 18 },
    { OB_PROP, 31, 21, 1, 0, M_BIERFASS, -11, -3 },
    { OB_PROP, 32, 21, 1, 0, M_BIERFASS, -10, 2 },
    { OB_NPC, 11, 22, 1, 0, 18, 30, 0 },
    { OB_DOOR, 6, 24, 0, 0, -2, 35, 0 },
    { OB_DOOR, 28, 24, 0, 0, -2, 36, 0 },
    { OB_DOOR, 16, 25, 0, 0, -2, 37, 0 },
    { OB_CRITTER, 35, 25, 2, 0, M_HENNE, 2, 0 },
    { OB_PROP, 10, 26, 3, 0, M_WALDBAUM, 20, 13 },
    { OB_CRITTER, 34, 26, 2, 0, M_HUHN, 2, 0 },
    { OB_PROP, 22, 27, 2, 0, M_OBSTBAUM, -9, -19 },
    { OB_PROP, 9, 29, 3, 0, M_WALDBAUM, -69, -63 },
    { OB_PROP, 12, 29, 2, 0, M_WEISSBIRKE, -24, -67 },
    { OB_PROP, 37, 29, 0, 0, M_WALDTANNE, -44, -41 },
    { OB_NPC, 21, 30, 0, 0, 8, 29, 0 },
};
static const char map6Tiles[] =
    "############"
    "#XX_____X_F#"
    "#______XXXX#"
    "#__________#"
    "#_XXX______#"
    "#__________#"
    "#_XXX______#"
    "#__________#"
    "######_#####"
    ;
static const QObj map6Objs[14] = {
    { OB_PROP, 1, 1, 2, 0, M_KAMIN, 64, 0 },
    { OB_PROP, 8, 1, 2, 0, M_REGAL, 0, 0 },
    { OB_NPC, 9, 1, 2, 0, 10, 31, 0 },
    { OB_PROP, 10, 1, 0, 0, M_BIERFASS, -27, -27 },
    { OB_PROP, 8, 2, 2, 0, M_TRESEN, 64, 0 },
    { OB_PROP, 2, 4, 1, 0, M_HOCKER, 0, 0 },
    { OB_PROP, 3, 4, 2, 0, M_WIRTSTISCH, 0, 0 },
    { OB_PROP, 4, 4, 1, 0, M_HOCKER, 0, 0 },
    { OB_NPC, 9, 5, 3, 0, 19, 32, 0 },
    { OB_PROP, 2, 6, 1, 0, M_HOCKER, 0, 0 },
    { OB_PROP, 3, 6, 2, 0, M_WIRTSTISCH, 0, 0 },
    { OB_PROP, 4, 6, 1, 0, M_HOCKER, 0, 0 },
    { OB_NPC, 10, 6, 3, 0, 20, 33, 0 },
    { OB_WARP, 6, 8, 0, 0, 5, 3847, 2 },
};
static const char map7Tiles[] =
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WW%%S%S%%%%%%%S%O%S%%%%%%%%%S%%%%GG%%%%S%%WW"
    "%%%%%%G%S%%%%%%%X%%%GSS%O%%%%S%%S%%%GG%O~~WW"
    "::::::%%%%%%%S%%%%%%%%%%%%%G%S%%%%%%%%%%~~WW"
    "%%%%%:%%%%%S%%O%%%%%%%%%%%%%%%%%%%%%~~~~~~WW"
    "WWS%S%%%%%%%%S%SS%%%%%%%%%%%%%%%%%%%%XXX%%WW"
    "WW;;;:;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;GX%X%%WW"
    "WW%;;:;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;%XXX%%WW"
    "WW%G%:%%%%%%%%%%%%S%%SG%%%%%%S%%%%%%%%%%%%WW"
    "WW%%%:________:%%%%%%%%%%%%S~~~%%%%%%%%%%%WW"
    "WW%%%%~~~~~~~__%%%%%O%%G%~~~~~~~%%%G%S%%G%WW"
    "WW%%%~~~~~~~~__~%O%%%%%~~~~~~~~~~~%%:::%%%WW"
    "WW%%%G~~~~~~~__~G%%%%%%~~~~~~~~~~%%%:%%G%%WW"
    "WW%X%%%~~~~~~__%%%%%%S%~~~~~~~~~~~~%%%%%%%WW"
    "WW%%%%%%%~~~%%:S%%%%%O~~~~~~~~~~~~%%:%%%%%WW"
    "WW%%S%G%%SS%%G:%S%%%%%%~~~~~~~~~~%%G:%%%%%WW"
    "WW%%%SW%%G%%S%:%%%%X%%%%~~~~~~~S~%%%:%%%%%WW"
    "WW%%WWWSW%%G%%:::::::::%%G:%~~_:_::::%%S%%WW"
    "WW%WWWWWW%%%%%:%%%%%%%:%%%S%%%:%G%O%O%%%%%WW"
    "WW%WWWWWW%%%%S:%%%%%%%:%%%SG%%:%%%%%%%S%%%WW"
    "WW%%GGWWWW%%%%:%%S%%%%:%%%%%%%:SG%%%%%%WWWWW"
    "WW%%WWWWW%%%%%:%%%%%%S:::::::::::::%%%SWWWWW"
    "WW%S%%%%%%%%%%:%%~~~GS:%%%S%O%G%G%:%%%WWWWWW"
    "WW%%%%G%G%%O%%_~~~~~~~_%%%%%%%%%S%_%%G%WWWWW"
    "WW%%%%%%%%%%%%%~~~~~~~_~S%%G%%%~~~_~~%%OWWWW"
    "WW%%%%%%%%%%%~_~~~~~~~_~%%%%%%~~~~_~~~~WWSWW"
    "WWS%%G%%~~%%%~_~~~~~~~_~G%%%%S~~~%%%%~~WWWWW"
    "WW%%%%~~~~~%%~_~~~~~~~_~%S%%W~~~~%G%%~~~W%WW"
    "WW%%~~~G%%~~~__~~~~~~~_~%%%WWW~~~%S%O~~~%%WW"
    "WWG%%~~%%%_____~~~~~~~_%%%WWWW~~~~_~~~~%%SWW"
    "WW%%%~~%%%~~%%%%%%~%%S:S%%OWWWS~~~~~~~%G%%WW"
    "WW%%%~~~~~~~%S%%%%%%%S:%%%%SW%%%%~%~%%%O%SWW"
    "WW%%%%%S~~%%%G%%G%%%%%:SS%%%%S%%%%%%%%%%%%WW"
    "WW%%%%%%%%%%%%%%%WW%G%:::::::::%S%%%%%%%XSWW"
    "WW%%%%%%G%%%%%%GWWWGWW%%%%%%%%%%%%%%%%%%%%WW"
    "WW%%%%S%%G%S%%WWSWWWWWW%%%X%S%%%%S%%%%G%%%WW"
    "WW%%S%%%%%%%%%%WWWWWWW%G%%%%S%%%%%%%%%%%%%WW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
    ;
static const QObj map7Objs[224] = {
    { OB_PROP, 4, 2, 0, 0, M_SCHILF, 24, 10 },
    { OB_PROP, 6, 2, 0, 0, M_SCHILF, -69, -40 },
    { OB_PROP, 14, 2, 2, 0, M_SCHILF, -17, 22 },
    { OB_PROP, 16, 2, 0, 0, M_FINDLING, -24, -48 },
    { OB_PROP, 18, 2, 1, 0, M_SCHILF, -17, -3 },
    { OB_PROP, 28, 2, 0, 0, M_SCHILF, -87, -42 },
    { OB_PROP, 33, 2, 3, 0, M_MOORBAUM, 9, 11 },
    { OB_PROP, 34, 2, 1, 0, M_MOORBAUM, -38, -51 },
    { OB_PROP, 39, 2, 0, 0, M_SCHILF, -32, -32 },
    { OB_PROP, 6, 3, 1, 0, M_MOORBAUM, -9, -5 },
    { OB_PROP, 8, 3, 0, 0, M_SCHILF, 22, -2 },
    { OB_CHEST, 16, 3, 2, 0, 1, 2, 18 },
    { OB_PROP, 20, 3, 0, 0, M_MOORBAUM, -33, -72 },
    { OB_PROP, 21, 3, 1, 0, M_SCHILF, 7, 1 },
    { OB_PROP, 22, 3, 2, 0, M_SCHILF, -82, -60 },
    { OB_PROP, 24, 3, 3, 0, M_FINDLING, -42, -69 },
    { OB_PROP, 29, 3, 3, 0, M_SCHILF, -30, -69 },
    { OB_PROP, 32, 3, 2, 0, M_SCHILF, -54, -82 },
    { OB_PROP, 36, 3, 2, 0, M_MOORBAUM, -24, 2 },
    { OB_PROP, 37, 3, 2, 0, M_MOORBAUM, 6, -23 },
    { OB_PROP, 39, 3, 2, 0, M_FINDLING, -40, -51 },
    { OB_WARP, 0, 4, 1, 0, 5, 1062, 3 },
    { OB_STEP, 2, 4, 2, -11, 39, 39, 0 },
    { OB_PROP, 13, 4, 3, 0, M_SCHILF, -85, -59 },
    { OB_PROP, 27, 4, 3, 0, M_MOORBAUM, -5, 15 },
    { OB_PROP, 29, 4, 3, 0, M_SCHILF, -77, -67 },
    { OB_PROP, 11, 5, 0, 0, M_SCHILF, -80, -35 },
    { OB_PROP, 14, 5, 3, 0, M_FINDLING, -46, -55 },
    { OB_PROP, 2, 6, 3, 0, M_SCHILF, -78, -73 },
    { OB_PROP, 4, 6, 3, 0, M_SCHILF, 19, 1 },
    { OB_FOE, 5, 6, 2, 0, 10, 2, 0 },
    { OB_PROP, 13, 6, 2, 0, M_SCHILF, 16, -20 },
    { OB_PROP, 15, 6, 3, 0, M_SCHILF, -24, -9 },
    { OB_PROP, 16, 6, 0, 0, M_SCHILF, -31, -71 },
    { OB_ALT, 2, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 3, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 4, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 6, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 7, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 8, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 9, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 10, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 11, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 12, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 13, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 14, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 15, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 16, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 17, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 18, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 19, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 20, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 21, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 22, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 23, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 24, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 25, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 26, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 27, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 28, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 29, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 30, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 31, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 32, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 33, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 34, 7, 0, 9, 59, 126, 0 },
    { OB_ALT, 35, 7, 0, 9, 59, 126, 0 },
    { OB_PROP, 36, 7, 0, 0, M_MOORBAUM, 26, -16 },
    { OB_PROP, 38, 7, 2, -9, M_DAMM, 0, 0 },
    { OB_ALT, 3, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 4, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 6, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 7, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 8, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 9, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 10, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 11, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 12, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 13, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 14, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 15, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 16, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 17, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 18, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 19, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 20, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 21, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 22, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 23, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 24, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 25, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 26, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 27, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 28, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 29, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 30, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 31, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 32, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 33, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 34, 8, 0, 9, 59, 126, 0 },
    { OB_ALT, 35, 8, 0, 9, 59, 126, 0 },
    { OB_PROP, 3, 9, 1, 0, M_MOORBAUM, -43, -33 },
    { OB_FOE, 10, 9, 2, 0, 7, 2, 0 },
    { OB_PROP, 18, 9, 1, 0, M_SCHILF, 16, 1 },
    { OB_PROP, 21, 9, 2, 0, M_SCHILF, -51, -42 },
    { OB_PROP, 22, 9, 3, 0, M_MOORBAUM, -6, 25 },
    { OB_PROP, 29, 9, 0, 0, M_SCHILF, -74, -73 },
    { OB_PROP, 27, 10, 3, 0, M_SCHILF, -56, -54 },
    { OB_NPC, 38, 10, 2, 12, 13, 42, 0 },
    { OB_PROP, 20, 11, 1, 0, M_FINDLING, -64, -66 },
    { OB_PROP, 23, 11, 0, 0, M_MOORBAUM, -79, -32 },
    { OB_PROP, 35, 11, 1, 0, M_MOORBAUM, 13, -25 },
    { OB_PROP, 37, 11, 1, 0, M_SCHILF, -25, -28 },
    { OB_PROP, 40, 11, 0, 0, M_MOORBAUM, 14, 11 },
    { OB_PROP, 17, 12, 0, 0, M_FINDLING, 17, 11 },
    { OB_PROP, 5, 13, 3, 0, M_MOORBAUM, 24, 25 },
    { OB_PROP, 16, 13, 2, 0, M_MOORBAUM, -62, -60 },
    { OB_PROP, 39, 13, 0, 0, M_MOORBAUM, -25, 18 },
    { OB_CHEST, 3, 14, 2, 0, 2, 3, 19 },
    { OB_FOE, 16, 14, 2, 0, 8, 2, 0 },
    { OB_PROP, 21, 14, 2, 0, M_SCHILF, -41, -37 },
    { OB_FOE, 36, 14, 2, 0, 11, 2, 0 },
    { OB_PROP, 15, 15, 1, 0, M_SCHILF, -80, -86 },
    { OB_PROP, 21, 15, 0, 0, M_FINDLING, -68, -61 },
    { OB_PROP, 4, 16, 3, 0, M_SCHILF, -40, -41 },
    { OB_PROP, 6, 16, 3, 0, M_MOORBAUM, -84, -72 },
    { OB_PROP, 9, 16, 3, 0, M_SCHILF, 20, 7 },
    { OB_PROP, 10, 16, 3, 0, M_SCHILF, -18, 18 },
    { OB_PROP, 13, 16, 1, 0, M_MOORBAUM, 1, -5 },
    { OB_PROP, 16, 16, 1, 0, M_SCHILF, -18, -10 },
    { OB_PROP, 35, 16, 2, 0, M_MOORBAUM, 24, 28 },
    { OB_PROP, 5, 17, 3, 0, M_SCHILF, -33, -42 },
    { OB_PROP, 9, 17, 1, 0, M_MOORBAUM, 9, 11 },
    { OB_PROP, 12, 17, 3, 0, M_SCHILF, -71, -39 },
    { OB_SHRINE, 19, 17, 2, 0, M_BILDSTOCK, 17, 0 },
    { OB_PROP, 31, 17, 2, 0, M_SCHILF, -15, 11 },
    { OB_FOE, 33, 17, 2, 0, 10, 2, 0 },
    { OB_PROP, 7, 18, 1, 0, M_SCHILF, -30, -50 },
    { OB_PROP, 11, 18, 0, 0, M_MOORBAUM, -9, 27 },
    { OB_PROP, 25, 18, 0, 0, M_MOORBAUM, 6, 9 },
    { OB_FOE, 26, 18, 2, 0, 9, 2, 0 },
    { OB_PROP, 39, 18, 2, 0, M_SCHILF, -67, -41 },
    { OB_PROP, 26, 19, 0, 0, M_SCHILF, -73, -34 },
    { OB_PROP, 32, 19, 0, 0, M_MOORBAUM, -23, -4 },
    { OB_PROP, 34, 19, 1, 0, M_FINDLING, -15, 22 },
    { OB_PROP, 36, 19, 3, 0, M_FINDLING, -27, -56 },
    { OB_PROP, 13, 20, 0, 0, M_SCHILF, -30, -52 },
    { OB_PROP, 26, 20, 2, 0, M_SCHILF, 22, -20 },
    { OB_PROP, 27, 20, 3, 0, M_MOORBAUM, -72, -50 },
    { OB_PROP, 38, 20, 0, 0, M_SCHILF, -41, -41 },
    { OB_PROP, 4, 21, 2, 0, M_MOORBAUM, -13, 3 },
    { OB_PROP, 5, 21, 0, 0, M_MOORBAUM, -41, -39 },
    { OB_PROP, 17, 21, 3, 0, M_SCHILF, -41, -84 },
    { OB_PROP, 31, 21, 1, 0, M_SCHILF, -23, 5 },
    { OB_PROP, 32, 21, 1, 0, M_MOORBAUM, 28, -4 },
    { OB_PROP, 21, 22, 0, 0, M_SCHILF, 26, 28 },
    { OB_PROP, 38, 22, 1, 0, M_SCHILF, 22, 24 },
    { OB_PROP, 3, 23, 2, 0, M_SCHILF, -90, -76 },
    { OB_PROP, 20, 23, 3, 0, M_MOORBAUM, 2, -27 },
    { OB_PROP, 21, 23, 0, 0, M_SCHILF, -36, -86 },
    { OB_PROP, 26, 23, 1, 0, M_SCHILF, -32, -51 },
    { OB_PROP, 28, 23, 1, 0, M_FINDLING, -40, -51 },
    { OB_PROP, 30, 23, 3, 0, M_MOORBAUM, -60, -43 },
    { OB_PROP, 32, 23, 2, 0, M_MOORBAUM, -9, -2 },
    { OB_PROP, 6, 24, 3, 0, M_MOORBAUM, -56, -74 },
    { OB_PROP, 8, 24, 2, 0, M_MOORBAUM, 10, 9 },
    { OB_PROP, 11, 24, 3, 0, M_FINDLING, -46, -62 },
    { OB_PROP, 32, 24, 3, 0, M_SCHILF, -2, -23 },
    { OB_FOE, 35, 24, 2, 0, 8, 2, 0 },
    { OB_PROP, 37, 24, 0, 0, M_MOORBAUM, -48, -49 },
    { OB_FOE, 14, 25, 2, 0, 7, 2, 0 },
    { OB_PROP, 24, 25, 2, 0, M_SCHILF, -10, -24 },
    { OB_PROP, 27, 25, 2, 0, M_MOORBAUM, -39, -73 },
    { OB_PROP, 39, 25, 2, 0, M_FINDLING, -40, -29 },
    { OB_PROP, 41, 26, 3, 0, M_SCHILF, -10, 5 },
    { OB_PROP, 2, 27, 2, 0, M_SCHILF, 9, -25 },
    { OB_PROP, 5, 27, 0, 0, M_MOORBAUM, 2, 4 },
    { OB_PROP, 24, 27, 3, 0, M_MOORBAUM, 24, 16 },
    { OB_PROP, 29, 27, 1, 0, M_SCHILF, -9, -23 },
    { OB_PROP, 25, 28, 1, 0, M_SCHILF, 26, -25 },
    { OB_PROP, 34, 28, 3, 0, M_MOORBAUM, -14, 13 },
    { OB_LOOK, 35, 28, 2, -13, 41, 41, 1 },
    { OB_PROP, 7, 29, 1, 0, M_MOORBAUM, -41, -56 },
    { OB_PROP, 34, 29, 3, 0, M_SCHILF, -57, -60 },
    { OB_PROP, 36, 29, 3, 0, M_FINDLING, -5, 9 },
    { OB_PROP, 2, 30, 1, 0, M_MOORBAUM, -20, -27 },
    { OB_NPC, 9, 30, 1, -12, 21, 40, 0 },
    { OB_FOE, 24, 30, 2, 0, 11, 2, 0 },
    { OB_PROP, 41, 30, 3, 0, M_SCHILF, -89, -81 },
    { OB_PROP, 21, 31, 0, 0, M_SCHILF, -72, -50 },
    { OB_PROP, 23, 31, 0, 0, M_SCHILF, 11, -18 },
    { OB_PROP, 26, 31, 1, 0, M_FINDLING, -15, -12 },
    { OB_PROP, 30, 31, 1, 0, M_SCHILF, -77, -76 },
    { OB_PROP, 39, 31, 3, 0, M_MOORBAUM, 8, -12 },
    { OB_PROP, 13, 32, 2, 0, M_SCHILF, -83, -47 },
    { OB_PROP, 21, 32, 3, 0, M_SCHILF, -45, -40 },
    { OB_PROP, 27, 32, 3, 0, M_SCHILF, -17, 2 },
    { OB_PROP, 39, 32, 3, 0, M_FINDLING, -5, 8 },
    { OB_PROP, 41, 32, 0, 0, M_SCHILF, -20, -22 },
    { OB_PROP, 7, 33, 0, 0, M_SCHILF, 8, 20 },
    { OB_PROP, 13, 33, 3, 0, M_MOORBAUM, -67, -69 },
    { OB_PROP, 16, 33, 3, 0, M_MOORBAUM, -4, 0 },
    { OB_PROP, 23, 33, 1, 0, M_SCHILF, -5, -20 },
    { OB_PROP, 24, 33, 3, 0, M_SCHILF, -14, 20 },
    { OB_PROP, 29, 33, 3, 0, M_SCHILF, -33, -80 },
    { OB_PROP, 20, 34, 2, 0, M_MOORBAUM, -42, -47 },
    { OB_FOE, 29, 34, 2, 0, 9, 2, 0 },
    { OB_PROP, 32, 34, 1, 0, M_SCHILF, -43, -55 },
    { OB_CHEST, 40, 34, 2, 0, 20, 1, 20 },
    { OB_PROP, 41, 34, 1, 0, M_SCHILF, 23, 7 },
    { OB_PROP, 8, 35, 3, 0, M_MOORBAUM, 17, 2 },
    { OB_PROP, 15, 35, 0, 0, M_MOORBAUM, -12, 23 },
    { OB_PROP, 19, 35, 0, 0, M_MOORBAUM, -10, 4 },
    { OB_PROP, 6, 36, 0, 0, M_SCHILF, -17, 28 },
    { OB_PROP, 9, 36, 2, 0, M_MOORBAUM, -20, 26 },
    { OB_PROP, 11, 36, 3, 0, M_SCHILF, -15, -28 },
    { OB_PROP, 16, 36, 3, 0, M_SCHILF, 3, 21 },
    { OB_CHEST, 26, 36, 2, 0, -1, 150, 21 },
    { OB_PROP, 28, 36, 3, 0, M_SCHILF, -36, -55 },
    { OB_PROP, 33, 36, 3, 0, M_SCHILF, -48, -54 },
    { OB_PROP, 38, 36, 1, 0, M_MOORBAUM, -49, -50 },
    { OB_PROP, 4, 37, 0, 0, M_SCHILF, -22, -7 },
    { OB_PROP, 23, 37, 0, 0, M_MOORBAUM, 16, 4 },
    { OB_PROP, 28, 37, 2, 0, M_SCHILF, -8, -15 },
};
static const QMap maps[8] = {
    { "Lindenau", 40, 34, '.', ST_DORF, 1, AR_WALD, map0Tiles, map0Objs, 77 },
    { "Gasthaus Zur Linde", 12, 10, '_', ST_INNEN, 1, AR_WALD, map1Tiles, map1Objs, 14 },
    { "Schmiede", 10, 8, '_', ST_INNEN, 1, AR_WALD, map2Tiles, map2Objs, 7 },
    { "Hannes Kramladen", 10, 8, '_', ST_INNEN, 1, AR_WALD, map3Tiles, map3Objs, 8 },
    { "Eichwald", 44, 40, '.', ST_WALD, 2, AR_WALD, map4Tiles, map4Objs, 204 },
    { "Birkenfeld", 40, 34, '.', ST_DORF, 1, AR_WALD, map5Tiles, map5Objs, 115 },
    { "Birkenkrug", 12, 9, '_', ST_INNEN, 1, AR_WALD, map6Tiles, map6Objs, 14 },
    { "Hochmoor", 44, 40, '%', ST_MOOR, 3, AR_MOOR, map7Tiles, map7Objs, 224 },
};

/* Skripte als Befehlsfolgen (OP_..., siehe main.c) */
enum { S_INTRO, S_ANSELM, S_BRUECKE, S_LENE, S_SEPP, S_LIESE, S_TONI, S_ROSA, S_ALOIS, S_KORBINIAN, S_HANNE, S_MINKA_DAHEIM, S_RATHAUS, S_LENES_HAUS, S_SCHEUNE, S_STEGPLATZ, S_WEGWEISER, S_BILDSTOCK, S_VEIT, S_VEIT_DANK, S_ALWINE, S_ALWINES_HUETTE, S_EICHE, S_MINKA, S_WENDELIN, S_JAKOB, S_DORLE, S_FIPS, S_STROLCH_DAHEIM, S_MARTHE, S_HIAS, S_OTTOKAR, S_VRONI, S_BERTL, S_DORLES_HAUS, S_WENDELINS_HAUS, S_HOF, S_HAUS, S_MUEHLE, S_MOOR_ANKUNFT, S_STROLCH_INSEL, S_MONDKRAUT, S_MOORWICHT };
static const u_short scriptAt[43] = { 0, 13, 145, 228, 289, 316, 330, 344, 391, 411, 481, 537, 541, 545, 549, 553, 567, 571, 594, 655, 665, 685, 719, 752, 771, 837, 886, 936, 963, 970, 984, 998, 1033, 1047, 1051, 1055, 1059, 1063, 1067, 1081, 1098, 1120, 1144 };
static const u_short scriptCode[1225] = {
    1, 0, 0, 1, 0, 1, 1, 1, 2, 1, 1, 3, 0, 4, 1, 4096,
    0, 49, 1, 4, 4, 1, 4, 5, 1, 4, 6, 1, 1, 7, 1, 4,
    8, 1, 4, 9, 8, 0, 3, 10, 50, 7, 0, 1, 7, 2, 1, 3,
    144, 4, 3, 4096, 1, 10781, 1, 10782, 1, 97, 1, 4, 10, 20, 0, 18,
    0, 19, 24, 18, 0, 19, 24, 18, 0, 19, 30, 9, 29, 1, 9, 30,
    1, 5, 0, 7, 0, 2, 21, 20, 1, 1, 0, 11, 1, 4, 12, 3,
    144, 4, 2, 4096, 1, 10781, 1, 109, 1, 4, 13, 3, 144, 4, 2, 4096,
    1, 10782, 1, 121, 1, 4, 14, 3, 144, 4, 1, 4096, 1, 131, 1, 4,
    15, 3, 144, 4, 1, 5123, 5, 141, 1, 4, 16, 3, 144, 1, 4, 17,
    0, 4, 1, 1, 1, 154, 1, 4, 18, 0, 1, 10, 19, 1, 4, 20,
    1, 0, 21, 1, 10, 22, 1, 4, 23, 1, 10, 24, 1, 1, 25, 7,
    4, 2, 20, 0, 22, 6, 1, 0, 26, 18, 0, 19, 24, 18, 0, 19,
    40, 5, 1, 21, 20, 1, 1, 0, 27, 1, 4, 28, 1, 10, 29, 4,
    1, 16385, 1, 215, 1, 2, 30, 4, 1, 16386, 1, 223, 1, 3, 31, 1,
    1, 32, 23, 0, 4, 1, 4102, 0, 247, 1, 8, 33, 1, 8, 34, 8,
    26, 1, 7, 6, 1, 3, 288, 4, 1, 4102, 1, 257, 1, 8, 35, 3,
    288, 4, 1, 4102, 2, 285, 1, 8, 36, 9, 27, 1, 1, 0, 37, 1,
    8, 38, 1, 8, 39, 8, 25, 1, 7, 6, 3, 3, 288, 1, 8, 40,
    0, 4, 1, 0, 0, 302, 1, 17, 41, 1, 17, 42, 3, 315, 4, 1,
    1, 0, 312, 1, 17, 43, 3, 315, 1, 17, 44, 0, 4, 1, 0, 0,
    326, 1, 18, 45, 3, 329, 1, 18, 46, 0, 4, 1, 16386, 1, 340, 1,
    19, 47, 3, 343, 1, 19, 48, 0, 1, 5, 49, 2, 50, 3, 51, 356,
    52, 360, 53, 385, 24, 10, 3, 390, 4, 1, 0, 0, 370, 1, 5, 54,
    3, 383, 4, 1, 5123, 5, 380, 1, 5, 55, 3, 383, 1, 5, 56, 3,
    390, 1, 5, 57, 3, 390, 0, 4, 1, 0, 0, 404, 1, 20, 58, 1,
    20, 59, 3, 410, 1, 20, 60, 1, 20, 61, 0, 4, 1, 4097, 0, 427,
    1, 6, 62, 1, 6, 63, 7, 1, 1, 3, 480, 4, 1, 5121, 3, 437,
    1, 6, 64, 3, 480, 4, 1, 4097, 3, 475, 1, 6, 65, 9, 28, 1,
    20, 0, 18, 0, 19, 20, 18, 0, 19, 20, 18, 0, 19, 20, 20, 1,
    8, 29, 1, 7, 1, 4, 1, 6, 66, 3, 480, 1, 6, 67, 13, 1,
    0, 4, 1, 4101, 0, 497, 1, 7, 68, 1, 7, 69, 7, 5, 1, 3,
    520, 4, 1, 4101, 2, 520, 1, 7, 70, 1, 0, 71, 5, 2, 7, 5,
    3, 1, 7, 72, 8, 24, 1, 0, 2, 73, 2, 74, 527, 53, 531, 13,
    0, 3, 536, 1, 7, 75, 3, 536, 0, 1, 0, 76, 0, 1, 0, 77,
    0, 1, 0, 78, 0, 1, 0, 79, 0, 4, 1, 4096, 0, 563, 1, 0,
    80, 3, 566, 1, 1, 81, 0, 1, 0, 82, 0, 1, 0, 83, 16, 18,
    3, 1, 0, 84, 2, 85, 2, 86, 587, 87, 590, 15, 3, 593, 0, 3,
    593, 0, 4, 1, 4097, 0, 604, 1, 9, 88, 3, 654, 4, 1, 4097, 1,
    627, 1, 9, 89, 1, 1, 90, 1, 9, 91, 7, 1, 2, 12, 5, 26,
    19, 3, 654, 4, 1, 4097, 2, 641, 1, 9, 92, 12, 5, 26, 19, 3,
    654, 4, 1, 4097, 3, 651, 1, 9, 93, 3, 654, 1, 9, 94, 0, 1,
    9, 95, 8, 28, 1, 7, 1, 3, 0, 1, 2, 96, 1, 1, 97, 1,
    2, 98, 1, 2, 99, 11, 1, 5, 3, 7, 2, 2, 0, 4, 1, 3,
    1, 715, 1, 2, 100, 20, 0, 14, 19, 30, 20, 1, 2, 85, 2, 86,
    707, 87, 710, 15, 3, 713, 0, 3, 713, 3, 718, 1, 0, 101, 0, 4,
    1, 16385, 1, 745, 1, 2, 102, 12, 6, 5, 4, 1, 0, 103, 1, 2,
    104, 8, 30, 1, 7, 2, 3, 3, 751, 1, 0, 105, 1, 1, 106, 0,
    4, 1, 6661, 1, 767, 1, 0, 107, 5, 5, 7, 5, 2, 3, 770, 1,
    0, 108, 0, 4, 1, 4099, 0, 793, 1, 10, 109, 1, 10, 110, 1, 1,
    111, 1, 10, 112, 7, 3, 1, 3, 836, 4, 1, 5123, 5, 803, 1, 10,
    113, 3, 836, 4, 1, 4099, 5, 836, 1, 1, 114, 1, 10, 115, 1, 3,
    116, 1, 0, 117, 1, 10, 118, 1, 10, 119, 7, 3, 6, 7, 4, 1,
    5, 6, 5, 7, 0, 4, 1, 4102, 1, 862, 1, 11, 120, 1, 0, 121,
    1, 11, 122, 9, 26, 1, 8, 27, 1, 7, 6, 2, 3, 885, 4, 1,
    4102, 2, 872, 1, 11, 123, 3, 885, 4, 1, 8, 0, 882, 1, 11, 124,
    3, 885, 1, 11, 125, 0, 4, 1, 4099, 0, 896, 1, 13, 126, 3, 935,
    4, 1, 4099, 1, 912, 1, 13, 127, 1, 13, 128, 7, 3, 2, 3, 935,
    4, 1, 4099, 2, 922, 1, 13, 129, 3, 935, 4, 1, 5123, 6, 932, 1,
    13, 130, 3, 935, 1, 13, 131, 0, 4, 1, 5123, 2, 946, 1, 3, 132,
    3, 949, 1, 3, 133, 1, 1, 134, 1, 3, 135, 11, 2, 5, 9, 7,
    3, 3, 0, 1, 16, 136, 1, 0, 137, 0, 4, 1, 8, 0, 980, 1,
    12, 138, 3, 983, 1, 12, 139, 0, 4, 1, 8, 0, 994, 1, 21, 140,
    3, 997, 1, 21, 141, 0, 1, 14, 142, 2, 50, 4, 143, 1012, 144, 1016,
    145, 1020, 53, 1027, 24, 12, 3, 1032, 13, 2, 3, 1032, 1, 14, 146, 13,
    3, 3, 1032, 1, 14, 147, 3, 1032, 0, 4, 1, 8, 0, 1043, 1, 22,
    148, 3, 1046, 1, 22, 149, 0, 1, 23, 150, 0, 1, 0, 151, 0, 1,
    0, 152, 0, 1, 0, 153, 0, 1, 0, 154, 0, 4, 1, 8, 1, 1077,
    1, 0, 155, 3, 1080, 1, 0, 156, 0, 5, 10, 1, 3, 157, 4, 1,
    16385, 1, 1097, 1, 2, 158, 7, 7, 1, 0, 1, 3, 159, 1, 0, 160,
    12, 12, 18, 2, 1, 3, 161, 1, 0, 162, 5, 11, 7, 3, 4, 0,
    4, 1, 16385, 1, 1140, 1, 2, 163, 5, 12, 7, 7, 2, 18, 4, 1,
    0, 164, 3, 1143, 1, 0, 165, 0, 4, 1, 13, 1, 1156, 1, 15, 166,
    1, 15, 167, 0, 1, 15, 168, 1, 1, 169, 1, 15, 170, 1, 15, 171,
    12, 13, 1, 15, 172, 2, 173, 2, 174, 1180, 175, 1185, 1, 1, 176, 3,
    1196, 1, 1, 177, 1, 15, 178, 1, 1, 179, 3, 1196, 1, 15, 180, 20,
    0, 18, 1, 5, 8, 5, 13, 7, 3, 5, 21, 20, 1, 1, 0, 181,
    4, 1, 16386, 1, 1224, 1, 3, 182, 0,
};

/* alle Texte der Skripte und Auftraege */
static const char *const texts[208] = {
    "Lindenau an der Lind, im Herbst.",
    "Drei Tage und drei N{chte hat es geregnet. Dann trat die Lind }ber\ndie Ufer und riss die alte Br}cke mit sich fort.",
    "So, das ist also Lindenau. ]ber die Br}cke hier wollte\nich weiter nach Osten.",
    "Na, wo Hochwasser war, gibt es Arbeit f}r eine\nZimmerin. Mal sehen, wer hier das Sagen hat.",
    "Eine Zimmerin auf der Walz! Ich bin Anselm,\nB}rgermeister von Lindenau. Du kommst wie gerufen.",
    "Das Hochwasser hat uns die Br}cke genommen. Seitdem\nsind wir vom Osten abgeschnitten, auch von Birkenfeld.",
    "Nicht, dass ich die Birkenfelder vermissen w}rde. Die\nbehaupten, wir h{tten die Br}cke zu niedrig gebaut!",
    "Eine neue Br}cke baut man nicht allein. Aber einen Steg\n}ber die Lind, den kann ich euch zimmern.",
    "Ein Steg! Dann brauchst du N{gel, die schmiedet\nKorbinian. Und Eichenbalken aus dem Eichwald, westlich\nvom Dorf.",
    "Im Wald haust die Kr{uterfrau Alwine. Ohne sie f{llt\ndort keiner eine Eiche. Hier, f}r unterwegs.",
    "N{gel und Balken! Dann nichts wie an die Lind.",
    "Am Abend steht der Steg }ber die Lind. Schmal, aber fest.",
    "Saubere Arbeit! Jetzt kommst du nach Birkenfeld. Gr}~\ndie Sturk|pfe nicht von mir.",
    "Die N{gel hast du schon. Jetzt fehlen nur noch die\nEichenbalken aus dem Eichwald.",
    "Pr{chtige Balken! Jetzt fehlen nur noch die N{gel von\nKorbinian.",
    "N{gel von Korbinian und Balken aus dem Eichwald, dann\nbauen wir den Steg.",
    "Na, was treiben die Birkenfelder? Schimpfen sie wieder\n}ber uns? Sollen sie nur.",
    "Der Bach war gestaut, sagst du? Dann haben wir\nBirkenfeld wohl Unrecht getan. Hm.",
    "Die Br}cke h{lt hundert Jahre. Und wir Sturk|pfe\nhoffentlich auch.",
    "Anselm.",
    "Wendelin.",
    "Eine Weile schauen beide auf den Fluss.",
    "Unser Bach war nicht eure Schuld. Das war der\nMoorwicht, weil wir ihm den Torf aus dem Moor\ngestochen haben.",
    "Und die Br}cke war wohl wirklich zu niedrig. Mein\nGro~vater hat nie auf die Birkenfelder geh|rt.",
    "Dann bauen wir die neue zusammen. Hoch genug f}r\njedes Hochwasser.",
    "Ich zeichne euch den Plan. Ihr bringt die Leute und das\nHolz.",
    "Zwei Wochen lang s{gen, h{mmern und fluchen Lindenauer und\nBirkenfelder Seite an Seite.",
    "Dann steht sie: die neue Br}cke }ber die Lind.",
    "Auf die Br}cke! Und auf Greta, die unsere D|rfer\nwieder zusammengebracht hat.",
    "Auf Greta! Und auf die Lindenauer. Ein bisschen.",
    "Siehst du, Greta? Manches w{chst von ganz allein,\nwenn man es nur l{sst.",
    "Komm, Strolch, auf der Br}cke gibt es Kuchen!",
    "Und ich? Ich ziehe weiter. Eine Zimmerin auf der Walz\nbleibt nicht lang an einem Ort.",
    "Du willst nach Osten? Dann k|nntest du Jakob in\nBirkenfeld einen Brief bringen. Er ist der Sohn vom\nM}ller.",
    "Ich bin Anselms Tochter. Unsere V{ter reden kein Wort\nmiteinander, und seit die Br}cke fort ist, h|re ich nichts\nmehr von Jakob.",
    "Hast du Jakob schon gefunden? Er arbeitet an der\nM}hle von Birkenfeld.",
    "Ein Brief von Jakob! Zeig her!",
    "Lene liest. Dann wird sie rot bis unter die Z|pfe.",
    "Er will im Fr}hjahr um meine Hand anhalten. Bei beiden\nV{tern!",
    "Hier, das hab ich f}r dich gepresst. Ein vierbl{ttriger\nKlee. Er soll dir so viel Gl}ck bringen wie mir.",
    "Im Fr}hjahr gibt es eine Hochzeit. Die erste zwischen\nLindenau und Birkenfeld seit Menschengedenken.",
    "Da, wo die St}mpfe aus dem Wasser schauen, stand sechzig Jahre\nlang unsere Br}cke.",
    "Die Birkenfelder sagten damals schon, sie sei zu niedrig. Aber wer\nh|rt schon auf die Birkenfelder.",
    "Der Steg h{lt. Aber mit dem Ochsenkarren kommt man nicht r}ber.\nWir brauchen eine richtige Br}cke.",
    "Eine Br}cke, gebaut von beiden D|rfern. Die steht noch, wenn wir\nalle l{ngst im Kirchhof liegen.",
    "Ohne Br}cke kommt kein H{ndler ins Dorf. Hanne gehen die Waren\naus, und Rosa das Bier.",
    "Seit der Steg steht, kommen wieder Leute von dr}ben. Sogar aus\nBirkenfeld, stell dir vor!",
    "Fips aus Birkenfeld! Wir haben letzten Sommer Fr|sche gefangen,\nbis uns der M}ller verjagt hat.",
    "Bist du eine echte Zimmerin? Mit Hut und allem? Ich werd auch\nZimmermann. Oder R{uber.",
    "Willkommen in der Linde! Setz dich, Kind.",
    "Was darf es sein?",
    "Zimmer (10$)",
    "Neuigkeiten",
    "Nichts",
    "Der Fuhrmann Alois sitzt seit zwei Wochen hier fest.\nDer trinkt mir noch die F{sser leer.",
    "Dr}ben in Birkenfeld ist der Bach versiegt, erz{hlt\nman. Und nat}rlich sollen wir schuld sein.",
    "Wenn es wirklich eine neue Br}cke gibt, zapfe ich f}r\nbeide D|rfer ein Fass umsonst.",
    "Dann ein andermal!",
    "Ich bin Fuhrmann. Seit die Br}cke weg ist, sitze ich hier fest.\nRosas Bier ist gut, aber nach zwei Wochen ...",
    "Im Eichwald gibt es Wildschweine. Die Frischlinge sind harmlos, aber\nvor den Keilern nimm dich in Acht.",
    "Ein Steg! F}r mich und mein Pferd reicht das nicht, aber wenigstens\nkommen wieder Nachrichten.",
    "Im Moor leben Kr|ten mit giftigem Speichel. Nimm Wegerich mit, der\nzieht das Gift heraus.",
    "N{gel f}r einen Steg? Gern, ich mach dir zweihundert\nSt}ck. Aber meine Esse ist kalt.",
    "Mir ist die Holzkohle ausgegangen. Veit, der K|hler, hat\nseinen Meiler im Eichwald. Seit dem Hochwasser war er\nnicht mehr hier.",
    "Ohne Holzkohle keine Glut, ohne Glut keine N{gel. Veit\nwohnt im Westen des Eichwalds.",
    "Holzkohle! Jetzt wird es warm hier drin.",
    "Zweihundert N{gel, gut geh{rtet. Und wenn du\nbesseres Werkzeug brauchst, du wei~t ja, wo ich bin.",
    "Die Esse gl}ht wieder. Was darf es sein?",
    "Willkommen im Kramladen! Ach, entschuldige. Ich bin\nnicht recht bei der Sache.",
    "Meine Katze Minka ist beim Hochwasser in den Eichwald\ngelaufen und nicht mehr gekommen. Wenn du sie siehst,\nbring sie mir.",
    "Minka! Du hast sie gefunden!",
    "Minka springt dir vom Arm und streicht Hanne um die Beine.",
    "Hier, nimm ihr Gl|ckchen. Sie braucht es nicht mehr, so\ndick, wie sie jetzt wieder wird. Es macht flink.",
    "Was brauchst du?",
    "Kaufen",
    "Komm bald wieder!",
    "Minka schnurrt und blinzelt dich an.",
    "Das Rathaus ist abgeschlossen. Anselm steht drau~en auf dem\nPlatz.",
    "Drinnen klappert Geschirr. Du klopfst lieber nicht.",
    "Die Scheune. Es riecht nach Heu, und eine Kuh muht dich an.",
    "Hier ist die Lind schmal und ruhig. Ein guter Platz f}r einen Steg.",
    "Hier soll der Steg hin. Daf}r brauche ich N{gel und\nEichenbalken.",
    "Auf dem Wegweiser steht: Birkenfeld.",
    "Ein Bildstock am Wegesrand. Jemand hat frische Blumen davor\ngelegt.",
    "Die Gruppe sch|pft neue Kraft.",
    "Spielstand speichern?",
    "Ja",
    "Nein",
    "Eine Fremde im Eichwald? Pass auf die Wildschweine auf.\nSeit dem Hochwasser sind sie ganz n{rrisch.",
    "Holzkohle f}r Korbinian? Schau dir meinen Meiler an!\nDie Wildschweine w}hlen ihn jede Nacht auf.",
    "Dann jagen wir sie fort.",
    "Da! Da kommen sie schon wieder!",
    "Sie sind wieder da! Hilf mir!",
    "Bring Korbinian die Kohle, bevor sie feucht wird.",
    "Der Meiler raucht wieder. Danke dir!",
    "Na also! Die kommen so schnell nicht wieder. Hier, ein\nSack Holzkohle f}r Korbinian.",
    "Eine Zimmerin im Eichwald. Du suchst sicher Holz. Aber\nhier wird nicht einfach gef{llt.",
    "Nur ein paar Balken f}r einen Steg }ber die Lind.\nWelche Eiche darf ich nehmen?",
    "Keine, die lebt. Aber die Alte Eiche im S}den stirbt.\nBorkenk{fer fressen sie, und ein riesiger f}hrt sie an.",
    "Hilf mir, die K{fer zu vertreiben. Dann schenkt dir die\nEiche ihre toten [ste. Ich komme mit.",
    "Komm rein, ruh dich aus. Ich koche uns einen Tee.",
    "Eine kleine H}tte zwischen Kr{uterbeeten. Niemand |ffnet.",
    "Da ist er. Der Borkenf}rst. H|r nur, wie die Alte Eiche\n{chzt.",
    "Die K{fer sind fort. Die Alte Eiche atmet auf.",
    "Sie wird noch hundert Jahre stehen. Nimm die toten\n[ste dort, sie sind hart wie Eisen.",
    "Die Rinde der Alten Eiche knackt und knistert. Etwas frisst sich\ndurch den Stamm.",
    "Ohne Hilfe komme ich gegen das nicht an. Die\nKr{uterfrau wei~ bestimmt, was hier los ist.",
    "Die graue Katze maunzt und springt dir in die Arme. Das muss\nMinka sein.",
    "Eine graue Katze sitzt im Gras. Sie faucht, als du n{her kommst.",
    "Du kommst }ber den neuen Steg, was? Dann sag deinem\nAnselm einen sch|nen Gru~ von mir.",
    "Erst baut ihr eine Br}cke, die beim ersten Hochwasser\numf{llt, und jetzt grabt ihr uns den Bach ab!",
    "Ich bin nicht aus Lindenau, ich bin auf der Walz. Was ist\nmit dem Bach?",
    "Versiegt! Seit dem Hochwasser kommt kein Tropfen\nmehr. Meine M}hle steht still. Wer soll das sonst\ngewesen sein?",
    "Solange der Bach trocken ist, mahlt hier keiner sein\nKorn. Die Lindenauer lachen sich ins F{ustchen.",
    "Der Bach war im Moor gestaut. Vom Moorwicht, weil ihr\nTorf in seinem Moor gestochen habt.",
    "Der Moorwicht? Das ist ein Ammenm{rchen f}r kleine\nKinder!",
    "Ist es nicht! Ich hab ihn gesehen! Und Strolch hat ihn\ngebissen!",
    "In der Ferne knarrt etwas. Dann dreht sich langsam das M}hlrad.",
    "Dann war es nicht Lindenau. Dann hab ich Anselm\nUnrecht getan. Und nicht nur einmal.",
    "Gut. Kein Torf mehr aus dem Moor, mein Wort darauf.\nUnd jetzt gehe ich nach Lindenau und rede mit Anselm.\n]ber eine richtige Br}cke.",
    "Ein Brief? Von Lene!",
    "Jakob liest. Dann liest er noch einmal. Dann grinst er }ber das\nganze Gesicht.",
    "Warte hier, ich schreibe gleich zur}ck!",
    "Bring Lene meinen Brief, ja? Und sag ihr, ich komme,\nsobald es eine Br}cke gibt.",
    "Die M}hle steht still, seit der Bach versiegt ist. Vater\nsagt, die Lindenauer sind schuld. Ich glaub das nicht.",
    "H|rst du das Rad? Endlich wieder Arbeit!",
    "Gr}~ dich! Hast du einen Jungen gesehen, so gro~, mit\nM}tze und Schleuder? Mein Fips ist schon wieder\nunterwegs.",
    "Du suchst die Ursache f}r den trockenen Bach? Dann\nfrag meinen Fips. Der treibt sich immer am Bach herum.",
    "Sein Hund Strolch ist gestern ins Moor gelaufen, und\nFips wollte hinterher. Bitte, schau nach ihm! Das Moor\nist gef{hrlich.",
    "Fips ist bestimmt am Weg ins Moor, ganz im Nordosten.\nBitte beeil dich!",
    "Pass mir gut auf meinen Fips auf, ja? Und sorg daf}r,\ndass er sich hinter den Ohren w{scht.",
    "Strolch ist wieder daheim und Fips hat einen Freund\ngefunden. Danke dir, Greta.",
    "Strolch ist ins Moor gelaufen, mein Hund! Aber ich trau\nmich nicht allein da rein. Da gibt es Irrlichter und\nSchlammdinger.",
    "Du bist die Zimmerin? Mama schickt dich? Strolch ist da\nreingelaufen, und ich trau mich nicht allein.",
    "Dann gehen wir zusammen.",
    "Echt? Ich bin ein guter Sch}tze. Mit der Schleuder\ntreff ich jede Kr{he!",
    "Wuff!",
    "Strolch wedelt mit dem Schwanz.",
    "Torf stechen ist harte Arbeit, aber im Winter heizen wir\ndamit. Das Moor geh|rt ja keinem.",
    "Kein Torf mehr aus dem Moor? Dann heizen wir eben mit\nHolz. Veit aus dem Eichwald wird sich freuen.",
    "Der M}ller ist ein Sturkopf. Aber ein gerechter. Wenn du ihm\nbeweist, dass Lindenau unschuldig ist, gibt er nach.",
    "Der Bach flie~t wieder! Ich hab zum ersten Mal gesehen, wie der\nM}ller sich entschuldigt.",
    "Gr}~ Gott im Birkenkrug! Was darf es sein?",
    "Zimmer (12$)",
    "Vorr{te",
    "Ottokars Truhe",
    "Sachen von Fuhrleuten, die nicht zahlen konnten. Alles\ngute Ware!",
    "Dann komm gut heim.",
    "Die Lindenauer sind auch nur Leute. Mein Gro~vater war von\ndr}ben. Aber sag es keinem.",
    "Eine Br}cke zwischen den D|rfern! Dann kann ich meine Base in\nLindenau wieder besuchen.",
    "Oma sagt, die Irrwische im Moor lachen }ber Feuer. Aber K{fer\nf}rchten sich davor. Oder umgekehrt? Ich wei~ es nicht mehr.",
    "Dorles Haus. Auf der Schwelle liegt eine Sch}ssel f}r Strolch.",
    "Das Haus des M}llers. Drinnen ist niemand, die T}r ist zu.",
    "Ein Bauernhof. Die H}hner gackern im Stall.",
    "Die T}r ist verschlossen.",
    "In der M}hle rumpeln die Mahlsteine. ]berall liegt Mehlstaub.",
    "Die M}hle. Drinnen ist es still, die Mahlsteine stehen.",
    "Hier riecht es nach faulen Eiern. Strolch! STROLCH!",
    "Das Moor ist krank, es ist viel zu nass. Aber irgendwo\nhier w{chst Mondkraut, auf einer stillen Insel im\nS}dosten.",
    "Strolch! Da bist du ja!",
    "Strolch bellt. Aus dem Schlamm um die Insel erheben sich\nglucksende Gestalten.",
    "Braver Hund! Du hast was gewittert, oder?",
    "Strolch schn}ffelt, bellt und l{uft nach Nordosten, immer am Bach\nentlang.",
    "Mondkraut! Es bl}ht nur, wo das Moor ganz still ist.\nDaraus mache ich Mondtau.",
    "Alwine kann jetzt MONDTAU bereiten: Er heilt die ganze Gruppe\nund vertreibt Gift.",
    "Eine silbrige Pflanze. Du l{sst sie lieber stehen.",
    "Kein Spaten mehr in meinem Moor, so war es abgemacht.\nDann darf euer Bach auch flie~en.",
    "Und jetzt lasst mich schlafen. Bis zum n{chsten\nHochwasser.",
    "Wer trampelt da durch mein Moor? Noch mehr\nTorfstecher aus Birkenfeld?",
    "Wir suchen das Wasser vom Birkenbach. Du hast es\naufgestaut!",
    "Gerettet habe ich es! Sie stechen und stechen, bis das\nMoor trocken f{llt. Und ohne Moor kein Moorwicht.",
    "Also behalte ich das Wasser. Und euch gleich dazu!",
    "Genug, genug. Ihr seid stark. Aber mein Moor bleibt\ntrotzdem durstig.",
    "Was sagst du?",
    "Ein Handel",
    "Gib das Wasser!",
    "Was, wenn die Birkenfelder keinen Torf mehr stechen?\nDann hast du dein Wasser, und sie haben ihres.",
    "Lass den Bach frei, oder wir kommen wieder!",
    "Drohen kann jeder. Was bietest du mir?",
    "Keinen Torf mehr aus deinem Moor. Daf}r flie~t der\nBach.",
    "Kein Spaten mehr in meinem Moor? Nun gut. Aber wehe,\nich sehe noch einen.",
    "Mit einem Gurgeln bricht der Damm. Das Wasser sucht sich seinen\nalten Weg nach Birkenfeld.",
    "Der Bach ist wieder da! Komm, Strolch, wir sagen es\ndem M}ller!",
    "Das Hochwasser hat die Br}cke von Lindenau\nfortgerissen. B}rgermeister Anselm w}nscht sich\neinen Steg. Daf}r braucht es N{gel vom Schmied\nKorbinian und Eichenbalken aus dem Eichwald.",
    "Der Steg steht. Am anderen Ufer der Lind f}hrt\nder Weg nach Osten, nach Birkenfeld.",
    "Korbinian fehlt Holzkohle f}r die Esse. Der\nK|hler Veit hat seinen Meiler im Eichwald,\nwestlich von Lindenau.",
    "Wildschweine zerw}hlen Veits Meiler. Jag sie\nfort!",
    "Veit hat dir einen Sack Holzkohle mitgegeben.\nBring ihn Korbinian in die Schmiede.",
    "Korbinian hat die N{gel geschmiedet. Bring sie\nAnselm.",
    "Im Eichwald wohnt eine Kr{uterfrau, die wei~,\nwelche Eichen man f{llen darf.",
    "Alwine f}hrt dich zur Alten Eiche im S}den des\nEichwalds. Borkenk{fer fressen sie auf,\nangef}hrt von einem riesigen K{fer.",
    "Die Alte Eiche ist gerettet und hat dir ihre toten\n[ste }berlassen: gute Balken f}r den Steg.\nBring sie Anselm.",
    "In Birkenfeld ist der Birkenbach versiegt, die\nM}hle steht still. M}ller Wendelin gibt Lindenau\ndie Schuld.",
    "Fips ist seinem Hund Strolch ins Moor\nnachgelaufen. Der Weg ins Moor beginnt im\nNordosten von Birkenfeld, am trockenen Bach.",
    "Fips geht mit. Irgendwo im Moor ist Strolch. Und\nder Bach kommt auch von dort.",
    "Strolch ist wieder da und hat Witterung\naufgenommen: Im Nordosten des Moores staut\netwas den Bach.",
    "Der Moorwicht l{sst den Bach wieder flie~en,\nwenn die Birkenfelder keinen Torf mehr in seinem\nMoor stechen. Sag es Wendelin.",
    "Wendelin hat eingewilligt, das M}hlrad dreht sich\nwieder.",
    "Wendelin will mit Anselm reden. Er wartet an der\nalten Br}cke von Lindenau.",
    "Lindenau und Birkenfeld bauen zusammen eine\nneue Br}cke.",
    "Die Kr{merin Hanne vermisst ihre graue Katze\nMinka. Zuletzt lief sie in den Eichwald.",
    "Minka sitzt auf deinem Arm und schnurrt. Bring\nsie zu Hanne in den Kramladen.",
    "Minka ist wieder daheim. Hanne hat dir Minkas\nGl|ckchen geschenkt.",
    "Lene bittet dich, ihrem Jakob in Birkenfeld einen\nBrief zu bringen. Jakob ist der Sohn des M}llers.",
    "Jakob hat geantwortet. Bring Lene seinen Brief.",
    "Lene hat den Brief gelesen und gestrahlt. Im\nFr}hjahr gibt es eine Hochzeit.",
    "Alwine sucht Mondkraut. Es w{chst nur auf einer\nstillen Insel im Moor, im S}dosten.",
    "Alwine hat Mondkraut gepfl}ckt und kann jetzt\nMONDTAU bereiten.",
};
