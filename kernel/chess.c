/* chess.c - CaspianOS Chess
 *
 * Full-rules chess (castling, en passant, promotion, check/mate/stalemate,
 * 50-move rule, insufficient material) with a built-in alpha-beta computer
 * opponent (depth 3 + quiescence), undo, board flip and move history.
 *
 * Board squares: 0 = a1 ... 63 = h8 (file = sq & 7, rank = sq >> 3).
 * Pieces are signed: +type = White, -type = Black.
 * No heap, no floating point, bounded static search buffers.
 */

#include <stdint.h>
#include "chess.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"
#include "pit.h"

/* ------------------------------------------------------------------ */
/* Constants & types                                                   */
/* ------------------------------------------------------------------ */

#define WHITE 0
#define BLACK 1
#define AI_COLOR BLACK
#define QMAX 4
#define BOT_ELO_MIN 100
#define BOT_ELO_MAX 3200
#define BOT_ELO_DEFAULT 800

enum { PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { CASTLE_WK = 1, CASTLE_WQ = 2, CASTLE_BK = 4, CASTLE_BQ = 8 };
enum { MFLAG_EP = 1, MFLAG_CASTLE = 2 };
enum {
    RES_NONE = 0,
    RES_WHITE_MATE,
    RES_BLACK_MATE,
    RES_STALEMATE,
    RES_FIFTY,
    RES_MATERIAL
};

typedef struct {
    int8_t b[64];
    int8_t side;        /* WHITE or BLACK to move */
    uint8_t castle;     /* CASTLE_* bits */
    int8_t ep;          /* en-passant target square, or -1 */
    int32_t halfmove;   /* plies since last capture or pawn move */
    int32_t fullmove;   /* starts at 1, incremented after Black's move */
} chess_pos_t;

typedef struct {
    uint8_t from, to;
    uint8_t promo;      /* 0 or KNIGHT..QUEEN */
    uint8_t flags;      /* MFLAG_* */
} chess_move_t;

typedef struct {
    int8_t captured;
    int8_t captured_sq;
    uint8_t castle;
    int8_t ep;
    int32_t halfmove;
    int32_t fullmove;
} chess_undo_t;

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static int8_t make_piece(int color, int type) {
    return (int8_t)(color == WHITE ? type : -type);
}

static int ptype(int8_t pc) { return pc > 0 ? pc : -pc; }
static int pcolor(int8_t pc) { return pc > 0 ? WHITE : BLACK; }

static void set_start_pos(chess_pos_t *p) {
    for (int sq = 0; sq < 64; sq++) p->b[sq] = 0;
    static const int8_t back[8] = { ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK };
    for (int f = 0; f < 8; f++) {
        p->b[f] = back[f];
        p->b[8 + f] = PAWN;
        p->b[48 + f] = -PAWN;
        p->b[56 + f] = (int8_t)(-back[f]);
    }
    p->side = WHITE;
    p->castle = CASTLE_WK | CASTLE_WQ | CASTLE_BK | CASTLE_BQ;
    p->ep = -1;
    p->halfmove = 0;
    p->fullmove = 1;
}

/* ------------------------------------------------------------------ */
/* Attack detection                                                    */
/* ------------------------------------------------------------------ */

static int attacked(const chess_pos_t *p, int sq, int by) {
    int f = sq & 7, r = sq >> 3;
    int8_t pawn = make_piece(by, PAWN);

    /* pawn attacks */
    if (by == WHITE) {
        if (r > 0) {
            if (f > 0 && p->b[sq - 9] == pawn) return 1;
            if (f < 7 && p->b[sq - 7] == pawn) return 1;
        }
    } else {
        if (r < 7) {
            if (f > 0 && p->b[sq + 7] == pawn) return 1;
            if (f < 7 && p->b[sq + 9] == pawn) return 1;
        }
    }

    /* knight attacks */
    static const int8_t ndx[8] = { 1, 2, 2, 1, -1, -2, -2, -1 };
    static const int8_t ndy[8] = { 2, 1, -1, -2, -2, -1, 1, 2 };
    int8_t knight = make_piece(by, KNIGHT);
    for (int i = 0; i < 8; i++) {
        int nf = f + ndx[i], nr = r + ndy[i];
        if (nf < 0 || nf > 7 || nr < 0 || nr > 7) continue;
        if (p->b[nr * 8 + nf] == knight) return 1;
    }

    /* king attacks */
    int8_t king = make_piece(by, KING);
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (dx == 0 && dy == 0) continue;
            int nf = f + dx, nr = r + dy;
            if (nf < 0 || nf > 7 || nr < 0 || nr > 7) continue;
            if (p->b[nr * 8 + nf] == king) return 1;
        }
    }

    /* diagonal sliders */
    int8_t bishop = make_piece(by, BISHOP);
    int8_t rook = make_piece(by, ROOK);
    int8_t queen = make_piece(by, QUEEN);
    static const int8_t bdx[4] = { 1, 1, -1, -1 };
    static const int8_t bdy[4] = { 1, -1, 1, -1 };
    for (int d = 0; d < 4; d++) {
        int nf = f + bdx[d], nr = r + bdy[d];
        while (nf >= 0 && nf <= 7 && nr >= 0 && nr <= 7) {
            int8_t q = p->b[nr * 8 + nf];
            if (q) {
                if (q == bishop || q == queen) return 1;
                break;
            }
            nf += bdx[d];
            nr += bdy[d];
        }
    }

    /* orthogonal sliders */
    static const int8_t rdx[4] = { 1, -1, 0, 0 };
    static const int8_t rdy[4] = { 0, 0, 1, -1 };
    for (int d = 0; d < 4; d++) {
        int nf = f + rdx[d], nr = r + rdy[d];
        while (nf >= 0 && nf <= 7 && nr >= 0 && nr <= 7) {
            int8_t q = p->b[nr * 8 + nf];
            if (q) {
                if (q == rook || q == queen) return 1;
                break;
            }
            nf += rdx[d];
            nr += rdy[d];
        }
    }
    return 0;
}

static int find_king(const chess_pos_t *p, int color) {
    int8_t k = make_piece(color, KING);
    for (int sq = 0; sq < 64; sq++) if (p->b[sq] == k) return sq;
    return -1;
}

static int in_check(const chess_pos_t *p, int color) {
    int k = find_king(p, color);
    if (k < 0) return 0;
    return attacked(p, k, color ^ 1);
}

/* ------------------------------------------------------------------ */
/* Make / unmake                                                       */
/* ------------------------------------------------------------------ */

