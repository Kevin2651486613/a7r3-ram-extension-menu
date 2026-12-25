#include "a7r3_aspect43.h"
#include "a7r3_sys.h"
#include "../kmod/a7r3_fl4_abi.h"
#include "../kmod/a7r3_aspect43_data.h"

/* Verified A7R3 v3.10 libbackup.so & GOT / data offsets */
#define LIBBKP_READ_REAL             0x00001205UL /* Thumb */
#define LIBBKP_READ_4B_REAL          0x00001235UL /* Thumb */

#define LIBBIZFW_BACKUP_READ_GOT     0x00054224UL
#define LIBBIZFW_CANVAS_VALID_FLAG   0x000554a1UL /* CanvasSizeAcsr::m_canvasSizeBackupTblValidE */
#define LIBBIZFW_CANVAS_CREATE_REAL  0x00033511UL /* CanvasSizeAcsr::CreateCanvasSizeTable() (Thumb) */
#define LIBBIZFW_CANVAS_RESET_REAL   0x00033811UL /* CanvasSizeAcsr::ResetCanvasSizeTable_Debug() (Thumb) */

#define LIBMPRCTRL_BACKUP_READ_GOT   0x0004304cUL
#define LIBMPRCTRL_BACKUP_READ4B_GOT 0x00043598UL
#define LIBMPRCTRL_ZDA_PV_GOT        0x0004348cUL /* _ZdaPv@GLIBCXX_3.4 */
#define LIBMPRCTRL_STILLMGR_PTR      0x00045a88UL /* MprCtrl::mp_stillMgr */
#define LIBMPRCTRL_STILLDATA_GUARD   0x00045c68UL /* static StillDataTable init guard */
#define LIBMPRCTRL_GET_BK_SIZE_REAL  0x0001b0f1UL /* MprCtrlStillMgr::GetBackupStillSize() (Thumb) */
#define LIBMPRCTRL_CREATE_DATA_REAL  0x0001c16dUL /* MprCtrlStillMgr::CreateStillData() (Thumb) */
#define STILLDATA_SUBARR_COUNT       21u
#define STILLDATA_OLD_PTR_CAP        768u

#define LIBOBJ_BACKUP_READ_GOT       0x0121c0c0UL
#define LIBOBJ_BACKUP_READ4B_GOT     0x0121c158UL

/* Verified A7R3 v3.10 CautionConfig.so offsets */
#define CC_GETSUB_REAL               0x00673997UL /* _ZN18CmnViewSettingNode10getSubNodeEPPPS_Ri (Thumb) */
#define CC_ASPECT_VTABLE_GETSUB_SLOT 0x00905300UL /* _ZTV37CmnViewSettingNodeStlImageAspectRatio + 0xf8 */
#define CC_ASPECT_ROOT_OFF           0x00a5cac0UL /* cmnViewSettingNodeRootStlImageAspectRatio */
#define CC_ASPECT_ROOT_PROPS_OFF     0x00a101f0UL
#define CC_ASPECT_3_2_PROPS_OFF      0x009d09c8UL
#define CC_ASPECT_16_9_PROPS_OFF     0x00a39170UL
#define CC_ASPECT_4_3_PROPS_OFF      0x00a1fae8UL

#define CC_SIZE_VTABLE_GETSUB_SLOT   0x0093f198UL /* _ZTV32CmnViewSettingNodeStillImageSize + 0xf8 */
#define CC_SIZE_ROOT_OFF             0x00a5b414UL /* cmnViewSettingNodeRootStillImageSize */
#define CC_SIZE_ROOT_PROPS_OFF       0x009d4cf0UL
#define CC_SIZE_L_38M_PROPS_OFF      0x00a483f0UL /* FF L 4:3 */
#define CC_SIZE_M_16M_PROPS_OFF      0x00a0ff78UL /* FF M 4:3 */
#define CC_SIZE_S_9_4M_PROPS_OFF     0x009f2328UL /* FF S 4:3 */
#define CC_SIZE_L_16M_PROPS_OFF      0x009b7dc8UL /* APSC L 4:3 */
#define CC_SIZE_M_9M_PROPS_OFF       0x00a18ab0UL /* APSC M 4:3 (Size_APSC_M_9M, val=0x3c) */
#define CC_SIZE_S_4_0M_PROPS_OFF     0x00a4d280UL /* APSC S 4:3 */

/* Verified A7R3 v3.10 viewUnified2.so StillImageSize (proc_id=0) Element vtable */
#define VU2_SIZE_ELEM_VT_GETVAL_SLOT  0x00890c54UL /* 0x890c40 + 0x14 */
#define VU2_SIZE_ELEM_VT_GRAYVAL_SLOT 0x00890c80UL /* 0x890c40 + 0x40 */
#define VU2_SIZE_ELEM_VT_DISVAL_SLOT  0x00890c8cUL /* 0x890c40 + 0x4c */
#define VU2_SIZE_ELEM_GETVAL_REAL     0x0044bc1dUL /* Thumb */
#define VU2_SIZE_ELEM_GRAYVAL_REAL    0x0044b4f1UL /* Thumb */
#define VU2_SIZE_ELEM_DISVAL_REAL     0x0044bcb9UL /* Thumb */
#define VU2_SIZE_ELEM_ISGRAY_REAL     0x0044b1a7UL /* Thumb */
#define VU2_SIZE_ELEM_ISGRAY_HLP_REAL 0x0044b099UL /* Thumb */
#define VU2_SIZE_ELEM_GET_ASPECT_REAL 0x0044b275UL /* Thumb */
#define VU2_SIZE_ELEM_GET_APSC_REAL   0x0044b2f9UL /* Thumb */
#define VU2_PS_CTOR_PLT               0x001584e8UL /* ARM PLT */
#define VU2_GET_APP_PLT               0x001545c0UL /* ARM PLT */
#define VU2_GET_MODEL_PLT             0x0015a4bcUL /* ARM PLT */
#define VU2_GET_PARAM_PLT             0x001592a8UL /* ARM PLT */
#define VU2_PS_FIND_REAL              0x0015ca35UL /* Thumb */
#define VU2_PARAM_GETINT_REAL         0x0015ca2dUL /* Thumb */
#define VU2_PS_DTOR_PLT               0x00157df4UL /* ARM PLT */
#define VU2_NEW_PLT                   0x00153a50UL /* ARM PLT (_Znwj) */
#define VU2_PRMLONG_CTOR_REAL         0x0015c9edUL /* Thumb */
#define VU2_PS_ADD_PLT                0x00157aa4UL /* ARM PLT (ParamList::add) */
#define VU2_REQ_EXEC_PLT              0x00155da0UL /* ARM PLT (requestModelExecute) */
#define VU2_MODEL_STILL_STR           0x0062c7eeUL /* "@M00B" */

