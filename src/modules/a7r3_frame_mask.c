#include "a7r3_frame_mask.h"
#include "a7r3_aspect43.h"
#include "a7r3_pb_focus.h"
#include "a7r3_menu_touch.h"
#include "a7r3_disp_state.h"
#include "a7r3_fb.h"
#include "a7r3_sys.h"

/* Verified A7R3 v3.10 viewUnified2.so vtable / function offsets (Thumb) */
#define VU2_GRID_VT_DTOR1      0x0089ba30UL
#define VU2_GRID_VT_DTOR0      0x0089ba34UL
#define VU2_GRID_VT_UPDATE     0x0089bb70UL
#define VU2_GRID_DTOR1_REAL    0x0048c3d1UL
#define VU2_GRID_DTOR0_REAL    0x0048c41dUL
#define VU2_GRID_UPDATE_REAL   0x0052db39UL
#define VU2_GRID_UPDATE_IMPL   0x0052d8c1UL
#define VU2_GRID_HAS_DIRTY     0x0052dae1UL
#define VU2_PAS_GRID_SET_SIZE  0x00544c85UL
#define VU2_IS_MOVIE_REC_REAL  0x002e09ffUL /* Thumb: WrapperSettingUtil::isMovieRecording(self, view) */
#define VU2_AUTO_REVIEW_OFF    0x00a6cd5fUL /* BSS byte: CmnForUseMultipleViewStatus::getAutoReviewStatus() */
#define VU2_PLT_PLIST_CTOR     0x001584e8UL /* ARM PLT: ParamList::ParamList(unsigned int) */
#define VU2_PLT_GET_MODEL_INFO 0x001592a8UL /* ARM PLT: CmnViewModelIfWrapper::getModelInfo */
#define VU2_PLT_PLIST_DTOR     0x00157df4UL /* ARM PLT: ParamList::~ParamList() */
#define VU2_PLIST_FIND         0x0015ca35UL /* Thumb: ParamList::find(ParamList *, unsigned int) */
#define VU2_PLT_MODEL_ID_INST  0x001545c0UL /* ARM PLT: CmnModelAndTreeId::getInstance() */
#define VU2_PLT_GET_MOVIE_MODEL 0x0015868cUL /* ARM PLT: CmnModelAndTreeId::getCurrentMovieModelId(void *) */

#define REC_POLL_INTERVAL_MS   80u
#define REC_BORDER_PX          8

/* Verified A7R3 v3.10 libObj.so function offsets (Thumb) */
#define OBJ_GET_EVENT_ID       0x00400989UL
#define OBJ_SET_DISP_STATE     0x00400c43UL
#define OBJ_LINES_DRAW         0x0040919dUL
#define OBJ_LINES_SET_NUM      0x00409325UL
#define OBJ_SPRITE_SET_COLOR   0x005e1b65UL

/* Dedicated low-layer mask (adapted from local a7r3-r39e-fix mask_layer design):
 * Places two touch-transparent black GEN_Panel bars on a dedicated ux::wgtsys::Layer
 * ordered right before Sony's OSD/Fn anchor layers {0x8dfada25, 0xe49fac92} in
 * WidgetSystem, GraphicsEngine registry, and GraphicsEngine render-tree so the mask
 * stays active & visible underneath BOTH LiveView OSD and the Fn aspect-ratio popup. */
#define OBJ_WS_INSTANCE        0x005cc8b9UL
#define OBJ_GFX_INSTANCE       0x005c7b71UL
#define OBJ_GEN_ID             0x0061a4cdUL
#define OBJ_WS_CREATE_LAYER    0x005ccad1UL
#define OBJ_WS_GET_LAYER       0x005ce5d9UL
#define OBJ_LAYER_SET_ACTIVE   0x005cacb7UL
#define OBJ_LAYER_SET_CLEAR    0x005cace1UL
#define OBJ_LAYER_MOVE_BEFORE  0x005dced1UL
#define OBJ_GFX_MOVE_BEFORE    0x005d9c69UL
#define OBJ_RTREE_INSERT_BEF   0x0079c611UL
#define OBJ_WIDGET_CTOR        0x005c9135UL
#define OBJ_WIDGET_SET_LAYER   0x005c9095UL
#define OBJ_WIDGET_SET_MODE    0x005c9055UL
#define OBJ_WIDGET_SET_POS     0x005c8fe5UL
#define OBJ_WIDGET_SET_ANIM    0x005e24d9UL
#define OBJ_WIDGET_IS_ANIM     0x005e24cbUL
#define OBJ_WIDGET_ON_ANIM     0x005e217bUL
#define OBJ_PANEL_CTOR         0x004029ddUL
#define OBJ_PANEL_SET_SIZE     0x00402e1fUL
#define OBJ_PANEL_SET_COLOR    0x00402915UL
#define OBJ_ELEM_SET_VISIBLE   0x005dd279UL
#define OBJ_ELEM_IS_VISIBLE    0x005dd195UL

#define OBJ_VPTR_WIDGET        0x011fa1f0UL
#define OBJ_VPTR_LAYER         0x011fa350UL
#define OBJ_VPTR_PANEL         0x011f0690UL
#define OBJ_VPTR_RTREE_ROOT    0x011f8830UL
#define OBJ_VPTR_IMPL_A        0x011f88c8UL
#define OBJ_VPTR_IMPL_B        0x011fa390UL
#define OBJ_VPTR_NODE_A        0x011f88f0UL
#define OBJ_VPTR_NODE_B        0x011fa3c8UL

#define MASK_ANCHOR_ID_0       0x8dfada25u
#define MASK_ANCHOR_ID_1       0xe49fac92u
#define MASK_MAX_LAYERS        32u

/* Object member offsets (verified from viewUnified2.so & libObj.so disassembly) */
#define ACT_GRID_OFF_PAS_GRID  0x1bcU
#define ACT_GRID_OFF_DISABLED  0x7d0U
#define PAS_GRID_OFF_DISPSTATE 0x15cU
#define PAS_GRID_OFF_GW        0x1c8U
#define PAS_GRID_OFF_GH        0x1ccU
#define PAS_GRID_OFF_LINES     0x1d4U
#define PAS_GRID_OFF_GX        0x5f4U
#define PAS_GRID_OFF_GY        0x5f8U
#define GEN_LINES_OFF_SPRITE   0x15cU
#define GEN_LINES_OFF_LINENUM  0x1ecU

#define F32_640                0x44200000u
#define F32_480                0x43f00000u
#define GRID_SLOTS             4

struct stella_ccolor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};

struct mask_rect {
    int x;
    int y;
    int w;
    int h;
};

struct grid_slot {
    void *w;
    int applied_ratio;
    int applied_style;
    int applied_rec;
    uint8_t base_act_disp;
    uint8_t base_disp;
    uint8_t base_lines;
};

typedef int (*is_movie_rec_fn)(void *self, void *view);
typedef void (*plist_ctor_fn)(void *plist, unsigned int cap);
typedef void (*plist_dtor_fn)(void *plist);
typedef int (*get_model_info_fn)(const char *topic, int prop_id, void *out_plist,
                                 const void *in_plist);
typedef const void *(*plist_find_fn)(void *plist, unsigned int key);
typedef void *(*model_id_inst_fn)(void);
typedef const char *(*get_movie_model_fn)(void *inst);

typedef void *(*grid_dtor_fn)(void *self);
typedef void (*grid_update_fn)(void *act_grid);
typedef int (*grid_has_dirty_fn)(void *act_grid);
typedef void (*pas_grid_set_size_fn)(void *pas_grid, uint32_t w_f32, uint32_t h_f32);
typedef unsigned (*get_event_id_fn)(const void *w);
typedef void (*set_disp_state_fn)(void *w, int visible);
typedef void (*lines_draw_fn)(void *lines, unsigned idx,
                              uint32_t x_f32, uint32_t y_f32,
                              uint32_t w_f32, uint32_t h_f32);
typedef void (*lines_set_num_fn)(void *lines, unsigned n);
typedef void (*sprite_set_color_fn)(void *sprite, unsigned idx,
                                    const struct stella_ccolor *c);

typedef void *(*ws_inst_fn)(void);
typedef uint32_t (*gen_id_fn)(const char *name);
typedef void *(*ws_layer_fn)(void *sys, const uint32_t *id);
typedef void (*layer_bool_fn)(void *layer, int val);
typedef void (*node_before_fn)(void *node, void *anchor);
typedef void *(*rtree_before_fn)(void *root, void *node, void *anchor);
typedef void (*wgt_ctor_fn)(void *obj);
typedef void (*wgt_bind_fn)(void *obj, const uint32_t *id);
typedef void (*wgt_bool_fn)(void *obj, int val);
typedef int  (*wgt_query_fn)(const void *obj);
typedef void (*wgt_pos_fn)(void *obj, const uint32_t xy_f32[2]);
typedef void (*panel_size_fn)(void *obj, uint32_t w_f32, uint32_t h_f32);
typedef void (*panel_color_fn)(void *obj, const struct stella_ccolor *c);

struct low_panel_box {
    uint32_t guard_pre[4];
    uint8_t  data[512];
    uint32_t guard_post[4];
};

struct low_ticker_box {
    uint32_t guard_pre[4];
    uint8_t  data[384];
    uint32_t guard_post[4];
};

struct low_chain_item {
    uint32_t object;
    uint32_t node;
    uint32_t id;
    uint32_t impl;
};

struct low_chain {
    uint32_t count;
    struct low_chain_item items[MASK_MAX_LAYERS];
};

struct low_rtree_item {
    uint32_t id;
    uint32_t impl;
    uint32_t node;
};

struct low_rtree_snap {
    uint32_t count;
    struct low_rtree_item items[MASK_MAX_LAYERS];
};

