/* Built-in menu languages. 0.7.2, Hikaru (i@rua.moe)
 *
 * Replaces the part of the loader that reads /data/leonida/lang/language.json
 * into its buffer; everything after that (parser, checks, table for the menu)
 * is unchanged. The text comes from the first of these that exists:
 *
 *   1. /data/leonida/lang/lang.txt names a language: that one
 *   2. /data/leonida/lang/language.json, unless it is the untouched German file
 *      of the 0.7.1 package (German is built in now, with corrections)
 *   3. the game's language, if its fonts are Japanese, Korean or Chinese
 *   4. German if the console is set to German, otherwise English
 *
 * Languages of 3 are only shown when the game's fonts have their letters, also
 * if lang.txt asks for them (fonts.c); otherwise the menu would be unreadable.
 * A file /data/leonida/lang/<code>.json replaces the built-in text.
 * English is the menu's own: its table has only the title of the main menu and the
 * message after loading, which tell the version of this update (the menu's version
 * and credits stay as they are).
 */
#include "loader.h"

#define FOLDER "/data/leonida/lang/"
#define NO_FILE 2                       /* ENOENT */
#define OLD_GERMAN_SIZE 180927
#define OLD_GERMAN_HASH 0xab9dfe3cu     /* checked by tests/test_languages.py */

HIDDEN const struct language { char code[8]; u32 offset, size; } languages[];   /* languages.S */
HIDDEN const u32 language_count;

static u32 fnv1a(const u8 *data, u64 size) {
  u32 hash = 0x811c9dc5;
  while (size--) hash = (hash ^ *data++) * 0x01000193;
  return hash;
}

static u8 lower(u8 c) { return c >= 'A' && c <= 'Z' ? c + 32 : c == '_' ? '-' : c; }

/* The first word of text is this code (any case, _ or -). */
static int matches(const u8 *text, const char *code) {
  for (; *code; text++, code++) if (lower(*text) != lower(*code)) return 0;
  return *text <= ' ';
}

static int find(const u8 *text) {
  for (u32 i = 0; i < language_count; i++) if (matches(text, languages[i].code)) return i;
  return -1;
}

/* Bytes read, or -errno. */
static long read_file(const char *path, void *out, u64 size) {
  struct file *file = libc_fopen(path, "rb");
  if (!file) return -*libc_errno();
  long got = libc_fread(out, 1, size, file);
  int failed = libc_ferror(file);
  libc_fclose(file);
  return failed ? -5 : got;
}

/* Language asked for in lang.txt, or -1. */
static int from_setting(void) {
  u8 text[32], *word = text;
  long size = read_file(FOLDER "lang.txt", text, sizeof text - 1);
  if (size <= 0) return -1;
  text[size] = 0;
  if (size >= 3 && text[0] == 0xef && text[1] == 0xbb && text[2] == 0xbf) word += 3;   /* UTF-8 mark */
  while (*word && *word <= ' ') word++;
  if (!*word || matches(word, "auto")) return -1;
  int found = find(word);
  if (found < 0) {
    for (u8 *p = word; *p; p++) if (*p < ' ' || *p > '~') { *p = 0; break; }
    loader_log("language: lang.txt says '%s', which is not one of en de ja ko zh-Hans zh-Hant auto", word);
  }
  return found;
}

/* Languages whose letters not every font of the game has. */
static int needs_letters(int index) {
  const u8 *code = (const u8 *)languages[index].code;
  return !matches(code, "en") && !matches(code, "de");
}

/* Language of the console, asked once. lang.txt with a language avoids this. */
static int from_console(void) {
  static int known = -2;
  if (known != -2) return known;
  int (*get)(int, int *) = 0, id = -1, error = -1;
  libc_lock(kernel_lock);
  void *library = sdk_dlopen("libSceSystemService.sprx", 1);
  if (library) get = (int (*)(int, int *))sdk_dlsym(library, "sceSystemServiceParamGetInt");
  libc_unlock(kernel_lock);
  if (get) error = get(1, &id);         /* SCE_SYSTEM_SERVICE_PARAM_ID_LANG */
  if (error) {
    loader_log("language: the console did not tell its language (%s, 0x%x), English",
               get ? "error" : "no function", error);
    return known = find((const u8 *)"en");
  }
  const char *code = id == 0 ? "ja" : id == 4 ? "de" : id == 9 ? "ko" : id == 10 ? "zh-Hant" : id == 11 ? "zh-Hans" : "en";
  loader_log("language: console language %d -> %s", id, code);
  return known = find((const u8 *)code);
}

/* Called once before anything in the game is changed: a system library that does
 * not open must not stop a menu that is already running. */
void language_prepare(void) {
  if (from_setting() < 0) from_console();
}

/* Fills out (at least size bytes) with JSON. Bytes, or -errno; more than size
 * is never returned, exactly size means "file too large" for the caller. */
long language_load(u8 *out, u64 size) {
  char path[] = FOLDER "zh-Hans.json";
  const char *letters = fonts_language();
  int index = from_setting();
  fonts_replace(letters != 0);
  if (index < 0) {
    long got = read_file(FOLDER "language.json", out, size);
    if (got >= 0 && !(got == OLD_GERMAN_SIZE && fnv1a(out, got) == OLD_GERMAN_HASH)) {
      loader_log("language: your own language.json");
      return got;
    }
    if (got < 0 && got != -NO_FILE) loader_log("language: language.json: errno %d", (int)-got);
    index = letters ? find((const u8 *)letters) : from_console();
  }
  if (!needs_letters(index)) {
    fonts_replace(0);
  } else if (!letters || !matches((const u8 *)letters, languages[index].code)) {
    loader_log("language: %s: the game's fonts have no letters for it, so English. Set the game to this language.", languages[index].code);
    fonts_replace(0);
    index = find((const u8 *)"en");
  }
  const struct language *l = &languages[index];
  char *end = path + sizeof FOLDER - 1;
  for (const char *c = l->code; *c; c++) *end++ = *c;
  for (const char *c = ".json"; (*end++ = *c); c++) {}
  long got = read_file(path, out, size);
  if (got >= 0) { loader_log("language: %s from %s", l->code, path); return got; }
  if (got != -NO_FILE) loader_log("language: %s: errno %d", path, (int)-got);
  loader_log("language: %s, built in", l->code);
  if (!l->size || l->size >= size) return -NO_FILE;
  libc_memcpy(out, (const u8 *)languages + l->offset, l->size);
  return l->size;
}