#define ASPECT_PATCH_MAX             16u
#define SIZE_PATCH_MAX               16u
#define SIZE_EXTRA_CNT               6u
#define GOT_HOOK_COUNT               5u

/* Exact 40-byte A7R3 CmnViewSettingNode layout */
struct aspect43_cmn_node {
    unsigned vptr;
    void **children;
    int count;
    const void *properties;
    void *parent;
    int depth;
    int selected;
    int selectable;
    int physical;
    unsigned state;
};

struct aspect43_slot {
    struct aspect43_cmn_node *node;
    void **orig_children;
    int orig_count;
    void *children3[3];
    struct aspect43_cmn_node node43;
};

struct size43_slot {
    struct aspect43_cmn_node *node;
    void **orig_children;
    int orig_count;
    void *children18[12u + SIZE_EXTRA_CNT];
    struct aspect43_cmn_node extra[SIZE_EXTRA_CNT];
};

typedef int (*backup_read_fn)(uint32_t id, void *out_buf);
typedef uint32_t (*backup_read_4b_fn)(uint32_t id);
typedef int (*cmn_getsub_fn)(struct aspect43_cmn_node *self, void ***out_children, int *out_count);
typedef int (*size_elem_getval_fn)(void *elem, int *out_val);
typedef int (*size_elem_qval_fn)(void *elem, int val);
typedef int (*size_elem_query_fn)(void *elem);
typedef int (*size_elem_isgray_hlp_fn)(void *elem, int *out_reason);
typedef void (*vu2_ps_ctor_fn)(void *ps, int n);
typedef void *(*vu2_get_app_fn)(void);
typedef void *(*vu2_get_model_fn)(void *app);
typedef int (*vu2_get_param_fn)(void *model, int id, void *ps, int flag);
typedef void *(*vu2_ps_find_fn)(void *ps, int key);
typedef int (*vu2_param_getint_fn)(void *param);
typedef void (*vu2_ps_dtor_fn)(void *ps);
typedef void *(*vu2_new_fn)(unsigned int sz);
typedef void *(*vu2_prmlong_ctor_fn)(void *self, unsigned long val);
typedef void (*vu2_ps_add_fn)(void *ps, unsigned long key, void *param);
typedef void (*vu2_req_exec_fn)(const char *model_id, unsigned long cmd, void *ps);

typedef void (*biz_reset_fn)(void);
typedef int (*biz_create_fn)(void);
typedef int (*mpr_get_bk_size_fn)(void *still_mgr);
typedef void (*mpr_create_data_fn)(void *still_mgr);
typedef void (*mpr_zda_pv_fn)(void *ptr);

static int g_aspect43_installed;
static int g_aspect43_ready;
static volatile int g_aspect43_enabled;
static int g_aspect43_boot_state;
static volatile unsigned long g_bk_hits;

static unsigned long g_cc_base;
static unsigned long g_bizfw_base;
static unsigned long g_mprctrl_base;
static void *g_saved_menu_root;
static void *g_still_old_ptrs[STILLDATA_OLD_PTR_CAP];

static backup_read_fn g_real_backup_read;
static backup_read_4b_fn g_real_backup_read_4b;
static volatile unsigned long *g_got_slots[GOT_HOOK_COUNT];
static unsigned long g_got_orig[GOT_HOOK_COUNT];

static volatile unsigned long *g_aspect_vt_slot;
static unsigned long g_orig_aspect_getsub;
static cmn_getsub_fn g_real_aspect_getsub;

static volatile unsigned long *g_size_vt_slot;
static unsigned long g_orig_size_getsub;
static cmn_getsub_fn g_real_size_getsub;

static volatile unsigned long *g_size_elem_getval_slot;
static unsigned long g_orig_size_elem_getval;
static size_elem_getval_fn g_real_size_elem_getval;

static volatile unsigned long *g_size_elem_grayval_slot;
static unsigned long g_orig_size_elem_grayval;
static size_elem_qval_fn g_real_size_elem_grayval;

static volatile unsigned long *g_size_elem_disval_slot;
static unsigned long g_orig_size_elem_disval;
static size_elem_qval_fn g_real_size_elem_disval;

static size_elem_query_fn g_size_is_grayout;
static size_elem_isgray_hlp_fn g_size_is_grayout_hlp;
static size_elem_query_fn g_size_get_aspect;
static size_elem_query_fn g_size_get_apsc;
static vu2_ps_ctor_fn g_vu2_ps_ctor;
static vu2_get_app_fn g_vu2_get_app;
static vu2_get_model_fn g_vu2_get_model;
static vu2_get_param_fn g_vu2_get_param;
static vu2_ps_find_fn g_vu2_ps_find;
static vu2_param_getint_fn g_vu2_param_get_int;
static vu2_ps_dtor_fn g_vu2_ps_dtor;
static vu2_new_fn g_vu2_new;
static vu2_prmlong_ctor_fn g_vu2_prmlong_ctor;
static vu2_ps_add_fn g_vu2_ps_add;
static vu2_req_exec_fn g_vu2_req_exec;
static const char *g_vu2_still_model_str;