static void make_move(chess_pos_t *p, const chess_move_t *m, chess_undo_t *u) {
    int8_t pc = p->b[m->from];
    int side = p->side;
    int dir = side == WHITE ? 8 : -8;

    u->captured = 0;
    u->captured_sq = -1;
    u->castle = p->castle;
    u->ep = p->ep;
    u->halfmove = p->halfmove;
    u->fullmove = p->fullmove;

    if (m->flags & MFLAG_EP) {
        int csq = (int)m->to - dir;
        u->captured = p->b[csq];
        u->captured_sq = (int8_t)csq;
        p->b[csq] = 0;
    } else if (p->b[m->to] != 0) {
        u->captured = p->b[m->to];
        u->captured_sq = (int8_t)m->to;
    }

    p->b[m->from] = 0;
    if (m->promo) p->b[m->to] = make_piece(side, m->promo);
    else p->b[m->to] = pc;

    if (m->flags & MFLAG_CASTLE) {
        if (m->to > m->from) {
            p->b[m->from + 1] = p->b[m->from + 3];
            p->b[m->from + 3] = 0;
        } else {
            p->b[m->from - 1] = p->b[m->from - 4];
            p->b[m->from - 4] = 0;
        }
    }

    /* castling rights: king moves or a rook leaves / is taken on a corner */
    switch (m->from) {
    case 4:  p->castle &= (uint8_t)~(CASTLE_WK | CASTLE_WQ); break;
    case 7:  p->castle &= (uint8_t)~CASTLE_WK; break;
    case 0:  p->castle &= (uint8_t)~CASTLE_WQ; break;
    case 60: p->castle &= (uint8_t)~(CASTLE_BK | CASTLE_BQ); break;
    case 63: p->castle &= (uint8_t)~CASTLE_BK; break;
    case 56: p->castle &= (uint8_t)~CASTLE_BQ; break;
    default: break;
    }
    switch (m->to) {
    case 7:  p->castle &= (uint8_t)~CASTLE_WK; break;
    case 0:  p->castle &= (uint8_t)~CASTLE_WQ; break;
    case 63: p->castle &= (uint8_t)~CASTLE_BK; break;
    case 56: p->castle &= (uint8_t)~CASTLE_BQ; break;
    default: break;
    }

    int t = ptype(pc);
    if (t == PAWN && (m->to - m->from == 16 || m->from - m->to == 16))
        p->ep = (int8_t)(((int)m->from + (int)m->to) / 2);
    else
        p->ep = -1;

    if (t == PAWN || u->captured != 0) p->halfmove = 0;
    else p->halfmove++;

    if (side == BLACK) p->fullmove++;
    p->side = (int8_t)(side ^ 1);
}

static void unmake_move(chess_pos_t *p, const chess_move_t *m, const chess_undo_t *u) {
    int side = p->side ^ 1;   /* side that made the move */
    p->side = (int8_t)side;
    p->castle = u->castle;
    p->ep = u->ep;
    p->halfmove = u->halfmove;
    p->fullmove = u->fullmove;

    int8_t moved = p->b[m->to];
    if (m->promo) moved = make_piece(side, PAWN);
    p->b[m->from] = moved;
    p->b[m->to] = 0;

    if (m->flags & MFLAG_CASTLE) {
        if (m->to > m->from) {
            p->b[m->from + 3] = p->b[m->from + 1];
            p->b[m->from + 1] = 0;
        } else {
            p->b[m->from - 4] = p->b[m->from - 1];
            p->b[m->from - 1] = 0;
        }
    }
    if (u->captured_sq >= 0) p->b[u->captured_sq] = u->captured;
}

/* ------------------------------------------------------------------ */
/* Move generation                                                     */
/* ------------------------------------------------------------------ */

#define ADD_MOVE(f, t, pr, fl)                                            \
    do {                                                                  \
        if (n < 256) {                                                    \
            out[n].from = (uint8_t)(f);                                   \
            out[n].to = (uint8_t)(t);                                     \
            out[n].promo = (uint8_t)(pr);                                 \
            out[n].flags = (uint8_t)(fl);                                 \
            n++;                                                          \
        }                                                                 \
    } while (0)

static int gen_pseudo(const chess_pos_t *p, chess_move_t *out, int caps_only) {
    int n = 0;
    int side = p->side;
    int opp = side ^ 1;

    for (int from = 0; from < 64; from++) {
        int8_t pc = p->b[from];
        if (pc == 0) continue;
        if (pcolor(pc) != side) continue;
        int t = ptype(pc);
        int f = from & 7, r = from >> 3;

        if (t == PAWN) {
            int dir = side == WHITE ? 8 : -8;
            int start_r = side == WHITE ? 1 : 6;
            int promo_r = side == WHITE ? 7 : 0;
            int one = from + dir;
            if (one >= 0 && one < 64 && p->b[one] == 0) {
                if ((one >> 3) == promo_r) {
                    ADD_MOVE(from, one, QUEEN, 0);
                    ADD_MOVE(from, one, ROOK, 0);
                    ADD_MOVE(from, one, BISHOP, 0);
                    ADD_MOVE(from, one, KNIGHT, 0);
                } else if (!caps_only) {
                    ADD_MOVE(from, one, 0, 0);
                    if (r == start_r) {
                        int two = from + 2 * dir;
                        if (p->b[two] == 0) ADD_MOVE(from, two, 0, 0);
                    }
                }
            }
            for (int df = -1; df <= 1; df += 2) {
                int nf = f + df;
                if (nf < 0 || nf > 7) continue;
                int to = from + dir + df;
                int8_t q = p->b[to];
                if (q != 0) {
                    if (pcolor(q) != opp) continue;
                    if ((to >> 3) == promo_r) {
                        ADD_MOVE(from, to, QUEEN, 0);
                        ADD_MOVE(from, to, ROOK, 0);
                        ADD_MOVE(from, to, BISHOP, 0);
                        ADD_MOVE(from, to, KNIGHT, 0);
                    } else {
                        ADD_MOVE(from, to, 0, 0);
                    }
                } else if (to == p->ep && p->b[to - dir] == make_piece(opp, PAWN)) {
                    ADD_MOVE(from, to, 0, MFLAG_EP);
                }
            }
        } else if (t == KNIGHT) {
            static const int8_t kdx[8] = { 1, 2, 2, 1, -1, -2, -2, -1 };
            static const int8_t kdy[8] = { 2, 1, -1, -2, -2, -1, 1, 2 };
            for (int i = 0; i < 8; i++) {
                int nf = f + kdx[i], nr = r + kdy[i];
                if (nf < 0 || nf > 7 || nr < 0 || nr > 7) continue;
                int to = nr * 8 + nf;
                int8_t q = p->b[to];
                if (q != 0) {
                    if (pcolor(q) == opp) ADD_MOVE(from, to, 0, 0);
                } else if (!caps_only) {
                    ADD_MOVE(from, to, 0, 0);
                }
            }
        } else if (t == BISHOP || t == ROOK || t == QUEEN) {
            static const int8_t sdx[8] = { 1, 1, -1, -1, 0, 0, 1, -1 };
            static const int8_t sdy[8] = { 1, -1, 1, -1, 1, -1, 0, 0 };
            int d0 = 0, d1 = 8;
            if (t == BISHOP) d1 = 4;
            else if (t == ROOK) d0 = 4;
            for (int d = d0; d < d1; d++) {
                int nf = f + sdx[d], nr = r + sdy[d];
                while (nf >= 0 && nf <= 7 && nr >= 0 && nr <= 7) {
                    int to = nr * 8 + nf;
                    int8_t q = p->b[to];
                    if (q != 0) {
                        if (pcolor(q) == opp) ADD_MOVE(from, to, 0, 0);
                        break;
                    }
                    if (!caps_only) ADD_MOVE(from, to, 0, 0);
                    nf += sdx[d];
                    nr += sdy[d];
                }
            }
        } else if (t == KING) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    int nf = f + dx, nr = r + dy;
                    if (nf < 0 || nf > 7 || nr < 0 || nr > 7) continue;
                    int to = nr * 8 + nf;
                    int8_t q = p->b[to];
                    if (q != 0) {
                        if (pcolor(q) == opp) ADD_MOVE(from, to, 0, 0);
                    } else if (!caps_only) {
                        ADD_MOVE(from, to, 0, 0);
                    }
                }
            }
            if (!caps_only) {
                if (side == WHITE) {
                    if ((p->castle & CASTLE_WK) && p->b[4] == KING &&
                        p->b[5] == 0 && p->b[6] == 0 && p->b[7] == ROOK &&
                        !attacked(p, 4, BLACK) && !attacked(p, 5, BLACK) && !attacked(p, 6, BLACK))
                        ADD_MOVE(4, 6, 0, MFLAG_CASTLE);
                    if ((p->castle & CASTLE_WQ) && p->b[4] == KING &&
                        p->b[3] == 0 && p->b[2] == 0 && p->b[1] == 0 && p->b[0] == ROOK &&
                        !attacked(p, 4, BLACK) && !attacked(p, 3, BLACK) && !attacked(p, 2, BLACK))
                        ADD_MOVE(4, 2, 0, MFLAG_CASTLE);
                } else {
                    if ((p->castle & CASTLE_BK) && p->b[60] == -KING &&
                        p->b[61] == 0 && p->b[62] == 0 && p->b[63] == -ROOK &&
                        !attacked(p, 60, WHITE) && !attacked(p, 61, WHITE) && !attacked(p, 62, WHITE))
                        ADD_MOVE(60, 62, 0, MFLAG_CASTLE);
                    if ((p->castle & CASTLE_BQ) && p->b[60] == -KING &&
                        p->b[59] == 0 && p->b[58] == 0 && p->b[57] == 0 && p->b[56] == -ROOK &&
                        !attacked(p, 60, WHITE) && !attacked(p, 59, WHITE) && !attacked(p, 58, WHITE))
                        ADD_MOVE(60, 58, 0, MFLAG_CASTLE);
                }
            }
        }
    }
    return n;
}

