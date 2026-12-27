#pragma once
void pic_init(void);
/* Masks an IRQ and returns 1 if it was already masked, 0 otherwise. */
int pic_mask(int irq);
void pic_unmask(int irq);
void pic_eoi(int irq);