static volatile unsigned g_node_lock;
static struct aspect43_slot g_aspect_slots[ASPECT_PATCH_MAX];
static unsigned g_aspect_slot_cnt;
static struct size43_slot g_size_slots[SIZE_PATCH_MAX];
static unsigned g_size_slot_cnt;

static long aspect43_kcmd(unsigned cmd)
{
    return a7r3_sys3(A7R3_SYS_WRITE, (long)A7R3_LUT_FD_ASPECT43, 0L, (long)cmd);
}

static void node_lock_acquire(void)
{
    while (__sync_lock_test_and_set(&g_node_lock, 1u) != 0u)
        ;
}

static void node_lock_release(void)
{
    __sync_lock_release(&g_node_lock);
}

static void refresh_canvas_size_table(void)
{
    volatile unsigned char *valid;
    biz_reset_fn reset_fn;
    biz_create_fn create_fn;
    int rc;

    if (!g_bizfw_base)
        return;
    valid = (volatile unsigned char *)(g_bizfw_base + LIBBIZFW_CANVAS_VALID_FLAG);
    if (!a7r3_pm_writable((const void *)valid, 1u))
        return;

    /* ResetCanvasSizeTable_Debug() clears m_canvasSizeBackupTblValid first so
     * concurrent GetCanvasSize() calls return FALSE instead of reading freed rows,
     * then CreateCanvasSizeTable() rebuilds all 13 rows via hooked Backup_read
     * and sets m_canvasSizeBackupTblValid back to 1. */
    reset_fn  = (biz_reset_fn)(uintptr_t)(g_bizfw_base + LIBBIZFW_CANVAS_RESET_REAL);
    create_fn = (biz_create_fn)(uintptr_t)(g_bizfw_base + LIBBIZFW_CANVAS_CREATE_REAL);
    reset_fn();
    a7r3_dsb();
    rc = create_fn();
    a7r3_dsb();
    a7r3_log_hex("SDK_ASPECT43_CANVAS=",
                 ((unsigned long)(rc & 0xff) << 8) | (unsigned long)(*valid));
}

static void refresh_mprctrl_still_mgr(void)
{
    static const struct {
        unsigned long addr;
        unsigned int count;
    } subarrs[STILLDATA_SUBARR_COUNT] = {
        { 0x00044038UL,  60u }, { 0x00044218UL, 120u }, { 0x000439b0UL,  10u },
        { 0x00044a70UL,  24u }, { 0x00044d10UL,   9u }, { 0x00044d58UL,   9u },
        { 0x00043c30UL,  45u }, { 0x000449e0UL,  12u }, { 0x00044a58UL,   3u },
        { 0x00044a40UL,   3u }, { 0x000437d0UL,  60u }, { 0x00043a50UL,  60u },
        { 0x000445d8UL, 120u }, { 0x00043a00UL,  10u }, { 0x00043f78UL,  24u },
        { 0x00044c98UL,   9u }, { 0x00044998UL,   9u }, { 0x00044b30UL,  45u },
        { 0x00044cf8UL,   3u }, { 0x00044ce0UL,   3u }, { 0x00043d98UL,  60u },
    };
    volatile unsigned long *mgr_slot;
    volatile uint32_t *guard;
    void *still_mgr;
    mpr_get_bk_size_fn get_bk_size;
    mpr_create_data_fn create_data;
    mpr_zda_pv_fn zda_pv;
    unsigned int old_cnt = 0u;
    unsigned int i, j;
    int rc_sz;

    if (!g_mprctrl_base)
        return;

    mgr_slot = (volatile unsigned long *)(g_mprctrl_base + LIBMPRCTRL_STILLMGR_PTR);
    if (!a7r3_pm_readable((const void *)mgr_slot, 4u))
        return;
    still_mgr = (void *)(uintptr_t)(*mgr_slot);
    if (!still_mgr || !a7r3_pm_readable(still_mgr, 0x10u))
        return;

    guard = (volatile uint32_t *)(g_mprctrl_base + LIBMPRCTRL_STILLDATA_GUARD);
    if (!a7r3_pm_readable((const void *)guard, 4u) || ((*guard & 1u) == 0u)) {
        a7r3_log_hex("SDK_ASPECT43_STILLMGR=", 0xdead0001UL);
        return;
    }

    zda_pv = (mpr_zda_pv_fn)(uintptr_t)(*(volatile unsigned long *)(g_mprctrl_base + LIBMPRCTRL_ZDA_PV_GOT));
    for (i = 0u; i < STILLDATA_SUBARR_COUNT; i++) {
        volatile unsigned long *arr = (volatile unsigned long *)(g_mprctrl_base + subarrs[i].addr);
        if (!a7r3_pm_readable((const void *)arr, (size_t)subarrs[i].count * 8u)) {
            a7r3_log_hex("SDK_ASPECT43_STILLMGR=", 0xdead0002UL);
            return;
        }
        for (j = 0u; j < subarrs[i].count && old_cnt < STILLDATA_OLD_PTR_CAP; j++)
            g_still_old_ptrs[old_cnt++] = (void *)(uintptr_t)arr[j * 2u + 1u];
    }

    get_bk_size = (mpr_get_bk_size_fn)(uintptr_t)(g_mprctrl_base + LIBMPRCTRL_GET_BK_SIZE_REAL);
    create_data = (mpr_create_data_fn)(uintptr_t)(g_mprctrl_base + LIBMPRCTRL_CREATE_DATA_REAL);
    rc_sz = get_bk_size(still_mgr);
    a7r3_dsb();
    create_data(still_mgr);
    a7r3_dsb();

    /* Free replaced sub-array entries after a brief grace window so concurrent
     * readers never observe dangling pointers. */
    if (zda_pv) {
        unsigned int cur_idx = 0u;
        a7r3_nanosleep_ms(2u);
        for (i = 0u; i < STILLDATA_SUBARR_COUNT; i++) {
            volatile unsigned long *arr = (volatile unsigned long *)(g_mprctrl_base + subarrs[i].addr);
            for (j = 0u; j < subarrs[i].count && cur_idx < old_cnt; j++, cur_idx++) {
                void *old_p = g_still_old_ptrs[cur_idx];
                void *new_p = (void *)(uintptr_t)arr[j * 2u + 1u];
                g_still_old_ptrs[cur_idx] = NULL;
                if (old_p && old_p != new_p)
                    zda_pv(old_p);
            }
        }
    }

    a7r3_log_hex("SDK_ASPECT43_STILLMGR=",
                 0x10000UL | (unsigned long)(rc_sz >= 0 ? 1u : 0u) |
                 ((unsigned long)(old_cnt & 0xfffu) << 4));
}

