#include "a7r3_pb_focus.h"
#include "a7r3_pb_wave.h"
#include "a7r3_frame_mask.h"
#include "a7r3_fb.h"
#include "a7r3_input.h"
#include "a7r3_sys.h"

/* Verified A7R3 v3.10 libmpr.so / libObj.so / viewUnified2.so offsets */
#define MPR_FEACORE_PTR_OFF     0x00874b4cUL /* literal holding &(s_FeaCore) */
#define MPR_FEACORE_VPTR_OFF    0x00a0af20UL
#define MPR_FEACORE_SENDCB_REAL 0x0050c675UL /* Thumb, vtable slot +7 (+0x1c) */
#define FEACORE_VT_COPY_WORDS   14u
#define FEACORE_VT_SLOT_SENDCB  7u

#define LIBOBJ_PLAY_SINGLE_GOT  0x0121b818UL
#define MPR_PLAY_SINGLE_REAL    0x00881889UL /* Thumb */

#define VU2_VSPB_SLOT_DTOR1     0x00861990UL /* ViewSinglePb vtable slot[8] */
#define VU2_VSPB_SLOT_DTOR2     0x00861994UL /* ViewSinglePb vtable slot[9] */
#define VU2_VSPB_SLOT_OPEN      0x00861a40UL /* ViewSinglePb vtable slot[52] */
#define VU2_VSPB_SLOT_CLOSE     0x00861a44UL /* ViewSinglePb vtable slot[53] */
#define VU2_VSPB_SLOT_EXIT      0x00861a54UL /* ViewSinglePb vtable slot[57] */
#define VU2_VSPB_SLOT_EV        0x00861a5cUL /* ViewSinglePb vtable slot[59] onEvent */
#define VU2_VSPB_SLOT_ACT       0x00861a68UL /* ViewSinglePb vtable slot[62] dispatchAction */
#define VU2_VSPB_DTOR1_REAL     0x001ead39UL /* Thumb */
#define VU2_VSPB_DTOR2_REAL     0x001ead81UL /* Thumb */
#define VU2_VSPB_OPEN_REAL      0x001f5a7bUL /* Thumb */
#define VU2_VSPB_CLOSE_REAL     0x001f5b05UL /* Thumb */
#define VU2_VSPB_EXIT_REAL      0x001f79bdUL /* Thumb */
#define VU2_VSPB_EV_REAL        0x001f5fedUL /* Thumb */
#define VU2_VSPB_ACT_REAL       0x001f7ef9UL /* Thumb */

#define VU2_CUR_PB_BASE_OFF     0x00a6cd2cUL
#define VU2_ENLARGE_OPEN_OFF    0x00a6cd36UL
#define VU2_MOVIE_PB_OFF        0x00a6cd53UL
#define VU2_PB_BASE_MASK        0x000000f0u
#define VU2_PB_BASE_SINGLE      0x00000010u
#define VU2_OVERLAY_HIDE_MASK   (0x00000002u | 0x00004000u | 0x00800000u | 0x08000000u | 0x10000000u)
#define VU2_GET_DISP_TYPE_GOT   0x008cc9d4UL
#define VU2_GET_DISP_TYPE_REAL  0x003cdc45UL /* Thumb */
#define VU2_GROUP_PB_STAT_OFF   0x00a6e1e8UL
#define VU2_CONT_PB_GRP_OFF     0x00a6e1e9UL

/* Direct playback zoom API — verified A7R3 v3.10 viewUnified2.so PLTs/offsets */
#define VU2_ZOOM_OPEN_VIEW_PLT  0x00152fdcUL /* ARM PLT: ViewBase::openView(this, name, 0, false) */
#define VU2_ZOOM_CLOSE_VIEW_PLT 0x00154138UL /* ARM PLT: ViewBase::closeView(this, name) */
#define VU2_ZOOM_REQ_EXEC_PLT   0x00155da0UL /* ARM PLT: CmnViewModelIfWrapper::requestModelExecute */
#define VU2_ZOOM_GET_INFO_PLT   0x001592a8UL /* ARM PLT: CmnViewModelIfWrapper::getModelInfo */
#define VU2_ZOOM_PS_CTOR_PLT    0x001584e8UL /* ARM PLT: ParamList::ParamList(unsigned int) */
#define VU2_ZOOM_PS_DTOR_PLT    0x00157df4UL /* ARM PLT: ParamList::~ParamList() */
#define VU2_ZOOM_PS_ADD_PLT     0x00157aa4UL /* ARM PLT: ParamList::add(unsigned long, void *) */
#define VU2_ZOOM_NEW_PLT        0x00153a50UL /* ARM PLT: operator new(unsigned int) */
#define VU2_ZOOM_PRMLONG_REAL   0x0015c9edUL /* Thumb: ParamInt::ParamInt(unsigned long) */
#define VU2_ZOOM_PS_FIND_REAL   0x0015ca35UL /* Thumb: ParamList::find(unsigned int) */
#define VU2_ZOOM_GETINT_REAL    0x0015ca2dUL /* Thumb: ParamInt::get() */

/* Direct playback zoom API — verified A7R3 v3.10 viewUnified3.so ViewZoomPb slots */
#define VU3_VZP_SLOT_DTOR1      0x000a8f68UL /* vptr[8] */
#define VU3_VZP_SLOT_DTOR2      0x000a8f6cUL /* vptr[9] */
#define VU3_VZP_SLOT_OPEN       0x000a9018UL /* vptr[52] */
#define VU3_VZP_SLOT_INIT       0x000a9020UL /* vptr[54] */
#define VU3_VZP_SLOT_EXIT       0x000a902cUL /* vptr[57] */
#define VU3_VZP_SLOT_EV         0x000a9034UL /* vptr[59] */
#define VU3_VZP_SLOT_ACT        0x000a9040UL /* vptr[62] dispatchAction */
#define VU3_VZP_DTOR1_REAL      0x0003d4b5UL /* Thumb */
#define VU3_VZP_DTOR2_REAL      0x0003d4e9UL /* Thumb */
#define VU3_VZP_OPEN_REAL       0x0003d57dUL /* Thumb */
#define VU3_VZP_INIT_REAL       0x0003d5c5UL /* Thumb */
#define VU3_VZP_EXIT_REAL       0x0003d591UL /* Thumb */
#define VU3_VZP_EV_REAL         0x000435c5UL /* Thumb */
#define VU3_VZP_ACT_REAL        0x00044825UL /* Thumb */

/* Playback delete confirmation dialog — verified A7R3 v3.10 viewUnified5.so */
#define VU5_DELTHIS_SLOT_DTOR1  0x000b7ce0UL /* vptr[8] */
#define VU5_DELTHIS_SLOT_DTOR2  0x000b7ce4UL /* vptr[9] */
#define VU5_DELTHIS_SLOT_INIT   0x000b7d98UL /* vptr[54] -> is_open = 1 */
#define VU5_DELTHIS_SLOT_EXIT   0x000b7da4UL /* vptr[57] -> is_open = 0 */
#define VU5_DELTHIS_SLOT_EV     0x000b7dacUL /* vptr[59] onEvent -> catch already-open */
#define VU5_DELTHIS_DTOR1_REAL  0x0008c699UL /* Thumb */
#define VU5_DELTHIS_DTOR2_REAL  0x0008c6cdUL /* Thumb */
#define VU5_DELTHIS_INIT_REAL   0x0008c71dUL /* Thumb */
#define VU5_DELTHIS_EXIT_REAL   0x0008c6e9UL /* Thumb */
#define VU5_DELTHIS_EV_REAL     0x0008de3dUL /* Thumb */

#define PBZ_MODEL_ID            "@M059"
#define PBZ_VIEW_NAME           "view/ZOOM_PB"
#define PBZ_ACT_EXIT            18u
#define PBZ_INIT_MIN_RATIO      150UL /* A/B test: 1.50x vs 110 (1.10x) for native touch-drag */

#define CB_ID_PLAY_STILL_SINGLE 0x40000022u
#define CB_ID_READ_STILL_SINGLE 0x40000085u
#define CB_ID_PLAY_MOVIE_START  0x40000017u
#define CB_ID_PLAY_MOVIE_OPEN   0x40000031u
#define CB_ID_PLAY_MOVIE_THUMB  0x40000032u
#define CB_ID_PLAY_MOVIE_TICK0  0x4000800eu
#define CB_ID_PLAY_MOVIE_TICK1  0x4000800fu
#define EXIF_BUF_SIZE           0x20000u
#define EXIF_RING_SLOTS         4u

typedef int (*feacore_send_cb_fn)(void *self, unsigned cb_id, void *cb_data, unsigned cb_len);
typedef void *(*vspb_dtor_fn)(void *self);
typedef int (*vspb_open_close_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);
typedef int (*vspb_exit_fn)(void *self);
typedef int (*vspb_ev_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);
typedef int (*vspb_act_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);
typedef int (*get_disp_type_fn)(void);
typedef int (*play_still_single_fn)(void *self, unsigned long media,
                                    unsigned e0, unsigned e1, unsigned e2, unsigned e3,
                                    unsigned long opt, void *ctrl, void *exif_buf,
                                    unsigned flag, void *raw_info);

struct mpr_buffer_area {
    unsigned long virt_addr;
    unsigned size;
    unsigned rsv0;
    unsigned rsv1;
};

static uint8_t g_exif_ring[EXIF_RING_SLOTS][EXIF_BUF_SIZE] __attribute__((aligned(16)));
static struct mpr_buffer_area g_exif_areas[EXIF_RING_SLOTS];
static volatile unsigned g_exif_slot_idx;

static unsigned long g_mpr_base;
static unsigned long g_obj_base;
static unsigned long g_vu2_base;

static unsigned long g_feacore_vt_raw[16];
static volatile unsigned long *g_feacore_vptr_slot;
static unsigned long g_orig_feacore_vptr;
static feacore_send_cb_fn g_real_send_cb;

static volatile unsigned long *g_vspb_open_slot;
static volatile unsigned long *g_vspb_close_slot;
static volatile unsigned long *g_vspb_exit_slot;
static volatile unsigned long *g_vspb_dtor1_slot;
static volatile unsigned long *g_vspb_dtor2_slot;
static volatile unsigned long *g_vspb_ev_slot;
static volatile unsigned long *g_vspb_act_slot;
static unsigned long g_orig_vspb_open;
static unsigned long g_orig_vspb_close;
static unsigned long g_orig_vspb_exit;
static unsigned long g_orig_vspb_dtor1;
static unsigned long g_orig_vspb_dtor2;
static unsigned long g_orig_vspb_ev;
static unsigned long g_orig_vspb_act;
static vspb_open_close_fn g_real_vspb_open;
static vspb_open_close_fn g_real_vspb_close;
static vspb_exit_fn g_real_vspb_exit;
static vspb_dtor_fn g_real_vspb_dtor1;
static vspb_dtor_fn g_real_vspb_dtor2;
static vspb_ev_fn g_real_vspb_ev;
static vspb_act_fn g_real_vspb_act;

static volatile unsigned long *g_play_single_got;
static unsigned long g_orig_play_single_got;
static play_still_single_fn g_real_play_single;

static volatile unsigned long *g_get_disp_type_got;
static unsigned long g_orig_get_disp_type_got;
static get_disp_type_fn g_real_get_disp_type;

static volatile int g_pb_installed;
static volatile int g_pb_enabled;
static volatile int g_pb_mode;
static volatile int g_in_still_pb;
static volatile int g_pb_is_movie;
static volatile int g_pb_disp_mode;
static volatile int g_pb_group_type;
static int g_last_logged_mode = -1;
static int g_last_logged_grp = -1;
static unsigned g_last_logged_stat = ~0u;
static volatile unsigned g_vspb_evt;
static volatile unsigned g_vspb_seq;
static unsigned g_last_vspb_seq;
static int g_last_suppress = -1;
static volatile unsigned g_nonnative_code;
static volatile unsigned g_nonnative_seq;
static unsigned g_last_nonnative_seq;

static volatile unsigned g_cb_seq;
static unsigned g_last_cb_seq;
static volatile unsigned g_last_cb_id;
static volatile unsigned g_last_cb_len;
static volatile unsigned g_last_err_cd;
static volatile unsigned g_last_main_w;
static volatile unsigned g_last_main_h;
static volatile unsigned g_last_main_rot;
static volatile unsigned g_last_err_exif;
static volatile unsigned g_last_exif_sz;
static volatile unsigned g_last_exif_hdr;

static volatile unsigned g_parse_stage;
static volatile unsigned g_floc_w;
static volatile unsigned g_floc_h;
static volatile unsigned g_floc_x;
static volatile unsigned g_floc_y;
static volatile unsigned g_exif_orient;
static volatile int g_focus_valid;
static volatile int g_osd_cx;
static volatile int g_osd_cy;

typedef void (*pbz_open_view_fn)(void *self, const char *name, int a2, int a3);
typedef void (*pbz_close_view_fn)(void *self, const char *name);
typedef void (*pbz_req_exec_fn)(const char *model_id, unsigned long cmd, void *ps);
typedef int  (*pbz_get_info_fn)(const char *model_id, int type, void *out_ps, const void *in_ps);
typedef void (*pbz_ps_ctor_fn)(void *ps, unsigned int n);
typedef void (*pbz_ps_dtor_fn)(void *ps);
typedef void (*pbz_ps_add_fn)(void *ps, unsigned long key, void *param);
typedef void *(*pbz_new_fn)(unsigned int sz);
typedef void *(*pbz_prmlong_ctor_fn)(void *self, unsigned long val);
typedef void *(*pbz_ps_find_fn)(void *ps, unsigned int key);
typedef int  (*pbz_getint_fn)(void *param);
typedef void *(*vzp_dtor_fn)(void *self);
typedef int  (*vzp_open_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);
typedef int  (*vzp_init_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);
typedef int  (*vzp_exit_fn)(void *self);
typedef int  (*vzp_ev_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);
typedef int  (*vzp_act_fn)(void *self, unsigned a1, unsigned a2, unsigned a3);

