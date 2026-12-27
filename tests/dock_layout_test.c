#include <assert.h>
#include <stdio.h>
#include "dock_layout.h"

static void test_edge_layout(int edge, int sw, int sh) {
    int dx, dy, dw, dh, ax, ay, aw, ah;
    dock_bounds(sw, sh, 32, edge, &dx, &dy, &dw, &dh);
    dock_work_area(sw, sh, 32, edge, &ax, &ay, &aw, &ah);

    assert(ax >= 0 && ay >= 32 && aw > 0 && ah > 0);
    assert(ax + aw <= sw && ay + ah <= sh);
    assert(dw > 0 && dh > 0);
    assert(dock_contains(dx + dw / 2, dy + dh / 2, sw, sh, 32, edge));
    assert(!dock_contains(-1, -1, sw, sh, 32, edge));

    if (edge == DOCK_EDGE_BOTTOM) {
        assert(dy + dh == sh);
        assert(ay + ah == dy);
        assert(ax == 0 && aw == sw);
    } else if (edge == DOCK_EDGE_LEFT) {
        assert(dx == 0 && ax == dw);
        assert(ay == dy && ah == dh);
        assert(ax + aw == sw);
    } else {
        assert(dx + dw == sw);
        assert(ax + aw == dx);
        assert(ay == dy && ah == dh);
        assert(ax == 0);
    }

    int previous_end = edge == DOCK_EDGE_BOTTOM ? dx : dy;
    int visible = 0;
    for (int slot = 0; slot < 32; slot++) {
        int x, y;
        if (!dock_slot_rect(dx, dy, dw, dh, edge, slot, 36, 4, 8, &x, &y))
            break;
        assert(x >= dx && y >= dy && x + 36 <= dx + dw && y + 36 <= dy + dh);
        int position = edge == DOCK_EDGE_BOTTOM ? x : y;
        assert(position >= previous_end);
        previous_end = position + 40;
        visible++;
    }
    assert(visible > 0);
}

int main(void) {
    test_edge_layout(DOCK_EDGE_BOTTOM, 1024, 768);
    test_edge_layout(DOCK_EDGE_LEFT, 1024, 768);
    test_edge_layout(DOCK_EDGE_RIGHT, 1024, 768);
    test_edge_layout(DOCK_EDGE_BOTTOM, 640, 480);
    test_edge_layout(DOCK_EDGE_LEFT, 640, 480);
    test_edge_layout(DOCK_EDGE_RIGHT, 640, 480);
    assert(!dock_edge_valid(-1));
    assert(!dock_edge_valid(DOCK_EDGE_COUNT));

    int x, y, w, h;
    dock_work_area(1024, 768, 32, 99, &x, &y, &w, &h);
    assert(x == 0 && y == 32 && w == 1024 && h == 688);
    puts("Dock edge layout tests passed.");
    return 0;
}
