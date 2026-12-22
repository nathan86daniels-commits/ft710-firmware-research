/* Touch (rewritten 19 Dec 2026, our own code). One hook: start.S hit_hook at 0x20120DE0, where the firmware asks "which key is at
   (x, y)?" for one finished press. By then it has checked the finger pressure (0x201032F0) and applied the radio's own touch
   calibration (0x20103060), so x, y are true screen positions. The old hook (0x2010370C) saw every raw reading before both:
   bad readings used up presses, and positions we had moved were calibrated a second time (the owner's radio: MULTI -> ATT, D-MODE
   -> 3DSS or dead; the simulator's panel is perfect, so it never showed there).
   touch_hit returns the key code the firmware should use (0x1000 | key), NOKEY for a press that is ours, or ASK: the firmware
   looks the press up itself at xy[0], xy[1] (moved only where our layout shows its key somewhere else).
   19 Dec (docs/display.md): stock asks again whenever the panel loses contact for a moment during a press (events 4 / 6,
   or a release + press inside ~1 frame), and each time it sends MAIN another UP + DOWN. So ours acts ONCE per press: a look-up
   counts only when it comes from a new press (event 2) or a quick tap (event 5) AND the finger was not down in the last
   T_GAP us (kernel clock 0x20800408, not our frame count: that stops on screens without the meter). Anything else -> NOKEY:
   no action, no second DOWN. Stock's own single reading is left alone (no raw hook any more, as b44j). */
#include <stdint.h>
#define B8(a)   (*(volatile uint8_t *)(a))
#define VDC     0xFCFF7400u
#define REG(o)  (*(volatile uint32_t *)(VDC + (o)))
#define MENU_OPEN (B8(0x20800483u) != 0)                  /* the FUNC page */
#define SCREEN  B8(0x208F0B2Au)                          /* the message type on show: 0x20 / 0x3x normal + pop-ups, 0x40 and up menus, keypads, lists */
#define ASK   (-1)
#define NOKEY 0x1FF
#define SYS_US (*(volatile unsigned *)0x20800408u)       /* kernel time in us (+10000 per 10 ms tick) */
#define TP_DOWN (*(volatile int *)0x20800030u)          /* stock: the touch panel's "down reported" flag (0x20102138, S) */
#define RET_PRESS 0x20121594u                            /* 0x201214B0's return addresses after 'bl 0x20120DE0': event 2 (press) */
#define RET_TAP   0x201216B0u                            /* event 5 (down and up between two reads); 0x2012164C / 0x20121724 = re-contact */
#define T_GAP 120000u                                    /* a new press needs the finger up for at least 120 ms */
extern int lean_panel_on(void), lean_txing(void), lean_panel_h(void), lean_dsp_on(void); extern void lean_meter_toggle(void); extern unsigned lean_frames;
extern volatile int sk_stock, sk_seen; extern int lean_sk_action(int k, uint16_t *code); extern void lean_sk_cycle(int j);
extern void lean_sk_page_release(int long_press);

static int popup_at(int px, int py)                      /* does a pop-up cover this point? (the pop-up layer's pixels round it) */
{
    uint32_t a = REG(0x300 + 0x0C), st = (REG(0x300 + 0x10) >> 16) & 0x7FFF, ab8 = REG(0x300 + 0x3C);
    int key_on = REG(0x300 + 0x38) & 1, vw = REG(0x300 + 0x24) & 0x7FF, hw = REG(0x300 + 0x28) & 0x7FF;
    if (!a || st < 400 || (a & 1) || !((a >= 0x60000000u && a < 0x60A00000u) || (a >= 0x20000000u && a < 0x20A00000u))) return 0;
    uint16_t key = (uint16_t)((((ab8 & 0xFF) >> 3) << 11) | ((((ab8 >> 16) & 0xFF) >> 2) << 5) | (((ab8 >> 8) & 0xFF) >> 3));
    int n = 0;
    for (int y = py - 8; y <= py + 8; y += 4) for (int x = px - 8; x <= px + 8; x += 4) {
        if (x < 0 || y < 0 || x >= 800 || y >= 480 || x >= hw || y >= vw) continue;
        if (!key_on || *(volatile uint16_t *)(a + (uint32_t)y * st + (uint32_t)x * 2) != key) n++;
    }
    return n >= 13;                                       /* at least half of 25 (a mouse pointer or a thin line is not a pop-up) */
}
static volatile int pg_down, pg_long; static volatile unsigned pg_t0;
static volatile int lv_down; static volatile unsigned lv_t0;   /* 19 Dec: the LEVEL key held ~0.8 s = AUTO LEVEL on / off (the tap itself works as always) */
static volatile unsigned t_down;                         /* SYS_US when the finger was last seen down */
void lean_touch_tick(void)                               /* every frame (panel.c meter_tick): the PAGE key held / let go */
{
    if (TP_DOWN) t_down = SYS_US;                         /* a hold keeps the press "not new" */
    if (lv_down) { extern void lean_auto_toggle(void); if (!TP_DOWN) lv_down = 0; else if (lean_frames - lv_t0 >= 25) { lv_down = 0; lean_auto_toggle(); } }
    if (!pg_down) return;
    if (TP_DOWN) { if (!pg_long && lean_frames - pg_t0 >= 25) { pg_long = 1; lean_sk_page_release(1); } return; }   /* ~0.8 s: setup on/off now */
    if (!pg_long) lean_sk_page_release(0);                /* a short press: next page (or leave setup) on release */
    pg_down = 0;
}
volatile int tv_n, tv_skip;                              /* readout: look-ups, look-ups that were not a new press */
/* what the last press was (panel.c shows it on the screen while this is being proven on the radio) */
volatile int tv_x, tv_y, tv_rx, tv_ry, lean_tc; volatile unsigned tv_fr = 0x80000000u;

