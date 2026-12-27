#pragma once
#include <stdint.h>
struct limine_framebuffer;
typedef struct { int x, y, w, h; } console_rect_t;
#define COL_FG     0xD6E4F5
#define COL_ACCENT 0x3DA5F4
#define COL_GOOD   0x4CD97B
#define COL_BAD    0xFF5C5C
#define COL_WARN   0xF5B93D
void console_init(struct limine_framebuffer *fb);
void console_set_colors(uint32_t fg, uint32_t bg);
void console_set_fg(uint32_t fg);
uint32_t console_get_fg(void);
uint32_t console_get_bg(void);
void console_clear(void);
void console_putc(char c);
void console_tag(int ok);              /* prints a colored "[ OK ] " or "[FAIL] " */
void console_pixels(uint64_t *w, uint64_t *h);
void console_dims(int *cols, int *rows);
void console_cursor(int on);           /* show/hide the shell's '_' cursor */
void console_cell(int col, int row, char c, uint32_t fg, uint32_t bg);   /* draw one cell directly */
void console_get_pos(int *col, int *row);
void console_set_pos(int col, int row);
void kprintf(const char *fmt, ...);
void console_fb(uint8_t **mem, uint64_t *w, uint64_t *h, uint64_t *pitch);
void console_rect(int x, int y, int w, int h, uint32_t color);
void console_glyph(int px, int py, char c, uint32_t fg, uint32_t bg, int scale);
void console_text(int px, int py, const char *s, uint32_t fg, uint32_t bg, int scale);
void console_backbuffer(void);
void console_present(int x, int y, int w, int h);
void console_present_all(void);
void console_present_batch(const console_rect_t *rects, int count);
void console_set_putc_sink(void (*fn)(char));
void console_glyph_aa(int px,int py,char c,uint32_t fg,uint32_t bg,int scale);
void console_text_aa(int px,int py,const char *s,uint32_t fg,uint32_t bg,int scale);
void console_read_clock(char *out);
void console_text_clip(int px, int py, const char *s, uint32_t fg, uint32_t bg, int sc, int maxpx);
void console_read_date(char *out);
void console_set_clock(int hh, int mm, int ss);
void console_text_fit(int x, int y, int w, int h, const char *s, uint32_t fg, uint32_t bg, int max_scale);
void console_text_fit_l(int x, int y, int w, int h, const char *s, uint32_t fg, uint32_t bg, int max_scale);

/* ---- graphics toolkit (alpha, anti-aliased shapes, clipping) ---- */
int  console_width(void);
int  console_height(void);
int  console_stride(void);                      /* pixels per row of the draw target */
uint32_t *console_draw_surface(void);           /* backbuffer if enabled, else framebuffer */
void console_blit_full(const uint32_t *src, int src_stride_px);
void console_blit_region(const uint32_t *src, int src_stride_px, int x, int y, int w, int h);
void console_set_clip(int x, int y, int w, int h);
void console_reset_clip(void);
void console_get_clip(int *x, int *y, int *w, int *h);
uint32_t console_blend(uint32_t dst, uint32_t src, int alpha);
void console_rect_alpha(int x, int y, int w, int h, uint32_t color, int alpha);
void console_round(int x, int y, int w, int h, int r, uint32_t color);
void console_round_alpha(int x, int y, int w, int h, int r, uint32_t color, int alpha);
void console_round_grad(int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom);
void console_round_grad_alpha(int x, int y, int w, int h, int r, uint32_t top, uint32_t bottom, int alpha);
void console_round_border(int x, int y, int w, int h, int r, int t, uint32_t color, int alpha);
void console_shadow(int x, int y, int w, int h, int r, int dy, int blur, int strength);
void console_circle(int cx, int cy, int r, uint32_t color);
void console_circle_alpha(int cx, int cy, int r, uint32_t color, int alpha);
void console_ring(int cx, int cy, int r, int thick, uint32_t color);
void console_ring_alpha(int cx, int cy, int r, int thick, uint32_t color, int alpha);
void console_line(int x0, int y0, int x1, int y1, int thick, uint32_t color);
void console_line_alpha(int x0, int y0, int x1, int y1, int thick, uint32_t color, int alpha);
int  console_text_w(const char *s, int scale);
void console_glyph_soft(int px, int py, char ch, uint32_t color, int scale);
void console_text_soft(int px, int py, const char *s, uint32_t color, int scale);
int  console_round_cov(int px, int py, int x, int y, int w, int h, int r);
void console_blit_round(int dx, int dy, int w, int h, int r, const uint32_t *src, int src_stride);
void console_blit_scaled_round(int dx, int dy, int w, int h, int r,
                               const uint32_t *src, int src_w, int src_h);
