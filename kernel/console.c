#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "limine.h"
#include "console.h"
#include "serial.h"
#include "kstring.h"
#include "font8x8.h"

#define SCALE  2
#define CW     (8 * SCALE)
#define CH     (8 * SCALE)
#define MARGIN 16

static uint8_t *fbmem;
static uint64_t fw, fh, fp;
static int cols, rows, cx, cy;
/* optional clip rectangle applied to every drawing primitive */
static int clip_on, cl_x, cl_y, cl_x1, cl_y1;
static int cursor_on = 1;
static uint32_t fg = COL_FG, bg = 0x0B1F3A;
static void (*putc_sink)(char) = 0;
static inline uint8_t *drawmem(void);
void console_set_putc_sink(void (*fn)(char)) { putc_sink = fn; }

typedef uint64_t __attribute__((may_alias, aligned(1))) u64u_t;

static inline void fill_span(uint32_t *p, int n, uint32_t c) {
    c &= 0xFFFFFF;
    uint64_t v = (uint64_t)c | ((uint64_t)c << 32);
    if (n >= 2 && (((uintptr_t)p) & 4u)) { *p++ = c; n--; }
    while (n >= 4) { *(u64u_t *)p = v; *(u64u_t *)(p + 2) = v; p += 4; n -= 4; }
    if (n >= 2) { *(u64u_t *)p = v; p += 2; n -= 2; }
    if (n) *p = c;
}

static inline void blend_span(uint32_t *p, int n, uint32_t c, int alpha) {
    if (alpha <= 0) return;
    c &= 0xFFFFFF;
    if (alpha >= 255) { fill_span(p, n, c); return; }
    uint32_t sr = (c >> 16) & 255, sg = (c >> 8) & 255, sb = c & 255;
    uint32_t ia = (uint32_t)(255 - alpha), a = (uint32_t)alpha;
    for (int i = 0; i < n; i++) {
        uint32_t d = p[i];
        uint32_t rb = sr * a + ((d >> 16) & 255) * ia;
        uint32_t gb = sg * a + ((d >> 8) & 255) * ia;
        uint32_t bb = sb * a + (d & 255) * ia;
        uint32_t r = (rb + 1 + (rb >> 8)) >> 8;
        uint32_t g = (gb + 1 + (gb >> 8)) >> 8;
        uint32_t b = (bb + 1 + (bb >> 8)) >> 8;
        p[i] = (r << 16) | (g << 8) | b;
    }
}

static void fillrect(uint64_t x, uint64_t y, uint64_t w, uint64_t h, uint32_t c) {
    uint8_t *dm = drawmem();
    for (uint64_t j = 0; j < h; j++) {
        uint32_t *p = (uint32_t *)(dm + (y + j) * fp) + x;
        fill_span(p, (int)w, c);
    }
}

static void draw_char(char c, int col, int row) {
    if (c < 32 || c > 126) c = '?';
    const uint8_t *g = font8x8[c - 32];
    uint8_t *dm = drawmem();
    for (int gy = 0; gy < 8; gy++)
        for (int sy = 0; sy < SCALE; sy++) {
            uint32_t *p = (uint32_t *)(dm + (uint64_t)(MARGIN + row * CH + gy * SCALE + sy) * fp) + MARGIN + col * CW;
            for (int gx = 0; gx < 8; gx++) {
                uint32_t px = ((g[gy] >> gx) & 1) ? fg : bg;
                for (int sx = 0; sx < SCALE; sx++) p[gx * SCALE + sx] = px;
            }
        }
}

static void cursor_draw(void)  { if (cursor_on && cx < cols) draw_char('_', cx, cy); }
static void cursor_erase(void) { if (cursor_on && cx < cols) draw_char(' ', cx, cy); }

void console_clear(void) {
    if (!fbmem) return;
    fillrect(0, 0, fw, fh, bg);
    cx = cy = 0;
    cursor_draw();
}

void console_init(struct limine_framebuffer *fb) {
    fbmem = (uint8_t *)fb->address; fw = fb->width; fh = fb->height; fp = fb->pitch;
    cols = (int)((fw - 2 * MARGIN) / CW);
    rows = (int)((fh - 2 * MARGIN) / CH);
    console_clear();
}

void console_set_colors(uint32_t f, uint32_t b) { fg = f; bg = b; }
void console_set_fg(uint32_t f) { fg = f; }
uint32_t console_get_fg(void) { return fg; }
uint32_t console_get_bg(void){return bg;}
void console_pixels(uint64_t *w, uint64_t *h) { *w = fw; *h = fh; }
void console_dims(int *c, int *r) { *c = cols; *r = rows; }
void console_get_pos(int *col, int *row) { *col = cx; *row = cy; }
void console_set_pos(int col, int row) {
    if (col < 0) col = 0;
    if (col >= cols) col = cols - 1;
    if (row < 0) row = 0;
    if (row >= rows) row = rows - 1;
    cx = col; cy = row;
    cursor_erase();
    cursor_draw();
}

void console_cursor(int on) {
    if (!fbmem) return;
    if (!on) { cursor_erase(); cursor_on = 0; }
    else { cursor_on = 1; cursor_draw(); }
}

void console_cell(int col, int row, char c, uint32_t f, uint32_t b) {
    if (!fbmem || col < 0 || row < 0 || col >= cols || row >= rows) return;
    uint32_t of = fg, ob = bg;
    fg = f; bg = b;
    draw_char(c, col, row);
    fg = of; bg = ob;
}

static void scroll(void) {
    uint8_t *dm = drawmem();
    uint64_t lines = (uint64_t)(rows - 1) * CH;
    for (uint64_t y = 0; y < lines; y++)
        memmove(dm + (MARGIN + y) * fp, dm + (MARGIN + y + CH) * fp, fp);
    fillrect(0, MARGIN + (uint64_t)(rows - 1) * CH, fw, CH, bg);
}

static void newline(void) {
    cx = 0;
    if (++cy >= rows) { scroll(); cy = rows - 1; }
}

static void put_raw(char c) {
    if (c == '\n') { newline(); return; }
    if (c == '\r') { cx = 0; return; }
    if (c == '\b') {
        if (cx == 0) { if (cy == 0) return; cy--; cx = cols; }   /* step back over a wrapped line */
        cx--; draw_char(' ', cx, cy);
        return;
    }
    if (c == '\t') { do put_raw(' '); while (cx % 4); return; }
    if (cx >= cols) newline();
    draw_char(c, cx, cy);
    cx++;
}