static int g_pbz_api_ready;
static pbz_open_view_fn g_pbz_open_view;
static pbz_close_view_fn g_pbz_close_view;
static pbz_req_exec_fn g_pbz_req_exec;
static pbz_get_info_fn g_pbz_get_info;
static pbz_ps_ctor_fn g_pbz_ps_ctor;
static pbz_ps_dtor_fn g_pbz_ps_dtor;
static pbz_ps_add_fn g_pbz_ps_add;
static pbz_new_fn g_pbz_new;
static pbz_prmlong_ctor_fn g_pbz_prmlong_ctor;
static pbz_ps_find_fn g_pbz_ps_find;
static pbz_getint_fn g_pbz_getint;

static volatile void *g_cur_vspb;
static volatile void *g_cur_vzp;
static volatile int g_pbz_req_open;
static volatile int g_pbz_req_exit;
static volatile int g_pbz_req_preseed_post;
static volatile unsigned g_pbz_req_open_ms;
static volatile unsigned g_pbz_open_seq;
static unsigned g_last_pbz_open_seq;
static volatile unsigned g_pbz_exit_seq;
static unsigned g_last_pbz_exit_seq;

/* Legacy force-min flag retained only as a safe no-op fallback when zoom_scale is unhooked. */
static volatile int g_pbz_force_min_once;
static volatile unsigned g_pbz_force_min_ms;

/* Playback Zoom Scale record hook — verified A7R3 v3.10 libObj.so (PB-ZOOM-SCALE-V310.md).
 * Leaves Sony's native 0x102 mode intact so reference/bounds/clip/60fps drag stay 100%
 * functional, and rewrites ONLY index/current/first/saved after the original apply runs. */
#define LIBOBJ_ZOOM_APPLY_OFF   0x0014bfb8UL /* Thumb; sole caller bl @ 0x14c5ee */
#define A7R3_SYS_MPROTECT_NR    125L
#define A7R3_SYS_CACHEFLUSH_NR  0x000f0002L

struct a7r3_zoom_scale {
    uint8_t  mode;
    uint8_t  reserved;
    uint16_t initial;
    uint16_t reference;
    uint16_t maximum;
    uint16_t minimum;
    uint16_t current;
    uint8_t  steps;
    uint8_t  index;
    uint8_t  saved;
    uint8_t  padding;
    uint16_t first;
};

static const uint8_t g_zs_expected_prologue[16] = {
    0x82, 0xb0, 0x2d, 0xe9, 0xf0, 0x47, 0x2d, 0xed,
    0x04, 0x8b, 0x94, 0xb0, 0x10, 0xaf, 0x06, 0x46
};

static int g_zs_hooked;
static uint8_t *g_zs_patch_addr;
static uint8_t g_zs_orig_bytes[8];
static uint8_t *g_zs_tramp_page;
static unsigned long g_zs_tramp_entry; /* Thumb (|1) */
static volatile uint32_t g_zs_reading; /* (max << 16) | current */
static volatile int g_zs_req_active;
static volatile unsigned g_zs_req_target;
static volatile unsigned g_zs_req_ms;

/* ViewIndexPb (viewUnified3.so) vtable slots — verified A7R3 v3.10 */
#define VU3_IDX_SLOT_DTOR1      0x000ae9a0UL /* vptr[8] */
#define VU3_IDX_SLOT_DTOR2      0x000ae9a4UL /* vptr[9] */
#define VU3_IDX_SLOT_INIT       0x000aea58UL /* vptr[54] */
#define VU3_IDX_SLOT_EXIT       0x000aea64UL /* vptr[57] */
#define VU3_IDX_SLOT_EV         0x000aea6cUL /* vptr[59] onEvent */
#define VU3_IDX_SLOT_ACT        0x000aea78UL /* vptr[62] dispatchAction */
#define VU3_IDX_DTOR1_REAL      0x00088985UL /* Thumb */
#define VU3_IDX_DTOR2_REAL      0x000889f1UL /* Thumb */
#define VU3_IDX_INIT_REAL       0x00088b91UL /* Thumb */
#define VU3_IDX_EXIT_REAL       0x0008bfa5UL /* Thumb */
#define VU3_IDX_EV_REAL         0x0008d555UL /* Thumb */
#define VU3_IDX_ACT_REAL        0x0008ee85UL /* Thumb */
#define VU2_PB_BASE_INDEX       0x20u        /* setCurrentViewPbBase(0x20) in ViewIndexPb::init */
#define IDX_MODE_BACKUP_ID      0x01070042u  /* byte 1 = 25-up, byte 2 = 9-up */

#define VU2_PB_BASE_INDEX       0x20u        /* setCurrentViewPbBase(0x20) in ViewIndexPb::init */
#define IDX_MODE_BACKUP_ID      0x01070042u  /* byte 1 = 25-up, byte 2 = 9-up */
#define VU3_IDX_WIDGET_ID       0x976a8423u  /* PAS_Index widget id */
#define VU3_PLT_GET_WIDGET      0x0001bd94UL
#define VU3_PLT_TO_PAS_INDEX    0x0001bcb8UL
#define VU3_PLT_GET_STEP_NUM    0x0001b6a4UL
#define VU3_PLT_GET_LINE_NUM    0x0001bcc4UL
#define VU3_PLT_GET_HLT_POS     0x0001c020UL
#define VU3_PLT_CONV_HLT_AREA   0x0001aff4UL

/* ViewDeleteThis4Single (viewUnified5.so) lazy hook state */
static int g_del_hooked;
static volatile int g_del_open;
static volatile void *g_del_this;
static volatile unsigned long *g_del_dtor1_slot;
static volatile unsigned long *g_del_dtor2_slot;
static volatile unsigned long *g_del_init_slot;
static volatile unsigned long *g_del_exit_slot;
static volatile unsigned long *g_del_ev_slot;
static unsigned long g_orig_del_dtor1;
static unsigned long g_orig_del_dtor2;
static unsigned long g_orig_del_init;
static unsigned long g_orig_del_exit;
static unsigned long g_orig_del_ev;
static vzp_dtor_fn g_real_del_dtor1;
static vzp_dtor_fn g_real_del_dtor2;
static vzp_init_fn g_real_del_init;
static vzp_exit_fn g_real_del_exit;
static vzp_ev_fn   g_real_del_ev;

/* ViewIndexPb (viewUnified3.so) lazy hook state */
static int g_idx_hooked;
static volatile int g_idx_open;
static volatile void *g_idx_this;
static volatile unsigned g_idx_req_act;
static volatile int g_idx_step;
static volatile int g_idx_line;
static volatile int g_idx_area = -1;
static volatile unsigned long *g_idx_dtor1_slot;
static volatile unsigned long *g_idx_dtor2_slot;
static volatile unsigned long *g_idx_init_slot;
static volatile unsigned long *g_idx_exit_slot;
static volatile unsigned long *g_idx_ev_slot;
static volatile unsigned long *g_idx_act_slot;
static unsigned long g_orig_idx_dtor1;
static unsigned long g_orig_idx_dtor2;
static unsigned long g_orig_idx_init;
static unsigned long g_orig_idx_exit;
static unsigned long g_orig_idx_ev;
static unsigned long g_orig_idx_act;
static vzp_dtor_fn g_real_idx_dtor1;
static vzp_dtor_fn g_real_idx_dtor2;
static vzp_init_fn g_real_idx_init;
static vzp_exit_fn g_real_idx_exit;
static vzp_ev_fn   g_real_idx_ev;
static vzp_act_fn  g_real_idx_act;

static unsigned long g_vu3_base;
static int g_vzp_hooked;
static volatile unsigned long *g_vzp_dtor1_slot;
static volatile unsigned long *g_vzp_dtor2_slot;
static volatile unsigned long *g_vzp_open_slot;
static volatile unsigned long *g_vzp_init_slot;
static volatile unsigned long *g_vzp_exit_slot;
static volatile unsigned long *g_vzp_ev_slot;
static volatile unsigned long *g_vzp_act_slot;
static unsigned long g_orig_vzp_dtor1;
static unsigned long g_orig_vzp_dtor2;
static unsigned long g_orig_vzp_open;
static unsigned long g_orig_vzp_init;
static unsigned long g_orig_vzp_exit;
static unsigned long g_orig_vzp_ev;
static unsigned long g_orig_vzp_act;
static vzp_dtor_fn g_real_vzp_dtor1;
static vzp_dtor_fn g_real_vzp_dtor2;
static vzp_open_fn g_real_vzp_open;
static vzp_init_fn g_real_vzp_init;
static vzp_exit_fn g_real_vzp_exit;
static vzp_ev_fn   g_real_vzp_ev;
static vzp_act_fn  g_real_vzp_act;

static volatile unsigned g_other_cb_id;
static volatile unsigned g_other_cb_len;
static volatile unsigned g_other_cb_seq;
static unsigned g_last_other_seq;
static volatile unsigned g_still_cap_ms;
static volatile unsigned g_last_cap_any_ms;

/* Runs synchronously on the input thread before the native app consumes a
 * non-navigation key. Arm reticle suppression here so a popup opened by this
 * key (e.g. the playback delete confirmation) is drawn over a clean screen and
 * the box is not re-stamped on top of it. */
static void pb_nonnative_key_cb(unsigned code)
{
    if (!g_pb_installed)
        return;
    if (code == A7R3_KEY_S2 || code == A7R3_KEY_REMOTE_S2) {
        unsigned now = a7r3_now_ms();
        unsigned ts = now ? now : 1u;
        g_still_cap_ms = ts;
        g_last_cap_any_ms = ts;
        a7r3_dsb();
        a7r3_frame_mask_on_shutter();
    }
    if (!g_pb_enabled || !g_in_still_pb || !g_focus_valid)
        return;
    if (!a7r3_fb_pb_box_is_active())
        return;
    g_nonnative_code = code;
    a7r3_dsb();
    g_nonnative_seq++;
    a7r3_fb_pb_box_suppress();
}

