# Änderungen

Die Versionsnummer steht in `package.json`. Der Update-Dialog („Hilfe › Nach Updates suchen …“) zeigt
sie zusammen mit der Liste der einzelnen Änderungen.

## Neu seit 0.4.0

- Neue Vorlage **Jump'n'Run (2D)** „Nachtlicht“: Die Schatten haben die Laternen der Stadt ausgeblasen.
  Mira läuft durch die Gassen, über die Dächer und auf den Uhrturm und zündet sie wieder an. Drei Level als
  Text-Karten in `levels.h` (ein Zeichen = eine Kachel, mit Legende), Sprungphysik in Festkomma mit
  variabler Sprunghöhe, Rennen, „Coyote Time“ und Sprungpuffer; Bretter, Stacheln, Wasser, bewegliche
  Plattformen, bröckelnde Steine und Sprungfedern. Käfer zum Draufspringen, Stachelkäfer, Fledermäuse und
  Gespenster, die das Licht brennender Laternen scheuen. Laternen als Kontrollpunkte, Funken (100 = ein
  Leben) und drei versteckte Sterne pro Level. Hintergrund mit zwei Parallax-Ebenen, Mond und Sternen,
  Lichtschein mit additiver Transparenz, neues Musikstück und Geräusche. Testmodus: SELECT halten und frei
  durch den Level fliegen. Läuft mit 60 Bildern pro Sekunde, mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Puzzle (2D)** „Lichtweg“: In der alten Sternwarte sind die Kristalle erloschen. Lenke
  das Licht der Lampen mit Spiegeln, Strahlteilern und Prismen so, dass jeder Kristall genau seine Farbe
  bekommt – Rot und Grün mischen sich zu Gelb, alle drei zu Weiß. Zwölf Level als Text-Karten, die ein Löser
  in `tools/gen-assets/puzzle-levels.js` prüft (lösbar, Zielwert für die wenigsten Züge), Farbfilter,
  Schluchten, feste und eigene Teile, Rückgängig, Levelauswahl mit Fortschritt auf der Memory Card.
  Lichtstrahlen mit additiver Transparenz, eingefärbte Sprites, Partikel, ruhige Musik und Geräusche. Mit
  PSYQ oder PSn00bSDK.
- Neue Vorlage **Shoot'em-up (2D)** „Nordwind“: Ein Schwarm aus Maschinen ist über den Norden
  hergefallen. Mit dem Jäger „Möwe“ fliegst du die Küste entlang, durch den Fjord und bis zur Festung.
  Senkrecht scrollender Boden als Text-Karte mit automatischen Küstenlinien (Dual Grid), Angriffswellen
  als Tabelle, Geschütze, Panzer und Kreuzer am Boden, Kugelmuster (gezielt, Fächer, Ring, Spirale,
  Vorhang), Waffenstufen mit Lenkraketen, Fokus und Bomben, die Kugeln in Punkte verwandeln. Drei Bosse
  aus mehreren Teilen mit Phasen: der Eisbrecher, der Sturmvogel und der Kernturm. Schatten, Wolken,
  additive Explosionen, Bildschirmwackeln, Medaillen-Kette, Extraleben, drei Schwierigkeitsstufen und eine
  Bestenliste mit Namen auf der Memory Card. Zwei neue Musikstücke (Stufe und Boss) und neue Geräusche.
  Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Rhythmusspiel (2D)** „Pulsar“: Ein Radioteleskop fängt Signale aus der Tiefe auf, und
  du musst sie im Takt entschlüsseln. Noten fliegen auf vier Spuren aus der Ferne heran (Steuerkreuz oder
  die vier Symboltasten), lange Noten werden gehalten. Drei Lieder („Erster Kontakt“, „Doppelstern“,
  „Supernova“) mit je drei Schwierigkeiten, Bewertung PERFEKT, GUT, OK und DANEBEN, Combo mit
  Multiplikator, Signal-Anzeige, Note S bis D und Rekorde auf der Memory Card. Notentempo und Versatz
  zwischen Bild und Ton lassen sich einstellen, den Versatz misst das Spiel auch selbst. Straße mit
  Fluchtpunkt, ein Pulsar, der im Takt blitzt, Sternenflug im Refrain und Lichtringe auf jedem Schlag.
  Musik, Noten und Grafik sind mit Skripten in `tools/gen-assets` erzeugt. Mit PSYQ oder PSn00bSDK.
- ps1lib `music`: Neue Funktion `music_time()` – die Zeit im laufenden XA-Stück in Millisekunden,
  passend zu der Stelle, die das CD-Laufwerk gerade liest. Damit bleiben Noten, Zwischensequenzen oder
  Effekte genau im Takt der Musik, auch wenn die CD langsam anläuft oder ein Bild ruckelt.
- **Spiele auf mehreren CDs**: In den Projekteinstellungen gibt es jetzt „Anzahl CDs“ (1 bis 4). Die IDE
  baut dann ein CD-Image pro CD und eine Wiedergabeliste (.m3u), bei jedem Asset auf der CD wählst du „Auf
  jeder CD“ oder „Nur auf CD n“. Jede CD bekommt einen eigenen Volume-Namen, `assets.h` enthält `DISC_COUNT`,
  `DISC_VOLUME` und zu jeder Datei die CD, auf der sie liegt.
- **CD wechseln im Emulator**: Während ein Spiel mit mehreren CDs läuft, legt „Build › CD wechseln“ (oder die
  CD-Auswahl in der Werkzeugleiste) eine andere CD ein. Die Statusleiste zeigt, welche CD im Emulator liegt.
- ps1lib `disc`: `disc_poll()` erkennt jedes Bild, welche CD im Laufwerk liegt, ohne zu warten (auch Deckel
  offen und fremde CDs), `disc_number()` fragt das beim Start. `disc_find()` sucht Dateien wie
  `CdSearchFile`, liest nach einem CD-Wechsel aber das neue Verzeichnis. `music_play`, `video_play` und
  `disc_load` suchen ihre Dateien jetzt damit (das Modul `music` bringt deshalb `disc` mit; „ps1lib
  aktualisieren“ ergänzt es in bestehenden Projekten).
- Snippets **CD**: „Bitte CD 2 einlegen“ mit `disc_poll` (`ps1discswap`), mit welcher CD gestartet wurde
  (`ps1discboot`) und Datei mit ps1lib laden, auch nach einem Wechsel (`ps1discload`). Mit PSYQ oder
  PSn00bSDK.
- Neue Vorlage **Spiel auf zwei CDs (Bildergeschichte)** „Leuchtfeuer“: Mira hütet den alten Leuchtturm, und
  in einer stürmischen Nacht zeigt ihr Licht einem kleinen Boot den Weg an den Felsen vorbei. Kapitel 1 liegt
  auf CD 1, Kapitel 2 auf CD 2, Titelbild und Titelmusik auf beiden. Am Ende von Kapitel 1 bittet das Spiel um
  CD 2 und erkennt sie selbst, wer mit CD 2 startet, landet gleich bei Kapitel 2. Sieben Bilder, die von der
  CD geladen werden, drei Musikstücke, Lichtkegel des Leuchtturms, funkelnde Sterne, Regen, Blitz und Donner,
  Glitzern auf dem Wasser und Möwen als Effekte über den Bildern. Bilder und Musik sind mit Skripten in
  `tools/gen-assets` erzeugt. Mit PSYQ oder PSn00bSDK.
- Snippets **Jump'n'Run (2D)**: Laufen und Springen mit Schwerkraft und Kachel-Kollision (`ps1jump`, mit
  Beispielkarte, Brettern zum Durchfallen, Coyote Time und Sprungpuffer), Kamera mit Vorausschau,
  Parallax-Hintergrund in Ebenen, bewegte Plattform, die mitnimmt, Gegner zum Plattmachen, Lichtschein
  ohne Textur und Animation der Figur nach Zustand. Mit PSYQ oder PSn00bSDK.