static int get_current_aspect_vu2(void)
{
    uint32_t ps[16];
    void *app, *model, *param;
    int aspect = -1;
    int i;

    if (!g_vu2_ps_ctor || !g_vu2_get_app || !g_vu2_get_model ||
        !g_vu2_get_param || !g_vu2_ps_find || !g_vu2_param_get_int || !g_vu2_ps_dtor)
        return -1;

    for (i = 0; i < 16; i++)
        ps[i] = 0u;
    g_vu2_ps_ctor(ps, 0);
    app = g_vu2_get_app();
    model = app ? g_vu2_get_model(app) : NULL;
    if (model && g_vu2_get_param(model, 0x16, ps, 0) != 0) {
        param = g_vu2_ps_find(ps, 0x156);
        if (param)
            aspect = g_vu2_param_get_int(param);
    }
    g_vu2_ps_dtor(ps);
    return aspect;
}

static void revert_aspect_to_3_2(void)
{
    void *app, *model, *ps, *p_asp;
    int cur, after, i;

    cur = get_current_aspect_vu2();
    a7r3_log_hex("SDK_ASPECT43_CUR_ASP=", (unsigned long)(cur & 0xff));
    if (cur != 0)
        return; /* Not 4:3 */

    if (!g_vu2_new || !g_vu2_ps_ctor || !g_vu2_prmlong_ctor ||
        !g_vu2_ps_add || !g_vu2_req_exec || !g_vu2_get_app || !g_vu2_get_model) {
        a7r3_log_hex("SDK_ASPECT43_REVERT=", 0xdead0001UL);
        return;
    }

    app = g_vu2_get_app();
    model = app ? g_vu2_get_model(app) : NULL;
    if (!model)
        model = (void *)(uintptr_t)g_vu2_still_model_str;
    if (!model) {
        a7r3_log_hex("SDK_ASPECT43_REVERT=", 0xdead0002UL);
        return;
    }

    ps = g_vu2_new(0x14u);
    if (!ps) {
        a7r3_log_hex("SDK_ASPECT43_REVERT=", 0xdead0003UL);
        return;
    }
    g_vu2_ps_ctor(ps, 0);
    p_asp = g_vu2_new(0x14u);
    if (!p_asp) {
        if (g_vu2_ps_dtor)
            g_vu2_ps_dtor(ps);
        a7r3_log_hex("SDK_ASPECT43_REVERT=", 0xdead0004UL);
        return;
    }
    /* Exact Sony viewUnified2 CmnViewProcessDataElementCustomImageAspectRatio
     * setter (0x4499f4..0x449a6a):
     *   cmd=0x0f, key=0x14e (PARAMID_DATA_STILL_FORMAT_ASPECT),
     *   enum: 0=4:3, 1=3:2, 2=16:9, 3=1:1. */
    g_vu2_prmlong_ctor(p_asp, 1UL); /* 1 = 3:2 */
    g_vu2_ps_add(ps, 0x14eUL, p_asp);
    g_vu2_req_exec((const char *)model, 0x0fUL, ps);

    after = cur;
    for (i = 0; i < 12; i++) {
        a7r3_nanosleep_ms(25u);
        after = get_current_aspect_vu2();
        if (after != 0)
            break;
    }
    a7r3_log_hex("SDK_ASPECT43_REVERT=",
                 ((unsigned long)(cur & 0xff) << 8) | (unsigned long)(after & 0xff));
}

__attribute__((noinline))
static int aspect43_backup_read_hook(uint32_t id, void *out_buf)
{
    unsigned int len = 0u;

    if (g_aspect43_enabled && out_buf &&
        a7r3_aspect43_lookup(id, out_buf, &len)) {
        g_bk_hits++;
        return (int)len;
    }
    return g_real_backup_read ? g_real_backup_read(id, out_buf) : -1;
}

__attribute__((noinline))
static uint32_t aspect43_backup_read_4b_hook(uint32_t id)
{
    uint32_t val = 0u;

    if (g_aspect43_enabled && a7r3_aspect43_lookup_u32(id, &val)) {
        g_bk_hits++;
        return val;
    }
    return g_real_backup_read_4b ? g_real_backup_read_4b(id) : 0u;
}