static unsigned rd16(const uint8_t *p, int big_endian)
{
    if (big_endian)
        return ((unsigned)p[0] << 8) | (unsigned)p[1];
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static unsigned rd32(const uint8_t *p, int big_endian)
{
    if (big_endian)
        return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) |
               ((unsigned)p[2] << 8)  | (unsigned)p[3];
    return (unsigned)p[0] | ((unsigned)p[1] << 8) |
           ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

static int range_ok(unsigned off, unsigned need, unsigned total)
{
    return (off <= total) && (need <= total - off);
}

static unsigned find_tiff_header(const uint8_t *buf, unsigned len, int *out_be)
{
    unsigned limit = (len < 512u) ? len : 512u;
    unsigned i;

    if (len < 8u)
        return ~0u;
    for (i = 0u; i + 8u <= limit; i++) {
        if (buf[i] == 'I' && buf[i + 1u] == 'I' &&
            buf[i + 2u] == 0x2au && buf[i + 3u] == 0x00u) {
            *out_be = 0;
            return i;
        }
        if (buf[i] == 'M' && buf[i + 1u] == 'M' &&
            buf[i + 2u] == 0x00u && buf[i + 3u] == 0x2au) {
            *out_be = 1;
            return i;
        }
    }
    return ~0u;
}

static int parse_sony_focus_exif(const uint8_t *buf, unsigned len,
                                 unsigned *out_w, unsigned *out_h,
                                 unsigned *out_x, unsigned *out_y,
                                 unsigned *out_orient)
{
    int be = 0;
    unsigned tiff_off, ifd0_rel, n0, i;
    unsigned orient = 1u;
    unsigned exif_ifd_rel = 0u;
    unsigned mn_rel = 0u, mn_len = 0u;
    unsigned mn_abs, mn_ifd, mn_cnt, tiff_avail;

    if (!buf || len < 16u)
        return 0;

    tiff_off = find_tiff_header(buf, len, &be);
    if (tiff_off == ~0u || !range_ok(tiff_off, 8u, len))
        return 1;

    tiff_avail = len - tiff_off;
    ifd0_rel = rd32(buf + tiff_off + 4u, be);
    if (!range_ok(ifd0_rel, 2u, tiff_avail))
        return 1;

    n0 = rd16(buf + tiff_off + ifd0_rel, be);
    if (n0 > 64u)
        n0 = 64u;
    for (i = 0u; i < n0; i++) {
        unsigned eoff = ifd0_rel + 2u + i * 12u;
        unsigned tag;
        if (!range_ok(eoff, 12u, tiff_avail))
            break;
        tag = rd16(buf + tiff_off + eoff, be);
        if (tag == 0x0112u) {
            orient = rd16(buf + tiff_off + eoff + 8u, be);
        } else if (tag == 0x8769u) {
            exif_ifd_rel = rd32(buf + tiff_off + eoff + 8u, be);
        }
    }
    if (out_orient)
        *out_orient = orient;
    if (exif_ifd_rel == 0u || !range_ok(exif_ifd_rel, 2u, tiff_avail))
        return 2;

    n0 = rd16(buf + tiff_off + exif_ifd_rel, be);
    if (n0 > 128u)
        n0 = 128u;
    for (i = 0u; i < n0; i++) {
        unsigned eoff = exif_ifd_rel + 2u + i * 12u;
        unsigned tag;
        if (!range_ok(eoff, 12u, tiff_avail))
            break;
        tag = rd16(buf + tiff_off + eoff, be);
        if (tag == 0x927cu) {
            mn_len = rd32(buf + tiff_off + eoff + 4u, be);
            mn_rel = rd32(buf + tiff_off + eoff + 8u, be);
            break;
        }
    }
    if (mn_rel == 0u || !range_ok(mn_rel, 14u, tiff_avail))
        return 3;

    mn_abs = tiff_off + mn_rel;
    if (mn_len < 16u || !range_ok(mn_abs, mn_len, len))
        mn_len = len - mn_abs;

    /* Sony MakerNote typically begins with "SONY DSC \0\0\0" (12 bytes) */
    if (mn_len >= 14u &&
        buf[mn_abs + 0u] == 'S' && buf[mn_abs + 1u] == 'O' &&
        buf[mn_abs + 2u] == 'N' && buf[mn_abs + 3u] == 'Y') {
        mn_ifd = mn_abs + 12u;
    } else {
        mn_ifd = mn_abs;
    }
    if (!range_ok(mn_ifd, 2u, len))
        return 3;

    mn_cnt = rd16(buf + mn_ifd, be);
    if (mn_cnt == 0u || mn_cnt > 256u) {
        if (range_ok(mn_abs, 14u, len)) {
            mn_ifd = mn_abs + 12u;
            mn_cnt = rd16(buf + mn_ifd, be);
        }
    }
    if (mn_cnt == 0u || mn_cnt > 256u)
        return 3;

    for (i = 0u; i < mn_cnt; i++) {
        unsigned eoff = mn_ifd + 2u + i * 12u;
        unsigned tag, typ, cnt, val_rel, voff, elem_sz, need_bytes;
        unsigned fw, fh, fx, fy;
        if (!range_ok(eoff, 12u, len))
            break;
        tag = rd16(buf + eoff, be);
        if (tag != 0x2027u)
            continue;
        typ = rd16(buf + eoff + 2u, be);
        cnt = rd32(buf + eoff + 4u, be);
        val_rel = rd32(buf + eoff + 8u, be);
        if (cnt < 4u || (typ != 3u && typ != 4u))
            return 4;
        elem_sz = (typ == 3u) ? 2u : 4u;
        need_bytes = 4u * elem_sz;
        if (range_ok(val_rel, need_bytes, tiff_avail))
            voff = tiff_off + val_rel;
        else if (range_ok(val_rel, need_bytes, len - mn_abs))
            voff = mn_abs + val_rel;
        else
            return 4;

        if (typ == 3u) {
            fw = rd16(buf + voff + 0u, be);
            fh = rd16(buf + voff + 2u, be);
            fx = rd16(buf + voff + 4u, be);
            fy = rd16(buf + voff + 6u, be);
        } else {
            fw = rd32(buf + voff + 0u, be);
            fh = rd32(buf + voff + 4u, be);
            fx = rd32(buf + voff + 8u, be);
            fy = rd32(buf + voff + 12u, be);
        }
        if (fw == 0u || fh == 0u || fw > 32768u || fh > 32768u || fx >= fw || fy >= fh)
            return 4;
        *out_w = fw;
        *out_h = fh;
        *out_x = fx;
        *out_y = fy;
        return 5;
    }
    return 4;
}

static unsigned udiv32(unsigned num, unsigned den)
{
    unsigned q = 0u, r = 0u;
    int b;
    if (den == 0u)
        return 0u;
    for (b = 31; b >= 0; b--) {
        r = (r << 1) | ((num >> (unsigned)b) & 1u);
        if (r >= den) {
            r -= den;
            q |= (1u << (unsigned)b);
        }
    }
    return q;
}

static void compute_osd_coords(unsigned iw, unsigned ih,
                               unsigned fx, unsigned fy,
                               unsigned orient, unsigned main_rot,
                               int *out_cx, int *out_cy)
{
    unsigned eff = 1u;
    unsigned rx, ry, rw, rh;
    unsigned disp_w, disp_h, off_x, off_y;

    if (orient == 1u || orient == 3u || orient == 6u || orient == 8u) {
        eff = orient;
    } else if (main_rot == 1u || main_rot == 90u) {
        eff = 6u;
    } else if (main_rot == 2u || main_rot == 180u) {
        eff = 3u;
    } else if (main_rot == 3u || main_rot == 270u) {
        eff = 8u;
    }

    switch (eff) {
    case 6u: /* 90 deg CW */
        rx = (ih - 1u) - fy;
        ry = fx;
        rw = ih;
        rh = iw;
        break;
    case 8u: /* 270 deg CW */
        rx = fy;
        ry = (iw - 1u) - fx;
        rw = ih;
        rh = iw;
        break;
    case 3u: /* 180 deg */
        rx = (iw - 1u) - fx;
        ry = (ih - 1u) - fy;
        rw = iw;
        rh = ih;
        break;
    default:
        rx = fx;
        ry = fy;
        rw = iw;
        rh = ih;
        break;
    }

    if (rw * A7R3_FB_H >= rh * A7R3_FB_W) {
        disp_w = A7R3_FB_W;
        disp_h = udiv32(A7R3_FB_W * rh, rw);
        if (disp_h == 0u)
            disp_h = 1u;
        if (disp_h > A7R3_FB_H)
            disp_h = A7R3_FB_H;
        off_x = 0u;
        off_y = (A7R3_FB_H - disp_h) >> 1;
    } else {
        disp_h = A7R3_FB_H;
        disp_w = udiv32(A7R3_FB_H * rw, rh);
        if (disp_w == 0u)
            disp_w = 1u;
        if (disp_w > A7R3_FB_W)
            disp_w = A7R3_FB_W;
        off_x = (A7R3_FB_W - disp_w) >> 1;
        off_y = 0u;
    }

    {
        int cx = (int)(off_x + udiv32(rx * disp_w, rw));
        int cy = (int)(off_y + udiv32(ry * disp_h, rh));
        if (cx < 0)
            cx = 0;
        else if (cx >= (int)A7R3_FB_W)
            cx = (int)A7R3_FB_W - 1;
        if (cy < 0)
            cy = 0;
        else if (cy >= (int)A7R3_FB_H)
            cy = (int)A7R3_FB_H - 1;
        *out_cx = cx;
        *out_cy = cy;
    }
}

__attribute__((noinline))
static int feacore_send_cb_hook(void *self, unsigned cb_id, void *cb_data, unsigned cb_len)
{
    if (cb_id == CB_ID_PLAY_STILL_SINGLE && cb_data != NULL && cb_len >= 0x40u) {
        unsigned *w = (unsigned *)cb_data;
        unsigned err_cd   = w[0];
        unsigned main_w   = w[2];
        unsigned main_h   = w[3];
        unsigned main_rot = w[4];
        unsigned err_exif = w[8];
        unsigned exif_va  = w[9];
        unsigned exif_sz  = w[10];
        int is_ours = 0;
        int no_exif_req;
        unsigned fw = 0u, fh = 0u, fx = 0u, fy = 0u, orient = 1u;
        unsigned s;
        int stage = 0;

        g_pb_is_movie = 0;

        for (s = 0u; s < EXIF_RING_SLOTS; s++) {
            if (exif_va == (unsigned long)(uintptr_t)g_exif_ring[s]) {
                is_ours = 1;
                break;
            }
        }
        no_exif_req = (!is_ours && err_exif == 0x2au && exif_va == 0u && exif_sz == 0u);

        g_last_cb_id   = cb_id;
        g_last_cb_len  = cb_len;
        g_last_err_cd  = err_cd;
        g_last_main_w  = main_w;
        g_last_main_h  = main_h;
        g_last_main_rot = main_rot;
        g_last_err_exif = err_exif;
        g_last_exif_sz  = exif_sz;
        g_last_exif_hdr = 0u;

        if (err_cd == 0u && err_exif == 0u && exif_va > 0x10000UL &&
            exif_sz >= 16u && exif_sz <= (4u * 1024u * 1024u)) {
            const uint8_t *ebuf = (const uint8_t *)(uintptr_t)exif_va;
            g_last_exif_hdr = rd32(ebuf, 1);
            stage = parse_sony_focus_exif(ebuf, exif_sz, &fw, &fh, &fx, &fy, &orient);
        }

        if (is_ours) {
            /* Always restore stock no-EXIF fields before libObj sees the callback. */
            w[8] = 0x2au;
            w[9] = 0u;
            w[10] = 0u;
            a7r3_dsb();
        }

        g_parse_stage = (unsigned)stage;
        g_floc_w = fw;
        g_floc_h = fh;
        g_floc_x = fx;
        g_floc_y = fy;
        g_exif_orient = orient;

        if (err_cd == 0u) {
            if (stage == 5) {
                int cx = 320, cy = 240;
                compute_osd_coords(fw, fh, fx, fy, orient, main_rot, &cx, &cy);
                g_osd_cx = cx;
                g_osd_cy = cy;
                g_focus_valid = 1;
            } else if (!no_exif_req) {
                g_focus_valid = 0;
            }
        }
        a7r3_dsb();
        g_still_cap_ms = 0u;
        g_cb_seq++;
        a7r3_dsb();
    } else if (cb_id == CB_ID_READ_STILL_SINGLE || (cb_id & 0xff000000u) == 0x40000000u) {
        if (cb_id == 0x4000000cu || cb_id == 0x40000012u ||
            cb_id == 0x40000077u || cb_id == 0x4000800du) {
            unsigned now = a7r3_now_ms();
            unsigned ts = now ? now : 1u;
            g_still_cap_ms = ts;
            g_last_cap_any_ms = ts;
            a7r3_dsb();
            if (cb_id == 0x4000000cu)
                a7r3_frame_mask_on_shutter();
        }
        if (cb_id == CB_ID_PLAY_MOVIE_START ||
            cb_id == CB_ID_PLAY_MOVIE_OPEN  ||
            cb_id == CB_ID_PLAY_MOVIE_THUMB ||
            cb_id == CB_ID_PLAY_MOVIE_TICK0 ||
            cb_id == CB_ID_PLAY_MOVIE_TICK1) {
            g_pb_is_movie = 1;
            g_focus_valid = 0;
            a7r3_dsb();
            a7r3_fb_overlay_hide();
            a7r3_fb_badge_hide();
        }
        g_other_cb_id = cb_id;
        g_other_cb_len = cb_len;
        a7r3_dsb();
        g_other_cb_seq++;
    }

    return g_real_send_cb(self, cb_id, cb_data, cb_len);
}

unsigned a7r3_pb_focus_main_info(unsigned *w, unsigned *h, unsigned *rot, unsigned *orient)
{
    if (w) *w = g_last_main_w;
    if (h) *h = g_last_main_h;
    if (rot) *rot = g_last_main_rot;
    if (orient) *orient = g_exif_orient;
    return g_cb_seq;
}

unsigned a7r3_pb_focus_still_cap_ms(void)
{
    return g_still_cap_ms;
}

unsigned a7r3_pb_focus_last_cap_ms(void)
{
    return g_last_cap_any_ms;
}

__attribute__((noinline))
static int play_still_single_hook(void *self, unsigned long media,
                                  unsigned e0, unsigned e1, unsigned e2, unsigned e3,
                                  unsigned long opt, void *ctrl, void *exif_buf,
                                  unsigned flag, void *raw_info)
{
    g_in_still_pb = 1;
    g_pb_is_movie = 0;
    if (g_pb_enabled && exif_buf == NULL) {
        unsigned slot = g_exif_slot_idx;
        g_exif_slot_idx = slot + 1u;
        exif_buf = (void *)&g_exif_areas[slot & (EXIF_RING_SLOTS - 1u)];
    }
    a7r3_dsb();
    return g_real_play_single(self, media, e0, e1, e2, e3,
                              opt, ctrl, exif_buf, flag, raw_info);
}

static void pbz_drain_vspb_ui(void *self);
static void pbz_drain_vzp_ui(void *self);
static int  pbz_send_step_cmd(unsigned long mag_mode);

void a7r3_pb_focus_on_disp_mode(int mode)
{
    g_pb_disp_mode = mode;
    a7r3_dsb();
    (void)pbz_drain_vspb_ui;
    (void)pbz_drain_vzp_ui;
}

int a7r3_pb_focus_disp_mode(void)
{
    return g_pb_disp_mode;
}

__attribute__((noinline))
static int pb_get_disp_type_hook(void)
{
    int t = g_real_get_disp_type();
    g_pb_group_type = t;
    a7r3_dsb();
    a7r3_pb_wave_note_group_type(t);
    return t;
}

static void refresh_pb_group_type_ui(void *self)
{
    if (g_real_get_disp_type != NULL)
        g_pb_group_type = g_real_get_disp_type();
    if (self != NULL && a7r3_pm_readable((const char *)self + 0x118, 4u))
        g_pb_disp_mode = *(const int *)((const char *)self + 0x118);
    a7r3_dsb();
}

static int pbz_send_init_ratio_min(void)
{
    void *ps, *p_type, *p_ratio;
    if (!g_pbz_api_ready)
        return -1;
    ps = g_pbz_new(0x14u);
    if (!ps)
        return -2;
    g_pbz_ps_ctor(ps, 0u);
    p_type = g_pbz_new(0x14u);
    p_ratio = g_pbz_new(0x14u);
    if (!p_type || !p_ratio) {
        g_pbz_ps_dtor(ps);
        return -3;
    }
    g_pbz_prmlong_ctor(p_type, 0UL);                  /* InitRatioType 0 = use iniRatio */
    g_pbz_prmlong_ctor(p_ratio, PBZ_INIT_MIN_RATIO);  /* Sony type-3 constant 110 */
    g_pbz_ps_add(ps, 0x102UL, p_type);
    g_pbz_ps_add(ps, 0x103UL, p_ratio);
    g_pbz_req_exec(PBZ_MODEL_ID, 2UL, ps);
    return 0;
}

static void pbz_drain_vspb_ui(void *self)
{
    if (!self || !g_pbz_api_ready)
        return;
    if (g_pbz_req_open) {
        g_pbz_req_open = 0;
        a7r3_dsb();
        (void)pbz_send_init_ratio_min();
        g_pbz_req_preseed_post = 1;
        g_pbz_open_view(self, PBZ_VIEW_NAME, 0, 0);
        g_pbz_open_seq++;
        a7r3_dsb();
    }
}

static void pbz_drain_vzp_ui(void *self)
{
    if (!self || !g_pbz_api_ready)
        return;
    if (g_pbz_req_exit) {
        g_pbz_req_exit = 0;
        a7r3_dsb();
        if (g_real_vzp_act)
            (void)g_real_vzp_act(self, PBZ_ACT_EXIT, 0u, 0u);
        else if (g_pbz_close_view)
            g_pbz_close_view(self, PBZ_VIEW_NAME);
        g_pbz_exit_seq++;
        a7r3_dsb();
    }
}

__attribute__((noinline))
static int vzp_open_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vzp_open(self, a1, a2, a3);
    g_cur_vzp = self;
    if (self && a7r3_pm_readable(self, 0x134u)) {
        unsigned mode = *(const unsigned *)((const uint8_t *)self + 4u);
        unsigned boot = *(const unsigned *)((const uint8_t *)self + 0x130u);
        if (g_pbz_force_min_once && boot == 0u) {
            /* Match stock double-tap boot element (0x63) so Sony's native
             * 60fps single-finger touch-drag stays enabled in ViewZoomPb. */
            *(unsigned *)((uint8_t *)self + 0x130u) = 0x63u;
            boot = 0x63u;
        }
        a7r3_log_hex("SDK_PBZ_OPEN_MODE=", ((mode & 0xffffu) << 16) | (boot & 0xffffu));
    }
    a7r3_dsb();
    return rc;
}

