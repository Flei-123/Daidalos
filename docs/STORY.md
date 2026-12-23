# Story Design — "Das lügende Logbuch" (Arbeitstitel)

Story-Game im King's-Quest-Stil (Narrator, Rätsel, Inventar) für die Daidalos-Engine.
Variante B: Kapitäns-Logbuch als unzuverlässiger Narrator.

## Prämisse

Kapitän Silas Vane fand vor 30 Jahren einen Schatz — und schloss dafür einen Vertrag
mit dem "Buchhalter der Meere": Der Schatz gehört ihm, doch er darf die Wahrheit nie
wieder sagen. Sein Logbuch lügt seitdem. Vane starb, das Logbuch spricht weiter.

Mara, junge Navigatorin und Kartenzeichnerin, erbt das Logbuch. Sie ist die Einzige,
die es enttarnen kann — denn sie liest Zeichen statt Worte.

## Kernmechanik

- Das Logbuch (Narrator-Stimme) führt die Spielerin — jede Seite behauptet einen Weg.
- Pro Seite ist mindestens eine Aussage falsch. Die Umwelt verrät die Wahrheit:
  Gezeiten, Sterne, Schatten, NPCs, Karten.
- Spieler sammelt "Wahrheiten" gegen die Lügen des Logs — je mehr, desto ehrlicher
  wird die Stimme. Das Logbuch ist gefangen und will raus.
- Der Fluch zwingt zum Lügen; die Wahrheit steckt ZWISCHEN den Zeilen.

## Figuren

- **Kapitän Silas Vane** — die Stimme des Logbuchs. Grantig-seemännisch, markig,
  Galgenhumor, lügt unfreiwillig. ("Halt dich an mein Log, Mädchen — und nicht an
  den Quatsch, was du da siehst.")
- **Mara** — Heldin. Navigatorin, stur, Kartografin. Ihr Beruf ist thematisch der
  Schlüssel: Karten lügen nicht, Worte schon.
- **Der Buchhalter der Meere** — Antagonist. Sammelt die "wahren Geschichten",
  erzwingt die Lügen. Der Vertragshelfer.
- **Eli** — Schiffsjunge, Comic-Relief, glaubt alles vom Log.
- **Die Hexe von Salzbrand** — Verbündete NPC, erkennt Flüche.
- **Salomon** — alter Händler in der Taverne, letzter Lebender der Vane sah,
  erzählt die Gegenversion.

## Kapitel

### 1 — Das Log erwacht
Hafen + erste Insel. Logbuch führt ein, erste bewusste Lüge (Tutorial der Mechanik:
NPC widerspricht → Lüge markieren). Rätsel: Hafen-Logik, erste falsche Schatzkarte.

### 2 — Inseln der Lügen
Drei Inseln, pro Insel eine große Lüge (falscher Kurs, falscher Name, falsche
Gezeiten). Umwelt wird zur Wahrheitsquelle (Sterne, Schatten, Wasser).
Mitte-Twist: Vane hat den Schatz nicht gefunden — er hat ihn gestohlen.
Der Schatz IST der Vertrag.

### 3 — Die letzte Seite
Der Sitz des Buchhalters der Meere. Finale mit Wahl:
- **Ende A**: Macht der Lüge übernehmen (Fluch weitergeben) — Vane: "Wer lügt, herrscht."
- **Ende B (True)**: Vane befreien, Vertrag zerstören — die Welt muss ohne
  "erzählte Wege" klarkommen.

### False-Ending (KQ-Style)
Kapitel 2 Mitte: dem Log unkritisch folgen → scheinbar gutes Ende
("Mara fand den Schatz, alle lebten glücklich"), Narrator schließt das Buch,
Game Over. Hinweis: "Die Seite war eine Lüge. Von Anfang an." → zurück ins Spiel.

## Puzzle-Typen

- **Widerspruch**: NPC sagt X, Log sagt Y, Umwelt zeigt Z — wer lügt?
- **Karten-Rätsel**: Seekarte + Gezeiten + Sternenstand gegen die Log-Angabe.
- **Sprach-Rätsel**: Vanes Sätze sind doppeldeutig ("der Fels, der nie schweigt"
  = Wasserfall, nicht Echo).
- **Inventar-Klassiker**: Gewicht, Schlüssel, Symbolik.
- **Zeitdruck**: Sturm — Log gibt falschen Kurs, 60 Sekunden für den richtigen.

## Ton

Abenteuer mit Galgenhumor, ab Kapitel 2 zunehmend unheimlich.
Der Narrator ist markig-warm, aber nie vertrauenswürdig.

## Technik-Notizen (später)

- Logbuch-Stimme: mimo TTS oder eigene Aufnahme, abgespielt über aulos.
- Log-Einträge = Text-Events im JS-Behaviour-Layer, Lügen-Flags = Quest-State.
- Assets: Inseln/Schiffe/Taverne als CC0 low-poly Packs, Figuren über Mixamo
  (Auto-Rig), Heldenschiff + Hero in Blender. glTF/GLB direkt in Daidalos.