- Snippets **Puzzle & Raster**: Spielfeld-Raster mit gleitendem Cursor und Tastenwiederholung (`ps1grid`),
  Rückgängig und Wiederholen über Schnappschüsse im Ringpuffer, gleiche Steine finden (Gruppen per
  Flood-Fill und Dreier-Reihen) mit Nachleuchten, Steine fallen nach und Nachschub von oben,
  Lichtstrahl mit Spiegeln, Strahlteilern und Zielen (additiv gezeichnet), Kisten schieben mit Gleiten
  und Levelauswahl mit Freischalten, Bestwerten und Memory Card. Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Rundenstrategie (3D)** „Zinnfeld“: Blau gegen Rot auf einem Spielbrett, mit bemalten
  Figuren aus Zinn. Fußvolk, Schützen, Reiter, Kanonen und der Feldherr ziehen Zug um Zug über Wiesen,
  Wälder, Hügel, Dörfer und Brücken. Drei Schlachten („Am Mühlbach“, „Rabenhöhen“, „Feste Grauwall“) als
  Text-Karten mit Höhenstufen. Das Brett entsteht zur Laufzeit als Mesh. Zugweite per Dijkstra mit
  Geländekosten, bergauf teurer, Klippen unpassierbar. Schaden aus Angriff, Verteidigung, Gelände, Höhe
  und Waffenvorteil, mit Vorschau samt Gegenschlag. Schützen schießen Bolzen, Kanonen Kugeln mit Rauch.
  Im Dorf heilen Figuren. Gegner-KI, die jedes erreichbare Feld bewertet, mit Wachen. Kamera in
  90-Grad-Schritten drehbar und zoombar, Gefahrenzone von Rot ein- und ausblendbar. Fortschritt und
  Rekorde auf der Memory Card, zwei Musikstücke und eigene Geräusche. Mit PSYQ oder PSn00bSDK.
- Snippets **Taktik & Spielbrett (3D)**: Spielbrett mit Höhen aus Text-Karten als Mesh, mit Markierungen,
  einem Cursor relativ zur Kamera und einer drehbaren Kamera (`ps1board`), Zugweite mit Dijkstra und Weg
  (`ps1reach`), Figuren mit Angriffsfeldern und Gefahrenzone (`ps1danger`), Figur hüpft den Weg Feld für Feld
  entlang (`ps1hop`), Schaden mit Gelände, Höhe und Waffenvorteil samt Gegenschlag und Vorschau
  (`ps1damage`) und eine Gegner-KI, die jedes erreichbare Feld bewertet (`ps1tacai`). Mit PSYQ oder
  PSn00bSDK.
- Neue Vorlage **Rundenkampf-RPG (3D)** „Mondklinge“: Der Schattenritter hat die Mondklinge aus dem
  Tempel geraubt. Runa (Kriegerin), Elio (Magier) und Ilva (Heilerin) folgen ihm in sechs Kämpfen vom
  Waldrand über Dornenhain, Nebelmoor, Frostpass und Steinbrücke bis zum Mondtempel. Zugreihenfolge nach
  Tempo mit einer Leiste, die die nächsten acht Züge vorausrechnet, auch für den Befehl, auf dem der
  Cursor gerade steht. Kampfmenü mit Angriff, Techniken oder Zaubern, Gegenständen und Abwehr, Zielwahl
  einzeln oder für alle. Feuer, Frost und Blitz mit Schwächen und Resistenzen, Gift, Schlaf und Schutz.
  Erfahrung und Stufenaufstieg mit neuen Fähigkeiten, Lager zum Rasten und Speichern auf der Memory Card.
  Helden und Endgegner sind Figuren mit Bones und Posen, Zauber leuchten als additive Effekte, Blitze,
  Schadenszahlen als Sprites, eine Kamera, die zum Geschehen fährt. Vier Musikstücke und eigene
  Geräusche. Mit PSYQ oder PSn00bSDK.
- ps1lib `gfx`: Neue Funktion `gfx_load_image()`. Mit PSn00bSDK schickt `LoadImage` bei manchen
  Bildgrößen Bytes hinter den Pixeldaten an die Grafikkarte, und die führt sie als Befehle aus. Oft
  blieb dann eine Textur unsichtbar, weil ihre Farbtabelle verloren ging. `gfx_load_tim` und die Module
  `pano` und `stage` laden jetzt damit, das gilt für jede Bildgröße („ps1lib aktualisieren“ bringt es in
  bestehende Projekte). Der Snippet `pntex` lädt ebenso sicher.
- Snippets **Rundenkampf (RPG)**: Zugreihenfolge nach Tempo mit einer Leiste, die die nächsten Züge
  vorausrechnet und zeigt, wann der Handelnde nach der gewählten Aktion wieder dran ist (`ps1ctb`).
  Darauf bauen Kampfregeln mit Fähigkeiten, Elementen, Gift, Schlaf, Schutz und Gegner-KI
  (`ps1btrules`), ein Kampfmenü mit Fähigkeiten-Liste und Zielwahl für einen oder alle (`ps1btmenu`), ein
  Kampffeld in 3D mit einer Kamera, die dem Handelnden über die Schulter zum Ziel schaut (`ps1btfield`),
  Schadenszahlen und Wörter wie KRITISCH! als Popups in einer eigenen Pixelschrift (`ps1btpopup`) und
  Zauber- und Treffereffekte aus additiven Lichtflecken mit Blitz (`ps1btfx`) auf. Dazu Erfahrung und
  Stufenaufstieg mit neuen Fähigkeiten (`ps1levelup`). Zusammen ergeben `ps1btmenu`, `ps1btfield`,
  `ps1btpopup` und `ps1btfx` einen ganzen Kampf. Mit PSYQ oder PSn00bSDK.
- Snippets, die auf einem anderen aufbauen (etwa `ps1reach` auf `ps1board`), setzen ihre globalen Teile
  jetzt hinter die des Grund-Snippets. Bisher landeten sie davor, und die Datei ließ sich nicht übersetzen.
  Fehlt das Grund-Snippet noch, fügt die IDE seine globalen Teile und seine Einrichtung mit ein, samt den
  ps1lib-Modulen, die es braucht.
- Neue Vorlage **Action-Adventure (3D)** „Wurzeltempel“: Die Quelle des Dorfes ist versiegt, unter dem
  alten Tempel trinkt die Dornwurz ihr Wasser. Fenn steigt mit einem kurzen Schwert hinab. Neun Räume als
  Text-Karten, aus denen das Spiel zur Laufzeit Boden, Wände und Gruben baut, mit Fackellicht in den
  Eckfarben. Eine schräg von oben blickende Kamera folgt Fenn und gleitet beim Gang durch eine Tür in den
  Nachbarraum. Echtzeitkampf mit Schwerthieb, Rolle und Feuerball, Gegner mit kleinen Zustandsautomaten:
  Mooslinge hüpfen, Dornkäfer rennen los und sind vorne gepanzert, Irrlichter schießen und blasen
  Fackeln aus, ein Panzerkäfer bewacht den Glutstab. Rätsel mit Blöcken, Druckplatten, Gruben und vier
  Fackeln, kleine und große Schlüssel, Truhen, Wurzeltüren und Gitter, die sich hinter Fenn schließen.
  Der Endgegner hat vier Ranken aus Gliedern entlang einer Kurve, die man verbrennen muss, bevor sich die
  Blüte öffnet. Karte des Tempels in der Pause, Lebenstropfen, Textfenster, Speichern auf der Memory Card,
  vier Musikstücke und eigene Geräusche. Mit PSYQ oder PSn00bSDK.
- Snippets **Action-Adventure (3D)**: ein Raum aus einer Text-Karte mit Wänden in drei Höhen, Gruben,
  Türen, Fackeln, deren Licht in die Eckfarben gebacken wird, Blöcken, Truhen, Säulen und Gittern; ein Held
  aus Quadern, der in acht Richtungen läuft, an Kanten entlanggleitet und um Ecken rutscht, und eine
  schräge Kamera, die ihm folgt (`ps1advroom`). Darauf bauen mehrere Räume in einem Raster mit Türen, durch
  die die Kamera weich in den Nachbarraum gleitet (`ps1advdoors`), Schwerthieb mit heller Spur, Rolle und
  Gegner, die hüpfen, zurückgestoßen werden und verpuffen (`ps1advsword`), Blöcke schieben, Druckplatten,
  die Gitter öffnen, und Gruben, die ein Block füllt (`ps1advblock`), ein Feuerball, der Fackeln anzündet,
  die wieder ausbrennen, bis alle gleichzeitig brennen (`ps1advfire`), und Truhen mit aufklappendem
  Deckel, Fund über dem Kopf und einem Text, der sich Zeichen für Zeichen schreibt (`ps1advchest`), auf.
  Dazu eine Karte der besuchten Räume in der Pause (`ps1advmap`). Ohne eigene Grafik, mit PSYQ oder
  PSn00bSDK.