static unsigned long g_obj_base;
static unsigned long g_vu2_base;
static ws_inst_fn      g_ws_inst;
static ws_inst_fn      g_gfx_inst;
static gen_id_fn       g_gen_id;
static ws_layer_fn     g_ws_create_layer;
static ws_layer_fn     g_ws_get_layer;
static layer_bool_fn   g_layer_set_active;
static layer_bool_fn   g_layer_set_clear;
static node_before_fn  g_layer_move_before;
static node_before_fn  g_gfx_move_before;
static rtree_before_fn g_rtree_insert_before;
static wgt_ctor_fn     g_widget_ctor;
static wgt_bind_fn     g_widget_set_layer;
static wgt_bool_fn     g_widget_set_mode;
static wgt_pos_fn      g_widget_set_pos;
static wgt_bool_fn     g_widget_set_anim;
static wgt_query_fn    g_widget_is_anim;
static wgt_ctor_fn     g_panel_ctor;
static panel_size_fn   g_panel_set_size;
static panel_color_fn  g_panel_set_color;
static wgt_bool_fn     g_elem_set_visible;
static wgt_query_fn    g_elem_is_visible;

static struct low_panel_box  g_low_panels[2] __attribute__((aligned(8)));
static struct low_ticker_box g_low_ticker __attribute__((aligned(8)));
static uintptr_t             g_low_ticker_vt[42];
static void                 *g_low_sys;
static void                 *g_low_gfx;
static void                 *g_low_layer;
static uint32_t              g_low_layer_id;
static volatile int          g_low_ready;
static volatile int          g_low_inited;
static volatile int          g_low_failed;
static volatile int          g_low_stop_req;
static volatile int          g_low_stopped;
static volatile int          g_low_shown;
static int                   g_low_cur_ratio;
static int                   g_low_cur_ar;
static int                   g_low_last_raw_ar;
static int                   g_low_last_in_pb;
static unsigned              g_low_ar_bridge_until;
static unsigned              g_low_ar_bridge_cb_seq;
static unsigned              g_low_pb_bridge_until;
static unsigned              g_low_pb_bridge_cb_seq;
static unsigned              g_low_pb_settle_until;
static volatile int          g_low_ar_fb_on;
static volatile int          g_low_need_dirty;
static unsigned              g_low_ar_last_sig;
static unsigned              g_low_ar_log_cnt;
static struct mask_rect      g_low_cur_rects[2];

/* Cached LiveView viewport rects captured from ACT_GridLine per aspect class */
static volatile int g_lv_169_valid;
static struct mask_rect g_lv_169_rect;
static volatile int g_lv_43_valid;
static struct mask_rect g_lv_43_rect;
static volatile int g_lv_32_valid;
static struct mask_rect g_lv_32_rect;

static int g_fm_installed;
static int g_rec_frame_ready;
static int g_m00b_ready;
static int g_last_m00b_st;
static volatile int g_mask_ratio;
static volatile int g_mask_style;
static volatile int g_rec_frame_en;
static volatile int g_rec_active;
static unsigned g_last_rec_poll_ms;
static struct grid_slot g_slots[GRID_SLOTS];
static uint32_t g_last_logged_sig;
static is_movie_rec_fn g_is_movie_rec;
static plist_ctor_fn g_plist_ctor;
static plist_dtor_fn g_plist_dtor;
static get_model_info_fn g_get_model_info;
static plist_find_fn g_plist_find;
static model_id_inst_fn g_model_id_inst;
static get_movie_model_fn g_get_movie_model;

static volatile unsigned long *g_vt_dtor1;
static volatile unsigned long *g_vt_dtor0;
static volatile unsigned long *g_vt_update;

static unsigned long g_orig_dtor1;
static unsigned long g_orig_dtor0;
static unsigned long g_orig_update;

static grid_dtor_fn g_real_dtor1;
static grid_dtor_fn g_real_dtor0;
static grid_update_fn g_real_grid_update;
static grid_update_fn g_grid_update_impl;
static grid_has_dirty_fn g_has_dirty_event;
static pas_grid_set_size_fn g_pas_grid_set_size;
static get_event_id_fn g_get_event_id;
static set_disp_state_fn g_set_disp_state;
static lines_draw_fn g_lines_draw;
static lines_set_num_fn g_lines_set_num;
static sprite_set_color_fn g_sprite_set_color;

static uint32_t i32_to_f32(int v)
{
    uint32_t uv, rem;
    unsigned e = 0u;

    if (v <= 0)
        return 0u;
    uv = (uint32_t)v;
    while (e < 31u && (uv >> (e + 1u)) != 0u)
        e++;
    rem = uv - (1u << e);
    if (e <= 23u)
        return ((127u + e) << 23) | (rem << (23u - e));
    return ((127u + e) << 23) | (rem >> (e - 23u));
}

static int f32_to_i32(uint32_t bits)
{
    int exp;
    uint32_t mant;

    if ((bits & 0x80000000u) != 0u)
        return 0;
    exp = (int)((bits >> 23) & 0xffu) - 127;
    if (exp < 0 || exp > 12)
        return 0;
    mant = (bits & 0x7fffffu) | 0x800000u;
    if (exp <= 23)
        return (int)(mant >> (23 - exp));
    return (int)(mant << (exp - 23));
}

static unsigned udiv32(unsigned num, unsigned den)
{
    unsigned q = 0u;
    unsigned r = 0u;
    int i;

    if (den == 0u)
        return 0u;
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((num >> (unsigned)i) & 1u);
        if (r >= den) {
            r -= den;
            q |= (1u << (unsigned)i);
        }
    }
    return q;
}

static struct grid_slot *slot_find(void *w, int alloc)
{
    int i;
    int free_idx = -1;

    for (i = 0; i < GRID_SLOTS; i++) {
        if (g_slots[i].w == w)
            return &g_slots[i];
        if (free_idx < 0 && g_slots[i].w == NULL)
            free_idx = i;
    }
    if (alloc && free_idx >= 0) {
        g_slots[free_idx].w = w;
        g_slots[free_idx].applied_ratio = A7R3_FRAME_MASK_OFF;
        g_slots[free_idx].applied_style = A7R3_FRAME_MASK_STYLE_SEMI;
        g_slots[free_idx].applied_rec = 0;
        g_slots[free_idx].base_act_disp = 0u;
        g_slots[free_idx].base_disp = 0u;
        g_slots[free_idx].base_lines = 0u;
        return &g_slots[free_idx];
    }
    return NULL;
}

static void slot_clear(void *w)
{
    int i;

    for (i = 0; i < GRID_SLOTS; i++) {
        if (g_slots[i].w == w) {
            g_slots[i].w = NULL;
            g_slots[i].applied_ratio = A7R3_FRAME_MASK_OFF;
            g_slots[i].applied_style = A7R3_FRAME_MASK_STYLE_SEMI;
            g_slots[i].applied_rec = 0;
            g_slots[i].base_act_disp = 0u;
            g_slots[i].base_disp = 0u;
            g_slots[i].base_lines = 0u;
        }
    }
}

__attribute__((noinline))
static void *fm_grid_dtor1_hook(void *self)
{
    slot_clear(self);
    return g_real_dtor1(self);
}

__attribute__((noinline))
static void *fm_grid_dtor0_hook(void *self)
{
    slot_clear(self);
    return g_real_dtor0(self);
}

static int compute_mask_rects(int ratio, int gx, int gy, int gw, int gh,
                              struct mask_rect out[4])
{
    int bar = 0;

    if (ratio == A7R3_FRAME_MASK_4_3) {
        if (gw * 3 > gh * 4) {
            int tw = (int)udiv32((unsigned)gh * 4u, 3u);
            bar = (gw - tw) >> 1;
            if (bar < 2)
                return 0;
            out[0] = (struct mask_rect){ gx, gy, bar, gh };
            out[1] = (struct mask_rect){ gx + gw - bar, gy, bar, gh };
            out[2] = (struct mask_rect){ gx + bar, gy, 1, gh };
            out[3] = (struct mask_rect){ gx + gw - bar - 1, gy, 1, gh };
            return 1;
        }
        if (gw * 3 < gh * 4) {
            int th = (int)udiv32((unsigned)gw * 3u, 4u);
            bar = (gh - th) >> 1;
            if (bar < 2)
                return 0;
            out[0] = (struct mask_rect){ gx, gy, gw, bar };
            out[1] = (struct mask_rect){ gx, gy + gh - bar, gw, bar };
            out[2] = (struct mask_rect){ gx, gy + bar, gw, 1 };
            out[3] = (struct mask_rect){ gx, gy + gh - bar - 1, gw, 1 };
            return 1;
        }
        return 0;
    }

    if (ratio == A7R3_FRAME_MASK_1_1) {
        if (gw > gh) {
            bar = (gw - gh) >> 1;
            if (bar < 2)
                return 0;
            out[0] = (struct mask_rect){ gx, gy, bar, gh };
            out[1] = (struct mask_rect){ gx + gw - bar, gy, bar, gh };
            out[2] = (struct mask_rect){ gx + bar, gy, 1, gh };
            out[3] = (struct mask_rect){ gx + gw - bar - 1, gy, 1, gh };
            return 1;
        }
        if (gh > gw) {
            bar = (gh - gw) >> 1;
            if (bar < 2)
                return 0;
            out[0] = (struct mask_rect){ gx, gy, gw, bar };
            out[1] = (struct mask_rect){ gx, gy + gh - bar, gw, bar };
            out[2] = (struct mask_rect){ gx, gy + bar, gw, 1 };
            out[3] = (struct mask_rect){ gx, gy + gh - bar - 1, gw, 1 };
            return 1;
        }
        return 0;
    }

    if (ratio == A7R3_FRAME_MASK_235_1) {
        if (gh * 47 > gw * 20) {
            int th = (int)udiv32((unsigned)gw * 20u, 47u);
            bar = (gh - th) >> 1;
            if (bar < 2)
                return 0;
            out[0] = (struct mask_rect){ gx, gy, gw, bar };
            out[1] = (struct mask_rect){ gx, gy + gh - bar, gw, bar };
            out[2] = (struct mask_rect){ gx, gy + bar, gw, 1 };
            out[3] = (struct mask_rect){ gx, gy + gh - bar - 1, gw, 1 };
            return 1;
        }
        return 0;
    }

    return 0;
}