static int soft_key(int *xy)                              /* a press on our soft-key row */
{
    int k = xy[0] * 6 / 800; uint16_t code = 0;
    int kind = lean_sk_action(k, &code);                  /* once per press: hit() lets only a new press through */
    switch (kind) {
    case 2: xy[0] = code * 800 / 6 + 66; xy[1] = 450; return ASK;   /* K_STOCK: Yaesu's own key `code` of this row: its code, its rules */
    case 3: if (code == 0x00D0) { lv_down = 1; lv_t0 = lean_frames; }
        return lean_txing() ? NOKEY : 0x1000 | code;            /* K_FUNC: the FUNC item's own key code */
    case 1: pg_down = 1; pg_long = 0; pg_t0 = lean_frames; break;   /* PAGE: timed by lean_touch_tick */
    case 4: lean_sk_cycle(k); break;                                /* BUTTON SETUP */
    case 5: { extern void lean_swr_key(void); lean_swr_key(); break; }
    case 10: { extern void lean_avg_key(int k); lean_avg_key(k); break; }
    case 9: { extern void cw_toggle(void); cw_toggle(); break; }
    }
    return NOKEY;
}
static int hit(int *xy, int fresh)
{
    int x = xy[0], y = xy[1];
    if (MENU_OPEN || SCREEN >= 0x40 || x < 0 || x >= 800 || y < 0 || y >= 480) return ASK;
    if (!fresh) { tv_skip++; return NOKEY; }              /* the same press again (contact lost for a moment): no action, no new DOWN */
    if (popup_at(x, y)) {                                 /* a pop-up is under the finger: the firmware's, where it draws it */
        if (lean_dsp_on() && x >= 440 && y >= 198 && y < 348) xy[1] = y - 20;   /* the knob panel: we draw it 20 px lower */
        return ASK;
    }
    { extern int lean_swr_on(void), lean_swr_busy(void); extern void lean_swr_touch(int k);   /* the SWR page */
      if (lean_swr_on()) {
          if (y >= 420) { lean_swr_touch(x * 6 / 800); return NOKEY; }
          if (y >= 222 || lean_swr_busy()) { lean_swr_touch(-1); return NOKEY; }              /* scanning: any touch stops it */
      } }
    if (!lean_panel_on()) return ASK;
    { extern int lean_avg_touch(int x, int y); if (lean_avg_touch(x, y)) return NOKEY; }   /* the AVERAGE pop-out */
    if (y >= 420) return sk_seen && !sk_stock ? soft_key(xy) : ASK;
    if (y >= lean_panel_h() || y >= 220) return ASK;
    if (y >= 150) { xy[1] = y - 22 < 128 ? 128 : y - 22; return ASK; }       /* ATT row + filter box: 22 px higher in the firmware */
    /* top panel: meter 0-437, VFO-A digits y < 46, its badges 46-70, LEVEL 704-795 x 73-100, VFO-B below (panel.c MW_, YBA, YVB) */
    if (x < 436) { lean_meter_toggle(); return NOKEY; }
    if (y < 46) { xy[1] = 50; return ASK; }                                  /* VFO-A digits */
    if (y < 71) { xy[0] = 330; xy[1] = 66; return ASK; }                     /* VFO-A badges: MODE window */
    if (x >= 704 && y >= 73 && y < 101) { xy[0] = 688 + (x - 704) * 112 / 92; xy[1] = 93 + (y - 73) * 32 / 28; return ASK; }  /* the FUNC knob box */
    if (x < 700) { xy[0] = 489 + (x > 440 ? (x - 440) * 197 / 260 : 0); xy[1] = 108; return ASK; }  /* VFO-B */
    return NOKEY;
}
int touch_hit(int *xy, unsigned ret)                     /* start.S hit_hook, on its own stack; ret = the stock caller's return address */
{
    unsigned now = SYS_US;
    int fresh = (ret == RET_PRESS || ret == RET_TAP) && now - t_down >= T_GAP;
    t_down = now;
    tv_x = xy[0]; tv_y = xy[1]; tv_rx = *(volatile uint16_t *)0x20800076u; tv_ry = *(volatile uint16_t *)0x20800078u; tv_fr = lean_frames; tv_n++;
    int r = hit(xy, fresh); if (r != ASK) lean_tc = r; return r;
}
