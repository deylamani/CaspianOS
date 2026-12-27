#pragma once
void mouse_init(void);
void mouse_poll(int *x, int *y, int *left, int *right);
void mouse_clamp(int w, int h);
int  mouse_wheel_get(void);
/* edge-triggered button presses latched by the IRQ handler, in order.
   Returns 1 and fills x,y,btn (1=left, 2=right) if one is pending. */
int  mouse_pop_click(int *x, int *y, int *btn);