static int low_panel_ok(unsigned idx)
{
    unsigned j;
    if (idx >= 2u || !g_obj_base)
        return 0;
    for (j = 0u; j < 4u; j++) {
        if (g_low_panels[idx].guard_pre[j] != 0x73a10000u + j ||
            g_low_panels[idx].guard_post[j] != 0x73b20000u + j)
            return 0;
    }
    return *(const uintptr_t *)g_low_panels[idx].data == (uintptr_t)(g_obj_base + OBJ_VPTR_PANEL);
}

static int low_ticker_ok(void)
{
    unsigned j;
    for (j = 0u; j < 4u; j++) {
        if (g_low_ticker.guard_pre[j] != 0x13570000u + j ||
            g_low_ticker.guard_post[j] != 0x24680000u + j)
            return 0;
    }
    return 1;
}

static int low_read_u32s(uint32_t addr, uint32_t *out, unsigned count)
{
    unsigned i;
    if (addr < 0x1000u || (addr & 3u) != 0u ||
        !a7r3_pm_readable((const void *)(uintptr_t)addr, count * 4u))
        return 0;
    for (i = 0u; i < count; i++)
        out[i] = ((const volatile uint32_t *)(uintptr_t)addr)[i];
    return 1;
}

static int low_capture_chain(struct low_chain *out, int graphics)
{
    uint32_t base = (uint32_t)(uintptr_t)(graphics ? g_low_gfx : g_low_sys) +
                    (graphics ? 60u : 0x484u);
    uint32_t h[9], again[9], prev = base, node, words[15];
    uint32_t layer_vptr = (uint32_t)(g_obj_base + OBJ_VPTR_LAYER);
    unsigned i, j;

    if (!low_read_u32s(base, h, 9u) || h[8] < 3u || h[8] > MASK_MAX_LAYERS ||
        h[1] != base || h[5] != base || h[2] != 0u || h[7] != 0u)
        return 0;
    out->count = h[8];
    node = h[3];
    for (i = 0u; i < out->count; i++) {
        uint32_t links[4];
        uint32_t off = graphics ? 4u : 8u;
        if (node == base + 16u || !low_read_u32s(node, links, 4u) ||
            links[1] != base || links[2] != prev || links[0] < 0x1000u ||
            node != links[0] + off)
            return 0;
        if (!low_read_u32s(links[0], words, graphics ? 10u : 15u))
            return 0;
        if (!graphics && words[0] != layer_vptr)
            return 0;
        out->items[i].object = links[0];
        out->items[i].node   = node;
        out->items[i].id     = words[graphics ? 9 : 1];
        out->items[i].impl   = words[graphics ? 0 : 13];
        if (!out->items[i].id || out->items[i].impl < 0x1000u || (out->items[i].impl & 3u) != 0u)
            return 0;
        for (j = 0u; j < i; j++) {
            if (out->items[j].object == out->items[i].object ||
                out->items[j].id == out->items[i].id ||
                out->items[j].impl == out->items[i].impl)
                return 0;
        }
        prev = node;
        node = links[3];
    }
    if (node != base + 16u || h[6] != prev || !low_read_u32s(base, again, 9u))
        return 0;
    for (i = 0u; i < 9u; i++) {
        if (h[i] != again[i])
            return 0;
    }
    return 1;
}

static int low_chain_index(const struct low_chain *c, uint32_t id)
{
    unsigned i;
    for (i = 0u; i < c->count; i++) {
        if (c->items[i].id == id)
            return (int)i;
    }
    return -1;
}

static int low_chain_anchor(const struct low_chain *c)
{
    int a = low_chain_index(c, MASK_ANCHOR_ID_0);
    int b = low_chain_index(c, MASK_ANCHOR_ID_1);
    if (a < 0) return b;
    if (b < 0) return a;
    return (a < b) ? a : b;
}

static int low_capture_rtree(const struct low_chain *g, struct low_rtree_snap *out)
{
    uint32_t root = (uint32_t)(uintptr_t)g_low_gfx + 116u;
    uint32_t vptr = 0u, head[2], again[2];
    uint32_t nodes[MASK_MAX_LAYERS], vt[MASK_MAX_LAYERS];
    uint32_t link, prev = 0u;
    unsigned i, j;

    if (!low_read_u32s(root, &vptr, 1u) ||
        vptr != (uint32_t)(g_obj_base + OBJ_VPTR_RTREE_ROOT) ||
        !low_read_u32s(root + 20u, head, 2u))
        return 0;

    for (i = 0u; i < g->count; i++) {
        uint32_t impl = g->items[i].impl;
        uint32_t iv = 0u, off = 0u;
        if (!low_read_u32s(impl, &iv, 1u))
            return 0;
        if (iv == (uint32_t)(g_obj_base + OBJ_VPTR_IMPL_A)) {
            off = 32u;
            vt[i] = (uint32_t)(g_obj_base + OBJ_VPTR_NODE_A);
        } else if (iv == (uint32_t)(g_obj_base + OBJ_VPTR_IMPL_B)) {
            off = 160u;
            vt[i] = (uint32_t)(g_obj_base + OBJ_VPTR_NODE_B);
        } else {
            return 0;
        }
        nodes[i] = impl + off;
    }

    link = head[0] & ~3u;
    out->count = g->count;
    for (i = 0u; i < g->count; i++) {
        uint32_t node, words[4];
        unsigned match = g->count;
        if (link < 4u)
            return 0;
        node = link - 4u;
        for (j = 0u; j < g->count; j++) {
            if (nodes[j] == node) {
                match = j;
                break;
            }
        }
        if (match == g->count || !low_read_u32s(node, words, 4u) ||
            words[0] != vt[match] || (words[1] & 3u) != 0u ||
            (words[2] & ~3u) != prev || (words[3] & ~3u) != root)
            return 0;
        out->items[i].id   = g->items[match].id;
        out->items[i].impl = g->items[match].impl;
        out->items[i].node = node;
        prev = link;
        link = words[1];
    }
    if (link != 0u || (head[1] & ~3u) != prev || !low_read_u32s(root + 20u, again, 2u))
        return 0;
    return (head[0] == again[0] && head[1] == again[1]) ? 1 : 0;
}

static int low_rtree_index(const struct low_rtree_snap *s, uint32_t id)
{
    unsigned i;
    for (i = 0u; i < s->count; i++) {
        if (s->items[i].id == id)
            return (int)i;
    }
    return -1;
}

static int low_rtree_anchor(const struct low_rtree_snap *s)
{
    int a = low_rtree_index(s, MASK_ANCHOR_ID_0);
    int b = low_rtree_index(s, MASK_ANCHOR_ID_1);
    if (a < 0) return b;
    if (b < 0) return a;
    return (a < b) ? a : b;
}

static void low_invalidate_dirty(void)
{
    void *elem;
    int before;
    if (!low_panel_ok(0u))
        return;
    elem = g_low_panels[0].data + 48;
    before = g_elem_is_visible(elem) ? 1 : 0;
    g_elem_set_visible(elem, !before);
    g_elem_set_visible(elem, before);
}

/* Order mask_layer before Sony's OSD/Fn anchor layers.
 * widget_moves=1 ONLY during initial setup before ticker is armed;
 * widget_moves=0 during live UI frames (maintains GraphicsEngine + RenderTree only). */
static int low_order_mask_layer(int widget_moves)
{
    struct low_chain w, g;
    struct low_rtree_snap rt;
    int wm, wa, gm, ga, rm, ra;
    int moved = 0;

    if (!g_low_sys || !g_low_gfx || !g_low_layer)
        return 0;
    if (!low_capture_chain(&w, 0) || !low_capture_chain(&g, 1) || w.count != g.count)
        return 0;
    wm = low_chain_index(&w, g_low_layer_id);
    wa = low_chain_anchor(&w);
    gm = low_chain_index(&g, g_low_layer_id);
    ga = low_chain_anchor(&g);
    if (wm < 0 || wa < 0 || gm < 0 || ga < 0)
        return 0;
    if (w.items[wm].object != (uint32_t)(uintptr_t)g_low_layer)
        return 0;
    if (!low_capture_rtree(&g, &rt))
        return 0;
    rm = low_rtree_index(&rt, g_low_layer_id);
    ra = low_rtree_anchor(&rt);
    if (rm < 0 || ra < 0)
        return 0;

    if (widget_moves && wm >= wa) {
        g_layer_move_before(g_low_layer, (void *)(uintptr_t)w.items[wa].object);
        moved = 1;
    }
    if (gm >= ga) {
        g_gfx_move_before((void *)(uintptr_t)g.items[gm].node,
                          (void *)(uintptr_t)g.items[ga].node);
        moved = 1;
    }
    if (rm >= ra) {
        void *root = (void *)((uint8_t *)g_low_gfx + 116);
        (void)g_rtree_insert_before(root,
                                    (void *)(uintptr_t)rt.items[rm].node,
                                    (void *)(uintptr_t)rt.items[ra].node);
        moved = 1;
    }
    if (moved)
        low_invalidate_dirty();
    return 1;
}

static void low_mask_hide_panels(void)
{
    unsigned i;
    for (i = 0u; i < 2u; i++) {
        if (low_panel_ok(i)) {
            void *elem = g_low_panels[i].data + 48;
            if (g_elem_is_visible(elem))
                g_elem_set_visible(elem, 0);
        }
    }
    g_low_shown = 0;
    g_low_cur_ratio = A7R3_FRAME_MASK_OFF;
    g_low_cur_ar = 0;
    g_low_last_raw_ar = 0;
    g_low_last_in_pb = 0;
    g_low_ar_bridge_until = 0u;
    g_low_ar_bridge_cb_seq = 0u;
    g_low_pb_bridge_until = 0u;
    g_low_pb_bridge_cb_seq = 0u;
    g_low_pb_settle_until = 0u;
    if (g_low_ar_fb_on) {
        g_low_ar_fb_on = 0;
        a7r3_fb_ar_mask_hide(1);
    }
    g_low_ar_last_sig = 0u;
    g_low_ar_log_cnt = 0u;
}

static int low_mask_in_auto_review(void)
{
    if (!g_vu2_base)
        return 0;
    if (!a7r3_pm_readable((const void *)(g_vu2_base + VU2_AUTO_REVIEW_OFF), 1u))
        return 0;
    return (*(const volatile uint8_t *)(g_vu2_base + VU2_AUTO_REVIEW_OFF) != 0u) ? 1 : 0;
}

