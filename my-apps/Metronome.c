/* SPDX-License-Identifier: Apache-2.0 */
#include "ui.h"
#include "icons.h"

#define MT_TICK 10
#define MT_BPM_MIN 40
#define MT_BPM_MAX 220
#define MT_RGB(r, g, b) ((u16)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define MT_IDLE_COL MT_RGB(40, 44, 60)
#define MT_BEAT_COL MT_RGB(70, 210, 130)
#define MT_ACCENT_COL MT_RGB(250, 175, 45)

typedef struct {
    u32 next_beat_ms, flash_until_ms;
    u16 bpm;
    u8 running, beats_per_bar, cur_beat, flashing;
    lv_obj_t *l_bpm, *l_beat, *l_sig, *beat_dot;
    lv_obj_t *b_minus, *b_plus, *b_sig, *b_start;
    lv_timer_t *timer;
    char t_bpm[TXT_MAX], t_beat[TXT_MAX], t_sig[TXT_MAX], t_start[TXT_MAX];
} Mt;

static u32 mt_interval_ms(const Mt *s) {
    return 60000u / (u32)s->bpm;
}

static void mt_render(Mt *s) {
    char b[TXT_MAX];
    putn(b, s->bpm, 1);
    set_txt(s->l_bpm, s->t_bpm, b);

    char sig[16];
    sig[0] = (char)('0' + s->beats_per_bar);
    sig[1] = '/';
    sig[2] = '4';
    sig[3] = '\0';
    set_txt(s->l_sig, s->t_sig, sig);

    if (!s->running) {
        set_txt(s->l_beat, s->t_beat, "Stopped");
        set_txt(s->b_start, s->t_start, "Start");
    } else {
        char bt[16];
        bt[0] = 'B'; bt[1] = 'e'; bt[2] = 'a'; bt[3] = 't'; bt[4] = ' ';
        bt[5] = (char)('1' + (s->cur_beat % s->beats_per_bar));
        bt[6] = '\0';
        set_txt(s->l_beat, s->t_beat, bt);
        set_txt(s->b_start, s->t_start, "Stop");
    }
}

static void mt_trigger_beat(Mt *s, u32 now) {
    int is_accent = ((s->cur_beat % s->beats_per_bar) == 0);
    motor_once(is_accent ? 3 : 1, 1);
    set_bg_color(s->beat_dot, is_accent ? MT_ACCENT_COL : MT_BEAT_COL);
    s->flashing = 1;
    s->flash_until_ms = now + 90u;
    mt_render(s);
    s->cur_beat = (u8)((s->cur_beat + 1) % s->beats_per_bar);
}

static void mt_tick(lv_timer_t *t) {
    Mt *s = (Mt *)timer_user_data(t);
    u32 now = lv_tick_get();

    if (s->flashing && (i32)(now - s->flash_until_ms) >= 0) {
        s->flashing = 0;
        set_bg_color(s->beat_dot, MT_IDLE_COL);
    }

    if (!s->running) return;

    u32 iv = mt_interval_ms(s);
    int steps = 0;
    while ((i32)(now - s->next_beat_ms) >= 0 && steps < 4) {
        mt_trigger_beat(s, now);
        s->next_beat_ms += iv;
        steps++;
    }
    if (steps == 4 && (i32)(now - s->next_beat_ms) >= 0) {
        s->next_beat_ms = now + iv;
    }
}

static void mt_event(lv_event_t *e) {
    Mt *s = (Mt *)lv_event_get_user_data(e);
    lv_obj_t *t = lv_event_get_target(e);
    u32 code = lv_event_get_code(e);
    u32 now = lv_tick_get();
    if (code != EV_PRESSED) return;

    if (t == s->b_minus) {
        if (s->bpm > MT_BPM_MIN) s->bpm = (u16)(s->bpm - 5);
        mt_render(s);
    } else if (t == s->b_plus) {
        if (s->bpm < MT_BPM_MAX) s->bpm = (u16)(s->bpm + 5);
        mt_render(s);
    } else if (t == s->b_sig) {
        if (s->beats_per_bar == 4) s->beats_per_bar = 3;
        else if (s->beats_per_bar == 3) s->beats_per_bar = 6;
        else s->beats_per_bar = 4;
        s->cur_beat = 0;
        mt_render(s);
    } else if (t == s->b_start) {
        if (!s->running) {
            s->running = 1;
            s->cur_beat = 0;
            s->next_beat_ms = now;
            mt_trigger_beat(s, now);
            s->next_beat_ms = now + mt_interval_ms(s);
        } else {
            s->running = 0;
            s->flashing = 0;
            set_bg_color(s->beat_dot, MT_IDLE_COL);
            mt_render(s);
        }
    }
}

static void *mt_create(lv_obj_t *root) {
    Mt *s = (Mt *)app_malloc(sizeof(Mt));
    if (!s) return 0;
    fill8(s, 0, sizeof(Mt));
    s->bpm = 120;
    s->beats_per_bar = 4;

    mk_text(root, 0, 18, 256, FT_SMALL, C_MUTED, ALIGN_CENTER, "BPM");
    s->l_bpm = mk_text(root, 0, 44, 256, FT_BTN, C_WHITE, ALIGN_CENTER, "120");
    s->l_beat = mk_text(root, 0, 92, 256, FT_SMALL, C_WHITE, ALIGN_CENTER, "Stopped");

    s->beat_dot = mk_box(root, 96, 128, 64, 64, 32, MT_IDLE_COL);
    lv_obj_clear_flag(s->beat_dot, FL_CLICKABLE);

    mk_text(root, 24, 206, 90, ROBOTO_MEDIUM(10), C_MUTED, ALIGN_LEFT, "Time Sig");
    s->l_sig = mk_text(root, 24, 222, 90, FT_SMALL, C_WHITE, ALIGN_LEFT, "4/4");
    s->b_sig = mk_pill(root, 136, 210, 96, "Meter", 0, mt_event, s);

    s->b_minus = mk_pill(root, 16, 272, 106, "-5 BPM", 0, mt_event, s);
    s->b_plus  = mk_pill(root, 134, 272, 106, "+5 BPM", 0, mt_event, s);
    s->b_start = mk_pill(root, 28, 336, 200, "Start", 0, mt_event, s);

    s->timer = lv_timer_create(mt_tick, MT_TICK, s);
    mt_render(s);
    return s;
}

static int mt_back(void *st) { (void)st; return 0; }
static void mt_destroy(void *st) {
    Mt *s = (Mt *)st;
    if (s->timer) lv_timer_del(s->timer);
    s->timer = 0;
    app_free(s);
}

APP_EXPORT(metronome, "Metronome", &ICON_METRO, mt_create, mt_back, mt_destroy)