__attribute__((noinline))
static int vzp_init_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vzp_init(self, a1, a2, a3);
    g_cur_vzp = self;
    if (self && a7r3_pm_readable(self, 0x134u)) {
        unsigned mode = *(const unsigned *)((const uint8_t *)self + 4u);
        unsigned boot = *(const unsigned *)((const uint8_t *)self + 0x130u);
        a7r3_log_hex("SDK_PBZ_INIT_MODE=", ((mode & 0xffffu) << 16) | (boot & 0xffffu));
    }
    a7r3_dsb();
    if (g_pbz_req_preseed_post) {
        g_pbz_req_preseed_post = 0;
        (void)pbz_send_init_ratio_min();
    }
    return rc;
}

__attribute__((noinline))
static int vzp_exit_hook(void *self)
{
    if (g_cur_vzp == self)
        g_cur_vzp = NULL;
    g_pbz_req_exit = 0;
    a7r3_dsb();
    return g_real_vzp_exit(self);
}

__attribute__((noinline))
static int vzp_ev_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vzp_ev(self, a1, a2, a3);
    g_cur_vzp = self;
    return rc;
}

static unsigned zs_nearest_index(unsigned percent, unsigned minimum, unsigned steps)
{
    /* Match Sony's 1.1^index loop so the physical wheel stays aligned. */
    unsigned val = (minimum >= 100u ? minimum : 100u) * 100u;
    unsigned k = 0u;
    while (k < steps && (val * 105u) < (percent * 10000u)) {
        val += val / 10u;
        k++;
    }
    return k;
}

static unsigned zs_ratio_for_index(unsigned minimum, unsigned index)
{
    /* 32-bit fixed-point minimum * 1.1^index (no __aeabi_uldivmod needed). */
    unsigned val = (minimum >= 100u ? minimum : 100u) * 1000u;
    unsigned k;
    for (k = 0u; k < index; k++) {
        val += val / 10u;
        if (val > 4095000u) {
            val = 4095000u;
            break;
        }
    }
    return val / 1000u;
}

__attribute__((used))
static void pbz_zoom_apply_post(void *ctx, struct a7r3_zoom_scale *s,
                                unsigned movement, unsigned flag)
{
    (void)ctx;
    (void)movement;
    (void)flag;
    if (!s)
        return;
    if (s->mode == 1u && s->reference != 0u && s->minimum == 100u &&
        s->maximum >= 110u && s->maximum <= 4095u &&
        s->steps != 0u && s->steps <= 100u && s->index <= s->steps) {
        if (g_zs_req_active && (unsigned)(a7r3_now_ms() - g_zs_req_ms) <= 1200u) {
            unsigned target = g_zs_req_target;
            unsigned idx, ratio;
            g_zs_req_active = 0;
            a7r3_dsb();
            if (target < 100u)
                target = 100u;
            if (target > (unsigned)s->maximum)
                target = (unsigned)s->maximum;
            idx = zs_nearest_index(target, s->minimum, s->steps);
            ratio = zs_ratio_for_index(s->minimum, idx);
            if (ratio < 100u)
                ratio = 100u;
            if (ratio > (unsigned)s->maximum)
                ratio = (unsigned)s->maximum;
            /* PRESERVE mode, reference, maximum, minimum, reserved, padding, steps. */
            s->index   = (uint8_t)idx;
            s->current = (uint16_t)ratio;
            s->first   = (uint16_t)ratio;
            s->saved   = 0u;
        }
        g_zs_reading = ((uint32_t)s->maximum << 16) | (uint32_t)s->current;
        a7r3_dsb();
    }
}

__attribute__((used))
static unsigned long pbz_get_zs_tramp(void)
{
    return g_zs_tramp_entry;
}

__attribute__((naked, noinline))
static void pbz_zoom_apply_hook_naked(void)
{
    __asm__ volatile(
        "push   {r0, r1, r2, r3, r4, r5, r6, lr}\n\t"
        "sub    sp, sp, #64\n\t"
        "mov    r0, sp\n\t"
        "add    r1, sp, #96\n\t"
        "mov    r2, #16\n\t"
        "1:\n\t"
        "ldm    r1!, {r4}\n\t"
        "stm    r0!, {r4}\n\t"
        "subs   r2, r2, #1\n\t"
        "bne    1b\n\t"
        "bl     pbz_get_zs_tramp\n\t"
        "mov    r5, r0\n\t"
        "ldr    r0, [sp, #64]\n\t"
        "ldr    r1, [sp, #68]\n\t"
        "ldr    r2, [sp, #72]\n\t"
        "ldr    r3, [sp, #76]\n\t"
        "blx    r5\n\t"
        "add    sp, sp, #64\n\t"
        "ldm    sp, {r0, r1, r2, r3}\n\t"
        "bl     pbz_zoom_apply_post\n\t"
        "movs   r0, #0\n\t"
        "add    sp, sp, #4\n\t"
        "pop    {r1, r2, r3, r4, r5, r6, lr}\n\t"
        "bx     lr\n\t"
    );
}

static void pbz_try_hook_zoom_scale(unsigned long obj_base)
{
    uint8_t *target, *page;
    uint32_t *tramp32;
    uint32_t *patch32;
    unsigned i;

    if (g_zs_hooked || !obj_base)
        return;
    target = (uint8_t *)(uintptr_t)(obj_base + LIBOBJ_ZOOM_APPLY_OFF);
    if (!a7r3_pm_readable(target, 16u))
        return;
    for (i = 0u; i < 16u; i++) {
        if (target[i] != g_zs_expected_prologue[i]) {
            a7r3_log_hex("SDK_ZS_MISMATCH=", *(const unsigned long *)target);
            return;
        }
    }
    g_zs_tramp_page = (uint8_t *)a7r3_mmap2(NULL, 4096u, 7 /* RWX */, 0x22 /* MAP_PRIVATE|ANON */, -1, 0);
    if (!g_zs_tramp_page || (intptr_t)g_zs_tramp_page < 0) {
        g_zs_tramp_page = NULL;
        a7r3_log_hex("SDK_ZS_MMAP_FAIL=", 1UL);
        return;
    }
    for (i = 0u; i < 16u; i++)
        g_zs_tramp_page[i] = target[i];
    /* Thumb-2: ldr.w pc, [pc, #0] (0xf8df 0xf000) -> jump to target+16 | 1 */
    tramp32 = (uint32_t *)(g_zs_tramp_page + 16u);
    tramp32[0] = 0xf000f8dfu;
    tramp32[1] = ((uint32_t)(uintptr_t)(target + 16u)) | 1u;
    (void)a7r3_sys3(A7R3_SYS_CACHEFLUSH_NR, (long)(uintptr_t)g_zs_tramp_page,
                    (long)(uintptr_t)(g_zs_tramp_page + 32u), 0L);

    g_zs_tramp_entry = ((unsigned long)(uintptr_t)g_zs_tramp_page) | 1UL;
    for (i = 0u; i < 8u; i++)
        g_zs_orig_bytes[i] = target[i];

    page = (uint8_t *)(((uintptr_t)target) & ~(uintptr_t)4095u);
    if (a7r3_sys3(A7R3_SYS_MPROTECT_NR, (long)(uintptr_t)page, 4096L, 7L /* RWX */) != 0) {
        a7r3_log_hex("SDK_ZS_MPROT_FAIL=", 1UL);
        return;
    }
    patch32 = (uint32_t *)target;
    a7r3_dsb();
    patch32[0] = 0xf000f8dfu;
    /* pbz_zoom_apply_hook_naked is compiled as ARM (not Thumb) — DO NOT OR | 1u! */
    patch32[1] = (uint32_t)(uintptr_t)&pbz_zoom_apply_hook_naked;
    a7r3_dsb();
    (void)a7r3_sys3(A7R3_SYS_CACHEFLUSH_NR, (long)(uintptr_t)target,
                    (long)(uintptr_t)(target + 8u), 0L);
    (void)a7r3_sys3(A7R3_SYS_MPROTECT_NR, (long)(uintptr_t)page, 4096L, 5L /* RX */);

    g_zs_patch_addr = target;
    g_zs_hooked = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_ZS_HOOK=", 1UL);
}

static void pbz_remove_zoom_scale(void)
{
    uint8_t *page;
    uint32_t *patch32;
    uint32_t orig32[2];
    if (!g_zs_hooked || !g_zs_patch_addr)
        return;
    g_zs_req_active = 0;
    a7r3_dsb();
    orig32[0] = ((const uint32_t *)g_zs_orig_bytes)[0];
    orig32[1] = ((const uint32_t *)g_zs_orig_bytes)[1];
    page = (uint8_t *)(((uintptr_t)g_zs_patch_addr) & ~(uintptr_t)4095u);
    if (a7r3_sys3(A7R3_SYS_MPROTECT_NR, (long)(uintptr_t)page, 4096L, 7L) == 0) {
        patch32 = (uint32_t *)g_zs_patch_addr;
        a7r3_dsb();
        patch32[0] = orig32[0];
        patch32[1] = orig32[1];
        a7r3_dsb();
        (void)a7r3_sys3(A7R3_SYS_CACHEFLUSH_NR, (long)(uintptr_t)g_zs_patch_addr,
                        (long)(uintptr_t)(g_zs_patch_addr + 8u), 0L);
        (void)a7r3_sys3(A7R3_SYS_MPROTECT_NR, (long)(uintptr_t)page, 4096L, 5L);
    }
    g_zs_hooked = 0;
    g_zs_patch_addr = NULL;
    a7r3_log_hex("SDK_ZS_RESTORED=", 1UL);
}

void a7r3_pb_zoom_arm_min_entry(void)
{
    if (g_zs_hooked) {
        g_zs_req_target = 100u; /* frame-0 minimum ratio, preserving native 0x102/reference/drag! */
        g_zs_req_ms = a7r3_now_ms();
        g_zs_req_active = 1;
        a7r3_dsb();
        a7r3_log_hex("SDK_ZS_ARM_MIN=", 100UL);
        return;
    }
    g_pbz_force_min_once = 1;
    g_pbz_force_min_ms = a7r3_now_ms();
    a7r3_dsb();
    a7r3_log_hex("SDK_PBZ_ARM_MIN=", 1UL);
}

__attribute__((noinline))
static int vzp_act_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vzp_act(self, a1, a2, a3);
    g_cur_vzp = self;
    return rc;
}

__attribute__((noinline))
static void *vzp_dtor1_hook(void *self)
{
    if (g_cur_vzp == self)
        g_cur_vzp = NULL;
    g_pbz_req_exit = 0;
    a7r3_dsb();
    return g_real_vzp_dtor1(self);
}

__attribute__((noinline))
static void *vzp_dtor2_hook(void *self)
{
    if (g_cur_vzp == self)
        g_cur_vzp = NULL;
    g_pbz_req_exit = 0;
    a7r3_dsb();
    return g_real_vzp_dtor2(self);
}

__attribute__((noinline))
static int del_init_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_del_init(self, a1, a2, a3);
    g_del_this = self;
    g_del_open = 1;
    a7r3_dsb();
    return rc;
}

