# PS1 IDE

Entwicklungsumgebung für PlayStation-1-Homebrew unter Windows: Editor (Monaco) mit PSYQ-Vervollständigung
und Snippets, Build-System (C → PS-EXE → CD-Image), Asset-Konverter (PNG → TIM, WAV → VAG/XA, SoundFont + MIDI → Musik
für den Soundchip, Video → STR, OBJ → 3D-Modell), Start im Emulator PCSX-Redux und Debugger mit Haltepunkten – alles in einem Programm.

Vorlagen: Hallo Welt, Spiel-Grundgerüst (2D), Top-Down-RPG, Arena-Shooter (Neon), 2D-Jump'n'Run (drei Level als
Text-Karten, Parallax-Hintergrund, Laternen als Kontrollpunkte, Musik aus SoundFont und MIDI), 3D-Rennspiel, 3D-Flugspiel, 3D-Jump'n'Run,
Survival-Horror (feste Kameras vor vorgerenderten Hintergründen aus Blender), 3D-Prügelspiel (Kämpfer mit Bones vor
einem Rundum-Panorama), 3D-Fußball (Käfigfußball 5 gegen 5 mit Mannschafts-KI und Wiederholung), Ego-Shooter
(eine Küstenfestung aus Sektoren mit vorberechneter Sichtbarkeit, Gegner mit KI, drei Waffen),
Puzzle (Lichtstrahlen mit Spiegeln, Teilern und Prismen lenken, zwölf von einem Löser geprüfte Level),
Shoot'em-up (senkrecht scrollend, drei Stufen mit Bossen, Kugelmuster, Bestenliste auf der Memory Card),
Rhythmusspiel (Noten auf vier Spuren im Takt der XA-Musik, drei Lieder mit je drei Schwierigkeiten),
Rundenstrategie (bemalte 3D-Figuren auf einem Spielbrett mit Höhenstufen, Zug um Zug gegen eine KI),
Rundenkampf-RPG (eine Gruppe aus drei Helden gegen Monster, Zugreihenfolge nach Tempo, Zauber und Stufenaufstieg),
Action-Adventure (ein Tempel aus neun Räumen in 3D, Schwert, Rolle und Feuerball, Rätsel, Schlüssel und ein Endgegner),
Minigolf (neun Bahnen in 3D mit Hängen, Windmühle, Kreiseln und Schanze, Ballphysik in Festkomma, bis zu vier Spieler),
Flipper (ein Tisch in 3D im Inneren einer Uhr mit Rampe, Fallzielen, Kuckucksuhr und Multiball, Bestenliste mit Namen),
Tower Defense (Käferwellen auf einem Asteroiden in 3D, vier Turmarten in drei Stufen, drei Karten mit Sternen auf der Memory Card),
Hack'n'Slash (Action in der dritten Person durch eine Hafenstadt im Nebel, Hellebarde mit Schlagkette, Rolle und Parade, zwei Endgegner, Rast am Brunnen mit Memory Card),
Dungeon Crawler (drei Sohlen einer Silbergrube im Jahr 1897 Feld für Feld in der Ego-Perspektive, drei Bergleute mit eigenen Werkzeugen, verschollene Kumpel retten, Rast im Förderkorb mit Memory Card),
Schleichspiel (Park, Villa und Galerie im Jahr 1928 schräg von oben, Wachen mit Sichtkegeln und Runden, Licht und Schatten, Geräusche, Verstecke, Dietrich und Tresor),
Beat'em up (Hafen, Markthalle und Jahrmarkt im Jahr 1986 von vorn, allein oder zu zweit, Schlagketten, Griffe und Würfe, drei Endgegner, Kisten mit Essen),
Rallye (drei Wertungsprüfungen auf Schotter, Asphalt und Schnee zwischen 420 und 1314 m Höhe, Fahrphysik mit Federn, Wanken und Reifen je Untergrund, Sprünge, Beifahrer mit Aufschrieb, Gesamtwertung gegen sieben Konkurrenten),
Rollenspiel (zwei Dörfer, Wald und Moor in 3D schräg von oben, Welt und Dialoge als Text mit einer kleinen Skriptsprache, acht Aufträge, Läden und Ausrüstung, Gruppe aus drei Helden, Kämpfe rundenweise nach Tempo, Memory Card),
Skateboard (Freibad, Güterbahnhof und Marktplatz am Abend, Parks als Bauteile mit Quarterpipes, Becken, Treppen und Geländern, Ollies, Flips, Grabs, Grinds, Lip-Tricks und Manuals in Combos, je Park neun Ziele, Memory Card),
Spiel auf zwei CDs (eine Bildergeschichte, Kapitel 2 liegt auf CD 2, mit Bildschirm „Bitte CD 2 einlegen“).

Neben PSYQ unterstützt die IDE auch das freie **PSn00bSDK** (Vorlage „Hallo Welt (PSn00bSDK)“, eigene
Snippets mit dem Präfix `pn`, Vervollständigung aus den PSn00bSDK-Headern). Die Hilfsbibliothek ps1lib läuft
mit beiden SDKs (`ps1lib/sdk.h` gleicht die Unterschiede aus). Deshalb lassen sich alle Spielvorlagen wahlweise
mit PSYQ oder PSn00bSDK anlegen (Auswahl „SDK“ im Dialog „Neues Projekt“), und die ps1lib-Snippets stehen in
beiden Projektarten zur Verfügung. Das SDK eines Projekts steht in den Projekteinstellungen.

## Installation auf einem neuen Rechner

**Installieren (empfohlen):** In PowerShell

```
irm https://raw.githubusercontent.com/MoeRonimoe/PS1-IDE/main/scripts/install.ps1 | iex
```

oder auf GitHub „Code › Download ZIP“, entpacken und `install.cmd` doppelklicken. Die IDE landet in
`%LOCALAPPDATA%\Programs\PS1 IDE` (keine Administratorrechte nötig), mit Verknüpfungen im Startmenü und auf
dem Desktop. Entfernen lässt sie sich über „Einstellungen › Apps“ – Projekte bleiben dabei erhalten.

**Ohne Installation** (zum Ausprobieren oder Mitentwickeln):

```
git clone https://github.com/MoeRonimoe/PS1-IDE.git
cd PS1-IDE
start.cmd
```

(oder die entpackte ZIP mit `start.cmd` starten). `start.cmd` und der Installer erledigen beim ersten Start
alles Nötige:

- Ist kein Node.js ab Version 18 installiert, lädt es eine portable Version nach `.tools\node`
  (Prüfsumme wird kontrolliert, am System wird nichts verändert).
- `npm install` für die Abhängigkeiten (Electron, Monaco, esbuild).
- Baut die Oberfläche und startet die IDE.

Die PS1-Toolchain (GCC für MIPS, PSYQ, mkpsxiso, psxavenc, PCSX-Redux, bei Bedarf PSn00bSDK und GDB) lädt die IDE beim ersten Start
selbst herunter (Seite „Toolchain“). Ohne Internet geht das über ein Offline-Paket
(`node src/cli.js export-offline` / `import-offline`).

Einstellungen, Toolchain und Downloads liegen in `%APPDATA%\PS1IDE`, nicht im Programmordner.

## Vorgerenderte Hintergründe mit Blender

Die Vorlage „Survival-Horror (feste Kameras)“ bringt eine Blender-Szene mit (`blender/level.blend`). Darin
stehen Räume, Kameras, Boden, Kamerazonen, Auslöser, Türen und Marken (Startpunkt, Gegenstände, Gegner).
**Build › Blender-Szene › Exportieren** rendert jedes Kamerabild mit Cycles (320 × 240, gedithert auf
15 Bit), dazu Masken für Möbel, hinter denen Figuren verschwinden sollen, und schreibt Kameras und
Kollision als `src/level.c`/`level.h`. Die Kamerabilder kommen als TIM auf die CD; das Spiel lädt beim
Betreten eines Raums alle seine Bilder. „Nur Daten exportieren“ überspringt das Rendern (schnell, wenn nur
Boden, Zonen oder Marken verschoben wurden), „In Blender öffnen“ öffnet die Szene.

Blender (ab 4.2, kostenlos von blender.org) installiert die IDE nicht selbst: auf der Seite „Toolchain“ den
Pfad zu `blender.exe` angeben, falls er nicht gefunden wird. Die Regeln für die Szene (Namen der
Objekte und Sammlungen) stehen am Anfang von `blender/ps1_export.py` und im Textblock „LIESMICH“ der Szene.

## Level mit Sektoren (Ego-Perspektive)

Der Asset-Typ **Level (OBJ mit Sektoren)** macht aus einer OBJ-Datei einen begehbaren Level: Jedes Objekt
bzw. jede Gruppe ist ein Sektor (Raum, Gang, Hof). Beim Konvertieren rechnet die IDE die Kollision (Böden,
Wände, Decken) und von vielen Blickpunkten aus, welche Sektoren man von welchem aus sehen kann (PVS). Große
Sektoren werden in Teilstücke zerlegt, damit das Spiel sie einzeln wegschneiden kann. Im Spiel lädt das
ps1lib-Modul `level` die Datei; `level_draw` zeichnet nur die sichtbaren Sektoren, `level_move` lässt
Figuren laufen, Stufen steigen und an Wänden entlanggleiten, `level_raycast` prüft Schüsse und Sichtlinien.
Die Vorlage „Ego-Shooter (3D)“ zeigt alles zusammen.

## 2D-Level als Text

Die Vorlage „Jump'n'Run (2D)“ beschreibt ihre Level in `src/levels.h` als Zeilen aus Zeichen: Jedes
Zeichen ist eine 16×16-Kachel aus `assets/tiles.png` oder ein Objekt (Start, Laterne, Funke, Gegner,
Plattform …). Die Legende steht am Anfang der Datei. Straße, Mauern und Dächer bekommen ihre obere Kante
automatisch. Zum Ausprobieren eigener Level im Spiel SELECT gedrückt halten: Dann fliegt Mira ohne
Kollision mit dem Steuerkreuz durch den Level.

Für ein eigenes Jump'n'Run von Grund auf gibt es die Snippets der Kategorie „Jump'n'Run (2D)“: `ps1jump`
bringt eine Figur mit Sprungphysik und Kachel-Kollision samt kleiner Beispielkarte mit. Darauf bauen
Kamera (`ps1camplat`), bewegte Plattform (`ps1movplat`), Gegner zum Plattmachen (`ps1stomp`) und
Animation der Figur (`ps1jumpanim`) auf. Parallax-Hintergrund (`ps1parallax`) und Lichtschein
(`ps1glow`) funktionieren auch allein.

## Puzzle-Level prüfen