void console_putc(char c) {
    if (putc_sink) { putc_sink(c); return; }
    if (!fbmem) return;
    cursor_erase();
    put_raw(c);
    cursor_draw();
}

void console_tag(int ok) {
    uint32_t old = fg;
    kprintf("[");
    fg = ok ? COL_GOOD : COL_BAD;
    kprintf(ok ? " OK " : "FAIL");
    fg = old;
    kprintf("] ");
}

static void emit(char c) {
    char s[2] = { c, 0 };
    serial_puts(s);
    console_putc(c);
}

static void emit_num(unsigned long long v, unsigned base, int width, char pad, int neg) {
    char buf[24]; int n = 0;
    if (!v) buf[n++] = '0';
    while (v) { buf[n++] = "0123456789abcdef"[v % base]; v /= base; }
    int len = n + neg;
    while (len < width) { emit(pad); len++; }
    if (neg) emit('-');
    while (n) emit(buf[--n]);
}

void kprintf(const char *f, ...) {
    va_list ap; va_start(ap, f);
    for (; *f; f++) {
        if (*f != '%') { emit(*f); continue; }
        f++;
        char pad = ' '; int width = 0, lng = 0;
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') { width = width * 10 + (*f - '0'); f++; }
        while (*f == 'l') { lng++; f++; }
        switch (*f) {
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)"; while (*s) emit(*s++); break; }
        case 'c': emit((char)va_arg(ap, int)); break;
        case 'd': { long long v = lng ? va_arg(ap, long long) : va_arg(ap, int);
                    int neg = v < 0; emit_num(neg ? (unsigned long long)-v : (unsigned long long)v, 10, width, pad, neg); break; }
        case 'u': { unsigned long long v = lng ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned int);
                    emit_num(v, 10, width, pad, 0); break; }
        case 'x': { unsigned long long v = lng ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned int);
                    emit_num(v, 16, width, pad, 0); break; }
        case '%': emit('%'); break;
        default: break;
        }
    }
    va_end(ap);
}

#include "heap.h"
#include "io.h"
#include "pmm.h"
static uint8_t *bb;
static int have_bb;
static uint8_t *shadow;   /* RAM copy of what is on screen now */

/* Copy one row span to video memory, skipping pixels that are already there.
   Video memory is slow to write (very slow in VirtualBox), RAM is not.
   rep movsl moves 4 bytes at a time instead of 1. */
static void present_row(size_t off, int w) {
    const uint32_t *src = (const uint32_t *)(bb + off);
    if (shadow) {
        uint32_t *old = (uint32_t *)(shadow + off);
        int a = 0, b = w;
        while (a < b && src[a] == old[a]) a++;
        while (b > a && src[b - 1] == old[b - 1]) b--;
        if (a == b) return;
        off += (size_t)a * 4; src += a; w = b - a;
        memcpy(shadow + off, src, (size_t)w * 4);
    }
    void *d = fbmem + off;
    size_t n = (size_t)w;
    __asm__ volatile("rep movsl" : "+D"(d), "+S"(src), "+c"(n) : : "memory");
}

static inline uint8_t *drawmem(void) { return have_bb ? bb : fbmem; }

void console_backbuffer(void) {
    if (have_bb) return;
    size_t bytes = (size_t)fp * fh;   /* rows are pitch bytes apart */
    size_t pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t phys = pmm_alloc_pages(pages);
    if (!phys) return;
    bb = (uint8_t *)phys_to_virt(phys);
    if (!bb) return;
    memcpy(bb, fbmem, bytes);
    have_bb = 1;

    size_t full = (size_t)fp * fh;
    uint64_t sphys = pmm_alloc_pages((full + PAGE_SIZE - 1) / PAGE_SIZE);
    if (!sphys) return;           /* still works, just copies everything */
    shadow = (uint8_t *)phys_to_virt(sphys);
    if (shadow) memset(shadow, 0xFF, full);   /* first present copies all */
}

static int present_clip(int *x, int *y, int *w, int *h) {
    int64_t x0 = *x, y0 = *y, x1 = x0 + *w, y1 = y0 + *h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int64_t)fw) x1 = (int64_t)fw;
    if (y1 > (int64_t)fh) y1 = (int64_t)fh;
    if (x1 <= x0 || y1 <= y0) return 0;
    *x = (int)x0; *y = (int)y0;
    *w = (int)(x1 - x0); *h = (int)(y1 - y0);
    return 1;
}

static void present_clipped(int x, int y, int w, int h) {
    for (int j = 0; j < h; j++)
        present_row((size_t)(y + j) * fp + (size_t)x * 4, w);
}

void console_present(int x, int y, int w, int h) {
    if (!have_bb || !present_clip(&x, &y, &w, &h)) return;
    present_clipped(x, y, w, h);
}

void console_present_batch(const console_rect_t *rects, int count) {
    if (!have_bb || !rects || count <= 0) return;
    console_rect_t merged[8];
    int n = 0;
    for (int i = 0; i < count; i++) {
        int x = rects[i].x, y = rects[i].y, w = rects[i].w, h = rects[i].h;
        if (!present_clip(&x, &y, &w, &h)) continue;
        console_rect_t next = { x, y, w, h };
        int joined;
        do {
            joined = 0;
            for (int j = 0; j < n; j++) {
                int x2 = merged[j].x + merged[j].w;
                int y2 = merged[j].y + merged[j].h;
                int nx2 = next.x + next.w;
                int ny2 = next.y + next.h;
                if (next.x <= x2 && merged[j].x <= nx2 &&
                    next.y <= y2 && merged[j].y <= ny2) {
                    int x0 = next.x < merged[j].x ? next.x : merged[j].x;
                    int y0 = next.y < merged[j].y ? next.y : merged[j].y;
                    int x1 = nx2 > x2 ? nx2 : x2;
                    int y1 = ny2 > y2 ? ny2 : y2;
                    next.x = x0; next.y = y0; next.w = x1 - x0; next.h = y1 - y0;
                    merged[j] = merged[--n];
                    joined = 1;
                    break;
                }
            }
        } while (joined);
        if (n < (int)(sizeof(merged) / sizeof(merged[0]))) merged[n++] = next;
        else present_clipped(next.x, next.y, next.w, next.h);
    }
    for (int i = 0; i < n; i++)
        present_clipped(merged[i].x, merged[i].y, merged[i].w, merged[i].h);
}
void console_present_all(void) { console_present(0, 0, (int)fw, (int)fh); }