- Neue Vorlage **Minigolf (3D)** „Sommerbahn“: neun Bahnen im Stadtpark für bis zu vier Spieler, die
  reihum spielen. Ein Knick mit schräger Bande, ein Hügel, ein Teich mit schmaler Holzbrücke und einer
  Ente, die Windmühle, deren Flügel den Tunnel immer wieder versperren, ein Trichter, eine Schlange mit
  Pfosten, eine Schanze über das Wasser und zwei Kreisel vor dem oberen Grün. Die Bahnen sind Text-Karten
  mit einer Höhe je Kachelecke (`src/holes.h`, erzeugt von `tools/gen-assets/golf-holes.js`); das Spiel baut
  daraus beim Laden ein Mesh in Stücken mit eingebackenem Licht. Ballphysik in Festkomma: Hangabtrieb,
  Rollreibung, Sand, Abprall an geraden und schrägen Banden, federnde Pfosten, Abheben an Kanten und Landen,
  ein Loch, das zu schnelle Bälle über den Rand springen lässt. Der Ball ist ein Ikosaeder, dessen Licht
  jedes Bild aus den gedrehten Normalen neu gerechnet wird, damit er sichtbar rollt. Zielen mit
  Pfeilspitzen auf dem Boden, Kraftbalken mit Marke des letzten Schlags, Kamera hinter dem Ball, Überblick,
  Flug über die Bahn und Kreis um das Loch; die Windmühle wird durchscheinend, wenn sie die Sicht versperrt.
  Wasser kostet einen Strafschlag, nach sieben Schlägen ist Schluss. Zählkarte, Siegerehrung, Rekorde je
  Bahn und für die Runde auf der Memory Card, drei Musikstücke und eigene Geräusche. Mit PSYQ oder
  PSn00bSDK.
- Snippets **Minigolf (3D)**: eine Bahn aus einer Text-Karte mit Banden, Sand, Wasser, Pfosten, Mauern und
  schrägen Banden in den Ecken und einer Höhe je Kachelecke, daraus ein Mesh in Stücken mit Licht aus der
  Neigung, dazu die Ballphysik in Festkomma (Hangabtrieb, Rollreibung, Sand, Abprall, Abheben an Kanten,
  Landen mit Schatten, Strafschlag im Wasser, Loch mit Sog und Rand), ein Ball aus 80 Dreiecken, der
  sichtbar rollt, und der Ablauf mit Zielen, Rollen, Einlochen (ASS!, BIRDIE!, PAR …) und Schlaglimit
  (`ps1golf`). Darauf bauen Zielen mit Pfeilspitzen, pendelndem Kraftbalken mit Marke des letzten Schlags
  und einem Putter, der ausholt (`ps1golfaim`), eine Ballkamera, die über der Bahn bleibt, mit Überblick,
  Flug vom Loch zum Abschlag und Kreis um das Loch (`ps1golfcam`), Kreisel und eine Windmühle mit Tunnel,
  deren Flügel ihn immer wieder versperren und die durchsichtig wird, wenn sie die Sicht versperrt
  (`ps1golfobst`), eine Zählkarte für bis zu vier Spieler mit Endstand und geteilten Plätzen
  (`ps1golfcard`) und eine Vorschau, wohin der Ball rollen würde, gerechnet mit der echten Physik
  (`ps1golfpreview`), auf. Ohne eigene Grafik, mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Flipper (3D)** „Uhrwerk“: ein Flippertisch im Inneren einer alten Uhr mit drei
  Zahnrad-Bumpern, den Bahnen Z E I T, vier Fallzielen, zwei Glocken, der Unruh in der rechten Gasse, einer
  Drahtrampe über die Bumper und der Kuckucksuhr mit ihrer Mulde. Jedes Ziel stellt die Uhr in der Mitte
  eine Stunde weiter: um sechs leuchtet die Extrakugel an der Kuckucksuhr, um Mitternacht startet sie den
  Multiball mit drei Kugeln und dem Jackpot auf der Rampe. Der Tisch ist eine Datei aus Wänden (Strecken
  mit Dicke), Pfosten, Kontakten, Lampen, dem Weg der Rampe und einem Raster für die Kollision
  (`src/table.h`, erzeugt von `tools/gen-assets/pinball-table.js`, das auch das Spielfeld malt, die Wände als
  Mesh baut und Schüsse in einer kleinen Simulation prüft). Kugelphysik in Festkomma mit 60 Schritten pro
  Sekunde und Teilschritten je nach Tempo, Abprall je nach Material, Bumper und Schleudern mit Schwung,
  Kugeln, die sich gegenseitig stoßen; die Flipper sind drehende Strecken, deren Tempo an der Trefferstelle
  in den Stoß eingeht. Einweg-Klappe, Fallziele, Mulde, Unruh, Lampen als additive Lichtflecken auf dem
  Spielfeld, Anzeige in Punktmatrix. Skill Shot, Bahnwechsel mit den Flippern, Bonus-Multiplikator,
  Kugelretter, Rütteln mit TILT, Bonus am Ende jeder Kugel, bis zu vier Spieler, Bestenliste mit Namen auf
  der Memory Card, drei Musikstücke und eigene Geräusche. Zwei Kameras: mitfahrend oder der ganze Tisch.
  Mit PSYQ oder PSn00bSDK.
- Snippets **Flipper (3D)**: ein Flippertisch ganz ohne Grafik-Dateien. Wände, Pfosten, Bumper, Kontakte
  und Lampen werden im Setup als Daten eingetragen, daraus entstehen beim ersten Bild Meshes mit
  eingebackenem Licht und ein Raster für die Kollision. Dazu die Kugelphysik der Vorlage mit Teilschritten,
  Flipper als drehende Strecken, Stößel, Einweg-Klappe, Bumper und Schleudern mit Schwung, bis zu drei
  Kugeln, eine Chromkugel mit Schatten, Lampen als additive Lichtflecken, Rütteln mit TILT, zwei Kameras
  und der Ablauf mit drei Kugeln (`ps1pin`). Darauf bauen vier Bahnen oben, deren Lichter die Flipper
  verschieben, Fallziele, die wegklappen, und der Bonus-Multiplikator (`ps1pintargets`), eine Drahtrampe
  auf einer Catmull-Rom-Kurve und eine Unruh in der Nachbargasse (`ps1pinramp`), eine Mulde mit Sperren,
  Multiball mit automatischem Abschuss, Jackpot und Kugelretter (`ps1pinmulti`), eine Punktmatrix-Anzeige
  mit eigener 5 × 7-Schrift (`ps1pindmd`) sowie Bonus am Kugelende und eine Bestenliste mit Namen
  (`ps1pinbonus`) auf. Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Tower Defense (3D)** „Kernwacht“: Auf einem Asteroiden kriechen Schrottkäfer aus den
  Tunneln einer Bergbaustation zum Energiekern. Vier Turmarten in drei Stufen: Pulslaser, Mörser mit
  Flugbahn und Vorhalt, Kryofeld, das bremst und durch Panzerung geht, und Blitzspule, deren Blitz von Ziel
  zu Ziel springt. Jeder Turm wählt sein Ziel (erster, letzter, stärkster, nächster). Sechs Käferarten mit
  Panzerung, Mutterkäfern, die in Larven zerfallen, und dem Brecher als Endgegner, dazu Drohnen, die
  geradewegs zum Kern fliegen. Drei Karten aus Text (Kraterrand, Erzader mit zwei Tunneln, Spiralschacht)
  mit 10, 12 und 15 Wellen, die Wellen als kurze Texte. Wege per Breitensuche vom Kern aus, Vorschau der
  nächsten Welle, eine Welle früher zu rufen gibt Geld, doppeltes Tempo, drehbare Kamera mit drei
  Zoomstufen, Reichweiten als Ringe, drei Schwierigkeiten, bis zu drei Sterne je Karte auf der Memory Card,
  eine Vorführung hinter dem Titelbild, drei Musikstücke und eigene Geräusche. Mit PSYQ oder PSn00bSDK.
- ps1lib `r3d` zeichnet Meshes etwa ein Fünftel schneller (gemessen in KERNWACHT mit 30 Türmen): Liegt ein
  Mesh ganz im Bild, entfallen die Prüfungen je Fläche (Bildrand, zu groß für die GPU). Die Ecken einer
  Fläche bleiben in Registern, und die Primitive landen direkt im Puffer (neu in `gfx`: `gfx_prim_free`
  und `gfx_prim_commit`). Objekte, die sich nur um die Hochachse drehen, brauchen zwei statt sechs
  Sinus-Rechnungen. „ps1lib aktualisieren“ bringt das in bestehende Projekte.
