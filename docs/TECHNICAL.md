# How 0.7.1+fix4 works

All addresses are for `LeonidaLoader_v0.7.1.patched.elf` (loader, relative to its load address) and
PPSA01547 01.003.001 (game). The loader and the menu are by AlexZero. The base of the changes is the released file 0.7.1,
because the source is not public.

## Why 0.7.1 does not run on firmware 14.42

| # | Problem | Solution in 0.7.1+fix4 |
|---|---|---|
| 1 | The SDK in the loader knows firmwares up to 13.60. Its start-up returns `ENOSYS` and the loader crashes before `main`. | Kernel offsets for 14.42, `src/fw1442_offsets.S` |
| 2 | The game is loaded at a random address; the loader and the menu use fixed addresses based on `0x400000`. | A payload sent before the game starts, `src/basepin/` |
| 3 | Game code is execute-only and reads as zeros. The fingerprint check compares six regions, two of them code, and waits forever ("game is starting"). | The two code regions may be all zeros, the four data regions must still match exactly |
| 4 | The loader hooks the call at `0x6f98edb` for the menu's script thread. It cannot be checked or replaced when code is unreadable. Without a script thread the menu never sets itself up. | A pointer in the function table of the scripts is replaced instead, `src/script_hook.c` |

Everything for 3 and 4 is used only when a code region really reads as zeros **and** the firmware is 13.00 or newer.
On older firmwares zeros still mean "the game is not loaded yet", as before. Where the code can be read, the
loader uses its own script hook.

### Script hook

The menu's script entry (menu image + `0x35f`) finds out by itself whether it runs on a script thread and does its
work once per frame. The game has two kinds of scripts, and the menu needs one of the older kind. The loader's own hook
sits in a game function that only those call.

| | older kind | newer kind |
|---|---|---|
| class (address of its function table) | `0xa70cb70` | `0xa70cbf0` |
| class of the context, at `fs:[0] - 0x180` | `0xa70cf90` | `0xa70ccf0` |
| handler, which owns what the script spawns | at +0x380 | none |

The script that runs in a context is at +8 of the context, 0 when none does. When the menu marks something it has spawned on the
map (game function `0x702d6a0`), the game takes the current script of the older kind (`0xc1fda0`), and reads its handler
without a check. In a script of the newer kind there is none: it reads address 0x380 and crashes (`0x702d7f8`).

0.7.1+fix4 replaces the entry at `0xa70cb90` in the function table of the older scripts. It lies in the same data segment as
`0xa626ec0` and `0xa73b690`, which the loader already replaces. The function `0x710f2d0` runs one script for one frame. On a
running game it was called about 114 times a second, for three scripts, each time with the script already set as the current one and
with its handler in place.

`src/trampoline.S` goes into the loader's own trampoline page. It calls the menu only if the context, its script and the
handler are there and of the classes above, one thread at a time. It restores all argument registers and jumps to the
game function, which finds the stack as its caller left it and returns straight to it. The pointer is changed last, and
only if it still has the expected value. If it cannot be changed, the loader says that the options do nothing instead of
reporting success.

Two other places were used before: `0xa70cd90` (function `0xfb5090`) in 0.7.2, and entry 262 of the table of script
functions at `0xe8644e8` (function `0x8aa13f0`) in a test build. Both belong to the newer scripts. The menu opens and most options work there, but spawning
a car while sitting in one crashed the game. With `0xa70cb90` that, bodyguards and zombie mode work.

#### The progress bar in the radio wheel is off

With the menu's progress bar on, opening the radio wheel in a car froze or crashed the game every time. That was with the two
earlier hooks; the bar has not been tried with the present one. The menu adds the bar to the wheel: it writes the fields of
the wheel's script object (visible at +0xe2 and +0xe3, position +0xe4, length +0xe8, fraction +0xec) and calls the game's
"field has changed" function `0x707b990` for each. The game handles these notices later in one of its own threads. It then either never returns from the script function behind the field, or
does not find the object that belongs to the field and reads address 0x1c (`0x1e56f6e`). The menu's notices carry the
whole address of the field, those of the game a small offset. Why is not known; the game's code cannot be read.