Die Level der Vorlage „Puzzle (2D)“ stehen in `src/levels.h`, ebenfalls als Text (die Legende steht am
Anfang der Datei). `node tools/gen-assets/puzzle-levels.js --check` löst alle Level aus
`tools/gen-assets/puzzle-levels.js` und meldet, ob jedes lösbar ist, wie viele Lösungen es gibt und wie
viele Züge mindestens nötig sind; mit einem Vorlagen-Ordner als Argument schreibt es `levels.h` samt
diesem Zielwert neu.

Für eigene Raster-Puzzles gibt es die Snippets der Kategorie „Puzzle & Raster“: `ps1grid` bringt ein
Spielfeld mit Cursor (Tastenwiederholung, gleitet weich) und Zeichnen ohne Textur mit. Darauf bauen
Rückgängig und Wiederholen (`ps1undo`), gleiche Steine finden (`ps1match`, Gruppen per Flood-Fill und
Dreier-Reihen), Nachfallen mit Nachschub von oben (`ps1fall`), Lichtstrahl mit Spiegeln und Teilern
(`ps1beam`) und Kisten schieben (`ps1push`) auf; die Beispiel-Level der beiden letzten sind mit einem Löser
geprüft. Die Levelauswahl mit Freischalten und Fortschritt auf der Memory Card (`ps1levelsel`) funktioniert
auch allein.

## Shoot'em-up: Boden und Angriffswellen

Die Vorlage „Shoot'em-up (2D)“ holt Boden und Gegner aus `src/stages.h`. Jede Stufe ist eine Text-Karte
mit 16 Spalten; ein Zeichen gibt die Höhe eines Eckpunkts an (`.` unten, etwa Wasser, `,` Mitte wie Eis,
Fels oder Stahlplatten, `#` oben wie Schnee oder Mauern). Kleinbuchstaben setzen Verzierungen,
Großbuchstaben Geschütze, Panzer, Kreuzer und Kisten; die Legende steht am Anfang der Datei. Welche Kachel
zwischen vier Eckpunkten liegt, sucht das Spiel selbst aus („Dual Grid“), deshalb bekommt jede Küstenlinie
von allein ihre Kanten. Die Angriffswellen stehen als Tabelle daneben: Reihe, Gegner, Flugbahn, Position,
Anzahl, Abstand und was jeder davon fallen lässt. `node tools/gen-assets/shmup-levels.js <Vorlagen-Ordner>`
erzeugt Karten und Wellen neu, `tools/gen-assets/shmup-art.js` die Grafik samt `src/atlas.h`.

## Rhythmusspiel: Noten im Takt der Musik

In der Vorlage „Rhythmusspiel (2D)“ ist die Musik die Uhr: `music_time()` aus ps1lib liefert die Zeit im
laufenden XA-Stück in Millisekunden, gemessen an der Stelle, die das CD-Laufwerk gerade liest. Bis die CD
angelaufen ist, bleibt die Zeit bei 0, bei einer Pause steht sie still, und weil sie sich nicht nach dem
Bildzähler richtet, laufen Noten und Musik auch nach ruckelnden Bildern nicht auseinander. Die Noten
stehen in `src/charts.h`: Zeitpunkt in Sechzehnteln, Spur und Haltelänge, pro Lied für LEICHT, NORMAL und
SCHWER. `node tools/gen-assets/rhythm-songs.js <Vorlagen-Ordner>` erzeugt Musik (OGG) und Noten aus
derselben Partitur, deshalb liegt jede Note auf einem Ton; mit `--check` zeigt es nur, wie viele Noten
jede Schwierigkeit hat. Den Versatz zwischen Bild und Ton (Fernseher, Anlage) stellt man im Titelmenü
ein oder lässt ihn messen: Zu einer Klick-Spur drückt man zwölfmal im Takt.

## Musik aus SoundFont und MIDI

Neben XA-Musik von der CD kann die Musik auch als Noten kommen, die der Soundchip selbst spielt. Die
Instrumente kommen aus einem SoundFont (`.sf2`, Asset-Typ „SoundFont (SF2) → Instrumente“), die Stücke aus
MIDI-Dateien (`.mid`, „MIDI → Song“). Beim Bauen macht die IDE aus dem SoundFont SPU-Samples für den
Soundspeicher und aus jeder MIDI-Datei eine kurze Notenliste von wenigen KB. Das Modul `ps1lib/seq`
spielt sie mit beiden SDKs ab. Es braucht keine CD und kaum Rechenzeit; das Tempo folgt dem Bildzähler
und bleibt auch bei Rucklern gleich.

```c
static SeqBank band;
sound_init();
seq_load_bank((const u_char *)ASSET_BAND, &band);      /* Samples in den Soundspeicher */
seq_play((const u_char *)ASSET_TITEL, &band, 1);       /* 1 = endlos wiederholen */
...
seq_update();                                          /* einmal pro Bild */
```

- **Übernommen werden:**
  - aus dem SoundFont: Tastenbereiche, Grundton und Stimmung, Lautstärke, Panorama, Schleifen, die
    Lautstärke-Hüllkurve als ADSR des Soundchips und Exklusiv-Gruppen (offene und geschlossene Hi-Hat);
  - aus dem MIDI: Noten, Programm- und Bankwechsel, Lautstärke (7), Panorama (10), Expression (11),
    Sustain (64), Pitch Bend mit seinem Bereich, Tempowechsel und Taktart. Kanal 10 ist das Schlagzeug.
- **Nicht übernommen werden** Filter, LFOs, Modulatoren und Effekte eines SoundFonts.
- **Platz sparen:**
  - Die Samples werden auf höchstens 22050 Hz gebracht (einstellbar).
  - Die Bank enthält nur die Instrumente, die die MIDI-Songs des Projekts spielen, auf Wunsch sogar nur
    die gespielten Tasten.
  - Ab 448 KB warnt die IDE, denn der Soundspeicher hat 512 KB.
- **Schleifen:** Die Marker „loopStart“ und „loopEnd“ im MIDI (oder Controller 111 als Anfang) legen die
  Schleife fest; ohne sie wiederholt sich das ganze Stück.
- **Marker:** Andere Marker stehen in `assets.h` als `ASSET_<SONG>_MARK_<NAME>` und melden sich im Spiel
  mit `SEQ_EV_MARK`. `seq_events()` meldet außerdem jeden Schlag und jeden neuen Takt.
- **Stimmen:** Die Musik nimmt die Stimmen 8–23 (`seq_voices`); die Soundeffekte von `sound_fx` bleiben
  auf 0–7.
- **Steuerung im Spiel:**
  - `seq_fade` blendet aus, `seq_speed` und `seq_transpose` machen die Musik schneller und höher.
  - `seq_channel_volume` blendet einzelne Kanäle ein und aus.
  - `seq_note_on` spielt einzelne Noten mit den Instrumenten, z. B. für Jingles.

Die Snippets unter „Audio“ zeigen das: `ps1seq` (laden und abspielen), `ps1seqswitch` (Song wechseln mit
Ausblenden), `ps1seqlayers` (Musik in Ebenen), `ps1seqbeat` (im Takt), `ps1seqjingle` (Jingle aus
einzelnen Noten) und `ps1seqtempo` (schneller und höher).

Die Vorlage „Jump'n'Run (2D)“ spielt so ihre ganze Musik:
- ein Stück je Level, Titel, Abspann und zwei Jingles;
- in der Pause schweigen Bass und Schlagzeug;
- die Laternen leuchten im Takt;
- wenn im Uhrturm die Glocke schlägt (ein Marker im MIDI), glüht der Mond auf.

`node tools/gen-assets/jump-music.js <Vorlagen-Ordner>` erzeugt den SoundFont mit eigenen, dort
synthetisierten Instrumenten (Spieluhr, Celesta, Pizzicato, Flöte, Streicher, Turmglocke, Horn und ein
Schlagzeug mit Holzblöcken für die Uhr) und die MIDI-Dateien. Mit `--check` zeigt es außerdem Länge,
Schleife und Stimmen jedes Stücks und den Platz der Bank im Soundspeicher.

## Spiele auf mehreren CDs

In den Projekteinstellungen steht unter „CD-Image“ die **Anzahl CDs** (1 bis 4). Bei mehr als einer CD baut
die IDE für jede CD ein eigenes Image (`<name>_cd1.bin/.cue`, `<name>_cd2.bin/.cue` …) und eine Liste
`<name>.m3u` für Emulatoren, die selbst wechseln können. Das Programm und `SYSTEM.CNF` kommen auf jede CD,
deshalb startet das Spiel von jeder. Bei jedem Asset auf der CD wählst du **Auf CD**: „Auf jeder CD“ oder
„Nur auf CD n“. Jede CD bekommt den Volume-Namen `<VOLUME>_n`; `assets.h` enthält dazu `DISC_COUNT`,
`DISC_VOLUME` und zu jeder Datei `DISC_<NAME>_CD`. Sinkt die Anzahl CDs, kommen Dateien für eine CD, die es
nicht mehr gibt, mit einer Warnung auf die letzte CD.

Im Spiel erkennt ps1lib (`disc.h`) die eingelegte CD am Volume-Namen: `disc_number(DISC_VOLUME)` beim Start,
`disc_poll(DISC_VOLUME)` einmal pro Bild auf einem Wechsel-Bildschirm (wartet nie und meldet auch
`DISC_OPEN` und `DISC_OTHER`). Nach dem Wechsel liest ps1lib das Verzeichnis der CD neu, `disc_load`,
`music_play` und `video_play` finden dann die Dateien der neuen CD (`CdSearchFile` allein sieht noch die
alte). Vor `disc_poll` und `disc_load` die Musik mit `music_stop()` anhalten, denn das Laufwerk kann nur
streamen oder lesen. Fertige Bausteine: die Snippets `ps1discswap` („Bitte CD 2 einlegen“), `ps1discboot`
und `ps1discload`, und die Vorlage „Spiel auf zwei CDs (Bildergeschichte)“.

Während das Spiel im Emulator läuft, wechselst du die CD über **Build › CD wechseln** oder die CD-Auswahl in
der Werkzeugleiste. Die IDE startet PCSX-Redux dafür mit seinem GDB-Server (wie beim Debuggen) und legt die
CD mit dessen Befehl `mountcd` ein. Der GDB-Server nimmt Verbindungen auf allen Netzwerkanschlüssen an. Fragt
die Windows-Firewall beim ersten Start nach PCSX-Redux, wähle „Abbrechen“: Die IDE verbindet sich über
`127.0.0.1`, das sperrt die Firewall nicht, andere Rechner im Netz bleiben aber draußen. PCSX-Redux meldet dem
Spiel beim Wechsel keinen offenen Deckel, das Spiel sieht direkt die neue CD.

## Rundenstrategie: Karten und Regeln

