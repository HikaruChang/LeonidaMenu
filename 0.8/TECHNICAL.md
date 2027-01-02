# How 0.8+lang1 works

The base is the released `LeonidaLoader_v0.8.elf` by AlexZero, because the source is not public. `build.py` changes ten places of it, adds one
segment behind the others, and changes the ELF headers for that. The rest of the file is the same byte for byte, above all the
embedded images of the menu with their version, credits and seal. `tests/test_loader.py` checks this.

## Two programs in one file

The loader contains its whole program twice, once for each version of the game: 01.002.001 at `0xc000`-`0x79000` and 01.003.001 at
`0x79000`-`0xef000` (addresses relative to its load address). They have the same code with other addresses. So the added code is compiled
once for each, with the numbers in `PROGRAMS` in `build.py`, and the languages are there once for both.

| Place in the program for 01.002.001 | for 01.003.001 | What happens there now |
|---|---|---|
| `0x130dd` | `0x7fc9d` | the game was found and nothing in it is changed yet: the version goes to the log, the console is asked for its language |
| `0x34f51` | `0xa1b11` | instead of opening `language.json`: one of the texts is chosen |
| `0x11f70` | `0x7eb2d` | the loader's round every 250 ms: the fonts of the theme are looked at, too |
| `0x11a8a`, `0x11a83` | `0x7e647`, `0x7e640` | the two messages of the loader after it is done name this version |

The added segment is at `0x5700000`. Its program header uses free space behind the others.

## Languages

Only the reading of `/data/leonida/lang/language.json` is replaced. The loader's parser, its checks and the table for the menu are
unchanged, so the rules of the official `TRANSLATING.md` are valid for the built-in texts as well. They are JSON texts without notes and without entries that are the same
as in English. If the parser rejected one of them, `tests/test_languages.py` would fail.

The version is added by `build.py` to two texts that the menu lets every language file translate: the title of the main menu, and the message after
loading. The files in `languages/` do not contain it. English therefore has these two built-in texts and is otherwise the menu's own.

The order in which a language is chosen is described in the README. Two files count as "no choice of the user" and are passed over, known by size and hash: the empty
`language.json` of the 0.8 package and the German one of 0.7.1.

The console's language comes from `sceSystemServiceParamGetInt(1)` and is asked once.

## Fonts

The menu gives its texts to the game's Flash player as `<font face="$font25">...</font>`. The game has a table that maps these names to the fonts of its
current language, and only Japanese, Korean and Chinese games have those letters. Even there the fonts of most themes are decorative Latin ones.

`src/fonts.c`

1. follows the pointers from the list of movies of the game to this table and to the name of the font library. It checks the type and size of what it finds
   and takes the language from the names. The game is at another address after every start, so the base the loader has found is added;
2. looks at the five fonts of the menu's theme every 250 ms while such a language is shown. A number without the letters is replaced by one that has them. Then it sets the
   two values the menu itself sets after a change of the theme, so that everything is drawn again.

If the table is not found, the menu is never Japanese, Korean or Chinese, and the log says so. More about the table, with the fonts of the game in Simplified Chinese:
[the notes of 0.7.1+fix4](../docs/TECHNICAL.md#fonts).

Only these fonts of the theme are written to the game. Everything else the loader does there is as in 0.8.

## Taking this into the source

For AlexZero: `language_prepare()` after the game is found, `language_load()` in place of reading the file, and `fonts_poll()` in the
helper's round. Take the name of this version out of `pack_language()` in `build.py`, `text_loaded` and `text_idle`. In the menu's source, a font function that
knows the language would replace `fonts_poll()`.
