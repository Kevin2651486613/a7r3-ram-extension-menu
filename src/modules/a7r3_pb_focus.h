#ifndef A7R3_PB_FOCUS_H
#define A7R3_PB_FOCUS_H

/* Install / remove atomic hooks for Playback AF Focus Point Display.
 * Hooks libmpr FeaCore::SendCallback and libObj EnterStillPb/ExitStillPb GOTs. */
int  a7r3_pb_focus_install(void);
void a7r3_pb_focus_remove(void);

/* Reticle style mode: 0 = off, 1 = small plain frame, 2 = large brackets + dot. */
void a7r3_pb_focus_set_mode(int mode);
int  a7r3_pb_focus_get_mode(void);

/* Compatibility wrappers: enable maps to the large style. */
void a7r3_pb_focus_set_enabled(int enable);
int  a7r3_pb_focus_get_enabled(void);

/* Worker-thread tick (safe for logging and OSD reticle updates). */
void a7r3_pb_focus_tick(int md3_open);

/* Forwarded from ViewBaseProduct::UserGetLayoutMode(dev == 2) hook. */
void a7r3_pb_focus_on_disp_mode(int mode);
int  a7r3_pb_focus_disp_mode(void);

/* Lock-free visibility check safe to call from GPU ioctl hook. */
int  a7r3_pb_focus_allow_stamp(void);

/* Context query for gesture module: 1 = single-photo playback, not enlarged. */
int  a7r3_pb_focus_in_playback(void);

/* Context query for gesture module: 1 = enlarged playback (ViewZoomPb) active. */
int  a7r3_pb_focus_in_enlarge(void);

/* Context query for gesture module: 1 = collapsed burst group cover (type == 2). */
int  a7r3_pb_focus_in_group_cover(void);

/* Context query for gesture module: 1 = inside an expanded burst group (type == 3). */
int  a7r3_pb_focus_in_group_inside(void);

/* 1 = current playback gallery item is a movie (MP4) / movie playback active. */
int  a7r3_pb_focus_is_movie(void);

/* 1 = in live view (not in playback, enlarge, movie playback, or system overlay). */
int  a7r3_pb_focus_is_liveview(void);
unsigned a7r3_pb_focus_ui_state(void);

/* 最近一次 PlayStillSingle 回调里的主图信息（w/h/rot 来自回调 w[2..4]，orient 为 EXIF 方向，未取到 EXIF 时为 1），
 * 返回回调序号（每次回放新图 +1）。 */
unsigned a7r3_pb_focus_main_info(unsigned *w, unsigned *h, unsigned *rot, unsigned *orient);
int      a7r3_pb_focus_get_point(int *cx, int *cy);

/* Timestamp (ms, non-zero when armed) of most recent shutter S2 / still-capture
 * FeaCore callback; cleared to 0 once CB_ID_PLAY_STILL_SINGLE completes. */
unsigned a7r3_pb_focus_still_cap_ms(void);

/* Timestamp (ms, non-zero once any shot is taken) of most recent shutter/capture
 * event; retained across CB_ID_PLAY_STILL_SINGLE for post-shot playback bridging. */
unsigned a7r3_pb_focus_last_cap_ms(void);

/* Direct playback zoom API (ModelPbZoom "@M059" + ViewZoomPb in viewUnified3.so).
 * Avoids simulated A7R3_KEY_TELE / A7R3_KEY_WIDE clicks. */
int a7r3_pb_zoom_is_ready(void);
int a7r3_pb_zoom_get_ratio(void);
int a7r3_pb_zoom_step(int dir, int steps);
int a7r3_pb_zoom_enter_min(void);
int a7r3_pb_zoom_exit(void);
void a7r3_pb_zoom_arm_min_entry(void);
int a7r3_pb_zoom_pan(int dir);
int a7r3_pb_zoom_scale_hooked(void);
unsigned a7r3_pb_zoom_scale_reading(void);
int a7r3_pb_zoom_set_ratio(unsigned percent, int dir);

/* 1 = playback delete confirmation dialog (ViewDeleteThis4Single) is open. */
int a7r3_pb_del_is_open(void);

/* 1 = playback 9/25-index grid view (ViewIndexPb) is open. */
int  a7r3_pb_idx_is_open(void);
/* 1 = 25-up mode (5x5), 0 = 9-up mode (3x3). */
int  a7r3_pb_idx_is_25up(void);
/* Read cached live cursor state from UI thread (step, line, 0-based visible area). Returns 1 if valid. */
int  a7r3_pb_idx_get_cursor(int *out_step, int *out_line, int *out_area);
/* Queue a UI-thread ViewIndexPb dispatch action (32=toggle 9/25, 18=exit, 22=open single). */
void a7r3_pb_idx_req_action(unsigned act);

#endif /* A7R3_PB_FOCUS_H */
