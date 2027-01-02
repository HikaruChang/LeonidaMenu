/* The game's own fonts. Hikaru (i@rua.moe), since 0.7.1+fix1
 *
 * The menu does not draw letters itself. It hands the game texts like
 * <font face="$font25">Vehicle</font>, and the game looks the number up in the
 * font table of its own language. Two things follow for the menu's languages:
 *
 *   - Only the game set to Japanese, Korean or Chinese has the letters, and only
 *     those of that language: the simplified fonts lack a third of the traditional
 *     characters we use. So the menu follows the language of the game's fonts.
 *   - Even then many fonts of the menu's themes, the default ones included, are
 *     decorative Latin fonts and make it unreadable. While such a language is in use,
 *     those numbers are replaced in the theme the menu works with.
 */
#include "loader.h"

#define FONTS   31                      /* the menu knows $font0 to $font30 */
#define BOLD    13
#define REGULAR 12
#define THEME   (-0x800)                /* from the settings mailbox to the menu's theme */

static char faces[FONTS][48];
static u32 usable;                      /* bit n: $font<n> has the letters */
static u8 replace;

static int same(const char *a, const char *b) {
  for (; *a && *a == *b; a++, b++) {}
  return *a == *b;
}

static int has(const char *text, const char *part) {
  for (; *text; text++) {
    const char *t = text, *p = part;
    for (; *p && *t == *p; t++, p++) {}
    if (!*p) return 1;
  }
  return 0;
}

static int game_write(u64 address, void *data, u32 size) {
  return kernel_access ? kernel_copy(address, data, size, 1) : proc_write(game_pid, address, data, size);
}

/* The pointer at base + offset; 0 if there is none or it cannot be read. */
static u64 follow(u64 base, u64 offset) {
  u64 value = 0;
  return base && !game_read(base + offset, &value, 8) ? value : 0;
}

static int is_kind(u64 object, u32 kind) {
  u32 value = 0;
  return object && !game_read(object + 12, &value, 4) && value == kind;
}

/* A string of the game: length, reference count, letters. Two low bits are flags. */
static void read_text(u64 pointer, char *out, u32 size) {
  u64 node = pointer & ~3UL, length = 0;
  out[0] = 0;
  if (!node || game_read(node, &length, 8) || !length || length >= size) return;
  out[game_read(node + 12, out, length) ? 0 : length] = 0;
}

/* Fills faces[]. 0 = this is not a font table. */
static int read_faces(u64 map) {
  u64 table = follow(follow(map, 0x10), 0), head[2], entry[8];
  if (!table || game_read(table, head, 16)) return 0;
  u64 count = head[0], mask = head[1];
  if (mask > 255 || mask & (mask + 1) || !count || count > mask + 1) return 0;
  for (int i = 0; i < FONTS; i++) faces[i][0] = 0;
  for (u64 i = 0; i <= mask; i++) {
    char key[16];
    if (game_read(table + 16 + 64 * i, entry, 64)) return 0;
    if ((long)entry[0] < -1) continue;  /* free place */
    read_text(entry[2], key, sizeof key);
    if (!has(key, "$font") || !key[5]) continue;
    u32 number = 0;
    for (const char *c = key + 5; *c && number < FONTS; c++) number = *c >= '0' && *c <= '9' ? number * 10 + *c - '0' : FONTS;
    if (number < FONTS) read_text(entry[3], faces[number], sizeof faces[0]);
  }
  return faces[BOLD][0] && faces[REGULAR][0];
}

