#include <stdint.h>
#include "io.h"
#include "interrupts.h"
#include "keyboard.h"

static const char normal[58] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
    'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\',
    'z','x','c','v','b','n','m',',','.','/',0,'*',0,' '
};
static const char shifted[58] = {
    0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,
    'A','S','D','F','G','H','J','K','L',':','"','~',0,'|',
    'Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '
};

#define QSIZE 128
static volatile int queue[QSIZE];
static volatile unsigned qhead, qtail;
static int shift, caps, ctrl, alt, ext;

static void push(int k) {
    unsigned n = (qhead + 1) % QSIZE;
    if (n == qtail) return;                    /* full: drop */
    queue[qhead] = k; qhead = n;
}

int kb_getkey(void) {
    if (qtail == qhead) return -1;
    int k = queue[qtail];
    qtail = (qtail + 1) % QSIZE;
    return k;
}

static void on_key(void) {
    uint8_t sc = inb(0x60);
    if (sc == 0xE0) { ext = 1; return; }
    if (ext) {
        ext = 0;
        switch (sc) {
        case 0x48: push(KEY_UP); break;
        case 0x50: push(KEY_DOWN); break;
        case 0x4B: push(KEY_LEFT); break;
        case 0x4D: push(KEY_RIGHT); break;
        case 0x47: push(KEY_HOME); break;
        case 0x4F: push(KEY_END); break;
        case 0x53: push(KEY_DEL); break;
        case 0x49: push(KEY_PGUP); break;
        case 0x51: push(KEY_PGDN); break;
        case 0x5B: push(KEY_START); break;
        case 0x1D: ctrl = 1; break;            /* right Ctrl */
        case 0x9D: ctrl = 0; break;
        default: break;
        }
        return;
    }
    if (sc == 0x2A || sc == 0x36) { shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return; }
    if (sc == 0x1D) { ctrl = 1; return; }
    if (sc == 0x9D) { ctrl = 0; return; }
    if (sc == 0x38) { alt = 1; return; }
    if (sc == 0xB8) { alt = 0; return; }
    if (sc == 0x3A) { caps ^= 1; return; }
    if (sc & 0x80) return;                     /* key release */
    if (alt && sc == 0x0F) { push(KEY_ALT_TAB); return; }
    if (sc == 0x3E) { push(KEY_F4); return; }
    if (sc == 0x44) { push(KEY_F10); return; }
    if (sc < sizeof(normal)) {
        char c = shift ? shifted[sc] : normal[sc];
        if (ctrl) {
            if (c >= 'a' && c <= 'z') push(c - 'a' + 1);
            else if (c >= 'A' && c <= 'Z') push(c - 'A' + 1);
            return;
        }
        if (caps && !shift && c >= 'a' && c <= 'z') c -= 32;
        else if (caps && shift && c >= 'A' && c <= 'Z') c += 32;
        if (c) push(c);
    }
}

void keyboard_init(void) {
    while (inb(0x64) & 1) (void)inb(0x60);     /* drain stale bytes */
    irq_register(1, on_key);
}