__attribute__((noinline))
static int del_exit_hook(void *self)
{
    g_del_open = 0;
    g_del_this = NULL;
    a7r3_dsb();
    return g_real_del_exit(self);
}

__attribute__((noinline))
static int del_ev_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_del_ev(self, a1, a2, a3);
    g_del_this = self;
    g_del_open = 1;
    a7r3_dsb();
    return rc;
}

__attribute__((noinline))
static void *del_dtor1_hook(void *self)
{
    if (g_del_this == self) {
        g_del_open = 0;
        g_del_this = NULL;
        a7r3_dsb();
    }
    return g_real_del_dtor1(self);
}

__attribute__((noinline))
static void *del_dtor2_hook(void *self)
{
    if (g_del_this == self) {
        g_del_open = 0;
        g_del_this = NULL;
        a7r3_dsb();
    }
    return g_real_del_dtor2(self);
}

static void pbz_try_hook_vu5(void)
{
    unsigned long vu5_base;
    volatile unsigned long *dtor1_slot, *dtor2_slot, *init_slot, *exit_slot;

    if (g_del_hooked)
        return;
    vu5_base = a7r3_mod_base("/viewUnified5.so");
    if (!vu5_base)
        return;

    dtor1_slot = (volatile unsigned long *)(vu5_base + VU5_DELTHIS_SLOT_DTOR1);
    dtor2_slot = (volatile unsigned long *)(vu5_base + VU5_DELTHIS_SLOT_DTOR2);
    init_slot  = (volatile unsigned long *)(vu5_base + VU5_DELTHIS_SLOT_INIT);
    exit_slot  = (volatile unsigned long *)(vu5_base + VU5_DELTHIS_SLOT_EXIT);
    volatile unsigned long *ev_slot = (volatile unsigned long *)(vu5_base + VU5_DELTHIS_SLOT_EV);

    if (!a7r3_pm_writable((const void *)dtor1_slot, 4u) ||
        !a7r3_pm_writable((const void *)dtor2_slot, 4u) ||
        !a7r3_pm_writable((const void *)init_slot, 4u)  ||
        !a7r3_pm_writable((const void *)exit_slot, 4u)  ||
        !a7r3_pm_writable((const void *)ev_slot, 4u))
        return;

    if (*dtor1_slot != (vu5_base + VU5_DELTHIS_DTOR1_REAL) ||
        *dtor2_slot != (vu5_base + VU5_DELTHIS_DTOR2_REAL) ||
        *init_slot  != (vu5_base + VU5_DELTHIS_INIT_REAL)  ||
        *exit_slot  != (vu5_base + VU5_DELTHIS_EXIT_REAL)  ||
        *ev_slot    != (vu5_base + VU5_DELTHIS_EV_REAL)) {
        a7r3_log_hex("SDK_PBDEL_MISMATCH=", *init_slot);
        return;
    }

    g_orig_del_dtor1 = *dtor1_slot;
    g_orig_del_dtor2 = *dtor2_slot;
    g_orig_del_init  = *init_slot;
    g_orig_del_exit  = *exit_slot;
    g_orig_del_ev    = *ev_slot;
    g_real_del_dtor1 = (vzp_dtor_fn)(vu5_base + VU5_DELTHIS_DTOR1_REAL);
    g_real_del_dtor2 = (vzp_dtor_fn)(vu5_base + VU5_DELTHIS_DTOR2_REAL);
    g_real_del_init  = (vzp_init_fn)(vu5_base + VU5_DELTHIS_INIT_REAL);
    g_real_del_exit  = (vzp_exit_fn)(vu5_base + VU5_DELTHIS_EXIT_REAL);
    g_real_del_ev    = (vzp_ev_fn)(vu5_base + VU5_DELTHIS_EV_REAL);

    a7r3_dsb();
    *dtor1_slot = (unsigned long)(uintptr_t)&del_dtor1_hook;
    *dtor2_slot = (unsigned long)(uintptr_t)&del_dtor2_hook;
    *init_slot  = (unsigned long)(uintptr_t)&del_init_hook;
    *exit_slot  = (unsigned long)(uintptr_t)&del_exit_hook;
    *ev_slot    = (unsigned long)(uintptr_t)&del_ev_hook;
    a7r3_dsb();

    g_del_dtor1_slot = dtor1_slot;
    g_del_dtor2_slot = dtor2_slot;
    g_del_init_slot  = init_slot;
    g_del_exit_slot  = exit_slot;
    g_del_ev_slot    = ev_slot;
    g_del_hooked = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_PBDEL_VU5_HOOK=", 1UL);
}

static void idx_refresh_cursor_ui(void *self)
{
    /* Disabled: calling vu3 PLT stubs from ViewIndexPb UI hooks hung/crashed the UI thread.
     * Keep ViewIndexPb hook strictly state-tracking (same safe pattern as ViewDeleteThis4Single). */
    (void)self;
}

__attribute__((noinline))
static int idx_init_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_idx_init(self, a1, a2, a3);
    g_idx_this = self;
    g_idx_open = 1;
    g_idx_area = -1;
    a7r3_dsb();
    return rc;
}

__attribute__((noinline))
static int idx_exit_hook(void *self)
{
    if (g_idx_this == self) {
        g_idx_open = 0;
        g_idx_this = NULL;
        g_idx_req_act = 0u;
        a7r3_dsb();
    }
    return g_real_idx_exit(self);
}

__attribute__((noinline))
static int idx_ev_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc;
    g_idx_this = self;
    g_idx_open = 1;
    a7r3_dsb();
    rc = g_real_idx_ev(self, a1, a2, a3);
    if (g_idx_req_act && a1 && a7r3_pm_writable((const void *)(uintptr_t)a1, 4u)) {
        unsigned act = g_idx_req_act;
        g_idx_req_act = 0u;
        *(volatile unsigned *)(uintptr_t)a1 = act;
        if (act == 32u || act == 18u || act == 22u) {
            g_idx_area = -1;
            g_idx_open = 0;
            g_idx_this = NULL;
        }
        a7r3_dsb();
        a7r3_log_hex("SDK_IDX_ACT_OV=", (unsigned long)act);
        return rc;
    }
    if (g_idx_open && g_idx_this == self)
        idx_refresh_cursor_ui(self);
    return rc;
}

__attribute__((noinline))
static int idx_act_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc;
    g_idx_this = self;
    g_idx_open = 1;
    a7r3_dsb();
    rc = g_real_idx_act(self, a1, a2, a3);
    if (g_idx_open && g_idx_this == self)
        idx_refresh_cursor_ui(self);
    return rc;
}

__attribute__((noinline))
static void *idx_dtor1_hook(void *self)
{
    if (g_idx_this == self) {
        g_idx_open = 0;
        g_idx_this = NULL;
        g_idx_req_act = 0u;
        a7r3_dsb();
    }
    return g_real_idx_dtor1(self);
}

__attribute__((noinline))
static void *idx_dtor2_hook(void *self)
{
    if (g_idx_this == self) {
        g_idx_open = 0;
        g_idx_this = NULL;
        g_idx_req_act = 0u;
        a7r3_dsb();
    }
    return g_real_idx_dtor2(self);
}

static void pbz_try_hook_vu3_idx(unsigned long vu3_base)
{
    volatile unsigned long *d1, *d2, *ini, *ex, *ev, *ac;
    if (g_idx_hooked || !vu3_base)
        return;

    d1  = (volatile unsigned long *)(vu3_base + VU3_IDX_SLOT_DTOR1);
    d2  = (volatile unsigned long *)(vu3_base + VU3_IDX_SLOT_DTOR2);
    ini = (volatile unsigned long *)(vu3_base + VU3_IDX_SLOT_INIT);
    ex  = (volatile unsigned long *)(vu3_base + VU3_IDX_SLOT_EXIT);
    ev  = (volatile unsigned long *)(vu3_base + VU3_IDX_SLOT_EV);
    ac  = (volatile unsigned long *)(vu3_base + VU3_IDX_SLOT_ACT);

    if (!a7r3_pm_writable((const void *)d1, 4u)  ||
        !a7r3_pm_writable((const void *)d2, 4u)  ||
        !a7r3_pm_writable((const void *)ini, 4u) ||
        !a7r3_pm_writable((const void *)ex, 4u)  ||
        !a7r3_pm_writable((const void *)ev, 4u)  ||
        !a7r3_pm_writable((const void *)ac, 4u))
        return;

    if (*d1  != (vu3_base + VU3_IDX_DTOR1_REAL) ||
        *d2  != (vu3_base + VU3_IDX_DTOR2_REAL) ||
        *ini != (vu3_base + VU3_IDX_INIT_REAL)  ||
        *ex  != (vu3_base + VU3_IDX_EXIT_REAL)  ||
        *ev  != (vu3_base + VU3_IDX_EV_REAL)    ||
        *ac  != (vu3_base + VU3_IDX_ACT_REAL)) {
        a7r3_log_hex("SDK_PBIDX_MISMATCH=", *ini);
        return;
    }

    g_orig_idx_dtor1 = *d1;
    g_orig_idx_dtor2 = *d2;
    g_orig_idx_init  = *ini;
    g_orig_idx_exit  = *ex;
    g_orig_idx_ev    = *ev;
    g_orig_idx_act   = *ac;
    g_real_idx_dtor1 = (vzp_dtor_fn)(vu3_base + VU3_IDX_DTOR1_REAL);
    g_real_idx_dtor2 = (vzp_dtor_fn)(vu3_base + VU3_IDX_DTOR2_REAL);
    g_real_idx_init  = (vzp_init_fn)(vu3_base + VU3_IDX_INIT_REAL);
    g_real_idx_exit  = (vzp_exit_fn)(vu3_base + VU3_IDX_EXIT_REAL);
    g_real_idx_ev    = (vzp_ev_fn)(vu3_base + VU3_IDX_EV_REAL);
    g_real_idx_act   = (vzp_act_fn)(vu3_base + VU3_IDX_ACT_REAL);

    a7r3_dsb();
    *d1  = (unsigned long)(uintptr_t)&idx_dtor1_hook;
    *d2  = (unsigned long)(uintptr_t)&idx_dtor2_hook;
    *ini = (unsigned long)(uintptr_t)&idx_init_hook;
    *ex  = (unsigned long)(uintptr_t)&idx_exit_hook;
    *ev  = (unsigned long)(uintptr_t)&idx_ev_hook;
    *ac  = (unsigned long)(uintptr_t)&idx_act_hook;
    a7r3_dsb();

    g_idx_dtor1_slot = d1;
    g_idx_dtor2_slot = d2;
    g_idx_init_slot  = ini;
    g_idx_exit_slot  = ex;
    g_idx_ev_slot    = ev;
    g_idx_act_slot   = ac;
    g_idx_hooked = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_PBIDX_VU3_HOOK=", 1UL);
}

static void pbz_try_hook_vu3(void)
{
    unsigned long vu3_base;
    volatile unsigned long *dtor1_slot, *dtor2_slot, *open_slot, *init_slot, *exit_slot, *ev_slot, *act_slot;

    if (g_vzp_hooked)
        return;
    vu3_base = a7r3_mod_base("/viewUnified3.so");
    if (!vu3_base)
        return;

    dtor1_slot = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_DTOR1);
    dtor2_slot = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_DTOR2);
    open_slot  = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_OPEN);
    init_slot  = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_INIT);
    exit_slot  = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_EXIT);
    ev_slot    = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_EV);
    act_slot   = (volatile unsigned long *)(vu3_base + VU3_VZP_SLOT_ACT);

    if (!a7r3_pm_writable((const void *)dtor1_slot, 4u) ||
        !a7r3_pm_writable((const void *)dtor2_slot, 4u) ||
        !a7r3_pm_writable((const void *)open_slot, 4u)  ||
        !a7r3_pm_writable((const void *)init_slot, 4u)  ||
        !a7r3_pm_writable((const void *)exit_slot, 4u)  ||
        !a7r3_pm_writable((const void *)ev_slot, 4u)    ||
        !a7r3_pm_writable((const void *)act_slot, 4u)) {
        return;
    }

    if (*dtor1_slot != (vu3_base + VU3_VZP_DTOR1_REAL) ||
        *dtor2_slot != (vu3_base + VU3_VZP_DTOR2_REAL) ||
        *open_slot  != (vu3_base + VU3_VZP_OPEN_REAL)  ||
        *init_slot  != (vu3_base + VU3_VZP_INIT_REAL)  ||
        *exit_slot  != (vu3_base + VU3_VZP_EXIT_REAL)  ||
        *ev_slot    != (vu3_base + VU3_VZP_EV_REAL)    ||
        *act_slot   != (vu3_base + VU3_VZP_ACT_REAL)) {
        a7r3_log_hex("SDK_PBZ_VZP_MISMATCH=", *init_slot);
        return;
    }

    g_vu3_base = vu3_base;
    g_orig_vzp_dtor1 = *dtor1_slot;
    g_orig_vzp_dtor2 = *dtor2_slot;
    g_orig_vzp_open  = *open_slot;
    g_orig_vzp_init  = *init_slot;
    g_orig_vzp_exit  = *exit_slot;
    g_orig_vzp_ev    = *ev_slot;
    g_orig_vzp_act   = *act_slot;
    g_real_vzp_dtor1 = (vzp_dtor_fn)(vu3_base + VU3_VZP_DTOR1_REAL);
    g_real_vzp_dtor2 = (vzp_dtor_fn)(vu3_base + VU3_VZP_DTOR2_REAL);
    g_real_vzp_open  = (vzp_open_fn)(vu3_base + VU3_VZP_OPEN_REAL);
    g_real_vzp_init  = (vzp_init_fn)(vu3_base + VU3_VZP_INIT_REAL);
    g_real_vzp_exit  = (vzp_exit_fn)(vu3_base + VU3_VZP_EXIT_REAL);
    g_real_vzp_ev    = (vzp_ev_fn)(vu3_base + VU3_VZP_EV_REAL);
    g_real_vzp_act   = (vzp_act_fn)(vu3_base + VU3_VZP_ACT_REAL);

    a7r3_dsb();
    *dtor1_slot = (unsigned long)(uintptr_t)&vzp_dtor1_hook;
    *dtor2_slot = (unsigned long)(uintptr_t)&vzp_dtor2_hook;
    *open_slot  = (unsigned long)(uintptr_t)&vzp_open_hook;
    *init_slot  = (unsigned long)(uintptr_t)&vzp_init_hook;
    *exit_slot  = (unsigned long)(uintptr_t)&vzp_exit_hook;
    *ev_slot    = (unsigned long)(uintptr_t)&vzp_ev_hook;
    *act_slot   = (unsigned long)(uintptr_t)&vzp_act_hook;
    a7r3_dsb();

    g_vzp_dtor1_slot = dtor1_slot;
    g_vzp_dtor2_slot = dtor2_slot;
    g_vzp_open_slot  = open_slot;
    g_vzp_init_slot  = init_slot;
    g_vzp_exit_slot  = exit_slot;
    g_vzp_ev_slot    = ev_slot;
    g_vzp_act_slot   = act_slot;
    /* Do NOT hook VU3_REQ_EXEC_GOT (0x000af160): on cold boot before the first
     * ViewZoomPb action runs, that R_ARM_JUMP_SLOT still holds the lazy PLT0
     * resolver stub; calling it through a C hook corrupts _dl_runtime_resolve
     * and freezes the UI. Initial zoom ratio is handled solely by zoom_scale. */
    g_vzp_hooked = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_PBZ_VU3_HOOK=", 1UL);
    pbz_try_hook_vu3_idx(vu3_base);
}