static void aspect_upgrade_node(struct aspect43_cmn_node *node)
{
    const void *root_props;
    const struct aspect43_cmn_node *c0;
    const struct aspect43_cmn_node *c1;
    struct aspect43_slot *slot;
    unsigned i;

    if (!g_aspect43_enabled || !g_cc_base || !node ||
        !a7r3_pm_writable(node, sizeof(*node)))
        return;

    root_props = (const void *)(g_cc_base + CC_ASPECT_ROOT_PROPS_OFF);
    if (node->properties != root_props || node->count != 2 || !node->children ||
        !a7r3_pm_readable(node->children, 2u * sizeof(void *)))
        return;

    c0 = (const struct aspect43_cmn_node *)node->children[0];
    c1 = (const struct aspect43_cmn_node *)node->children[1];
    if (!c0 || !c1 ||
        !a7r3_pm_readable(c0, sizeof(*c0)) ||
        !a7r3_pm_readable(c1, sizeof(*c1)))
        return;

    if (c0->properties != (const void *)(g_cc_base + CC_ASPECT_3_2_PROPS_OFF) ||
        c1->properties != (const void *)(g_cc_base + CC_ASPECT_16_9_PROPS_OFF))
        return;

    node_lock_acquire();
    for (i = 0u; i < g_aspect_slot_cnt; i++) {
        if (g_aspect_slots[i].node == node)
            break;
    }
    if (g_aspect43_enabled && node->count == 2 &&
        i == g_aspect_slot_cnt && g_aspect_slot_cnt < ASPECT_PATCH_MAX) {
        int child_depth = (c0->depth > 0) ? c0->depth : (node->depth + 1);
        slot = &g_aspect_slots[g_aspect_slot_cnt++];
        slot->node = node;
        slot->orig_children = node->children;
        slot->orig_count = node->count;

        slot->node43.vptr = c0->vptr;
        slot->node43.children = NULL;
        slot->node43.count = 0;
        slot->node43.properties = (const void *)(g_cc_base + CC_ASPECT_4_3_PROPS_OFF);
        slot->node43.parent = node;
        slot->node43.depth = child_depth;
        slot->node43.selected = -1;
        slot->node43.selectable = 3;
        slot->node43.physical = 3;
        slot->node43.state = 1u;

        /* Only 3:2, 16:9, 4:3 (NO 1:1 to avoid RTOS IDT idt_aspect==4 crash). */
        slot->children3[0] = (void *)c0;
        slot->children3[1] = (void *)c1;
        slot->children3[2] = &slot->node43;

        a7r3_dsb();
        node->children = slot->children3;
        a7r3_dsb();
        node->count = 3;
        a7r3_dsb();
    }
    node_lock_release();
}

static void size_upgrade_node(struct aspect43_cmn_node *node)
{
    static const unsigned long size43_props_offs[SIZE_EXTRA_CNT] = {
        CC_SIZE_L_38M_PROPS_OFF,
        CC_SIZE_M_16M_PROPS_OFF,
        CC_SIZE_S_9_4M_PROPS_OFF,
        CC_SIZE_L_16M_PROPS_OFF,
        CC_SIZE_M_9M_PROPS_OFF,
        CC_SIZE_S_4_0M_PROPS_OFF,
    };
    const void *root_props;
    const struct aspect43_cmn_node *c0;
    struct size43_slot *slot;
    unsigned i, k;

    if (!g_aspect43_enabled || !g_cc_base || !node ||
        !a7r3_pm_writable(node, sizeof(*node)))
        return;

    root_props = (const void *)(g_cc_base + CC_SIZE_ROOT_PROPS_OFF);
    if (node->properties != root_props || node->count != 12 || !node->children ||
        !a7r3_pm_readable(node->children, 12u * sizeof(void *)))
        return;

    c0 = (const struct aspect43_cmn_node *)node->children[0];
    if (!c0 || !a7r3_pm_readable(c0, sizeof(*c0)))
        return;

    node_lock_acquire();
    for (i = 0u; i < g_size_slot_cnt; i++) {
        if (g_size_slots[i].node == node)
            break;
    }
    if (g_aspect43_enabled && node->count == 12 &&
        i == g_size_slot_cnt && g_size_slot_cnt < SIZE_PATCH_MAX) {
        int child_depth = (c0->depth > 0) ? c0->depth : (node->depth + 1);
        slot = &g_size_slots[g_size_slot_cnt++];
        slot->node = node;
        slot->orig_children = node->children;
        slot->orig_count = node->count;

        for (k = 0u; k < 12u; k++)
            slot->children18[k] = node->children[k];

        for (k = 0u; k < SIZE_EXTRA_CNT; k++) {
            struct aspect43_cmn_node *dst = &slot->extra[k];
            dst->vptr = c0->vptr;
            dst->children = NULL;
            dst->count = 0;
            dst->properties = (const void *)(g_cc_base + size43_props_offs[k]);
            dst->parent = node;
            dst->depth = child_depth;
            dst->selected = -1;
            dst->selectable = (c0->selectable > 0) ? (12 + 1 + (int)k) : c0->selectable;
            dst->physical = (c0->physical > 0) ? (12 + 1 + (int)k) : c0->physical;
            dst->state = c0->state ? c0->state : 1u;
            slot->children18[12u + k] = dst;
        }

        a7r3_dsb();
        node->children = slot->children18;
        a7r3_dsb();
        node->count = (int)(12u + SIZE_EXTRA_CNT);
        a7r3_dsb();
    }
    node_lock_release();
}

__attribute__((noinline))
static int size_elem_is_disable_val_hook(void *elem, int val)
{
    if (g_aspect43_enabled && g_size_get_aspect && g_size_get_apsc &&
        g_size_get_aspect(elem) == 0) {
        int apsc = g_size_get_apsc(elem);
        if (apsc == 0)
            return (val == 0x5b || val == 0x5d || val == 0x5e) ? 0 : 1;
        if (apsc == 1)
            return (val == 0x09 || val == 0x3c || val == 0x67) ? 0 : 1;
        return 1;
    }
    return g_real_size_elem_disval(elem, val);
}

__attribute__((noinline))
static int size_elem_is_grayout_val_hook(void *elem, int val)
{
    if (g_aspect43_enabled && g_size_get_aspect &&
        g_size_get_aspect(elem) == 0) {
        if (g_size_is_grayout && g_size_is_grayout(elem))
            return 1;
        return size_elem_is_disable_val_hook(elem, val);
    }
    return g_real_size_elem_grayval(elem, val);
}