Die Vorlage „Rundenstrategie (3D)“ baut das Spielbrett beim Laden einer Schlacht aus zwei Text-Karten pro
Schlacht (oben in `src/main.c`, Tabelle `maps`): eine für das Gelände (`.` Wiese, `:` Weg, `w` Wald,
`~` Wasser, `=` Brücke, `h` Dorf, `^` Fels) und eine mit der Höhe jedes Feldes (Ziffern 0 bis 3).
Daraus entsteht mit `mesh_init` und `mesh_quad` ein Mesh mit Oberseiten und Seitenwänden, wo die Höhe
springt. Liegen zwei Nachbarn mehr als eine Stufe auseinander, trennt sie eine Klippe. Zugweite,
Angriffsfelder, Weg und Cursor färben nur die Oberseiten um. Zu jeder Schlacht gehört eine Liste der
Figuren mit Mannschaft, Art, Feld und einem Wachen-Kennzeichen: Wachen bleiben stehen, bis Blau in ihre
Nähe kommt. Die Regeln stehen in drei Tabellen daneben: `terrain` (Verteidigung und Zugkosten zu Fuß,
zu Pferd und auf Rädern), `kinds` (Lebenspunkte, Angriff, Verteidigung, Zugweite und Reichweite) und
`bonus` (Waffenvorteil). Die Figuren und die Deko kommen aus `tools/gen-assets/models.js`
(`fussvolk_b`, `reiter_r`, `tanne`, `haus` …). Logo, Ziffern und Rauch erzeugt
`tools/gen-assets/strategy-art.js`, Musik und Geräusche `tools/gen-assets/strategy-sound.js`.

Für eigene Taktikspiele gibt es die Snippets der Kategorie „Taktik & Spielbrett (3D)“: `ps1board` baut ein
Spielbrett mit Höhen aus zwei Text-Karten, mit Markierungen, einem Cursor, der der Blickrichtung folgt, und
einer Kamera, die sich in 90-Grad-Schritten dreht. Darauf bauen die Zugweite mit Dijkstra samt Weg
(`ps1reach`), Figuren mit Angriffsfeldern und Gefahrenzone (`ps1danger`), eine Figur, die den Weg Feld für
Feld abhüpft (`ps1hop`), Schaden mit Gegenschlag und Vorschau (`ps1damage`) und eine Gegner-KI (`ps1tacai`)
auf.

## Rundenkampf-RPG: Werte und Kämpfe

Die Vorlage „Rundenkampf-RPG (3D)“ hält alle Regeln in Tabellen oben in `src/main.c`: `skills` (Techniken,
Zauber, Gegenstände und die Angriffe der Monster mit Art, Ziel, Element, Stärke, MP-Kosten, Stufe und
Wartezeit), `heroDefs` (Werte der Helden auf Stufe 1 und ihr Zuwachs je Stufe), `xpNext` (Erfahrung bis
zur nächsten Stufe), `monDefs` (Werte, Schwächen und Resistenzen, Spezialangriffe mit Wahrscheinlichkeit)
und `stages` (die sechs Kämpfe mit Monstern, Himmel, Boden, Deko und Beute). Wer dran ist, entscheidet die
Wartezeit: Jede Figur wartet nach ihrem Zug `1200 × Wartezeit-Prozent / 100 / Tempo`, die kleinste Wartezeit
ist als Nächstes dran. Die Leiste oben rechnet das für die nächsten acht Züge voraus, und beim Wählen eines
Befehls zeigt ein Pfeil, wann der Held danach wieder dran ist. Helden, Steinwächter und Schattenritter sind
Figuren mit elf Bones. Ihre Posen stehen als Tabelle in Grad in `poses` und werden weich überblendet. Die
kleinen Monster sind feste Meshes, die per Matrix gestaucht und geneigt werden. Die Figuren und die Deko kommen
aus `tools/gen-assets/models.js` (`runa`, `elio`, `ilva`, `ritter`, `waechter`, `moosling`, `kaefer`,
`irrlicht`, `wolf` …), das beim Erzeugen auch die Gelenkpunkte für die `SkelBone`-Tabellen ausgibt.
Logo, Effekte, Schadenszahlen und Porträts erzeugt `tools/gen-assets/battle-art.js`, Musik und Geräusche
`tools/gen-assets/battle-sound.js`.

Für eigene Rundenkämpfe gibt es die Snippets der Kategorie „Rundenkampf (RPG)“: `ps1ctb` bringt die
Kämpfer (`btUnits`), die Zugreihenfolge nach Tempo mit Vorschau-Leiste und Ereignisse, über die die anderen
Bausteine miteinander reden. Darauf bauen Regeln mit Fähigkeiten und Gegner-KI (`ps1btrules`), das
Kampfmenü mit Zielwahl (`ps1btmenu`), das Kampffeld in 3D mit Kamera über die Schulter (`ps1btfield`),
Schadenszahlen als Popups (`ps1btpopup`) und Effekte (`ps1btfx`) auf. `ps1levelup` rechnet Erfahrung,
Stufen und neue Fähigkeiten. Wer `ps1btmenu`, `ps1btfield`, `ps1btpopup` und `ps1btfx` nacheinander in
die Hauptschleife einfügt, hat einen spielbaren Kampf; die Grund-Snippets fügt die IDE dabei selbst mit ein.

## Action-Adventure: Räume und Rätsel

Die Vorlage „Action-Adventure (3D)“ beschreibt jeden Raum als Text-Karte mit 13 × 9 Kacheln in
`roomMap` oben in `src/main.c` (`#` Wand, `.` Boden, Leerzeichen Grube, `B` Block, `O` Druckplatte, `T`
Fackel, `C` Truhe, `m` Moosling … die Legende steht über der Tabelle). Daraus baut `room_mesh()` beim
Betreten ein Mesh mit Boden, Wänden und Grubenrändern, texturiert aus dem Kachel-Atlas `kacheln.png`. Das
Licht der Fackeln wird in die Eckfarben gebacken und neu gerechnet, sobald eine Fackel angeht oder ausgeht.
Türen liegen immer in der Mitte einer Seite und stehen in der Tabelle `doors`: welche zwei Räume sie
verbinden, ob sie offen sind, einen kleinen oder großen Schlüssel brauchen, aus Wurzeln bestehen (Feuer)
oder ein Gitter sind, und in welchem Raum sie sich hinter Fenn schließen, bis er geschafft ist. `roomGrid`
legt fest, wo die Räume auf der Karte des Tempels liegen; daraus ergibt sich auch, wohin die Kamera beim
Raumwechsel gleitet. Was in einer Truhe liegt, steht in `roomDefs`, das Ereignis eines Raumes (Platte
gedrückt, alle Gegner besiegt, vier Fackeln brennen, Endgegner besiegt) löst `event_done()` aus. Der
Spielstand merkt sich nur Bits je Raum und Tür und passt in wenige Byte. Fenn ist eine Figur mit elf Bones und
Posen als Tabelle in Grad (`poses`). Die Modelle kommen aus `tools/gen-assets/models.js` (`fenn`,
`panzerkaefer`, `wurzstock`, `ranke` …), Kacheln, Effekte, HUD und Logo aus
`tools/gen-assets/adventure-art.js`, Musik und Geräusche aus `tools/gen-assets/adventure-sound.js`.

Für eigene Abenteuer gibt es die Snippets der Kategorie „Action-Adventure (3D)“: `ps1advroom` baut einen
Raum aus einer Text-Karte (Wände, Gruben, Türen, Fackeln mit eingebackenem Licht, Blöcke, Truhen, Säulen,
Gitter), dazu einen Helden aus Quadern, der an Kanten entlanggleitet, und die schräge Kamera. Darauf bauen
mehrere Räume mit Türen und Kamerafahrt (`ps1advdoors`), Schwert, Rolle und hüpfende Gegner
(`ps1advsword`), Blöcke, Druckplatten, Gitter und Gruben zum Füllen (`ps1advblock`), Feuerball und
Fackel-Rätsel (`ps1advfire`) und Truhen mit Fund über dem Kopf und Textfenster (`ps1advchest`) auf;
`ps1advmap` zeigt in der Pause eine Karte der besuchten Räume. Alle zusammen ergeben einen kleinen
spielbaren Tempel; die Grund-Snippets fügt die IDE beim Einfügen selbst mit ein.

## Minigolf: Bahnen und Ballphysik

Die Vorlage „Minigolf (3D)“ liest ihre neun Bahnen aus `src/holes.h`. Jede Bahn ist eine Text-Karte
(Zeile 0 liegt im Norden, eine Kachel ist 32 Einheiten breit: `.` und `,` Teppich, `s` Sand, `~` Wasser,
`w` Brücke, `@` Abschlag, `O` Loch, `#` Bande, `A`–`D` schräge Bande, `b` Pfosten, `M` Windmühle,
Buchstaben für Bäume, Büsche, Bänke …) und hat eine Höhe für jede Kachelecke. Hänge, Hügel, Rampen und
Trichter entstehen so allein aus den Ecken; jede Kachel besteht aus zwei Dreiecken, genau wie die GPU das
Viereck teilt, und die Physik rechnet auf denselben Dreiecken. Die Datei erzeugt
`node tools/gen-assets/golf-holes.js <Vorlage>` aus kurzen Bauanweisungen (Rechtecke, Rampen, Buckel,
Hindernisse); `--print` zeigt Karten und Höhen. Banden um die Bahn und die Höhe der Ecken neben der Bahn
ergänzt das Skript selbst. Bewegliche Hindernisse (Kreisel, Windmühlenflügel, Ente) stehen in
`holeNObjs`. Die Konstanten der Physik (`GRAV`, `DRAG`, `F_ROLL`, `F_SAND`, `V_MAX`, `V_CUP`,
`E_WALL` …) stehen oben in `src/main.c`. Modelle kommen aus `tools/gen-assets/models.js` (`wimpel`,
`muehle`, `fluegel`, `kreisel`, `ente`, `schlaeger`, `parkbaum` …), Logo und Schriftzüge aus
`tools/gen-assets/golf-art.js`, Musik und Geräusche aus `tools/gen-assets/golf-sound.js`.

