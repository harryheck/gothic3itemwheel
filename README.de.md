# Gothic 3 Gamepad for Adanos

[English](README.md) · **Deutsch** · [Polski](README.pl.md)

Ein Schnellzugriffsrad und Schnelltasten für Tränke, um Gothic 3 auf der [Adanos Engine](https://github.com/RealBercik/Adanos-Engine-for-Gothic-3)
mit dem Controller zu spielen. Das Tool arbeitet neben der eigenen Controller-Unterstützung von Adanos und ändert
keine Datei von Adanos.

![Gothic 3 auf der Adanos Engine: LB halten, das Rad öffnet sich, auf einen Platz zeigen und loslassen](docs/screenshots/wheel.webp)

**[Neueste Version herunterladen](https://github.com/harryheck/gothic3gamepad/releases/latest)** (`G3PadAdanos-1.0.0.zip`),
danach weiter unter [Installation](#installation).

## Was du bekommst

| Das tust du | Das passiert |
|---|---|
| **LB / L1** kurz antippen | Adanos bekommt die Taste wie gewohnt. |
| **LB / L1** halten | Das Rad öffnet sich. Held und Kamera bleiben stehen. |
| Einen der beiden Sticks auf einen Platz richten oder mit dem Steuerkreuz weiterschalten | Der Platz leuchtet auf. |
| **LB / L1** loslassen | Der leuchtende Platz wird benutzt, zum Beispiel der Trank auf Platz 5. |
| **B / Kreis** bei offenem Rad | Das Rad schließt sich, nichts wird benutzt. |
| **LB / L1** halten und **X / Quadrat** drücken | Heiltrank |
| **LB / L1** halten und **Y / Dreieck** drücken | Manatrank |
| **LB / L1** halten und **A / Kreuz** drücken | Ausdauertrank |

Jede Taste in dieser Tabelle lässt sich ändern, und auch andere Tasten können Schnelltasten werden, zum Beispiel für
einen Schnellplatz auf dem Steuerkreuz. Siehe [Einstellungen](#einstellungen).

Das Rad zeigt alle zehn Schnellplätze so, wie sie gerade im Spiel belegt sind: mit den Gegenstandssymbolen, den Namen
in deiner Spielsprache und der Anzahl, die du jeweils dabeihast. Legst du im Inventar etwas anderes auf einen Platz,
zeigt das Rad es beim nächsten Öffnen. Die Trank-Schnelltasten zeigen, wie viele Tränke du hast; ein Trank, der dir
ausgegangen ist, wird abgedunkelt. Die Tastensymbole passen sich deinem Controller an: Xbox, PlayStation oder
Nintendo.

![Das Rad mit allen zehn Schnellplätzen, darunter die Schnelltasten für Tränke](docs/screenshots/wheel.png)

Direkt nachdem du ein Spiel geladen hast, braucht das Rad ein paar Sekunden, um dein Inventar zu finden. Bis dahin
zeigt es die Plätze aus deinem letzten Spielstand, und in der Zeile über dem Rad steht „Stand: Spielstand“.

Das Rad sieht aus wie der Kompass im HUD von Gothic 3. Seine zehn Plätze sind Scheiben aus dunklem, petrolfarbenem
Glas in einem feinen Rahmen aus dem Metall des Kompasses (Rand, Speichen und Innenring, eingefärbt nach dem
Kompassbild selbst) und wie das übrige HUD von links oben beleuchtet. Die Lilie der Kompassnadel ist der Zeiger. Wie
in der Schnellplatz-Leiste des HUD sind die Platznummern beige, die Stückzahlen gelb, und was du trägst oder in der
Hand hältst, liegt auf blauem Grund. Die Trank-Schnelltasten sitzen im Rahmen der Schnellplatz-Leiste selbst. Alles
nutzt die Schrift der Adanos-Oberfläche und die Gegenstandssymbole des Spiels. Aufbau und Bewegungen folgen dem
Vorbild heutiger Radialmenüs:

* das Spiel hinter dem Rad wird live unscharf gezeichnet und abgedunkelt, damit sich das Rad abhebt und die Welt
  im Blick bleibt;
* das Rad öffnet sich innerhalb einer Fünftelsekunde, nachdem du die Taste hältst, die Plätze öffnen sich
  nacheinander, die gewählte Scheibe leuchtet von innen auf, und der Zeiger folgt dem Stick;
* ruht der Stick auf der Grenze zwischen zwei Plätzen, bleibt der bisherige Platz gewählt, damit die Auswahl nicht
  flackert;
* beim Öffnen des Rads, beim Wechsel der Auswahl und beim Benutzen eines Platzes erklingen die Menüklänge von
  Gothic 3, in der Effektlautstärke, die du in Adanos eingestellt hast;
* der Controller gibt beim Wechsel der Auswahl einen leichten Vibrationsimpuls.

Bilder und Klänge werden jedes Mal aus deiner Gothic-3-Installation gelesen; nichts aus dem Spiel wird in diesen
Ordner kopiert. Das Rad wird auf der Grafikkarte gezeichnet, mit der Bildwiederholrate deines Bildschirms, und nur,
solange es offen ist.

## Installation

Du brauchst:

* Gothic 3 mit der Adanos Engine (getestet mit Adanos 1.0.7 und 1.1.0);
* Windows 10 oder 11, 64 Bit;
* einen Controller: Xbox, PlayStation, Nintendo Switch Pro oder jeden anderen, den Adanos unterstützt.

Mehr musst du nicht installieren. So geht's:

1. Lade `G3PadAdanos-1.0.0.zip` von der [Release-Seite](https://github.com/harryheck/gothic3gamepad/releases/latest) herunter.
2. Entpacke die ZIP-Datei **in deinen Adanos-Ordner** oder **daneben**. So oder so bekommst du einen Ordner
   `G3PadAdanos`, zum Beispiel `C:\Games\Adanos\G3PadAdanos` oder `C:\Games\G3PadAdanos`. Lass die Dateien darin
   zusammen.
3. Stell in den Optionen von Adanos den **Anzeigemodus** auf **Rahmenloses Fenster**. Das Rad wird über das Spiel
   gezeichnet, und im **Exklusiven Vollbildmodus** geht das nicht. Alles andere funktioniert auch dort.
4. Starte **G3PadAdanos.exe** in diesem Ordner. Das Programm findet Adanos von selbst. Liegt Adanos woanders, fragt es
   einmal, wo `adanos.exe` liegt, und merkt sich die Antwort.

Beim ersten Start meldet Windows vielleicht „Der Computer wurde durch Windows geschützt“, weil dieses Tool neu und
nicht signiert ist. Klick auf **Weitere Informationen** und dann auf **Trotzdem ausführen**. Windows fragt nur einmal.

Für ein Desktop-Symbol klickst du mit der rechten Maustaste auf `G3PadAdanos.exe` und wählst
**Senden an → Desktop (Verknüpfung erstellen)** (unter Windows 11 zuerst **Weitere Optionen anzeigen**). Um das Tool
über Steam zu starten, füge `G3PadAdanos.exe` als Nicht-Steam-Spiel hinzu.

**Aktualisieren:** Entpacke die neue Version über die alte. Deine Einstellungen bleiben erhalten: `G3PadAdanos.ini`
ist nicht in der ZIP-Datei, sie wird beim ersten Start angelegt. Bekommt Adanos selbst ein Update, musst du hier
nichts ändern, es sei denn, der Launcher meldet, dass auch dieses Tool ein Update braucht.

**Deinstallieren:** Lösche den Ordner `G3PadAdanos`. Sonst wurde nichts verändert.

## Spielen

Starte **G3PadAdanos.exe** statt adanos.exe. Es startet Adanos mit dem Rad; alles andere ist Adanos, wie du es kennst.
Willst du ohne Rad spielen, starte adanos.exe wie gewohnt.

## Einstellungen

Alle Einstellungen stehen in `G3PadAdanos.ini` neben `G3PadAdanos.exe`. Der erste Start legt die Datei an, mit jeder
Einstellung auf ihrem Standardwert und einer kurzen Erklärung. Öffne sie in einem beliebigen Texteditor (der
Windows-Editor reicht), ändere eine Zeile, speichere und starte G3PadAdanos.exe neu. Änderungen gelten ab dem nächsten
Start. Um zu den Standardwerten zurückzukehren, lösche die Datei.

So ist die Datei aufgebaut:

* Ein Name in eckigen Klammern, etwa `[Wheel]`, beginnt einen Abschnitt. Die Zeilen `Name = value` darunter gehören
  dazu.
* Eine Zeile, die mit `;` beginnt, ist ein Kommentar und wird ignoriert. Schreib Kommentare in eine eigene Zeile.
* Groß- und Kleinschreibung spielt keine Rolle: `dpadup = slot3` funktioniert genauso wie `DpadUp = Slot3`.
* Zahlen schreibst du mit Punkt, nicht mit Komma: `0.25`.
* Eine Zeile, die das Tool nicht versteht, wird übersprungen; alles andere gilt trotzdem. `G3PadAdanos.log` nennt die
  Zeile, zum Beispiel `Config: unknown action 'Drink' for North`. Das Log zeigt außerdem, welche Schnelltasten und
  welche Leiste das Tool tatsächlich verwendet.
* Fehlt eine Einstellung oder die ganze Datei, gilt der Standardwert.

### `[Launcher]`

| Einstellung | Standard | Was sie bewirkt |
|---|---|---|
| `AdanosExe` | leer | Vollständiger Pfad zu adanos.exe, zum Beispiel `C:\Games\Adanos\adanos.exe`. Ist der Wert leer, sucht das Tool neben sich selbst und in `..\Adanos`. Liegt Adanos an keinem der beiden Orte, fragt es einmal nach und schreibt die Antwort hier hinein. |

### `[Wheel]`

| Einstellung | Standard | Was sie bewirkt |
|---|---|---|
| `Button` | `LeftShoulder` | Die Taste, die du hältst, um das Rad zu öffnen. Jeder Name aus den [Tastennamen](#tastennamen). Ein kurzes Antippen kommt weiterhin bei Adanos an. |
| `HoldTime` | `0.2` | Sekunden, die die Taste gehalten werden muss, bevor sich das Rad öffnet, von `0.1` bis `1.0`. Ein kleinerer Wert öffnet das Rad früher. Ein größerer lässt mehr Zeit für ein Antippen, das für Adanos gedacht ist. |
| `Haptics` | `on` | Eine leichte Vibration, wenn sich das Rad öffnet, wenn die Auswahl wechselt und wenn etwas benutzt wird. `off` schaltet sie ab. Solange Adanos selbst vibrieren lässt, bleibt diese Vibration aus. |
| `Sounds` | `on` | Die Menüklänge von Gothic 3 am Rad, in der Effektlautstärke von Adanos. `off` schaltet sie ab. |

### `[Shortcuts]`

Was eine Taste tut, während du die Rad-Taste hältst, eine Zeile pro Taste: `Button = Action`. Der Standard ist:

```ini
[Shortcuts]
West = HealthPotion
North = ManaPotion
South = StaminaPotion
East = Close
```

Hältst du LB, trinkst du mit X einen Heiltrank, mit Y einen Manatrank und mit A einen Ausdauertrank, und B schließt
das offene Rad.

| Aktion | Andere Schreibweise | Was sie bewirkt |
|---|---|---|
| `HealthPotion` | `Health` | Drückt die Taste, die in Adanos für den Heiltrank belegt ist. |
| `ManaPotion` | `Mana` | Drückt die Taste, die in Adanos für den Manatrank belegt ist. |
| `StaminaPotion` | `Stamina` | Drückt die Taste, die in Adanos für den Ausdauertrank belegt ist. |
| `Slot1` … `Slot10` | `QuickSlot1` … `QuickSlot10` | Benutzt diesen Schnellplatz sofort, ohne ihn am Rad auszuwählen. |
| `Close` | | Schließt das offene Rad, ohne etwas zu benutzen. |
| `None` | (leer) | Keine Schnelltaste. |

* Eine Schnelltaste wirkt, sobald du die Rad-Taste hältst: bevor das Rad erscheint und solange es offen ist. Dann
  kommen weder die Schnelltaste noch die Rad-Taste bei Adanos an. `Close` wirkt nur, solange das Rad offen ist.
* Nur die aufgeführten Tasten sind Schnelltasten. Löschst du eine Zeile oder schreibst `None`, ist diese Taste keine
  Schnelltaste mehr. Hat der Abschnitt gar keine Zeilen, gilt der Standard von oben.
* Die Rad-Taste selbst kann keine Schnelltaste sein. Mehrere Tasten dürfen dieselbe Aktion haben.
* Eine Richtung des Steuerkreuzes, die eine Schnelltaste ist, schaltet nicht mehr durch das Rad; die anderen
  Richtungen schon. Mit den Sticks wählst du immer aus.
* Bevor das Rad erscheint, kommen Tasten, die keine Schnelltasten sind, wie gewohnt bei Adanos an. Solange das Rad
  offen ist, sieht Adanos überhaupt keine Tasten.
* Hat keine Taste die Aktion `Close`, wird beim Loslassen der Rad-Taste immer der leuchtende Platz benutzt.
* Die Tastaturtasten stammen aus der Tastenbelegung von Adanos (`Documents\Adanos\Settings.ini`). Belegst du in
  Adanos einen Schnellplatz oder Trank neu, zieht das Rad mit. Ein Platz oder Trank, der in Adanos keine
  Tastaturtaste hat, wird abgedunkelt angezeigt und tut nichts.

### `[Bar]`

| Einstellung | Standard | Was sie bewirkt |
|---|---|---|
| `Order` | alle Schnelltasten | Die Leiste mit den Schnelltasten unter dem Rad, von links nach rechts: Aktionen aus `[Shortcuts]`, durch Kommas getrennt. |

* Jeder Eintrag zeigt die Taste, die diese Aktion hat. Haben mehrere Tasten diese Aktion, zeigt die Leiste eine davon.
* Eine Aktion, die du weglässt, wird nicht angezeigt, ihre Schnelltaste funktioniert aber trotzdem.
* `Order =` ohne etwas dahinter blendet die Leiste aus.
* Ohne die Zeile `Order` zeigt die Leiste alle Schnelltasten: erst Tränke, dann Schnellplätze, dann Close.
* Eine Aktion, die in `[Shortcuts]` keine Taste hat, wird nicht angezeigt, und das Log vermerkt das.

### `[Overlay]`

| Einstellung | Standard | Was sie bewirkt |
|---|---|---|
| `Language` | `auto` | Sprache des Rads. `auto` folgt der Textsprache von Adanos; sonst eine Sprache aus Gothic 3, etwa `English`, `German`, `Polish` oder `French`. Die Gegenstandsnamen kommen in dieser Sprache aus Gothic 3. Die eigenen Wörter des Rads, etwa „Platz wählen“ und „Schließen“, gibt es auf Deutsch, Englisch und Polnisch, für alle anderen Sprachen auf Englisch. |
| `Size` | `1.0` | Größe des Rads, von `0.6` bis `1.3`. |
| `Blur` | `on` | Zeichnet das Spiel hinter dem Rad unscharf. `off` dunkelt es nur ab. |

### `[Debug]`

| Einstellung | Standard | Was sie bewirkt |
|---|---|---|
| `DryRun` | `0` | `1` schreibt die Tasten, die das Rad drücken würde, ins Log, statt sie zu drücken. |

### Tastennamen

Die Namen geben an, wo die Taste auf dem Controller sitzt: `South` ist also auf jedem Controller die untere
Aktionstaste. Die Kurznamen A, B, X und Y sind die der Xbox.

| Name | Andere Schreibweise | Xbox | PlayStation | Nintendo |
|---|---|---|---|---|
| `South` | `A`, `Cross` | A | ✕ | B |
| `East` | `B`, `Circle` | B | ○ | A |
| `West` | `X`, `Square` | X | □ | Y |
| `North` | `Y`, `Triangle` | Y | △ | X |
| `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight` | `Up`, `Down`, `Left`, `Right` | Steuerkreuz | Steuerkreuz | Steuerkreuz |
| `LeftShoulder` | `LB`, `L1`, `L` | LB | L1 | L |
| `RightShoulder` | `RB`, `R1`, `R` | RB | R1 | R |
| `LeftStick` | `L3` | linker Stick gedrückt | L3 | linker Stick gedrückt |
| `RightStick` | `R3` | rechter Stick gedrückt | R3 | rechter Stick gedrückt |
| `Back` | `View`, `Select`, `Share` | View | Create / Share | − |
| `Start` | `Menu`, `Options` | Menu | Options | + |
| `Guide` | | Xbox-Taste | PS-Taste | Home |
| `RightPaddle1`, `RightPaddle2`, `LeftPaddle1`, `LeftPaddle2` | `P1`, `P2`, `P3`, `P4` (oder `Paddle1` … `Paddle4`) | Elite-Paddles P1–P4 | Rücktasten (Edge) | |
| `Touchpad` | | | Touchpad gedrückt | |
| `Misc1` … `Misc6` | `M1` … `M6` | Teilen-Taste (`Misc1`) | Mikrofontaste (`Misc1`) | Screenshot-Taste (`Misc1`) |

Die Trigger (LT/RT, L2/R2) sind keine Tasten und lassen sich hier nicht verwenden. Windows oder Steam beanspruchen
die Guide-Taste oft für sich. Welche Zusatztasten (Paddles, `Misc`) ein Controller meldet, hängt vom Controller ab.

### Beispiele

Manatrank auf X und Heiltrank auf Y:

```ini
[Shortcuts]
West = ManaPotion
North = HealthPotion
South = StaminaPotion
East = Close
```

Schnellplatz 3 (etwa eine Fackel) auf LB + oben, in der Leiste nach den Tränken angezeigt:

```ini
[Shortcuts]
West = HealthPotion
North = ManaPotion
South = StaminaPotion
East = Close
DpadUp = Slot3

[Bar]
Order = HealthPotion, ManaPotion, StaminaPotion, Slot3, Close
```

Das Rad mit RB statt mit B schließen (B ist dann keine Schnelltaste): Ersetze `East = Close` durch
`RightShoulder = Close`.

Nur Heil- und Manatrank in der Leiste: `Order = HealthPotion, ManaPotion`. Gar keine Leiste: `Order =`.

Das Rad auf RB statt auf LB: `Button = RightShoulder` unter `[Wheel]`.

## Wenn etwas nicht funktioniert

Sieh in `G3PadAdanos.log` in diesem Ordner nach. Dort steht:

* ob die Zwischenschicht gestartet ist (`Layer active`);
* welchen Controller sie gefunden hat;
* welche Tasten sie aus Adanos gelesen hat;
* welche Schnelltasten und welche Leiste sie verwendet und jede INI-Zeile, die sie nicht verstanden hat (`Config: …`);
* ob sie deine Schnellplätze aus dem laufenden Spiel liest (`Live inventory: the hero's … stacks found`);
* was bei jeder Benutzung des Rads gesendet wurde.

* **Kein Rad, Adanos läuft normal:** Im Log fehlt die Zeile `Layer active`. Prüfe, ob `G3PadLayer.dll` und
  `SDL3.dll` neben `G3PadAdanos.exe` liegen.
* **Meldung zu einer neueren SDL-Version:** Ein Adanos-Update hat die SDL-Version geändert, also braucht auch dieses
  Tool ein Update. Adanos startet trotzdem, dann nur mit seiner eigenen Controller-Unterstützung.
* **Das Rad funktioniert, aber nichts wird benutzt:** Der Platz ist leer, oder Adanos hat keine Taste dafür. Das Log
  nennt die Taste, die gesendet wurde.
* **Das Rad zeigt lange nach dem Laden noch „Stand: Spielstand“:** Im Log steht `Live inventory: … not found`.
  Vielleicht hat ein Adanos-Update geändert, wie Adanos das Inventar verwaltet. Das Rad zeigt dann die Plätze aus
  deinem letzten Spielstand und braucht ein Update, um sie wieder live zu zeigen.
* **Platz oder Trank ist gewählt, aber im Spiel passiert nichts:** Seit Adanos 1.1.0 lassen sich Schnellplätze und
  Tränke beim Schleichen oder Blocken nicht benutzen – wie im Originalspiel.
* **Meldung, dass der Ordnerpfad nicht an SDL übergeben werden kann:** Der Pfad des Ordners enthält Buchstaben, die
  Windows nicht an SDL weiterreichen kann. Verschiebe den Ordner `G3PadAdanos` an einen einfachen Pfad wie
  `C:\Games\G3PadAdanos`.
* **Windows oder ein Antivirenprogramm blockiert G3PadAdanos.exe:** Das Tool startet Adanos mit einer eigenen DLL und
  liest den Speicher von Adanos, was manche Antivirenprogramme verdächtig finden. Es schreibt nie in Adanos und sendet
  nichts übers Netzwerk. Der Quellcode liegt in diesem Repository.

## So funktioniert es

Adanos enthält die Bibliothek SDL 3, und SDL bietet einen offiziellen Schalter, die Umgebungsvariable
`SDL3_DYNAMIC_API`. Mit ihr lässt sich das SDL eines Programms gegen einen anderen Build derselben Bibliothek
tauschen. Der Launcher setzt diese Variable nur für Adanos und startet es.

Das SDL von Adanos läuft dann über `G3PadLayer.dll`, die fast jeden Aufruf an eine unveränderte `SDL3.dll`
weiterreicht. Die einzige Ausnahme sind Controller. Adanos bekommt einen Ersatz-Controller, der deinen nachbildet,
nur ohne die Rad-Taste, solange das Rad offen ist. Wählst du einen Platz, bekommt Adanos die Taste, die es für diesen
Platz ohnehin schon belegt hat.

Um deine Schnellplätze so zu zeigen, wie sie sind, liest die Zwischenschicht das Inventar des Helden im Speicher von
Adanos. Sie liest nur und schreibt nie. Nach jedem Laden sucht sie das Inventar einmal im Hintergrund, was ein paar
Sekunden dauert. Danach liest sie das Inventar viermal pro Sekunde und zusätzlich in dem Moment, in dem du die
Rad-Taste drückst.

Keine Adanos-Datei wird angefasst oder gepatcht, und Deinstallieren heißt: diesen Ordner löschen.

## Kompilieren

Du brauchst Visual Studio 2022 (oder dessen Build Tools) mit C++ und CMake. Der Code liegt im Ordner `adanos`:

```
cd adanos
cmake --preset vs2022
cmake --build --preset release
build\bin\Release\g3pad_tests.exe build
build\bin\Release\g3pad_smoke.exe
cmake --build --preset release --target zip
```

Die meisten Tests lesen das echte Spiel. Setze `G3PAD_GAME_DIR` auf deinen Gothic-3-Ordner, wenn er nicht in Steams
Standardbibliothek liegt; ohne Gothic 3 werden diese Tests übersprungen.

Der fertige Ordner ist `adanos\build\dist\G3PadAdanos`, die Release-ZIP-Datei ist `adanos\build\G3PadAdanos-<version>.zip`.

Die SDL-Version in `CMakeLists.txt` muss zum SDL in adanos.exe passen (3.4.20 bei Adanos 1.0.7 und 1.1.0) oder
innerhalb von SDL 3 neuer sein.

## Lizenz

Gothic 3 Gamepad for Adanos ist freie Software unter der [MIT-Lizenz](LICENSE).

Es enthält SDL 3 (zlib-Lizenz), miniz (MIT), JSON for Modern C++ (MIT) und stb_vorbis (gemeinfrei); siehe
`THIRD_PARTY_NOTICES.txt`. Gothic 3 und die Adanos Engine gehören ihren Eigentümern. Dieses Tool liefert keine ihrer
Dateien mit.