- Snippets **Tower Defense (3D)**: ein Tower Defense ganz ohne Grafik-Dateien. Die Karte ist Text mit
  12 × 12 Feldern, daraus entstehen ein Spielfeld-Mesh mit vertieftem Weg, Warnstreifen, Felsen und Tunneln
  sowie die Wege per Breitensuche vom Kern. Wellen als kurze Texte, Turm- und Gegnerarten zum Anmelden mit
  drei Stufen, Zielwahl je Turm, Bau- und Turmmenü, eine Welle früher rufen, doppeltes Tempo, drehbare
  Kamera mit Zoom (`ps1td`). Dazu Mörser mit Bogen und Vorhalt, Kryofeld und Blitzspule mit Sprüngen
  (`ps1tdtowers`), Panzer, Drohnen mit durchscheinenden Flügeln, Mutterkäfer mit Larven und der Brecher als
  Endgegner mit eigenem Balken (`ps1tdenemies`), Lichter, Funken, Schrott und aufsteigende Zahlen aus einer
  Textur, die zur Laufzeit im VRAM entsteht (`ps1tdfx`), sowie drei Karten mit Kartenwahl, drei
  Schwierigkeiten und Sternen (`ps1tdmaps`). Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Hack'n'Slash (3D)** „Morgengrauen“: In einer verfluchten Nacht wandeln die Leute von
  Nebelfurt als Gebannte durch die Gassen. Wendel, der Nachtwächter, zieht mit Hellebarde und Laterne vom
  Hafen durch die Altstadt hinauf zum Dom, um bei Morgengrauen die große Glocke zu läuten. Kamera hinter der
  Figur mit Zielerfassung und Kollision, drei leichte Schläge als Kette, schwerer Schlag, Rundumschlag,
  Ausweichrolle, Blocken mit Parade im ersten Moment und Gnadenstoß danach, Ausdauer, Trefferstopp, eine
  Spur der Klinge und Lampenöl, mit dem die Klinge brennt. Gebannte, Hunde, Fledermäuse und Moorbrut holen
  deutlich aus und taumeln nach einer Parade; zwei Endgegner mit Kampfplatz und eigener Musik (der
  Schlachter vom Fischmarkt, der Wasserspeier vom Domdach, der in der zweiten Hälfte fliegt). Brunnen als
  Rastplätze, die auf der Memory Card sichern. Drei Gebiete als Level-Assets mit Sektoren und Sichtbarkeit,
  Mondlicht, Laternen und Fenster in die Ecken gebacken, dichter Nebel. Mit PSYQ oder PSn00bSDK.
- ps1lib `r3d` zeichnet mit Nebel deutlich schneller: Flächen ganz vor dem Nebelbeginn nehmen die
  schnellen Wege wie ohne Nebel, Flächen im Nebel bekommen ihre Eckfarben gemischt und werden wortweise in
  den Puffer geschrieben (texturiert mit Gouraud und ohne Textur). Das Bild bleibt gleich. Außerdem baut
  `r3d.c` jetzt auch mit allen Warnungen ohne Meldung. „ps1lib aktualisieren“ bringt das in bestehende Projekte.
- Snippets **Hack'n'Slash (3D)**: ein Hack'n'Slash in der dritten Person ganz ohne Grafik-Dateien. Die
  Arena ist Text mit 24 × 30 Feldern. Daraus entstehen Boden und Mauern in Kacheln mit Mondlicht,
  Laternenschein und Nebel. Held und Kreaturen sind Figuren mit Bones aus Quader-Listen. Der Held hat eine
  Hellebarde mit Schlagkette, schwerem Schlag und Rundumschlag, dazu Rolle, Block, Ausdauer und
  Zielerfassung. Die Kamera weicht Mauern aus, Treffer halten das Bild kurz an. Nebelgänger wecken ihr
  Rudel und holen sichtbar aus (`ps1slash`). Darauf bauen auf:
  - Parade und Gnadenstoß (`ps1slashparry`).
  - Spur der Klinge, Funken, Lichtschein und brennendes Öl (`ps1slashfx`).
  - Nachthund, Fledermaus und Koloss mit Druckwelle (`ps1slashfoes`).
  - Der Torwächter mit Nebeltor, Wut in der zweiten Hälfte und Lebensbalken (`ps1slashboss`).
  - Brunnen, Heiltränke und Erwachen am letzten Brunnen (`ps1slashrest`).

  Läuft mit allen Zusätzen mit 30 Bildern pro Sekunde, mit PSYQ oder PSn00bSDK.
- ps1lib `stage.c` baut mit PSYQ und allen Warnungen ohne Meldung.
- Neue Vorlage **Dungeon Crawler (3D)** „Schichtwechsel“: Silberbach im Erzgebirge, November 1897. Die
  Nachtschicht der Grube „Tiefe Hoffnung“ ist nicht ausgefahren. Jost, der Hauer, Rieke, die
  Schießmeisterin, und Anselm, der Steiger, fahren ein, um die acht Kumpel herauszuholen.
  - Steuerung: Ego-Perspektive Feld für Feld mit weichem Übergang. Jede Figur hat eine eigene Taste und
    Abklingzeit: Jost die Keilhaue, Rieke Zwille und Dynamit, Anselm Barte und Verbandszeug. Wer
    ohnmächtig wird, kommt mit Riechsalz wieder zu sich.
  - Kreaturen: Ratten, Asseln, Kobolde mit Steinwürfen, Irrlichter, die explodieren, und die Alten, die an
    der Lampe saugen. Dazu zwei Endgegner, die Asselkönigin und der Bergmönch. Die Kreaturen rücken per
    Breitensuche nach, holen deutlich aus und greifen auch von der Seite an.
  - Rätsel: Türen, Wettertüren, Gitter mit Hebeln und einer Trittplatte, ein Hunt zum Schieben,
    Bruchgestein und Silbererz zum Aufhauen, Wasser zum Abpumpen und Schlagwetter, die Feuer und Dynamit
    entzünden.
  - Lampe: Die Grubenlampe brennt Öl. Mit dem Öl schwindet die Sicht.
  - Karten: Drei Sohlen sind Text-Karten aus `tools/gen-assets/crawl-levels.js`, das sie auch auf
    Erreichbarkeit prüft. Daraus entstehen beim Laden Stollen-Meshes in Kacheln mit einem Texturatlas
    und dem eingebackenen Licht von Grubenlampen und Kristallen.
  - Außerdem: eine Grubenkarte, Tafeln mit Notizen und der Förderkorb als Rastplatz mit Memory Card.
    Neue Musik und Geräusche.

  Mit PSYQ oder PSn00bSDK.
- ps1lib `r3d`: Neue Funktion `r3d_set_center(x, y)` legt die Bildmitte der Projektion fest, etwa
  für ein 3D-Bild über einer HUD-Leiste. Sichtprüfung und Clipping richten sich danach. „ps1lib
  aktualisieren“ bringt das in bestehende Projekte.
- Snippets **Dungeon Crawler (3D)**: ein Dungeon Crawler in der Ego-Perspektive ganz ohne
  Grafik-Dateien (`ps1crawl`).
  - Das Gewölbe ist Text mit 24 × 24 Feldern. Daraus entstehen beim Laden Boden, Wände und Decke als
    Meshes in Kacheln. Der Fels ist rau, die Mauern bestehen aus Quadern, und das Licht der Laternen ist
    mit Sichtprüfung eingebacken.
  - Der Trupp geht Feld für Feld mit weichem Übergang und öffnet Türen.
  - Drei Mitglieder haben je eine Taste und eine Abklingzeit: Streitaxt, Armbrust und Streitkolben,
    jeweils im Bild zu sehen.
  - Ratten und Wiedergänger rücken per Breitensuche nach, holen deutlich aus und greifen auch von der
    Seite an. Ein Pfeil am Bildrand zeigt das.

  Darauf bauen auf:
  - Karte mit Sichtlinie (`ps1crawlmap`).
  - Hebel, Gitter, Trittplatten, Kisten zum Schieben und Ziehen, Schlüssel und verschlossene Türen
    (`ps1crawlswitch`).
  - Spinne mit Netzen, Irrlicht und Steinwächter (`ps1crawlfoes`).
  - Laterne mit Öl, das die Sichtweite bestimmt (`ps1crawllamp`).
  - Heiltränke, Riechsalz, Tafeln und ein Altar als Rastplatz (`ps1crawlitems`).

  Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Schleichspiel (3D)** „Katzensprung“: Herbst 1928, die Villa des Konsuls Kaspar Brack am
  See. Ida Fink, früher „die Katze“ im Zirkus Fink, holt das Bild ihrer Großmutter zurück: durch den Park,
  durch die Villa, hinauf in die Galerie und über die Dächer davon.
  - Kamera: schräg von oben und in Vierteln drehbar. Wände zwischen Kamera und Ida werden durchsichtig.
  - Wachen: Sie laufen Runden aus Wegpunkten mit Wartezeit und Blickrichtung. Ihre Sichtkegel liegen auf
    dem Boden und enden an Wänden. Wie weit eine Wache sieht, hängt vom Licht ab, in dem Ida steht, und
    davon, ob sie sich duckt oder rennt. Der Kegel zeigt genau diese Weite.
  - Entdecken: Erst füllt sich der Verdacht („?“), dann kommt Alarm („!“) mit Suchen, Pfiff und Glocke.
    Die Wachen gehen per Breitensuche zu Geräuschen, zu ausgeschalteten Lampen und zu betäubten
    Kollegen.
  - Geräusche: Kies und knarrende Dielen sind laut, Teppich ist leise. Kieselsteine lenken ab, und ein
    Ring auf dem Boden zeigt, wie weit ein Geräusch trägt.
  - Werkzeuge: Verstecke in Schränken und Büschen, Äther von hinten, der Dietrich als Zeitspiel und ein
    Tresor mit Zahlenschloss. Dazu Lichtschalter und ein Sicherungskasten.
  - Gegenspieler: ein Wachhund, der riecht, ein Diener, der läutet, und Oberwachtmeister Kroll mit
    Taschenlampe.
  - Karten: Drei Ebenen sind Text-Karten aus `tools/gen-assets/sneak-levels.js`, das sie auch prüft.
    Daraus entstehen beim Laden Böden, Wände, Hecken und Mauern in Kacheln mit Texturatlas und
    eingebackenem Licht, das sich beim Schalten nur neu färbt.
  - Außerdem: Standuhren sichern den Stand, es gibt eine Wertung je Ebene, die Memory Card und einen
    Abspann vor dem Mond. Neue Musik und Geräusche.

  Mit PSYQ oder PSn00bSDK.