Für ein eigenes Minigolf gibt es die Snippets der Kategorie „Minigolf (3D)“: `ps1golf` baut eine Bahn aus
einer Text-Karte mit einer Höhe je Kachelecke, dazu die ganze Ballphysik (Hänge, Sand, Banden, Pfosten,
Schanzen, Wasser, Loch mit Rand), einen rollenden Ball und den Ablauf mit Zielen, Schlag und Einlochen;
zwei Beispielbahnen sind dabei. Darauf bauen Zielen mit Pfeilen, pendelndem Kraftbalken und Putter
(`ps1golfaim`), eine Ballkamera mit Überblick, Flug über die Bahn und Kreis um das Loch (`ps1golfcam`),
Kreisel und eine Windmühle mit Tunnel, die durchsichtig wird, wenn sie die Sicht versperrt
(`ps1golfobst`), eine Zählkarte für bis zu vier Spieler mit Endstand (`ps1golfcard`) und eine Vorschau
der Ballbahn mit der echten Physik (`ps1golfpreview`) auf. Die Snippets hängen sich über Haken
(`golfCamHook`, `golfCollideHook`, `golfStepHook`, `golfDoneHook`) an die Grundlage; die IDE fügt sie beim
Einfügen selbst mit ein.

## Flipper: der Tisch als Daten

Die Vorlage „Flipper (3D)“ liest ihren Tisch aus `src/table.h`: Wände als Strecken mit Dicke und Material
(Holz, Gummi, Metall, Schleuder, Klappe, Fallziel, Glocke), Pfosten und Bumper als Kreise, Kontakte im
Boden als Linien, die Lampen mit Lage, Größe und Farbe, der Weg der Drahtrampe mit Höhen und ein Raster
aus 64 × 64 großen Zellen, das zu jeder Zelle die nahen Wände auflistet. Die Datei erzeugt
`node tools/gen-assets/pinball-table.js <Vorlage>` aus der Beschreibung des Tisches oben im Skript; es malt
dabei auch das Spielfeld (`assets/tisch.png`, 256 × 512 in 8 bpp, zwei Texture Pages untereinander) und
baut Wände, Gummis und Rampe als Meshes. `--sim` probiert Abschuss und Flipperschüsse in einer kleinen
Simulation mit denselben Regeln wie das Spiel und zeigt, wo sie landen, `--angles` schießt von den Flippern
aus in allen Winkeln, `--stuck` sucht Stellen, an denen eine Kugel liegen bleibt, und
`node tools/gen-assets/pinball-table.js karte.png --map` zeichnet die Kollision von oben. Die Konstanten der
Physik (`GRAV`, `VMAX`, `FL_W_UP`, `E_FLIP`, `KICK_BUMPER`, `elast[]` …) stehen in `src/main.c` unter
„Kugeln und Physik“, die Regeln (Punkte, Stunden, Multiball, Bonus) in den `ev_…`-Funktionen unter
„Regeln“. Modelle kommen aus `tools/gen-assets/models.js` (`flipper`, `bumper`, `fallziel`, `glocke`,
`unruh`, `kuckucksuhr` …), Logo, Ziffern und Wörter aus `tools/gen-assets/pinball-art.js`, Musik und
Geräusche aus `tools/gen-assets/pinball-sound.js`.

Für einen eigenen Flipper gibt es die Snippets der Kategorie „Flipper (3D)“, ganz ohne Grafik-Dateien:
`ps1pin` trägt den Tisch im Setup als Daten ein (Wände mit `pin_seg` und `pin_wall`, Pfosten und Bumper
mit `pin_circle`, Kontakte mit `pin_trigger`, Lampen mit `pin_lamp`) und baut daraus beim ersten Bild
Meshes mit eingebackenem Licht und das Raster für die Kollision. Dazu kommen die Kugelphysik der Vorlage,
Flipper, Stößel, Einweg-Klappe, drei Bumper, zwei Schleudern, Rütteln mit TILT, zwei Kameras und der
Ablauf mit drei Kugeln. Darauf bauen vier Bahnen oben, deren Lichter die Flipper verschieben, Fallziele
und der Bonus-Multiplikator (`ps1pintargets`), eine Drahtrampe auf einer Catmull-Rom-Kurve und eine Unruh
(`ps1pinramp`), Mulde, Multiball, Jackpot und Kugelretter (`ps1pinmulti`), eine Punktmatrix-Anzeige mit
eigener 5 × 7-Schrift (`ps1pindmd`) sowie Bonus am Kugelende und Bestenliste mit Namen (`ps1pinbonus`)
auf. Die Zusätze melden sich mit `pin_addon()` an (Haken für Treffer, Kontakte, Schritte, Zeichnen,
Kugelverlust und Spielende); `pinEvents` sagt, was im Bild passiert ist, etwa für Klänge.

## Tower Defense: Karten, Wellen und Türme

Die Vorlage „Tower Defense (3D)“ (KERNWACHT) beschreibt ihre drei Karten in `src/main.c` unter „Karten“:
je zwölf Zeilen Text mit einer Legende (`.` Bauplatte, `=` Weg, `S`/`T` Tunnel, `K` Kern, `#` Fels,
`^` hoher Fels, `*` Kristalle), dazu die Wellen als kurze Texte wie `"6K - 2P"` (Anzahl und Art, `-` ist
eine Pause von zwei Sekunden), das Startgeld und wie stark die Lebenspunkte der Gegner von Welle zu Welle
steigen. Beim Laden entstehen daraus das Spielfeld als ein Mesh mit Wänden zwischen den Höhen und die Wege:
Eine Breitensuche vom Kern aus gibt jedem Wegfeld seinen Abstand, und jeder Käfer geht zum Nachbarn mit
dem kleineren Abstand. So treffen sich auch zwei Eingänge. Die Turmarten (Kosten, Reichweite, Schaden und
Nachladen je Stufe) stehen in `tkinds[]`, die Gegner (Lebenspunkte, Tempo, Panzerung, Kopfgeld, Schaden am
Kern, fliegt oder nicht) in `ekinds[]`. Modelle kommen aus `tools/gen-assets/models.js` (`sockel`,
`laser_1` … `blitz_3`, die Käfer mit vier Bildern Laufanimation, `drohne`, `reaktor` …), Logo, Ziffern und
Symbole aus `tools/gen-assets/defense-art.js`, Musik und Geräusche aus `tools/gen-assets/defense-sound.js`.

Für ein eigenes Tower Defense gibt es die Snippets der Kategorie „Tower Defense (3D)“, ganz ohne
Grafik-Dateien: `ps1td` liest eine Karte aus zwölf Zeilen Text, baut daraus das Spielfeld-Mesh und die Wege
(Breitensuche vom Kern) und bringt Wellen als kurze Texte, zwei Käfer, den Pulslaser, Bau- und Turmmenü
mit Aufrüsten, Verkaufen und Zielwahl, die drehbare Kamera, Reichweiten als Ringe und doppeltes Tempo mit.
Turm- und Gegnerarten meldet man mit `td_tower_kind()` und `td_enemy_kind()` an. Darauf bauen Mörser,
Kryofeld und Blitzspule (`ps1tdtowers`), Panzer, Drohnen, Mutterkäfer mit Larven und der Brecher als
Endgegner (`ps1tdenemies`), additive Lichter, Funken, Schrott und aufsteigende Zahlen aus einer Textur,
die erst zur Laufzeit im VRAM entsteht (`ps1tdfx`), sowie drei Karten mit Kartenwahl, Schwierigkeit und
Sternen (`ps1tdmaps`) auf. Die Zusätze melden sich mit `td_addon()` an (Haken für Start, Schritt,
Zeichnen, HUD, Treffer, Zerstörung, Schuss, Kern-Treffer, Welle und Spielende); `tdEvents` sagt, was im
Bild passiert ist, etwa für Klänge.

## Hack'n'Slash: Gebiete, Kreaturen und Kampf

Die Vorlage „Hack'n'Slash (3D)“ (MORGENGRAUEN) spielt in drei Gebieten (Hafen, Altstadt, Domberg). Sie sind
Level-Assets („Level (OBJ mit Sektoren)“) mit Kollision, Sektoren und vorberechneter Sichtbarkeit und
entstehen mit `tools/gen-assets/slash-level.js` aus Text-Karten: ein Zeichen ist ein Feld von 2 × 2 m
(`.` Pflaster, `,` Matsch, `p` Planken, `s` Steinplatten, `~` Wasser, `^` Treppe, `#` Fachwerkhaus,
`S` Steinhaus, `W` Lagerhaus, `M` Stadtmauer, `K` Dom, `_` niedrige Mauer, `D` Durchgang unter einem
Haus), dazu auf Wunsch eine Karte mit Höhen. Das Skript backt Mondlicht mit Schatten, Gaslaternen und
erleuchtete Fenster in die Eckfarben, prüft per Breitensuche, ob der Ausgang erreichbar ist und nichts in
einer Wand steht, und schreibt `src/levels.h` mit Start, Ausgang, Kampfplatz, Kreaturen, Brunnen,
Gegenständen und Lichtern. Im Spiel stehen die Angriffe in `attacks[]` (Ausholen, Schlag und Ausklingen in
Schritten, Schaden, Ausdauer, Reichweite, Winkel), die Kreaturen in `kinds[]` (Leben, Tempo, Sicht,
Reichweite, wie leicht ein Treffer sie unterbricht, Schaden und die Zeiten ihres Angriffs) und die Posen in
Grad je Bone (`heroPoses`, `monPoses`, `houndPoses`). Modelle kommen aus `tools/gen-assets/models.js`
(`wendel`, `gebannter`, `hund`, `schlachter`, `wasserspeier` …), Logo, Symbole und Lichtflecken aus
`tools/gen-assets/slash-art.js`, Musik und Geräusche aus `tools/gen-assets/slash-sound.js`.

Für ein eigenes Hack'n'Slash gibt es die Snippets der Kategorie „Hack'n'Slash (3D)“, ganz ohne
Grafik-Dateien: `ps1slash` liest eine Arena aus 30 Zeilen Text (`#` Mauer, `B` Block, `.` Pflaster,
`,` Erde, `L` Laterne, `S` Start, Buchstaben für Kreaturen) und baut daraus Boden und Mauern in Kacheln mit
eingebackenem Mondlicht, Laternenschein und Nebel. Held und Nebelgänger sind Figuren mit Bones aus
Quader-Listen (`hs_figure`). Dazu kommen Schlagkette, schwerer Schlag, Rundumschlag, Rolle, Block, Ausdauer,
Zielerfassung, die Kamera mit Kollision und der Trefferstopp. Eigene Kreaturen meldet man mit
`hs_kind()` an. Darauf bauen auf:
- `ps1slashparry`: Parade, Taumeln und Gnadenstoß.
- `ps1slashfx`: Spur der Klinge, Funken, Lichtschein aus einer Textur, die zur Laufzeit im VRAM
  entsteht, und Öl, mit dem die Klinge brennt.
- `ps1slashfoes`: Nachthund, Fledermaus und Koloss mit Druckwelle.
- `ps1slashboss`: der Torwächter mit Kampfplatz per Breitensuche, Nebeltor, Wut in der zweiten Hälfte
  und Lebensbalken.