static int low_mask_effective_ratio(int in_ar)
{
    int ratio = g_mask_ratio;
    int style = g_mask_style;

    if (in_ar) {
        /* During Auto Review, only mask native 2.35:1 / 1:1 captures so outer
         * letterbox/pillarbox bands are solid black over both AfterView and
         * PlayStillImage; leave normal 3:2 / 16:9 / 4:3 captures untouched. */
        if (a7r3_aspect43_is_235_active())
            return A7R3_FRAME_MASK_235_1;
        if (a7r3_aspect43_is_11_active())
            return A7R3_FRAME_MASK_1_1;
        return A7R3_FRAME_MASK_OFF;
    }

    if (ratio == A7R3_FRAME_MASK_OFF) {
        if (a7r3_aspect43_is_235_active())
            return A7R3_FRAME_MASK_235_1;
        if (a7r3_aspect43_is_11_active())
            return A7R3_FRAME_MASK_1_1;
        return A7R3_FRAME_MASK_OFF;
    }
    if (style == A7R3_FRAME_MASK_STYLE_SOLID)
        return ratio;
    return A7R3_FRAME_MASK_OFF;
}

static void low_mask_get_viewport(int ratio, int in_ar, int *gx, int *gy, int *gw, int *gh)
{
    int has_bar = a7r3_disp_has_left_bar() ? 1 : 0;

    if (in_ar) {
        /* Auto Review always displays the photo centered full-screen:
         * 16:9 base -> (0, 60, 640, 360) -> 2.35:1 active y=104..376
         * 4:3 base  -> (0, 0,  640, 480) -> 1:1 active    x=80..560 */
        if (ratio == A7R3_FRAME_MASK_235_1) {
            *gx = 0;
            *gy = 60;
            *gw = 640;
            *gh = 360;
            return;
        }
        if (ratio == A7R3_FRAME_MASK_1_1) {
            *gx = 0;
            *gy = 0;
            *gw = 640;
            *gh = 480;
            return;
        }
    }

    if (ratio == A7R3_FRAME_MASK_235_1 && a7r3_aspect43_is_235_active()) {
        if (g_lv_169_valid) {
            *gx = g_lv_169_rect.x;
            *gy = g_lv_169_rect.y;
            *gw = g_lv_169_rect.w;
            *gh = g_lv_169_rect.h;
            return;
        }
        *gx = 0;
        *gy = has_bar ? 34 : 60;
        *gw = 640;
        *gh = 360;
        return;
    }
    if (ratio == A7R3_FRAME_MASK_1_1 && a7r3_aspect43_is_11_active()) {
        if (g_lv_43_valid) {
            *gx = g_lv_43_rect.x;
            *gy = g_lv_43_rect.y;
            *gw = g_lv_43_rect.w;
            *gh = g_lv_43_rect.h;
            return;
        }
        if (has_bar) {
            *gx = 35;
            *gy = 0;
            *gw = 570;
            *gh = 428;
        } else {
            *gx = 0;
            *gy = 0;
            *gw = 640;
            *gh = 480;
        }
        return;
    }
    if (g_lv_32_valid) {
        *gx = g_lv_32_rect.x;
        *gy = g_lv_32_rect.y;
        *gw = g_lv_32_rect.w;
        *gh = g_lv_32_rect.h;
        return;
    }
    *gx = 0;
    *gy = has_bar ? 0 : 26;
    *gw = 640;
    *gh = 428;
}

static void low_mask_sync_on_ui(void)
{
    static const struct stella_ccolor black_col = { 0u, 0u, 0u, 255u };
    int raw_ar, raw_ar_changed, pre_ar, post_ar, pb_bridge, in_pb, in_ar, show_live, ratio;
    int gx = 0, gy = 0, gw = 0, gh = 0;
    unsigned now, cap_ms, any_cap_ms, cb_seq, ar_sig;
    struct mask_rect rects[4];
    int changed, leaving_ar;
    unsigned i;

    if (!g_low_inited || g_low_failed)
        return;

    if (g_low_stop_req) {
        low_mask_hide_panels();
        if (low_ticker_ok()) {
            if (g_widget_is_anim(g_low_ticker.data))
                g_widget_set_anim(g_low_ticker.data, 0);
            *(uintptr_t *)g_low_ticker.data = (uintptr_t)(g_obj_base + OBJ_VPTR_WIDGET);
        }
        g_low_stopped = 1;
        a7r3_dsb();
        return;
    }

    now = a7r3_now_ms();
    raw_ar = low_mask_in_auto_review();
    raw_ar_changed = (raw_ar != g_low_last_raw_ar) ? 1 : 0;
    cap_ms = a7r3_pb_focus_still_cap_ms();
    any_cap_ms = a7r3_pb_focus_last_cap_ms();
    cb_seq = a7r3_pb_focus_main_info(NULL, NULL, NULL, NULL);
    in_pb = a7r3_pb_focus_in_playback();

    /* Bridge three transitions cleanly:
     * 1) Pre-AutoReview (Frame 1 AfterView right after S2 / FeaCore still capture CBs)
     * 2) Post-AutoReview settling after raw_ar drops 1->0
     * 3) ViewSinglePb entry right after AutoReview / capture until CB_ID_PLAY_STILL_SINGLE paints */
    if (g_low_last_raw_ar && !raw_ar) {
        g_low_ar_bridge_until = now + 800u;
        g_low_ar_bridge_cb_seq = cb_seq;
    }
    g_low_last_raw_ar = raw_ar;

    if (!g_low_last_in_pb && in_pb) {
        int recent_shot = (raw_ar || g_low_ar_bridge_until != 0u ||
                           (any_cap_ms != 0u && (unsigned)(now - any_cap_ms) < 8000u));
        if (recent_shot) {
            g_low_pb_bridge_until = now + 1500u;
            g_low_pb_bridge_cb_seq = cb_seq;
        }
    }
    g_low_last_in_pb = in_pb;

    if (g_low_ar_bridge_until != 0u) {
        if (raw_ar ||
            (int)(now - g_low_ar_bridge_until) >= 0 ||
            a7r3_menu_touch_menu_open() ||
            a7r3_menu_touch_wb_open() ||
            a7r3_pb_focus_in_enlarge() ||
            (in_pb && a7r3_pb_focus_disp_mode() == 2)) {
            g_low_ar_bridge_until = 0u;
        } else if (cb_seq != g_low_ar_bridge_cb_seq) {
            /* CB_ID_PLAY_STILL_SINGLE fired: hold black bars 180ms while ViewSinglePb
             * flips the video plane from the uncleared AutoReview buffer to Playback. */
            g_low_ar_bridge_until = 0u;
            g_low_pb_settle_until = now + 180u;
        }
    }

    if (g_low_pb_bridge_until != 0u) {
        if (!in_pb ||
            (int)(now - g_low_pb_bridge_until) >= 0 ||
            a7r3_menu_touch_menu_open() ||
            a7r3_menu_touch_wb_open() ||
            a7r3_pb_focus_in_enlarge() ||
            a7r3_pb_focus_disp_mode() == 2) {
            g_low_pb_bridge_until = 0u;
        } else if (cb_seq != g_low_pb_bridge_cb_seq) {
            g_low_pb_bridge_until = 0u;
            g_low_pb_settle_until = now + 180u;
        }
    }

    if (g_low_pb_settle_until != 0u) {
        if (!in_pb ||
            (int)(now - g_low_pb_settle_until) >= 0 ||
            a7r3_menu_touch_menu_open() ||
            a7r3_menu_touch_wb_open() ||
            a7r3_pb_focus_in_enlarge() ||
            a7r3_pb_focus_disp_mode() == 2) {
            g_low_pb_settle_until = 0u;
        }
    }

    pre_ar    = (cap_ms != 0u && (unsigned)(now - cap_ms) < 2500u) ? 1 : 0;
    post_ar   = (g_low_ar_bridge_until != 0u) ? 1 : 0;
    pb_bridge = (g_low_pb_bridge_until != 0u || g_low_pb_settle_until != 0u) ? 1 : 0;
    in_ar     = (raw_ar || pre_ar || post_ar || pb_bridge) ? 1 : 0;

    ar_sig = ((unsigned)raw_ar << 8) | ((unsigned)pre_ar << 4) |
             ((unsigned)pb_bridge << 2) | (unsigned)post_ar;
    if (ar_sig != g_low_ar_last_sig) {
        g_low_ar_last_sig = ar_sig;
        if (g_low_ar_log_cnt < 32u) {
            g_low_ar_log_cnt++;
            a7r3_log_hex("SDK_MASK_AR=", (unsigned long)ar_sig);
        }
    }

    if (in_ar) {
        show_live = !a7r3_menu_touch_menu_open() &&
                    !a7r3_menu_touch_wb_open() &&
                    !a7r3_pb_focus_in_enlarge() &&
                    !(in_pb && a7r3_pb_focus_disp_mode() == 2);
    } else {
        show_live = (a7r3_pb_focus_is_liveview() || a7r3_menu_touch_fn_open()) &&
                    !a7r3_menu_touch_menu_open() &&
                    !a7r3_menu_touch_wb_open();
    }
    ratio = show_live ? low_mask_effective_ratio(in_ar) : A7R3_FRAME_MASK_OFF;

    if (ratio == A7R3_FRAME_MASK_OFF) {
        if (g_low_ar_fb_on) {
            g_low_ar_fb_on = 0;
            a7r3_fb_ar_mask_hide(1);
            a7r3_fb_ar_mask_pump();
        }
        if (g_low_shown)
            low_mask_hide_panels();
        return;
    }

    low_mask_get_viewport(ratio, in_ar, &gx, &gy, &gw, &gh);
    if (!compute_mask_rects(ratio, gx, gy, gw, gh, rects)) {
        if (g_low_ar_fb_on) {
            g_low_ar_fb_on = 0;
            a7r3_fb_ar_mask_hide(1);
            a7r3_fb_ar_mask_pump();
        }
        if (g_low_shown)
            low_mask_hide_panels();
        return;
    }

    /* Extend solid black panels to screen outer edges behind Sony's OSD/Fn layers
     * so there is never a sliver gap during DISP, Auto Review, or Fn transitions. */
    if (rects[0].w == gw && rects[1].w == gw) {
        /* Horizontal letterbox (e.g. 2.35:1) */
        int top_end = rects[0].y + rects[0].h;
        int bot_y   = rects[1].y;
        rects[0] = (struct mask_rect){ 0, 0, 640, top_end };
        rects[1] = (struct mask_rect){ 0, bot_y, 640, 480 - bot_y };
    } else if (rects[0].h == gh && rects[1].h == gh) {
        /* Vertical pillarbox (e.g. 1:1 / 4:3) */
        int left_end = rects[0].x + rects[0].w;
        int right_x  = rects[1].x;
        rects[0] = (struct mask_rect){ 0, 0, left_end, 480 };
        rects[1] = (struct mask_rect){ right_x, 0, 640 - right_x, 480 };
    }

    leaving_ar = ((g_low_ar_fb_on || g_low_cur_ar || g_low_need_dirty) && !in_ar) ? 1 : 0;
    if (leaving_ar)
        g_low_need_dirty = 0;
    if (in_ar) {
        a7r3_fb_ar_mask_set(rects[0].x, rects[0].y, rects[0].w, rects[0].h,
                            rects[1].x, rects[1].y, rects[1].w, rects[1].h);
        g_low_ar_fb_on = 1;
        a7r3_fb_ar_mask_pump();
    } else if (g_low_ar_fb_on) {
        /* Returning to LiveView: do NOT wipe flipA/flipB to transparent before Stella's
         * next GPU blit repaints g_low_panels (avoids a 1-frame transparent hole!). */
        g_low_ar_fb_on = 0;
        a7r3_fb_ar_mask_hide(0);
    }

    changed = (!g_low_shown || g_low_cur_ratio != ratio || g_low_cur_ar != in_ar ||
               raw_ar_changed || leaving_ar ||
               g_low_cur_rects[0].x != rects[0].x || g_low_cur_rects[0].y != rects[0].y ||
               g_low_cur_rects[0].w != rects[0].w || g_low_cur_rects[0].h != rects[0].h ||
               g_low_cur_rects[1].x != rects[1].x || g_low_cur_rects[1].y != rects[1].y ||
               g_low_cur_rects[1].w != rects[1].w || g_low_cur_rects[1].h != rects[1].h);

    if (changed) {
        if (g_low_layer)
            g_layer_set_active(g_low_layer, 1);
        for (i = 0u; i < 2u; i++) {
            uint32_t xy[2];
            if (!low_panel_ok(i)) {
                g_low_failed = 1;
                low_mask_hide_panels();
                return;
            }
            xy[0] = i32_to_f32(rects[i].x);
            xy[1] = i32_to_f32(rects[i].y);
            g_widget_set_pos(g_low_panels[i].data, xy);
            g_panel_set_size(g_low_panels[i].data,
                             i32_to_f32(rects[i].w), i32_to_f32(rects[i].h));
            g_panel_set_color(g_low_panels[i].data, &black_col);
            g_widget_set_mode(g_low_panels[i].data, 2);
            g_elem_set_visible(g_low_panels[i].data + 48, 1);
            g_low_cur_rects[i] = rects[i];
        }
        g_low_cur_ratio = ratio;
        g_low_cur_ar = in_ar;
        g_low_shown = 1;
        (void)low_order_mask_layer(0);
        if (raw_ar_changed || leaving_ar)
            low_invalidate_dirty();
    } else {
        /* Maintain GraphicsEngine + RenderTree layer order in case Sony rebuilt layers (e.g. Fn open) */
        (void)low_order_mask_layer(0);
    }
}

