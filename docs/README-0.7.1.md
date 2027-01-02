# Leonida Menu 0.7.1+fix4 (older version)

**The current version is [0.8+lang1](../README.md).** This page is about the older one.

A continuation of the Leonida menu 0.7.1 for GTA VI, PPSA01547 version 01.003.001, story mode.

- **Original author: AlexZero.** The Leonida menu and its loader, up to and including 0.7.1, are AlexZero's work.
- **Additions since 0.7.1: Hikaru** (i@rua.moe). Firmware 14.42 and the built-in languages.

When this repository started, the original one was gone, so it continued from 0.7.1. It is not an official version, and
AlexZero is not responsible for it. See [Credits](#credits).

[简体中文](README-0.7.1.zh-CN.md)

## There is a newer version

AlexZero's menu goes on: version 0.8 came out at the end of December 2026. Please use that one, either the official version
(**[goodfeelings.cc/leonida](https://goodfeelings.cc/leonida)**, the download is on its Discord server) or [0.8+lang1](../README.md), the same with
more languages.

- **Firmware 14.42:** 0.8 works there by itself. Its author tried it on 14.42 with PPSA01547 version 01.003.001, and so did I.
- **Online play (VI2GETHER) needs the newer version.** The server no longer accepts 0.7.1, and that includes every version from
  this repository. The menu then says "Server version: Newer than this loader", and there is no Discord login. This cannot be
  fixed here. Story mode is not affected.
- **There will be no further versions of 0.7.1.** The files stay available, for example if the newer
  version does not work on your 14.42 console.
- **Use only one of them at a time.** Before you load 0.8, take `LeonidaAuto_FW14.42.elf` off the autoload list of
  your payload manager and restart the console. Otherwise it loads 0.7.1+fix4 into the game first.

## Version numbers

The version now starts with the number of the original: **0.7.1+fix4** is AlexZero's 0.7.1 with the fourth set of additions from
this repository. The earlier ones were released as 0.7.2, 0.7.3 and 0.7.4. Those numbers looked like new versions by AlexZero,
which they are not, and they could clash with the real ones.

| Released as | In the new numbering |
|---|---|
| 0.7.2 | 0.7.1+fix1 |
| 0.7.3 | 0.7.1+fix2 |
| 0.7.4 | 0.7.1+fix3 |
| **0.7.1+fix4** | **0.7.1+fix4** |

So 0.7.1+fix4 is **newer** than 0.7.4, although the number looks smaller. The three old releases keep their names, tags and files, so
that links to them go on working. In file names the version is written `v0.7.1_fix4`.

## What is new

**0.7.1+fix4** changes only the version number, see above. It does the same as 0.7.4, so there is no need to replace 0.7.4.

**0.7.4** (fix3) stopped one more crash on firmware 14.42. **If you use 0.7.2 or 0.7.3 there, please replace it.**

- World menu, "Master key (unlock doors)": switching it on crashed the game. On 14.42 the option now goes back to off by itself
  and does nothing. This keeps the game running; the option itself is not repaired.
- The Chinese name of that option said car doors. It is about the doors of buildings.

**0.7.3** (fix2) fixed these crashes on firmware 14.42:

- Spawning a car while sitting in one, bodyguards and zombie mode crashed the game.
- Opening the radio wheel in a car froze or crashed it. The menu's progress bar in the wheel is off on 14.42 for that reason, and
  the choice of songs in the wheel goes with it. The wheel of the game itself works, and the radio options in the menu do not
  depend on the bar.

**0.7.2** (fix1), compared with the original 0.7.1:

- **Firmware 14.42 works**, also with the game installed from the store.
- **Load it once on 14.42.** `LeonidaAuto_FW14.42.elf` waits in the background and brings the menu into every GTA VI you start.
- **The menu speaks your language.** English, German, Japanese, Korean, Simplified Chinese and
  Traditional Chinese are built in. The menu follows the language of the game.
- **Readable letters in every theme.** Most themes use fonts that have only Latin letters. In Japanese, Korean and
  Chinese they are replaced with the game's own fonts for that language.
- **The German texts were corrected and completed** (about 345 corrected, 295 added).

Up to firmware 13.60 the loader works as in 0.7.1, apart from the languages, the new names in its
messages and the version text. Other 14.xx firmwares are still not supported.

The title of the main menu says "0.7.1+fix4 by Hikaru". The menu's own "v0.7.1" and "Made By AlexZero" stay: AlexZero protected
them against changes, and that is respected here. The menu has a switch for its version, "Version text"; the loader
turns it off at every start, and you can turn it on again. The short message in the game right after loading says
"Leonida Menu v0.7.1+fix4 by Hikaru loaded".

## Installation

1. Load [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG/releases). Firmware 14.42 needs version 1.3.4 or newer.
2. **Firmware 14.42 only:** with the game closed, load `LeonidaBasePin_FW14.42.elf`. When it says `ARMED`,
   start the game within three minutes. (If your payload sender shows no output, wait five seconds.)
3. Start GTA VI and load `LeonidaLoader_v0.7.1_fix4.elf`.
4. In story mode open the menu with **R3 + D-pad right**.

Step 2 is needed before every start of the game on 14.42. If the menu does not come up and
`/data/leonida/logs/loader.log` keeps saying `game is starting`, the game was started without it: close the
game and repeat from step 2.

### Firmware 14.42: load once, start the game any time

`LeonidaAuto_FW14.42.elf` does steps 2 and 3 by itself. Load it once after ps5debug-NG, for example from your payload manager.
It stays in the background until the console is turned off. Whenever you start GTA VI, the menu loads by itself; you can
close and start the game as often as you like. It needs elfldr on port 9021, the usual way to load payloads.

- Until GTA VI is started, every other program that starts is loaded at a fixed address too, instead of a random one. While GTA VI
  runs this is not so.
- "GTA VI started before auto-load was ready": close the game and start it again.
- To turn it off, end the process `LeonidaAuto.elf` in your payload manager or restart the console.
- What it did is in `/data/leonida/logs/auto.log`. It keeps the loader in `/data/leonida/auto/`, about 36 MB.

Your settings and your own translation from 0.7.1 can stay where they are.

## Language

Nothing has to be copied to the console. The loader takes the first of these that exists:

1. the language named in `/data/leonida/lang/lang.txt`: `en`, `de`, `ja`, `ko`, `zh-Hans`, `zh-Hant`, or `auto` for the rest of this list
2. your own `/data/leonida/lang/language.json` (the German file that came with 0.7.1 is ignored, German is built in now)
3. the language of the game, if that is Japanese, Korean or Chinese
4. German if the console is set to German, otherwise English

The menu is drawn with the game's fonts, and the game only loads those of its own language. So Japanese, Korean and
Chinese work only when **the game** is set to that language, whatever the console is set to. Simplified and Traditional
Chinese count as two languages. If `lang.txt` asks for one the game cannot show, the menu is English and
`/data/leonida/logs/loader.log` says why.

If you go back to English, the menu keeps the replaced fonts. "Reset theme" brings the original ones back.

To change a built-in translation, copy the file from `languages/` to `/data/leonida/lang/`, keep its name
(for example `de.json`) and edit it: it is used instead of the built-in one. For a new language fill in
`languages/template.json` and save it as `/data/leonida/lang/language.json`.

After a change: Settings > Language file off, then on.

## Building

You need Python 3.9+, clang, and `ld.lld` and `llvm-readelf` from LLVM 15 or newer, plus the loader of the 0.7.1 package
(SHA-256 `c851bd05202df662716bf8c20f30a33bddf11391a12db0976df77b125b3a735f`). It is not part of this repository.

    python3 build.py path/to/LeonidaLoader_v0.7.1.patched.elf
    python3 tools/package.py path/to/LeonidaMenu_v0.7.1_folder

Run them in the top folder of the repository. The first command writes the three ELF files to `dist/`, the second one builds them and makes the zip for users.

| Path | Contents |
|---|---|
| `build.py` | list of all patched places, build |
| `src/patches.S` | the code these places jump to |
| `src/fw1442_offsets.S` | kernel offsets of firmware 14.42 |
| `src/script_hook.c`, `src/trampoline.S` | the menu's script thread when game code cannot be read |
| `src/language.c`, `src/languages.S` | built-in languages |
| `src/fonts.c` | which letters the game's fonts have, fonts of the theme |
| `src/version.c` | turns the version text of the menu off |
| `src/basepin/` | the payload for step 2, and the kernel access it shares with auto-load |
| `src/auto/` | auto-load |
| `languages/` | translations and an empty template |
| `tools/check_languages.py` | checks translations with the rules of the loader and the menu |
| `tests/` | offline tests, nothing is sent to a console |

How it works and why it is needed: [TECHNICAL.md](TECHNICAL.md).

## Tests

The tests run the real loader against a simulated debugger, game and kernel. They need macOS (x86-64 programs
must run, on Apple silicon through Rosetta 2).

    python3 tests/test_languages.py path/to/LeonidaLoader_v0.7.1.patched.elf
    python3 tests/test_loader.py path/to/LeonidaLoader_v0.7.1.patched.elf
    python3 tests/test_basepin.py path/to/LeonidaLoader_v0.7.1.patched.elf
    python3 tests/test_auto.py path/to/LeonidaLoader_v0.7.1.patched.elf

## Tested

On a console with firmware 14.42:

- Base pin, loader and script hook work: the menu opens and its options work.
- Spawning cars while sitting in one, bodyguards (ten), zombie mode (over two minutes) and the radio wheel in a car,
  one after the other in one game. All four crashed or froze the game with 0.7.2. The build tested there still called itself
  0.7.2; since then the version text has changed, and "Master key" is kept off.
- 0.7.4: auto-load brought the menu into the game, and switching on "Master key" no longer crashes it; the option was off again
  afterwards.
- With the game in Simplified Chinese and the console in Traditional Chinese the menu is Simplified Chinese and readable. The fonts
  of its default theme are replaced, also after other themes are chosen in the menu.
- The title of the main menu shows the version. The menu's own version text is switched off.
- Auto-load: loaded once, then the game was started three times, the last time 8 seconds after it was closed. Every time it noticed
  GTA VI, sent the loader once, 21 seconds after the start, and the menu was there in story mode. It also worked after an hour and
  a half of waiting.
- The fonts of the game in Simplified Chinese have every character of our Simplified Chinese and German texts.
  They lack 552 of the Traditional Chinese, 401 of the Japanese and 769 of the Korean ones, which is why the menu follows
  the language of the game.

Not yet on a console:

- 0.7.1+fix4 itself. It differs from 0.7.4 only in the version texts.
- cars, bodyguards, zombie mode and the radio wheel with 0.7.4 itself. Their code is the same as in the build tested above.
- World menu, "Interiors" (load and teleport), and the list "Nearby objects" of the object menu. They use the same game function as
  "Master key" and may crash the game on 14.42, too. Save the game before you try them.
- auto-load after waiting for longer than that, after rest mode, and the whole way from the autoload list of a payload manager
  (it does start from there)
- trying again when ps5debug could not make memory executable. An earlier build stopped there once (exit 14, the game went on
  normally).
- the game in Traditional Chinese, Japanese or Korean. The names of its font files for Japanese and Korean are a guess; if it is wrong,
  the menu is English and `loader.log` has a line that starts with `fonts:`.
- other firmwares, only in the simulation

## Credits

- **AlexZero**: author of the Leonida menu and loader. The files of 0.7.1 are the base of everything here. They came without a
  license and are not part of this repository; you need your own copy to build. The languages are translations of the menu's texts.
- **Hikaru** (i@rua.moe): the additions, fix1 to fix4, that is everything in this repository.
- **Pharaoh2k**: [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG), which the loader needs to reach the game.

If you are AlexZero and want something changed here, please write to the address above.