The menu turns the bar on only if +0xe2 is 0, so that it does not disturb a bar of the game. The trampoline finds the
object the way the menu does (menu + `0xe8f5e`, then `0x8f93cc0`), changes 0 to 2 for the time of the menu's call and
puts 0 back afterwards, unless the game has written there. Nothing in the menu is changed. What is lost on 14.42 is the bar
and the choice of songs in the wheel that comes with it; the radio options in the menu itself do not depend on it.

#### The option "Master key" is off

"Master key (unlock doors)" crashed the game 1.4 s after it was switched on, the one time it was used on 14.42. While the option is on, the menu goes through the game's
objects (pool at `0xeab5c40`, an eighth of it per frame). For those within 25 m it asks the game function `0x6e33110` for the
door that belongs to the object. For some object a lookup inside that function finds nothing, and it reads address 0x22
(`0x6e331a9`). Which object that is, and whether this happens on other firmwares, is not known. All of the
about 6000 objects looked at in a running game were of one class, so doors could not be told apart from the rest.

The switch of the option is at menu + `0x19f548`. The menu sets it on another thread, at least 1 ms before the scripts of the
frame run in all logs so far, and reads it only in its script call. The trampoline sets it to 0 before every call, so
the search does not start. `0x6e33110` is used in two more ways, and these are left as they are: "Interiors", "Load and teleport"
does the same search around the place for 900 frames (menu + `0x7972`), and the list "Nearby objects" asks for each object
(menu + `0x37eae`). Neither has been tried on 14.42.

As long as code is hidden, three guards refuse any write or change of rights in `0x400000`-`0x92cc000`. The loader
looks for free space by searching for zeros, and here all of the game's code looks free.

A change of rights through ps5debug can fail although the same one works at other times. This was seen once on FW 14.42,
for memory it had just allocated. Whether ps5debug refused or the connection was lost is not known, the log of 0.7.1 does
not tell. 0.7.1 gives up at the first failure (exit 14, nothing hooked). While code is hidden, 0.7.1+fix4 asks up to 20
times, 0.1 s apart and over a new connection if necessary, and logs every failure with its kind. If the loader gives up, two empty pages stay in the game: the control page at `0x9200000000`, which the next loader uses again, and the
page at `0x4000`, which ps5debug keeps for its next request.

### Base pin

The kernel derives the base of a new process from a seed in its data. The payload sets that seed to a value that
gives `0x400000` for this game size, holds it until the game has started, and then puts the old seed back. The
calculation is written out in `tests/kernel_model.py`. The seed is the only thing it writes, and it first compares
several kernel fields with their expected values. It stops without a change if the game is already running, if
ps5debug does not answer or if the kernel is a different one, and puts everything back after three minutes.

It uses the loader file as its library for kernel access. That is why it is as large as the loader.

### Auto-load

`src/auto/auto.c` is one payload that stays and repeats the two steps for every start of the game:

1. It holds the seed as the base pin does, without a time limit. It looks at the seed every 5 ms. A changed seed means that some
   program was started; only then it looks for GTA VI in the list of processes, for ten seconds (and once every five seconds in between).
2. When GTA VI is there it puts the old seed back, and compares the seed the game took with the expected one. If the game was started too
   early, it only says so: the loader would not fit.
3. After 20 seconds it sends the loader's file to elfldr at `127.0.0.1:9021`, so every game gets a fresh loader process, as when it is
   sent from a computer. elfldr ends the connection at once, so auto-load watches the loader's process, the newest `payload.elf`.
   If that ends while the game still runs, it sends the loader again after 15 seconds,
   four times at most. After exit 15 (the menu is already there) it does not, and after exit 17 (another loader runs) only once, a minute later.
4. When the game is closed it goes back to 1.

It is the loader's file with other headers and one more segment, so it contains the loader only once: the same bytes are mapped as the
library for kernel access and, in two more parts, as data. At the start it writes them to `/data/leonida/auto/loader.elf`, unless the
file is already there, and gives 61 MB of memory back. The file is compared by size and CRC-32 before it is used.

If its process is ended while it waits, the seed keeps the value it has. The next program that starts still gets the fixed address,
and that start moves the seed on. If auto-load is started again before that, it puts a new value there afterwards, not the fixed one.

