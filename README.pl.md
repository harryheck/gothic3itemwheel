# Gothic 3 Gamepad for Adanos

[English](README.md) · [Deutsch](README.de.md) · **Polski**

Koło slotów szybkiego dostępu i skróty do mikstur do gry w Gothic 3 z [Adanos Engine](https://github.com/RealBercik/Adanos-Engine-for-Gothic-3)
na padzie. Działa razem z wbudowaną obsługą kontrolera w Adanosie i nie zmienia żadnego pliku Adanosa.

![Gothic 3 z Adanos Engine: przytrzymaj LB, koło się otwiera, wskaż slot i puść](docs/screenshots/wheel.webp)

**[Pobierz najnowszą wersję](https://github.com/harryheck/gothic3gamepad/releases/latest)** (`G3PadAdanos-1.0.0.zip`),
a potem przejdź do sekcji [Instalacja](#instalacja).

## Co dostajesz

| Co robisz | Co się dzieje |
|---|---|
| Krótko naciśnij **LB / L1** | Przycisk trafia do Adanosa jak zwykle. |
| Przytrzymaj **LB / L1** | Otwiera się koło szybkich slotów. Bohater i kamera stoją w miejscu. |
| Wskaż slot jedną z gałek albo przechodź między slotami krzyżakiem | Slot się podświetla. |
| Puść **LB / L1** | Podświetlony slot zostaje użyty, na przykład mikstura ze slotu 5. |
| **B / Kółko** przy otwartym kole | Koło się zamyka, nic nie zostaje użyte. |
| Przytrzymaj **LB / L1** i naciśnij **X / Kwadrat** | Mikstura lecznicza |
| Przytrzymaj **LB / L1** i naciśnij **Y / Trójkąt** | Mikstura many |
| Przytrzymaj **LB / L1** i naciśnij **A / Krzyżyk** | Mikstura wytrzymałości |

Każdy przycisk z tej tabeli da się zmienić, a skróty możesz też przypisać innym przyciskom, na przykład szybki slot
na krzyżaku. Zobacz [Ustawienia](#ustawienia).

Koło pokazuje każdy z dziesięciu szybkich slotów tak, jak wygląda w tej chwili w grze: z ikoną przedmiotu, nazwą
w języku twojej gry i liczbą sztuk, które masz przy sobie. Jeśli w ekwipunku przypiszesz do slotu coś innego, koło
pokaże to przy następnym otwarciu. Skróty do mikstur pokazują, ile mikstur masz; mikstura, która ci się skończyła,
jest przyciemniona. Symbole przycisków (Xbox, PlayStation albo Nintendo) dopasowują się do twojego kontrolera.

![Koło ze wszystkimi dziesięcioma szybkimi slotami, pod nim skróty do mikstur](docs/screenshots/wheel.png)

Zaraz po wczytaniu gry koło potrzebuje kilku sekund, żeby znaleźć twój ekwipunek. Do tego czasu pokazuje sloty
z ostatniego zapisu, a w linijce nad kołem widać napis „Stan z zapisu”.

Koło wygląda jak kompas z HUD-a Gothic 3. Jego dziesięć slotów to tafle ciemnego szkła w kolorze morskim, osadzone
w delikatnej ramie z metalu kompasu (obręcz, szprychy i wewnętrzny pierścień, w kolorach wziętych prosto z grafiki
kompasu). Światło pada na nie z lewej góry, tak jak w całym HUD-zie. Wskaźnikiem jest lilijka z igły kompasu.
Tak jak na pasku szybkich slotów w HUD-zie, numery slotów są beżowe, liczby sztuk żółte, a to, co masz na sobie
albo trzymasz w ręku, ma niebieskie tło. Skróty do mikstur mają ramkę wziętą prosto z paska szybkich slotów.
Wszystko korzysta z czcionki interfejsu Adanosa i ikon przedmiotów z gry. Układ i animacje wzorują się na
współczesnych menu kołowych:

* gra za kołem jest na bieżąco rozmyta i przyciemniona, więc koło się wyróżnia, a świat gry nadal widać;
* koło otwiera się w ciągu jednej piątej sekundy od przytrzymania przycisku, sloty pojawiają się jeden po drugim,
  wybrana tafla rozświetla się od środka, a wskaźnik podąża za gałką;
* gałka zatrzymana na granicy dwóch slotów zostaje przy dotychczasowym slocie, więc wybór nie migocze;
* przy otwieraniu koła, zmianie wyboru i użyciu slotu słychać oryginalne dźwięki interfejsu Gothic 3, z głośnością
  efektów ustawioną w Adanosie;
* przy zmianie wyboru kontroler lekko drga.

Grafiki i dźwięki są za każdym razem wczytywane z twojej instalacji Gothic 3; nic z gry nie jest kopiowane do tego
folderu. Koło rysuje karta graficzna, z częstotliwością odświeżania twojego ekranu, i tylko wtedy, gdy jest otwarte.

## Instalacja

Potrzebujesz:

* gry Gothic 3 z Adanos Engine (przetestowano z Adanosem 1.0.7 i 1.1.0);
* 64-bitowego systemu Windows 10 lub 11;
* kontrolera: Xbox, PlayStation, Nintendo Switch Pro albo dowolnego innego, który obsługuje Adanos.

Nic więcej nie musisz instalować. Następnie:

1. Pobierz `G3PadAdanos-1.0.0.zip` ze [strony wydań](https://github.com/harryheck/gothic3gamepad/releases/latest).
2. Rozpakuj go **do folderu Adanosa** albo **obok niego**. W obu przypadkach dostaniesz folder `G3PadAdanos`, na
   przykład `C:\Games\Adanos\G3PadAdanos` albo `C:\Games\G3PadAdanos`. Nie rozdzielaj plików z tego folderu.
3. W opcjach Adanosa ustaw **Tryb wyświetlania** na **Okno bez ramek**. Koło jest rysowane nad obrazem gry i nie
   da się go narysować w trybie **Pełny ekran (wyłączny)**. Cała reszta działa też w tym trybie.
4. Uruchom **G3PadAdanos.exe** z tego folderu. Program sam znajdzie Adanosa. Jeśli Adanos jest gdzie indziej,
   program raz zapyta, gdzie jest `adanos.exe`, i zapamięta odpowiedź.

Przy pierwszym uruchomieniu Windows może pokazać komunikat „System Windows ochronił ten komputer”, bo to narzędzie
jest nowe i niepodpisane. Kliknij **Więcej informacji**, a potem **Uruchom mimo to**. Windows pyta o to tylko raz.

Jeśli chcesz mieć ikonę na pulpicie, kliknij prawym przyciskiem myszy `G3PadAdanos.exe` i wybierz
**Wyślij do → Pulpit (utwórz skrót)** (w Windows 11 ta opcja jest pod **Pokaż więcej opcji**). Żeby uruchamiać
narzędzie przez Steam, dodaj `G3PadAdanos.exe` jako grę spoza Steam.

**Aktualizacja:** rozpakuj nową wersję w to samo miejsce, nadpisując starą. Twoje ustawienia zostają: pliku
`G3PadAdanos.ini` nie ma w ZIP-ie, powstaje on przy pierwszym uruchomieniu. Gdy aktualizację dostaje sam Adanos,
tutaj nic nie trzeba zmieniać, chyba że launcher napisze, że to narzędzie też wymaga aktualizacji.

**Odinstalowanie:** usuń folder `G3PadAdanos`. Nic poza nim nie zostało zmienione.

## Granie

Uruchamiaj **G3PadAdanos.exe** zamiast adanos.exe. Program uruchamia Adanosa z kołem; cała reszta to Adanos,
jakiego znasz. Żeby grać bez koła, uruchom adanos.exe jak zwykle.

## Ustawienia

Wszystkie ustawienia są w pliku `G3PadAdanos.ini`, obok `G3PadAdanos.exe`. Tworzy go pierwsze uruchomienie: każde
ustawienie ma w nim wartość domyślną i krótkie objaśnienie. Otwórz go w dowolnym edytorze tekstu (wystarczy
Notatnik), zmień linijkę, zapisz i uruchom G3PadAdanos.exe jeszcze raz. Zmiany działają od następnego uruchomienia.
Żeby wrócić do ustawień domyślnych, usuń ten plik.

Jak wygląda zapis w pliku:

* Nazwa w nawiasach kwadratowych, np. `[Wheel]`, zaczyna sekcję. Linijki `Name = value` pod nią należą do niej.
* Linijka zaczynająca się od `;` to komentarz i jest pomijana. Komentarze pisz w osobnych linijkach.
* Wielkość liter nie ma znaczenia: `dpadup = slot3` działa tak samo jak `DpadUp = Slot3`.
* Liczby zapisuj z kropką, nie z przecinkiem: `0.25`.
* Linijka, której narzędzie nie rozumie, jest pomijana, a cała reszta i tak obowiązuje. `G3PadAdanos.log` wskazuje
  tę linijkę, na przykład `Config: unknown action 'Drink' for North`. W logu są też skróty i rząd skrótów, których
  narzędzie faktycznie używa.
* Brak ustawienia albo brak pliku oznacza wartość domyślną.

### `[Launcher]`

| Ustawienie | Domyślnie | Co robi |
|---|---|---|
| `AdanosExe` | puste | Pełna ścieżka do adanos.exe, na przykład `C:\Games\Adanos\adanos.exe`. Gdy jest puste, narzędzie szuka obok siebie i w `..\Adanos`. Jeśli Adanosa nie ma w żadnym z tych miejsc, narzędzie raz zapyta i wpisze tu odpowiedź. |

### `[Wheel]`

| Ustawienie | Domyślnie | Co robi |
|---|---|---|
| `Button` | `LeftShoulder` | Przycisk, który przytrzymujesz, żeby otworzyć koło. Dowolna nazwa z sekcji [Nazwy przycisków](#nazwy-przycisków). Krótkie naciśnięcie nadal trafia do Adanosa. |
| `HoldTime` | `0.2` | Ile sekund trzeba trzymać przycisk, zanim otworzy się koło: od `0.1` do `1.0`. Niższa wartość szybciej otwiera koło. Wyższa daje więcej czasu na krótkie naciśnięcie przeznaczone dla Adanosa. |
| `Haptics` | `on` | Lekka wibracja, gdy koło się otwiera, gdy zmienia się wybór i gdy coś zostaje użyte. `off` ją wyłącza. Koło nigdy nie wibruje, kiedy wibruje Adanos. |
| `Sounds` | `on` | Dźwięki interfejsu Gothic 3 przy kole, z głośnością efektów z Adanosa. `off` je wyłącza. |

### `[Shortcuts]`

Co robi przycisk, gdy trzymasz przycisk koła – po jednej linijce na przycisk: `Button = Action`. Domyślnie jest tak:

```ini
[Shortcuts]
West = HealthPotion
North = ManaPotion
South = StaminaPotion
East = Close
```

Gdy trzymasz LB, X wypija miksturę leczniczą, Y – miksturę many, A – miksturę wytrzymałości, a B zamyka otwarte koło.

| Akcja | Inny zapis | Co robi |
|---|---|---|
| `HealthPotion` | `Health` | Naciska klawisz, który Adanos ma przypisany do mikstury leczniczej. |
| `ManaPotion` | `Mana` | Naciska klawisz, który Adanos ma przypisany do mikstury many. |
| `StaminaPotion` | `Stamina` | Naciska klawisz, który Adanos ma przypisany do mikstury wytrzymałości. |
| `Slot1` … `Slot10` | `QuickSlot1` … `QuickSlot10` | Od razu używa danego szybkiego slotu, bez wybierania go na kole. |
| `Close` | | Zamyka otwarte koło, niczego nie używając. |
| `None` | (puste) | Brak skrótu. |

* Skrót działa od chwili, gdy przytrzymasz przycisk koła: zanim koło się pojawi i kiedy jest otwarte. Ani przycisk
  skrótu, ani przycisk koła nie trafia wtedy do Adanosa. `Close` działa tylko przy otwartym kole.
* Skróty mają tylko wymienione przyciski. Usuń linijkę albo wpisz `None`, a ten przycisk nie będzie miał skrótu.
  Jeśli sekcja nie ma żadnych linijek, obowiązuje ustawienie domyślne podane wyżej.
* Sam przycisk koła nie może mieć skrótu. Kilka przycisków może mieć tę samą akcję.
* Kierunek krzyżaka, który ma skrót, nie przełącza już slotów na kole; pozostałe kierunki nadal to robią. Gałkami
  wybierasz zawsze.
* Zanim koło się pojawi, przyciski bez skrótu trafiają do Adanosa jak zwykle. Gdy koło jest otwarte, Adanos nie
  widzi żadnych przycisków.
* Jeśli żaden przycisk nie ma akcji `Close`, puszczenie przycisku koła zawsze używa podświetlonego slotu.
* Klawisze pochodzą z przypisań klawiszy w samym Adanosie (`Documents\Adanos\Settings.ini`). Jeśli w Adanosie
  przypiszesz szybki slot albo miksturę do innego klawisza, koło się do tego dostosuje. Slot albo mikstura, które nie
  mają w Adanosie klawisza na klawiaturze, są przyciemnione i nic nie robią.

### `[Bar]`

| Ustawienie | Domyślnie | Co robi |
|---|---|---|
| `Order` | wszystkie skróty | Rząd skrótów pod kołem, od lewej do prawej: akcje z `[Shortcuts]` rozdzielone przecinkami. |

* Każda pozycja pokazuje przycisk, który ma daną akcję. Jeśli ma ją kilka przycisków, rząd pokazuje jeden z nich.
* Akcja, którą pominiesz, nie jest wyświetlana, ale jej skrót nadal działa.
* `Order =` bez niczego po znaku równości ukrywa rząd.
* Bez linijki `Order` rząd pokazuje wszystkie skróty: najpierw mikstury, potem szybkie sloty, na końcu Close.
* Akcja, której w `[Shortcuts]` nie ma żaden przycisk, nie jest wyświetlana, a log o tym informuje.

### `[Overlay]`

| Ustawienie | Domyślnie | Co robi |
|---|---|---|
| `Language` | `auto` | Język koła. `auto` oznacza język tekstów ustawiony w Adanosie; inna wartość to język z Gothic 3, np. `English`, `German`, `Polish` albo `French`. Nazwy przedmiotów pochodzą z Gothic 3 w tym języku. Własne napisy koła, takie jak „Wybierz slot” i „Zamknij”, są po polsku, angielsku albo niemiecku, a dla każdego innego języka po angielsku. |
| `Size` | `1.0` | Rozmiar koła, od `0.6` do `1.3`. |
| `Blur` | `on` | Rozmywa grę za kołem. `off` tylko ją przyciemnia. |

### `[Debug]`

| Ustawienie | Domyślnie | Co robi |
|---|---|---|
| `DryRun` | `0` | `1` zapisuje w logu klawisze, które koło by nacisnęło, zamiast je naciskać. |

### Nazwy przycisków

Nazwy opisują położenie przycisku na padzie, więc `South` to dolny przycisk akcji na każdym kontrolerze. Krótkie
nazwy A, B, X i Y pochodzą z Xboxa.

| Nazwa | Inny zapis | Xbox | PlayStation | Nintendo |
|---|---|---|---|---|
| `South` | `A`, `Cross` | A | ✕ | B |
| `East` | `B`, `Circle` | B | ○ | A |
| `West` | `X`, `Square` | X | □ | Y |
| `North` | `Y`, `Triangle` | Y | △ | X |
| `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight` | `Up`, `Down`, `Left`, `Right` | krzyżak | krzyżak | krzyżak |
| `LeftShoulder` | `LB`, `L1`, `L` | LB | L1 | L |
| `RightShoulder` | `RB`, `R1`, `R` | RB | R1 | R |
| `LeftStick` | `L3` | wciśnięta lewa gałka | L3 | wciśnięta lewa gałka |
| `RightStick` | `R3` | wciśnięta prawa gałka | R3 | wciśnięta prawa gałka |
| `Back` | `View`, `Select`, `Share` | View | Create / Share | − |
| `Start` | `Menu`, `Options` | Menu | Options | + |
| `Guide` | | przycisk Xbox | przycisk PS | Home |
| `RightPaddle1`, `RightPaddle2`, `LeftPaddle1`, `LeftPaddle2` | `P1`, `P2`, `P3`, `P4` (lub `Paddle1` … `Paddle4`) | łopatki Elite P1–P4 | tylne przyciski (Edge) | |
| `Touchpad` | | | wciśnięty panel dotykowy | |
| `Misc1` … `Misc6` | `M1` … `M6` | przycisk Udostępnij (`Misc1`) | przycisk mikrofonu (`Misc1`) | Capture (`Misc1`) |

Spusty (LT/RT, L2/R2) nie są przyciskami i nie da się ich tu użyć. Windows albo Steam często zajmują przycisk Guide
na własne potrzeby. To, jakie dodatkowe przyciski (łopatki, `Misc`) zgłasza kontroler, zależy od samego kontrolera.

### Przykłady

Mikstura many pod X, a mikstura lecznicza pod Y:

```ini
[Shortcuts]
West = ManaPotion
North = HealthPotion
South = StaminaPotion
East = Close
```

Szybki slot 3 (powiedzmy z pochodnią) pod LB + krzyżak w górę, wyświetlany w rzędzie za miksturami:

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

RB zamyka koło zamiast B (B nie ma wtedy skrótu): zamień `East = Close` na
`RightShoulder = Close`.

W rzędzie tylko mikstura lecznicza i mikstura many: `Order = HealthPotion, ManaPotion`. Całkiem bez rzędu: `Order =`.

Koło pod RB zamiast LB: `Button = RightShoulder` w sekcji `[Wheel]`.

## Jeśli coś nie działa

Zajrzyj do pliku `G3PadAdanos.log` w tym folderze. Z logu dowiesz się:

* czy warstwa się uruchomiła (`Layer active`);
* jaki kontroler znalazła;
* jakie klawisze odczytała z Adanosa;
* jakich skrótów i jakiego rzędu używa oraz których linijek INI nie zrozumiała (`Config: …`);
* czy odczytuje twoje szybkie sloty z działającej gry (`Live inventory: the hero's … stacks found`);
* co zostało wysłane przy każdym użyciu koła.

* **Koła nie ma, Adanos działa normalnie:** w logu nie ma linijki `Layer active`. Sprawdź, czy `G3PadLayer.dll`
  i `SDL3.dll` leżą obok `G3PadAdanos.exe`.
* **Komunikat o nowszym SDL:** aktualizacja Adanosa zmieniła jego wersję SDL, więc to narzędzie też wymaga
  aktualizacji. Adanos nadal się uruchomi, ale tylko z własną obsługą kontrolera.
* **Koło działa, ale nic nie zostaje użyte:** slot jest pusty albo Adanos nie ma do niego klawisza. Log podaje
  klawisz, który został wysłany.
* **Koło długo po wczytaniu wciąż pokazuje „Stan z zapisu”:** w logu jest `Live inventory: … not found`. Możliwe, że
  aktualizacja Adanosa zmieniła sposób, w jaki przechowuje on ekwipunek. Koło pokazuje wtedy sloty z ostatniego
  zapisu i potrzebuje aktualizacji, żeby znów pokazywać je na bieżąco.
* **Slot albo mikstura są wybrane, ale w grze nic się nie dzieje:** od Adanosa 1.1.0 szybkich slotów i mikstur nie
  da się używać podczas skradania się ani blokowania, tak jak w oryginalnej grze.
* **Komunikat, że ścieżki folderu nie da się przekazać do SDL:** ścieżka folderu zawiera litery, których Windows nie
  potrafi przekazać dalej do SDL. Przenieś folder `G3PadAdanos` do prostej ścieżki, takiej jak `C:\Games\G3PadAdanos`.
* **Windows albo program antywirusowy blokuje G3PadAdanos.exe:** narzędzie uruchamia Adanosa z własną biblioteką
  DLL i odczytuje pamięć Adanosa, co niektóre antywirusy uznają za podejrzane. Nigdy niczego nie zapisuje do
  Adanosa i niczego nie wysyła przez sieć. Kod źródłowy jest w tym repozytorium.

## Jak to działa

Adanos zawiera bibliotekę SDL 3, a SDL ma oficjalny przełącznik: zmienną środowiskową `SDL3_DYNAMIC_API`.
Pozwala ona podmienić SDL w programie na inną kompilację tej samej biblioteki. Launcher ustawia tę zmienną tylko
dla Adanosa i go uruchamia.

SDL Adanosa działa wtedy przez bibliotekę `G3PadLayer.dll`, która przekazuje prawie każde wywołanie do niezmienionej
biblioteki `SDL3.dll`. Jedynym wyjątkiem są kontrolery. Adanos dostaje zastępczy kontroler, który kopiuje twój, tylko
bez przycisku koła, gdy koło jest otwarte. Wybór slotu trafia do Adanosa jako klawisz, który Adanos ma już
przypisany do tego slotu.

Żeby pokazać twoje szybkie sloty w aktualnym stanie, warstwa odczytuje ekwipunek bohatera z pamięci Adanosa. Tylko
czyta i nigdy nic nie zapisuje. Po każdym wczytaniu gry raz szuka ekwipunku w tle, co trwa kilka sekund. Potem
odczytuje ekwipunek cztery razy na sekundę, a do tego od razu, gdy naciśniesz przycisk koła.

Żaden plik Adanosa nie jest ruszany ani łatany, a odinstalowanie oznacza usunięcie tego folderu.

## Kompilacja

Potrzebujesz Visual Studio 2022 (albo jego Build Tools) z C++ i CMake. Kod jest w folderze `adanos`:

```
cd adanos
cmake --preset vs2022
cmake --build --preset release
build\bin\Release\g3pad_tests.exe build
build\bin\Release\g3pad_smoke.exe
cmake --build --preset release --target zip
```

Większość testów czyta prawdziwą grę. Jeśli Gothic 3 nie leży w domyślnej bibliotece Steama, ustaw `G3PAD_GAME_DIR`
na folder gry; bez Gothic 3 te testy są pomijane.

Gotowy folder to `adanos\build\dist\G3PadAdanos`, a ZIP z wydaniem to `adanos\build\G3PadAdanos-<version>.zip`.

Wersja SDL w `CMakeLists.txt` musi być taka sama jak SDL w adanos.exe (3.4.20 w Adanosie 1.0.7 i 1.1.0) albo
nowsza, ale w obrębie SDL 3.

## Licencja

Gothic 3 Gamepad for Adanos to wolne oprogramowanie na [licencji MIT](LICENSE).

Zawiera SDL 3 (licencja zlib), miniz (MIT), JSON for Modern C++ (MIT) i stb_vorbis (domena publiczna); zobacz
`THIRD_PARTY_NOTICES.txt`. Gothic 3 i Adanos Engine należą do swoich właścicieli. To narzędzie nie zawiera żadnych
ich plików.
