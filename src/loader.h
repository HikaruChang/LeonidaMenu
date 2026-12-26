/* What the added module uses of LeonidaLoader 1.9 (menu v0.7.1). The addresses
 * behind these names are in build.py. */
#pragma once
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;
#define HIDDEN extern __attribute__((visibility("hidden")))

/* functions of the loader */
HIDDEN void loader_log(const char *format, ...);
HIDDEN int proc_read(int pid, u64 address, void *out, u32 size);        /* 0 = ok */
HIDDEN int proc_write(int pid, u64 address, const void *data, u32 size); /* 0 = ok */
HIDDEN int game_read(u64 address, void *out, u32 size);         /* 0 = ok; the helper's way: */
HIDDEN int game_write(u64 address, const void *data, u32 size); /* kernel or ps5debug, takes the lock */
HIDDEN int hook_slot(u64 slot, u64 original, u64 replacement);          /* 0 = ok, logs */
HIDDEN void *sdk_dlopen(const char *name, int flags);
HIDDEN void *sdk_dlsym(void *library, const char *name);

/* its variables */
HIDDEN int game_pid;
HIDDEN u8 kernel_lock[];                /* taken around everything that uses kernel access */
HIDDEN u64 settings_mailbox;            /* in the game; 0 = memory not reachable */

/* its imports from libc */
struct file;
HIDDEN struct file *(*const libc_fopen)(const char *, const char *);
HIDDEN u64 (*const libc_fread)(void *, u64, u64, struct file *);
HIDDEN int (*const libc_ferror)(struct file *);
HIDDEN int (*const libc_fclose)(struct file *);
HIDDEN int *(*const libc_errno)(void);
HIDDEN void *(*const libc_memcpy)(void *, const void *, u64);
HIDDEN int (*const libc_usleep)(u32);
HIDDEN int (*const libc_lock)(void *);
HIDDEN int (*const libc_unlock)(void *);

/* set by the fingerprint check when the game code reads as zeros (FW 14.42) */
HIDDEN u8 code_hidden;

#define MENU 0x9200400000UL             /* the menu's image in the game */

/* fonts.c */
HIDDEN const char *fonts_language(void);
HIDDEN void fonts_replace(int on);
HIDDEN void menu_redraw(void);