- ps1lib `r3d`: Neue Funktion `r3d_set_shade(amount, r, g, b)` zieht alles, was danach gezeichnet wird,
  gleichmäßig um amount/4096 zu einer Farbe hin, unabhängig von der Tiefe. So lassen sich etwa Figuren und
  Möbel im Schatten abdunkeln. Die Funktion nutzt den Nebel und ersetzt ihn, 0 schaltet beides aus.
  „ps1lib aktualisieren“ bringt das in bestehende Projekte.
- Snippets **Schleichspiel (3D)**: ein Schleichspiel schräg von oben ganz ohne Grafik-Dateien
  (`ps1sneak`).
  - Das Lager ist Text mit 24 × 24 Feldern. Daraus entstehen beim Laden Boden, Mauern, Regale und Kisten
    als Meshes in Kacheln, mit eingebackenem Licht der Laternen.
  - Die Kamera dreht sich in Vierteln, Mauern vor der Heldin werden durchsichtig.
  - Wachen laufen Runden mit Wartezeit und Blickrichtung und öffnen Türen. Ihr Sichtkegel endet an
    Wänden und ist so lang, wie die Wache die Heldin gerade sähe: im Licht weit, im Dunkeln kurz.
  - Verdacht („?“), Alarm („!“) mit Pfiff, Suchen und Rückkehr auf die Runde. Kies und knarrende Dielen
    sind laut, Teppich ist leise, und ein Ring zeigt, wie weit ein Geräusch trägt.

  Darauf bauen auf:
  - Kieselsteine zum Ablenken mit Zielring und Wurfbogen (`ps1sneakthrow`).
  - Schrank und Kiste als Verstecke, Äther von hinten, Wachen wecken betäubte Kollegen
    (`ps1sneakhide`).
  - Laternen löschen, Wachen zünden sie wieder an (`ps1sneaklights`).
  - Beute, Dietrich als Zeitspiel und eine Wertung (`ps1sneakloot`).
  - Ein Wachhund, der riecht und bellt (`ps1sneakdog`).

  Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Beat'em up (3D)** „Faustregel“: Möwenhafen an der Nordsee, Sommer 1986. Die Bande „Die
  Krähen“ hat sich den Hafen, die alte Markthalle und den Jahrmarkt genommen, ihr Anführer Konrad Rabe
  kassiert bei jeder Bude ab. Jule und Ben Hartmann, deren Eltern die Losbude betreiben, holen sich die
  Stadt zurück, allein oder zu zweit: Spieler 2 steigt jederzeit mit START ein.
  - Kamera: Sie schaut von vorn auf die Straße und bleibt in jeder Zone stehen, bis alle Gegner liegen.
    Dann zeigt ein Pfeil „LOS!“ weiter.
  - Kämpfen: Figuren mit Bones und Posen. Jule tritt eine Kette aus vier Schlägen, Ben boxt drei. Dazu
    Sprungangriff, Anlauf mit Angriff aus dem Lauf und ein Spezialangriff, der Leben kostet. Wer in einen
    Gegner hineinläuft, packt ihn: Knie oder Kopfstoß, dann der Wurf, der andere mit umreißt.
  - Treffer: Trefferstopp, Funken und Rucken. Wer zu viel einsteckt, geht zu Boden und steht mit kurzer
    Unverwundbarkeit wieder auf.
  - Gegner: Höchstens zwei greifen einen Spieler gleichzeitig an, die anderen lauern im Halbkreis. Krähen
    flankieren, Spatzen treten und sind weg, Elstern werfen Flaschen, Raufbolde rennen los und packen zu.
  - Endgegner: Hinnerk der Kranführer mit Stampfer und Anlauf, die Zwillinge Pit und Pat (einer hält
    fest, der andere schlägt) und Rabe mit Stock, Sprung, Abwehr und einem Schwarm Krähen.
  - Kisten, Fässer und Fischkisten gehen zu Bruch. Darin liegen Äpfel, Fischbrötchen, Bratwurst, Münzen und
    das Glücksschwein für ein Leben mehr.
  - Strecken: Drei Abschnitte sind Text-Streifen aus `tools/gen-assets/brawl-stages.js`, das sie auch
    prüft. Daraus entstehen beim Laden Pflaster, Kaimauer, Wasser, Hallenwände, Buden und Zelte in
    Kacheln mit Texturatlas und eingebackenem Laternenlicht. Kutter schaukeln, Karussell und Riesenrad
    drehen sich.
  - Außerdem: Leben, Fortsetzungen, Punkte mit Zeit- und Lebensbonus, Memory Card (erreichter Abschnitt
    und Bestwert). Neue Musik und Geräusche.

  Mit PSYQ oder PSn00bSDK.
- Snippets **Beat'em up (3D)**: ein Beat'em up von vorn ganz ohne Grafik-Dateien (`ps1brawl`).
  - Die Straße ist Text, je Feld ein Zeichen für Häuser, Boden und Laternen. Daraus entstehen beim Laden
    Fahrbahn, Gehweg und Häuser als Meshes in Kacheln, mit eingebackenem Licht.
  - Die Kamera hält in Zonen, bis alle Gegner liegen. Die Gegner kommen von links, rechts oder aus einer
    Tür.
  - TILDA schlägt eine Kette aus drei Schlägen und tritt aus dem Sprung. Treffer lassen kurz stillstehen,
    sprühen Funken und werfen um.
  - Höchstens zwei Schläger greifen zugleich an, die anderen lauern im Halbkreis.

  Darauf bauen auf:
  - Packen, Knie und Wurf, der andere mit umreißt (`ps1brawlgrab`).
  - Rennen, Rempler, Rundumschlag und Drehtritt (`ps1brawlmoves`).
  - Kisten, Fässer und Tonnen mit Essen und Geld (`ps1brawlprops`).
  - Flaschenwerfer, Raufbold mit Anlauf und Klammerer (`ps1brawlfoes`).
  - Endgegner mit Stampfer, Druckwelle und Verstärkung (`ps1brawlboss`).
  - Zu zweit: Spieler 2 steigt mit START ein (`ps1brawl2p`).
- **Die IDE spricht jetzt auch Englisch, Französisch, Spanisch und Japanisch.** Sie folgt der Sprache von
  Windows, in den Einstellungen unter „IDE › Sprache“ lässt sie sich fest einstellen. Übersetzt sind Menüs,
  Dialoge, Meldungen, Build-Ausgabe und Kommandozeile, Namen und Beschreibungen aller Vorlagen und Snippets
  und die Hilfe zu ps1lib. Der Code der Vorlagen mit seinen Kommentaren bleibt Deutsch. Die Umgebungsvariable
  `PS1IDE_LANG` wählt die Sprache für einen einzelnen Start. `node tools/i18n.js` prüft die Kataloge in
  `resources/i18n` und zeigt, was für eine neue Sprache fehlt.