static chess_move_t gen_pseudo_buf[256];

static int gen_legal_ex(const chess_pos_t *p, chess_move_t *out, int max, int caps_only) {
    int n = gen_pseudo(p, gen_pseudo_buf, caps_only);
    int m = 0;
    for (int i = 0; i < n && m < max; i++) {
        chess_pos_t tmp = *p;
        chess_undo_t u;
        make_move(&tmp, &gen_pseudo_buf[i], &u);
        if (!in_check(&tmp, p->side)) out[m++] = gen_pseudo_buf[i];
    }
    return m;
}

static int gen_legal(const chess_pos_t *p, chess_move_t *out, int max) {
    return gen_legal_ex(p, out, max, 0);
}

/* ------------------------------------------------------------------ */
/* Draw detection                                                      */
/* ------------------------------------------------------------------ */

static int insufficient_material(const chess_pos_t *p) {
    int minors = 0, knights = 0, bishops = 0;
    int parity = -1, mixed = 0;
    for (int sq = 0; sq < 64; sq++) {
        int8_t pc = p->b[sq];
        if (pc == 0) continue;
        int t = ptype(pc);
        if (t == KING) continue;
        if (t == PAWN || t == ROOK || t == QUEEN) return 0;
        minors++;
        if (t == KNIGHT) {
            knights++;
        } else if (t == BISHOP) {
            bishops++;
            int par = ((sq >> 3) + (sq & 7)) & 1;
            if (parity < 0) parity = par;
            else if (parity != par) mixed = 1;
        }
    }
    if (minors <= 1) return 1;                       /* K vs K, K+minor vs K */
    if (knights == 0 && bishops >= 2 && !mixed) return 1; /* bishops all on one colour */
    return 0;
}

/* ------------------------------------------------------------------ */
/* Evaluation                                                          */
/* ------------------------------------------------------------------ */

/* Piece-square tables are written rank 8 first (index 0 = a8).
 * White reads table[sq ^ 56], Black reads table[sq]. */
static const int pst_pawn[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
     50,  50,  50,  50,  50,  50,  50,  50,
     10,  10,  20,  30,  30,  20,  10,  10,
      5,   5,  10,  25,  25,  10,   5,   5,
      0,   0,   0,  20,  20,   0,   0,   0,
      5,  -5, -10,   0,   0, -10,  -5,   5,
      5,  10,  10, -20, -20,  10,  10,   5,
      0,   0,   0,   0,   0,   0,   0,   0
};

static const int pst_knight[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20,   0,   0,   0,   0, -20, -40,
    -30,   0,  10,  15,  15,  10,   0, -30,
    -30,   5,  15,  20,  20,  15,   5, -30,
    -30,   0,  15,  20,  20,  15,   0, -30,
    -30,   5,  10,  15,  15,  10,   5, -30,
    -40, -20,   0,   5,   5,   0, -20, -40,
    -50, -40, -30, -30, -30, -30, -40, -50
};

static const int pst_bishop[64] = {
    -20, -10, -10, -10, -10, -10, -10, -20,
    -10,   0,   0,   0,   0,   0,   0, -10,
    -10,   0,   5,  10,  10,   5,   0, -10,
    -10,   5,   5,  10,  10,   5,   5, -10,
    -10,   0,  10,  10,  10,  10,   0, -10,
    -10,  10,  10,  10,  10,  10,  10, -10,
    -10,   5,   0,   0,   0,   0,   5, -10,
    -20, -10, -10, -10, -10, -10, -10, -20
};

static const int pst_rook[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
      5,  10,  10,  10,  10,  10,  10,   5,
     -5,   0,   0,   0,   0,   0,   0,  -5,
     -5,   0,   0,   0,   0,   0,   0,  -5,
     -5,   0,   0,   0,   0,   0,   0,  -5,
     -5,   0,   0,   0,   0,   0,   0,  -5,
     -5,   0,   0,   0,   0,   0,   0,  -5,
      0,   0,   0,   5,   5,   0,   0,   0
};

static const int pst_queen[64] = {
    -20, -10, -10,  -5,  -5, -10, -10, -20,
    -10,   0,   0,   0,   0,   0,   0, -10,
    -10,   0,   5,   5,   5,   5,   0, -10,
     -5,   0,   5,   5,   5,   5,   0,  -5,
      0,   0,   5,   5,   5,   5,   0,  -5,
    -10,   5,   5,   5,   5,   5,   0, -10,
    -10,   0,   5,   0,   0,   0,   0, -10,
    -20, -10, -10,  -5,  -5, -10, -10, -20
};

static const int pst_king_mid[64] = {
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -20, -30, -30, -40, -40, -30, -30, -20,
    -10, -20, -20, -20, -20, -20, -20, -10,
     20,  20,   0,   0,   0,   0,  20,  20,
     20,  30,  10,   0,   0,  10,  30,  20
};

static const int pst_king_end[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10,   0,   0, -10, -20, -30,
    -30, -10,  20,  30,  30,  20, -10, -30,
    -30, -10,  30,  40,  40,  30, -10, -30,
    -30, -10,  30,  40,  40,  30, -10, -30,
    -30, -10,  20,  30,  30,  20, -10, -30,
    -30, -30,   0,   0,   0,   0, -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50
};

static const int piece_val[7] = { 0, 100, 320, 330, 500, 900, 0 };
static const int *const pst_tbl[7] = {
    0, pst_pawn, pst_knight, pst_bishop, pst_rook, pst_queen, 0
};

