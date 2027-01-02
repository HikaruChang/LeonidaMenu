/* What the added code uses of LeonidaLoader 2.0 (menu v0.8). The loader holds its
 * program twice, once for each game version; the code here is compiled and linked once
 * for each, with the addresses in build.py. MOVIES, REDRAW and REDRAWS are numbers from
 * there: places in the game and in the menu's image. */
#pragma once
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;
#define HIDDEN extern __attribute__((visibility("hidden")))

/* functions of the loader */
HIDDEN void loader_log(const char *format, ...);
HIDDEN int game_read(u64 address, void *out, u32 size);         /* 0 = ok; kernel or ps5debug */
HIDDEN int kernel_copy(u64 address, void *data, u32 size, int write);       /* 0 = ok */
HIDDEN int proc_write(int pid, u64 address, const void *data, u32 size);    /* 0 = ok */
HIDDEN void *sdk_dlopen(const char *name, int flags);
HIDDEN void *sdk_dlsym(void *library, const char *name);

/* its variables */
HIDDEN int game_pid;
HIDDEN u64 game_base;                   /* added to every address of the game */
HIDDEN int kernel_access;               /* game memory is reached through the kernel */
HIDDEN u8 kernel_lock[];                /* taken around everything that uses it */
HIDDEN u64 settings_mailbox;            /* in the game; 0 = memory not reachable */

/* its imports from libc */
struct file;
HIDDEN struct file *(*const libc_fopen)(const char *, const char *);
HIDDEN u64 (*const libc_fread)(void *, u64, u64, struct file *);
HIDDEN int (*const libc_ferror)(struct file *);
HIDDEN int (*const libc_fclose)(struct file *);
HIDDEN int *(*const libc_errno)(void);
HIDDEN void *(*const libc_memcpy)(void *, const void *, u64);
HIDDEN int (*const libc_lock)(void *);
HIDDEN int (*const libc_unlock)(void *);

/* languages.S: one copy for both programs */
HIDDEN const struct language { char code[8]; u32 offset, size; } languages[];
HIDDEN const u32 language_count;
HIDDEN struct { int asked, console, announced; } shared;

/* fonts.c */
HIDDEN const char *fonts_language(void);
HIDDEN void fonts_replace(int on);