- Neue Vorlage **Rallye (3D)** „Hoehenrausch“: Rallye Wolfsgrat, Oktober 1985. Vera Kessler fährt,
  Tobias Brandl liest den Aufschrieb.
  - Prüfungen: drei Wertungsprüfungen gegen die Uhr, jede auf einer anderen Höhe. Schotter über Kuppen,
    Sprünge und durch eine Furt am Hollerbach (420–508 m), Asphalt in fünf Kehren den Wolfsgrat hinauf
    zwischen Felswand, Abgrund und Leitplanken (610–752 m), Schnee und Eis über das Hochkar bei Schneefall
    (1200–1314 m).
  - Fahrphysik: vier Räder mit Federn, Dämpfern und Stabilisatoren, Nicken, Wanken und Lastwechsel, Reifen
    mit Schräglauf und Haftgrenze je Untergrund, Kreis der Kräfte, Handbremse, Flug und Landung, Motor mit
    Drehmomentkurve und fünf Gängen (Automatik oder Hand). Fahrhilfen gegen Durchdrehen und Blockieren
    lassen sich abschalten. FALKE hat Heckantrieb, BISON Allrad.
  - Beifahrer: Er sagt jede Kurve so früh an, wie es das Tempo verlangt, mit Grad, Kehre, LANG, ZIEHT ZU,
    Kuppe, Sprung und ACHTUNG, und zeigt die nächste Stelle dahinter.
  - Strecken: Die Prüfungen sind Aufschriebe in Text (`tools/gen-assets/rally-stages.js`), das Skript
    prüft sie auch. Daraus entstehen Abschnitte alle 4 m mit Querprofil, beim Laden Fahrbahn, Bankett,
    Wiesen, Felswände und Abgründe in Kacheln mit Texturatlas und eingebackenem Sonnenlicht, in der Ferne
    gröber. Dieselben Daten liefern der Physik Höhe und Neigung unter jedem Rad.
  - Außerdem: Verfolgerkamera nah, weit oder auf der Motorhaube, Panorama-Himmel mit Bergen, Staub,
    Schneestaub, Wasser und Funken, Zuschauer, die zurückspringen. Zwischenzeiten, Höhenprofil, Strafzeit
    fürs Zurücksetzen, Rallye gegen sieben Konkurrenten mit Gesamtwertung oder einzelne Prüfungen,
    Bestzeiten auf der Memory Card. Neue Musik, der Motor klingt nach Drehzahl.

  Mit PSYQ oder PSn00bSDK (mit PSYQ gemessen: 30 Bilder pro Sekunde in allen drei Prüfungen).
- Snippets **Rallye (3D)**: ein Rallyespiel ganz ohne Grafik-Dateien (`ps1rally`).
  - Die Prüfung ist ein Aufschrieb in Text, mit Kurven, Kehren, Steigungen, Kuppen, Sprüngen, Belag,
    Leitplanken und dem, was neben der Straße liegt. Daraus entstehen beim Laden Abschnitte alle 4 m und
    Gelände in Kacheln mit eingebackenem Sonnenlicht, Bäumen, Leitpfosten und Bannern über Start und Ziel.
  - Zwei Prüfungen: Kammweg auf Schotter und Hochalm mit Schnee, Eis, Felswand, Abgrund und zwei Kehren.
  - Dieselbe Fahrphysik wie in der Vorlage, FALKE mit Heckantrieb und BISON mit Allrad aus Quadern.
  - Verfolgerkamera nah, weit und auf der Motorhaube, Countdown, Uhr, Höhe, Zieltafel mit Bestzeit.

  Darauf bauen auf:
  - Beifahrer mit Pfeil, Stufe und Entfernung (`ps1rallynotes`).
  - Staub, Schnee, Erdbrocken, Reifenqualm und Funken (`ps1rallyfx`).
  - Geisterauto der besten Fahrt und Zwischenzeiten (`ps1rallyghost`).
  - Drehzahlmesser mit Schaltblitz, Handschaltung und Start mit Drehzahlfenster (`ps1rallygears`).
  - Karte der Prüfung und Höhenprofil (`ps1rallymap`).
  - Zuschauer, die jubeln und zur Seite springen (`ps1rallycrowd`).
- ps1lib mit PSn00bSDK: 3D-Welten dürfen jetzt größer als ±32767 Einheiten sein. `CompMatrixLV` und
  `ApplyMatrixLV` von PSn00bSDK laden den 32-Bit-Vektor in 16-Bit-Register der GTE, ab 327 m (bei 1 cm je
  Einheit) liefen die Verschiebungen über und Meshes verschwanden oder lagen falsch. ps1lib ersetzt beide
  durch Fassungen, die wie PSYQ mit 32 Bit rechnen (`sdk.c`). „ps1lib aktualisieren“ bringt das in
  bestehende Projekte.
- Neue Vorlage **Rollenspiel (3D)** „Brückenschlag“: Das Hochwasser hat die Brücke über die Lind
  fortgerissen. Lindenau und Birkenfeld am anderen Ufer geben einander die Schuld, und im Moor staut der
  Moorwicht den Bach. Greta, Zimmerin auf der Walz, baut mit der Kräuterfrau Alwine und dem Lausbuben Fips
  erst einen Steg und dann, mit beiden Dörfern, die neue Brücke.
  - Welt: acht Karten in 3D schräg von oben, zwei Dörfer mit Fachwerkhäusern, Gasthaus, Schmiede und
    Laden, der Eichwald mit Köhler und Alter Eiche, das Hochmoor mit Staudamm. Boden in Kacheln aus einem
    Texturatlas mit eingebackenem Sonnenlicht und Schatten, Wald als Laubdach, schimmerndes Wasser. Häuser
    und Wald, die die Heldin verdecken, werden durchsichtig, L1 und R1 drehen die Kamera.
  - Welt als Text: Karten aus Zeichen, Leute, Gegenstände, Läden, Aufträge und Dialoge stehen in
    `tools/gen-assets/quest-world.js`, Dialoge in einer kleinen Skriptsprache mit Bedingungen, Merkern und
    Antworten zur Auswahl. Das Skript prüft alles und schreibt `src/world.h`.
  - Leute: Figuren mit Bones gehen, reden und arbeiten, die Gruppe folgt der Heldin, Leute gehen umher,
    Hühner picken. Dialoge mit Bildern der Sprecher in einer eigenen Schrift mit Umlauten.
  - Spiel: Wanderbuch mit acht Aufträgen, Gegenstände, Ausrüstung (Waffe, Kleidung, Talisman), Läden,
    Gasthäuser, Truhen und Bildstöcke zum Rasten. Gegner laufen sichtbar über die Karte; wer sie berührt,
    kämpft rundenweise nach Tempo mit Techniken, Kräutern und Kniffen, Schwächen gegen Feuer und Kraut,
    Gift, Schlaf, Mut und Wurzeln, Stehlen und Fliehen, zwei Endgegner.
  - Außerdem: Spielstand auf der Memory Card, Musik für Titel, Dörfer, Wald, Moor, Kampf, Endgegner und
    Fest, Geräusche.

  Mit PSYQ oder PSn00bSDK (mit PSYQ gemessen: 30 Bilder pro Sekunde auf den Karten).
- ps1lib: `skel_update` rechnet die Bones jetzt mit der GTE statt in Software, Bit für Bit mit demselben
  Ergebnis. Eine Figur mit elf Bones kostet damit deutlich weniger Rechenzeit, das hilft allen Vorlagen
  mit Figuren. „ps1lib aktualisieren“ bringt das in bestehende Projekte.
- Snippets **Rollenspiel (3D)**: ein Rollenspiel ganz ohne Grafik-Dateien (`ps1quest`).
  - Das Dorf Erlengrund am Tag vor dem Erntefest, in 3D schräg von oben. Die Karte ist Text, beim Laden
    entstehen der Boden in Kacheln mit eingebackenem Sonnenlicht, Fachwerkhäuser, Bäume, Zäune, Brunnen
    und ein Umland aus Wald rund um die Karte. Häuser vor der Heldin werden durchsichtig, L1 und R1
    drehen die Kamera.
  - Leute aus Quadern mit Bones gehen, reden, arbeiten und gehen umher.
  - Gespräche und Abläufe stehen in einem Skript aus Textzeilen, das erst zur Laufzeit gelesen wird, mit
    Bedingungen, Merkern und Antworten zur Auswahl. Zeilen für fehlende Zusätze werden übersprungen.
  - Als Beispiel eine kleine Geschichte mit acht Leuten: Brief, Öl für die Mühle, Mehl für das Festbrot.

  Darauf bauen auf:
  - Tasche, Truhen und Taler (`ps1questitems`).
  - Laden und Gasthaus (`ps1questshop`).
  - Gefährten, die der Heldin folgen (`ps1questparty`).
  - Wanderbuch mit Aufträgen und einem Zeichen über der nächsten Person (`ps1questjournal`).
  - Sichtbare Gegner und Kämpfe in Runden mit Gefährten, Kräutern, Stufen und Beute (`ps1questfight`).
  - Spielstand auf der Memory Card mit „Weiterspielen“ beim Start (`ps1questsave`).

  Mit PSYQ oder PSn00bSDK (mit PSYQ gemessen: 30 Bilder pro Sekunde).