static int eval_white(const chess_pos_t *p) {
    int score = 0, nonpawn = 0, bw = 0, bb = 0;
    for (int sq = 0; sq < 64; sq++) {
        int8_t pc = p->b[sq];
        if (pc == 0) continue;
        int t = ptype(pc);
        if (t == KING) continue;
        if (t != PAWN) nonpawn += piece_val[t];
        if (pc > 0) {
            score += piece_val[t] + pst_tbl[t][sq ^ 56];
            if (t == BISHOP) bw++;
        } else {
            score -= piece_val[t] + pst_tbl[t][sq];
            if (t == BISHOP) bb++;
        }
    }
    const int *kt = nonpawn <= 3000 ? pst_king_end : pst_king_mid;
    for (int sq = 0; sq < 64; sq++) {
        int8_t pc = p->b[sq];
        if (pc == KING) score += kt[sq ^ 56];
        else if (pc == -KING) score -= kt[sq];
    }
    if (bw >= 2) score += 30;
    if (bb >= 2) score -= 30;
    return score;
}

static int eval_side(const chess_pos_t *p) {
    int e = eval_white(p);
    return p->side == WHITE ? e : -e;
}

/* ------------------------------------------------------------------ */
/* Alpha-beta search                                                   */
/* ------------------------------------------------------------------ */

#define SEARCH_MAX_PLY 12
#define CHESS_INF 30000
#define CHESS_MATE 20000

static chess_move_t s_moves[SEARCH_MAX_PLY][256];
static int search_nodes, search_limit;

static int search_aborted(void) {
    search_nodes++;
    return search_nodes > search_limit;
}

static int move_score(const chess_pos_t *p, const chess_move_t *m) {
    int s = 0;
    int8_t victim = p->b[m->to];
    if (m->flags & MFLAG_EP) {
        s += 10000 + piece_val[PAWN] * 10;
    } else if (victim != 0) {
        int8_t att = p->b[m->from];
        s += 10000 + piece_val[ptype(victim)] * 10 - piece_val[ptype(att)];
    }
    if (m->promo) s += 8000 + piece_val[m->promo];
    if (m->flags & MFLAG_CASTLE) s += 60;
    return s;
}

static void order_moves(const chess_pos_t *p, chess_move_t *mv, int n) {
    for (int i = 1; i < n; i++) {
        chess_move_t cur = mv[i];
        int cs = move_score(p, &cur);
        int j = i - 1;
        while (j >= 0 && move_score(p, &mv[j]) < cs) {
            mv[j + 1] = mv[j];
            j--;
        }
        mv[j + 1] = cur;
    }
}