- `ps1slashrest`: Brunnen zum Rasten, Heiltränke und Erwachen am letzten Brunnen.

Die Zusätze melden sich mit `hs_addon()` an (Haken für Start, Felder, Schritt, Zeichnen, HUD, Tasten,
Treffer am Helden und an Kreaturen, Tod und Neustart). `hsEvents` sagt, was im Bild passiert ist, etwa für
Klänge.

## Dungeon Crawler: Sohlen, Felder und Kreaturen

Die Vorlage „Dungeon Crawler (3D)“ (SCHICHTWECHSEL) spielt auf drei Sohlen einer Grube. Jede Sohle ist eine
Text-Karte mit 24 × 24 Feldern in `src/levels.h`, ein Feld misst 2,56 m. Die Legende steht oben in der Datei:
- Stöße: `#` Fels, `B` Mauerung, `$` Silbererz, `x` Bruchgestein.
- Strecken: `.` Holzausbau, `,` Fels, `_` Füllort, `:` hohe Halle, `=` Gleis, `%` Schlagwetter, `~` Wasser.
- Dinge: `l` Grubenlampe, `c` Kristall, `o` Trittplatte, `h` Hebel, `P` Pumpe, `H` Hunt, `K` Förderkorb,
  `<` und `>` Fahrten, `n` Tafel, `M` Kumpel, `D` Tür, `W` Wettertür, `L` verschlossene Tür, `G` Gitter.
- Funde: Ziffern `1` bis `7`.
- Kreaturen: `r`, `a`, `k`, `i`, `A`, `Q`, `X`.

Dazu kommen die Verbindungen von Hebel, Platte oder Pumpe zu Gitter oder Wasser und die Texte der Tafeln.
Die Karten entstehen mit `tools/gen-assets/crawl-levels.js`. Das Skript prüft sie auch: geschlossener Rand,
genug Schlüssel, jedes Feld erreichbar, jedes Ding von einem Gang aus zu benutzen, Tafelzeilen kurz genug.

Beim Laden baut das Spiel daraus Sohle, Stöße und Firste als Meshes in Kacheln von 4 × 4 Feldern. Die
Texturen kommen aus einem Atlas, das Licht von Lampen und Kristallen mit Sichtprüfung steckt in den
Eckfarben (`chunk_build`, `light_build`). Die Kreaturen stehen in `kinds[]`: Leben, Schaden, Zeit zum
Ausholen, Ruhe, Tempo eines Schritts und Sichtweite. Sie rücken per Breitensuche vom Trupp aus nach
(`dist_build`). Modelle kommen aus `tools/gen-assets/models.js` (`kumpel`, `kobold`, `alter`, `moench`,
`ratte`, `assel`, `koenigin`, `hunt`, `fp_keilhaue` …). Atlas, Porträts, Symbole und Logo kommen aus
`tools/gen-assets/crawl-art.js`, Musik und Geräusche aus `tools/gen-assets/crawl-sound.js`.

Für einen eigenen Dungeon Crawler gibt es die Snippets der Kategorie „Dungeon Crawler (3D)“, ganz ohne
Grafik-Dateien. Die Grundlage ist `ps1crawl`:
- Ein Gewölbe aus 24 Zeilen Text: `#` Fels, `B` Mauer, `.` Platten, `,` Erde, `D` Tür, `l` Laterne,
  `S` Start und Buchstaben für Kreaturen.
- Daraus entstehen Boden, Wände und Decke als Meshes in Kacheln. Der Fels ist rau, die Mauern bestehen aus
  Quadern, und das Licht der Laternen ist mit Sichtprüfung in die Eckfarben eingebacken.
- Der Trupp geht Feld für Feld und hat drei Mitglieder mit eigener Taste und Abklingzeit.
- Ratten und Wiedergänger sind Figuren aus Quadern (`dc_model`). Sie rücken per Breitensuche nach und
  greifen auch von der Seite an.
- Eigene Arten meldet man mit `dc_kind()` an.

Darauf bauen auf:
- `ps1crawlmap`: Karte mit Sichtlinie, klein oben rechts, groß mit SELECT.
- `ps1crawlswitch`: Hebel, Gitter, Trittplatten, Kisten zum Schieben und Ziehen, Schlüssel und
  verschlossene Türen.
- `ps1crawlfoes`: Spinne mit Netzen, Irrlicht, das zerplatzt, und Steinwächter, der nur beim Ausholen
  verwundbar ist.
- `ps1crawllamp`: Laterne mit Öl, das die Sichtweite bestimmt, und Ölflaschen.
- `ps1crawlitems`: Heiltränke, Riechsalz, Tafeln mit Text und ein Altar als Rastplatz.

Die Zusätze melden sich mit `dc_addon()` an. Es gibt Haken für Start, Felder, Schritt, Zeichnen, HUD,
Tasten, Benutzen, Hinweis, versperrte Felder, Ankunft, Treffer, Tod und Neustart. `dcEvents` sagt, was im
Bild passiert ist, etwa für Klänge.

## Schleichspiel: Ebenen, Wachen und Licht

Die Vorlage „Schleichspiel (3D)“ (KATZENSPRUNG) hat drei Ebenen: Park, Villa und Galerie. Jede ist eine
Text-Karte mit 32 × 32 Feldern in `src/levels.h`, ein Feld misst 1,28 m. Die Legende steht oben in der Datei:
- Hoch (halten Weg und Sicht auf): `#` Wand, `M` Gartenmauer, `H` Hecke, `B` Bücherregal, `c` Statue,
  `U` Springbrunnen, `S` Schrank und `G` Gebüsch als Verstecke, `C` Standuhr, `D` Tür, `Q` verschlossene
  Tür, `E` Ausgang.
- Niedrig (verdecken nur, wer sich duckt): `h` Beet, `T` Tisch, `O` Sofa, `k` Kiste, `o` Kübel, `X` Tresor,
  `P` Gemälde.
- Böden: `.` Rasen oder Parkett, `,` Kies (laut), `_` Teppich (leise), `:` Stein, `=` Dielen (knarren),
  `w` Bretter, `~` Wasser.
- Licht: `l` Lampe, `p` Laterne, `m` Mondlicht durchs Fenster, `s` Lichtschalter, `F` Sicherungskasten.
- Funde: Ziffern `1` bis `9` (Kiesel, Äther, Schlüssel, Notiz und Beute), `@` ist der Start.

Darunter stehen die Wachen: Art (`w` Wachmann, `d` Hund, `b` Diener, `k` Oberwachtmeister mit
Taschenlampe) und Wegpunkte mit Wartezeit und Blickrichtung. Die Karten entstehen mit
`tools/gen-assets/sneak-levels.js`. Das Skript prüft sie auch: geschlossener Rand, jedes Feld erreichbar,
Türen in Wänden, Schalter an Wänden, Wegpunkte auf freien Feldern mit Weg dazwischen, keine Wache zu nah am
Start, Notizen kurz genug.

Beim Laden baut das Spiel daraus Böden, Wände, Hecken und Mauern als Meshes in Kacheln von 4 × 4 Feldern
(`chunk_build`). Das Licht von Lampen und Mond steckt in den Eckfarben. Jede Lampe merkt sich, welche Ecken
sie erhellt, und beim Schalten färbt `light_update` die Flächen nur neu, ohne neu zu bauen. Stehen Wände
zwischen Kamera und Ida, werden sie durchsichtig (`cutaway_update`).

Die Wachen sind Zustandsautomaten (`guard_update`): Runde, Warten, Verdacht, Nachsehen, Umsehen, Alarm,
Suchen, Rückweg, Schlaf, Erwachen, Licht anmachen und Kollegen wecken. Die Werte je Art stehen in
`gkRange`, `gkWalk` und `gkRun`. Wie weit eine Wache Ida gerade sieht, rechnet `guard_range` aus Licht,
Ducken, Rennen, Zustand und Alarmstufe; genau so lang ist auch der Sichtkegel am Boden. Geräusche
(`noise`) breiten sich per Breitensuche aus, geschlossene Türen dämpfen sie. Die Wachen laufen per
Breitensuche zum Ziel (`path_build`). Modelle kommen aus `tools/gen-assets/models.js` (`ida`, `wachmann`,
`kroll`, `diener`, `wachhund`, `tresor`, `standuhr` …), Atlas, Symbole und Logo aus
`tools/gen-assets/sneak-art.js`, Musik und Geräusche aus `tools/gen-assets/sneak-sound.js`.

Für ein eigenes Schleichspiel gibt es die Snippets der Kategorie „Schleichspiel (3D)“, ganz ohne
Grafik-Dateien. Die Grundlage ist `ps1sneak`:
- Ein Lager aus 24 Zeilen Text: `#` Mauer, `B` Regal, `k` Kisten, `f` Fass, `T` Tisch, `l` Laterne,
  `D` Tür, `S` Start, `E` Ausgang. Böden: `.` Dielen, `,` Kies, `_` Teppich, `=` knarrende Dielen,
  `:` Pflaster.
- Daraus entstehen Boden, Mauern, Regale und Kisten als Meshes in Kacheln. Das Licht der Laternen ist mit
  Sichtprüfung in die Eckfarben eingebacken, `sn_lamp_set` färbt beim Schalten nur neu.
- Die Kamera schaut schräg von oben und dreht sich mit L1/R1 in Vierteln. Mauern zwischen Kamera und
  Heldin werden durchsichtig.
- Die Wachen (`SnGuardDef`) laufen Runden aus Wegpunkten mit Wartezeit und Blickrichtung. Ihr Sichtkegel
  ist so lang, wie `sn_guard_range` aus Licht, Haltung, Zustand und Alarm ergibt.
- Verdacht, Alarm mit Pfiff, Suchen und Rückweg. Geräusche (`sn_noise`) tragen um Ecken, geschlossene
  Türen dämpfen sie.
- Eigene Arten von Wachen meldet man mit `sn_kind()` an.

Darauf bauen auf:
- `ps1sneakthrow`: Kieselsteine zum Ablenken mit Zielring, Wurfbogen und Aufprall, den die Wachen hören.
- `ps1sneakhide`: Schrank (`W`) und offene Kiste (`C`) als Verstecke, Äther von hinten (Viereck). Wer
  zusieht, wie die Heldin hineinschlüpft, zieht sie heraus, und Wachen wecken betäubte Kollegen.
- `ps1sneaklights`: Laternen löschen und anzünden. Wachen bemerken gelöschte Laternen und zünden sie
  wieder an.
- `ps1sneakloot`: Geldbeutel (`$`) und Schmuck (`*`), eine verschlossene Tür (`Q`) mit dem Dietrich als
  Zeitspiel, genug Beute als Bedingung für den Ausgang und eine Wertung.