- ps1lib: Nach den Schatten von `r3d_shadow` und nach `hud_panel` und der Scheibe von `hud_gauge` steht
  die Mischart wieder auf 50/50. Vorher dunkelten danach gezeichnete halbdurchsichtige Flächen ohne
  Textur (`PSM_SEMI`) ab, statt durchsichtig zu werden. „ps1lib aktualisieren“ bringt das in
  bestehende Projekte.



- Neue Vorlage **Skateboard (3D)** „Brettspiel“: Sommer 1989 in Kesselheim. Das Freibad ist geschlossen
  und das Becken leer, am Güterbahnhof haben die Skater aus Paletten eine Halfpipe gebaut, und abends
  gehört der Marktplatz ihnen. Nele, Kalle und Horst (Horst erst mit allen drei Aufklebern).
  - Drei Parks: FREIBAD mit großem Becken, Sprungbrett und Rutsche, GÜTERBAHNHOF mit Halfpipe aus
    Paletten, Containern, Gleisen, Wagen und Stellwerk, MARKTPLATZ am Abend mit Rathaustreppe, trockenem
    Brunnen, Bühne, Marktständen, Straßenbahn und leuchtenden Laternen.
  - Parks als Bauteile: Kästen, Schrägen, Treppen, Quarterpipes mit Vert, runde Ecken, leere Becken,
    Gleise, Geländer, Modelle, Buchstaben, Lücken und Ziele stehen in `tools/gen-assets/skate-parks.js`.
    Der Generator prüft sie und schreibt `src/parks.h`, beim Laden entstehen Meshes mit Texturatlas
    und eingebackenem Sonnenlicht.
  - Physik: Das Brett folgt der Oberfläche über Rampen und Becken, an senkrechten Kanten geht es gerade
    hinauf und zurück.
  - Tricks: Ollie, Flips, Grabs, Drehungen, Grinds und Slides mit Gleichgewicht, Lip-Tricks auf der
    Kante, Manuals, Reverts und Spezialtricks. Combos zählen Summe mal Anzahl, wer schief landet, stürzt.
  - Karriere: zwei Minuten je Runde, je Park neun Ziele (Punkte, B-R-E-T-T, Duschen, Pakete, Tauben,
    Lücken, Combos, ein versteckter Aufkleber), neue Parks werden frei.
  - Figuren mit Bones in Posen für jeden Trick, Verfolgerkamera nah oder weit, Funken, Staub und Wasser.
  - Außerdem: HUD in eigener Schrift, Pause mit Zielliste, Rekorde auf der Memory Card, Musik für Titel
    und jeden Park, Geräusche.

  Mit PSYQ oder PSn00bSDK.
- Snippets **Skateboard (3D)**: ein Skateboard-Spiel ganz ohne Grafik-Dateien (`ps1skate`).
  - Der Schulhof hinter der Turnhalle als Park aus Bauteilen im Code: Kästen, Schrägen, Treppen und
    Quarterpipes mit Vert und Deck, Rohre, Kanten und Copings. Beim Laden entstehen Meshes mit
    eingebackenem Sonnenlicht und Schatten.
  - Physik, die der Oberfläche folgt, Ollie, Drehungen und Stürze, zwei Skater aus Quadern mit Bones,
    Verfolgerkamera nah oder weit.

  Darauf bauen auf:
  - Flips, Grabs, Drehungen und Combos (`ps1skatetricks`).
  - Grinds und Slides mit Gleichgewicht (`ps1skategrind`).
  - Manuals und Reverts (`ps1skatemanual`).
  - Lip-Tricks auf der Kante (`ps1skatelip`).
  - Runden zu zwei Minuten, Buchstaben K-A-N-T-E, Lücken und sechs Ziele (`ps1skategoals`).
  - Rekorde auf der Memory Card (`ps1skatesave`).
  - Funken, Staub und Gras (`ps1skatefx`).

  Mit PSYQ oder PSn00bSDK.
- **Musik aus SoundFont und MIDI**: Neben XA-Musik von der CD spielt jetzt auch der Soundchip selbst
  Noten, mit PSYQ und PSn00bSDK.
  - Neue Asset-Typen „SoundFont (SF2) → Instrumente“ und „MIDI → Song“. Aus dem SoundFont werden
    SPU-Samples mit Schleifen, Hüllkurve, Tastenbereichen und Stimmung, aus jeder MIDI-Datei eine
    Notenliste von wenigen KB mit Tempo, Lautstärke, Panorama, Pitch Bend, Sustain und Schleife über die
    Marker „loopStart“ und „loopEnd“. Die Bank enthält nur die Instrumente, die die Songs des Projekts
    spielen. Die Asset-Seite zeigt Instrumente, Soundspeicher, Länge, Tempo und Marker.
  - Neues ps1lib-Modul `seq`: Songs abspielen, pausieren, ausblenden, schneller und höher spielen,
    einzelne Kanäle ein- und ausblenden, einzelne Noten für Jingles. Es meldet Schläge, Takte und Marker
    für Effekte im Takt.
  - Sechs Snippets unter „Audio“: laden und abspielen (`ps1seq`), Song wechseln mit Ausblenden, Musik
    in Ebenen, im Takt der Musik, Jingle aus einzelnen Noten, schneller und höher.
  - Das **Jump'n'Run (2D)** „Nachtlicht“ spielt seine Musik jetzt so.
    - Ein eigener SoundFont mit Spieluhr, Celesta, Pizzicato, Flöte, Streichern, Turmglocke, Horn und
      Schlagzeug.
    - Ein Stück für den Titel, je eines für die Gassen, die Dächer und den Uhrturm, ein Abspann und
      Jingles für „Geschafft“ und „Spiel vorbei“.
    - In der Pause schweigen Bass und Schlagzeug, die Laternen leuchten im Takt, und wenn im Uhrturm die
      Glocke schlägt, glüht der Mond auf.
    - Der Stern klingt als kleines Arpeggio auf der Celesta.
    - Die CD braucht das Spiel nicht mehr.

## 0.4.0 – 10.12.2026

- Neue Vorlage **Ego-Shooter (3D)** „Sturmflut“: Allein landest du in der Abenddämmerung an der
  Küstenfestung Kap Morra. Sprenge das Geschütz und das Munitionslager, setze im Funkraum den Funkspruch ab
  und entkomme mit dem Boot. Karabiner, Maschinenpistole und Handgranaten (mit Flugbahn und Abprallen),
  21 Gegner mit 12 Bones, die Wache stehen, Streife gehen, Schüsse hören, in Deckung knien und die letzte
  bekannte Position absuchen. Treffer mit Rückstoß, Sterbe-Animationen, Alarm, Mündungsfeuer, Explosionen,
  Rauch, Kompass zum nächsten Auftrag, drei Schwierigkeitsstufen, Musik und Geräusche. Läuft auch im vollen
  Burghof mit 30 Bildern pro Sekunde. Mit PSYQ oder PSn00bSDK.
- Snippets **Ego-Perspektive & Level**: Level laden und durchlaufen (`ps1level`), Schuss als Strahl bis
  zur Wand, Sichtprüfung Gegner → Spieler, Waffe vor der Kamera, Figur mit Bones und Grob-Modell in der
  Ferne. Snippets können jetzt auf einem anderen aufbauen (Feld `requires`, z. B. nutzt der Schuss `lvl`
  und `eye` aus `ps1level`).
- Neuer Asset-Typ **Level (OBJ mit Sektoren)**: Aus einer OBJ wird ein Level mit Kollision und
  vorberechneter Sichtbarkeit (PVS); große Sektoren werden in Teilstücke zerlegt (Option „Teilstücke“).
  Dazu das ps1lib-Modul `level` (Laden, Zeichnen nach Sichtbarkeit, Laufen mit Stufen und Wänden, Boden
  unter einem Punkt, Strahl- und Sichtprüfung).
- ps1lib `r3d`: Flächen, die die Kamera schneiden, werden mit `r3d_set_clip(1)` zugeschnitten statt
  weggelassen (wichtig in der Ego-Perspektive). `r3d_set_ot_range` legt fest, in welchen Teil der
  Zeichenreihenfolge ein Modell kommt (z. B. die Waffe vor allem anderen). Texturierte und einfarbige Flächen
  ohne Nebel werden schneller gezeichnet.
- Neue Vorlage **Fußball (3D)** „Bolzplatz“: Käfigfußball 5 gegen 5 unter Flutlicht, mitten in einer
  Zechenstadt (Rundum-Panorama aus Blender). Laufen, Sprinten, Pass, Steilpass, Heber, Schuss mit
  Kraftanzeige, Direktabnahme, Kopfball, Grätsche (wer nur den Gegner trifft, verursacht einen Freistoß).
  Ballphysik mit Aufspringen, Bande, Pfosten, Latte und Netz, das sich bei einem Tor ausbeult. Die
  Mannschafts-KI spielt in einer Formation, der Torwart stellt sich und hechtet. Nach jedem Tor gibt es
  eine Wiederholung in Zeitlupe aus einer anderen Kamera. Vier Mannschaften, drei Stufen, drei
  Spielzeiten, zu zweit spielbar. Mit PSYQ oder PSn00bSDK.
