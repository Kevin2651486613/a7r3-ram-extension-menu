#include "a7r3_gesture.h"
#include "a7r3_input.h"
#include "a7r3_pb_focus.h"
#include "a7r3_menu_touch.h"
#include "a7r3_lut_view.h"
#include "a7r3_display_cal.h"
#include "a7r3_sys.h"

#define SWIPE_MIN_DX            80
#define SWIPE_MAX_MS            400u
#define SWIPE_COOLDOWN_MS       300u

#define FN_OPEN_START_Y         380
#define FN_SWIPE_MIN_DY         75
#define FN_SWIPE_MAX_MS         450u

#define PINCH_MIN_ANCHOR_PX     28
#define PINCH_ENTER_STEP_PX     14
#define PINCH_STEP_PX           22
#define PINCH_FAR_PX            120
#define PINCH_COOLDOWN_MS       50u
#define PINCH_PROP_COOLDOWN_MS  32u
#define PINCH_ENTER_COOLDOWN_MS 180u
#define PINCH_MIN_RATIO         0x64   /* Verified A7R3 v3.10: 100 = 1.00x */
#define FINGER_STALE_MS         1500u

#define TAP_MAX_MOVE_PX         36
#define TAP_MAX_MS              450u
#define TAP_COOLDOWN_MS         450u
#define PINCH_EXIT_GRP_COOLDOWN_MS 500u

#define FN_SWIPE_SPLIT_Y        304
#define FN_SWIPE_STEP_PX        46
#define FN_SWIPE_COOLDOWN_MS    55u

enum {
    GES_IDLE = 0,
    GES_ONE,
    GES_PINCH,
    GES_WAIT_ALL_UP,
    GES_FN_SWIPE
};

struct ges_finger {
    int active;
    unsigned char fid;
    int x, y;
    unsigned last_ms;
};

static int g_ges_installed;
static volatile int g_ges_enabled;
static int g_state;
static struct ges_finger g_slots[2];
static unsigned char g_one_fid;
static int g_start_x, g_start_y;
static int g_cur_x, g_cur_y;
static int g_max_move;
static unsigned g_start_ms;
static int g_pinch_anchor;
static int g_pinch_started_enlarged;
static int g_pinch_last_ratio = -1;
static int g_pinch_entered_enlarge;
static int g_pan_moved;
static unsigned g_pinch_base_ratio;
static int g_pinch_base_gap;
static int g_pinch_widest_gap;
static unsigned g_last_ev_ms;
static unsigned g_last_swipe_ms;
static unsigned g_last_pinch_ms;
static unsigned g_last_tap_ms;
static unsigned g_pinch_cooldown_ms;
static unsigned char g_fn_fid;
static int g_fn_anchor_x;
static unsigned g_fn_last_step_ms;
static int g_fn_swiped;
static volatile unsigned g_ges_swipes;
static volatile unsigned g_ges_pinches;