void console_fb(uint8_t **mem, uint64_t *w, uint64_t *h, uint64_t *pitch) {
    if (mem) *mem = fbmem;
    if (w) *w = fw;
    if (h) *h = fh;
    if (pitch) *pitch = fp;
}

/* intersect a rectangle with the physical screen and the active clip rect */
static int rect_clip(int *x, int *y, int *w, int *h) {
    if (!fbmem) return 0;
    int x0 = *x, y0 = *y, x1 = *x + *w, y1 = *y + *h;
    int bx0 = 0, by0 = 0, bx1 = (int)fw, by1 = (int)fh;
    if (clip_on) { bx0 = cl_x; by0 = cl_y; bx1 = cl_x1; by1 = cl_y1; }
    if (x0 < bx0) x0 = bx0;
    if (y0 < by0) y0 = by0;
    if (x1 > bx1) x1 = bx1;
    if (y1 > by1) y1 = by1;
    if (x1 <= x0 || y1 <= y0) return 0;
    *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0;
    return 1;
}

void console_rect(int x, int y, int w, int h, uint32_t color) {
    if (!fbmem) return;
    if (!rect_clip(&x, &y, &w, &h)) return;
    uint8_t *dm = drawmem();
    if (w == (int)fw && fp == (uint64_t)fw * 4u) {
        fill_span((uint32_t *)(dm + (size_t)y * fp), w * h, color);
        return;
    }
    for (int j = 0; j < h; j++) {
        uint32_t *p = (uint32_t *)(dm + (size_t)(y + j) * fp) + x;
        fill_span(p, w, color);
    }
}

void console_glyph(int px, int py, char ch, uint32_t f, uint32_t b, int sc) {
    if (!fbmem) return;
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = font8x8[ch - 32];
    uint8_t *dm = drawmem();
    int bx0 = 0, by0 = 0, bx1 = (int)fw, by1 = (int)fh;
    if (clip_on) { bx0 = cl_x; by0 = cl_y; bx1 = cl_x1; by1 = cl_y1; }
    for (int gy = 0; gy < 8; gy++)
        for (int sy = 0; sy < sc; sy++) {
            int yy = py + gy * sc + sy;
            if (yy < by0 || yy >= by1) continue;
            uint32_t *p = (uint32_t *)(dm + (size_t)yy * fp);
            for (int gx = 0; gx < 8; gx++) {
                uint32_t col = ((g[gy] >> gx) & 1) ? f : b;
                for (int sx = 0; sx < sc; sx++) {
                    int xx = px + gx * sc + sx;
                    if (xx >= bx0 && xx < bx1) p[xx] = col;
                }
            }
        }
}

void console_text(int px, int py, const char *s, uint32_t f, uint32_t b, int sc) {
    while (*s) { console_glyph(px, py, *s++, f, b, sc); px += 8 * sc; }
}

static inline uint32_t aa_blend(uint32_t a, uint32_t b) {
    uint32_t ar=(a>>16)&255, ag=(a>>8)&255, ab=a&255;
    uint32_t br=(b>>16)&255, bg2=(b>>8)&255, bb=b&255;
    return (((ar+br)/2)<<16) | (((ag+bg2)/2)<<8) | ((ab+bb)/2);
}
void console_glyph_aa(int px,int py,char ch,uint32_t f,uint32_t b,int sc){
    if(!fbmem) return;
    if(ch<32||ch>126) ch='?';
    const uint8_t *g = font8x8[ch-32];
    uint8_t *dm = drawmem();
    for(int gy=0;gy<8;gy++){
        for(int gx=0;gx<8;gx++){
            int on=(g[gy]>>gx)&1;
            uint32_t col;
            if(on) col=f;
            else {
                int near=0;
                if(gx>0 && ((g[gy]>>(gx-1))&1)) near=1;
                if(gx<7 && ((g[gy]>>(gx+1))&1)) near=1;
                if(gy>0 && ((g[gy-1]>>gx)&1)) near=1;
                if(gy<7 && ((g[gy+1]>>gx)&1)) near=1;
                col = near ? aa_blend(f,b) : b;
            }
            for(int sy=0;sy<sc;sy++){
                int yy=py+gy*sc+sy; if(yy<0||yy>=(int)fh) continue;
                uint32_t *pp=(uint32_t*)(dm+(size_t)yy*fp);
                for(int sx=0;sx<sc;sx++){
                    int xx=px+gx*sc+sx; if(xx>=0&&xx<(int)fw) pp[xx]=col;
                }
            }
        }
    }
}
void console_text_aa(int px,int py,const char *s,uint32_t f,uint32_t b,int sc){
    while(*s){ console_glyph_aa(px,py,*s++,f,b,sc); px+=8*sc; }
}

static uint8_t cmos_read_c(uint8_t reg) { outb(0x70, reg); return inb(0x71); }
void console_read_clock(char *out) {
    int regb = cmos_read_c(0x0B);
    int bin = (regb & 0x04) != 0;
    int h24 = (regb & 0x02) != 0;
    uint8_t rs = cmos_read_c(0x00), rm = cmos_read_c(0x02), rh = cmos_read_c(0x04);
    int pm = 0;
    if (!h24 && (rh & 0x80)) pm = 1;
    rh &= 0x7F;
    int sec, min, hr;
    if (bin) { sec = rs; min = rm; hr = rh; }
    else {
        sec = (rs >> 4) * 10 + (rs & 0x0F);
        min = (rm >> 4) * 10 + (rm & 0x0F);
        hr  = (rh >> 4) * 10 + (rh & 0x0F);
    }
    if (!h24) { hr %= 12; if (pm) hr += 12; }
    if (sec < 0) sec = 0;
    if (sec > 59) sec = 59;
    if (min < 0) min = 0;
    if (min > 59) min = 59;
    if (hr < 0) hr = 0;
    if (hr > 23) hr = 23;
    out[0] = '0' + hr / 10; out[1] = '0' + hr % 10; out[2] = ':';
    out[3] = '0' + min / 10; out[4] = '0' + min % 10; out[5] = ':';
    out[6] = '0' + sec / 10; out[7] = '0' + sec % 10; out[8] = 0;
}