- Neue Vorlage **Prügelspiel (3D)** „Steinkreis“: Zwei Kämpfer (Brann, Steinmetz, und Ilka, Hirtin,
  je in zwei Farben) treten in einem Steinkreis gegeneinander an. Schläge, Tritte, Kombos, Würfe mit
  Befreien, Blocken hoch und tief, Seitschritt, Sprungtritt, Spezialangriffe, Konter, Zeitlupe beim K.O.,
  Runden und Siegerposen. Gegen den Computer in drei Stufen, zu zweit oder im Training. Die Figuren sind
  Modelle mit Bones, die Posen stehen als Tabelle im Code. Mit PSYQ oder PSn00bSDK.
- Neues ps1lib-Modul `pano`: ein Rundum-Panorama (360-Grad-Bild aus Blender) als Hintergrund, das sich mit
  der 3D-Kamera dreht. Dazu das Snippet „Rundum-Panorama als Hintergrund“ und `r3d_projection()`
  (aktuelle Brennweite).
- Neue Vorlage **Survival-Horror (feste Kameras)**: Ein Leuchtturmwärter erkundet bei Sturm ein Haus
  und den Turm, findet Schlüssel, Sicherung und Leuchtpatronen und wehrt sich gegen Wesen aus dem Meer.
  Panzersteuerung, Zielen mit R1, feste Kameras vor vorgerenderten Hintergründen, Möbel und Treppen
  verdecken die Figuren, die Räume werden beim Durchqueren der Türen von der CD geladen. Mit PSYQ oder
  PSn00bSDK.
- **Blender-Anbindung**: „Build › Blender-Szene › Exportieren“ rendert die Kamerabilder der Szene
  `blender/level.blend` und schreibt Kameras, Boden, Zonen, Auslöser, Türen und Marken als C-Code. Dazu
  „Nur Daten exportieren“ (ohne Rendern) und „In Blender öffnen“. Blender steht als optionales Werkzeug
  auf der Seite „Toolchain“ (wird gesucht, sonst den Pfad angeben, ab Version 4.2).
- Neue ps1lib-Module `disc` (Dateien von der CD in den Speicher laden) und `stage` (Kulisse mit festen
  Kameras: Hintergrund und Verdecker zeichnen, Kamera nach Zonen wählen, auf dem Boden laufen und gleiten,
  Auslöser, Türen, Marken). `r3d` kann jetzt eine fertige Kameramatrix übernehmen
  (`r3d_camera_matrix`) und meldet die Zeichenreihenfolge für eine Tiefe (`r3d_ot_index`).
- Die VRAM-Ansicht zeigt Bilder, die sich eine Stelle teilen (wie die Kamerabilder), als einen Eintrag.

- Snippets **Action & Effekte**: Neon-Linien (gedrehte Formen, additiv), Partikel-Explosion,
  Bildschirmwackeln, Vektorschrift, Schießen in acht Richtungen mit den Symboltasten, Schüsse als
  Objekt-Pool.
- Jump'n'Run: Wer auf der auf- und abfahrenden Plattform pausiert, fällt nach dem Weiterspielen
  nicht mehr herunter. Auch das Landen auf der hochfahrenden Plattform klappt jetzt zuverlässig.
- Das LOD von ps1lib heißt in Vorlagen, Snippets und Doku nur noch „LOD-System“.
- **ps1lib läuft jetzt auch mit PSn00bSDK**: Grafik, Controller, Sound, XA-Musik, Memory Card, STR-Video,
  3D, Bones, HUD und Menüs. Alle sechs Spielvorlagen lassen sich wahlweise mit PSYQ oder PSn00bSDK anlegen
  (neue Auswahl „SDK“ im Dialog „Neues Projekt“, auf der Kommandozeile `new … --sdk psn00bsdk`).
  Spielstände sind zwischen beiden Versionen austauschbar.
- 57 der ps1lib-Snippets stehen auch in PSn00bSDK-Projekten zur Verfügung; die Vervollständigung kennt ps1lib
  dort ebenfalls.
- Neues ps1lib-Modul `sdk` (kommt automatisch mit): bindet die passenden SDK-Header ein und ergänzt unter
  PSn00bSDK die PSYQ-Namen (Tasten wie `PADstart`, `SetRotMatrix`, `ratan2` …). Für `FntPrint` gibt es
  `gfx_text_debug()`, weil PSn00bSDK immer eine Stream-ID braucht. Bestehende Projekte bekommen das Modul beim
  ps1lib-Update.
- PSn00bSDK-Projekte werden mit `-fno-strict-aliasing` übersetzt (wie PSYQ-Projekte schon immer).
- PSn00bSDK-Spiele mit Memory Card (Spiel-Grundgerüst, RPG, Arena …) blieben mit älteren OpenBIOS-Versionen
  beim Start schwarz: PSn00bSDK ruft für `_bu_init` und `_card_clear` BIOS-Einträge auf, die dort fehlen.
  ps1lib nimmt jetzt dieselben BIOS-Funktionen wie PSYQ. Bestehende Projekte: beim Öffnen das angebotene
  ps1lib-Update annehmen.

## 0.3.0 – 08.12.2026

- Vorlage **Top-Down-RPG** („The Three Crystals“): Kachelkarten mit Kamera, Dorf und Mine,
  Dialoge mit Story-Flags, Schwertkampf gegen Schleime, Truhen, Herzen und Spielstand auf der
  Memory Card. Grafik, Musik und Soundeffekte erzeugen die Skripte in `tools/gen-assets`.
- Vorlage **Arena-Shooter (Neon)** („Prism Arena“): Vektorgrafik nur aus Linien mit additivem
  Überblenden, eigene Vektorschrift, Arena mit Kamera, Gitter und Sternen, Gegnerwellen mit vier
  Gegnertypen, Extras, Bombe, Partikel-Explosionen und Highscore auf der Memory Card.
- Snippets **2D / Top-Down**: Tilemap aus Text, Kamera, Laufen mit Wand-Kollision, Rechteck-Kollision,
  Dialogfeld mit Schreibmaschinen-Text, Gegner-KI (wandern und verfolgen), Treffer mit Rückstoß,
  Tiefe nach Y, Szenenwechsel mit Abblende, Figur mit vier Richtungen.
- Snippet-Liste: die Grundlagen stehen vor 2D und 3D.

## 0.2.0 – 08.12.2026

- **Debugger:** Haltepunkte, Einzelschritte, Aufrufliste und Variablen mit GDB im Emulator (F6).
- **PSn00bSDK:** Projekte mit dem freien SDK anlegen, bauen und starten, Vorlage „Hallo Welt (PSn00bSDK)“,
  Vervollständigung aus den PSn00bSDK-Headern und eigene Snippets (Präfix `pn`).
- **Installer:** `install.cmd` oder ein PowerShell-Befehl installiert die IDE für den Benutzer, mit
  Startmenü, Desktop-Verknüpfung, Eintrag unter „Apps“ und eigenem Icon.
- **Musik:** XA-Musik von CD (ps1lib-Modul `music`), in Stereo und ohne Übersteuern.
- **Video:** STR-Videos abspielen (ps1lib-Modul `video`), Intro-Video in Star Catcher.
- **Memory Card:** Spielstände mit Titel und Icon speichern und laden (ps1lib-Modul `card`).
- **3D:** Große Flächen werden beim Konvertieren unterteilt und verschwinden nicht mehr am Bildrand.
- Neues Projekt: Vorlagen mit Vorschaubild und Beschreibung.
- Star Catcher: Sterne landen nur noch dort, wo man sie erreichen kann.

## 0.1.0 – 07.12.2026

Erster Stand im Repository:

- Editor (Monaco) mit PSYQ-Vervollständigung, Hover-Hilfe und Snippets.
- Build-System: C → PS-EXE → CD-Image, inkrementell, Debug und Release.
- Asset-Konverter: PNG → TIM, WAV → VAG/XA, Video → STR, OBJ → 3D-Modell.
- Start im Emulator PCSX-Redux, Anzeige der VRAM-Belegung.
- Toolchain-Download mit Prüfsummen, Spiegeln und Offline-Paket.
- Hilfsbibliothek ps1lib (Grafik, Controller, Menüs, Sound, 3D, Skelette, HUD).
- Vorlagen: Hallo Welt, Spiel-Grundgerüst (Star Catcher), 3D-Rennspiel, 3D-Flugspiel, 3D-Jump'n'Run.
- Selbst-Update aus dem GitHub-Repository.
