#pragma once

/* CaspianOS Chess: full-rules GUI chess with a built-in computer opponent. */

int chess_open(void);   /* focus existing Chess window or open a new one; returns window id */
int chess_id(void);     /* window id of the Chess app, or -1 if never opened */