- `ps1sneakdog`: Wachhund (Art `d`), der rundherum riecht, weiter hört, schneller rennt und bellt.

Die Zusätze melden sich mit `sn_addon()` an. Es gibt Haken für Start, Felder, Schritt, Zeichnen, HUD,
Tasten, Benutzen, Hinweis, Wachen und Erwischtwerden; eigene Zustände für Wachen beginnen bei `SG_USER`.
`snEvents` sagt, was im Bild passiert ist, etwa für Klänge.

## Beat'em up: Strecken, Zonen und Gegner

Die Vorlage „Beat'em up (3D)“ (FAUSTREGEL) hat drei Abschnitte: Hafen, Markthalle und Jahrmarkt. Jeder ist
ein Streifen aus Feldern von 2,56 m in `src/stages.h`, mit je einem Buchstaben für die Rückwand und einem
für den Boden:
- Rückwand: `w` offene Kaikante mit Wasser dahinter, `H` Speicherwand, `P` Speicherwand mit Plakaten,
  `M` Hallenwand, `B` Bude, `O` offener Zaun mit dem Jahrmarkt dahinter. Türen, aus denen Gegner
  kommen: `G` Speichertor, `S` Rollladen, `A` dunkler Torbogen, `T` Zelteingang.
- Boden: `p` Bohlen, `c` Kopfsteinpflaster, `m` Fliesen der Markthalle, `s` Sägespäne.

Dazu kommen Kulissen (Kisten, Fässer, Poller, Laternen, Stände, Säulen, Kutter, Kran, Container,
Karussell, Riesenrad), in den zerbrechlichen steckt Essen oder Geld. Zonen sagen, wo die Kamera anhält und
welche Gegner dort wann von links, rechts oder aus einer Tür kommen. Die Abschnitte entstehen mit
`tools/gen-assets/brawl-stages.js`. Das Skript prüft sie auch: Türen in Sicht für Gegner aus der Tür,
Zonen ohne Überschneidung, Laternen und Poller am Rand, genug Kisten mit Essen.

Beim Laden baut das Spiel daraus Boden, Rückwand und den nahen Hintergrund als Meshes in Kacheln von vier
Feldern (`chunk_build`), das Licht der Laternen steckt in den Eckfarben. Dahinter liegen fernes Wasser
oder Wiese und einfarbige Silhouetten (`far_build`). Die Kamera (`camera_update`) rückt nur vor, nie
zurück, und hält an der nächsten Zone, bis `zones_update` alle Gegner besiegt sieht.

Kämpfer sind Figuren mit Bones und Posen aus einer Tabelle (`poses`). Angriffe stehen in `moves`:
Posen, Ausholen, Treffer- und Erholzeit, Schaden, Reichweite, Rückstoß und der nächste Schlag der Kette.
Die Gegner holen sich Angriffsmarken (`tokens_on`), höchstens zwei je Spieler, die anderen umkreisen ihn
(`enemy_think`); die Endgegner haben eigene Muster (`boss_think`). Modelle kommen aus
`tools/gen-assets/models.js` (`jule`, `ben`, `kraehe`, `hinnerk`, `rabe`, `kutter`, `riesenrad` …),
Atlanten, Porträts, Symbole und Logo aus `tools/gen-assets/brawl-art.js`, Musik und Geräusche aus
`tools/gen-assets/brawl-sound.js`.

Für ein eigenes Beat'em up gibt es die Snippets der Kategorie „Beat'em up (3D)“, ganz ohne
Grafik-Dateien. Die Grundlage ist `ps1brawl`:
- Eine Straße aus drei Zeilen Text, je Feld (2,56 m) ein Zeichen. Häuser: `#` Wand, `F` Schaufenster,
  `D` Haustür, `T` Toreinfahrt, `Z` Bauzaun mit Brache und Stadt dahinter. Boden: `a` Asphalt,
  `g` Straßenbahngleise, `p` Pflaster. Davor: `L` Laterne.
- Daraus entstehen Fahrbahn, Bordstein, Gehweg und zweistöckige Häuser als Meshes in Kacheln. Das Licht
  von Laternen und Schaufenstern steckt in den Eckfarben, Figuren werden im Dunkeln dunkler.
- Die Kamera rückt mit der Heldin vor und hält in Zonen (`BrZone`), bis alle Gegner liegen. Die Gegner
  kommen nacheinander von links, rechts oder aus der nächsten Tür, etwa `"S> S<50 S^40"`.
- TILDA schlägt eine Kette aus drei Schlägen, springt und tritt aus der Luft. Treffer lassen kurz
  stillstehen und werfen nach genug Schaden um.
- Die Schläger greifen mit Angriffsmarken an, höchstens zwei zugleich, die anderen lauern im Halbkreis.
- Eigene Gegner meldet man mit `br_kind()` an (Buchstabe, Leben, Tempo, Zähigkeit, Angriff, Figur, KI).

Darauf bauen auf:
- `ps1brawlgrab`: in einen Gegner hineinlaufen packt ihn. Dann Knie, Wurf über die Schulter oder in eine
  Richtung, und der Geworfene reißt andere mit um.
- `ps1brawlmoves`: Doppeltipp zum Rennen, Rempler aus dem Lauf, Rundumschlag (kostet Leben, befreit aus
  dem Klammergriff) und Drehtritt nach hinten.
- `ps1brawlprops`: Kiste (`k`), Fass (`f`) und Tonne (`m`) zum Zerschlagen, mit Apfel, Brathähnchen
  und Geld darin.
- `ps1brawlfoes`: Flaschenwerfer (`W`), Raufbold mit Anlauf (`R`) und Klammerer (`K`), der die Heldin
  von hinten festhält.
- `ps1brawlboss`: Endgegner BOLLE (`B`) mit Vorstellung, Stampfer mit Druckwelle, Verstärkung und
  eigenem Lebensbalken.
- `ps1brawl2p`: Spieler 2 steigt mit START am zweiten Controller ein.

Die Zusätze melden sich mit `br_addon()` an. Es gibt Haken für Start, Dinge, Schritt, Zeichnen, HUD,
Spieler, Tasten, Treffer, Besiegt, Erscheinen und Zonen; eigene Zustände für Kämpfer beginnen bei
`BRS_USER`. `brEvents` sagt, was im Bild passiert ist, etwa für Klänge.

## Rallye: Prüfungen, Aufschrieb und Fahrphysik

Die Vorlage „Rallye (3D)“ (HOEHENRAUSCH) hat drei Wertungsprüfungen: Hollerbach (Schotter, 420–508 m),
Wolfsgrat (Asphalt mit fünf Kehren, 610–752 m) und Hochkar (Schnee und Eis, 1200–1314 m). Jede steht in
`tools/gen-assets/rally-stages.js` als Aufschrieb, so wie ihn ein Beifahrer liest: `80` (80 m gerade),
`L3`, `R5:40` (Kurve mit Grad 1 eng bis 6 schnell, wahlweise mit Winkel), `LK` (Kehre), `L3+` (zieht
zu), `kuppe`, `sprung:2.4`, `senke`, `furt`, `-6%`, dazu Untergrund (`kies`, `asphalt`, `schnee`, `eis`),
Leitplanken (`planke:R`), was neben der Straße liegt (`L:wald`, `R:abgrund`, `B:wiese`) und Objekte wie
`zuschauer:L` oder `scheune:R:16`. Das Skript macht daraus
Abschnitte alle 4 m mit Lage, Höhe, Querneigung und einem Querprofil aus elf Punkten (vier links, Rand,
Mitte, Rand, vier rechts), setzt Bäume, Felsen, Pfosten, Heuballen, Zuschauer, Start, Zwischenzeiten und
Ziel und schreibt alles nach `src/stages.h`, zusammen mit den Ansagen, dem Höhenprofil und einer
Referenzzeit. Es prüft auch, dass die Straße sich nirgends selbst zu nahe kommt, Steigungen und
Querneigung im Rahmen bleiben, Sprünge landen können und keine Objekte auf der Fahrbahn stehen.

Beim Laden baut das Spiel aus den Abschnitten das Gelände in Kacheln von acht Abschnitten
(`chunk_build`): Fahrbahn, Bankett, Wiese, Wald, Fels, Geröll und Schnee mit einem Texturatlas, das
Sonnenlicht steckt in den Eckfarben. Für die Ferne gibt es eine grobe Fassung mit einem Viertel der
Flächen (`chunk_build_far`), Kacheln hinter dem Nebel fallen weg. Dieselben Daten liefern der Physik den
Boden: `ground()` gibt unter jedem Punkt Höhe, Gefälle und Untergrund.

Die Physik (`car_step`, 120 Schritte je Sekunde) rechnet vier Räder mit Federn, Dämpfern und
Stabilisatoren. So nickt und wankt der Wagen, und die Last wandert zwischen den Rädern. Jeder Reifen hat
eine Haftgrenze aus Reibwert und Last (`tileGrip`), eine Kurve für den Schräglauf (`tilePeak`,
`tileSlide`) und teilt sich die Haftung längs und quer (Kreis der Kräfte). Dazu kommen Motor mit
Drehmomentkurve und fünf Gängen, Handbremse, Luftwiderstand, Wasser in der Furt, Flug und Landung. Die
Autos stehen in `carSpecs`: FALKE mit Heckantrieb, BISON mit Allrad. Die Fahrhilfen (abschaltbar) nehmen
Gas weg, wenn die Räder durchdrehen, und bremsen nicht bis zum Blockieren. Aufprall an Felsen,
Leitplanken, Bäumen und Häusern (`collide_terrain`, `collide_objects`), Pfosten und Stangen fallen um.

Der Beifahrer (`notes_update`, `draw_notes`) sagt jede Stelle so früh an, wie es das Tempo verlangt,
mit Pfeil, Grad (1 eng bis 6 schnell, Kehre), Zusätzen wie LANG oder ZIEHT ZU und der nächsten Stelle
dahinter. Modelle kommen aus `tools/gen-assets/models.js` (`falke`, `bison`, `rad`, `fichte`,
`zuschauer`, `zielbogen` …), Atlas, Himmel, Anzeigen und Logo aus `tools/gen-assets/rally-art.js`, Musik,
Motor und Geräusche aus `tools/gen-assets/rally-sound.js`.

Für ein eigenes Rallyespiel gibt es die Snippets der Kategorie „Rallye (3D)“, ganz ohne Grafik-Dateien.
Die Grundlage ist `ps1rally`:
- Eine Prüfung ist ein Aufschrieb im Code (`RlStage.notes`), mit denselben Wörtern wie in der Vorlage:
  `h780` (Höhe am Anfang), `80`, `L3`, `R5:40`, `LK`, `L3+`, `+8%`, `kuppe`, `senke`, `sprung:1.5`,
  `wellen`, Belag, Seiten (`L:wald`, `R:abgrund`, `B:wall` …), `planke:R`, `start` und `ziel`.