__attribute__((noinline))
static void low_mask_on_animate(void *self)
{
    if (self != g_low_ticker.data)
        return;
    a7r3_aspect43_ui_pulse();
    low_mask_sync_on_ui();
}

static void low_mask_init_on_ui(void)
{
    void *sys, *gfx, *layer;
    const uintptr_t *wvt;
    unsigned i, j;

    if (g_low_inited || g_low_failed || !g_low_ready || g_low_stop_req)
        return;

    sys = g_ws_inst();
    gfx = g_gfx_inst();
    if (!sys || !gfx) {
        g_low_failed = 1;
        a7r3_log_hex("SDK_MASK_LOW_LAYER=", 0x10UL);
        return;
    }

    g_low_sys = sys;
    g_low_gfx = gfx;
    g_low_layer_id = g_gen_id("A7R3_EXT_MASK_LOW_V1");
    layer = g_ws_get_layer(sys, &g_low_layer_id);
    if (!layer)
        layer = g_ws_create_layer(sys, &g_low_layer_id);
    if (!layer || g_ws_get_layer(sys, &g_low_layer_id) != layer) {
        g_low_failed = 1;
        a7r3_log_hex("SDK_MASK_LOW_LAYER=", 0x20UL);
        return;
    }
    g_layer_set_clear(layer, 0);
    g_layer_set_active(layer, 1);
    g_low_layer = layer;

    for (i = 0u; i < 2u; i++) {
        for (j = 0u; j < sizeof(g_low_panels[i].data); j++)
            g_low_panels[i].data[j] = 0u;
        for (j = 0u; j < 4u; j++) {
            g_low_panels[i].guard_pre[j]  = 0x73a10000u + j;
            g_low_panels[i].guard_post[j] = 0x73b20000u + j;
        }
        g_panel_ctor(g_low_panels[i].data);
        if (!low_panel_ok(i)) {
            g_low_failed = 1;
            a7r3_log_hex("SDK_MASK_LOW_LAYER=", 0x30UL | i);
            return;
        }
        g_elem_set_visible(g_low_panels[i].data + 48, 0);
        g_widget_set_mode(g_low_panels[i].data, 2); /* touch-transparent */
        g_widget_set_layer(g_low_panels[i].data, &g_low_layer_id);
    }

    /* Construct one retained onAnimate ticker Widget bound to mask_layer */
    for (j = 0u; j < sizeof(g_low_ticker.data); j++)
        g_low_ticker.data[j] = 0u;
    for (j = 0u; j < 4u; j++) {
        g_low_ticker.guard_pre[j]  = 0x13570000u + j;
        g_low_ticker.guard_post[j] = 0x24680000u + j;
    }
    g_widget_ctor(g_low_ticker.data);
    wvt = (const uintptr_t *)(uintptr_t)(g_obj_base + OBJ_VPTR_WIDGET);
    if (!low_ticker_ok() ||
        *(const uintptr_t *)g_low_ticker.data != (uintptr_t)wvt ||
        wvt[32] != (uintptr_t)(g_obj_base + OBJ_WIDGET_ON_ANIM)) {
        g_low_failed = 1;
        a7r3_log_hex("SDK_MASK_LOW_LAYER=", 0x40UL);
        return;
    }
    for (j = 0u; j < 42u; j++)
        g_low_ticker_vt[j] = wvt[(int)j - 2];
    g_low_ticker_vt[34] = (uintptr_t)&low_mask_on_animate;
    *(uintptr_t *)g_low_ticker.data = (uintptr_t)(g_low_ticker_vt + 2);
    g_widget_set_mode(g_low_ticker.data, 2);
    g_widget_set_layer(g_low_ticker.data, &g_low_layer_id);

    /* Order mask_layer in ALL 3 chains BEFORE arming ticker animation */
    if (!low_order_mask_layer(1)) {
        *(uintptr_t *)g_low_ticker.data = (uintptr_t)wvt;
        g_low_failed = 1;
        a7r3_log_hex("SDK_MASK_LOW_LAYER=", 0x50UL);
        return;
    }

    g_low_inited = 1;
    g_low_shown = 0;
    g_low_cur_ratio = A7R3_FRAME_MASK_OFF;
    a7r3_dsb();
    g_widget_set_anim(g_low_ticker.data, 1);
    a7r3_log_hex("SDK_MASK_LOW_LAYER=", 1UL);
}

void a7r3_frame_mask_ui_pulse(void)
{
    if (!g_fm_installed || !g_low_ready)
        return;
    a7r3_aspect43_ui_pulse();
    if (!g_low_inited && !g_low_failed)
        low_mask_init_on_ui();
    if (g_low_inited && !g_low_failed)
        low_mask_sync_on_ui();
}

int a7r3_frame_mask_in_auto_review(void)
{
    return low_mask_in_auto_review();
}