static int quiesce(chess_pos_t *p, int alpha, int beta, int ply, int qply) {
    if (ply >= SEARCH_MAX_PLY - 1 || search_aborted()) return eval_side(p);
    int check_now = in_check(p, p->side);
    if (check_now) {
        if (qply > QMAX + 2) return eval_side(p);
    } else {
        int stand = eval_side(p);
        if (stand >= beta) return stand;
        if (stand > alpha) alpha = stand;
        if (qply >= QMAX) return alpha;
    }

    chess_move_t *moves = s_moves[ply];
    int n = gen_legal_ex(p, moves, 256, !check_now);
    if (n == 0) {
        if (check_now) return -(CHESS_MATE - ply);
        return alpha;
    }
    order_moves(p, moves, n);
    int best = check_now ? -CHESS_INF : alpha;
    for (int i = 0; i < n; i++) {
        chess_undo_t u;
        make_move(p, &moves[i], &u);
        int sc = -quiesce(p, -beta, -alpha, ply + 1, qply + 1);
        unmake_move(p, &moves[i], &u);
        if (sc > best) best = sc;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    return best;
}

static int negamax(chess_pos_t *p, int depth, int alpha, int beta, int ply) {
    if (ply >= SEARCH_MAX_PLY - 1 || search_aborted()) return eval_side(p);
    int check_now = in_check(p, p->side);
    chess_move_t *moves = s_moves[ply];
    int n = gen_legal(p, moves, 256);
    if (n == 0) return check_now ? -(CHESS_MATE - ply) : 0;
    if (depth <= 0) return quiesce(p, alpha, beta, ply, 0);

    order_moves(p, moves, n);
    int best = -CHESS_INF;
    for (int i = 0; i < n; i++) {
        chess_undo_t u;
        make_move(p, &moves[i], &u);
        int sc = -negamax(p, depth - 1, -beta, -alpha, ply + 1);
        unmake_move(p, &moves[i], &u);
        if (sc > best) best = sc;
        if (best > alpha) alpha = best;
        if (alpha >= beta) break;
    }
    return best;
}

/* Returns 1 and fills *best with the chosen move, or 0 if no legal move.
 * `jitter` adds bounded pseudo-random score noise at the root so weaker
 * bots pick plausible but imperfect moves; 0 gives pure best play. */
static uint32_t bot_rng = 0x2545F491u;
static uint32_t bot_rand(void) {
    uint32_t x = bot_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    bot_rng = x ? x : 0x9E3779B9u;
    return bot_rng;
}

static int search_root(chess_pos_t *p, chess_move_t *best, int depth, int jitter) {
    chess_move_t *moves = s_moves[0];
    int n = gen_legal(p, moves, 256);
    if (n <= 0) return 0;
    order_moves(p, moves, n);
    int alpha = -CHESS_INF, best_score = -CHESS_INF - 100000, best_idx = 0;
    for (int i = 0; i < n; i++) {
        chess_move_t m = moves[i];
        chess_undo_t u;
        make_move(p, &m, &u);
        int sc = -negamax(p, depth - 1, -CHESS_INF, -alpha, 1);
        unmake_move(p, &m, &u);
        if (jitter > 0) sc += (int)(bot_rand() % (uint32_t)(jitter * 2 + 1)) - jitter;
        if (sc > best_score) {
            best_score = sc;
            best_idx = i;
            if (sc > alpha) alpha = sc;
        }
    }
    *best = moves[best_idx];
    return 1;
}

/* Map an Elo rating (100..3200) to search depth, root score noise, random
 * blunder rate (percent) and a node budget that keeps the UI responsive. */
static void bot_params(int elo, int *depth, int *jitter, int *blunder, int *nlimit) {
    if (elo < BOT_ELO_MIN) elo = BOT_ELO_MIN;
    if (elo > BOT_ELO_MAX) elo = BOT_ELO_MAX;
    if (elo < 1000) *depth = 1;
    else if (elo < 1700) *depth = 2;
    else if (elo < 2600) *depth = 3;
    else *depth = 4;
    *jitter = elo < 1700 ? (1700 - elo) * 3 / 8 : 0;
    if (elo <= 100) *blunder = 84;
    else if (elo < 900) *blunder = 84 - (elo - 100) * 76 / 800;
    else if (elo < 1100) *blunder = 2;
    else *blunder = 0;
    if (*depth >= 4) *nlimit = elo >= 3000 ? 160000 : 90000;
    else if (*depth == 3) *nlimit = 400000;
    else *nlimit = 800000;
}

/* ------------------------------------------------------------------ */
/* SAN notation                                                        */
/* ------------------------------------------------------------------ */

static chess_move_t san_base_buf[256];

static const char *promo_letter(int t) {
    switch (t) {
    case KNIGHT: return "N";
    case BISHOP: return "B";
    case ROOK: return "R";
    case QUEEN: return "Q";
    default: return "?";
    }
}

/* Builds SAN without the trailing '+' / '#'. */
static void san_base(const chess_pos_t *p, const chess_move_t *m, char *out) {
    int n = 0;
    int8_t pc = p->b[m->from];
    int t = ptype(pc);

    if (m->flags & MFLAG_CASTLE) {
        out[n++] = 'O'; out[n++] = '-'; out[n++] = 'O';
        if (m->to < m->from) { out[n++] = '-'; out[n++] = 'O'; }
        out[n] = 0;
        return;
    }

    int capture = p->b[m->to] != 0 || (m->flags & MFLAG_EP);
    if (t == PAWN) {
        if (capture) {
            out[n++] = (char)('a' + (m->from & 7));
            out[n++] = 'x';
        }
        out[n++] = (char)('a' + (m->to & 7));
        out[n++] = (char)('1' + (m->to >> 3));
        if (m->promo) {
            out[n++] = '=';
            const char *pl = promo_letter(m->promo);
            out[n++] = pl[0];
        }
        out[n] = 0;
        return;
    }

    static const char pchar[7] = { 0, 0, 'N', 'B', 'R', 'Q', 'K' };
    out[n++] = pchar[t];

    /* disambiguation: are there other legal moves of the same piece type
     * from a different square to the same destination? */
    int count = gen_legal(p, san_base_buf, 256);
    int ff = m->from & 7, fr = m->from >> 3;
    int ambig = 0, same_file = 0, same_rank = 0;
    for (int i = 0; i < count; i++) {
        const chess_move_t *o = &san_base_buf[i];
        if (o->from == m->from || o->to != m->to) continue;
        if (ptype(p->b[o->from]) != t) continue;
        ambig = 1;
        if ((o->from & 7) == ff) same_file = 1;
        if ((o->from >> 3) == fr) same_rank = 1;
    }
    if (ambig) {
        if (!same_file) {
            out[n++] = (char)('a' + ff);
        } else if (!same_rank) {
            out[n++] = (char)('1' + fr);
        } else {
            out[n++] = (char)('a' + ff);
            out[n++] = (char)('1' + fr);
        }
    }
    if (capture) out[n++] = 'x';
    out[n++] = (char)('a' + (m->to & 7));
    out[n++] = (char)('1' + (m->to >> 3));
    out[n] = 0;
}

/* ------------------------------------------------------------------ */
/* Game state                                                          */
/* ------------------------------------------------------------------ */

#define CHESS_HIST_MAX 256
#define CHESS_UNDO_MAX 256

typedef struct {
    char text[12];
    uint16_t num;
    uint8_t color;
} chess_hist_t;

typedef struct {
    chess_pos_t pos;
    chess_move_t last;
    int last_valid;
    int result;
    int check;
    int hist_len;
} chess_snap_t;

static int chess_win = -1;
static chess_pos_t game_pos;
static chess_move_t last_move;
static int last_valid;
static int result = RES_NONE;
static int check;
static int hist_len;
static chess_hist_t hist[CHESS_HIST_MAX];
static int undo_n;
static chess_snap_t undo_stack[CHESS_UNDO_MAX];
static int bot_mode = 1;
static int bot_elo = BOT_ELO_DEFAULT;
static int flipped;
static int selected = -1;
static chess_move_t sel_moves[64];
static int sel_n;
static chess_move_t ui_moves[256];

/* ------------------------------------------------------------------ */
/* Game flow                                                           */
/* ------------------------------------------------------------------ */

static void update_status(void) {
    check = in_check(&game_pos, game_pos.side);
    int n = gen_legal(&game_pos, ui_moves, 256);
    if (n == 0) {
        if (check)
            result = (game_pos.side == WHITE) ? RES_BLACK_MATE : RES_WHITE_MATE;
        else
            result = RES_STALEMATE;
        return;
    }
    if (game_pos.halfmove >= 100) { result = RES_FIFTY; return; }
    if (insufficient_material(&game_pos)) { result = RES_MATERIAL; return; }
    result = RES_NONE;
}

static void hist_add(int num, int mover, const char *san, int res, int chk) {
    if (hist_len >= CHESS_HIST_MAX) {
        int drop = CHESS_HIST_MAX / 2;
        memmove(hist, hist + drop, (size_t)(hist_len - drop) * sizeof(hist[0]));
        hist_len -= drop;
        for (int i = 0; i < undo_n; i++) {
            undo_stack[i].hist_len -= drop;
            if (undo_stack[i].hist_len < 0) undo_stack[i].hist_len = 0;
        }
    }
    chess_hist_t *h = &hist[hist_len++];
    h->num = (uint16_t)num;
    h->color = (uint8_t)mover;
    int p = 0;
    while (san[p] && p < 9) { h->text[p] = san[p]; p++; }
    if (res == RES_WHITE_MATE || res == RES_BLACK_MATE) {
        if (p < 10) h->text[p++] = '#';
    } else if (chk) {
        if (p < 10) h->text[p++] = '+';
    }
    h->text[p] = 0;
}

static void new_game(void) {
    set_start_pos(&game_pos);
    last_move.from = last_move.to = last_move.promo = last_move.flags = 0;
    last_valid = 0;
    result = RES_NONE;
    check = 0;
    hist_len = 0;
    undo_n = 0;
    selected = -1;
    sel_n = 0;
}

/* Forward declaration: ui_apply() runs the AI reply when it is Black's turn. */
static void ui_apply(chess_move_t m);

static void ai_move(void) {
    if (!bot_mode || result != RES_NONE || game_pos.side != AI_COLOR) return;
    chess_pos_t p = game_pos;
    chess_move_t best;
    int depth, jitter, blunder, nlimit;
    bot_params(bot_elo, &depth, &jitter, &blunder, &nlimit);
    bot_rng ^= (uint32_t)game_pos.fullmove * 2654435761u ^
               (uint32_t)hist_len * 40503u ^ 0x9E3779B9u;
    if (blunder > 0 && (int)(bot_rand() % 100u) < blunder) {
        chess_move_t legal[256];
        int n = gen_legal(&p, legal, 256);
        if (n <= 0) return;
        best = legal[(int)(bot_rand() % (uint32_t)n)];
    } else {
        search_nodes = 0;
        search_limit = nlimit;
        if (!search_root(&p, &best, depth, jitter)) return;
    }
    ui_apply(best);
}

static void ui_apply(chess_move_t m) {
    if (result != RES_NONE) return;

    chess_snap_t snap;
    snap.pos = game_pos;
    snap.last = last_move;
    snap.last_valid = last_valid;
    snap.result = result;
    snap.check = check;
    snap.hist_len = hist_len;
    if (undo_n >= CHESS_UNDO_MAX) {
        int keep = CHESS_UNDO_MAX - 128;
        memmove(undo_stack, undo_stack + 128, (size_t)keep * sizeof(undo_stack[0]));
        undo_n = keep;
    }
    undo_stack[undo_n++] = snap;

    char san[12];
    int num = (int)game_pos.fullmove;
    int mover = game_pos.side;
    san_base(&game_pos, &m, san);

    chess_undo_t u;
    make_move(&game_pos, &m, &u);
    last_move = m;
    last_valid = 1;
    update_status();
    hist_add(num, mover, san, result, check);
    selected = -1;
    sel_n = 0;

    if (bot_mode && result == RES_NONE && game_pos.side == AI_COLOR) ai_move();
}

static void ui_undo(void) {
    if (undo_n <= 0) return;
    for (;;) {
        const chess_snap_t *s = &undo_stack[--undo_n];
        game_pos = s->pos;
        last_move = s->last;
        last_valid = s->last_valid;
        result = s->result;
        check = s->check;
        hist_len = s->hist_len;
        selected = -1;
        sel_n = 0;
        if (undo_n <= 0) break;
        if (!bot_mode) break;
        if (result == RES_NONE && game_pos.side == AI_COLOR) continue;
        break;
    }
}

static void set_bot_mode(int on) {
    if (on == bot_mode) return;
    bot_mode = on;
    selected = -1;
    sel_n = 0;
    if (bot_mode && result == RES_NONE && game_pos.side == AI_COLOR) ai_move();
}

static void set_bot_elo(int elo) {
    if (elo < BOT_ELO_MIN) elo = BOT_ELO_MIN;
    if (elo > BOT_ELO_MAX) elo = BOT_ELO_MAX;
    bot_elo = elo;
}

static void select_square(int sq) {
    selected = -1;
    sel_n = 0;
    int n = gen_legal(&game_pos, ui_moves, 256);
    for (int i = 0; i < n && sel_n < 64; i++) {
        if (ui_moves[i].from == sq) sel_moves[sel_n++] = ui_moves[i];
    }
    if (sel_n > 0) selected = sq;
}

static void board_click(int sq) {
    if (result != RES_NONE) return;
    if (bot_mode && game_pos.side == AI_COLOR) return;

    int8_t pc = game_pos.b[sq];
    int own = pc != 0 && pcolor(pc) == game_pos.side;

    if (selected >= 0) {
        if (sq == selected) {
            selected = -1;
            sel_n = 0;
            return;
        }
        for (int i = 0; i < sel_n; i++) {
            if (sel_moves[i].to != sq) continue;
            chess_move_t m = sel_moves[i];
            if (m.promo && m.promo != QUEEN) {
                for (int j = 0; j < sel_n; j++) {
                    if (sel_moves[j].from == m.from && sel_moves[j].to == m.to &&
                        sel_moves[j].promo == QUEEN) {
                        m = sel_moves[j];
                        break;
                    }
                }
            }
            selected = -1;
            sel_n = 0;
            ui_apply(m);
            return;
        }
        if (own) {
            select_square(sq);
        } else {
            selected = -1;
            sel_n = 0;
        }
        return;
    }
    if (own) select_square(sq);
}

/* ------------------------------------------------------------------ */
/* Layout                                                              */
/* ------------------------------------------------------------------ */

#define CHESS_ROWS 5

typedef struct {
    int w, h;
    int bs, cell;       /* board size (multiple of 8) and square size */
    int bx, by;         /* board top-left, relative to content origin */
    int px, pw;         /* side panel, relative to content origin */
    int sy, sh;         /* status card */
    int hy, hh;         /* history card */
    int row_y[CHESS_ROWS], row_h, row_gap;
    int hint_y;
} chess_layout_t;

static void chess_layout(int w, int h, chess_layout_t *L) {
    L->w = w;
    L->h = h;
    int avail_h = h - 24;
    int avail_w = w - 250;
    int bs = avail_h < avail_w ? avail_h : avail_w;
    if (bs < 96) bs = 96;
    bs -= bs % 8;
    L->bs = bs;
    L->cell = bs / 8;
    L->bx = 12;
    L->by = (h - bs) / 2;
    if (L->by < 10) L->by = 10;
    L->px = L->bx + bs + 16;
    L->pw = w - L->px - 12;
    if (L->pw < 80) L->pw = 80;

    L->sy = L->by;
    L->sh = 86;
    L->row_h = 28;
    L->row_gap = 5;
    L->hint_y = L->by + bs - 10;
    int total = CHESS_ROWS * L->row_h + (CHESS_ROWS - 1) * L->row_gap;
    int y0 = L->hint_y - 8 - total;
    for (int i = 0; i < CHESS_ROWS; i++)
        L->row_y[i] = y0 + i * (L->row_h + L->row_gap);
    L->hy = L->sy + L->sh + 10;
    L->hh = y0 - 10 - L->hy;
    if (L->hh < 0) L->hh = 0;
}

static void row_rect(const chess_layout_t *L, int i, int *x, int *y, int *w, int *h) {
    *x = L->px;
    *y = L->row_y[i];
    *w = L->pw;
    *h = L->row_h;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

#define SQ_LIGHT 0xEADBB5
#define SQ_DARK  0x8A5A3C

static void sq_to_rc(int sq, int *r, int *c) {
    int f = sq & 7, rk = sq >> 3;
    if (!flipped) {
        *r = 7 - rk;
        *c = f;
    } else {
        *r = rk;
        *c = 7 - f;
    }
}

static int rc_to_sq(int r, int c) {
    if (!flipped) return (7 - r) * 8 + c;
    return r * 8 + (7 - c);
}

static void draw_side_disc(int cx, int cy, int r, int side) {
    if (side == WHITE) {
        console_circle(cx, cy, r, 0xF7F0E1);
        console_ring(cx, cy, r, 2, 0x5B4636);
    } else {
        console_circle(cx, cy, r, 0x261F1B);
        console_ring(cx, cy, r, 2, 0x9A8270);
    }
}

static void draw_piece(int cx, int cy, int cell, int8_t pc) {
    static const char letters[7] = { 0, 'P', 'N', 'B', 'R', 'Q', 'K' };
    int t = ptype(pc);
    int r = (cell * 36) / 100;
    if (r < 7) r = 7;
    int white = pc > 0;
    char s[2];
    s[0] = letters[t];
    s[1] = 0;

    console_circle_alpha(cx + 1, cy + 2, r, 0x000000, 75);

    if (white) {
        console_circle(cx, cy, r, 0xF6EFE0);
        console_ring(cx, cy, r, 2, 0x4D382A);
        console_ring_alpha(cx, cy, r - 3, 1,
                           (t == KING || t == QUEEN) ? 0xC0912F : 0xC8B79C, 220);
        if (cell >= 36) ui_text_c(cx, cy - 9, s, 0x33261C, 2);
        else ui_text_c(cx, cy - 4, s, 0x33261C, 1);
    } else {
        console_circle(cx, cy, r, 0x261F1B);
        console_ring(cx, cy, r, 2, 0x0D0A08);
        console_ring_alpha(cx, cy, r - 3, 1,
                           (t == KING || t == QUEEN) ? 0xD9B25A : 0x7C6858, 220);
        if (cell >= 36) ui_text_c(cx, cy - 9, s, 0xF8EEDC, 2);
        else ui_text_c(cx, cy - 4, s, 0xF8EEDC, 1);
    }
}

static void draw_board(const ui_theme_t *th, const chess_layout_t *L, int ox, int oy) {
    (void)th;
    int bx = ox + L->bx, by = oy + L->by, bs = L->bs, cell = L->cell;
    uint32_t frame = ui_mix(SQ_DARK, 0x000000, 85);

    console_shadow(bx - 6, by - 6, bs + 12, bs + 12, 12, 4, 12, 75);
    console_round(bx - 8, by - 8, bs + 16, bs + 16, 10, frame);
    console_round_border(bx - 8, by - 8, bs + 16, bs + 16, 10, 1,
                         ui_mix(frame, 0xFFFFFF, 50), 110);
    console_rect(bx, by, bs, bs, SQ_LIGHT);

    int check_sq = check ? find_king(&game_pos, game_pos.side) : -1;

    for (int dr = 0; dr < 8; dr++) {
        for (int dc = 0; dc < 8; dc++) {
            int sq = rc_to_sq(dr, dc);
            int sx = bx + dc * cell, sy = by + dr * cell;
            uint32_t col = (((sq >> 3) + (sq & 7)) & 1) ? SQ_LIGHT : SQ_DARK;
            console_rect(sx, sy, cell, cell, col);

            if (ui_hover(sx, sy, cell, cell))
                console_rect_alpha(sx, sy, cell, cell, 0xFFFFFF, 28);

            if (last_valid && (sq == last_move.from || sq == last_move.to))
                console_rect_alpha(sx, sy, cell, cell, 0xFFD84A, 82);

            if (sq == selected) {
                console_rect_alpha(sx, sy, cell, cell, 0x2FBF71, 100);
                console_rect(sx, sy, cell, 2, 0x1E8E52);
                console_rect(sx, sy + cell - 2, cell, 2, 0x1E8E52);
                console_rect(sx, sy, 2, cell, 0x1E8E52);
                console_rect(sx + cell - 2, sy, 2, cell, 0x1E8E52);
            }

            if (sq == check_sq) {
                int cx = sx + cell / 2, cy = sy + cell / 2;
                console_rect_alpha(sx, sy, cell, cell, 0xE53935, 62);
                console_circle_alpha(cx, cy, (cell * 46) / 100, 0xE53935, 95);
                console_circle_alpha(cx, cy, (cell * 30) / 100, 0xE53935, 95);
            }
        }
    }

    /* legal destination markers */
    if (selected >= 0 && result == RES_NONE) {
        for (int i = 0; i < sel_n; i++) {
            int to = sel_moves[i].to;
            int dup = 0;
            for (int j = 0; j < i; j++) {
                if (sel_moves[j].to == to) { dup = 1; break; }
            }
            if (dup) continue;
            int rr, cc;
            sq_to_rc(to, &rr, &cc);
            int cx = bx + cc * cell + cell / 2;
            int cy = by + rr * cell + cell / 2;
            int occupied = game_pos.b[to] != 0 || (sel_moves[i].flags & MFLAG_EP);
            uint32_t mc = (((to >> 3) + (to & 7)) & 1) ? 0x123A2A : 0x0F2E22;
            if (occupied) {
                int thick = cell / 14;
                if (thick < 2) thick = 2;
                console_ring_alpha(cx, cy, (cell * 40) / 100, thick, mc, 140);
            } else {
                int rad = (cell * 15) / 100;
                if (rad < 3) rad = 3;
                console_circle_alpha(cx, cy, rad, mc, 135);
            }
        }
    }

    /* pieces */
    for (int sq = 0; sq < 64; sq++) {
        int8_t pc = game_pos.b[sq];
        if (pc == 0) continue;
        int rr, cc;
        sq_to_rc(sq, &rr, &cc);
        draw_piece(bx + cc * cell + cell / 2, by + rr * cell + cell / 2, cell, pc);
    }

    /* coordinates */
    for (int dc = 0; dc < 8; dc++) {
        int file = flipped ? 7 - dc : dc;
        int rr, cc;
        sq_to_rc(file, &rr, &cc);   /* rank 1 square of this file */
        int sx = bx + cc * cell, sy = by + rr * cell;
        char fb[2];
        fb[0] = (char)('a' + file);
        fb[1] = 0;
        uint32_t col = (file & 1) ? 0x5B4130 : 0xEADBB5;
        int tw = 8;
        ui_text(sx + cell - tw - 4, sy + cell - 11, fb, col, 1);
    }
    for (int dr = 0; dr < 8; dr++) {
        int rank = flipped ? dr : 7 - dr;
        int rr, cc;
        sq_to_rc(rank * 8, &rr, &cc);   /* a-file square of this rank */
        int sx = bx + cc * cell, sy = by + rr * cell;
        char rb[2];
        rb[0] = (char)('1' + rank);
        rb[1] = 0;
        uint32_t col = (rank & 1) ? 0x5B4130 : 0xEADBB5;
        ui_text(sx + 4, sy + 4, rb, col, 1);
    }
}

static void draw_panel(const ui_theme_t *th, const chess_layout_t *L, int ox, int oy) {
    int px = ox + L->px, sy = oy + L->sy, pw = L->pw;

    /* ---- status card ---- */
    const char *title = "";
    const char *sub = "";
    const char *sub2 = "";
    const char *badge = 0;
    uint32_t title_col = th->text;
    int danger = 0;
    char movebuf[48];
    {
        int p = 0;
        const char *a = "Move ";
        while (*a) movebuf[p++] = *a++;
        p += ui_itoa(game_pos.fullmove, movebuf + p);
        const char *b = bot_mode ? "  |  Bot " : "  |  Two players";
        while (*b) movebuf[p++] = *b++;
        if (bot_mode) p += ui_itoa(bot_elo, movebuf + p);
        movebuf[p] = 0;
    }
    switch (result) {
    case RES_WHITE_MATE:
        title = "Checkmate"; sub = "White wins"; sub2 = "Press N for a new game";
        badge = "1-0"; title_col = th->accent_hi; break;
    case RES_BLACK_MATE:
        title = "Checkmate"; sub = "Black wins"; sub2 = "Press N for a new game";
        badge = "0-1"; title_col = th->accent_hi; break;
    case RES_STALEMATE:
        title = "Stalemate"; sub = "Draw"; sub2 = "Press N for a new game";
        badge = "1/2"; title_col = th->accent_hi; break;
    case RES_FIFTY:
        title = "Draw"; sub = "50-move rule"; sub2 = "Press N for a new game";
        badge = "1/2"; title_col = th->accent_hi; break;
    case RES_MATERIAL:
        title = "Draw"; sub = "Insufficient material"; sub2 = "Press N for a new game";
        badge = "1/2"; title_col = th->accent_hi; break;
    default:
        if (check) {
            title = "Check"; title_col = th->danger_hi; danger = 1;
            sub = (game_pos.side == WHITE) ? "White to move" : "Black to move";
            sub2 = movebuf;
        } else {
            title = (game_pos.side == WHITE) ? "White to move" : "Black to move";
            sub = movebuf;
            sub2 = "Click a piece to move";
        }
        break;
    }

    ui_card(px, sy, pw, L->sh, 12);
    if (danger) console_round_border(px, sy, pw, L->sh, 12, 1, th->danger, 190);
    else if (result != RES_NONE)
        console_round_border(px, sy, pw, L->sh, 12, 1, th->accent, 190);

    ui_text_fit_c(px + pw / 2 - 8, sy + 18, pw - 28, title, title_col, 2);
    if (badge) {
        int bw = 34, bh = 18;
        int bx = px + pw - bw - 10, by = sy + 12;
        console_round(bx, by, bw, bh, 7, th->accent_soft2);
        ui_text_c(bx + bw / 2, by + 5, badge, th->accent_hi, 1);
    } else {
        draw_side_disc(px + pw - 16, sy + 21, 6, game_pos.side);
    }
    ui_text_fit_c(px + pw / 2, sy + 45, pw - 24, sub, th->text_dim, 1);
    ui_text_fit_c(px + pw / 2, sy + 62, pw - 24, sub2, th->text_mute, 1);

    /* ---- move history card ---- */
    int hy = oy + L->hy, hh = L->hh;
    if (hh >= 44) {
        ui_card(px, hy, pw, hh, 12);
        int hdr = 26;
        ui_text(px + 12, hy + 9, "Move history", th->text_mute, 1);
        console_rect(px + 10, hy + 24, pw - 20, 1, th->border);

        int avail = hh - hdr - 6;
        int max_rows = avail > 0 ? avail / 20 : 0;
        if (max_rows > 8) max_rows = 8;
        if (max_rows < 1) {
            /* too small for any rows */
        } else if (hist_len == 0) {
            int cy = hy + hdr + avail / 2;
            ui_text_c(px + pw / 2, cy - 10, "No moves yet", th->text_mute, 1);
            ui_text_c(px + pw / 2, cy + 6, "White moves first", th->text_mute, 1);
        } else {
            int rows = hist_len < max_rows ? hist_len : max_rows;
            int row_h = avail / rows;
            if (row_h > 28) row_h = 28;
            int y0 = hy + hdr + (avail - rows * row_h) / 2;
            int first = hist_len - rows;
            for (int i = 0; i < rows; i++) {
                const chess_hist_t *e = &hist[first + i];
                int ry = y0 + i * row_h;
                int is_last = (first + i == hist_len - 1);
                if (is_last)
                    console_round(px + 6, ry, pw - 12, row_h, 6, th->accent_soft);
                char nb[10];
                int q = ui_itoa(e->num, nb);
                nb[q++] = '.';
                if (e->color == BLACK) { nb[q++] = '.'; nb[q++] = '.'; }
                nb[q] = 0;
                ui_text(px + 12, ry + (row_h - 8) / 2, nb,
                        is_last ? th->text_dim : th->text_mute, 1);
                ui_text_fit(px + 56, ry + (row_h - 16) / 2 - 1, pw - 66, e->text,
                            is_last ? th->accent_hi : th->text, 2);
            }
        }
    }

    /* ---- controls ---- */
    int rx, ry, rw, rh;
    /* row 0: play mode — In Person (two humans) or Play Bot (with Elo) */
    row_rect(L, 0, &rx, &ry, &rw, &rh);
    {
        int sx = ox + rx, syy = oy + ry;
        int w1 = (rw - 4) / 2, w2 = rw - w1 - 4;
        ui_button(sx, syy, w1, rh, "In Person",
                  bot_mode ? UI_BTN_NORMAL : UI_BTN_PRIMARY,
                  ui_hover(sx, syy, w1, rh));
        ui_button(sx + w1 + 4, syy, w2, rh, "Play Bot",
                  bot_mode ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
                  ui_hover(sx + w1 + 4, syy, w2, rh));
    }
    /* row 1: bot Elo picker (100..3200) */
    row_rect(L, 1, &rx, &ry, &rw, &rh);
    {
        int sx = ox + rx, syy = oy + ry;
        int sw = 30, vw = rw - 2 * sw - 8;
        int style_m = bot_mode ? UI_BTN_NORMAL : UI_BTN_DISABLED;
        ui_button(sx, syy, sw, rh, "-", style_m, bot_mode && ui_hover(sx, syy, sw, rh));
        char eb[20]; int ep = 0;
        const char *pre = "Elo "; while (*pre) eb[ep++] = *pre++;
        ep += ui_itoa(bot_elo, eb + ep);
        eb[ep] = 0;
        ui_button(sx + sw + 4, syy, vw, rh, eb,
                  bot_mode ? UI_BTN_SOFT : UI_BTN_DISABLED,
                  bot_mode && ui_hover(sx + sw + 4, syy, vw, rh));
        ui_button(sx + rw - sw, syy, sw, rh, "+", style_m,
                  bot_mode && ui_hover(sx + rw - sw, syy, sw, rh));
    }
    /* row 2: New Game */
    row_rect(L, 2, &rx, &ry, &rw, &rh);
    ui_button(ox + rx, oy + ry, rw, rh, "New Game", UI_BTN_PRIMARY,
              ui_hover(ox + rx, oy + ry, rw, rh));
    /* row 3: Undo */
    row_rect(L, 3, &rx, &ry, &rw, &rh);
    ui_button(ox + rx, oy + ry, rw, rh, "Undo",
              undo_n > 0 ? UI_BTN_NORMAL : UI_BTN_DISABLED,
              ui_hover(ox + rx, oy + ry, rw, rh));
    /* row 4: Flip Board */
    row_rect(L, 4, &rx, &ry, &rw, &rh);
    ui_button(ox + rx, oy + ry, rw, rh, "Flip Board", UI_BTN_NORMAL,
              ui_hover(ox + rx, oy + ry, rw, rh));
    if (L->bs >= 240)
        ui_text_fit_c(px + pw / 2, oy + L->hint_y, pw,
                      "N new U undo F flip M mode", th->text_mute, 1);
}

static void chess_draw(int id, int x, int y, int w, int h) {
    (void)id;
    if (w < 40 || h < 40) return;
    const ui_theme_t *th = ui_theme();
    chess_layout_t L;
    chess_layout(w, h, &L);
    draw_board(th, &L, x, y);
    draw_panel(th, &L, x, y);
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

static void chess_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    if (w <= 0 || h <= 0) return;
    chess_layout_t L;
    chess_layout(w, h, &L);

    if (lx >= L.px && lx < L.px + L.pw) {
        int rx, ry, rw, rh;
        for (int row = 0; row < CHESS_ROWS; row++) {
            row_rect(&L, row, &rx, &ry, &rw, &rh);
            if (ly < ry || ly >= ry + rh) continue;
            if (row == 0) {
                int w1 = (rw - 4) / 2;
                set_bot_mode(lx < rx + w1 ? 0 : 1);
            } else if (row == 1) {
                if (!bot_mode) return;
                int sw = 30;
                if (lx < rx + sw) set_bot_elo(bot_elo - 100);
                else if (lx >= rx + rw - sw) set_bot_elo(bot_elo + 100);
                else {
                    static const int presets[] = { 100, 250, 500, 800, 1200, 1600, 2000, 2400, 2800, 3200 };
                    int np = (int)(sizeof(presets) / sizeof(presets[0]));
                    int pick = presets[0];
                    for (int i = 0; i < np; i++) {
                        if (presets[i] > bot_elo) { pick = presets[i]; break; }
                    }
                    set_bot_elo(pick);
                }
            } else if (row == 2) {
                new_game();
            } else if (row == 3) {
                ui_undo();
            } else if (row == 4) {
                flipped = !flipped;
            }
            return;
        }
    }

    int rx = lx - L.bx, ry = ly - L.by;
    if (rx < 0 || ry < 0 || rx >= L.bs || ry >= L.bs) return;
    int dc = rx / L.cell, dr = ry / L.cell;
    if (dc < 0 || dc > 7 || dr < 0 || dr > 7) return;
    board_click(rc_to_sq(dr, dc));
}

static void chess_key(int id, int k) {
    (void)id;
    if (k == 'n' || k == 'N') {
        new_game();
    } else if (k == 'u' || k == 'U' || k == 26) {   /* Ctrl+Z = 26 */
        ui_undo();
    } else if (k == 'f' || k == 'F') {
        flipped = !flipped;
    } else if (k == 'm' || k == 'M' || k == 'c' || k == 'C') {
        set_bot_mode(!bot_mode);
    } else if (k == '-' || k == '_') {
        set_bot_elo(bot_elo - 100);
    } else if (k == '=' || k == '+') {
        set_bot_elo(bot_elo + 100);
    } else if (k == 27) {                            /* Esc: deselect */
        selected = -1;
        sel_n = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

int chess_open(void) {
    if (chess_win >= 0 && wm_is_open_as(chess_win, "Chess")) {
        wm_focus(chess_win);
        return chess_win;
    }
    chess_win = -1;
    bot_mode = 1;
    bot_elo = BOT_ELO_DEFAULT;
    bot_rng = 0x2545F491u;
    flipped = 0;
    new_game();
    chess_win = wm_open("Chess", 140, 110, 736, 520, chess_draw, chess_key, chess_click);
    if (chess_win >= 0) wm_set_icon(chess_win, UI_ICON_CHESS);
    return chess_win;
}

int chess_id(void) {
    return chess_win;
}
