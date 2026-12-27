#pragma once

enum dock_edge {
    DOCK_EDGE_BOTTOM = 0,
    DOCK_EDGE_LEFT = 1,
    DOCK_EDGE_RIGHT = 2,
    DOCK_EDGE_COUNT = 3
};

#define DOCK_SIDE_WIDTH 64
#define DOCK_BOTTOM_HEIGHT 48

static inline int dock_edge_valid(int edge) {
    return edge >= DOCK_EDGE_BOTTOM && edge < DOCK_EDGE_COUNT;
}

static inline void dock_work_area(int screen_w, int screen_h, int menu_h,
                                  int edge, int *x, int *y, int *w, int *h) {
    if (!dock_edge_valid(edge)) edge = DOCK_EDGE_BOTTOM;
    if (menu_h < 0) menu_h = 0;
    if (menu_h > screen_h) menu_h = screen_h;
    int left = edge == DOCK_EDGE_LEFT ? DOCK_SIDE_WIDTH : 0;
    int right = edge == DOCK_EDGE_RIGHT ? DOCK_SIDE_WIDTH : 0;
    int bottom = edge == DOCK_EDGE_BOTTOM ? DOCK_BOTTOM_HEIGHT : 0;
    if (x) *x = left;
    if (y) *y = menu_h;
    if (w) *w = screen_w > left + right ? screen_w - left - right : 1;
    if (h) *h = screen_h > menu_h + bottom ? screen_h - menu_h - bottom : 1;
}

static inline void dock_bounds(int screen_w, int screen_h, int menu_h,
                               int edge, int *x, int *y, int *w, int *h) {
    if (!dock_edge_valid(edge)) edge = DOCK_EDGE_BOTTOM;
    if (edge == DOCK_EDGE_BOTTOM) {
        int height = screen_h < DOCK_BOTTOM_HEIGHT ? screen_h : DOCK_BOTTOM_HEIGHT;
        if (x) *x = 0;
        if (y) *y = screen_h - height;
        if (w) *w = screen_w;
        if (h) *h = height;
        return;
    }
    int width = screen_w < DOCK_SIDE_WIDTH ? screen_w : DOCK_SIDE_WIDTH;
    if (x) *x = edge == DOCK_EDGE_LEFT ? 0 : screen_w - width;
    if (y) *y = menu_h < screen_h ? menu_h : screen_h;
    if (w) *w = width;
    if (h) *h = screen_h > menu_h ? screen_h - menu_h : 0;
}

static inline int dock_contains(int x, int y, int screen_w, int screen_h,
                                int menu_h, int edge) {
    int dx, dy, dw, dh;
    dock_bounds(screen_w, screen_h, menu_h, edge, &dx, &dy, &dw, &dh);
    return x >= dx && y >= dy && x < dx + dw && y < dy + dh;
}

static inline int dock_slot_rect(int bounds_x, int bounds_y, int bounds_w,
                                 int bounds_h, int edge, int slot, int size,
                                 int gap, int padding, int *x, int *y) {
    int pitch = size + gap;
    if (slot < 0 || size <= 0 || pitch <= 0) return 0;
    int pos = padding + slot * pitch;
    if (edge == DOCK_EDGE_BOTTOM) {
        if (pos + size > bounds_w - padding) return 0;
        if (x) *x = bounds_x + pos;
        if (y) *y = bounds_y + (bounds_h - size) / 2;
    } else {
        if (pos + size > bounds_h - padding) return 0;
        if (x) *x = bounds_x + (bounds_w - size) / 2;
        if (y) *y = bounds_y + pos;
    }
    return 1;
}