__attribute__((noinline))
static void fm_grid_update_hook(void *act_grid)
{
    unsigned ev = g_get_event_id(act_grid);
    int sony_will_run = (ev <= 5u) ||
                        (ev == 0x17004001u && g_has_dirty_event(act_grid) != 0);
    struct grid_slot *slot;
    int ratio, style, want_rec;
    int low_handles_mask = 0;
    int has_mask = 0;
    uint8_t *base;
    uint8_t *pas_grid;
    uint8_t *lines;
    uint8_t *spr;
    int gx = 0, gy = 0, gw = 0, gh = 0;
    struct mask_rect rects[4];
    uint8_t orig_act_disp;
    uint8_t orig_disp;
    uint8_t orig_lines;
    struct stella_ccolor bar_col;
    struct stella_ccolor line_col;
    struct stella_ccolor rec_col;
    unsigned i, mask_cnt, rec_cnt;
    uint32_t sig;

    if (g_low_ready && !g_low_inited && !g_low_failed)
        low_mask_init_on_ui();

    slot = slot_find(act_grid, 1);
    ratio = g_mask_ratio;
    style = g_mask_style;
    if (ratio == A7R3_FRAME_MASK_OFF) {
        if (a7r3_aspect43_is_235_active()) {
            ratio = A7R3_FRAME_MASK_235_1;
            style = A7R3_FRAME_MASK_STYLE_SOLID;
        } else if (a7r3_aspect43_is_11_active()) {
            ratio = A7R3_FRAME_MASK_1_1;
            style = A7R3_FRAME_MASK_STYLE_SOLID;
        }
    }
    if (g_low_inited && !g_low_failed &&
        ratio != A7R3_FRAME_MASK_OFF && style == A7R3_FRAME_MASK_STYLE_SOLID) {
        low_handles_mask = 1;
        ratio = A7R3_FRAME_MASK_OFF;
    }
    want_rec = (g_rec_frame_en && g_rec_active) ? 1 : 0;

    base = (uint8_t *)act_grid;
    pas_grid = base + ACT_GRID_OFF_PAS_GRID;
    lines = pas_grid + PAS_GRID_OFF_LINES;
    spr = lines + GEN_LINES_OFF_SPRITE;

    if (!sony_will_run && slot &&
        slot->applied_ratio == ratio &&
        slot->applied_rec == want_rec &&
        (ratio == A7R3_FRAME_MASK_OFF || slot->applied_style == style) &&
        ((ratio == A7R3_FRAME_MASK_OFF && !want_rec) ||
         (*(const uint8_t *)(base + PAS_GRID_OFF_DISPSTATE) != 0u &&
          *(const uint8_t *)(pas_grid + PAS_GRID_OFF_DISPSTATE) != 0u))) {
        g_real_grid_update(act_grid);
        if (low_handles_mask)
            low_mask_sync_on_ui();
        return;
    }

    /* Restore Sony's baseline line count / visibility before Sony updates. */
    if (slot && (slot->applied_ratio != A7R3_FRAME_MASK_OFF || slot->applied_rec != 0)) {
        if (slot->base_lines > 0u)
            g_lines_set_num(lines, (unsigned)slot->base_lines);
        g_set_disp_state(pas_grid, (int)slot->base_disp);
        if (!slot->base_act_disp)
            g_set_disp_state(act_grid, 0);
    }

    g_real_grid_update(act_grid);

    if (!sony_will_run)
        g_grid_update_impl(act_grid);

    /* Capture Sony's exact LiveView viewport rect for the dedicated low-layer mask */
    if (*(const uint32_t *)(base + ACT_GRID_OFF_DISABLED) != 1u) {
        gx = f32_to_i32(*(const uint32_t *)(pas_grid + PAS_GRID_OFF_GX));
        gy = f32_to_i32(*(const uint32_t *)(pas_grid + PAS_GRID_OFF_GY));
        gw = f32_to_i32(*(const uint32_t *)(pas_grid + PAS_GRID_OFF_GW));
        gh = f32_to_i32(*(const uint32_t *)(pas_grid + PAS_GRID_OFF_GH));
        if (gw >= 160 && gh >= 120 && gw <= 640 && gh <= 480 &&
            gx >= 0 && gy >= 0 && gx + gw <= 640 && gy + gh <= 480) {
            if (gw * 9 >= gh * 16 - 32 && gw * 9 <= gh * 16 + 32) {
                g_lv_169_rect = (struct mask_rect){ gx, gy, gw, gh };
                a7r3_dsb();
                g_lv_169_valid = 1;
            } else if (gw * 3 >= gh * 4 - 32 && gw * 3 <= gh * 4 + 32) {
                g_lv_43_rect = (struct mask_rect){ gx, gy, gw, gh };
                a7r3_dsb();
                g_lv_43_valid = 1;
            } else if (gw * 2 >= gh * 3 - 32 && gw * 2 <= gh * 3 + 32) {
                g_lv_32_rect = (struct mask_rect){ gx, gy, gw, gh };
                a7r3_dsb();
                g_lv_32_valid = 1;
            }
        }
    }

    if (low_handles_mask)
        low_mask_sync_on_ui();

    if ((ratio == A7R3_FRAME_MASK_OFF && !want_rec) ||
        *(const uint32_t *)(base + ACT_GRID_OFF_DISABLED) == 1u) {
        if (slot) {
            slot->applied_ratio = A7R3_FRAME_MASK_OFF;
            slot->applied_style = style;
            slot->applied_rec = 0;
        }
        g_last_logged_sig = 0u;
        return;
    }

    if (ratio != A7R3_FRAME_MASK_OFF) {
        if (gw >= 160 && gh >= 120 && gw <= 640 && gh <= 480 &&
            gx >= 0 && gy >= 0 && gx + gw <= 640 && gy + gh <= 480 &&
            compute_mask_rects(ratio, gx, gy, gw, gh, rects)) {
            has_mask = 1;
        }
    }

    if (!has_mask && !want_rec) {
        if (slot) {
            slot->applied_ratio = A7R3_FRAME_MASK_OFF;
            slot->applied_rec = 0;
        }
        return;
    }

    orig_act_disp = *(const uint8_t *)(base + PAS_GRID_OFF_DISPSTATE);
    orig_disp = *(const uint8_t *)(pas_grid + PAS_GRID_OFF_DISPSTATE);
    orig_lines = orig_disp ? *(const uint8_t *)(lines + GEN_LINES_OFF_LINENUM) : 0u;
    if (orig_lines > 40u)
        orig_lines = 0u;

    if (slot) {
        slot->base_act_disp = orig_act_disp;
        slot->base_disp = orig_disp;
        slot->base_lines = orig_lines;
    }

    g_pas_grid_set_size(pas_grid, F32_640, F32_480);

    if (!has_mask)
        mask_cnt = 0u;
    else if (style == A7R3_FRAME_MASK_STYLE_SOLID || style == A7R3_FRAME_MASK_STYLE_LINE)
        mask_cnt = 2u;
    else
        mask_cnt = 4u;
    rec_cnt = want_rec ? 4u : 0u;

    g_lines_set_num(lines, (unsigned)orig_lines + mask_cnt + rec_cnt);

    if (has_mask) {
        if (style == A7R3_FRAME_MASK_STYLE_SOLID) {
            bar_col.r = 0u;
            bar_col.g = 0u;
            bar_col.b = 0u;
            bar_col.a = 255u;

            for (i = 0u; i < 2u; i++) {
                unsigned ridx = (unsigned)orig_lines + i;
                g_lines_draw(lines, ridx,
                             i32_to_f32(rects[i].x), i32_to_f32(rects[i].y),
                             i32_to_f32(rects[i].w), i32_to_f32(rects[i].h));
                g_sprite_set_color(spr, ridx, &bar_col);
            }
        } else if (style == A7R3_FRAME_MASK_STYLE_LINE) {
            line_col.r = 255u;
            line_col.g = 255u;
            line_col.b = 255u;
            line_col.a = 220u;

            for (i = 0u; i < 2u; i++) {
                unsigned ridx = (unsigned)orig_lines + i;
                const struct mask_rect *rc = &rects[2u + i];
                g_lines_draw(lines, ridx,
                             i32_to_f32(rc->x), i32_to_f32(rc->y),
                             i32_to_f32(rc->w), i32_to_f32(rc->h));
                g_sprite_set_color(spr, ridx, &line_col);
            }
        } else {
            bar_col.r = 0u;
            bar_col.g = 0u;
            bar_col.b = 0u;
            bar_col.a = 168u;

            line_col.r = 255u;
            line_col.g = 255u;
            line_col.b = 255u;
            line_col.a = 160u;

            for (i = 0u; i < 4u; i++) {
                unsigned ridx = (unsigned)orig_lines + i;
                g_lines_draw(lines, ridx,
                             i32_to_f32(rects[i].x), i32_to_f32(rects[i].y),
                             i32_to_f32(rects[i].w), i32_to_f32(rects[i].h));
                g_sprite_set_color(spr, ridx, (i < 2u) ? &bar_col : &line_col);
            }
        }
    }

    if (want_rec) {
        static const struct mask_rect rec_rects[4] = {
            { 0,                    0,                     640,           REC_BORDER_PX },
            { 0,                    480 - REC_BORDER_PX,   640,           REC_BORDER_PX },
            { 0,                    REC_BORDER_PX,         REC_BORDER_PX, 480 - REC_BORDER_PX * 2 },
            { 640 - REC_BORDER_PX,  REC_BORDER_PX,         REC_BORDER_PX, 480 - REC_BORDER_PX * 2 },
        };
        rec_col.r = 255u;
        rec_col.g = 24u;
        rec_col.b = 24u;
        rec_col.a = 176u;

        for (i = 0u; i < 4u; i++) {
            unsigned ridx = (unsigned)orig_lines + mask_cnt + i;
            g_lines_draw(lines, ridx,
                         i32_to_f32(rec_rects[i].x), i32_to_f32(rec_rects[i].y),
                         i32_to_f32(rec_rects[i].w), i32_to_f32(rec_rects[i].h));
            g_sprite_set_color(spr, ridx, &rec_col);
        }
    }

    if (!orig_disp)
        g_set_disp_state(pas_grid, 1);
    if (!orig_act_disp)
        g_set_disp_state(act_grid, 1);

    if (slot) {
        slot->applied_ratio = has_mask ? ratio : A7R3_FRAME_MASK_OFF;
        slot->applied_style = style;
        slot->applied_rec = want_rec;
    }

    sig = (((uint32_t)(has_mask ? ratio : A7R3_FRAME_MASK_OFF) & 0xfu) << 28) |
          (((uint32_t)(style & 0x7) | ((uint32_t)want_rec << 3)) << 24) |
          (((uint32_t)gw & 0xfffu) << 12) |
          ((uint32_t)gh & 0xfffu);
    if (sig != g_last_logged_sig) {
        g_last_logged_sig = sig;
        a7r3_log_hex("SDK_MASK_DRAW=", (unsigned long)sig);
    }
}