__attribute__((noinline))
static int vspb_open_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vspb_open(self, a1, a2, a3);
    g_cur_vspb = self;
    g_in_still_pb = 1;
    refresh_pb_group_type_ui(self);
    g_vspb_evt = 1u;
    a7r3_dsb();
    g_vspb_seq++;
    return rc;
}

__attribute__((noinline))
static int vspb_ev_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vspb_ev(self, a1, a2, a3);
    g_cur_vspb = self;
    refresh_pb_group_type_ui(self);
    return rc;
}

__attribute__((noinline))
static int vspb_act_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    int rc = g_real_vspb_act(self, a1, a2, a3);
    g_cur_vspb = self;
    refresh_pb_group_type_ui(self);
    return rc;
}

__attribute__((noinline))
static int vspb_close_hook(void *self, unsigned a1, unsigned a2, unsigned a3)
{
    if (g_cur_vspb == self)
        g_cur_vspb = NULL;
    g_pbz_req_open = 0;
    g_in_still_pb = 0;
    g_pb_is_movie = 0;
    g_focus_valid = 0;
    g_pb_group_type = 0;
    g_vspb_evt = 2u;
    a7r3_dsb();
    g_vspb_seq++;
    return g_real_vspb_close(self, a1, a2, a3);
}

__attribute__((noinline))
static int vspb_exit_hook(void *self)
{
    if (g_cur_vspb == self)
        g_cur_vspb = NULL;
    g_pbz_req_open = 0;
    g_in_still_pb = 0;
    g_pb_is_movie = 0;
    g_focus_valid = 0;
    g_pb_group_type = 0;
    g_vspb_evt = 5u;
    a7r3_dsb();
    g_vspb_seq++;
    return g_real_vspb_exit(self);
}

__attribute__((noinline))
static void *vspb_dtor1_hook(void *self)
{
    if (g_cur_vspb == self)
        g_cur_vspb = NULL;
    g_pbz_req_open = 0;
    g_in_still_pb = 0;
    g_pb_is_movie = 0;
    g_focus_valid = 0;
    g_pb_group_type = 0;
    g_vspb_evt = 3u;
    a7r3_dsb();
    g_vspb_seq++;
    return g_real_vspb_dtor1(self);
}

__attribute__((noinline))
static void *vspb_dtor2_hook(void *self)
{
    if (g_cur_vspb == self)
        g_cur_vspb = NULL;
    g_pbz_req_open = 0;
    g_in_still_pb = 0;
    g_pb_is_movie = 0;
    g_focus_valid = 0;
    g_pb_group_type = 0;
    g_vspb_evt = 4u;
    a7r3_dsb();
    g_vspb_seq++;
    return g_real_vspb_dtor2(self);
}

int a7r3_pb_focus_install(void)
{
    unsigned long mpr_base, obj_base, vu2_base;
    const unsigned long *s_core_slot;
    void *core_inst;
    volatile unsigned long *core_vptr_slot;
    const unsigned long *orig_vt;
    volatile unsigned long *play_slot;
    volatile unsigned long *open_slot, *close_slot, *exit_slot, *dtor1_slot, *dtor2_slot;
    volatile unsigned long *ev_slot, *act_slot;
    unsigned i;

    if (g_pb_installed)
        return 0;

    mpr_base = a7r3_mod_base("/libmpr.so");
    obj_base = a7r3_mod_base("/libObj.so");
    vu2_base = a7r3_mod_base("/viewUnified2.so");
    if (!mpr_base || !obj_base || !vu2_base) {
        a7r3_log_str("SDK_PB_NO_MOD\n");
        return -1;
    }

    s_core_slot = (const unsigned long *)(mpr_base + MPR_FEACORE_PTR_OFF);
    if (!a7r3_pm_readable(s_core_slot, 4u)) {
        a7r3_log_str("SDK_PB_BAD_CORE_LIT\n");
        return -2;
    }
    {
        const unsigned long *pp = (const unsigned long *)(uintptr_t)(*s_core_slot);
        if (!a7r3_pm_readable(pp, 4u)) {
            a7r3_log_str("SDK_PB_BAD_CORE_PTR\n");
            return -2;
        }
        core_inst = (void *)(uintptr_t)(*pp);
    }
    if (!core_inst) {
        a7r3_log_str("SDK_PB_NULL_CORE\n");
        return -2;
    }
    core_vptr_slot = (volatile unsigned long *)core_inst;
    if (*core_vptr_slot != (mpr_base + MPR_FEACORE_VPTR_OFF)) {
        a7r3_log_hex("SDK_PB_VPTR_MISMATCH=", *core_vptr_slot);
        return -3;
    }

    orig_vt = (const unsigned long *)(mpr_base + MPR_FEACORE_VPTR_OFF - 8UL);
    if (!a7r3_pm_readable(orig_vt, FEACORE_VT_COPY_WORDS * 4u)) {
        a7r3_log_str("SDK_PB_VT_UNREADABLE\n");
        return -3;
    }

    play_slot  = (volatile unsigned long *)(obj_base + LIBOBJ_PLAY_SINGLE_GOT);
    open_slot  = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_OPEN);
    close_slot = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_CLOSE);
    exit_slot  = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_EXIT);
    dtor1_slot = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_DTOR1);
    dtor2_slot = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_DTOR2);
    ev_slot    = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_EV);
    act_slot   = (volatile unsigned long *)(vu2_base + VU2_VSPB_SLOT_ACT);
    volatile unsigned long *disp_type_slot = (volatile unsigned long *)(vu2_base + VU2_GET_DISP_TYPE_GOT);
    if (!a7r3_pm_writable((const void *)play_slot, 4u)  ||
        !a7r3_pm_writable((const void *)open_slot, 4u)  ||
        !a7r3_pm_writable((const void *)close_slot, 4u) ||
        !a7r3_pm_writable((const void *)exit_slot, 4u)  ||
        !a7r3_pm_writable((const void *)dtor1_slot, 4u) ||
        !a7r3_pm_writable((const void *)dtor2_slot, 4u) ||
        !a7r3_pm_writable((const void *)ev_slot, 4u)    ||
        !a7r3_pm_writable((const void *)act_slot, 4u)   ||
        !a7r3_pm_writable((const void *)disp_type_slot, 4u)) {
        a7r3_log_str("SDK_PB_BAD_GOT\n");
        return -4;
    }

    if (*open_slot  != (vu2_base + VU2_VSPB_OPEN_REAL)  ||
        *close_slot != (vu2_base + VU2_VSPB_CLOSE_REAL) ||
        *exit_slot  != (vu2_base + VU2_VSPB_EXIT_REAL)  ||
        *dtor1_slot != (vu2_base + VU2_VSPB_DTOR1_REAL) ||
        *dtor2_slot != (vu2_base + VU2_VSPB_DTOR2_REAL) ||
        *ev_slot    != (vu2_base + VU2_VSPB_EV_REAL)    ||
        *act_slot   != (vu2_base + VU2_VSPB_ACT_REAL)) {
        a7r3_log_hex("SDK_PB_VSPB_MISMATCH=", *open_slot);
        return -5;
    }

    if (!a7r3_pm_readable((const void *)(vu2_base + VU2_CUR_PB_BASE_OFF), 0x30u) ||
        !a7r3_pm_readable((const void *)(vu2_base + VU2_GROUP_PB_STAT_OFF), 4u)) {
        a7r3_log_str("SDK_PB_BAD_VU2_OFF\n");
        return -4;
    }

    for (i = 0u; i < EXIF_RING_SLOTS; i++) {
        g_exif_areas[i].virt_addr = (unsigned long)(uintptr_t)g_exif_ring[i];
        g_exif_areas[i].size = EXIF_BUF_SIZE;
        g_exif_areas[i].rsv0 = 0u;
        g_exif_areas[i].rsv1 = 0u;
    }

    g_mpr_base = mpr_base;
    g_obj_base = obj_base;
    g_vu2_base = vu2_base;

    for (i = 0u; i < FEACORE_VT_COPY_WORDS; i++)
        g_feacore_vt_raw[i] = orig_vt[i];
    g_real_send_cb = (feacore_send_cb_fn)(mpr_base + MPR_FEACORE_SENDCB_REAL);
    g_feacore_vt_raw[2u + FEACORE_VT_SLOT_SENDCB] = (unsigned long)(uintptr_t)&feacore_send_cb_hook;

    g_orig_feacore_vptr = *core_vptr_slot;
    g_feacore_vptr_slot = core_vptr_slot;

    g_orig_play_single_got = *play_slot;
    g_real_play_single = (play_still_single_fn)(mpr_base + MPR_PLAY_SINGLE_REAL);

    g_orig_vspb_open  = *open_slot;
    g_orig_vspb_close = *close_slot;
    g_orig_vspb_exit  = *exit_slot;
    g_orig_vspb_dtor1 = *dtor1_slot;
    g_orig_vspb_dtor2 = *dtor2_slot;
    g_orig_vspb_ev    = *ev_slot;
    g_orig_vspb_act   = *act_slot;
    g_orig_get_disp_type_got = *disp_type_slot;
    g_real_vspb_open  = (vspb_open_close_fn)(vu2_base + VU2_VSPB_OPEN_REAL);
    g_real_vspb_close = (vspb_open_close_fn)(vu2_base + VU2_VSPB_CLOSE_REAL);
    g_real_vspb_exit  = (vspb_exit_fn)(vu2_base + VU2_VSPB_EXIT_REAL);
    g_real_vspb_dtor1 = (vspb_dtor_fn)(vu2_base + VU2_VSPB_DTOR1_REAL);
    g_real_vspb_dtor2 = (vspb_dtor_fn)(vu2_base + VU2_VSPB_DTOR2_REAL);
    g_real_vspb_ev    = (vspb_ev_fn)(vu2_base + VU2_VSPB_EV_REAL);
    g_real_vspb_act   = (vspb_act_fn)(vu2_base + VU2_VSPB_ACT_REAL);
    g_real_get_disp_type = (get_disp_type_fn)(vu2_base + VU2_GET_DISP_TYPE_REAL);

    a7r3_dsb();
    *core_vptr_slot = (unsigned long)(uintptr_t)&g_feacore_vt_raw[2];
    *play_slot      = (unsigned long)(uintptr_t)&play_still_single_hook;
    *open_slot      = (unsigned long)(uintptr_t)&vspb_open_hook;
    *close_slot     = (unsigned long)(uintptr_t)&vspb_close_hook;
    *exit_slot      = (unsigned long)(uintptr_t)&vspb_exit_hook;
    *dtor1_slot     = (unsigned long)(uintptr_t)&vspb_dtor1_hook;
    *dtor2_slot     = (unsigned long)(uintptr_t)&vspb_dtor2_hook;
    *ev_slot        = (unsigned long)(uintptr_t)&vspb_ev_hook;
    *act_slot       = (unsigned long)(uintptr_t)&vspb_act_hook;
    *disp_type_slot = (unsigned long)(uintptr_t)&pb_get_disp_type_hook;
    a7r3_dsb();

    g_play_single_got   = play_slot;
    g_vspb_open_slot    = open_slot;
    g_vspb_close_slot   = close_slot;
    g_vspb_exit_slot    = exit_slot;
    g_vspb_dtor1_slot   = dtor1_slot;
    g_vspb_dtor2_slot   = dtor2_slot;
    g_vspb_ev_slot      = ev_slot;
    g_vspb_act_slot     = act_slot;
    g_get_disp_type_got = disp_type_slot;
    g_pb_installed = 1;
    a7r3_dsb();

    /* Initialize direct playback zoom API (vu2 PLTs + optional vu3 ViewZoomPb hooks) */
    g_pbz_open_view    = (pbz_open_view_fn)(uintptr_t)(vu2_base + VU2_ZOOM_OPEN_VIEW_PLT);
    g_pbz_close_view   = (pbz_close_view_fn)(uintptr_t)(vu2_base + VU2_ZOOM_CLOSE_VIEW_PLT);
    g_pbz_req_exec     = (pbz_req_exec_fn)(uintptr_t)(vu2_base + VU2_ZOOM_REQ_EXEC_PLT);
    g_pbz_get_info     = (pbz_get_info_fn)(uintptr_t)(vu2_base + VU2_ZOOM_GET_INFO_PLT);
    g_pbz_ps_ctor      = (pbz_ps_ctor_fn)(uintptr_t)(vu2_base + VU2_ZOOM_PS_CTOR_PLT);
    g_pbz_ps_dtor      = (pbz_ps_dtor_fn)(uintptr_t)(vu2_base + VU2_ZOOM_PS_DTOR_PLT);
    g_pbz_ps_add       = (pbz_ps_add_fn)(uintptr_t)(vu2_base + VU2_ZOOM_PS_ADD_PLT);
    g_pbz_new          = (pbz_new_fn)(uintptr_t)(vu2_base + VU2_ZOOM_NEW_PLT);
    g_pbz_prmlong_ctor = (pbz_prmlong_ctor_fn)(uintptr_t)(vu2_base + VU2_ZOOM_PRMLONG_REAL);
    g_pbz_ps_find      = (pbz_ps_find_fn)(uintptr_t)(vu2_base + VU2_ZOOM_PS_FIND_REAL);
    g_pbz_getint       = (pbz_getint_fn)(uintptr_t)(vu2_base + VU2_ZOOM_GETINT_REAL);
    g_pbz_api_ready = 1;
    a7r3_dsb();
    pbz_try_hook_vu3();
    pbz_try_hook_zoom_scale(obj_base);

    a7r3_input_set_nonnative_cb(pb_nonnative_key_cb);
    a7r3_log_hex("SDK_PB_HOOKS=", 1UL);
    return 0;
}