- Beim Laden entstehen daraus Abschnitte alle 4 m und das Gelände in Kacheln mit eingebackenem
  Sonnenlicht, dazu Bäume, Leitplanken, Leitpfosten und Banner über Start und Ziel. Zwei Prüfungen sind
  dabei: Kammweg (Schotter) und Hochalm (Schnee, Eis, Felswand, Abgrund, zwei Kehren).
- Die Physik ist die der Vorlage: vier Räder mit Federn und Stabilisatoren, Reifen je Untergrund, Motor
  mit fünf Gängen, Handbremse, Flug und Landung. FALKE und BISON sind aus Quadern gebaut.
- Gezeichnet wird um die Kamera herum (`rlOrg`), so passen auch lange Prüfungen in die 16 Bit der GTE.

Darauf bauen auf:
- `ps1rallynotes`: Beifahrer, der jede Kurve, Kuppe und jeden Sprung rechtzeitig ansagt, mit Pfeil,
  Stufe, Entfernung und der nächsten Stelle dahinter.
- `ps1rallyfx`: Staub, Schnee, Erdbrocken, Reifenqualm und Funken, je nach Untergrund.
- `ps1rallyghost`: Geisterauto der besten Fahrt und Zwischenzeiten mit Abstand zur Bestzeit.
- `ps1rallygears`: Drehzahlmesser mit Schaltblitz, Handschaltung mit R1 und L1 und Start mit
  Drehzahlfenster im Countdown (Traumstart, durchdrehende Räder oder abgewürgt).
- `ps1rallymap`: Karte der ganzen Prüfung mit dem Wagen und das Höhenprofil.
- `ps1rallycrowd`: Zuschauer an Start, Ziel, Sprüngen und Kehren (und wo `zuschauer:L` steht), die
  jubeln und zur Seite springen.

Die Zusätze melden sich mit `rl_addon()` an. Es gibt Haken für Start, unbekannte Wörter im Aufschrieb,
Bau, Eingaben, Schritt, Zeichnen, HUD, Ziel und Zurücksetzen. `rlEvents` sagt, was im Bild passiert ist,
etwa für Klänge; eigene Ereignisse beginnen bei `RLE_USER`.

## Rollenspiel: Welt als Text, Skripte und Kämpfe

Die Vorlage „Rollenspiel (3D)“ (BRÜCKENSCHLAG) spielt in Lindenau und Birkenfeld, zwei Dörfern an der
Lind, deren Brücke das Hochwasser fortgerissen hat. Greta, Zimmerin auf der Walz, baut mit der
Kräuterfrau Alwine und dem Lausbuben Fips erst einen Steg und dann die neue Brücke. Es gibt acht Karten:
Lindenau, Birkenfeld, Eichwald, Hochmoor und vier Innenräume (Gasthaus, Schmiede, Kramladen, Birkenkrug).

Die ganze Welt steht als Text in `tools/gen-assets/quest-world.js`, oben in der Datei ist das Format
erklärt:
- Karten sind Zeilen aus Zeichen, ein Zeichen = eine Kachel von 1,28 m: `.` Gras, `:` Weg, `=` Pflaster,
  `~` Wasser, `%` Moor, `W` Wald, `H` Haus (jedes Rechteck aus `H` ist ein Haus), `D` Tür, `|` Zaun und
  Bäume, Felsen oder Fässer. Alle anderen Zeichen erklärt die Legende der Karte: Figur, Tier, Truhe,
  sichtbarer Gegner, Ausgang, Tür, Ankunftsort, Bildstock zum Rasten, Stelle zum Ansehen oder Kachel, die
  sich mit einem Merker ändert. `if:` blendet alles davon abhängig von einem Merker ein oder aus.
- Dialoge und Abläufe sind Skripte: `@name` beginnt eines, `Name: Text` lässt jemanden sprechen,
  `if`/`elif`/`else` prüfen Merker, Aufträge, Gegenstände, Taler und die Gruppe, `ask` stellt eine Frage
  mit zwei bis vier Antworten. Dazu kommen `set`, `quest`, `give`, `take`, `gold`, `join`, `fight`,
  `shop`, `inn`, `save`, `warp`, `music`, `turn`, `call` und `ending`.
- Außerdem: Gegenstände, Ausrüstung, Läden, Gegnergruppen und die acht Aufträge des Wanderbuchs mit dem
  Text jedes Schritts.

Das Skript prüft alles, bevor gebaut wird: unbekannte Namen, Merker, die geprüft, aber nie gesetzt
werden, Texte, die nicht in ihr Fenster passen. Es bricht die Texte für die Schrift mit Umlauten um
(`tools/gen-assets/quest-font.js`) und schreibt `src/world.h`. Die Skripte werden dabei zu Befehlswörtern,
die `script_run` im Spiel abarbeitet. Ein Skript wartet auf Text, Antworten, Überblendung oder Kampf und
läuft danach weiter.

Beim Betreten einer Karte baut `world_build` den Boden in Kacheln von 4 × 4 Feldern (`chunk_build`) mit
einem Texturatlas und eingebackenem Sonnenlicht, dazu Wald als Laubdach, Häuser aus Fachwerk
(`house_build`) und Wasser, dessen Eckfarben schimmern (`water_update`). Verdeckt ein Haus oder Wald die
Heldin, wird er durchsichtig (`cutaway_update`). Figuren haben elf Bones und Posen aus der Tabelle
`poses` (`fig_field`). Bones rechnet das Spiel nur für Leute, die im Bild sind, und nur einmal je Bild.

Kämpfe (`battle_update`) laufen rundenweise nach Tempo wie in MONDKLINGE, auf einer eigenen kleinen
Arena je Gegend (`arenas`). Helden stehen in `heroDefs`, Techniken in `skills`, Gegner in `monDefs`.
Dazu gibt es Kräuter und Kniffe, Schwächen gegen Feuer und Kraut, Gift, Schlaf, Mut und Wurzeln,
Stehlen, Fliehen, Stufen, Taler, Beute und zwei Endgegner. Der Spielstand mit allen Merkern, Aufträgen
und der Ausrüstung kommt auf die Memory Card. Modelle kommen aus `tools/gen-assets/models.js`, Atlas,
Bilder der Sprecher (`tools/gen-assets/portrait.js`) und Logo aus `tools/gen-assets/quest-art.js`, Musik
und Geräusche aus `tools/gen-assets/quest-sound.js`.

Die Snippets „Rollenspiel (3D)“ bauen dasselbe ohne Grafik-Dateien und ohne Generator, alles steht im
Code. Die Grundlage `ps1quest` zeigt das Dorf Erlengrund am Tag vor dem Erntefest:
- Die Karte besteht aus 24 Zeilen mit je 32 Zeichen (`QsMap`): `.` Gras, `,` Wiese, `:` Weg, `=` Pflaster,
  `_` Bohlen, `~` Wasser, `H` Haus, `D` Tür, dazu Bäume, Büsche, Felsen, Zäune, Brunnen, Schild, Laternen,
  Fässer und Kisten. Leute, Truhen und Gegner stehen in der Legende. Beim Laden entstehen der Boden in
  Kacheln mit eingebackenem Sonnenlicht, Fachwerkhäuser und ein Umland aus Wald rund um die Karte.
- Leute sind Modelle aus Quadern mit Bones (`QsLook`: Kleidung, Rock, Hut, Bart, Schürze, Zopf, Größe).
- Das Skript (`qsScriptDefault`) ist eine Liste von Textzeilen und wird erst zur Laufzeit gelesen:
  `@name`, `Name: Text`, `* Erzähler`, `if`/`elif`/`else` mit Merkern und `addon NAME`, `ask` mit bis zu
  vier Antworten, `set`, `walk`, `turn`, `pose`, `hide`, `warp`, `map`, `fade`, `wait`, `call`, `ende`.
  Zeilen, die die Grundlage nicht kennt, gehen an die Zusätze; fehlt der passende, werden sie
  übersprungen. So läuft dasselbe Skript mit jeder Auswahl an Snippets.

Darauf bauen auf:
- `ps1questitems`: Tasche (START), Truhen und Taler; `give`, `take`, `gold`, `if has`, `if gold`.
- `ps1questshop`: Läden zum Kaufen und Verkaufen (`shop ID`) und Übernachten im Gasthaus (`inn N`).
- `ps1questparty`: bis zu drei Gefährten folgen der Heldin (`join`, `leave`, `if party`), Dreieck redet
  mit ihnen.
- `ps1questjournal`: Wanderbuch (SELECT) mit Aufträgen und Schritten (`quest ID N`), ein goldenes
  Zeichen über der Person, zu der der nächste Schritt führt.
- `ps1questfight`: Gegner laufen sichtbar über die Karte, Kämpfe in Runden an Ort und Stelle mit
  Gefährten, Kräutern, Stufen und Beute (`fight ID`, `heal`, `if won`).
- `ps1questsave`: Spielstand auf der Memory Card (`save`, `if saved`), beim Start „Weiterspielen“ oder
  „Neues Spiel“.

Die Zusätze melden sich mit `qs_addon()` an. Es gibt Haken für Karte, fremde Zeichen der Karte, Schritt,
Zeichnen, HUD, Tasten, X vor einem Feld, Hinweis, Skriptzeilen und Bedingungen. Was in den Spielstand
gehört, meldet ein Zusatz mit `qs_keep()` an. `qsEvents` sagt, was im Bild passiert ist, eigene
Ereignisse beginnen bei `QSE_USER`.

## Skateboard: Parks aus Bauteilen, Physik und Tricks

Die Vorlage „Skateboard (3D)“ (BRETTSPIEL) spielt im Sommer 1989 in Kesselheim. Nele, Kalle und Horst
fahren in drei Parks: im leeren FREIBAD (großes Becken, Planschbecken, Sprungbrett, Rutsche, Kiosk), am
GÜTERBAHNHOF (Halfpipe aus Paletten, Container, Gleise mit Wagen, Bahnsteig, Stellwerk mit Treppe und
Geländer, Laderampe) und abends auf dem MARKTPLATZ (Rathaustreppe mit Geländern, trockener Brunnen als
flaches Becken, Bühne, Marktstände, Blumenkübel, Straßenbahn, Laternen). Eine Runde dauert zwei Minuten.

Die Parks stehen als Liste von Bauteilen in `tools/gen-assets/skate-parks.js`, Maße in Metern:
- `ground` Boden in einem Material, `box` Kasten (Kanten, Podeste, Häuser, Bänke), `bank` Schräge,
  mit `steps` als Treppe, `qp` Quarterpipe mit Radius und Höhe (höher als der Radius = senkrecht,
  „Vert“; niedriger = Schanze), `corner` runde Ecke, `pool` leeres Becken mit Rand, `track` Gleis.
