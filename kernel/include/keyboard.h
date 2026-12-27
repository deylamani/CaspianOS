#pragma once
#define KEY_UP    0x100
#define KEY_DOWN  0x101
#define KEY_LEFT  0x102
#define KEY_RIGHT 0x103
#define KEY_HOME  0x104
#define KEY_END   0x105
#define KEY_DEL   0x106
#define KEY_PGUP  0x107
#define KEY_PGDN  0x108
#define KEY_START 0x109
#define KEY_F4    0x10C
#define KEY_F10   0x10A
#define KEY_ALT_TAB 0x10B
/* Ctrl+letter arrives as 1..26 (Ctrl+A = 1 ... Ctrl+Z = 26) */
void keyboard_init(void);
int  kb_getkey(void);      /* next key (ASCII, Ctrl code or KEY_*), or -1 if none */