The list of processes is `sysctl` 1.14.8.0, as in the loader. 1.14.0 (all processes) must not have a fourth number, the kernel refuses
it then. If the list cannot be read at the start, auto-load says so and ends without touching the seed.

The function for messages on the screen is found with the SDK's own lookup in the kernel. The lookup in the payload arguments does not
find it on 14.42. On other firmware the SDK does not start, so the refusal is only in the log.

It does not start child processes, because parent and child would share the pipe used for kernel access. It does not use the SDK's way from a
process number to the process either, because that one remembers old answers.

## Languages

Only the reading of `/data/leonida/lang/language.json` was replaced (`0x2e331`). The parser, its checks and the
table for the menu are unchanged. The languages are JSON texts in the added segment, without notes and without texts that
are the same as in English. The one for English has a single text, the title of the main menu.

The console language comes from `sceSystemServiceParamGetInt(1)`. It is asked once, right after the fingerprint
check and before anything in the game is changed. It only decides between German and English, see below.

### Fonts

The menu gives its texts to the game's Flash player as `<font face="$font25">...</font>`. The game has a table that maps these names
to the fonts of its current language. With the game in Simplified Chinese:

| Names | Font | Chinese letters |
|---|---|---|
| `$font0`, `1`, `12`, `15`, `17`, `27` | noto_sans_sc_regular | yes |
| `$font11`, `13`, `14`, `16`, `18`, `20` to `23` | noto_sans_sc_bold | yes |
| `$font3` | ideafonts_chunhei | not checked |
| `$font7`, `19`, `24` to `26`, `28` to `30` | gta_art_deco..., pricedown, rage_italic | no |

The menu's default theme uses 25, 30, 30, 26 and 30, so every translated text would be unreadable. The font files hold only what the game needs:
the Simplified Chinese ones have 6635 characters, and 552 of the 1481 in our Traditional Chinese texts are not among them.

`src/fonts.c` therefore

1. follows the pointers from the list of HUD movies (`0xea8bc00`, the loader's story mode check starts there too) to this table and to the name of
   the font library, checks the type and size of what it finds, and derives the language from the names;
2. while a language that needs it is shown, looks at the five fonts of the menu's theme every 250 ms, together with the loader's other
   work for the menu (`0x106f7`). A number whose font is neither that of `$font13` nor that of `$font12` is replaced. Then it sets the two
   values the menu itself sets after a change of the theme, so that everything is drawn again.

This is also needed after the start, because a theme chosen in the menu brings its own fonts.
If the table is not found, the menu is never Japanese, Korean or Chinese.

Found on the way, in the 0.7.1 files:

- Two keys of `language.json` were two neighbouring texts glued together: the end of the first (a zero byte) and the `2` at the start of the second
  became the character `0x02`. They match nothing in the menu and were removed. `2nd header background` is an entry of its own.
- The parser turns `<` and `>` into brackets. `tools/check_languages.py` reports them.
- 295 texts had no German translation, about 345 were wrong or misleading.

## Taking this into the source

For AlexZero, or whoever has the source:

1. SDK: add the case `0x14420000` with the values from `src/fw1442_offsets.S`.
2. Fingerprint check: allow the regions 0 and 1 to be all zeros on firmware 13.00 and newer; remember that as "code hidden".
3. With "code hidden": skip the hook at `0x6f98edb` and call `script_hook(page)` from `src/script_hook.c` after the
   data hooks. Refuse every write and change of rights inside game code.
4. Languages: `language_prepare()` after the fingerprint check, `language_load()` in place of reading the file, `fonts_poll()` in the
   helper's 250 ms round. `version_poll()` next to it is not needed once the version in the image is right. In the menu's source, a font function that knows the language would replace `fonts_poll()`.
5. Raise the version in the menu image, and take "0.7.1+fix4 by Hikaru" and "+fix4 by Hikaru" out of the texts for
   `Main Menu` and `~s~ loaded~n~Press ` in `languages/`. The image checks its own hash and its credits, so nothing in it is changed here; these two are texts the menu lets
   every language file translate.
6. The base pin can stay a payload of its own. It has to run before the game starts. Auto-load carries the finished loader file.

`PATCHES` in `build.py` lists all changed places of the loader. The original files are changed nowhere else, apart
from the ELF headers and the added segment.
