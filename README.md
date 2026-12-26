# SpyHunter (Xbox, 2002), native PC port

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An unofficial Windows and Linux build of the original Xbox game (USA, title 4D570004), made by static recompilation with
[Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp). The game's own x86 code is translated to C++ and built as
64-bit code; the Xbox kernel, Direct3D 8 and DirectSound are implemented natively. No game data is included: `assets`
holds the files of your own disc.

The disc has two programs and both are ported: `default.xbe`, the game, and `spy.xbe`, the 1983 arcade game hidden in it.

## Play

You need your own copy of the USA release for Xbox: its disc image (`.iso`, a full dump or an XISO) or its extracted files.

1. Download and unpack the [release](https://github.com/jeremybris/SpyHunter-Recompiled/releases): `SpyHunter-<version>-Windows-x64.zip`, or for Linux `SpyHunter-<version>-Linux-x64.tar.xz` or the AppImage below.
2. Put the disc image, or the disc's files, in its `assets` folder.
3. Start `SpyHunter`. The first start builds the game's code from your copy, once, in about a minute or a few.

The Linux AppImage, `SpyHunter-<version>-Linux-x64.AppImage`, is the same game in one file. Allow it to run (`chmod +x`), make
a folder named `assets` beside it for your copy, and start it. It keeps everything it writes in `~/.local/share/SpyHunter`
(or `$XDG_DATA_HOME/SpyHunter`), unless `--data` names another folder.

Or let [RecompLauncher](#recomplauncher) do it. Everything the build needs is in the release. Windows needs Windows 10 or 11 and
Direct3D 11 or 12, or Vulkan 1.3. Linux needs a Vulkan 1.3 driver and glibc 2.35 (Ubuntu 22.04 or newer).

Saves (`hdd`), settings (`settings.toml`), logs (`logs`, this run's and the last one's) and replacement textures
(`textures/replacement`, `.png` or `.dds`) are beside the program, or in that folder with the AppImage.

The settings are in the game: System Options, then Recomp, in the main menu, and Options, then Recomp, in the pause menu.
Left and right change a row, at once, and the choice is kept: widescreen, resolution, render resolution, display mode,
vertical sync, anti-aliasing, texture filtering, brightness, intro videos.

**Cheats**: System Options, then Cheats, in the main menu, has the game's cheat codes as switches. All are off at first, and
the choice is kept (`cheat_...` in `settings.toml`). Typing a code as a new agent's name still works.

| Switch | Code | |
|---|---|---|
| Everything unlocked | `GDOG57` | Every mission, movie and entry of Extras, Cheat Grid (green HUD, night vision, tiny spy, super spy and more), and 16:40 for every mission |
| Early test animatic | `WOODY` | In Extras, Movie Player, as the next four |
| Making of Spy Hunter | `MAKING` | |
| Saliva: Spy Hunter Theme | `GUNN` | |
| Saliva: Your Disease | `SALIVA` | |
| SpyHunter concept art | `SHAWN` | |
| 1983 Spy Hunter arcade game | `OGSPY` | Starts it at once, so it is off again afterwards |

What was unlocked by playing stays unlocked with the switches off.

Quit, the last entry of the main menu and of the pause menu, closes the game; the pause menu asks first.

The game starts in borderless fullscreen. The mouse cursor is hidden in both fullscreen modes, except over the F10 panel.

F10 opens the Recomp settings too, with the renderer, HDR and sound output. Besides the display, renderer and sound rows:

| Setting | `settings.toml` | |
|---|---|---|
| Widescreen | `widescreen = true` | Missions at 16:9 with a wider view; the instruments keep their shape. Menus, loading screens and movies stay 4:3, as they were drawn |
| Brightness | `brightness = 100` | 100 to 200. The Xbox version is dark, on the console too, and 100 is how it looks there. Try 140 to 160 |
| Skip intro videos | `skip_intro = true` | The logos, the intro movie, and the autosave and copyright screens before them: straight to the title |

Xbox, PlayStation and Switch controllers are supported; the keyboard is always controller 1 too:

| Keys | Xbox control | In a mission |
|---|---|---|
| W A S D | Left stick | Steer |
| Space | A | Accelerate; double tap for turbo |
| C | Right trigger | Fire the active weapon |
| Z | Left trigger | Next offensive weapon |
| 1 / 2 | White / Black | Next defensive weapon / fire it |
| E | B | GPS trackers, scanner |
| Q / R | X / Y | |
| I J K L, F, V | Right stick, stick clicks | |
| Arrows | D-pad | |
| Enter / Backspace | START / BACK | Pause / - |

**The 1983 game**: the last row of Cheats, or enter `OGSPY` as a new agent's name. START inserts a coin, starts and calls the weapons van; right trigger
accelerates, left trigger changes gears (it only pulls away in low), A machine guns, B smoke, X oil, Y missiles. Hold BACK
for half a second to return. `SpyHunterClassic` starts it directly.

## RecompLauncher

`recomplauncher.json`, at the top of every release, lets [RecompLauncher](https://recomplauncher.com) set the game up: pick
your copy, it builds the game's code, and the settings show on the game's page. For that the program takes:

- `--game <path>`: your copy, a disc image or the folder with `default.xbe`, instead of the `assets` folder
- `--data <folder>`, or `RECOMPLAUNCHER_DATA` in the environment: where everything the game writes goes (settings, saves, logs,
  crash dumps, textures, the built code, and what can be made again in its `cache`), instead of the program's own folder
- `--prepare`: builds the game's code without a window, prints `progress <0 to 1> <text>` lines, and exits with 0 when it is
  built or already was. A wrong copy prints `wrong-input game <reason>`

Without them nothing changes. The game never updates itself or downloads anything. When a setting is added or renamed, change
`recomplauncher.json` too.

## Build

### Windows

Needs Visual Studio with the C++ tools and LLVM (clang), and the disc's files in `assets`
(`python -P tools\xiso.py` extracts an image).

    tools\build.bat -j 8

About five minutes from nothing, seconds after a change. `release.bat v0.2.2` then packs `SpyHunter-v0.2.2-Windows-x64.zip`. No game
code goes in a release. Do not regenerate `config\game.toml` with `xbe_symbols`: some
library functions in it were found by hand, and the hooks are listed there.

### Linux

    ./build.sh          # out/build/linux-release/SpyHunter
    ./release.sh v0.2.2 --llvm /usr/lib/llvm-15    # SpyHunter-v0.2.2-Linux-x64.tar.xz
    ./appimage.sh SpyHunter-v0.2.2-Linux-x64.tar.xz --runtime <file>    # the AppImage, from that archive

`--llvm` packs that LLVM's clang and lld, so the player needs no compiler. Without it the release uses the player's clang, 15 or
newer. Pack on the oldest system the release should run on. `appimage.sh` names the [AppImage runtime](https://github.com/AppImage/type2-runtime)
it needs, the small program every AppImage starts with.

`build.sh` lists the packages it needs. Under WSL, copy the project to the Linux disk first: it is much faster there. The
window, keyboard and sound go through SDL3 and the picture through Vulkan, the only renderer there
(`sdk/runtime/app/linux.cpp`, `app/game_code_posix.cpp`, `audio/sdl_audio.cpp`, `compat/linux`).

- `config\` what is recompiled and hooked, `generated\` the C++ made from the game (not to be shared)
- `src\game\hooks.cpp` the port's changes to the game, `src\game\recomp_menu.cpp` its settings in the game's menus, `src\common\` settings, controllers
- `sdk\` the recompiler and runtime: upstream commit in `sdk\UPSTREAM_COMMIT`, local changes marked "local change"

Changes made to the SDK for this game: the x86 half-carry flag, `daa`, `das`, 16 bit `pushf` and `pop [mem]`, returns used as
table jumps and one shared dispatcher for big jump tables (all for the 1983 game's hand-written Z80 emulator); joined
triangle strips, `State::title_frame`, `SetHostGamma`, `SetNotificationPositions`.

## Test

    [SLOT=n] [WINDOW=1] [FRESH=1] [CLASSIC=1] [RENDERER=d3d11] [SIZE=1280x720] [SETTINGS='brightness = 160'] \
        bash tools/test.sh <name> <seconds,...> [input script]

runs a copy in `out\sweep\n` with a scripted controller and puts pictures into `analysis\<name>-sheet.png` (WINDOW=1: the
window as shown). Slots can run side by side. Script lines are `<from> <to> <BUTTON>`, `P2_` before the name for the second
controller. `SPY_TEST_ALL_MISSIONS=1` unlocks everything, and the game saves that: test slots only. `XBE_PERF=1` logs frame
times. `XBE_SLOW=<seconds>,<scale>` slows the game's clock from then on, for a PC that draws only a few frames a second.
`tools/test-linux.sh` does the same on Linux, on a hidden display, with real key presses too (`KEYS`). `SPY_NO_MERGE` and `SPY_NO_LATE` turn two speed-ups off to compare.

## State (2026-12-25)

Checked with scripted runs of up to about a minute each, on one PC (Intel Arc B390):

- Menus, agents and their saves across a restart, pause, leaving a mission and starting another
- All 14 missions load and drive, cars and boats; two-player split screen
- 60 frames a second in missions 1 and 12 (the heaviest seen), 1080p, Direct3D 12
- Direct3D 12, Direct3D 11 and Vulkan
- The Recomp settings in the main menu and the pause menu, one and two players
- The cheat switches, each on and off: the five movies played, a locked mission opened, the cheat grid, the 1983 game
- Intro movies; sound in menus, missions (guns and crashes too), movies and the 1983 game (measured, not judged by ear)
- The 1983 game: launch, play, return

On Linux (Ubuntu 26.04 under WSL, drawn by the processor, as no graphics driver is available there):

- First start from the disc image, on Ubuntu 26.04; building the game's code on 22.04 with clang 15
- Menus, agents and settings kept, keyboard, the Recomp settings in both menus, the F10 panel, Quit in both menus
- Driving and shooting in missions 1, 4 and 12, the intro movies, pause, two-player split screen, the 1983 game and back
- Borderless with the cursor hidden; sound recorded in menus and a mission

As RecompLauncher starts it, on both: the setup step from the releases (no compiler installed on Linux, Ubuntu 22.04 and 26.04),
cancelled and run again, with a wrong copy, and already built; play, the 1983 game and back, and everything written in the data
folder. Not with RecompLauncher itself.

The AppImage, on Ubuntu 26.04: first start and play from the mounted file, the 1983 game and back, and unpacked with the
launcher's arguments.

Not checked:

- A mission finished, so also results, unlocking by play, the movies between missions and the ending
- The weapons van, the change from car to boat, most weapons, the other two-player modes
- A real controller, rumble, long sessions, other graphics cards
- Linux on a real graphics card, so also its speed; Wayland, Steam Deck; the other missions there

Known: the log has harmless warnings for a few file names the game itself builds wrongly.

## Credits

[Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) by TGP482, in `sdk` under its MIT licence (`sdk/LICENSE`); the
libraries it uses are listed in `sdk/THIRD_PARTY.txt`. The AppImage starts with the
[AppImage runtime](https://github.com/AppImage/type2-runtime).

## Licence

MIT, see [LICENSE](LICENSE). The SDK in `sdk/` has its own MIT licence, [sdk/LICENSE](sdk/LICENSE), and the libraries it uses
are listed in [sdk/THIRD_PARTY.txt](sdk/THIRD_PARTY.txt). None of this covers the game, which belongs to its owners.

This project is not affiliated with or endorsed by the game's developers or publishers. SpyHunter is a trademark of its
owner.