- `rail` und `handrail` zum Grinden, `grind` macht Kanten eines Kastens oder einer Schräge grindbar.
- `prop` Modell aus `tools/gen-assets/models.js` mit Kollision, `item` Buchstabe, Aufkleber oder
  Sammelding, `gap` Lücke (Sprung, Flug über etwas, Grind, Drehung, von Schiene zu Schiene), `goal` Ziel.
- `look` Himmel, Nebel, Sonne, Schatten, Musik, Art der Sammeldinge und Abend mit Laternen.

Der Generator prüft die Parks (im Park, Quarterpipes mit Deck dahinter, Dinge nicht im Boden, Ziele
verweisen auf Vorhandenes) und schreibt `src/parks.h`. Beim Laden baut `world_build` daraus Meshes in
Kacheln von 8 × 8 m (`chunk_build`) mit Texturatlas und eingebackenem Sonnenlicht, `park_load` legt
ein Raster für die Kollision an.

Die Physik rechnet in cm mit 120 Schritten pro Sekunde. `park_contact` liefert für jedes Bauteil den
nächsten Punkt der Oberfläche und die Normale (Quarterpipes als hohler Zylinder, Ecken als hohle Kugel).
`sk_sub_ground` lässt das Brett der Oberfläche folgen, `sk_sub_air` fliegt und landet (`sk_land`),
`sk_grind_start` und `sk_lip_start` setzen auf Schienen und Kanten. Tricks und Combos stehen in der
Tabelle `tricks`, `combo_bank` schreibt eine gelandete Combo gut. Ziele und Lücken prüft
`session_step`, `gap_award` vergibt Lücken. Die Figur hat elf Bones und Posen für jeden Trick
(`fig_update`), die Kamera (`cam_update`) steigt über Kanten und rückt bei Wänden heran, das HUD
zeichnet `hud_run`. Modelle kommen aus `tools/gen-assets/models.js`, Atlas, Schrift und Bilder aus
`tools/gen-assets/skate-art.js`, Musik und Geräusche aus `tools/gen-assets/skate-sound.js`.

Die Snippets „Skateboard (3D)“ bauen ein Skateboard-Spiel ohne Grafik-Dateien und ohne Generator, alles
steht im Code. Die Grundlage `ps1skate` zeigt den Schulhof hinter der Turnhalle:
- Der Park ist eine Liste von Bauteilen (`SkPiece`, Maße in cm): `SKP_BOX` Kasten, `SKP_BANK` Schräge,
  `SKP_STAIRS` Treppe, `SKP_QP` Quarterpipe mit Radius, Höhe und Deck, dazu Rohre (`SkRailDef`). Kästen
  mit `SKF_LEDGE` bekommen Grind-Kanten, Quarterpipes ein Coping. Beim Laden entstehen Meshes in Kacheln
  von 8 × 8 m mit eingebackenem Sonnenlicht, Schatten und Mustern.
- Im Beispiel: Mini-Rampe aus Holz, große Quarterpipe mit Vert, Funbox mit Rohr, Podest mit Treppe,
  Geländern und Abfahrt, Bänke, ein Beet und ein roter Kicker.
- Die Physik folgt der Oberfläche, geht an senkrechten Kanten gerade hinauf und zurück und stürzt bei
  schiefen Landungen. Der Skater ist ein Modell aus Quadern mit Bones, zwei Skater (`SkRider`) haben
  eigene Werte. Die Verfolgerkamera ist nah oder weit (SELECT).

Darauf bauen auf:
- `ps1skatetricks`: Flips (Viereck), Grabs (Kreis), Drehungen und Combos (Summe mal Anzahl).
- `ps1skategrind`: Grinds und Slides auf Rohren, Kanten und Copings (Dreieck), mit Gleichgewicht.
- `ps1skatemanual`: Manuals (oben, unten) und Reverts (R2), damit Combos am Boden weitergehen.
- `ps1skatelip`: Lip-Tricks aufrecht auf der Kante einer Quarterpipe (Dreieck).
- `ps1skategoals`: Runden zu zwei Minuten, die Buchstaben K-A-N-T-E in einer Strichschrift, Lücken
  (`SkoGap`) und sechs Ziele (`SkoGoal`), Ergebnis am Ende, Zielliste in der Pause.
- `ps1skatesave`: Rekorde, Ziele und Lücken auf der Memory Card.
- `ps1skatefx`: Funken, Staub und Gras.

Die Zusätze melden sich mit `sk_addon()` an. Es gibt Haken für Start, Boden, Luft, eigene Zustände
(Grind, Manual, Lip), Absprung, Landung, Sturz, Pose, Brett, Zeichnen und HUD. `skEvents` sagt, was im
Bild passiert ist.

## Debuggen

**F6** (oder „Debuggen“ in der Werkzeugleiste) baut das Projekt und startet es im Emulator mit GDB.
Ein Klick links neben eine Zeilennummer oder **F9** setzt einen Haltepunkt – auch während das Programm läuft.

| Taste | Aktion |
| --- | --- |
| F8 | Fortsetzen |
| Strg+F8 | Anhalten (an der nächsten Zeile des eigenen Codes) |
| F10 / F11 / Umschalt+F11 | Prozedurschritt / Einzelschritt / Rücksprung |
| Umschalt+F5 | Debuggen beenden |

Im Reiter „Debug“ stehen Aufrufliste, Variablen (Strukturen und Arrays aufklappbar) und eigene
Ausdrücke; im Editor zeigt die Maus über einer Variablen ihren Wert. Am besten mit der Konfiguration
„Debug“ bauen – in „Release“ optimiert der Compiler Variablen weg.

GDB lädt die IDE auf der Seite „Toolchain“ herunter (oder nimmt ein vorhandenes `gdb-multiarch`).
Für den Debug-Lauf schaltet der Emulator auf den Interpreter um (der Dynarec übergeht Haltepunkte);
normale Starts laufen danach wieder mit voller Geschwindigkeit.

## Sprachen

Die IDE spricht Deutsch, Englisch, Französisch, Spanisch und Japanisch. Sie folgt der Sprache von Windows
(bei jeder anderen Sprache nimmt sie Englisch). In den **Einstellungen › IDE › Sprache** lässt sie sich
fest einstellen, das Fenster lädt danach neu. Übersetzt sind Menüs, Dialoge, Meldungen, Build-Ausgabe,
Kommandozeile, Namen und Beschreibungen der Vorlagen und Snippets sowie die Hilfe zu ps1lib. Der C-Code der
Vorlagen und Snippets mit seinen Kommentaren, die Texte in den Spielen und diese Anleitung bleiben Deutsch.

Für einen Start in einer bestimmten Sprache, ohne die Einstellung zu ändern: Umgebungsvariable
`PS1IDE_LANG` (`de`, `en`, `fr`, `es`, `ja`), auch für `node src/cli.js`.

## Updates

**Hilfe › Nach Updates suchen …** zeigt die Änderungen seit dem installierten Stand und installiert sie;
die IDE startet danach von selbst neu. Beim Start wird automatisch gesucht (abschaltbar im selben Dialog),
ein neuer Stand erscheint unten in der Statusleiste. Was die einzelnen Versionen gebracht haben, steht in
[CHANGELOG.md](CHANGELOG.md).

- Git-Arbeitskopie: `git fetch` + Fast-Forward. Lokal geänderte Dateien oder eigene Commits
  verhindern das Update (die IDE sagt dann, was zu tun ist).
- Ordner ohne Git (ZIP): lädt den neuesten Stand als ZIP von GitHub und kopiert ihn über die Installation.
  `node_modules`, `.tools` und eigene Dateien bleiben unberührt.
- Haben sich die npm-Abhängigkeiten geändert, installiert `start.cmd` sie beim Neustart.

Auf der Kommandozeile: `node src/cli.js self-update [--check] [--branch <zweig>]`.

## Entwicklung

```
npm test                    # Tests (Node ab 18; .tools\node in den PATH nehmen, falls nötig)
npm run dev                 # Oberfläche mit Sourcemaps bauen und starten
node src/cli.js --help      # Kommandozeile: Projekte anlegen, bauen, Toolchain installieren
node tools/emu-smoke.js     # Projekt bauen, im Emulator starten, Screenshot speichern
```

| Ordner | Inhalt |
| --- | --- |
| `src/main` | Electron-Hauptprozess: Build, Assets, Toolchain, Emulator, Updates |
| `src/renderer` | Oberfläche (Editor, Seiten, Dialoge) |
| `resources/lib/ps1lib` | Hilfsbibliothek für Spiele (Grafik, Controller, Sound, 3D, Bones, HUD, CD-Dateien, Kulissen mit festen Kameras, Level mit Sektoren) |
| `resources/templates` | Projektvorlagen |
| `resources/snippets` | Snippets für den Editor |
| `resources/i18n` | Übersetzungen (je Sprache `ui.json`, `templates.json`, `snippets.json`, `ps1lib.json`) |
| `resources/sdk/nugget` | Startcode und Linker-Skript aus PCSX-Redux (MIT-Lizenz) |
| `tools` | Testhelfer (UI-Steuerung, Emulator-Screenshots, Asset-Generator, Übersetzungen prüfen) |

### Übersetzungen

Der deutsche Text im Code ist der Schlüssel: `tr('Projekt öffnen')`, mit Platzhaltern
`tr('Datei {name} fehlt.', { name })` und für Einzahl und Mehrzahl `trn('{n} Datei', '{n} Dateien', n)`.
Fehlt eine Übersetzung, erscheint der deutsche Text. Vorlagen (`template.json`), Snippets und die
ps1lib-Hilfe (`src/renderer/ps1lib-docs.js`) werden über ihre Kennung bzw. den Funktionsnamen übersetzt.

```
node tools/i18n.js check                          # fehlende, veraltete und kaputte Einträge
node tools/i18n.js missing fr ui > fehlt.json     # was fehlt, mit dem deutschen Text
node tools/i18n.js merge fr ui uebersetzt.json    # übersetzte Einträge in den Katalog übernehmen
```

Neue Sprache: in `src/main/i18n.js` bei `LANGUAGES` eintragen, dann mit `missing` und `merge` die vier
Kataloge in `resources/i18n/<sprache>/` füllen, bis `check` nichts mehr meldet. Sind beide deutschen Formen
von `trn` gleich (`'{n} Fehler'`), hat die Mehrzahl im Katalog einen eigenen Schlüssel: den Text mit
angehängtem `\u0004`. Die Tests laufen immer auf Deutsch (`test/test.env`).