void a7r3_pb_focus_remove(void)
{
    if (!g_pb_installed)
        return;

    a7r3_input_set_nonnative_cb(NULL);
    g_pb_enabled = 0;
    g_pb_mode = 0;
    g_in_still_pb = 0;
    g_pb_is_movie = 0;
    g_focus_valid = 0;
    g_still_cap_ms = 0u;
    a7r3_dsb();
    a7r3_fb_pb_box_hide();

    /* Stop injecting g_exif_buf first and drain before unhooking FeaCore vptr. */
    if (g_play_single_got) {
        *g_play_single_got = g_orig_play_single_got;
        g_play_single_got = NULL;
    }
    a7r3_dsb();
    a7r3_nanosleep_ms(30u);

    if (g_feacore_vptr_slot) {
        *g_feacore_vptr_slot = g_orig_feacore_vptr;
        g_feacore_vptr_slot = NULL;
    }
    if (g_vspb_open_slot) {
        *g_vspb_open_slot = g_orig_vspb_open;
        g_vspb_open_slot = NULL;
    }
    if (g_vspb_close_slot) {
        *g_vspb_close_slot = g_orig_vspb_close;
        g_vspb_close_slot = NULL;
    }
    if (g_vspb_exit_slot) {
        *g_vspb_exit_slot = g_orig_vspb_exit;
        g_vspb_exit_slot = NULL;
    }
    if (g_vspb_dtor1_slot) {
        *g_vspb_dtor1_slot = g_orig_vspb_dtor1;
        g_vspb_dtor1_slot = NULL;
    }
    if (g_vspb_dtor2_slot) {
        *g_vspb_dtor2_slot = g_orig_vspb_dtor2;
        g_vspb_dtor2_slot = NULL;
    }
    if (g_vspb_ev_slot) {
        *g_vspb_ev_slot = g_orig_vspb_ev;
        g_vspb_ev_slot = NULL;
    }
    if (g_vspb_act_slot) {
        *g_vspb_act_slot = g_orig_vspb_act;
        g_vspb_act_slot = NULL;
    }
    if (g_get_disp_type_got) {
        *g_get_disp_type_got = g_orig_get_disp_type_got;
        g_get_disp_type_got = NULL;
    }
    if (g_vzp_hooked) {
        if (g_vzp_dtor1_slot) { *g_vzp_dtor1_slot = g_orig_vzp_dtor1; g_vzp_dtor1_slot = NULL; }
        if (g_vzp_dtor2_slot) { *g_vzp_dtor2_slot = g_orig_vzp_dtor2; g_vzp_dtor2_slot = NULL; }
        if (g_vzp_open_slot)  { *g_vzp_open_slot  = g_orig_vzp_open;  g_vzp_open_slot  = NULL; }
        if (g_vzp_init_slot)  { *g_vzp_init_slot  = g_orig_vzp_init;  g_vzp_init_slot  = NULL; }
        if (g_vzp_exit_slot)  { *g_vzp_exit_slot  = g_orig_vzp_exit;  g_vzp_exit_slot  = NULL; }
        if (g_vzp_ev_slot)    { *g_vzp_ev_slot    = g_orig_vzp_ev;    g_vzp_ev_slot    = NULL; }
        if (g_vzp_act_slot)   { *g_vzp_act_slot   = g_orig_vzp_act;   g_vzp_act_slot   = NULL; }
        g_vzp_hooked = 0;
    }
    if (g_idx_hooked) {
        if (g_idx_dtor1_slot) { *g_idx_dtor1_slot = g_orig_idx_dtor1; g_idx_dtor1_slot = NULL; }
        if (g_idx_dtor2_slot) { *g_idx_dtor2_slot = g_orig_idx_dtor2; g_idx_dtor2_slot = NULL; }
        if (g_idx_init_slot)  { *g_idx_init_slot  = g_orig_idx_init;  g_idx_init_slot  = NULL; }
        if (g_idx_exit_slot)  { *g_idx_exit_slot  = g_orig_idx_exit;  g_idx_exit_slot  = NULL; }
        if (g_idx_ev_slot)    { *g_idx_ev_slot    = g_orig_idx_ev;    g_idx_ev_slot    = NULL; }
        if (g_idx_act_slot)   { *g_idx_act_slot   = g_orig_idx_act;   g_idx_act_slot   = NULL; }
        g_idx_open = 0;
        g_idx_this = NULL;
        g_idx_req_act = 0u;
        g_idx_hooked = 0;
    }
    pbz_remove_zoom_scale();
    if (g_del_hooked) {
        if (g_del_dtor1_slot) { *g_del_dtor1_slot = g_orig_del_dtor1; g_del_dtor1_slot = NULL; }
        if (g_del_dtor2_slot) { *g_del_dtor2_slot = g_orig_del_dtor2; g_del_dtor2_slot = NULL; }
        if (g_del_init_slot)  { *g_del_init_slot  = g_orig_del_init;  g_del_init_slot  = NULL; }
        if (g_del_exit_slot)  { *g_del_exit_slot  = g_orig_del_exit;  g_del_exit_slot  = NULL; }
        if (g_del_ev_slot)    { *g_del_ev_slot    = g_orig_del_ev;    g_del_ev_slot    = NULL; }
        g_del_hooked = 0;
    }
    g_del_open = 0;
    g_del_this = NULL;
    g_pbz_api_ready = 0;
    g_pbz_force_min_once = 0;
    g_cur_vspb = NULL;
    g_cur_vzp = NULL;
    g_pbz_req_open = 0;
    g_pbz_req_exit = 0;
    a7r3_dsb();
    a7r3_nanosleep_ms(50u);
    g_pb_installed = 0;
    a7r3_log_hex("SDK_PB_RESTORED=", 1UL);
}

void a7r3_pb_focus_set_mode(int mode)
{
    if (mode < 0)
        mode = 0;
    if (mode > 2)
        mode = 2;
    if (mode == g_pb_mode)
        return;
    g_pb_mode = mode;
    g_pb_enabled = (mode != 0);
    a7r3_dsb();
    if (mode == 0)
        a7r3_fb_pb_box_hide();
    a7r3_log_hex("SDK_PB_FOCUS=", (unsigned long)mode);
}

int a7r3_pb_focus_get_mode(void)
{
    return g_pb_mode;
}

void a7r3_pb_focus_set_enabled(int enable)
{
    a7r3_pb_focus_set_mode(enable ? 2 : 0);
}

int a7r3_pb_focus_get_enabled(void)
{
    return g_pb_enabled;
}

int a7r3_pb_focus_get_point(int *cx, int *cy)
{
    if (!g_pb_installed || !g_in_still_pb || !g_focus_valid)
        return 0;
    if (cx) *cx = g_osd_cx;
    if (cy) *cy = g_osd_cy;
    return 1;
}

int a7r3_pb_focus_allow_stamp(void)
{
    unsigned st;
    uint8_t enl, mov;
    if (!g_pb_installed || !g_pb_enabled || !g_in_still_pb || !g_focus_valid ||
        g_pb_is_movie || !g_vu2_base)
        return 0;
    st  = *(const volatile unsigned *)(g_vu2_base + VU2_CUR_PB_BASE_OFF);
    enl = *(const volatile uint8_t *)(g_vu2_base + VU2_ENLARGE_OPEN_OFF);
    mov = *(const volatile uint8_t *)(g_vu2_base + VU2_MOVIE_PB_OFF);
    if ((st & VU2_PB_BASE_MASK) != VU2_PB_BASE_SINGLE)
        return 0;
    if ((st & VU2_OVERLAY_HIDE_MASK) != 0u)
        return 0;
    if (enl != 0u || mov != 0u)
        return 0;
    if (g_pb_disp_mode == 2 || g_pb_group_type == 2 || g_idx_open || g_del_open)
        return 0;
    if (a7r3_pb_wave_is_enlarged())
        return 0;
    return 1;
}

static int read_pb_flags(unsigned *out_st, uint8_t *out_enl, uint8_t *out_mov)
{
    if (!g_pb_installed || !g_vu2_base)
        return 0;
    if (!a7r3_pm_readable((const void *)(g_vu2_base + VU2_CUR_PB_BASE_OFF), 0x30u))
        return 0;
    *out_st  = *(const volatile unsigned *)(g_vu2_base + VU2_CUR_PB_BASE_OFF);
    *out_enl = *(const volatile uint8_t *)(g_vu2_base + VU2_ENLARGE_OPEN_OFF);
    *out_mov = *(const volatile uint8_t *)(g_vu2_base + VU2_MOVIE_PB_OFF);
    return 1;
}

int a7r3_pb_focus_in_playback(void)
{
    unsigned st;
    uint8_t enl, mov;
    if (!read_pb_flags(&st, &enl, &mov))
        return 0;
    if ((st & VU2_PB_BASE_MASK) != VU2_PB_BASE_SINGLE)
        return 0;
    if ((st & VU2_OVERLAY_HIDE_MASK) != 0u)
        return 0;
    if (enl != 0u || mov != 0u)
        return 0;
    return 1;
}

int a7r3_pb_focus_in_enlarge(void)
{
    unsigned st;
    uint8_t enl, mov;
    if (!read_pb_flags(&st, &enl, &mov))
        return 0;
    if (enl == 0u || mov != 0u)
        return 0;
    if ((st & VU2_OVERLAY_HIDE_MASK) != 0u)
        return 0;
    return 1;
}

int a7r3_pb_focus_in_group_cover(void)
{
    if (!a7r3_pb_focus_in_playback())
        return 0;
    return (g_pb_group_type == 2) ? 1 : 0;
}

int a7r3_pb_focus_in_group_inside(void)
{
    if (!a7r3_pb_focus_in_playback())
        return 0;
    return (g_pb_group_type == 3) ? 1 : 0;
}

int a7r3_pb_focus_is_movie(void)
{
    return g_pb_is_movie ? 1 : 0;
}

unsigned a7r3_pb_focus_ui_state(void)
{
    unsigned st = 0u;
    uint8_t enl = 0u, mov = 0u;
    if (!read_pb_flags(&st, &enl, &mov))
        return 0u;
    return st;
}

int a7r3_pb_focus_is_liveview(void)
{
    unsigned st;
    uint8_t enl, mov;
    if (!read_pb_flags(&st, &enl, &mov))
        return 0;
    if ((st & VU2_PB_BASE_MASK) != 0u)
        return 0;
    if ((st & VU2_OVERLAY_HIDE_MASK) != 0u)
        return 0;
    if (enl != 0u || mov != 0u)
        return 0;
    return 1;
}