int a7r3_frame_mask_install(void)
{
    unsigned long vu2_base, obj_base;
    volatile unsigned long *vt_dtor1, *vt_dtor0, *vt_update;
    unsigned long orig_d1, orig_d0, orig_upd;
    int i;

    if (g_fm_installed)
        return 0;

    vu2_base = a7r3_mod_base("/viewUnified2.so");
    obj_base = a7r3_mod_base("/libObj.so");
    if (!vu2_base || !obj_base) {
        a7r3_log_str("SDK_MASK_NO_MOD\n");
        return -1;
    }

    vt_dtor1 = (volatile unsigned long *)(vu2_base + VU2_GRID_VT_DTOR1);
    vt_dtor0 = (volatile unsigned long *)(vu2_base + VU2_GRID_VT_DTOR0);
    vt_update = (volatile unsigned long *)(vu2_base + VU2_GRID_VT_UPDATE);

    if (!a7r3_pm_writable((const void *)vt_dtor1, 4u) ||
        !a7r3_pm_writable((const void *)vt_dtor0, 4u) ||
        !a7r3_pm_writable((const void *)vt_update, 4u)) {
        a7r3_log_str("SDK_MASK_BAD_SLOT\n");
        return -2;
    }

    orig_d1 = *vt_dtor1;
    orig_d0 = *vt_dtor0;
    orig_upd = *vt_update;

    if (orig_d1 != vu2_base + VU2_GRID_DTOR1_REAL ||
        orig_d0 != vu2_base + VU2_GRID_DTOR0_REAL ||
        orig_upd != vu2_base + VU2_GRID_UPDATE_REAL) {
        a7r3_log_hex("SDK_MASK_MISMATCH=", orig_upd - vu2_base);
        return -3;
    }

    for (i = 0; i < GRID_SLOTS; i++) {
        g_slots[i].w = NULL;
        g_slots[i].applied_ratio = A7R3_FRAME_MASK_OFF;
        g_slots[i].applied_style = A7R3_FRAME_MASK_STYLE_SEMI;
        g_slots[i].applied_rec = 0;
        g_slots[i].base_act_disp = 0u;
        g_slots[i].base_disp = 0u;
        g_slots[i].base_lines = 0u;
    }
    g_mask_ratio = A7R3_FRAME_MASK_OFF;
    g_mask_style = A7R3_FRAME_MASK_STYLE_SEMI;
    g_rec_frame_en = 0;
    g_rec_active = 0;
    g_rec_frame_ready = 0;
    g_m00b_ready = 0;
    g_last_m00b_st = -1;
    g_last_rec_poll_ms = 0u;
    g_last_logged_sig = 0u;
    g_is_movie_rec = NULL;
    g_plist_ctor = NULL;
    g_plist_dtor = NULL;
    g_get_model_info = NULL;
    g_plist_find = NULL;
    g_model_id_inst = NULL;
    g_get_movie_model = NULL;

    {
        const uint16_t *p_rec = (const uint16_t *)(vu2_base + (VU2_IS_MOVIE_REC_REAL & ~1UL));
        if (a7r3_pm_readable(p_rec, 8u) &&
            p_rec[0] == 0xb580u && p_rec[1] == 0x2216u && p_rec[3] == 0x2303u) {
            g_is_movie_rec = (is_movie_rec_fn)(vu2_base + VU2_IS_MOVIE_REC_REAL);
            g_rec_frame_ready = 1;
        }
    }

    {
        const uint32_t *p_ctor = (const uint32_t *)(vu2_base + VU2_PLT_PLIST_CTOR);
        const uint32_t *p_info = (const uint32_t *)(vu2_base + VU2_PLT_GET_MODEL_INFO);
        const uint32_t *p_dtor = (const uint32_t *)(vu2_base + VU2_PLT_PLIST_DTOR);
        const uint16_t *p_find = (const uint16_t *)(vu2_base + (VU2_PLIST_FIND & ~1UL));
        const uint32_t *p_inst = (const uint32_t *)(vu2_base + VU2_PLT_MODEL_ID_INST);
        const uint32_t *p_mod = (const uint32_t *)(vu2_base + VU2_PLT_GET_MOVIE_MODEL);

        if (a7r3_pm_readable(p_ctor, 4u) && *p_ctor == 0xe28fc607u &&
            a7r3_pm_readable(p_info, 4u) && *p_info == 0xe28fc607u &&
            a7r3_pm_readable(p_dtor, 4u) && *p_dtor == 0xe28fc607u &&
            a7r3_pm_readable(p_inst, 4u) && *p_inst == 0xe28fc607u &&
            a7r3_pm_readable(p_mod, 4u) && *p_mod == 0xe28fc607u &&
            a7r3_pm_readable(p_find, 6u) &&
            p_find[0] == 0xb580u && p_find[1] == 0x2201u && p_find[2] == 0xaf00u) {
            g_plist_ctor = (plist_ctor_fn)(vu2_base + VU2_PLT_PLIST_CTOR);
            g_get_model_info = (get_model_info_fn)(vu2_base + VU2_PLT_GET_MODEL_INFO);
            g_plist_dtor = (plist_dtor_fn)(vu2_base + VU2_PLT_PLIST_DTOR);
            g_plist_find = (plist_find_fn)(vu2_base + VU2_PLIST_FIND);
            g_model_id_inst = (model_id_inst_fn)(vu2_base + VU2_PLT_MODEL_ID_INST);
            g_get_movie_model = (get_movie_model_fn)(vu2_base + VU2_PLT_GET_MOVIE_MODEL);
            g_m00b_ready = 1;
        }
    }

    g_orig_dtor1 = orig_d1;
    g_orig_dtor0 = orig_d0;
    g_orig_update = orig_upd;

    g_real_dtor1 = (grid_dtor_fn)orig_d1;
    g_real_dtor0 = (grid_dtor_fn)orig_d0;
    g_real_grid_update = (grid_update_fn)orig_upd;
    g_grid_update_impl = (grid_update_fn)(vu2_base + VU2_GRID_UPDATE_IMPL);
    g_has_dirty_event = (grid_has_dirty_fn)(vu2_base + VU2_GRID_HAS_DIRTY);
    g_pas_grid_set_size = (pas_grid_set_size_fn)(vu2_base + VU2_PAS_GRID_SET_SIZE);

    g_get_event_id = (get_event_id_fn)(obj_base + OBJ_GET_EVENT_ID);
    g_set_disp_state = (set_disp_state_fn)(obj_base + OBJ_SET_DISP_STATE);
    g_lines_draw = (lines_draw_fn)(obj_base + OBJ_LINES_DRAW);
    g_lines_set_num = (lines_set_num_fn)(obj_base + OBJ_LINES_SET_NUM);
    g_sprite_set_color = (sprite_set_color_fn)(obj_base + OBJ_SPRITE_SET_COLOR);

    g_obj_base = obj_base;
    g_vu2_base = vu2_base;
    g_low_ready = 0;
    g_low_inited = 0;
    g_low_failed = 0;
    g_low_stop_req = 0;
    g_low_stopped = 0;
    g_low_shown = 0;
    g_low_cur_ratio = A7R3_FRAME_MASK_OFF;
    g_low_cur_ar = 0;
    g_low_last_raw_ar = 0;
    g_low_ar_bridge_until = 0u;
    g_low_ar_bridge_cb_seq = 0u;
    g_low_ar_last_sig = 0u;
    g_low_ar_log_cnt = 0u;
    g_lv_169_valid = 0;
    g_lv_43_valid = 0;
    g_lv_32_valid = 0;

    {
        const uint32_t *p_ws   = (const uint32_t *)(obj_base + (OBJ_WS_INSTANCE & ~1UL));
        const uint32_t *p_gfx  = (const uint32_t *)(obj_base + (OBJ_GFX_INSTANCE & ~1UL));
        const uint32_t *p_pnl  = (const uint32_t *)(obj_base + (OBJ_PANEL_CTOR & ~1UL));
        const uint32_t *p_mvb  = (const uint32_t *)(obj_base + (OBJ_LAYER_MOVE_BEFORE & ~1UL));
        const uint32_t *p_rtb  = (const uint32_t *)(obj_base + (OBJ_RTREE_INSERT_BEF & ~1UL));
        if (a7r3_pm_readable(p_ws, 4u)  && *p_ws  == 0x4a044b03u &&
            a7r3_pm_readable(p_gfx, 4u) && *p_gfx == 0x4a044b03u &&
            a7r3_pm_readable(p_pnl, 4u) && *p_pnl == 0x41f0e92du &&
            a7r3_pm_readable(p_mvb, 4u) && *p_mvb == 0x3008b580u &&
            a7r3_pm_readable(p_rtb, 4u) && *p_rtb == 0x47f0e92du) {
            g_ws_inst             = (ws_inst_fn)(obj_base + OBJ_WS_INSTANCE);
            g_gfx_inst            = (ws_inst_fn)(obj_base + OBJ_GFX_INSTANCE);
            g_gen_id              = (gen_id_fn)(obj_base + OBJ_GEN_ID);
            g_ws_create_layer     = (ws_layer_fn)(obj_base + OBJ_WS_CREATE_LAYER);
            g_ws_get_layer        = (ws_layer_fn)(obj_base + OBJ_WS_GET_LAYER);
            g_layer_set_active    = (layer_bool_fn)(obj_base + OBJ_LAYER_SET_ACTIVE);
            g_layer_set_clear     = (layer_bool_fn)(obj_base + OBJ_LAYER_SET_CLEAR);
            g_layer_move_before   = (node_before_fn)(obj_base + OBJ_LAYER_MOVE_BEFORE);
            g_gfx_move_before     = (node_before_fn)(obj_base + OBJ_GFX_MOVE_BEFORE);
            g_rtree_insert_before = (rtree_before_fn)(obj_base + OBJ_RTREE_INSERT_BEF);
            g_widget_ctor         = (wgt_ctor_fn)(obj_base + OBJ_WIDGET_CTOR);
            g_widget_set_layer    = (wgt_bind_fn)(obj_base + OBJ_WIDGET_SET_LAYER);
            g_widget_set_mode     = (wgt_bool_fn)(obj_base + OBJ_WIDGET_SET_MODE);
            g_widget_set_pos      = (wgt_pos_fn)(obj_base + OBJ_WIDGET_SET_POS);
            g_widget_set_anim     = (wgt_bool_fn)(obj_base + OBJ_WIDGET_SET_ANIM);
            g_widget_is_anim      = (wgt_query_fn)(obj_base + OBJ_WIDGET_IS_ANIM);
            g_panel_ctor          = (wgt_ctor_fn)(obj_base + OBJ_PANEL_CTOR);
            g_panel_set_size      = (panel_size_fn)(obj_base + OBJ_PANEL_SET_SIZE);
            g_panel_set_color     = (panel_color_fn)(obj_base + OBJ_PANEL_SET_COLOR);
            g_elem_set_visible    = (wgt_bool_fn)(obj_base + OBJ_ELEM_SET_VISIBLE);
            g_elem_is_visible     = (wgt_query_fn)(obj_base + OBJ_ELEM_IS_VISIBLE);
            g_low_ready = 1;
        }
    }

    a7r3_dsb();
    *vt_dtor1 = (unsigned long)(uintptr_t)&fm_grid_dtor1_hook;
    *vt_dtor0 = (unsigned long)(uintptr_t)&fm_grid_dtor0_hook;
    *vt_update = (unsigned long)(uintptr_t)&fm_grid_update_hook;
    a7r3_dsb();

    g_vt_dtor1 = vt_dtor1;
    g_vt_dtor0 = vt_dtor0;
    g_vt_update = vt_update;
    g_fm_installed = 1;

    a7r3_log_hex("SDK_MASK_INSTALLED=", 1UL);
    a7r3_log_hex("SDK_MASK_RATIO=", 0UL);
    a7r3_log_hex("SDK_MASK_STYLE=", 0UL);
    a7r3_log_hex("SDK_REC_FRAME_READY=", (unsigned long)g_rec_frame_ready);
    return 0;
}