__attribute__((noinline))
static int size_elem_get_value_hook(void *elem, int *out_val)
{
    if (!g_aspect43_enabled || !g_size_get_aspect || !g_size_get_apsc ||
        g_size_get_aspect(elem) != 0) {
        return g_real_size_elem_getval(elem, out_val);
    }
    if (!out_val)
        return 0;

    if (g_size_is_grayout_hlp) {
        int gr_reason = 3;
        if (g_size_is_grayout_hlp(elem, &gr_reason) && gr_reason == 0) {
            *out_val = 0x69;
            return 1;
        }
    }

    {
        uint32_t ps[16];
        void *app, *model, *param;
        int lms = -1;
        int i;

        for (i = 0; i < 16; i++)
            ps[i] = 0u;
        g_vu2_ps_ctor(ps, 0);
        app = g_vu2_get_app();
        model = app ? g_vu2_get_model(app) : NULL;
        if (model && g_vu2_get_param(model, 0x16, ps, 0) != 0) {
            param = g_vu2_ps_find(ps, 0x155);
            if (param)
                lms = g_vu2_param_get_int(param);
        }
        g_vu2_ps_dtor(ps);

        if (lms < 0 || lms > 2)
            return 0;

        {
            static const int ff_vals[3]   = { 0x5b, 0x5d, 0x5e };
            static const int apsc_vals[3] = { 0x09, 0x3c, 0x67 };
            int apsc = g_size_get_apsc(elem);
            if (apsc == 0)
                *out_val = ff_vals[lms];
            else if (apsc == 1)
                *out_val = apsc_vals[lms];
            else
                return 0;
        }
    }
    return 1;
}

static void walk_and_upgrade_tree(struct aspect43_cmn_node *node, int depth)
{
    int i;

    if (!g_aspect43_enabled || !node || depth > 5 || !a7r3_pm_readable(node, sizeof(*node)))
        return;

    if (node->properties == (const void *)(g_cc_base + CC_ASPECT_ROOT_PROPS_OFF)) {
        aspect_upgrade_node(node);
        return;
    }
    if (node->properties == (const void *)(g_cc_base + CC_SIZE_ROOT_PROPS_OFF)) {
        size_upgrade_node(node);
        return;
    }

    if (node->count > 0 && node->count <= 64 && node->children &&
        a7r3_pm_readable(node->children, (size_t)node->count * sizeof(void *))) {
        for (i = 0; i < node->count; i++)
            walk_and_upgrade_tree((struct aspect43_cmn_node *)node->children[i], depth + 1);
    }
}

static void upgrade_known_nodes(void)
{
    if (!g_aspect43_enabled || !g_cc_base)
        return;
    if (g_saved_menu_root)
        walk_and_upgrade_tree((struct aspect43_cmn_node *)g_saved_menu_root, 0);
    aspect_upgrade_node((struct aspect43_cmn_node *)(g_cc_base + CC_ASPECT_ROOT_OFF));
    size_upgrade_node((struct aspect43_cmn_node *)(g_cc_base + CC_SIZE_ROOT_OFF));
}

static void restore_all_nodes(void)
{
    unsigned i;

    node_lock_acquire();
    for (i = 0u; i < g_aspect_slot_cnt; i++) {
        struct aspect43_cmn_node *node = g_aspect_slots[i].node;
        if (node && a7r3_pm_writable(node, sizeof(*node))) {
            if (node->selected >= g_aspect_slots[i].orig_count)
                node->selected = 0;
            node->count = g_aspect_slots[i].orig_count;
            a7r3_dsb();
            node->children = g_aspect_slots[i].orig_children;
            a7r3_dsb();
        }
    }
    g_aspect_slot_cnt = 0u;

    for (i = 0u; i < g_size_slot_cnt; i++) {
        struct aspect43_cmn_node *node = g_size_slots[i].node;
        if (node && a7r3_pm_writable(node, sizeof(*node))) {
            if (node->selected >= g_size_slots[i].orig_count)
                node->selected = 0;
            node->count = g_size_slots[i].orig_count;
            a7r3_dsb();
            node->children = g_size_slots[i].orig_children;
            a7r3_dsb();
        }
    }
    g_size_slot_cnt = 0u;
    node_lock_release();
}

__attribute__((noinline))
static int aspect_getsub_hook(struct aspect43_cmn_node *self,
                              void ***out_children, int *out_count)
{
    if (g_aspect43_enabled && self && g_cc_base &&
        self->count == 2 &&
        self->properties == (const void *)(g_cc_base + CC_ASPECT_ROOT_PROPS_OFF)) {
        aspect_upgrade_node(self);
    }
    return g_real_aspect_getsub(self, out_children, out_count);
}

__attribute__((noinline))
static int size_getsub_hook(struct aspect43_cmn_node *self,
                            void ***out_children, int *out_count)
{
    if (g_aspect43_enabled && self && g_cc_base &&
        self->count == 12 &&
        self->properties == (const void *)(g_cc_base + CC_SIZE_ROOT_PROPS_OFF)) {
        size_upgrade_node(self);
    }
    return g_real_size_getsub(self, out_children, out_count);
}

static int install_got_slot(unsigned idx, unsigned long addr, unsigned long hook_fn)
{
    volatile unsigned long *slot = (volatile unsigned long *)addr;
    if (!a7r3_pm_writable((const void *)slot, 4u))
        return -1;
    g_got_orig[idx] = *slot;
    g_got_slots[idx] = slot;
    a7r3_dsb();
    *slot = hook_fn;
    a7r3_dsb();
    return 0;
}

static void restore_got_slots(void)
{
    unsigned i;
    for (i = 0u; i < GOT_HOOK_COUNT; i++) {
        if (g_got_slots[i]) {
            *g_got_slots[i] = g_got_orig[i];
            g_got_slots[i] = NULL;
        }
    }
    a7r3_dsb();
}