void a7r3_pb_focus_tick(int md3_open)
{
    unsigned cur_pb_base = 0u;
    unsigned enlarge_open = 0u;
    uint8_t grp_pb = 0u;
    uint8_t cont_grp = 0u;
    int disp_mode, grp_code;
    int single_pb_top, want;

    if (!g_pb_installed)
        return;

    if (!g_vzp_hooked) {
        static unsigned last_vu3_probe_ms;
        unsigned now_p = a7r3_now_ms();
        if ((unsigned)(now_p - last_vu3_probe_ms) >= 1000u) {
            last_vu3_probe_ms = now_p;
            pbz_try_hook_vu3();
            pbz_try_hook_zoom_scale(g_obj_base);
        }
    }
    if (!g_del_hooked) {
        static unsigned last_vu5_probe_ms;
        unsigned now_p = a7r3_now_ms();
        if ((unsigned)(now_p - last_vu5_probe_ms) >= 1000u) {
            last_vu5_probe_ms = now_p;
            pbz_try_hook_vu5();
        }
    }

    if (g_pbz_open_seq != g_last_pbz_open_seq) {
        g_last_pbz_open_seq = g_pbz_open_seq;
        a7r3_log_hex("SDK_PBZ_OPEN=", (unsigned long)g_last_pbz_open_seq);
    }
    if (g_pbz_exit_seq != g_last_pbz_exit_seq) {
        g_last_pbz_exit_seq = g_pbz_exit_seq;
        a7r3_log_hex("SDK_PBZ_EXIT=", (unsigned long)g_last_pbz_exit_seq);
    }
    if (g_pbz_force_min_once && (unsigned)(a7r3_now_ms() - g_pbz_force_min_ms) > 600u)
        g_pbz_force_min_once = 0;

    if (g_pbz_req_open && g_pbz_req_open_ms != 0u &&
        (unsigned)(a7r3_now_ms() - g_pbz_req_open_ms) > 150u) {
        g_pbz_req_open_ms = 0u;
        a7r3_log_hex("SDK_PBZ_OPEN_STUCK=", (unsigned long)(uintptr_t)g_cur_vspb);
    }

    if (g_vu2_base) {
        cur_pb_base = *(const volatile unsigned *)(g_vu2_base + VU2_CUR_PB_BASE_OFF);
        enlarge_open = *(const volatile uint8_t *)(g_vu2_base + VU2_ENLARGE_OPEN_OFF);
        grp_pb = *(const volatile uint8_t *)(g_vu2_base + VU2_GROUP_PB_STAT_OFF);
        cont_grp = *(const volatile uint8_t *)(g_vu2_base + VU2_CONT_PB_GRP_OFF);
    }

    if (g_cb_seq != g_last_cb_seq) {
        g_last_cb_seq = g_cb_seq;
        a7r3_log_hex("SDK_PB_CB=", ((unsigned long)g_last_err_cd << 16) | (g_last_err_exif & 0xffffu));
        a7r3_log_hex("SDK_PB_PARSE=",
                     (((unsigned long)g_parse_stage & 0xffu) << 24) |
                     (((unsigned long)g_exif_orient & 0xffu) << 16) |
                     ((unsigned long)(cur_pb_base ? 1u : 0u) << 8) |
                     ((unsigned long)(enlarge_open ? 1u : 0u)));
        a7r3_log_hex("SDK_PB_BOX_XY=",
                     (((unsigned long)(unsigned)g_osd_cx & 0xffffu) << 16) |
                     ((unsigned long)(unsigned)g_osd_cy & 0xffffu));
    }

    if (g_other_cb_seq != g_last_other_seq) {
        g_last_other_seq = g_other_cb_seq;
        if (g_pb_enabled)
            a7r3_log_hex("SDK_PB_OTHER_CB=", (unsigned long)g_other_cb_id);
    }

    if (g_vspb_seq != g_last_vspb_seq) {
        g_last_vspb_seq = g_vspb_seq;
        a7r3_log_hex("SDK_PB_VSPB=", (unsigned long)g_vspb_evt);
    }

    if (g_nonnative_seq != g_last_nonnative_seq) {
        g_last_nonnative_seq = g_nonnative_seq;
        a7r3_log_hex("SDK_PB_KEY=", (unsigned long)g_nonnative_code);
    }

    /* Diagnostic: 0x1 = a non-nav key armed reticle suppression,
     * 0x0 = reticle visible again. Useful to confirm popup suppression. */
    if (g_pb_enabled) {
        int sup = a7r3_fb_pb_box_is_suppressed() ? 1 : 0;
        if (sup != g_last_suppress) {
            g_last_suppress = sup;
            a7r3_log_hex("SDK_PB_SUPPRESS=", (unsigned long)sup);
        }
    }

    disp_mode = g_pb_disp_mode;
    grp_code = (int)((((unsigned)g_pb_group_type & 0xffffu) << 16) |
                     (((unsigned)grp_pb & 0xffu) << 8) |
                     ((unsigned)cont_grp & 0xffu));
    if (g_pb_enabled && cur_pb_base != g_last_logged_stat) {
        g_last_logged_stat = cur_pb_base;
        a7r3_log_hex("SDK_PB_STAT=", (unsigned long)cur_pb_base);
    }
    if (g_in_still_pb && g_pb_enabled) {
        if (disp_mode != g_last_logged_mode) {
            g_last_logged_mode = disp_mode;
            a7r3_log_hex("SDK_PB_DISP_MODE=", (unsigned long)(unsigned)disp_mode);
        }
        if (grp_code != g_last_logged_grp) {
            g_last_logged_grp = grp_code;
            a7r3_log_hex("SDK_PB_GRP=", (unsigned long)(unsigned)grp_code);
        }
    }

    single_pb_top = ((cur_pb_base & VU2_PB_BASE_MASK) == VU2_PB_BASE_SINGLE);
    if (!single_pb_top && g_focus_valid)
        g_focus_valid = 0;

    want = !md3_open && a7r3_pb_focus_allow_stamp();
    if (want) {
        if (g_pb_mode == 1)
            a7r3_fb_pb_box_show(g_osd_cx, g_osd_cy, 9, 9, 1);
        else
            a7r3_fb_pb_box_show(g_osd_cx, g_osd_cy, 18, 18, 0);
    } else {
        a7r3_fb_pb_box_hide();
    }
}

/* =========================================================================
 * Direct Playback Zoom API (no simulated KEY_TELE / KEY_WIDE clicks)
 * Model: ModelPbZoom ("@M059") in libObj.so
 * View : ViewZoomPb  ("view/ZOOM_PB") in viewUnified3.so
 * ========================================================================= */

int a7r3_pb_zoom_is_ready(void)
{
    return g_pbz_api_ready ? 1 : 0;
}

int a7r3_pb_zoom_get_ratio(void)
{
    unsigned ps[16];
    void *param;
    int ratio = -1;
    int i;

    if (!g_pbz_api_ready)
        return -1;
    for (i = 0; i < 16; i++)
        ps[i] = 0u;
    g_pbz_ps_ctor(ps, 0u);
    if (g_pbz_get_info(PBZ_MODEL_ID, 3, ps, NULL) != 0) {
        param = g_pbz_ps_find(ps, 0x103u);
        if (param)
            ratio = g_pbz_getint(param);
    }
    g_pbz_ps_dtor(ps);
    return ratio;
}

static int pbz_send_step_cmd(unsigned long mag_mode)
{
    void *ps, *p_mag, *p_shift, *p_nxt;

    if (!g_pbz_api_ready)
        return -1;
    ps = g_pbz_new(0x14u);
    if (!ps)
        return -2;
    g_pbz_ps_ctor(ps, 0u);
    p_mag   = g_pbz_new(0x14u);
    p_shift = g_pbz_new(0x14u);
    p_nxt   = g_pbz_new(0x14u);
    if (!p_mag || !p_shift || !p_nxt) {
        g_pbz_ps_dtor(ps);
        return -3;
    }
    g_pbz_prmlong_ctor(p_mag, mag_mode); /* 1 = zoom in, 2 = zoom out */
    g_pbz_prmlong_ctor(p_shift, 0UL);    /* ShiftMode 0 = none */
    g_pbz_prmlong_ctor(p_nxt, 0UL);      /* NxtImg 0 */
    g_pbz_ps_add(ps, 0x104UL, p_mag);
    g_pbz_ps_add(ps, 0x105UL, p_shift);
    g_pbz_ps_add(ps, 0x115UL, p_nxt);
    g_pbz_req_exec(PBZ_MODEL_ID, 5UL, ps);
    return 0;
}

int a7r3_pb_zoom_step(int dir, int steps)
{
    unsigned long mag_mode = (dir > 0) ? 1UL : 2UL;
    int i, sent = 0;

    if (!g_pbz_api_ready || dir == 0)
        return -1;
    if (steps < 1)
        steps = 1;
    if (steps > 8)
        steps = 8;

    for (i = 0; i < steps; i++) {
        if (pbz_send_step_cmd(mag_mode) != 0)
            break;
        sent++;
        if (i + 1 < steps)
            a7r3_nanosleep_ms(3u);
    }
    return sent;
}

int a7r3_pb_zoom_enter_min(void)
{
    if (!g_pbz_api_ready)
        return -1;
    if (!g_cur_vspb)
        return -2;
    (void)pbz_send_init_ratio_min();
    g_pbz_req_open = 1;
    g_pbz_req_open_ms = a7r3_now_ms();
    a7r3_dsb();
    return 0;
}

int a7r3_pb_zoom_exit(void)
{
    if (!g_pbz_api_ready)
        return -1;
    if (!g_cur_vzp)
        return -2;
    g_pbz_req_exit = 1;
    a7r3_dsb();
    /* Wake ViewZoomPb::onEvent (vzp_ev_hook) on the UI thread immediately via
     * a harmless zoom-out command at minimum ratio. */
    (void)pbz_send_step_cmd(2UL);
    return 0;
}

int a7r3_pb_zoom_pan(int dir)
{
    void *ps, *p_mag, *p_shift, *p_dir, *p_nxt;

    if (!g_pbz_api_ready || dir < 0 || dir > 7)
        return -1;
    ps = g_pbz_new(0x14u);
    if (!ps)
        return -2;
    g_pbz_ps_ctor(ps, 0u);
    p_mag   = g_pbz_new(0x14u);
    p_shift = g_pbz_new(0x14u);
    p_dir   = g_pbz_new(0x14u);
    p_nxt   = g_pbz_new(0x14u);
    if (!p_mag || !p_shift || !p_dir || !p_nxt) {
        g_pbz_ps_dtor(ps);
        return -3;
    }
    /* Verified PB-DEL-PAN-V310.md §2.1: 0=up, 1=down, 2=left, 3=right,
     * 4=upLeft, 5=upRight, 6=lowLeft, 7=lowRight. */
    g_pbz_prmlong_ctor(p_mag, 0UL);
    g_pbz_prmlong_ctor(p_shift, 1UL);
    g_pbz_prmlong_ctor(p_dir, (unsigned long)dir);
    g_pbz_prmlong_ctor(p_nxt, 0UL);
    g_pbz_ps_add(ps, 0x104UL, p_mag);
    g_pbz_ps_add(ps, 0x105UL, p_shift);
    g_pbz_ps_add(ps, 0x106UL, p_dir);
    g_pbz_ps_add(ps, 0x115UL, p_nxt);
    g_pbz_req_exec(PBZ_MODEL_ID, 5UL, ps);
    return 0;
}

int a7r3_pb_zoom_scale_hooked(void)
{
    return g_zs_hooked ? 1 : 0;
}

unsigned a7r3_pb_zoom_scale_reading(void)
{
    return (unsigned)g_zs_reading;
}

int a7r3_pb_zoom_set_ratio(unsigned percent, int dir)
{
    if (!g_pbz_api_ready || !g_zs_hooked || dir == 0)
        return -1;
    if (percent < 100u)
        percent = 100u;
    if (percent > 4095u)
        percent = 4095u;
    g_zs_req_target = percent;
    g_zs_req_ms = a7r3_now_ms();
    g_zs_req_active = 1;
    a7r3_dsb();
    return pbz_send_step_cmd((dir > 0) ? 1UL : 2UL);
}

int a7r3_pb_del_is_open(void)
{
    return g_del_open ? 1 : 0;
}

int a7r3_pb_idx_is_open(void)
{
    unsigned st;
    uint8_t enl, mov;
    if (g_idx_open)
        return 1;
    if (!read_pb_flags(&st, &enl, &mov))
        return 0;
    return ((st & VU2_PB_BASE_INDEX) != 0u && (st & VU2_OVERLAY_HIDE_MASK) == 0u) ? 1 : 0;
}

int a7r3_pb_idx_is_25up(void)
{
    /* Prefer live widget step count (5 = 25-up, 3 = 9-up). */
    int step = g_idx_step;
    if (step == 5)
        return 1;
    if (step == 3)
        return 0;
    /* Fallback: Backup 0x01070042 byte 1 = 25-up, byte 2 = 9-up. */
    typedef int (*bkp_read_fn)(unsigned id, void *buf, unsigned size);
    static bkp_read_fn s_bkp_read;
    static int s_resolved;
    unsigned char val = 2u;
    if (!s_resolved) {
        extern void *dlsym(void *handle, const char *symbol);
        s_bkp_read = (bkp_read_fn)(uintptr_t)dlsym((void *)0, "Backup_read");
        s_resolved = 1;
    }
    if (s_bkp_read && s_bkp_read(IDX_MODE_BACKUP_ID, &val, 1u) >= 0)
        return (val == 1u) ? 1 : 0;
    return 0;
}

int a7r3_pb_idx_get_cursor(int *out_step, int *out_line, int *out_area)
{
    int step = g_idx_step;
    int line = g_idx_line;
    int area = g_idx_area;
    if (step <= 0 || line <= 0 || area < 0 || area >= step * line)
        return 0;
    if (out_step) *out_step = step;
    if (out_line) *out_line = line;
    if (out_area) *out_area = area;
    return 1;
}

void a7r3_pb_idx_req_action(unsigned act)
{
    if (!g_idx_open)
        return;
    g_idx_req_act = act;
    a7r3_dsb();
}