void console_text_clip(int px, int py, const char *s, uint32_t f, uint32_t b, int sc, int maxpx) {
    if (!fbmem || maxpx <= 0) return;
    int cw = 8 * sc, n = 0;
    while (s[n] && (n + 1) * cw <= maxpx) n++;
    for (int i = 0; i < n; i++) {
        char ch = s[i];
        if (s[n] && i == n - 1) ch = '.';
        console_glyph(px + i * cw, py, ch, f, b, sc);
    }
}
static uint8_t cmos_r(uint8_t reg) { outb(0x70, reg); return inb(0x71); }
static void cmos_w(uint8_t reg, uint8_t v) { outb(0x70, reg); outb(0x71, v); }
static int cmos_bin(void) { return (cmos_r(0x0B) & 0x04) != 0; }
static int rtc_val(uint8_t reg, int bin) {
    uint8_t v = cmos_r(reg);
    if (bin) return v;
    return (v >> 4) * 10 + (v & 0x0F);
}
static uint8_t to_bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

void console_read_date(char *out) {
    int bin = cmos_bin();
    int d = rtc_val(0x07, bin), mo = rtc_val(0x08, bin), y = rtc_val(0x09, bin);
    int c = rtc_val(0x32, bin);
    if (c < 19 || c > 21) c = 20;
    int yr = c * 100 + y;
    out[0] = '0' + (yr / 1000) % 10; out[1] = '0' + (yr / 100) % 10;
    out[2] = '0' + (yr / 10) % 10; out[3] = '0' + yr % 10;
    out[4] = '-';
    out[5] = '0' + mo / 10; out[6] = '0' + mo % 10;
    out[7] = '-';
    out[8] = '0' + d / 10; out[9] = '0' + d % 10;
    out[10] = 0;
}

void console_set_clock(int hh, int mm, int ss) {
    if (hh < 0) hh = 0;
    if (hh > 23) hh = 23;
    if (mm < 0) mm = 0;
    if (mm > 59) mm = 59;
    if (ss < 0) ss = 0;
    if (ss > 59) ss = 59;
    while (cmos_r(0x0A) & 0x80) { }
    uint8_t rb = cmos_r(0x0B);
    if (!(rb & 0x02)) { rb |= 0x02; cmos_w(0x0B, rb); }
    int bin = (rb & 0x04) != 0;
    cmos_w(0x00, bin ? (uint8_t)ss : to_bcd(ss));
    cmos_w(0x02, bin ? (uint8_t)mm : to_bcd(mm));
    cmos_w(0x04, bin ? (uint8_t)hh : to_bcd(hh));
}

static int fit_scale(int len, int w, int h, int max_scale) {
    int sc = max_scale;
    if (sc < 1) sc = 1;
    while (sc > 1 && (len * 8 * sc > w || 8 * sc > h)) sc--;
    return sc;
}
void console_text_fit(int x, int y, int w, int h, const char *s, uint32_t f, uint32_t b, int max_scale) {
    if (!fbmem || w <= 0 || h <= 0) return;
    int len = 0; while (s[len]) len++;
    if (len == 0) return;
    int sc = fit_scale(len, w, h, max_scale);
    int cw = 8 * sc, chh = 8 * sc;
    int n = len;
    if (n * cw > w) n = w / cw;
    if (n <= 0) return;
    int total = n * cw;
    int tx = x + (w - total) / 2;
    int ty = y + (h - chh) / 2;
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (n < len && i == n - 1) c = '.';
        console_glyph(tx + i * cw, ty, c, f, b, sc);
    }
}
void console_text_fit_l(int x, int y, int w, int h, const char *s, uint32_t f, uint32_t b, int max_scale) {
    if (!fbmem || w <= 0 || h <= 0) return;
    int len = 0; while (s[len]) len++;
    if (len == 0) return;
    int sc = fit_scale(len, w, h, max_scale);
    int cw = 8 * sc, chh = 8 * sc;
    int n = len;
    if (n * cw > w) n = w / cw;
    if (n <= 0) return;
    int ty = y + (h - chh) / 2;
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (n < len && i == n - 1) c = '.';
        console_glyph(x + i * cw, ty, c, f, b, sc);
    }
}

/* ================================================================== */
/* Graphics toolkit: alpha blending, anti-aliased shapes, soft text    */
/* ================================================================== */

int console_width(void) { return (int)fw; }
int console_height(void) { return (int)fh; }
int console_stride(void) { return (int)(fp / 4); }
uint32_t *console_draw_surface(void) { return (uint32_t *)drawmem(); }

static inline uint32_t *surf(void) { return (uint32_t *)drawmem(); }
static inline int sstride(void) { return (int)(fp / 4); }

void console_blit_full(const uint32_t *src, int src_stride_px) {
    if (!fbmem || !src) return;
    uint8_t *dm = drawmem();
    if (src_stride_px == (int)fw && fp == (uint64_t)fw * 4u) {
        memcpy(dm, src, (size_t)fh * fp);
        return;
    }
    for (uint64_t y = 0; y < fh; y++)
        memcpy(dm + y * fp, src + y * (uint64_t)src_stride_px, (size_t)fw * 4);
}

void console_blit_region(const uint32_t *src, int src_stride_px, int x, int y, int w, int h) {
    if (!fbmem || !src || w <= 0 || h <= 0) return;
    int ox = x, oy = y;
    if (!rect_clip(&x, &y, &w, &h)) return;
    int sx = x - ox, sy = y - oy;
    uint8_t *dm = drawmem();
    for (int j = 0; j < h; j++) {
        uint32_t *d = (uint32_t *)(dm + (size_t)(y + j) * fp) + x;
        const uint32_t *s = src + (size_t)(sy + j) * src_stride_px + sx;
        memcpy(d, s, (size_t)w * sizeof(uint32_t));
    }
}

void console_set_clip(int x, int y, int w, int h) {
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)fw) x1 = (int)fw;
    if (y1 > (int)fh) y1 = (int)fh;
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    clip_on = 1; cl_x = x0; cl_y = y0; cl_x1 = x1; cl_y1 = y1;
}
void console_reset_clip(void) { clip_on = 0; }
void console_get_clip(int *x, int *y, int *w, int *h) {
    if (x) *x = clip_on ? cl_x : 0;
    if (y) *y = clip_on ? cl_y : 0;
    if (w) *w = clip_on ? cl_x1 - cl_x : (int)fw;
    if (h) *h = clip_on ? cl_y1 - cl_y : (int)fh;
}

