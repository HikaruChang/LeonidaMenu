# Leonida Menu 0.8+lang1

The Leonida menu 0.8 for GTA VI on PS5, with the menu in six languages.

- **Original author: AlexZero.** The menu and its loader, all of 0.8, are AlexZero's work.
- **The languages: Hikaru** (i@rua.moe). German, Japanese, Korean, Simplified Chinese and Traditional Chinese are built in.

It is not an official version, and AlexZero is not responsible for it. See [Credits](#credits).

[简体中文](README.zh-CN.md) · [Download](https://github.com/HikaruChang/LeonidaMenu/releases/latest)

## What it is

**0.8+lang1** is AlexZero's 0.8 with the first set of languages from this repository. Only the languages are new: every option does what
it does in 0.8, and nothing else is repaired or added. If you use the menu in English, take the official 0.8:
**[goodfeelings.cc/leonida](https://goodfeelings.cc/leonida)** (the download is on its Discord server).

- **Six languages.** English, German, Japanese, Korean, Simplified Chinese and Traditional Chinese. The menu follows the language of the game.
- **Readable letters in every theme.** Most themes use fonts that have only Latin letters. In Japanese, Korean and
  Chinese they are replaced with the game's own fonts for that language.
- Names of places, cars and brands stay English, and so does everything that the menu itself does not let you translate.

It works where 0.8 works: PS5 up to firmware 13.60 and 14.xx, as far as ps5debug-NG supports it, with version 01.002.001 or 01.003.001 of
the game. 0.8 was tried by its author on 11.40 with PPSA38500 and on 14.42 with PPSA01547.

The title of the main menu says "0.8+lang1 by Hikaru", and so do the messages after loading. The menu's own "v0.8" and
"Made By AlexZero" stay as they are: AlexZero protected them against changes, and that is respected here.

## Installation

Save your story first.

1. Load [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG/releases). Firmware 14.xx needs version 1.3.4 or newer.
2. Close the game and load `LeonidaLoader_v0.8_lang1.elf` (ELF loader on port 9021).
3. Start GTA VI and go to story mode.
4. Open the menu with **R3 + D-pad right**.

The loader waits for the game by itself. It ends when the game is closed: **load it again before the next start.**

**Coming from 0.7.1+fix4, 0.7.4 or older:** take `LeonidaAuto_FW14.42.elf` off the autoload list of your payload manager and restart the
console. Otherwise it loads the old menu into the game first. `LeonidaBasePin_FW14.42.elf` is not needed any more. Your settings can stay.

**Coming from the official 0.8:** use this loader instead of `LeonidaLoader_v0.8.elf`, not both. Everything else of the official package
goes on working: the pictures and moves of VI-Emotes (folder `PS5`) and `LeonidaWebServer` are only in that package, not here.

### If the game crashes right at the start

Look at **120 Hz** in the VI-Patches menu first. On firmware 14.42 with the game from the store it crashed the game about one second after the
start, every time it was on. This is the same in the official 0.8. An older version of the menu may have saved it as switched on without any
effect, so it can also hit you without touching it in 0.8. After two crashes in a row 0.8 switched it off by itself, and the third start worked.

Some options cannot work with version 01.003.001 or with games from the store, because the code of the game is locked there: Skip intro
logos, Ultrawide, Uncensored, Lucia replaced by, and the cannons and rockets of cars. The official 0.8 has the same limit.

## Language

Nothing has to be copied to the console. The loader takes the first of these that exists:

1. the language named in `/data/leonida/lang/lang.txt`: `en`, `de`, `ja`, `ko`, `zh-Hans`, `zh-Hant`, or `auto` for the rest of this list
2. your own `/data/leonida/lang/language.json` (the empty one of the 0.8 package and the German one of 0.7.1 do not count)
3. the language of the game, if that is Japanese, Korean or Chinese
4. German if the console is set to German, otherwise English

The menu is drawn with the game's fonts, and the game only loads those of its own language. So Japanese, Korean and
Chinese work only when **the game** is set to that language, whatever the console is set to. Simplified and Traditional
Chinese count as two languages. If `lang.txt` asks for one the game cannot show, the menu is English and
`/data/leonida/logs/loader.log` says why.

If the menu does not follow the game, you most likely still have a `language.json` of your own. Rename it, or name the language in `lang.txt`.

To change a built-in translation, copy the file from `0.8/languages/` to `/data/leonida/lang/`, keep its name
(for example `de.json`) and edit it: it is used instead of the built-in one. For a new language fill in
`template.json` and save it as `/data/leonida/lang/language.json`.

After a change: Settings > Language file off, then on. Corrections are welcome as an issue or a pull request.

## Tested

On a console with firmware 14.42, PPSA01547 01.003.001 from the store, the game in Simplified Chinese and the console in Traditional Chinese:

- The loader found the game and loaded the menu without a warning. The menu is Simplified Chinese and readable, and the version is in its title.
- The server of VI2GETHER (online play) answered. **Logging in with this loader has not been tried**, so I do not know whether online play works.

Not yet on a console:

- the menu in Traditional Chinese, Japanese, Korean and German. The names of the game's font files for Japanese and Korean are a guess; if it is
  wrong, the menu is English and `loader.log` has a line that starts with `fonts:`.
- version 01.002.001 of the game, PPSA38500 and other firmwares, only in the simulation

Both of the loader's programs, one for each version of the game, pass the offline tests below.

## The older version 0.7.1+fix4

It continued 0.7.1 when the original repository was gone, and made it work on firmware 14.42. AlexZero's 0.8 can do that by itself, so there will be no
further versions of 0.7.1. [Its page](docs/README-0.7.1.md) and
[its release](https://github.com/HikaruChang/LeonidaMenu/releases/tag/v0.7.1%2Bfix4) stay, for example if 0.8 does not work for you. It is for story mode only: the
online server does not accept 0.7.1 any more. Use only one of the two at a time.

## Building

You need Python 3.9+, clang, and `ld.lld` and `llvm-readelf` from LLVM 15 or newer, plus the official 0.8 package. It is not part of this
repository (SHA-256 of its loader: `82c8c1a32d545c7845594c3561317cbd27a6d206c98a32e7a3ea5b2d03a003f5`).

    python3 0.8/build.py path/to/LeonidaLoader_v0.8.elf
    python3 0.8/package.py path/to/LeonidaMenu_v0.8_folder

The first command writes the loader to `0.8/dist/`, the second one builds it and makes the zip for users. The tests run the real loader against a
simulated debugger and game. They need macOS (x86-64 programs must run, on Apple silicon through Rosetta 2) and send nothing to a console.

    python3 0.8/tests/test_languages.py path/to/LeonidaLoader_v0.8.elf
    python3 0.8/tests/test_loader.py path/to/LeonidaLoader_v0.8.elf

| Path | Contents |
|---|---|
| `0.8/build.py` | list of all patched places, build |
| `0.8/languages/` | translations and an empty template |
| `0.8/src/language.c`, `languages.S` | which language, built-in texts |
| `0.8/src/fonts.c` | which letters the game's fonts have, fonts of the theme |
| `0.8/src/patches.S` | the code that patched places jump to |
| `0.8/tests/` | offline tests |
| `0.8/TECHNICAL.md` | how it works |
| everything outside `0.8/` | 0.7.1+fix4 |

## Credits

- **AlexZero**: author of the Leonida menu and loader. The official 0.8 is the base of this version. Apart from the empty language template it
  is not part of this repository; you need your own copy to build. The languages are translations of the menu's texts.
- **Hikaru** (i@rua.moe): the languages and the code that shows them.
- **What 0.8 contains**: GoodLoader, based on VIModLoader by flashierpeak (GPL-3.0), VI-Emotes, CineCam, Lua and others. Their licences and notices are in the zip,
  unchanged from the official package.
- **Pharaoh2k**: [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG), which the loader needs to reach the game.

If you are AlexZero and want something changed here, please write to the address above.