int a7r3_aspect43_install(void)
{
    unsigned long bkp_base, mpr_base, obj_base, cc_base, biz_base, vu2_base;
    volatile unsigned long *vt_slot;
    long rc;

    if (g_aspect43_installed)
        return 0;

    bkp_base = a7r3_mod_base("/libbackup.so");
    biz_base = a7r3_mod_base("/libBizFw.so");
    mpr_base = a7r3_mod_base("/libmprctrl.so");
    obj_base = a7r3_mod_base("/libObj.so");
    cc_base  = a7r3_mod_base("/CautionConfig.so");
    vu2_base = a7r3_mod_base("/viewUnified2.so");

    if (!bkp_base || !biz_base || !mpr_base || !obj_base || !cc_base || !vu2_base) {
        a7r3_log_hex("SDK_ASPECT43_READY=", 0UL);
        g_aspect43_ready = 0;
        g_aspect43_installed = 1;
        return 0;
    }

    rc = aspect43_kcmd(A7R3_ASPECT43_CMD_QUERY);
    if (rc < 0L) {
        a7r3_log_hex("SDK_ASPECT43_READY=", 0UL);
        g_aspect43_ready = 0;
        g_aspect43_installed = 1;
        return 0;
    }

    g_cc_base = cc_base;
    g_bizfw_base = biz_base;
    g_mprctrl_base = mpr_base;
    g_real_backup_read    = (backup_read_fn)(uintptr_t)(bkp_base + LIBBKP_READ_REAL);
    g_real_backup_read_4b = (backup_read_4b_fn)(uintptr_t)(bkp_base + LIBBKP_READ_4B_REAL);

    if (install_got_slot(0u, biz_base + LIBBIZFW_BACKUP_READ_GOT,
                         (unsigned long)(uintptr_t)&aspect43_backup_read_hook) != 0 ||
        install_got_slot(1u, mpr_base + LIBMPRCTRL_BACKUP_READ_GOT,
                         (unsigned long)(uintptr_t)&aspect43_backup_read_hook) != 0 ||
        install_got_slot(2u, mpr_base + LIBMPRCTRL_BACKUP_READ4B_GOT,
                         (unsigned long)(uintptr_t)&aspect43_backup_read_4b_hook) != 0 ||
        install_got_slot(3u, obj_base + LIBOBJ_BACKUP_READ_GOT,
                         (unsigned long)(uintptr_t)&aspect43_backup_read_hook) != 0 ||
        install_got_slot(4u, obj_base + LIBOBJ_BACKUP_READ4B_GOT,
                         (unsigned long)(uintptr_t)&aspect43_backup_read_4b_hook) != 0) {
        restore_got_slots();
        a7r3_log_hex("SDK_ASPECT43_READY=", 0UL);
        g_aspect43_ready = 0;
        g_aspect43_installed = 1;
        return 0;
    }

    vt_slot = (volatile unsigned long *)(cc_base + CC_ASPECT_VTABLE_GETSUB_SLOT);
    if (a7r3_pm_writable((const void *)vt_slot, 4u) &&
        *vt_slot == (cc_base + CC_GETSUB_REAL)) {
        g_orig_aspect_getsub = *vt_slot;
        g_real_aspect_getsub = (cmn_getsub_fn)(uintptr_t)(*vt_slot);
        a7r3_dsb();
        *vt_slot = (unsigned long)(uintptr_t)&aspect_getsub_hook;
        a7r3_dsb();
        g_aspect_vt_slot = vt_slot;
    }

    vt_slot = (volatile unsigned long *)(cc_base + CC_SIZE_VTABLE_GETSUB_SLOT);
    if (a7r3_pm_writable((const void *)vt_slot, 4u) &&
        *vt_slot == (cc_base + CC_GETSUB_REAL)) {
        g_orig_size_getsub = *vt_slot;
        g_real_size_getsub = (cmn_getsub_fn)(uintptr_t)(*vt_slot);
        a7r3_dsb();
        *vt_slot = (unsigned long)(uintptr_t)&size_getsub_hook;
        a7r3_dsb();
        g_size_vt_slot = vt_slot;
    }

    {
        volatile unsigned long *vt_getval  = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_GETVAL_SLOT);
        volatile unsigned long *vt_grayval = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_GRAYVAL_SLOT);
        volatile unsigned long *vt_disval  = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_DISVAL_SLOT);
        if (a7r3_pm_writable((const void *)vt_getval, 4u) &&
            a7r3_pm_writable((const void *)vt_grayval, 4u) &&
            a7r3_pm_writable((const void *)vt_disval, 4u) &&
            *vt_getval  == (vu2_base + VU2_SIZE_ELEM_GETVAL_REAL) &&
            *vt_grayval == (vu2_base + VU2_SIZE_ELEM_GRAYVAL_REAL) &&
            *vt_disval  == (vu2_base + VU2_SIZE_ELEM_DISVAL_REAL)) {
            g_size_is_grayout     = (size_elem_query_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_ISGRAY_REAL);
            g_size_is_grayout_hlp = (size_elem_isgray_hlp_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_ISGRAY_HLP_REAL);
            g_size_get_aspect     = (size_elem_query_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_GET_ASPECT_REAL);
            g_size_get_apsc       = (size_elem_query_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_GET_APSC_REAL);
            g_vu2_ps_ctor         = (vu2_ps_ctor_fn)(uintptr_t)(vu2_base + VU2_PS_CTOR_PLT);
            g_vu2_get_app         = (vu2_get_app_fn)(uintptr_t)(vu2_base + VU2_GET_APP_PLT);
            g_vu2_get_model       = (vu2_get_model_fn)(uintptr_t)(vu2_base + VU2_GET_MODEL_PLT);
            g_vu2_get_param       = (vu2_get_param_fn)(uintptr_t)(vu2_base + VU2_GET_PARAM_PLT);
            g_vu2_ps_find         = (vu2_ps_find_fn)(uintptr_t)(vu2_base + VU2_PS_FIND_REAL);
            g_vu2_param_get_int   = (vu2_param_getint_fn)(uintptr_t)(vu2_base + VU2_PARAM_GETINT_REAL);
            g_vu2_ps_dtor         = (vu2_ps_dtor_fn)(uintptr_t)(vu2_base + VU2_PS_DTOR_PLT);
            g_vu2_new             = (vu2_new_fn)(uintptr_t)(vu2_base + VU2_NEW_PLT);
            g_vu2_prmlong_ctor    = (vu2_prmlong_ctor_fn)(uintptr_t)(vu2_base + VU2_PRMLONG_CTOR_REAL);
            g_vu2_ps_add          = (vu2_ps_add_fn)(uintptr_t)(vu2_base + VU2_PS_ADD_PLT);
            g_vu2_req_exec        = (vu2_req_exec_fn)(uintptr_t)(vu2_base + VU2_REQ_EXEC_PLT);
            g_vu2_still_model_str = (const char *)(uintptr_t)(vu2_base + VU2_MODEL_STILL_STR);

            g_orig_size_elem_getval  = *vt_getval;
            g_orig_size_elem_grayval = *vt_grayval;
            g_orig_size_elem_disval  = *vt_disval;
            g_real_size_elem_getval  = (size_elem_getval_fn)(uintptr_t)(*vt_getval);
            g_real_size_elem_grayval = (size_elem_qval_fn)(uintptr_t)(*vt_grayval);
            g_real_size_elem_disval  = (size_elem_qval_fn)(uintptr_t)(*vt_disval);

            a7r3_dsb();
            *vt_getval  = (unsigned long)(uintptr_t)&size_elem_get_value_hook;
            *vt_grayval = (unsigned long)(uintptr_t)&size_elem_is_grayout_val_hook;
            *vt_disval  = (unsigned long)(uintptr_t)&size_elem_is_disable_val_hook;
            a7r3_dsb();

            g_size_elem_getval_slot  = vt_getval;
            g_size_elem_grayval_slot = vt_grayval;
            g_size_elem_disval_slot  = vt_disval;
            a7r3_log_hex("SDK_ASPECT43_SIZE_VT=", 1UL);
        } else {
            a7r3_log_hex("SDK_ASPECT43_SIZE_VT=", 0UL);
        }
    }

    g_aspect43_ready = 1;
    g_aspect43_enabled = rc ? 1 : 0;
    g_aspect43_boot_state = g_aspect43_enabled;
    g_aspect43_installed = 1;

    if (g_aspect43_enabled) {
        refresh_canvas_size_table();
        refresh_mprctrl_still_mgr();
        upgrade_known_nodes();
    }

    a7r3_log_hex("SDK_ASPECT43_READY=", 0x10000UL | (unsigned long)g_aspect43_enabled);
    return 0;
}