static unsigned isqrt32(unsigned n)
{
    unsigned res = 0u;
    unsigned bit = 1u << 30;

    while (bit > n)
        bit >>= 2;
    while (bit != 0u) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static void reset_gesture_state(void)
{
    g_state = GES_IDLE;
    g_slots[0].active = 0;
    g_slots[0].fid = 0u;
    g_slots[0].x = 0;
    g_slots[0].y = 0;
    g_slots[0].last_ms = 0u;
    g_slots[1].active = 0;
    g_slots[1].fid = 0u;
    g_slots[1].x = 0;
    g_slots[1].y = 0;
    g_slots[1].last_ms = 0u;
    g_one_fid = 0u;
    g_start_x = 0;
    g_start_y = 0;
    g_cur_x = 0;
    g_cur_y = 0;
    g_max_move = 0;
    g_start_ms = 0u;
    g_pinch_anchor = 0;
    g_pinch_started_enlarged = 0;
    g_pinch_last_ratio = -1;
    g_pan_moved = 0;
    g_pinch_base_ratio = 0u;
    g_pinch_base_gap = 0;
    g_pinch_widest_gap = 0;
    g_fn_fid = 0u;
    g_fn_anchor_x = 0;
    g_fn_last_step_ms = 0u;
    g_fn_swiped = 0;
}

static int find_slot(unsigned char fid)
{
    int i;
    for (i = 0; i < 2; i++) {
        if (g_slots[i].active && g_slots[i].fid == fid)
            return i;
    }
    return -1;
}

static void upsert_slot(unsigned char fid, int x, int y, unsigned ms)
{
    int idx = find_slot(fid);
    if (idx < 0) {
        int i;
        for (i = 0; i < 2; i++) {
            if (!g_slots[i].active) {
                idx = i;
                break;
            }
        }
    }
    if (idx < 0)
        return;
    g_slots[idx].active = 1;
    g_slots[idx].fid = fid;
    g_slots[idx].x = x;
    g_slots[idx].y = y;
    g_slots[idx].last_ms = ms;
}

static void clear_slot(unsigned char fid)
{
    int idx = find_slot(fid);
    if (idx >= 0) {
        g_slots[idx].active = 0;
        g_slots[idx].fid = 0u;
    }
}

static int active_slot_count(void)
{
    return (g_slots[0].active ? 1 : 0) + (g_slots[1].active ? 1 : 0);
}

static int two_finger_dist(void)
{
    int dx, dy;
    unsigned sq;
    if (!g_slots[0].active || !g_slots[1].active)
        return 0;
    dx = g_slots[1].x - g_slots[0].x;
    dy = g_slots[1].y - g_slots[0].y;
    sq = (unsigned)(dx * dx + dy * dy);
    return (int)isqrt32(sq);
}

void a7r3_gesture_install(void)
{
    g_ges_installed = 1;
    g_ges_enabled = 0;
    g_pinch_cooldown_ms = 0u;
    g_last_tap_ms = 0u;
    reset_gesture_state();
    a7r3_log_hex("SDK_GESTURE_EN=", 0UL);
}

void a7r3_gesture_remove(void)
{
    a7r3_input_set_gesture_watch(0);
    g_ges_enabled = 0;
    g_ges_installed = 0;
    reset_gesture_state();
}

void a7r3_gesture_set_enabled(int enable)
{
    int on = enable ? 1 : 0;
    if (on == g_ges_enabled)
        return;
    g_ges_enabled = on;
    a7r3_input_set_gesture_watch(on);
    reset_gesture_state();
    a7r3_log_hex("SDK_GESTURE_EN=", (unsigned long)on);
}

int a7r3_gesture_get_enabled(void)
{
    return g_ges_enabled;
}

static void fire_swipe(int dx)
{
    unsigned key;
    unsigned now = a7r3_now_ms();

    if ((unsigned)(now - g_last_swipe_ms) < SWIPE_COOLDOWN_MS)
        return;

    if (a7r3_menu_touch_menu_open()) {
        key = (dx > 0) ? A7R3_KEY_LEFT : A7R3_KEY_RIGHT;
        a7r3_log_hex("SDK_GES_CTX=", 1UL);
    } else if (a7r3_pb_idx_is_open()) {
        key = (dx > 0) ? A7R3_KEY_LEFT : A7R3_KEY_RIGHT;
        a7r3_log_hex("SDK_GES_CTX=", 3UL);
    } else if (a7r3_pb_focus_in_playback()) {
        key = (dx > 0) ? A7R3_KEY_LEFT : A7R3_KEY_RIGHT;
        a7r3_log_hex("SDK_GES_CTX=", 2UL);
    } else {
        a7r3_log_hex("SDK_GES_CTX=", 0UL);
        return;
    }

    a7r3_input_drain_taps();
    a7r3_input_send_key_click(key, 20u);
    g_last_swipe_ms = now;
    g_ges_swipes++;
    a7r3_log_hex("SDK_GESTURE_SWIPE=", (unsigned long)(dx > 0 ? 1u : 0u));
}

static void fire_vertical_swipe(int dy, int start_y)
{
    unsigned now = a7r3_now_ms();

    if ((unsigned)(now - g_last_swipe_ms) < SWIPE_COOLDOWN_MS)
        return;

    if (a7r3_pb_idx_is_open()) {
        unsigned key = (dy > 0) ? A7R3_KEY_UP : A7R3_KEY_DOWN;
        a7r3_input_drain_taps();
        a7r3_input_send_key_click(key, 20u);
        g_last_swipe_ms = now;
        g_ges_swipes++;
        a7r3_log_hex("SDK_GES_IDX_VSWIPE=", (unsigned long)(dy > 0 ? 1u : 0u));
        return;
    }

    if (dy > 0) {
        if (!a7r3_menu_touch_fn_open())
            return;
        a7r3_input_drain_taps();
        (void)a7r3_input_send_key_click_passthrough(A7R3_KEY_FN, 20u);
        g_last_swipe_ms = now;
        g_ges_swipes++;
        a7r3_log_hex("SDK_GES_FN=", 0UL);
    } else if (dy < 0) {
        if (start_y < FN_OPEN_START_Y || !a7r3_pb_focus_is_liveview() ||
            a7r3_menu_touch_menu_open() || a7r3_menu_touch_fn_open() ||
            a7r3_menu_touch_wb_open() || a7r3_lut_view_is_open() ||
            a7r3_display_cal_is_view_open())
            return;
        a7r3_input_drain_taps();
        (void)a7r3_input_send_key_click_passthrough(A7R3_KEY_FN, 20u);
        g_last_swipe_ms = now;
        g_ges_swipes++;
        a7r3_log_hex("SDK_GES_FN=", 1UL);
    }
}

static int fire_pinch(int dir, int cur_dist)
{
    unsigned now = a7r3_now_ms();
    int in_enl, in_pb;
    int steps;
    int ratio;

    if ((unsigned)(now - g_last_pinch_ms) < g_pinch_cooldown_ms)
        return 0;
    if (a7r3_menu_touch_menu_open())
        return 0;

    in_enl = a7r3_pb_focus_in_enlarge();
    in_pb  = a7r3_pb_focus_in_playback();

    if (a7r3_pb_idx_is_open()) {
        /* Keep pinch safe & predictable: pinch-out returns to single-photo via KEY_TELE.
         * Do NOT send KEY_WIDE in 9-up (jumps out to calendar/month view) and do NOT
         * override *out1 with act32 until verified safely on hardware. */
        if (dir > 0) {
            g_pinch_cooldown_ms = PINCH_ENTER_COOLDOWN_MS;
            a7r3_input_drain_taps();
            a7r3_input_send_key_click(A7R3_KEY_TELE, 20u);
            g_last_pinch_ms = now;
            g_ges_pinches++;
            g_state = GES_WAIT_ALL_UP;
            a7r3_log_hex("SDK_GES_IDX_PINCH=", 1UL);
            return 1;
        }
        return 0;
    }

    /* Once enlarged, use larger phone-like 3-4 step increments. */
    steps = in_enl ? ((cur_dist >= PINCH_FAR_PX) ? 4 : 3) : 1;

    if (!in_enl && a7r3_pb_focus_in_group_cover())
        return 0;

    if (dir > 0) {
        if (!in_enl && !in_pb)
            return 0;
        g_pinch_cooldown_ms = in_enl ? PINCH_COOLDOWN_MS : PINCH_ENTER_COOLDOWN_MS;
        a7r3_input_drain_taps();
        if (!in_enl) {
            /* Arm one-shot RAM override of FeatureManager::TARGET_SETS_val so
             * Sony's own ViewZoomPb::init (vu3+0x42cb8) opens directly at 110 (1.10x)
             * on frame 0 — zero flash of max zoom, zero step-down delay. */
            a7r3_pb_zoom_arm_min_entry();
            a7r3_input_send_key_click(A7R3_KEY_TELE, 20u);
            g_pinch_entered_enlarge = 1;
            g_pinch_last_ratio = -1;
        } else if (a7r3_pb_zoom_is_ready()) {
            /* Direct ModelPbZoom ("@M059") MagMode=1 zoom-in burst. */
            (void)a7r3_pb_zoom_step(+1, steps);
            g_pinch_last_ratio = -1;
        } else {
            return 0;
        }
    } else {
        if (!in_enl && !g_pinch_started_enlarged && a7r3_pb_focus_in_group_inside()) {
            a7r3_input_drain_taps();
            a7r3_input_send_key_click(A7R3_KEY_ENTER, 20u);
            g_pinch_cooldown_ms = PINCH_EXIT_GRP_COOLDOWN_MS;
            g_last_pinch_ms = now;
            g_last_tap_ms = now;
            g_ges_pinches++;
            g_state = GES_WAIT_ALL_UP;
            a7r3_log_hex("SDK_GES_GRP_EXIT=", (unsigned long)(unsigned)cur_dist & 0xffffu);
            return 1;
        }
        if (!in_enl) {
            if (in_pb && !g_pinch_started_enlarged) {
                /* Pinch-in at 1.0x single playback enters 9/25-index grid via stock WIDE path. */
                g_pinch_cooldown_ms = PINCH_ENTER_COOLDOWN_MS;
                a7r3_input_drain_taps();
                a7r3_input_send_key_click(A7R3_KEY_WIDE, 20u);
                g_last_pinch_ms = now;
                g_ges_pinches++;
                g_state = GES_WAIT_ALL_UP;
                a7r3_log_hex("SDK_GES_IDX_ENTER=", (unsigned long)(unsigned)cur_dist & 0xffffu);
                return 1;
            }
            return 0;
        }
        g_pinch_cooldown_ms = PINCH_COOLDOWN_MS;
        a7r3_input_drain_taps();
        if (a7r3_pb_zoom_is_ready()) {
            ratio = a7r3_pb_zoom_get_ratio();
            if (ratio > 0 && ratio <= PINCH_MIN_RATIO) {
                /* Cleanly exit enlarge at minimum magnification via native trigger-table
                 * transition instead of ViewZoomPb action 18. */
                a7r3_input_send_key_click(A7R3_KEY_WIDE, 20u);
                a7r3_log_hex("SDK_GES_ZOOM_EXIT=", (unsigned long)(unsigned)ratio);
                g_pinch_entered_enlarge = 0;
                g_pinch_last_ratio = -1;
                g_last_pinch_ms = now;
                g_ges_pinches++;
                g_state = GES_WAIT_ALL_UP;
                return 1;
            }
            /* Direct ModelPbZoom ("@M059") MagMode=2 zoom-out burst. */
            (void)a7r3_pb_zoom_step(-1, steps);
            g_pinch_last_ratio = ratio;
            a7r3_log_hex("SDK_GES_ZOOM_RATIO=", (unsigned long)(unsigned)ratio);
        } else {
            return 0;
        }
    }

    g_last_pinch_ms = now;
    g_ges_pinches++;
    a7r3_log_hex("SDK_GES_PINCH=",
        ((unsigned long)(dir > 0 ? 1u : 2u) << 24) |
        ((unsigned long)(in_enl ? 1u : 0u) << 16) |
        ((unsigned long)(unsigned)steps << 20) |
        ((unsigned long)(unsigned)cur_dist & 0xffffu));
    return 1;
}

static void latch_prop_pinch(int d0)
{
    unsigned rd = a7r3_pb_zoom_scale_reading();
    unsigned cur = rd & 0xffffu;
    if (!a7r3_pb_zoom_scale_hooked() || d0 < PINCH_MIN_ANCHOR_PX) {
        g_pinch_base_ratio = 0u;
        g_pinch_base_gap = 0;
        return;
    }
    if (cur < 100u) {
        int r = a7r3_pb_zoom_get_ratio();
        if (r >= 100)
            cur = (unsigned)r;
    }
    if (cur >= 100u && cur <= 4095u) {
        g_pinch_base_ratio = cur;
        g_pinch_base_gap = d0;
        g_pinch_widest_gap = d0;
    } else {
        g_pinch_base_ratio = 0u;
        g_pinch_base_gap = 0;
    }
}

static unsigned scale_prop_goal(unsigned base, int span, int gap)
{
    unsigned g = (unsigned)(gap > 0 ? gap : 1);
    unsigned s = (unsigned)(span > 0 ? span : 0);
    unsigned prod = base * s + (g >> 1);
    /* Binary search avoids __aeabi_uidiv (freestanding ARM build). */
    unsigned lo = 0u, hi = 4096u;
    while (lo + 1u < hi) {
        unsigned mid = (lo + hi) >> 1;
        if (mid * g <= prod)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

static void enter_pinch(void)
{
    int d0 = two_finger_dist();
    g_state = GES_PINCH;
    g_pinch_anchor = (d0 >= PINCH_MIN_ANCHOR_PX) ? d0 : 0;
    g_pinch_started_enlarged = a7r3_pb_focus_in_enlarge();
    g_pinch_last_ratio = -1;
    if (g_pinch_started_enlarged)
        latch_prop_pinch(d0);
    else {
        g_pinch_base_ratio = 0u;
        g_pinch_base_gap = 0;
        g_pinch_widest_gap = d0;
    }
    a7r3_input_drain_taps();
    a7r3_log_hex("SDK_GES_PINCH_START=",
        ((unsigned long)g_slots[0].fid << 24) |
        ((unsigned long)g_slots[1].fid << 16) |
        ((unsigned long)(unsigned)d0 & 0xffffu));
}

static void step_pinch(void)
{
    int d_cur, delta, thresh, in_enl;

    if (g_state != GES_PINCH || active_slot_count() != 2)
        return;
    d_cur = two_finger_dist();
    if (g_pinch_anchor == 0) {
        if (d_cur >= PINCH_MIN_ANCHOR_PX) {
            g_pinch_anchor = d_cur;
            if (a7r3_pb_focus_in_enlarge())
                latch_prop_pinch(d_cur);
        }
        return;
    }

    in_enl = a7r3_pb_focus_in_enlarge();
    if (in_enl && a7r3_pb_zoom_scale_hooked() && !a7r3_menu_touch_menu_open()) {
        if (g_pinch_base_ratio == 0u || g_pinch_base_gap < PINCH_MIN_ANCHOR_PX) {
            latch_prop_pinch(d_cur);
        } else {
            unsigned rd = a7r3_pb_zoom_scale_reading();
            unsigned cur = rd & 0xffffu;
            unsigned cap = rd >> 16;
            unsigned goal, diff;
            unsigned now = a7r3_now_ms();
            int span_diff;

            if (d_cur > g_pinch_widest_gap)
                g_pinch_widest_gap = d_cur;
            if (cur < 100u || cap < 110u)
                return;

            goal = scale_prop_goal(g_pinch_base_ratio, d_cur, g_pinch_base_gap);
            if (goal <= 95u && g_pinch_widest_gap >= d_cur + 18) {
                if ((unsigned)(now - g_last_pinch_ms) >= PINCH_PROP_COOLDOWN_MS) {
                    a7r3_input_drain_taps();
                    a7r3_input_send_key_click(A7R3_KEY_WIDE, 20u);
                    g_pinch_entered_enlarge = 0;
                    g_pinch_base_ratio = 0u;
                    g_pinch_base_gap = 0;
                    g_last_pinch_ms = now;
                    g_ges_pinches++;
                    g_state = GES_WAIT_ALL_UP;
                    a7r3_log_hex("SDK_GES_PROP_EXIT=", (unsigned long)cur);
                }
                return;
            }
            if (goal < 100u)
                goal = 100u;
            if (goal > cap)
                goal = cap;

            diff = (goal > cur) ? (goal - cur) : (cur - goal);
            span_diff = d_cur - g_pinch_anchor;
            if (span_diff < 0)
                span_diff = -span_diff;
            if (diff == 0u)
                return;
            if (goal != 100u && goal != cap &&
                (diff * 100u < 3u * cur || span_diff < 3))
                return;
            if ((unsigned)(now - g_last_pinch_ms) < PINCH_PROP_COOLDOWN_MS)
                return;

            if (a7r3_pb_zoom_set_ratio(goal, (goal > cur) ? +1 : -1) == 0) {
                g_pinch_anchor = d_cur;
                g_last_pinch_ms = now;
                g_ges_pinches++;
            }
            return;
        }
    }

    delta = d_cur - g_pinch_anchor;
    thresh = in_enl ? PINCH_STEP_PX : PINCH_ENTER_STEP_PX;
    if (delta >= thresh) {
        if (fire_pinch(+1, d_cur))
            g_pinch_anchor = d_cur;
    } else if (delta <= -thresh) {
        if (fire_pinch(-1, d_cur))
            g_pinch_anchor = d_cur;
    }
}

static void fire_group_tap(unsigned dur)
{
    unsigned now = a7r3_now_ms();

    if ((unsigned)(now - g_last_tap_ms) < TAP_COOLDOWN_MS)
        return;
    if (a7r3_menu_touch_menu_open() || !a7r3_pb_focus_in_group_cover())
        return;

    a7r3_input_drain_taps();
    a7r3_input_send_key_click(A7R3_KEY_ENTER, 20u);
    g_last_tap_ms = now;
    a7r3_log_hex("SDK_GES_GRP_ENTER=", (unsigned long)dur);
}

static void get_swipe_vec(const struct a7r3_gesture_raw *ev,
                          int *out_dx, int *out_dy,
                          int *out_adx, int *out_ady, unsigned *out_dur)
{
    int dx = ev->x - g_start_x;
    int dy = ev->y - g_start_y;
    int adx = dx < 0 ? -dx : dx;
    int ady = dy < 0 ? -dy : dy;

    if (adx < SWIPE_MIN_DX && ady < FN_SWIPE_MIN_DY &&
        (g_cur_x != g_start_x || g_cur_y != g_start_y)) {
        dx = g_cur_x - g_start_x;
        dy = g_cur_y - g_start_y;
        adx = dx < 0 ? -dx : dx;
        ady = dy < 0 ? -dy : dy;
    }

    *out_dx = dx;
    *out_dy = dy;
    *out_adx = adx;
    *out_ady = ady;
    *out_dur = ev->ms - g_start_ms;
}

static void eval_swipe(const struct a7r3_gesture_raw *ev)
{
    int dx, dy, adx, ady;
    unsigned dur;

    get_swipe_vec(ev, &dx, &dy, &adx, &ady, &dur);
    if (adx >= SWIPE_MIN_DX && adx >= 2 * ady && dur <= SWIPE_MAX_MS)
        fire_swipe(dx);
    else if (ady >= FN_SWIPE_MIN_DY && ady >= 2 * adx && dur <= FN_SWIPE_MAX_MS)
        fire_vertical_swipe(dy, g_start_y);
    else if (g_max_move <= TAP_MAX_MOVE_PX && adx <= TAP_MAX_MOVE_PX &&
             ady <= TAP_MAX_MOVE_PX && dur <= TAP_MAX_MS)
        fire_group_tap(dur);

    a7r3_log_hex("SDK_GES_EVAL=",
        (((unsigned long)(unsigned)(dx + 500) & 0xffffu) << 16) |
        ((unsigned long)(unsigned)(dy + 500) & 0xffffu));
    a7r3_log_hex("SDK_GES_DUR=", (unsigned long)dur);
}

void a7r3_gesture_tick(void)
{
    struct a7r3_gesture_raw ev;

    if (!g_ges_installed || !g_ges_enabled)
        return;

    while (a7r3_input_poll_gesture_raw(&ev)) {
        g_last_ev_ms = ev.ms;

        if (ev.phase == 1 || ev.phase == 2) {
            upsert_slot(ev.fid, ev.x, ev.y, ev.ms);

            switch (g_state) {
            case GES_IDLE:
                if (active_slot_count() == 1) {
                    if (ev.phase == 1 && ev.y < FN_SWIPE_SPLIT_Y &&
                        a7r3_menu_touch_fn_belt_open()) {
                        g_state = GES_FN_SWIPE;
                        g_fn_fid = ev.fid;
                        g_fn_anchor_x = ev.x;
                        g_fn_last_step_ms = 0u;
                        g_fn_swiped = 0;
                        g_start_x = ev.x;
                        g_start_y = ev.y;
                        g_cur_x = ev.x;
                        g_cur_y = ev.y;
                        g_start_ms = ev.ms;
                    } else {
                        g_state = GES_ONE;
                        g_one_fid = ev.fid;
                        g_start_x = ev.x;
                        g_start_y = ev.y;
                        g_cur_x = ev.x;
                        g_cur_y = ev.y;
                        g_max_move = 0;
                        g_start_ms = ev.ms;
                        g_pan_moved = 0;
                    }
                } else if (active_slot_count() == 2) {
                    enter_pinch();
                }
                break;

            case GES_FN_SWIPE:
                if (active_slot_count() != 1 || !a7r3_menu_touch_fn_belt_open()) {
                    g_state = GES_WAIT_ALL_UP;
                } else if (ev.fid == g_fn_fid) {
                    int dx = ev.x - g_fn_anchor_x;
                    g_cur_x = ev.x;
                    g_cur_y = ev.y;
                    if ((dx >= FN_SWIPE_STEP_PX || dx <= -FN_SWIPE_STEP_PX) &&
                        (unsigned)(ev.ms - g_fn_last_step_ms) >= FN_SWIPE_COOLDOWN_MS) {
                        (void)a7r3_menu_touch_fn_dial_step((dx > 0) ? +1 : -1);
                        g_fn_anchor_x = ev.x;
                        g_fn_last_step_ms = ev.ms;
                        g_fn_swiped = 1;
                        a7r3_input_drain_taps();
                    }
                }
                break;

            case GES_ONE:
                if (active_slot_count() == 2) {
                    enter_pinch();
                } else if (ev.fid == g_one_fid) {
                    int mx = ev.x - g_start_x;
                    int my = ev.y - g_start_y;
                    if (mx < 0) mx = -mx;
                    if (my < 0) my = -my;
                    if (mx > g_max_move) g_max_move = mx;
                    if (my > g_max_move) g_max_move = my;
                    g_cur_x = ev.x;
                    g_cur_y = ev.y;
                }
                break;

            case GES_PINCH:
                step_pinch();
                break;

            case GES_WAIT_ALL_UP:
                if (active_slot_count() == 2)
                    enter_pinch();
                break;
            }
        } else {
            clear_slot(ev.fid);

            if (g_state == GES_ONE) {
                if (ev.fid == g_one_fid && !g_pan_moved)
                    eval_swipe(&ev);
                g_pan_moved = 0;
                if (!a7r3_pb_focus_in_enlarge())
                    g_pinch_entered_enlarge = 0;
                g_state = (active_slot_count() == 0) ? GES_IDLE : GES_WAIT_ALL_UP;
            } else if (g_state == GES_FN_SWIPE) {
                if (g_fn_swiped) {
                    a7r3_input_drain_taps();
                } else if (ev.fid == g_fn_fid) {
                    int dx, dy, adx, ady;
                    unsigned dur;
                    get_swipe_vec(&ev, &dx, &dy, &adx, &ady, &dur);
                    if (dy >= FN_SWIPE_MIN_DY && ady >= 2 * adx && dur <= FN_SWIPE_MAX_MS)
                        fire_vertical_swipe(dy, g_start_y);
                }
                g_fn_swiped = 0;
                g_state = (active_slot_count() == 0) ? GES_IDLE : GES_WAIT_ALL_UP;
            } else if (g_state == GES_PINCH) {
                a7r3_input_drain_taps();
                g_pinch_anchor = 0;
                g_state = (active_slot_count() == 0) ? GES_IDLE : GES_WAIT_ALL_UP;
            } else if (g_state == GES_WAIT_ALL_UP) {
                if (active_slot_count() == 0)
                    g_state = GES_IDLE;
            } else {
                g_state = GES_IDLE;
            }
        }
    }

    if (g_state != GES_IDLE &&
        (unsigned)(a7r3_now_ms() - g_last_ev_ms) >= FINGER_STALE_MS) {
        reset_gesture_state();
    }
}