/* The language whose letters the game's fonts have besides Latin, or 0. */
const char *fonts_language(void) {
  static const struct { char part[8], code[8]; } names[] = {
    {"simplif", "zh-Hans"}, {"traditi", "zh-Hant"}, {"japan", "ja"}, {"korea", "ko"},   /* name of the library */
    {"_sc", "zh-Hans"}, {"_tc", "zh-Hant"}, {"_hk", "zh-Hant"}, {"_jp", "ja"}, {"_ja", "ja"}, {"_kr", "ko"}, {"_ko", "ko"}};
  char library[48];
  u64 root = follow(game_base + MOVIES, 0), list = follow(root, 0x20);
  u32 count = 0, found = 0;
  if (root && game_read(root + 0x1c, &count, 4)) count = 0;
  for (u32 i = 0; i < count && i < 64 && !found; i++) {
    u64 movie = follow(follow(follow(list, 8 * i), 0x1348), 0xc0), states = follow(movie, 0x88);
    u64 map = follow(states, 0x60), fonts = follow(states, 0x58);
    if (!is_kind(map, 0x17) || !is_kind(fonts, 0x14) || !read_faces(map)) continue;
    u64 file = follow(follow(follow(follow(fonts, 0x10), 0), 0), 0x40), name = follow(file, 0x90);
    library[0] = 0;
    if (name && game_read(name, library, sizeof library - 1)) library[0] = 0;
    library[sizeof library - 1] = 0;
    for (char *c = library; *c; c++) if (*c < ' ' || *c > '~') { *c = 0; break; }
    found = 1;
  }
  usable = 0;
  if (!found) {
    loader_log("fonts: the font table of the game was not found");
    return 0;
  }
  for (u32 i = 0; i < FONTS; i++) if (same(faces[i], faces[BOLD]) || same(faces[i], faces[REGULAR])) usable |= 1u << i;
  const char *code = 0;
  for (u32 i = 0; i < sizeof names / sizeof *names && !code; i++)
    if (has(names[i].part[0] == '_' ? faces[BOLD] : library, names[i].part)) code = names[i].code;
  loader_log("fonts: the game uses %s with %s: %s", library, faces[BOLD], code ? code : "Latin letters");
  return code;
}

/* Whether the menu shows a language that needs the letters found last. */
void fonts_replace(int on) { replace = on && usable; }

static void menu_redraw(void) {
  u32 all = 0x1f, count = 0;            /* what the menu itself does after a theme change */
  game_write(REDRAW, &all, 4);
  if (game_read(REDRAWS, &count, 4)) return;
  count += 0x10000;                     /* the menu only compares it with the last one */
  game_write(REDRAWS, &count, 4);
}

/* Every 250 ms from the helper: also a theme chosen in the menu brings its fonts. */
void fonts_poll(void) {
  static u32 before[5] = {FONTS, FONTS, FONTS, FONTS, FONTS};
  static const u8 instead[5] = {BOLD, REGULAR, REGULAR, REGULAR, BOLD};   /* title, footer, options, link, second header */
  struct { u32 magic, version, font[5]; } theme;
  u64 address = settings_mailbox + THEME;
  if (!replace || !settings_mailbox || game_read(address, &theme, sizeof theme) || theme.magic != 0x4d485454) return;
  u32 was[5], changed = 0;
  for (int i = 0; i < 5; i++) {
    u32 font = was[i] = theme.font[i], last = before[i];
    if (font >= FONTS || !(usable >> font & 1)) {
      /* one step from the last font: the user goes through the list, go on in that direction */
      u32 step = last >= FONTS || font >= FONTS ? 0 : font == (last + 1) % FONTS ? 1 : last == (font + 1) % FONTS ? FONTS - 1 : 0;
      if (!step) font = instead[i];
      while (!(usable >> font & 1)) font = (font + step) % FONTS;
      changed = 1;
    }
    before[i] = theme.font[i] = font;
  }
  if (!changed) return;
  if (game_write(address + 8, theme.font, sizeof theme.font)) return;
  menu_redraw();
  loader_log("fonts: theme fonts %u %u %u %u %u have no letters for this language in part, now %u %u %u %u %u", was[0], was[1],
             was[2], was[3], was[4], theme.font[0], theme.font[1], theme.font[2], theme.font[3], theme.font[4]);
}