void a7r3_aspect43_remove(void)
{
    if (!g_aspect43_installed)
        return;

    if (g_aspect43_ready && g_aspect43_enabled != g_aspect43_boot_state)
        a7r3_aspect43_set_enabled(g_aspect43_boot_state);
    else if (g_aspect43_enabled)
        restore_all_nodes();

    if (g_size_elem_getval_slot) {
        *g_size_elem_getval_slot = g_orig_size_elem_getval;
        g_size_elem_getval_slot = NULL;
    }
    if (g_size_elem_grayval_slot) {
        *g_size_elem_grayval_slot = g_orig_size_elem_grayval;
        g_size_elem_grayval_slot = NULL;
    }
    if (g_size_elem_disval_slot) {
        *g_size_elem_disval_slot = g_orig_size_elem_disval;
        g_size_elem_disval_slot = NULL;
    }
    if (g_aspect_vt_slot) {
        *g_aspect_vt_slot = g_orig_aspect_getsub;
        g_aspect_vt_slot = NULL;
    }
    if (g_size_vt_slot) {
        *g_size_vt_slot = g_orig_size_getsub;
        g_size_vt_slot = NULL;
    }
    a7r3_dsb();

    restore_got_slots();
    a7r3_nanosleep_ms(15u);

    g_cc_base = 0UL;
    g_bizfw_base = 0UL;
    g_mprctrl_base = 0UL;
    g_saved_menu_root = NULL;
    g_aspect43_ready = 0;
    g_aspect43_installed = 0;
    a7r3_log_hex("SDK_ASPECT43_RESTORED=", 1UL);
}

int a7r3_aspect43_is_ready(void)
{
    if (!g_aspect43_installed)
        return 0;
    return g_aspect43_ready;
}

int a7r3_aspect43_get_enabled(void)
{
    return g_aspect43_enabled ? 1 : 0;
}

void a7r3_aspect43_set_enabled(int on)
{
    int want = on ? 1 : 0;
    long rc;

    if (!a7r3_aspect43_is_ready())
        return;

    if (want) {
        rc = aspect43_kcmd(A7R3_ASPECT43_CMD_ON);
        if (rc < 0L) {
            a7r3_log_hex("SDK_ASPECT43_ERR=", (unsigned long)(-rc));
            return;
        }
        g_aspect43_enabled = 1;
        a7r3_dsb();
        refresh_canvas_size_table();
        refresh_mprctrl_still_mgr();
        upgrade_known_nodes();
        a7r3_log_hex("SDK_ASPECT43_SET=", 1UL);
    } else {
        /* Revert active 4:3 back to 3:2 while hooks and Backup table are still on. */
        revert_aspect_to_3_2();
        restore_all_nodes();
        g_aspect43_enabled = 0;
        a7r3_dsb();
        refresh_canvas_size_table();
        refresh_mprctrl_still_mgr();
        rc = aspect43_kcmd(A7R3_ASPECT43_CMD_OFF);
        if (rc < 0L)
            a7r3_log_hex("SDK_ASPECT43_ERR=", (unsigned long)(-rc));
        a7r3_log_hex("SDK_ASPECT43_SET=", 0UL);
        a7r3_log_hex("SDK_ASPECT43_BK_HITS=", g_bk_hits);
    }
}

void a7r3_aspect43_reset(void)
{
    if (a7r3_aspect43_is_ready())
        a7r3_aspect43_set_enabled(0);
}

void a7r3_aspect43_on_menu_root(void *menu_root)
{
    g_saved_menu_root = menu_root;
    if (g_aspect43_enabled)
        upgrade_known_nodes();
}

void a7r3_aspect43_on_popup_open(void *node)
{
    struct aspect43_cmn_node *n = (struct aspect43_cmn_node *)node;

    if (!g_aspect43_enabled || !n || !g_cc_base ||
        !a7r3_pm_readable(n, sizeof(*n)))
        return;

    if (n->properties == (const void *)(g_cc_base + CC_ASPECT_ROOT_PROPS_OFF))
        aspect_upgrade_node(n);
    else if (n->properties == (const void *)(g_cc_base + CC_SIZE_ROOT_PROPS_OFF))
        size_upgrade_node(n);
}
