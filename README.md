# Gothic 3 Gamepad for Adanos

**English** · [Deutsch](README.de.md) · [Polski](README.pl.md)

A quick-slot wheel and potion shortcuts for playing Gothic 3 on the [Adanos Engine](https://github.com/RealBercik/Adanos-Engine-for-Gothic-3)
with a controller. It works next to Adanos's own controller support and changes no Adanos file.

![Gothic 3 on the Adanos Engine: hold LB, the wheel opens, point at a slot and let go](docs/screenshots/wheel.webp)

**[Download the latest version](https://github.com/harryheck/gothic3itemwheel/releases/latest)** (`G3PadAdanos-1.0.0.zip`),
then see [Install](#install).

## What you get

| Do this | What happens |
|---|---|
| Tap **LB / L1** | Adanos gets the button as usual. |
| Hold **LB / L1** | The quick-slot wheel opens. The hero and the camera stand still. |
| Point either stick at a slot, or step with the D-pad | The slot lights up. |
| Let go of **LB / L1** | The lit slot is used, for example the potion on slot 5. |
| **B / Circle** while the wheel is open | The wheel closes, nothing is used. |
| Hold **LB / L1** and press **X / Square** | Health potion |
| Hold **LB / L1** and press **Y / Triangle** | Mana potion |
| Hold **LB / L1** and press **A / Cross** | Stamina potion |

Every button in this table can be changed, and other buttons can have shortcuts too, for example a quick slot
on the D-pad. See [Settings](#settings).

The wheel shows all ten quick slots as they are in the game right now, with the item icons, the names in your
game language and how many of each you carry. If you put something else on a slot in the inventory, the wheel
shows it the next time it opens. The potion shortcuts show how many potions you have; a potion you have run out
of is dimmed. It uses Xbox, PlayStation or Nintendo button symbols to match your controller.

![The wheel with all ten quick slots and the potion shortcuts below it](docs/screenshots/wheel.png)

Right after you load a game, the wheel needs a few seconds to find your inventory. Until then it shows the slots
from your last save, and the line above the wheel says "As of save".

The wheel looks like the compass on Gothic 3's HUD. Its ten slots are panes of dark teal glass in a fine frame of
the compass's own metal (rim, spokes and inner ring, coloured from the compass picture itself), lit from the
upper left like the rest of the HUD. The compass
needle's fleur-de-lis is the pointer. As in the HUD's quick-slot bar, the slot numbers are beige, stack counts
are yellow, and what you wear or hold sits on blue. The potion shortcuts sit in the quick-slot bar's own frame.
All of it uses Adanos's interface font and the game's item icons. The layout and motion follow current radial
menus:

* the game behind the wheel is blurred and darkened, live, so the wheel stands out while the world stays in view;
* the wheel opens within a fifth of a second of holding the button, the slots open one after another, the chosen
  pane lights up from inside, and the pointer follows the stick;
* a stick resting on the line between two slots keeps the slot it has, so the choice does not flicker;
* Gothic 3's own interface sounds play as the wheel opens, the choice moves and a slot is used, at the effects
  volume you set in Adanos;
* the controller gives a light tick as the choice moves.

Pictures and sounds are read from your Gothic 3 installation each time; nothing from the game is copied into this
folder. The wheel is drawn on the graphics card, at your screen's refresh rate, only while it is open.

## Install

You need:

* Gothic 3 with the Adanos Engine (tested with Adanos 1.0.7 and 1.1.0);
* Windows 10 or 11, 64-bit;
* a controller: Xbox, PlayStation, Nintendo Switch Pro or any other that Adanos supports.

Nothing else needs to be installed. Then:

1. Download `G3PadAdanos-1.0.0.zip` from the [releases page](https://github.com/harryheck/gothic3itemwheel/releases/latest).
2. Unpack it **into your Adanos folder** or **next to it**. Either way you get a `G3PadAdanos` folder, for
   example `C:\Games\Adanos\G3PadAdanos` or `C:\Games\G3PadAdanos`. Keep the files in it together.
3. In Adanos's options, set **Display Mode** to **Borderless Window**. The wheel is drawn over the game and
   cannot be drawn over **Exclusive Fullscreen**. Everything else works there too.
4. Start **G3PadAdanos.exe** in that folder. It finds Adanos by itself. If Adanos is somewhere else, it asks
   once where `adanos.exe` is and remembers the answer.

On the first start, Windows may say "Windows protected your PC", because this tool is new and not signed.
Click **More info**, then **Run anyway**. Windows asks only once.

For a desktop icon, right-click `G3PadAdanos.exe` and choose **Send to → Desktop (create shortcut)**. To start
it from Steam, add `G3PadAdanos.exe` as a non-Steam game.

**Updating:** unpack the new version over the old one. Your settings stay: `G3PadAdanos.ini` is not in the
ZIP, it is created on the first start. When Adanos itself gets an update, nothing needs to change here, unless
the launcher says the tool needs an update too.

**Uninstalling:** delete the `G3PadAdanos` folder. Nothing else was changed.

## Playing

Start **G3PadAdanos.exe** instead of adanos.exe. It starts Adanos with the wheel; everything else is Adanos as
you know it. To play without the wheel, start adanos.exe as usual.

## Settings

All settings are in `G3PadAdanos.ini`, beside `G3PadAdanos.exe`. The first start creates it, with every setting
at its default and a short explanation. Open it in any text editor (Notepad will do), change a line, save, and
start G3PadAdanos.exe again. Changes apply at the next start. To go back to the defaults, delete the file.

How the file is written:

* A name in brackets, such as `[Wheel]`, starts a section. The `Name = value` lines under it belong to it.
* A line that starts with `;` is a comment and is ignored. Put comments on a line of their own.
* Upper and lower case do not matter: `dpadup = slot3` works as well as `DpadUp = Slot3`.
* Numbers take a point, not a comma: `0.25`.
* A line the tool does not understand is skipped, and everything else still applies. `G3PadAdanos.log` names
  the line, for example `Config: unknown action 'Drink' for North`. The log also lists the shortcuts and the
  row the tool actually uses.
* A setting that is missing, or a missing file, means the default.

### `[Launcher]`

| Setting | Default | What it does |
|---|---|---|
| `AdanosExe` | empty | Full path of adanos.exe, for example `C:\Games\Adanos\adanos.exe`. When empty, the tool looks beside itself and in `..\Adanos`. If Adanos is in neither place, it asks once and writes the answer here. |

### `[Wheel]`

| Setting | Default | What it does |
|---|---|---|
| `Button` | `LeftShoulder` | The button you hold to open the wheel. Any name from [Button names](#button-names). A short tap still reaches Adanos. |
| `HoldTime` | `0.2` | Seconds the button must be held before the wheel opens, from `0.1` to `1.0`. Lower opens the wheel sooner. Higher leaves more time for a tap meant for Adanos. |
| `Haptics` | `on` | A light rumble when the wheel opens, when the choice moves and when something is used. `off` turns it off. It never rumbles while Adanos does. |
| `Sounds` | `on` | Gothic 3's interface sounds on the wheel, at Adanos's effects volume. `off` turns them off. |

### `[Shortcuts]`

What a button does while you hold the wheel button, one line per button: `Button = Action`. The default is:

```ini
[Shortcuts]
West = HealthPotion
North = ManaPotion
South = StaminaPotion
East = Close
```

With LB held, X drinks a health potion, Y a mana potion and A a stamina potion, and B closes the open wheel.

| Action | Also written | What it does |
|---|---|---|
| `HealthPotion` | `Health` | Presses Adanos's key for a health potion. |
| `ManaPotion` | `Mana` | Presses Adanos's key for a mana potion. |
| `StaminaPotion` | `Stamina` | Presses Adanos's key for a stamina potion. |
| `Slot1` … `Slot10` | `QuickSlot1` … `QuickSlot10` | Uses that quick slot straight away, without choosing it on the wheel. |
| `Close` | | Closes the open wheel without using anything. |
| `None` | (empty) | No shortcut. |

* A shortcut works as soon as you hold the wheel button, before the wheel appears and while it is open.
  Neither the shortcut button nor the wheel button reaches Adanos then. `Close` works only while the wheel is
  open.
* Only the buttons listed have a shortcut. Delete a line, or write `None`, and that button has none. If the
  section has no lines at all, the default above applies.
* The wheel button itself cannot have a shortcut. Several buttons may share an action.
* A D-pad direction with a shortcut no longer steps through the wheel; the other directions still do. The
  sticks always choose.
* Before the wheel appears, buttons without a shortcut reach Adanos as usual. While the wheel is open, Adanos
  sees no buttons at all.
* Without a `Close` button, letting go of the wheel button always uses the lit slot.
* The keys come from Adanos's own key bindings (`Documents\Adanos\Settings.ini`). If you rebind a quick slot
  or a potion in Adanos, the wheel follows. A slot or potion with no keyboard key in Adanos is shown dimmed
  and does nothing.

### `[Bar]`

| Setting | Default | What it does |
|---|---|---|
| `Order` | every shortcut | The row of shortcuts under the wheel, left to right: actions from `[Shortcuts]`, separated by commas. |

* Each entry shows the button that has that action. If several buttons have it, the row shows one of them.
* An action you leave out is not shown, but its shortcut still works.
* `Order =` with nothing after it hides the row.
* Without the `Order` line, the row shows every shortcut: potions, then quick slots, then Close.
* An action that no button has in `[Shortcuts]` is not shown, and the log says so.

### `[Overlay]`

| Setting | Default | What it does |
|---|---|---|
| `Language` | `auto` | Language of the wheel. `auto` follows Adanos's text language; otherwise a language from Gothic 3, such as `English`, `German`, `Polish` or `French`. The item names come from Gothic 3 in that language. The wheel's own words, such as "Choose a slot" and "Close", are in English, German or Polish, and in English for every other language. |
| `Size` | `1.0` | Size of the wheel, from `0.6` to `1.3`. |
| `Blur` | `on` | Blurs the game behind the wheel. `off` only darkens it. |

### `[Debug]`

| Setting | Default | What it does |
|---|---|---|
| `DryRun` | `0` | `1` writes the keys the wheel would press to the log instead of pressing them. |

### Button names

The names give the button's place on the pad, so `South` is the lower face button on every controller. The
short names A, B, X and Y are Xbox's.

| Name | Also written | Xbox | PlayStation | Nintendo |
|---|---|---|---|---|
| `South` | `A`, `Cross` | A | ✕ | B |
| `East` | `B`, `Circle` | B | ○ | A |
| `West` | `X`, `Square` | X | □ | Y |
| `North` | `Y`, `Triangle` | Y | △ | X |
| `DpadUp`, `DpadDown`, `DpadLeft`, `DpadRight` | `Up`, `Down`, `Left`, `Right` | D-pad | D-pad | D-pad |
| `LeftShoulder` | `LB`, `L1`, `L` | LB | L1 | L |
| `RightShoulder` | `RB`, `R1`, `R` | RB | R1 | R |
| `LeftStick` | `L3` | left stick pressed | L3 | left stick pressed |
| `RightStick` | `R3` | right stick pressed | R3 | right stick pressed |
| `Back` | `View`, `Select`, `Share` | View | Create / Share | − |
| `Start` | `Menu`, `Options` | Menu | Options | + |
| `Guide` | | Xbox button | PS button | Home |
| `RightPaddle1`, `RightPaddle2`, `LeftPaddle1`, `LeftPaddle2` | `P1`, `P2`, `P3`, `P4` (or `Paddle1` … `Paddle4`) | Elite paddles P1–P4 | back buttons (Edge) | |
| `Touchpad` | | | touchpad pressed | |
| `Misc1` … `Misc6` | `M1` … `M6` | Share button (`Misc1`) | microphone button (`Misc1`) | Capture (`Misc1`) |

The triggers (LT/RT, L2/R2) are not buttons and cannot be used here. Windows or Steam often take the Guide
button for themselves. Which extra buttons (paddles, `Misc`) a controller reports depends on the controller.

### Examples

Mana potion on X and health potion on Y:

```ini
[Shortcuts]
West = ManaPotion
North = HealthPotion
South = StaminaPotion
East = Close
```

Quick slot 3 (a torch, say) on LB + up, shown in the row after the potions:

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

RB closes the wheel instead of B (B then has no shortcut): replace `East = Close` with
`RightShoulder = Close`.

Only the health and mana potions in the row: `Order = HealthPotion, ManaPotion`. No row at all: `Order =`.

The wheel on RB instead of LB: `Button = RightShoulder` under `[Wheel]`.

## If something does not work

Look at `G3PadAdanos.log` in this folder. It says:

* whether the layer started (`Layer active`);
* which controller it found;
* which keys it read from Adanos;
* the shortcuts and the row it uses, and any line of the INI it did not understand (`Config: …`);
* whether it reads your quick slots from the running game (`Live inventory: the hero's … stacks found`);
* what each wheel use sent.

* **No wheel, Adanos runs normally:** the log has no `Layer active` line. Check that `G3PadLayer.dll` and
  `SDL3.dll` are beside `G3PadAdanos.exe`.
* **Message about a newer SDL:** an Adanos update changed its SDL version, so this tool needs an update too.
  Adanos still starts, with its own controller support only.
* **The wheel works but nothing is used:** the slot is empty, or Adanos has no key for it. The log names the
  key it sent.
* **The wheel says "As of save" long after loading:** the log says `Live inventory: … not found`. An Adanos
  update may have changed how it keeps the inventory. The wheel then shows the slots from your last save and
  needs an update to show them live again.
* **A slot or potion is chosen but nothing happens in the game:** since Adanos 1.1.0, quick slots and potions
  cannot be used while sneaking or blocking, as in the original game.
* **Message that the folder path cannot be passed to SDL:** the folder's path contains letters that Windows
  cannot hand on to SDL. Move the `G3PadAdanos` folder to a plain path such as `C:\Games\G3PadAdanos`.
* **Windows or an antivirus program blocks G3PadAdanos.exe:** the tool starts Adanos with a DLL of its own and
  reads Adanos's memory, which some antivirus programs find suspicious. It never writes to Adanos and sends
  nothing over the network. The source code is in this repository.

## How it works

Adanos contains the SDL 3 library, and SDL offers an official switch, the `SDL3_DYNAMIC_API` environment variable.
It lets a program's SDL be swapped for another build of the same library. The launcher sets this variable for
Adanos only and starts it.

Adanos's SDL then runs through `G3PadLayer.dll`, which hands almost every call to an unmodified `SDL3.dll`.
Controllers are the one exception. Adanos gets a stand-in controller that copies yours, minus the wheel button
while the wheel is open. A slot choice is passed to Adanos as the key it already has for that slot.

To show your quick slots as they are, the layer reads the hero's inventory in Adanos's memory. It only reads and
never writes. After each load it looks for the inventory once, in the background, which takes a few seconds.
After that it reads the inventory four times a second, and again the moment you press the wheel button.

No Adanos file is touched or patched, and uninstalling means deleting this folder.

## Building

You need Visual Studio 2022 (or its Build Tools) with C++ and CMake. The code is in the `adanos` folder:

```
cd adanos
cmake --preset vs2022
cmake --build --preset release
build\bin\Release\g3pad_tests.exe build
build\bin\Release\g3pad_smoke.exe
cmake --build --preset release --target zip
```

Most tests read the real game. Set `G3PAD_GAME_DIR` to your Gothic 3 folder if it is not in Steam's default library;
without Gothic 3 those tests are skipped.

The ready folder is `adanos\build\dist\G3PadAdanos`, and the release ZIP is `adanos\build\G3PadAdanos-<version>.zip`.

The SDL version in `CMakeLists.txt` must match the SDL inside adanos.exe (3.4.20 for Adanos 1.0.7 and 1.1.0) or be
newer within SDL 3.

## Licence

Gothic 3 Gamepad for Adanos is free software under the [MIT licence](LICENSE).

It contains SDL 3 (zlib licence), miniz (MIT), JSON for Modern C++ (MIT) and stb_vorbis (public domain); see
`THIRD_PARTY_NOTICES.txt`. Gothic 3 and the Adanos Engine belong to their owners. This tool ships none of their
files.