void a7r3_frame_mask_remove(void)
{
    int i;

    if (!g_fm_installed)
        return;

    g_mask_ratio = A7R3_FRAME_MASK_OFF;
    g_mask_style = A7R3_FRAME_MASK_STYLE_SEMI;
    g_rec_frame_en = 0;
    g_rec_active = 0;
    g_low_stop_req = 1;
    a7r3_dsb();
    if (g_low_inited && !g_low_failed) {
        for (i = 0; i < 20 && !g_low_stopped; i++)
            a7r3_nanosleep_ms(10u);
    }
    g_low_ar_fb_on = 0;
    a7r3_fb_ar_mask_hide(1);
    a7r3_fb_ar_mask_pump();
    g_rec_frame_ready = 0;
    g_m00b_ready = 0;
    g_last_m00b_st = -1;
    g_is_movie_rec = NULL;
    g_plist_ctor = NULL;
    g_plist_dtor = NULL;
    g_get_model_info = NULL;
    g_plist_find = NULL;
    g_model_id_inst = NULL;
    g_get_movie_model = NULL;
    a7r3_dsb();

    if (g_vt_dtor1 && g_orig_dtor1)
        *g_vt_dtor1 = g_orig_dtor1;
    if (g_vt_dtor0 && g_orig_dtor0)
        *g_vt_dtor0 = g_orig_dtor0;
    if (g_vt_update && g_orig_update)
        *g_vt_update = g_orig_update;
    a7r3_dsb();
    a7r3_nanosleep_ms(50u);

    for (i = 0; i < GRID_SLOTS; i++) {
        g_slots[i].w = NULL;
        g_slots[i].applied_ratio = A7R3_FRAME_MASK_OFF;
        g_slots[i].applied_style = A7R3_FRAME_MASK_STYLE_SEMI;
        g_slots[i].applied_rec = 0;
        g_slots[i].base_act_disp = 0u;
        g_slots[i].base_disp = 0u;
        g_slots[i].base_lines = 0u;
    }

    g_vt_dtor1 = NULL;
    g_vt_dtor0 = NULL;
    g_vt_update = NULL;
    g_vu2_base = 0UL;
    g_fm_installed = 0;
    a7r3_log_hex("SDK_MASK_RESTORED=", 1UL);
}

void a7r3_frame_mask_set_ratio(int ratio)
{
    if (ratio < A7R3_FRAME_MASK_OFF)
        ratio = A7R3_FRAME_MASK_OFF;
    if (ratio > A7R3_FRAME_MASK_235_1)
        ratio = A7R3_FRAME_MASK_235_1;
    if (ratio == g_mask_ratio)
        return;
    g_mask_ratio = ratio;
    a7r3_dsb();
    a7r3_log_hex("SDK_MASK_RATIO=", (unsigned long)ratio);
}

int a7r3_frame_mask_get_ratio(void)
{
    return g_mask_ratio;
}

void a7r3_frame_mask_set_style(int style)
{
    if (style < A7R3_FRAME_MASK_STYLE_SEMI)
        style = A7R3_FRAME_MASK_STYLE_SEMI;
    if (style > A7R3_FRAME_MASK_STYLE_LINE)
        style = A7R3_FRAME_MASK_STYLE_LINE;
    if (style == g_mask_style)
        return;
    g_mask_style = style;
    a7r3_dsb();
    a7r3_log_hex("SDK_MASK_STYLE=", (unsigned long)style);
}

int a7r3_frame_mask_get_style(void)
{
    return g_mask_style;
}

int a7r3_frame_mask_rec_frame_is_ready(void)
{
    return g_rec_frame_ready;
}

void a7r3_frame_mask_set_rec_frame(int enable)
{
    int on = (enable && g_rec_frame_ready) ? 1 : 0;
    if (on == g_rec_frame_en)
        return;
    g_rec_frame_en = on;
    if (!on)
        g_rec_active = 0;
    a7r3_dsb();
    a7r3_log_hex("SDK_REC_FRAME_EN=", (unsigned long)on);
}

int a7r3_frame_mask_get_rec_frame(void)
{
    return g_rec_frame_en;
}

static int query_m00b_rec_state(void)
{
    uint32_t plist[8];
    void *inst;
    const char *model_id;
    int st = -1;
    int i;

    inst = g_model_id_inst();
    if (!inst)
        return -1;
    model_id = g_get_movie_model(inst);
    if (!model_id)
        return -1;

    for (i = 0; i < 8; i++)
        plist[i] = 0u;
    g_plist_ctor(plist, 0u);
    if (g_get_model_info(model_id, 0x01, plist, NULL)) {
        const void *item = g_plist_find(plist, 0x101u);
        if (item)
            st = *(const int *)((const uint8_t *)item + 0x10);
    }
    g_plist_dtor(plist);
    return st;
}

void a7r3_frame_mask_on_shutter(void)
{
    if (!g_fm_installed)
        return;
    if (a7r3_menu_touch_menu_open() || a7r3_menu_touch_wb_open() || a7r3_pb_focus_in_enlarge())
        return;
    if (a7r3_aspect43_is_235_active()) {
        a7r3_fb_ar_mask_set(0, 0, 640, 104, 0, 376, 640, 104);
        g_low_ar_fb_on = 1;
        a7r3_dsb();
        a7r3_fb_ar_mask_pump();
    } else if (a7r3_aspect43_is_11_active()) {
        a7r3_fb_ar_mask_set(0, 0, 80, 480, 560, 0, 80, 480);
        g_low_ar_fb_on = 1;
        a7r3_dsb();
        a7r3_fb_ar_mask_pump();
    }
}

void a7r3_frame_mask_tick(void)
{
    unsigned now;
    int inh, rec;

    if (!g_fm_installed)
        return;

    /* Worker-thread 0-ms Auto Review black-bar safety pump:
     * Even if Sony pauses Stella's UI thread (low_mask_on_animate) during shutter
     * exposure / AfterView / Auto Review startup, arm & pump the transparent-only
     * VDF black-bar fill immediately from the 20ms worker loop. */
    now = a7r3_now_ms();
    {
        unsigned cap_ms = a7r3_pb_focus_still_cap_ms();
        int raw_ar = low_mask_in_auto_review();
        int in_pb = a7r3_pb_focus_in_playback();
        int pre_ar = (cap_ms != 0u && (unsigned)(now - cap_ms) < 2500u) ? 1 : 0;
        int want_ar = (raw_ar || pre_ar) &&
                      !a7r3_menu_touch_menu_open() &&
                      !a7r3_menu_touch_wb_open() &&
                      !a7r3_pb_focus_in_enlarge() &&
                      !(in_pb && a7r3_pb_focus_disp_mode() == 2);
        if (want_ar) {
            if (a7r3_aspect43_is_235_active()) {
                a7r3_fb_ar_mask_set(0, 0, 640, 104, 0, 376, 640, 104);
                g_low_ar_fb_on = 1;
                a7r3_fb_ar_mask_pump();
            } else if (a7r3_aspect43_is_11_active()) {
                a7r3_fb_ar_mask_set(0, 0, 80, 480, 560, 0, 80, 480);
                g_low_ar_fb_on = 1;
                a7r3_fb_ar_mask_pump();
            }
        } else if (g_low_ar_fb_on && !g_low_ar_bridge_until &&
                   !g_low_pb_bridge_until && !g_low_pb_settle_until) {
            int clear_fb = !a7r3_pb_focus_is_liveview();
            g_low_ar_fb_on = 0;
            g_low_need_dirty = 1;
            a7r3_dsb();
            a7r3_fb_ar_mask_hide(clear_fb);
            if (clear_fb)
                a7r3_fb_ar_mask_pump();
        }
    }

    if (!g_rec_frame_ready || !g_is_movie_rec)
        return;
    if (!g_rec_frame_en) {
        g_last_m00b_st = -1;
        if (g_rec_active) {
            g_rec_active = 0;
            a7r3_dsb();
        }
        return;
    }

    if ((unsigned)(now - g_last_rec_poll_ms) < REC_POLL_INTERVAL_MS)
        return;
    g_last_rec_poll_ms = now;

    inh = g_is_movie_rec(NULL, NULL) ? 1 : 0;
    if (!inh) {
        rec = 0;
        g_last_m00b_st = -1;
    } else if (g_m00b_ready) {
        int st = query_m00b_rec_state();
        if (st != g_last_m00b_st) {
            g_last_m00b_st = st;
            a7r3_log_hex("SDK_REC_M00B=", (unsigned long)(st & 0xff));
        }
        rec = (st == 1 || st == 2) ? 1 : 0;
    } else {
        rec = 1;
    }

    if (rec != g_rec_active) {
        g_rec_active = rec;
        a7r3_dsb();
        a7r3_log_hex("SDK_REC_ACTIVE=", (unsigned long)rec);
    }
}