static inline uint32_t blend_px(uint32_t dst, uint32_t src, int a) {
    if (a <= 0) return dst;
    if (a >= 255) return src & 0xFFFFFF;
    uint32_t ia = (uint32_t)(255 - a);
    uint32_t rb = ((src >> 16) & 255) * (uint32_t)a + ((dst >> 16) & 255) * ia;
    uint32_t gb = ((src >> 8) & 255) * (uint32_t)a + ((dst >> 8) & 255) * ia;
    uint32_t bb = (src & 255) * (uint32_t)a + (dst & 255) * ia;
    uint32_t r = (rb + 1 + (rb >> 8)) >> 8;
    uint32_t g = (gb + 1 + (gb >> 8)) >> 8;
    uint32_t b = (bb + 1 + (bb >> 8)) >> 8;
    return (r << 16) | (g << 8) | b;
}
uint32_t console_blend(uint32_t dst, uint32_t src, int alpha) { return blend_px(dst, src, alpha); }

static inline uint32_t lerp_rgb(uint32_t a, uint32_t b, int t) {
    if (t <= 0) return a;
    if (t >= 255) return b;
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bgc = (b >> 8) & 255, bb = b & 255;
    int r = ar + ((br - ar) * t) / 255;
    int g = ag + ((bgc - ag) * t) / 255;
    int bl = ab + ((bb - ab) * t) / 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

static uint32_t isqrt64(uint64_t n) {
    uint64_t res = 0, bit = 1ULL << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= res + bit) { n -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return (uint32_t)res;
}

void console_rect_alpha(int x, int y, int w, int h, uint32_t color, int alpha) {
    if (!fbmem || w <= 0 || h <= 0) return;
    if (alpha <= 0) return;
    if (!rect_clip(&x, &y, &w, &h)) return;
    if (alpha >= 255) { console_rect(x, y, w, h, color); return; }
    uint32_t *s = surf(); int st = sstride();
    if (w == (int)fw && st == (int)fw) {
        blend_span(s + (size_t)y * st, w * h, color, alpha);
        return;
    }
    for (int j = 0; j < h; j++) {
        uint32_t *row = s + (size_t)(y + j) * st;
        blend_span(row + x, w, color, alpha);
    }
}

/* anti-aliased coverage (0..255) of an axis-aligned rounded rectangle at a pixel center */
static int rrect_cov(int px, int py, int x, int y, int w, int h, int r) {
    if (r < 0) r = 0;
    int mr = (w < h ? w : h) / 2;
    if (r > mr) r = mr;
    int cx2 = 2 * x + w, cy2 = 2 * y + h;
    int ax = 2 * px + 1 - cx2; if (ax < 0) ax = -ax;
    int ay = 2 * py + 1 - cy2; if (ay < 0) ay = -ay;
    int hx = w - 2 * r, hy = h - 2 * r;
    int dx = ax - hx; if (dx < 0) dx = 0;
    int dy = ay - hy; if (dy < 0) dy = 0;
    if (dx == 0 && dy == 0) return 255;
    uint64_t d2 = (uint64_t)dx * dx + (uint64_t)dy * dy;
    uint32_t d = isqrt64(d2 << 16);           /* 256 * distance (doubled units) */
    int lim = (2 * r + 1) * 256;
    int a = (lim - (int)d) / 2;
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return a;
}

static void round_paint_impl(int x, int y, int w, int h, int r,
                             uint32_t ctop, uint32_t cbot, int alpha) {
    if (!fbmem || w <= 0 || h <= 0) return;
    int ix = x, iy = y, iw = w, ih = h;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    int ix1 = ix + iw, iy1 = iy + ih;
    if (r < 0) r = 0;
    int mr = (w < h ? w : h) / 2;
    if (r > mr) r = mr;
    int grad = (ctop != cbot);
    uint32_t *s = surf(); int st = sstride();
    for (int py = iy; py < iy1; py++) {
        int j = py - y;
        uint32_t col = ctop;
        if (grad) col = lerp_rgb(ctop, cbot, (h > 1) ? (j * 255) / (h - 1) : 0);
        uint32_t *row = s + (size_t)py * st;
        int corner_row = (r > 0) && (j < r || j >= h - r);
        if (!corner_row) {
            if (alpha >= 255) fill_span(row + ix, iw, col);
            else blend_span(row + ix, iw, col, alpha);
            continue;
        }
        int mid0 = x + r, mid1 = x + w - r;
        int l_end = ix1 < mid0 ? ix1 : mid0;
        int m0 = ix > mid0 ? ix : mid0;
        int m1 = ix1 < mid1 ? ix1 : mid1;
        int r_start = ix > mid1 ? ix : mid1;
        for (int px = ix; px < l_end; px++) {
            int c = rrect_cov(px, py, x, y, w, h, r);
            if (c <= 0) continue;
            int a = (alpha >= 255) ? c : (c * alpha + 127) / 255;
            if (a >= 255) row[px] = col; else if (a > 0) row[px] = blend_px(row[px], col, a);
        }
        if (m1 > m0) {
            if (alpha >= 255) fill_span(row + m0, m1 - m0, col);
            else blend_span(row + m0, m1 - m0, col, alpha);
        }
        for (int px = r_start; px < ix1; px++) {
            int c = rrect_cov(px, py, x, y, w, h, r);
            if (c <= 0) continue;
            int a = (alpha >= 255) ? c : (c * alpha + 127) / 255;
            if (a >= 255) row[px] = col; else if (a > 0) row[px] = blend_px(row[px], col, a);
        }
    }
}

int console_round_cov(int px, int py, int x, int y, int w, int h, int r) {
    return rrect_cov(px, py, x, y, w, h, r);
}

void console_blit_round(int dx, int dy, int w, int h, int r, const uint32_t *src, int src_stride) {
    if (!fbmem || !src || w <= 0 || h <= 0) return;
    int ix = dx, iy = dy, iw = w, ih = h;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    uint32_t *s = surf(); int st = sstride();
    for (int py = iy; py < iy + ih; py++) {
        int sy = py - dy;
        uint32_t *row = s + (size_t)py * st;
        const uint32_t *srow = src + (size_t)sy * src_stride;
        for (int px = ix; px < ix + iw; px++) {
            int c = rrect_cov(px, py, dx, dy, w, h, r);
            if (c <= 0) continue;
            uint32_t col = srow[px - dx] & 0xFFFFFF;
            if (c >= 255) row[px] = col;
            else row[px] = blend_px(row[px], col, c);
        }
    }
}

void console_blit_scaled_round(int dx, int dy, int w, int h, int r,
                               const uint32_t *src, int src_w, int src_h) {
    if (!fbmem || !src || w <= 0 || h <= 0 || src_w <= 0 || src_h <= 0) return;
    int ix = dx, iy = dy, iw = w, ih = h;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    uint32_t *s = surf(); int st = sstride();
    for (int py = iy; py < iy + ih; py++) {
        int sy = (py - dy) * src_h / h;
        uint32_t *row = s + (size_t)py * st;
        const uint32_t *srow = src + (size_t)sy * src_w;
        for (int px = ix; px < ix + iw; px++) {
            int c = rrect_cov(px, py, dx, dy, w, h, r);
            if (c <= 0) continue;
            uint32_t col = srow[(px - dx) * src_w / w] & 0xFFFFFF;
            if (c >= 255) row[px] = col;
            else row[px] = blend_px(row[px], col, c);
        }
    }
}

void console_round(int x, int y, int w, int h, int r, uint32_t color) {
    round_paint_impl(x, y, w, h, r, color, color, 255);
}
void console_round_alpha(int x, int y, int w, int h, int r, uint32_t color, int alpha) {
    round_paint_impl(x, y, w, h, r, color, color, alpha);
}
void console_round_grad(int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom) {
    round_paint_impl(x, y, w, h, r, top, bottom, 255);
}
void console_round_grad_alpha(int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom, int alpha) {
    round_paint_impl(x, y, w, h, r, top, bottom, alpha);
}

void console_round_border(int x, int y, int w, int h, int r, int t, uint32_t color, int alpha) {
    if (!fbmem || w <= 0 || h <= 0 || t <= 0 || alpha <= 0) return;
    int ix = x, iy = y, iw = w, ih = h;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    int ix1 = ix + iw, iy1 = iy + ih;
    if (r < 0) r = 0;
    int mr = (w < h ? w : h) / 2;
    if (r > mr) r = mr;
    if (t > w / 2) t = w / 2;
    if (t > h / 2) t = h / 2;
    if (t <= 0) return;
    int band = r + t;
    int have_inner = (w - 2 * t > 0 && h - 2 * t > 0);
    int ir = r > t ? r - t : 0;
    uint32_t *s = surf(); int st = sstride();
    for (int py = iy; py < iy1; py++) {
        int j = py - y;
        int fullrow = (j < band) || (j >= h - band);
        uint32_t *row = s + (size_t)py * st;
        int l1 = ix1, r0 = ix1;
        if (!fullrow) {
            l1 = x + band; if (l1 > ix1) l1 = ix1;
            r0 = x + w - band; if (r0 < ix) r0 = ix;
            if (l1 >= r0) { l1 = ix1; r0 = ix1; }
        }
        int spans[2][2]; int ns = 0;
        spans[ns][0] = ix; spans[ns][1] = l1; ns++;
        if (!fullrow && r0 < ix1) { spans[ns][0] = r0; spans[ns][1] = ix1; ns++; }
        for (int sp = 0; sp < ns; sp++) {
            int a0 = spans[sp][0], a1 = spans[sp][1];
            if (a0 < ix) a0 = ix;
            if (a1 > ix1) a1 = ix1;
            for (int px = a0; px < a1; px++) {
                int co = rrect_cov(px, py, x, y, w, h, r);
                if (co <= 0) continue;
                int ci = have_inner ? rrect_cov(px, py, x + t, y + t, w - 2 * t, h - 2 * t, ir) : 0;
                if (ci >= co) continue;
                int ring = co - (co * ci + 127) / 255;
                if (ring <= 0) continue;
                int a = (alpha >= 255) ? ring : (ring * alpha + 127) / 255;
                if (a > 0) row[px] = blend_px(row[px], color, a);
            }
        }
    }
}

static void shadow_lut_build(uint8_t *lut, int blur, int strength) {
    if (strength > 255) strength = 255;
    int denom = blur + 1;
    int den2 = denom * denom;
    lut[0] = 0;
    for (int d = 1; d <= blur; d++) {
        int f = denom - d;
        int a = strength * f * f / den2;
        lut[d] = (uint8_t)(a > 255 ? 255 : a);
    }
}

static inline void shadow_corner_strip(uint32_t *row, int px0, int px1,
                                       int py, int cx, int cy, int r,
                                       int blur, const uint8_t *lut) {
    if (px1 <= px0) return;
    int dy2 = 2 * py + 1 - 2 * cy;
    uint64_t dy2sq = (uint64_t)(int64_t)(dy2 * dy2);
    int rq8 = r * 256;
    for (int px = px0; px < px1; px++) {
        int dx2 = 2 * px + 1 - 2 * cx;
        uint64_t d2 = (uint64_t)(int64_t)(dx2 * dx2) + dy2sq;
        int real_q8 = (int)(isqrt64(d2 << 16) >> 1);
        int sdf = real_q8 - rq8;
        if (sdf <= 0) continue;
        int d = (sdf + 128) >> 8;
        if (d < 1) d = 1;
        if (d > blur) continue;
        int a = lut[d];
        if (a > 0) row[px] = blend_px(row[px], 0x000000, a);
    }
}

void console_shadow(int x, int y, int w, int h, int r, int dy, int blur, int strength) {
    if (!fbmem || blur <= 0 || strength <= 0 || w <= 0 || h <= 0) return;
    if (blur > 64) blur = 64;
    int ix = x - blur, iy = y + dy - blur, iw = w + 2 * blur, ih = h + 2 * blur;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    if (r < 0) r = 0;
    int mr = (w < h ? w : h) / 2;
    if (r > mr) r = mr;
    uint8_t lut[66];
    shadow_lut_build(lut, blur, strength);
    int ix1 = ix + iw, iy1 = iy + ih;
    int y0 = y + dy, y1 = y0 + h;
    uint32_t *s = surf(); int st = sstride();

    int ml = x + r; if (ml < ix) ml = ix; if (ml > ix1) ml = ix1;
    int mr0 = x + w - r; if (mr0 < ix) mr0 = ix; if (mr0 > ix1) mr0 = ix1;

    for (int py = iy; py < iy1; py++) {
        uint32_t *row = s + (size_t)py * st;
        if (py < y0 || py >= y1) {
            int d = py < y0 ? (y0 - py) : (py - y1 + 1);
            if (d <= blur) {
                int a = lut[d];
                if (a > 0 && mr0 > ml)
                    blend_span(row + ml, mr0 - ml, 0x000000, a);
            }
            int cy = py < y0 ? y0 + r : y1 - r;
            if (r > 0) {
                shadow_corner_strip(row, ix, ml, py, x + r, cy, r, blur, lut);
                shadow_corner_strip(row, mr0, ix1, py, x + w - r, cy, r, blur, lut);
            }
            continue;
        }
        if (r > 0 && (py < y0 + r || py >= y1 - r)) {
            int cy = py < y0 + r ? y0 + r : y1 - r;
            shadow_corner_strip(row, ix, ml, py, x + r, cy, r, blur, lut);
            shadow_corner_strip(row, mr0, ix1, py, x + w - r, cy, r, blur, lut);
            continue;
        }
        if (py >= y0 + r && py < y1 - r && x > ix) {
            int a0 = x - blur; if (a0 < ix) a0 = ix;
            int a1 = x; if (a1 > ix1) a1 = ix1;
            for (int px = a0; px < a1; px++) {
                int d = x - px;
                if (d <= blur) {
                    int a = lut[d];
                    if (a > 0) row[px] = blend_px(row[px], 0x000000, a);
                }
            }
        }
        if (py >= y0 + r && py < y1 - r && x + w < ix1) {
            int b0 = x + w; if (b0 < ix) b0 = ix;
            int b1 = x + w + blur; if (b1 > ix1) b1 = ix1;
            for (int px = b0; px < b1; px++) {
                int d = px - (x + w) + 1;
                if (d <= blur) {
                    int a = lut[d];
                    if (a > 0) row[px] = blend_px(row[px], 0x000000, a);
                }
            }
        }
    }
}

static void circle_impl(int cx, int cy, int r, int thick, int is_ring, uint32_t color, int alpha) {
    if (!fbmem || alpha <= 0) return;
    if (r <= 0 && !is_ring) return;
    int R = r + (is_ring ? thick / 2 : 1) + 2;
    int ix = cx - R, iy = cy - R, iw = 2 * R + 1, ih = 2 * R + 1;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    uint32_t *s = surf(); int st = sstride();
    int half = thick * 128;
    for (int py = iy; py < iy + ih; py++) {
        int dy = 2 * py + 1 - 2 * cy;
        uint32_t *row = s + (size_t)py * st;
        for (int px = ix; px < ix + iw; px++) {
            int dx = 2 * px + 1 - 2 * cx;
            uint32_t dq8 = isqrt64(((uint64_t)(dx * dx + dy * dy)) << 16);
            int dpx = (int)(dq8 >> 1);
            int a;
            if (!is_ring) {
                a = 128 + (r * 256 - dpx);
            } else {
                int dist = dpx - r * 256; if (dist < 0) dist = -dist;
                a = 128 + (half - dist);
            }
            if (a <= 0) continue;
            if (a > 255) a = 255;
            if (alpha < 255) a = (a * alpha + 127) / 255;
            if (a > 0) row[px] = blend_px(row[px], color, a);
        }
    }
}
void console_circle(int cx, int cy, int r, uint32_t color) { circle_impl(cx, cy, r, 0, 0, color, 255); }
void console_circle_alpha(int cx, int cy, int r, uint32_t color, int alpha) { circle_impl(cx, cy, r, 0, 0, color, alpha); }
void console_ring(int cx, int cy, int r, int thick, uint32_t color) { circle_impl(cx, cy, r, thick, 1, color, 255); }
void console_ring_alpha(int cx, int cy, int r, int thick, uint32_t color, int alpha) { circle_impl(cx, cy, r, thick, 1, color, alpha); }

void console_line_alpha(int x0, int y0, int x1, int y1, int thick, uint32_t color, int alpha) {
    if (!fbmem || alpha <= 0) return;
    if (thick < 1) thick = 1;
    int pad = (thick + 1) / 2 + 1;
    int bx0 = (x0 < x1 ? x0 : x1) - pad, by0 = (y0 < y1 ? y0 : y1) - pad;
    int bx1 = (x0 > x1 ? x0 : x1) + pad + 1, by1 = (y0 > y1 ? y0 : y1) + pad + 1;
    int ix = bx0, iy = by0, iw = bx1 - bx0, ih = by1 - by0;
    if (!rect_clip(&ix, &iy, &iw, &ih)) return;
    int64_t vx = (int64_t)(x1 - x0) * 256, vy = (int64_t)(y1 - y0) * 256;
    int64_t len2 = vx * vx + vy * vy;
    int64_t ax = (int64_t)x0 * 256, ay = (int64_t)y0 * 256;
    int half = thick * 128;
    uint32_t *s = surf(); int st = sstride();
    for (int py = iy; py < iy + ih; py++) {
        int64_t wy = ((int64_t)py * 256 + 128) - ay;
        uint32_t *row = s + (size_t)py * st;
        for (int px = ix; px < ix + iw; px++) {
            int64_t wx = ((int64_t)px * 256 + 128) - ax;
            int64_t nx = 0, ny = 0;
            if (len2 > 0) {
                int64_t dot = wx * vx + wy * vy;
                if (dot <= 0) { nx = 0; ny = 0; }
                else if (dot >= len2) { nx = vx; ny = vy; }
                else { nx = (vx * dot) / len2; ny = (vy * dot) / len2; }
            }
            int64_t ddx = wx - nx, ddy = wy - ny;
            uint64_t d2 = (uint64_t)(ddx * ddx + ddy * ddy);
            int dpx = (int)isqrt64(d2);
            int a = 128 + (half - dpx);
            if (a <= 0) continue;
            if (a > 255) a = 255;
            if (alpha < 255) a = (a * alpha + 127) / 255;
            if (a > 0) row[px] = blend_px(row[px], color, a);
        }
    }
}
void console_line(int x0, int y0, int x1, int y1, int thick, uint32_t color) {
    console_line_alpha(x0, y0, x1, y1, thick, color, 255);
}

int console_text_w(const char *s, int scale) {
    int n = 0; while (s && s[n]) n++;
    if (scale < 1) scale = 1;
    return n * 8 * scale;
}

static inline int gbit(const uint8_t *g, int x, int y) {
    if (x < 0 || x > 7 || y < 0 || y > 7) return 0;
    return (g[y] >> x) & 1;
}
static inline int floordiv(int a, int b) {
    int q = a / b;
    if ((a % b) != 0 && ((a < 0) != (b < 0))) q--;
    return q;
}

/* Cached anti-aliased coverage masks for the 2x UI text scale. */
static uint8_t aa2_mask[95][256];
static uint8_t aa2_ready[95];
static uint8_t aa3_mask[95][24 * 24], aa4_mask[95][32 * 32];
static uint8_t aa34_ready[2][95];

static void build_soft_mask(int gi, int scale, uint8_t *mask) {
    const uint8_t *g = font8x8[gi];
    const int S2 = 2 * scale, denom = S2 * S2, size = 8 * scale;
    for (int oy = 0; oy < size; oy++) {
        int uy = 2 * oy + 1 - scale;
        int iy = floordiv(uy, S2); int fy = uy - iy * S2;
        for (int ox = 0; ox < size; ox++) {
            int ux = 2 * ox + 1 - scale;
            int ix = floordiv(ux, S2); int fx = ux - ix * S2;
            int t00 = gbit(g, ix, iy), t10 = gbit(g, ix + 1, iy);
            int t01 = gbit(g, ix, iy + 1), t11 = gbit(g, ix + 1, iy + 1);
            int top = (S2 - fx) * t00 + fx * t10;
            int bot = (S2 - fx) * t01 + fx * t11;
            int cov = (S2 - fy) * top + fy * bot;
            int a = 0;
            if (cov > 0) {
                a = cov * 255 / denom;
                if (a <= 44) a = 0;
                else if (a >= 212) a = 255;
                else a = (a - 44) * 255 / (212 - 44);
            }
            mask[oy * size + ox] = (uint8_t)a;
        }
    }
}

static void build_aa2_mask(int gi) {
    build_soft_mask(gi, 2, aa2_mask[gi]);
    aa2_ready[gi] = 1;
}

/* Soft (anti-aliased) text: blends the glyph over whatever is already drawn. */
void console_glyph_soft(int px, int py, char ch, uint32_t color, int sc) {
    if (!fbmem) return;
    if (sc < 1) sc = 1;
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = font8x8[ch - 32];
    uint32_t *s = surf(); int st = sstride();
    int bx0 = 0, by0 = 0, bx1 = (int)fw, by1 = (int)fh;
    if (clip_on) { bx0 = cl_x; by0 = cl_y; bx1 = cl_x1; by1 = cl_y1; }
    if (sc == 2) {
        int gi = ch - 32;
        if (!aa2_ready[gi]) build_aa2_mask(gi);
        const uint8_t *m = aa2_mask[gi];
        int x0 = px, x1 = px + 16;
        if (x0 < bx0) x0 = bx0;
        if (x1 > bx1) x1 = bx1;
        if (x0 >= x1) return;
        for (int oy = 0; oy < 16; oy++) {
            int Y = py + oy; if (Y < by0 || Y >= by1) continue;
            uint32_t *row = s + (size_t)Y * st;
            const uint8_t *mr = m + oy * 16;
            for (int X = x0; X < x1; X++) {
                int a = mr[X - px];
                if (a) row[X] = blend_px(row[X], color, a);
            }
        }
        return;
    }
    if (sc == 3 || sc == 4) {
        int index = sc - 3, size = 8 * sc;
        uint8_t *ready = &aa34_ready[index][ch - 32];
        uint8_t *mask = sc == 3 ? aa3_mask[ch - 32] : aa4_mask[ch - 32];
        if (!*ready) {
            build_soft_mask(ch - 32, sc, mask);
            *ready = 1;
        }
        int x0 = px, x1 = px + size;
        if (x0 < bx0) x0 = bx0;
        if (x1 > bx1) x1 = bx1;
        if (x0 >= x1) return;
        for (int oy = 0; oy < size; oy++) {
            int Y = py + oy; if (Y < by0 || Y >= by1) continue;
            uint32_t *row = s + (size_t)Y * st;
            const uint8_t *mr = mask + oy * size;
            for (int X = x0; X < x1; X++) {
                int a = mr[X - px];
                if (a) row[X] = blend_px(row[X], color, a);
            }
        }
        return;
    }
    if (sc == 1) {
        for (int gy = 0; gy < 8; gy++) {
            int Y = py + gy; if (Y < by0 || Y >= by1) continue;
            uint32_t *row = s + (size_t)Y * st;
            for (int gx = 0; gx < 8; gx++) if ((g[gy] >> gx) & 1) {
                int X = px + gx; if (X >= bx0 && X < bx1) row[X] = blend_px(row[X], color, 255);
            }
        }
        return;
    }
    int S2 = 2 * sc;
    int denom = S2 * S2;
    int H = 8 * sc;
    for (int oy = 0; oy < H; oy++) {
        int Y = py + oy; if (Y < by0 || Y >= by1) continue;
        int uy = 2 * oy + 1 - sc;
        int iy = floordiv(uy, S2); int fy = uy - iy * S2;
        uint32_t *row = s + (size_t)Y * st;
        for (int ox = 0; ox < H; ox++) {
            int X = px + ox; if (X < bx0 || X >= bx1) continue;
            int ux = 2 * ox + 1 - sc;
            int ix = floordiv(ux, S2); int fx = ux - ix * S2;
            int t00 = gbit(g, ix, iy), t10 = gbit(g, ix + 1, iy);
            int t01 = gbit(g, ix, iy + 1), t11 = gbit(g, ix + 1, iy + 1);
            int top = (S2 - fx) * t00 + fx * t10;
            int bot = (S2 - fx) * t01 + fx * t11;
            int cov = (S2 - fy) * top + fy * bot;
            if (cov <= 0) continue;
            int a = cov * 255 / denom;
            if (a <= 44) continue;
            if (a >= 212) a = 255; else a = (a - 44) * 255 / (212 - 44);
            row[X] = blend_px(row[X], color, a);
        }
    }
}

void console_text_soft(int px, int py, const char *s, uint32_t color, int sc) {
    if (!fbmem || !s) return;
    int adv = 8 * (sc < 1 ? 1 : sc);
    if (clip_on && py + adv <= cl_y) return;
    if (clip_on && py >= cl_y1) return;
    while (*s) {
        if (clip_on && px + adv <= cl_x) { px += adv; s++; continue; }
        if (clip_on && px >= cl_x1) break;
        console_glyph_soft(px, py, *s++, color, sc);
        px += adv;
    }
}
