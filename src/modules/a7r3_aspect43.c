#include "a7r3_aspect43.h"
#include "a7r3_aspect_badges.h"
#include "a7r3_frame_mask.h"
#include "a7r3_sys.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_pb_focus.h"
#include "a7r3_disp_state.h"
#include "a7r3_menu_touch.h"
#include "../kmod/a7r3_fl4_abi.h"
#include "../kmod/a7r3_aspect43_data.h"

/* Verified A7R3 v3.10 libmpr.so exif_GetPanoramaInfo aspect-ratio threshold patch:
 * Stock code flags width*9 >= height*17 (1.889:1) as Panorama, which locks out
 * playback zoom on 2.35:1 stills. Patching 8 bytes raises threshold to width >= 3*height (3.0:1),
 * unlocking full playback zoom on 2.35:1 while keeping all real Sweep Panoramas intact. */
#define LIBMPR_PANO_CMP_OFF             0x0043b338UL
/* Verified A7R3 v3.10 libmpr.so StillDecoderFilter::SetPlayStillFrameParam_Helper (0x5628f4):
 * Sole caller 0x562d04 passes StillDecoderFilter *self (containing StillDecodeTable::StillInfo
 * with mainPictureSize at +0x44/+0x48), BBPlayStillFrameParam *, contentInfo *, and
 * (b_isOutputAspectRatioValid, outputAspectRatioX, outputAspectRatioY).
 * For 2.35:1 and 1:1 stills, setting b_isOutputAspectRatioValid = 1 with mainPictureSize's
 * aspect ratio routes through Sony's own CalcRectSizeByAspectRatio (0x5625dc), unstretching
 * BOTH fast 16:9/4:3 ScreenNails AND Main JPEGs across LCD, EVF, HDMI, and histogram views! */
#define LIBMPR_STILL_FP_OFF             0x005628f4UL
#define LIBMPR_STILL_FP_RESUME_OFF      0x005628fdUL /* Thumb: 0x5628fc | 1 */
/* Verified A7R3 v3.10 libmpr.so MprLib::PlayStillImage (0x861068 -> MprLibCore::PlayStillImage
 * 0x85e9e8): Used by ObjPlayer / ObjPlayerPreCache (PlayStillSingleOnMemory) for Auto Review
 * Frame 2 and fast in-memory playback preview while writing to card. Sets
 * pDecodeCtrl->b_OutputAspectRatioValid / outputAspectRatioX / outputAspectRatioY so
 * MprLibCore::DecodeStillOnMemoryToRegion (0x85e1f4 -> 0x85e120) unstretches the 1920x1080
 * ScreenNail to true 2.35:1 / 1:1 in pure userland with zero RTOS hooks! */
#define LIBMPR_PLAY_STILL_IMG_OFF       0x00861068UL
#define LIBMPR_PLAY_STILL_IMG_CORE_OFF  0x0085e9e9UL /* Thumb */
/* Verified A7R3 v3.10 libmpr.so MprLib::DecodeStillOnMemoryToRegion (0x86102c ->
 * MprLibCore::DecodeStillOnMemoryToRegion 0x85e1f4): Called directly by
 * FeaCore::PlayStillSingleByAddress (0x51fe8c) for in-memory Auto Review / pre-playback
 * transition frames, with param[0xa0]=1 (skip_aspect_calc) and param[0xa1]=0. Clearing
 * param[0xa0] and setting param[0x33]=1, param[0xa1]=1, outputAspectRatioX/Y unstretches
 * the intermediate Auto Review -> Playback frame cleanly in pure userland! */
#define LIBMPR_DSM_OFF                  0x0086102cUL
#define LIBMPR_DSM_CORE_OFF             0x0085e1f5UL /* Thumb */
#define LIBMPR_DCF_GLOBAL_PTR_OFF       0x00cbbac0UL /* MprLibCore::mp_dcf */
#define LIBMPR_PARSE_CARRY_OFF          0x00cbb6f0UL /* MprLibCore::m_parseCarryInfo (+0:valid, +8:w, +c:h) */
#define LIBMPR_DCF_GET_STILL_SIZE_OFF   0x00459dd9UL /* Thumb: u32(mp_dcf, type, u32 *w, u32 *h) */
#define LIBMPR_SYS_MPROTECT             125L
#define LIBMPR_SYS_CACHEFLUSH           0x0f0002L
#define LIBMPR_PROT_RX                  5L
#define LIBMPR_PROT_RWX                 7L

/* Verified A7R3 v3.10 libObj.so OBJEFFECT Burst Group Cover layout loaders:
 * - SequenceGroupingPlay::ReadBackupData (0x13e808): loads 82-byte (0x52) stacked-frame
 *   layout (1616x1080 landscape / 1440x1080 portrait) into this+0xde..0x12f using
 *   GetAspectRatio(ValidSizeX, ValidSizeY). Stock table only knows 3:2/16:9/1:1 and falls
 *   back to 4:3 (0x350005/6) for 2.35:1.
 * - SequenceCacheAttachGroupingPlay::LoadLayout (0x17c844): loads & scales the same 82-byte
 *   layout onto 640x480 for cache-attached group cover previews (stock only knows 3:2/16:9).
 * Hooking both provides pixel-exact 2.35:1 (and 1:1 cache-attach) stacked-card borders and
 * unstretched target rectangles for both landscape and portrait Burst Group Covers! */
#define LIBOBJ_GP_READ_BK_OFF           0x0013e808UL
#define LIBOBJ_GP_READ_BK_RESUME_OFF    0x0013e811UL /* Thumb: 0x13e810 | 1 */
#define LIBOBJ_GP_CACHE_LOAD_OFF        0x0017c844UL
#define LIBOBJ_GP_CACHE_LOAD_RESUME_OFF 0x0017c84dUL /* Thumb: 0x17c84c | 1 */

/* Verified A7R3 v3.10 viewUnified2.so ACT_IconImageSizePb & libObj.so Element::getWorldPos */
#define VU2_PBIAS_VT_D1_SLOT            0x008b0b18UL /* _ZTV19ACT_IconImageSizePb + 0x00 */
#define VU2_PBIAS_VT_D0_SLOT            0x008b0b1cUL /* _ZTV19ACT_IconImageSizePb + 0x04 */
#define VU2_PBIAS_VT_UPDATE_SLOT        0x008b0c58UL /* _ZTV19ACT_IconImageSizePb + 0x140 */
#define VU2_PBIAS_D1_REAL               0x00524525UL /* Thumb */
#define VU2_PBIAS_D0_REAL               0x00524581UL /* Thumb */
#define VU2_PBIAS_UPDATE_REAL           0x00530105UL /* Thumb */
#define VU2_PBIAS_CHILD_ASPECT_OFF      0x5a8u       /* PAS_Icon child for aspect ratio (47x32) */
#define VU2_PBIAS_MODE_OFF              0x990u       /* 0=StillRec/AutoReview, 1=Playback */
#define VU2_PBIAS_BODY_OFF              0x0052fb60UL /* ACT_IconImageSizePb shared update body */
#define VU2_PBIAS_BODY_RESUME_OFF       0x0052fb69UL /* Thumb: 0x52fb68 | 1 */
#define VU2_PAS_ICON_RESID_OFF          0x1bcu       /* PAS_Icon::m_imageId */
#define VU2_PAS_ICON_SET_IMG_OFF        0x0053ed1dUL /* Thumb: void(PAS_Icon *, uint32_t res_id) */
#define VU2_WGT_GET_MODEL_PARAM_OFF     0x002ce301UL /* Thumb: int(wgt, model_name, id, pl, flag) */
#define VU2_PS_FIND_STRUCT_OFF          0x0015cae9UL /* Thumb: void*(pl, uint32_t key) */
#define VU2_PARAM_GET_PTR_OFF           0x0015cae1UL /* Thumb: void*(param) */
#define VU2_RES_PB_ASPECT_4_3           0x0205c010u
#define VU2_RES_PB_ASPECT_16_9          0x0205c012u
#define VU2_RES_PB_ASPECT_3_2           0x0205c014u
#define VU2_RES_PB_ASPECT_1_1           0x020ce02bu
#define VU2_WGT_ELEMENT_OFF             0x30u        /* embedded ux::gfxeng::Element */
#define OBJ_ELEM_GET_WORLD_POS_REAL     0x005dd229UL /* Thumb: const uint32_t*(Element *) */

/* Verified A7R3 v3.10 libObj.so dynamic image creation API (all Thumb) */
#define OBJ_RESMGR_CREATE_IMAGE_OFF     0x005c6101UL /* int(const CreateImageParam *, ImageData *) */
#define OBJ_RESMGR_GET_IMG_SIZE_OFF     0x005c63e5UL /* int(uint32_t res_id, uint16_t *w, uint16_t *h) */
#define OBJ_CIP_CTOR_OFF                0x00795b4bUL /* void *(void *self, uint16_t w, uint16_t h, int fmt) */
#define OBJ_CIP_SET_ARENA_OFF           0x00795badUL /* void(void *self, uint8_t arena_id) */
#define OBJ_IMGDATA_CTOR_OFF            0x00792327UL /* void *(void *self) */
#define OBJ_IMGDATA_SYS_GET_OFF         0x00792395UL /* void *(void *self) */
#define OBJ_IMGDATA_DETACH_OFF          0x00792433UL /* void(void *self) */
#define OBJ_IMGDATA_DTOR_OFF            0x00792467UL /* void *(void *self) */
#define OBJ_IMGDATA_GET_RESID_OFF       0x0079256bUL /* uint32_t(const void *self) */
#define OBJ_GFXIMG_CLEAR_ALL_OFF        0x0061e46fUL /* void(void *sys_img, const uint8_t ccolor[4]) */
#define OBJ_GFXIMG_CLEAR_RECT_OFF       0x0061e47fUL /* void(void *sys_img, const uint8_t ccolor[4], int16_t x, int16_t y, int16_t w, int16_t h) */

/* Verified A7R3 v3.10 libbackup.so & GOT / data offsets */
#define LIBBKP_READ_REAL                0x00001205UL /* Thumb */
#define LIBBKP_READ_4B_REAL             0x00001235UL /* Thumb */

#define LIBBIZFW_BACKUP_READ_GOT        0x00054224UL
#define LIBBIZFW_CANVAS_VALID_FLAG      0x000554a1UL /* CanvasSizeAcsr::m_canvasSizeBackupTblValidE */
#define LIBBIZFW_CANVAS_CREATE_REAL     0x00033511UL /* CanvasSizeAcsr::CreateCanvasSizeTable() (Thumb) */
#define LIBBIZFW_CANVAS_RESET_REAL      0x00033811UL /* CanvasSizeAcsr::ResetCanvasSizeTable_Debug() (Thumb) */

#define LIBMPRCTRL_BACKUP_READ_GOT      0x0004304cUL
#define LIBMPRCTRL_BACKUP_READ4B_GOT    0x00043598UL
#define LIBMPRCTRL_ZDA_PV_GOT           0x0004348cUL /* _ZdaPv@GLIBCXX_3.4 */
#define LIBMPRCTRL_STILLMGR_PTR         0x00045a88UL /* MprCtrl::mp_stillMgr */
#define LIBMPRCTRL_STILLDATA_GUARD      0x00045c68UL /* static StillDataTable init guard */
#define LIBMPRCTRL_GET_BK_SIZE_REAL     0x0001b0f1UL /* MprCtrlStillMgr::GetBackupStillSize() (Thumb) */
#define LIBMPRCTRL_CREATE_DATA_REAL     0x0001c16dUL /* MprCtrlStillMgr::CreateStillData() (Thumb) */
#define STILLDATA_SUBARR_COUNT          21u
#define STILLDATA_OLD_PTR_CAP           768u

#define LIBOBJ_BACKUP_READ_GOT          0x0121c0c0UL
#define LIBOBJ_BACKUP_READ4B_GOT        0x0121c158UL

/* Verified A7R3 v3.10 CautionConfig.so offsets */
#define CC_GETSUB_REAL                  0x00673997UL /* _ZN18CmnViewSettingNode10getSubNodeEPPPS_Ri (Thumb) */
#define CC_ASPECT_VTABLE_D1_SLOT        0x00905210UL /* _ZTV37CmnViewSettingNodeStlImageAspectRatio + 0x08 */
#define CC_ASPECT_VTABLE_D0_SLOT        0x00905214UL /* _ZTV37CmnViewSettingNodeStlImageAspectRatio + 0x0c */
#define CC_ASPECT_D1_REAL               0x00674cc9UL /* _ZN37CmnViewSettingNodeStlImageAspectRatioD1Ev (Thumb) */
#define CC_ASPECT_D0_REAL               0x00674cedUL /* _ZN37CmnViewSettingNodeStlImageAspectRatioD0Ev (Thumb) */
#define CC_ASPECT_VTABLE_GETSUB_SLOT    0x00905300UL /* _ZTV37CmnViewSettingNodeStlImageAspectRatio + 0xf8 */
#define CC_ASPECT_ROOT_OFF              0x00a5cac0UL /* cmnViewSettingNodeRootStlImageAspectRatio */
#define CC_ASPECT_ROOT_PROPS_OFF        0x00a101f0UL
#define CC_ASPECT_3_2_PROPS_OFF         0x009d09c8UL
#define CC_ASPECT_16_9_PROPS_OFF        0x00a39170UL
#define CC_ASPECT_4_3_PROPS_OFF         0x00a1fae8UL
#define CC_ASPECT_1_1_PROPS_OFF         0x00a20ae0UL

#define CC_SIZE_VTABLE_D1_SLOT          0x0093f0a8UL /* _ZTV32CmnViewSettingNodeStillImageSize + 0x08 */
#define CC_SIZE_VTABLE_D0_SLOT          0x0093f0acUL /* _ZTV32CmnViewSettingNodeStillImageSize + 0x0c */
#define CC_SIZE_D1_REAL                 0x00675011UL /* _ZN32CmnViewSettingNodeStillImageSizeD1Ev (Thumb) */
#define CC_SIZE_D0_REAL                 0x00675035UL /* _ZN32CmnViewSettingNodeStillImageSizeD0Ev (Thumb) */
#define CC_SIZE_VTABLE_GETSUB_SLOT      0x0093f198UL /* _ZTV32CmnViewSettingNodeStillImageSize + 0xf8 */
#define CC_SIZE_ROOT_OFF                0x00a5b414UL /* cmnViewSettingNodeRootStillImageSize */
#define CC_SIZE_ROOT_PROPS_OFF          0x009d4cf0UL

/* 4:3 StillImageSize stock properties (6) */
#define CC_SIZE_L_38M_PROPS_OFF         0x00a483f0UL /* FF L 4:3 (val=0x5b) */
#define CC_SIZE_M_16M_PROPS_OFF         0x00a0ff78UL /* FF M 4:3 (val=0x5d) */
#define CC_SIZE_S_9_4M_PROPS_OFF        0x009f2328UL /* FF S 4:3 (val=0x5e) */
#define CC_SIZE_L_16M_PROPS_OFF         0x009b7dc8UL /* APSC L 4:3 (val=0x09) */
#define CC_SIZE_M_9M_PROPS_OFF          0x00a18ab0UL /* APSC M 4:3 (val=0x3c) */
#define CC_SIZE_S_4_0M_PROPS_OFF        0x00a4d280UL /* APSC S 4:3 (val=0x67) */

/* 1:1 StillImageSize stock properties (6) */
#define CC_SIZE_L_28M_PROPS_OFF         0x00a420a8UL /* FF L 1:1 (val=0x5c) */
#define CC_SIZE_M_12M_PROPS_OFF         0x00a0f870UL /* FF M 1:1 (val=0x12) */
#define CC_SIZE_S_7_1M_PROPS_OFF        0x009b28d0UL /* FF S 1:1 (val=0x5f) */
#define CC_SIZE_APSC_L_12M_PROPS_OFF    0x009b7388UL /* APSC L 1:1 (val=0x4d) */
#define CC_SIZE_APSC_M_7_1M_PROPS_OFF   0x009af450UL /* APSC M 1:1 (val=0x61) */
#define CC_SIZE_APSC_S_3_0M_PROPS_OFF   0x00a1ab60UL /* APSC S 1:1 (val=0x54) */

/* Extra stock StillImageSize icon donors for 2.35:1 (exact 11M and 6.8M icons!) */
#define CC_SIZE_M_11M_PROPS_OFF         0x00a0f688UL /* 11M icon */
#define CC_SIZE_M_6_8M_PROPS_OFF        0x00a2aac8UL /* 6.8M icon */

/* Verified A7R3 v3.10 viewUnified2.so StlImageAspectRatio Element vtable (base 0x890788) */
#define VU2_ASPECT_ELEM_VT_GETVAL_SLOT  0x0089079cUL /* 0x890788 + 0x14 */
#define VU2_ASPECT_ELEM_VT_GRAYVAL_SLOT 0x008907c8UL /* 0x890788 + 0x40 */
#define VU2_ASPECT_ELEM_VT_SETVAL_SLOT  0x008907e0UL /* 0x890788 + 0x58 */
#define VU2_ASPECT_ELEM_GETVAL_REAL     0x00449b73UL /* Thumb */
#define VU2_ASPECT_ELEM_GRAYVAL_REAL    0x004497c9UL /* Thumb */
#define VU2_ASPECT_ELEM_SETVAL_REAL     0x004498ddUL /* Thumb */

/* Verified A7R3 v3.10 viewUnified2.so StillImageSize (proc_id=0) Element vtable (base 0x890c40) */
#define VU2_SIZE_ELEM_VT_GETVAL_SLOT    0x00890c54UL /* 0x890c40 + 0x14 */
#define VU2_SIZE_ELEM_VT_GRAYVAL_SLOT   0x00890c80UL /* 0x890c40 + 0x40 */
#define VU2_SIZE_ELEM_VT_DISVAL_SLOT    0x00890c8cUL /* 0x890c40 + 0x4c */
#define VU2_SIZE_ELEM_VT_SETVAL_SLOT    0x00890c98UL /* 0x890c40 + 0x58 */
#define VU2_SIZE_ELEM_GETVAL_REAL       0x0044bc1dUL /* Thumb */
#define VU2_SIZE_ELEM_GRAYVAL_REAL      0x0044b4f1UL /* Thumb */
#define VU2_SIZE_ELEM_DISVAL_REAL       0x0044bcb9UL /* Thumb */
#define VU2_SIZE_ELEM_SETVAL_REAL       0x0044b3c5UL /* Thumb */
#define VU2_SIZE_ELEM_ISGRAY_REAL       0x0044b1a7UL /* Thumb */
#define VU2_SIZE_ELEM_ISGRAY_HLP_REAL   0x0044b099UL /* Thumb */
#define VU2_SIZE_ELEM_GET_ASPECT_REAL   0x0044b275UL /* Thumb */
#define VU2_SIZE_ELEM_GET_APSC_REAL     0x0044b2f9UL /* Thumb */
#define VU2_SIZE_ELEM_VAL_FOR_LMS_REAL  0x0044b8f5UL /* Thumb: int(elem, int lms) */
#define VU2_PS_CTOR_PLT                 0x001584e8UL /* ARM PLT */
#define VU2_GET_APP_PLT                 0x001545c0UL /* ARM PLT */
#define VU2_GET_MODEL_PLT               0x0015a4bcUL /* ARM PLT */
#define VU2_GET_PARAM_PLT               0x001592a8UL /* ARM PLT */
#define VU2_PS_FIND_REAL                0x0015ca35UL /* Thumb */
#define VU2_PARAM_GETINT_REAL           0x0015ca2dUL /* Thumb */
#define VU2_PS_DTOR_PLT                 0x00157df4UL /* ARM PLT */
#define VU2_NEW_PLT                     0x00153a50UL /* ARM PLT (_Znwj) */
#define VU2_PRMLONG_CTOR_REAL           0x0015c9edUL /* Thumb */
#define VU2_PS_ADD_PLT                  0x00157aa4UL /* ARM PLT (ParamList::add) */
#define VU2_REQ_EXEC_PLT                0x00155da0UL /* ARM PLT (requestModelExecute) */
#define VU2_MODEL_STILL_STR             0x0062c7eeUL /* "@M00B" */

/* Synthetic StillImageSize value codes for 2.35:1 (mapped to stock 16:9 L/M/S in setValue) */
#define SIZE_VAL_235_FF_L               0x70
#define SIZE_VAL_235_FF_M               0x71
#define SIZE_VAL_235_FF_S               0x72
#define SIZE_VAL_235_AP_L               0x73
#define SIZE_VAL_235_AP_M               0x74
#define SIZE_VAL_235_AP_S               0x75

#define ASPECT_MENU_VAL_3_2             0
#define ASPECT_MENU_VAL_16_9            1
#define ASPECT_MENU_VAL_4_3             2
#define ASPECT_MENU_VAL_1_1             3
#define ASPECT_MENU_VAL_235_1           4

#define ASPECT_PATCH_MAX                16u
#define SIZE_PATCH_MAX                  16u
#define SIZE_EXTRA_CNT                  18u /* 6 (4:3) + 6 (1:1) + 6 (2.35:1) */
#define GOT_HOOK_COUNT                  5u

struct aspect_prop_rec {
    int32_t key;
    int32_t kind;
    uint32_t value;
};

struct aspect_props {
    const struct aspect_prop_rec *recs;
    int count;
};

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
    void *children5[5];
    struct aspect43_cmn_node node43;
    struct aspect43_cmn_node node11;
    struct aspect43_cmn_node node235;
};

struct size43_slot {
    struct aspect43_cmn_node *node;
    void **orig_children;
    int orig_count;
    void *children30[12u + SIZE_EXTRA_CNT];
    struct aspect43_cmn_node extra[SIZE_EXTRA_CNT];
};

typedef int (*backup_read_fn)(uint32_t id, void *out_buf);
typedef uint32_t (*backup_read_4b_fn)(uint32_t id);
typedef int (*cmn_getsub_fn)(struct aspect43_cmn_node *self, void ***out_children, int *out_count);
typedef void *(*cmn_dtor_fn)(struct aspect43_cmn_node *self);
typedef int (*elem_getval_fn)(void *elem, int *out_val);
typedef int (*elem_qval_fn)(void *elem, int val);
typedef int (*elem_setval_fn)(void *elem, int val);
typedef int (*size_elem_query_fn)(void *elem);
typedef int (*size_elem_val_for_lms_fn)(void *elem, int lms);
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

typedef void (*vu2_pas_icon_set_img_fn)(void *pas_icon, uint32_t res_id);
typedef int (*vu2_wgt_get_mparam_fn)(void *wgt, const char *model_name,
                                     uint32_t param_id, void *pl, int flag);
typedef void *(*vu2_ps_find_struct_fn)(void *pl, uint32_t key);
typedef void *(*vu2_param_get_ptr_fn)(void *param);

/* Synthetic PropertyList for 5th Aspect Ratio slot: 2.35:1 (val=4), cloned from Sixteen_Nine.
 * Icon keys 0x01/0x02/0x04 start with stock 16:9 donors and are replaced lazily on the UI
 * thread with dynamically created ResourceManager 2.35:1 images matching each donor's size.
 * Slot 3 matches viewUnified2.so's paired alternate icon (0x0205d63a) for Custom Key / Fn menus.
 * Slot 4 matches ACT_IconImageSizePb's native 47x32 Playback / Auto Review aspect icon (0x0205c010). */
#define ICON235_SLOT_COUNT              5u
#define VU2_KEY14_TABLE_COUNT           11u
#define VU2_KEY14_STOCK_16_9            0x00000219u
#define VU2_KEY14_SLOT_235              0x000004d9u /* verified empty {0xFFFFFFFF x3} in all 11 tables & unused in CC */

static const uint32_t g_icon235_donors[ICON235_SLOT_COUNT] = {
    0x0205d210u, /* key 0x01 & VU2[0]: 70x60 normal Fn / Custom-Key icon */
    0x0205cb59u, /* key 0x02:          76x40 Fn strip icon */
    0x0205c011u, /* key 0x04:          47x32 Settings menu popup icon */
    0x0205d63au, /* VU2[1]:            alternate/focused Fn / Custom-Key icon */
    0x0205c010u  /* Playback/AutoRev:  47x32 ACT_IconImageSizePb native icon */
};

static const unsigned long g_vu2_key14_table_offs[VU2_KEY14_TABLE_COUNT] = {
    0x0075e994UL, 0x00762938UL, 0x00769658UL, 0x0076d5f8UL,
    0x00773310UL, 0x0077730cUL, 0x0077d780UL, 0x00785050UL,
    0x00788fd4UL, 0x0078cff0UL, 0x00790f94UL
};

static struct aspect_prop_rec g_aspect235_recs[11] = {
    { 0x00, 0, A7R3_STR_SYN_ASPECT_235_T }, /* title: "2.35:1" */
    { 0x01, 0, 0x0205d210u },               /* icon1 */
    { 0x02, 0, 0x0205cb59u },               /* icon2 */
    { 0x04, 0, 0x0205c011u },               /* icon4 */
    { 0x06, 0, A7R3_STR_SYN_ASPECT_235_G }, /* guide */
    { 0x0b, 1, 0x00000003u },
    { 0x0c, 1, 0x00000001u },
    { 0x0f, 1, ASPECT_MENU_VAL_235_1 },     /* menu value = 4 */
    { 0x10, 1, ASPECT_MENU_VAL_235_1 },
    { 0x14, 1, 0x00000219u },
    { 0x20, 1, 0x00000000u }
};

static const struct aspect_props g_aspect235_props = {
    g_aspect235_recs, 11
};

/* Synthetic PropertyLists for 2.35:1 StillImageSize options (6: FF L/M/S + APSC L/M/S).
 * Icon keys (0x01/0x02/0x04) are populated at runtime from CautionConfig.so's stock
 * L_28M / M_11M / M_6_8M / S_3_0M properties so icons match 27M/11M/6.8M/2.9M. */
static struct aspect_prop_rec g_size235_recs[6][10] = {
    { /* FF L: 27M (7952x3384), val=0x70 */
        { 0x00, 0, A7R3_STR_SYN_SIZE_235_FF_L }, { 0x01, 0, 0x0205d3b9u },
        { 0x02, 0, 0x0205d410u }, { 0x04, 0, 0x0205d3aeu }, { 0x06, 0, 0x0204e1e0u },
        { 0x0b, 1, 0x0u }, { 0x0c, 1, 0x1u },
        { 0x0f, 1, SIZE_VAL_235_FF_L }, { 0x10, 1, SIZE_VAL_235_FF_L }, { 0x14, 1, 0x1dau }
    },
    { /* FF M: 11M (5168x2200), val=0x71 */
        { 0x00, 0, A7R3_STR_SYN_SIZE_235_FF_M }, { 0x01, 0, 0x0205d3b2u },
        { 0x02, 0, 0x0205cec9u }, { 0x04, 0, 0x0205d3aau }, { 0x06, 0, 0x0204e1e1u },
        { 0x0b, 1, 0x0u }, { 0x0c, 1, 0x1u },
        { 0x0f, 1, SIZE_VAL_235_FF_M }, { 0x10, 1, SIZE_VAL_235_FF_M }, { 0x14, 1, 0x1dcu }
    },
    { /* FF S: 6.8M (3984x1696), val=0x72 */
        { 0x00, 0, A7R3_STR_SYN_SIZE_235_FF_S }, { 0x01, 0, 0x0205d4a1u },
        { 0x02, 0, 0x0205cfa5u }, { 0x04, 0, 0x0205d42au }, { 0x06, 0, 0x0204e1e2u },
        { 0x0b, 1, 0x0u }, { 0x0c, 1, 0x1u },
        { 0x0f, 1, SIZE_VAL_235_FF_S }, { 0x10, 1, SIZE_VAL_235_FF_S }, { 0x14, 1, 0x1deu }
    },
    { /* APSC L: 11M (5168x2200), val=0x73 */
        { 0x00, 0, A7R3_STR_SYN_SIZE_235_AP_L }, { 0x01, 0, 0x0205d3b2u },
        { 0x02, 0, 0x0205cec9u }, { 0x04, 0, 0x0205d3aau }, { 0x06, 0, 0x0204e1e0u },
        { 0x0b, 1, 0x0u }, { 0x0c, 1, 0x1u },
        { 0x0f, 1, SIZE_VAL_235_AP_L }, { 0x10, 1, SIZE_VAL_235_AP_L }, { 0x14, 1, 0x1e0u }
    },
    { /* APSC M: 6.8M (3984x1696), val=0x74 */
        { 0x00, 0, A7R3_STR_SYN_SIZE_235_AP_M }, { 0x01, 0, 0x0205d5a3u },
        { 0x02, 0, 0x0205d5a9u }, { 0x04, 0, 0x0205d599u }, { 0x06, 0, 0x0204e1e1u },
        { 0x0b, 1, 0x0u }, { 0x0c, 1, 0x1u },
        { 0x0f, 1, SIZE_VAL_235_AP_M }, { 0x10, 1, SIZE_VAL_235_AP_M }, { 0x14, 1, 0x1f3u }
    },
    { /* APSC S: 2.9M (2592x1104), val=0x75 */
        { 0x00, 0, A7R3_STR_SYN_SIZE_235_AP_S }, { 0x01, 0, 0x0205d5a3u },
        { 0x02, 0, 0x0205d5a9u }, { 0x04, 0, 0x0205d599u }, { 0x06, 0, 0x0204e1e2u },
        { 0x0b, 1, 0x0u }, { 0x0c, 1, 0x1u },
        { 0x0f, 1, SIZE_VAL_235_AP_S }, { 0x10, 1, SIZE_VAL_235_AP_S }, { 0x14, 1, 0x20au }
    }
};

static const struct aspect_props g_size235_props[6] = {
    { g_size235_recs[0], 10 },
    { g_size235_recs[1], 10 },
    { g_size235_recs[2], 10 },
    { g_size235_recs[3], 10 },
    { g_size235_recs[4], 10 },
    { g_size235_recs[5], 10 }
};

static int g_aspect43_installed;
static int g_aspect43_ready;
static volatile int g_aspect43_enabled;
static volatile int g_aspect11_active;
static volatile int g_aspect235_active;
static int g_aspect43_boot_state;
static volatile unsigned long g_bk_hits;

static unsigned long g_cc_base;
static unsigned long g_bizfw_base;
static unsigned long g_obj_base;
static unsigned long g_vu2_base;
static unsigned long g_mprctrl_base;
static void *g_saved_menu_root;
static void *g_still_old_ptrs[STILLDATA_OLD_PTR_CAP];

/* Dynamic ResourceManager::createImage handles for native 2.35:1 Menu / Fn / Custom-Key icons */
static uint32_t g_icon235_img[ICON235_SLOT_COUNT][8];
static uint32_t g_icon235_resid[ICON235_SLOT_COUNT];
static int g_icon235_valid[ICON235_SLOT_COUNT];
static int g_icon235_vu2_patched;
static int g_icon235_tried;

typedef uint32_t (*mpr_psi_fn)(void *region_info, void *in_param, void *out_param);
typedef uint32_t (*mpr_dsm_fn)(void *param, void *out_rect);
typedef uint32_t (*mpr_dcf_get_size_fn)(void *mp_dcf, uint32_t img_type,
                                        uint32_t *out_w, uint32_t *out_h);

static unsigned long g_mpr_pano_site;
static int g_mpr_pano_patched;
static unsigned long g_mpr_fp_site;
static int g_mpr_fp_patched;
static volatile uint32_t g_mpr_fp_resume;
static volatile unsigned g_mpr_fp_log_cnt;
static volatile int g_mpr_fp_pb_kind = -1; /* -1=unset, 0=normal, 1=1:1, 2=2.35:1 (covers RAW-only & Burst Cover!) */
static unsigned long g_mpr_psi_site;
static int g_mpr_psi_patched;
static mpr_psi_fn g_mpr_psi_real;
static unsigned long g_mpr_dsm_site;
static int g_mpr_dsm_patched;
static mpr_dsm_fn g_mpr_dsm_real;
static volatile unsigned g_mpr_dsm_log_cnt;
static unsigned long g_mpr_dcf_ptr_addr;
static unsigned long g_mpr_parse_carry_addr;
static mpr_dcf_get_size_fn g_mpr_dcf_get_size;
static volatile unsigned g_mpr_psi_log_cnt;
static unsigned long g_obj_gp_site;
static int g_obj_gp_patched;
static volatile uint32_t g_obj_gp_resume;
static unsigned long g_obj_gpc_site;
static int g_obj_gpc_patched;
static volatile uint32_t g_obj_gpc_resume;
static unsigned long g_vu2_pbias_body_site;
static int g_vu2_pbias_body_patched;
static volatile uint32_t g_vu2_pbias_body_resume;
static vu2_pas_icon_set_img_fn g_vu2_pas_icon_set_img;
static vu2_wgt_get_mparam_fn g_vu2_wgt_get_mparam;
static vu2_ps_find_struct_fn g_vu2_ps_find_struct;
static vu2_param_get_ptr_fn g_vu2_param_get_ptr;

static backup_read_fn g_real_backup_read;
static backup_read_4b_fn g_real_backup_read_4b;
static volatile unsigned long *g_got_slots[GOT_HOOK_COUNT];
static unsigned long g_got_orig[GOT_HOOK_COUNT];

static volatile unsigned long *g_aspect_vt_slot;
static unsigned long g_orig_aspect_getsub;
static cmn_getsub_fn g_real_aspect_getsub;

static volatile unsigned long *g_aspect_d1_slot;
static unsigned long g_orig_aspect_d1;
static cmn_dtor_fn g_real_aspect_d1;

static volatile unsigned long *g_aspect_d0_slot;
static unsigned long g_orig_aspect_d0;
static cmn_dtor_fn g_real_aspect_d0;

static volatile unsigned long *g_size_vt_slot;
static unsigned long g_orig_size_getsub;
static cmn_getsub_fn g_real_size_getsub;

static volatile unsigned long *g_size_d1_slot;
static unsigned long g_orig_size_d1;
static cmn_dtor_fn g_real_size_d1;

static volatile unsigned long *g_size_d0_slot;
static unsigned long g_orig_size_d0;
static cmn_dtor_fn g_real_size_d0;

static volatile unsigned long *g_aspect_elem_getval_slot;
static unsigned long g_orig_aspect_elem_getval;
static elem_getval_fn g_real_aspect_elem_getval;

static volatile unsigned long *g_aspect_elem_grayval_slot;
static unsigned long g_orig_aspect_elem_grayval;
static elem_qval_fn g_real_aspect_elem_grayval;

static volatile unsigned long *g_aspect_elem_setval_slot;
static unsigned long g_orig_aspect_elem_setval;
static elem_setval_fn g_real_aspect_elem_setval;

static volatile unsigned long *g_size_elem_getval_slot;
static unsigned long g_orig_size_elem_getval;
static elem_getval_fn g_real_size_elem_getval;

static volatile unsigned long *g_size_elem_grayval_slot;
static unsigned long g_orig_size_elem_grayval;
static elem_qval_fn g_real_size_elem_grayval;

static volatile unsigned long *g_size_elem_disval_slot;
static unsigned long g_orig_size_elem_disval;
static elem_qval_fn g_real_size_elem_disval;

static volatile unsigned long *g_size_elem_setval_slot;
static unsigned long g_orig_size_elem_setval;
static elem_setval_fn g_real_size_elem_setval;

/* Playback ACT_IconImageSizePb position tracker & 2.35:1 OSD pill badge */
typedef void *(*pbias_dtor_fn)(void *self);
typedef void (*pbias_update_fn)(void *self);
typedef const uint32_t *(*elem_world_pos_fn)(void *elem);

static volatile unsigned long *g_pbias_d1_slot;
static volatile unsigned long *g_pbias_d0_slot;
static volatile unsigned long *g_pbias_upd_slot;
static unsigned long g_orig_pbias_d1;
static unsigned long g_orig_pbias_d0;
static unsigned long g_orig_pbias_upd;
static pbias_dtor_fn g_real_pbias_d1;
static pbias_dtor_fn g_real_pbias_d0;
static pbias_update_fn g_real_pbias_upd;
static elem_world_pos_fn g_elem_world_pos;

static volatile void *g_pb_aspect_wgt;
static volatile int g_pb_aspect_pos_valid;
static volatile int g_pb_aspect_x;
static volatile int g_pb_aspect_y;

static uint16_t g_badge235_pix[A7R3_ASPECT_BADGE_W * A7R3_ASPECT_BADGE_H];
static uint16_t g_badge11_pix[A7R3_ASPECT_BADGE_W * A7R3_ASPECT_BADGE_H];
static int g_badges_built;
static int g_badge_shown;
static int g_badge_cur_kind; /* 0=none, 1=1:1, 2=2.35:1 */
static int g_badge_cur_x;
static int g_badge_cur_y;
static int g_badge_cur_mode;

static int aspect_f32_to_i32(uint32_t bits)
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

static void pbias_capture_pos(void *wgt)
{
    const uint32_t *pos;
    int wx, wy;

    if (!wgt || !g_elem_world_pos ||
        !a7r3_pm_readable((uint8_t *)wgt + VU2_PBIAS_CHILD_ASPECT_OFF + VU2_WGT_ELEMENT_OFF, 64u))
        return;
    g_pb_aspect_wgt = wgt;
    pos = g_elem_world_pos((uint8_t *)wgt + VU2_PBIAS_CHILD_ASPECT_OFF + VU2_WGT_ELEMENT_OFF);
    if (!pos || !a7r3_pm_readable(pos, 8u))
        return;
    wx = aspect_f32_to_i32(pos[0]);
    wy = aspect_f32_to_i32(pos[1]);
    /* Reject pre-layout (0, 0); no Playback aspect badge sits at the screen origin. */
    if ((wx > 0 || wy > 0) &&
        wx >= 0 && wx + A7R3_ASPECT_BADGE_W + 3 <= (int)A7R3_FB_W &&
        wy >= 0 && wy + A7R3_ASPECT_BADGE_H + 3 <= (int)A7R3_FB_H) {
        g_pb_aspect_x = wx;
        g_pb_aspect_y = wy;
        a7r3_dsb();
        g_pb_aspect_pos_valid = 1;
    }
}

__attribute__((noinline))
static void *pbias_d1_hook(void *self)
{
    if (g_pb_aspect_wgt == self) {
        g_pb_aspect_pos_valid = 0;
        g_pb_aspect_wgt = NULL;
        a7r3_dsb();
    }
    return g_real_pbias_d1(self);
}

__attribute__((noinline))
static void *pbias_d0_hook(void *self)
{
    if (g_pb_aspect_wgt == self) {
        g_pb_aspect_pos_valid = 0;
        g_pb_aspect_wgt = NULL;
        a7r3_dsb();
    }
    return g_real_pbias_d0(self);
}

__attribute__((noinline))
static void pbias_update_hook(void *self)
{
    g_real_pbias_upd(self);
    pbias_capture_pos(self);
}

static void build_aspect_badges(void)
{
    if (g_badges_built)
        return;
    a7r3_aspect_badge_unpack(a7r3_badge_235_packed, g_badge235_pix);
    a7r3_aspect_badge_unpack(a7r3_badge_11_packed, g_badge11_pix);
    g_badges_built = 1;
}

static int is_235_photo_dims(unsigned w, unsigned h)
{
    unsigned lg, sm;
    if (w < 100u || h < 100u)
        return 0;
    lg = (w >= h) ? w : h;
    sm = (w >= h) ? h : w;
    /* 2.30:1 .. 2.40:1 covers 7952x3384 (2.3499), 5168x2200 (2.3491),
     * 3984x1696 (2.3491), and 2592x1104 (2.3478) in both landscape and portrait. */
    return (lg * 100u >= sm * 230u && lg * 100u <= sm * 240u) ? 1 : 0;
}

static int is_11_photo_dims(unsigned w, unsigned h)
{
    unsigned lg, sm;
    if (w < 100u || h < 100u)
        return 0;
    lg = (w >= h) ? w : h;
    sm = (w >= h) ? h : w;
    /* 1.00:1 .. 1.02:1 covers 5296x5296, 3440x3440, 2656x2656, 1728x1728. */
    return (lg * 100u <= sm * 102u) ? 1 : 0;
}

static void copy_size_icons_from_cc(struct aspect_prop_rec dst[10], unsigned long cc_props_off)
{
    const struct aspect_props *src;
    int i, j;

    if (!g_cc_base)
        return;
    src = (const struct aspect_props *)(g_cc_base + cc_props_off);
    if (!a7r3_pm_readable(src, sizeof(*src)) || !src->recs ||
        src->count <= 0 || src->count > 32 ||
        !a7r3_pm_readable(src->recs, (unsigned)src->count * sizeof(struct aspect_prop_rec)))
        return;

    for (i = 0; i < src->count; i++) {
        int32_t k = src->recs[i].key;
        if (k == 0x01 || k == 0x02 || k == 0x04) {
            for (j = 0; j < 10; j++) {
                if (dst[j].key == k) {
                    dst[j].kind = src->recs[i].kind;
                    dst[j].value = src->recs[i].value;
                    break;
                }
            }
        }
    }
}

static void mpr_pano_patch_apply(unsigned long libmpr_base)
{
    static const uint16_t orig_hw[4]  = { 0x4350u, 0x6809u, 0x4359u, 0x4288u };
    static const uint16_t patch_hw[4] = { 0x0059u, 0x18c9u, 0xbf00u, 0x428au };
    unsigned long site, page;
    volatile uint16_t *p;
    int already = 1, matches_orig = 1;
    unsigned i;

    if (!libmpr_base) {
        a7r3_log_hex("SDK_ASPECT43_PANO_FIX=", 0UL);
        return;
    }

    site = libmpr_base + LIBMPR_PANO_CMP_OFF;
    if (!a7r3_pm_readable((const void *)site, 8u)) {
        a7r3_log_hex("SDK_ASPECT43_PANO_FIX=", 0UL);
        return;
    }

    p = (volatile uint16_t *)site;
    for (i = 0u; i < 4u; i++) {
        if (p[i] != orig_hw[i])
            matches_orig = 0;
        if (p[i] != patch_hw[i])
            already = 0;
    }
    if (already) {
        g_mpr_pano_site = site;
        g_mpr_pano_patched = 1;
        a7r3_log_hex("SDK_ASPECT43_PANO_FIX=", 1UL);
        return;
    }
    if (!matches_orig) {
        a7r3_log_hex("SDK_ASPECT43_PANO_FIX=", 0UL);
        return;
    }

    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) != 0L) {
        a7r3_log_hex("SDK_ASPECT43_PANO_FIX=", 0UL);
        return;
    }
    for (i = 0u; i < 4u; i++)
        p[i] = patch_hw[i];
    a7r3_dsb();
    (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
    (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);

    g_mpr_pano_site = site;
    g_mpr_pano_patched = 1;
    a7r3_log_hex("SDK_ASPECT43_PANO_FIX=", 1UL);
}

static void mpr_pano_patch_restore(void)
{
    static const uint16_t orig_hw[4] = { 0x4350u, 0x6809u, 0x4359u, 0x4288u };
    unsigned long site, page;
    volatile uint16_t *p;
    unsigned i;

    if (!g_mpr_pano_patched || !g_mpr_pano_site)
        return;

    site = g_mpr_pano_site;
    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
        p = (volatile uint16_t *)site;
        for (i = 0u; i < 4u; i++)
            p[i] = orig_hw[i];
        a7r3_dsb();
        (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
        (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
    }
    g_mpr_pano_patched = 0;
    g_mpr_pano_site = 0UL;
}

__attribute__((naked, noinline, target("arm")))
static uint32_t mpr_fp_orig_tramp(void *self __attribute__((unused)),
                                  void *frame_p __attribute__((unused)),
                                  uint32_t *content_info __attribute__((unused)),
                                  uint32_t arg3 __attribute__((unused)),
                                  uint32_t b_valid __attribute__((unused)),
                                  uint32_t ax __attribute__((unused)),
                                  uint32_t ay __attribute__((unused)),
                                  void *out_bb __attribute__((unused)))
{
    __asm__ volatile (
        "stmdb sp!, {r4, r5, r6, r7, r8, r9, sl, fp, lr}\n\t"
        "sub   sp, sp, #36\n\t"
        "add   r7, sp, #8\n\t"
        "ldr   ip, 1f\n\t"
        "3:\n\t"
        "add   ip, pc, ip\n\t"
        "ldr   ip, [ip]\n\t"
        "bx    ip\n\t"
        ".align 2\n\t"
        "1: .word g_mpr_fp_resume - (3b + 8)\n\t"
    );
}

static int resolve_custom_photo_ratio(uint32_t main_w, uint32_t main_h,
                                      uint32_t *out_rx, uint32_t *out_ry)
{
    if (is_235_photo_dims(main_w, main_h) || is_11_photo_dims(main_w, main_h)) {
        *out_rx = main_w;
        *out_ry = main_h;
        return 1;
    }
    /* Standalone AutoReview ScreenNail fallback (A7R3 stock stills are always >= 2304px wide). */
    if (g_aspect43_enabled) {
        if (g_aspect235_active &&
            ((main_w == 1920u && main_h == 1080u) || (main_w == 1080u && main_h == 1920u) ||
             (main_w == 640u  && main_h == 360u)  || (main_w == 360u  && main_h == 640u))) {
            *out_rx = (main_w >= main_h) ? 7952u : 3384u;
            *out_ry = (main_w >= main_h) ? 3384u : 7952u;
            return 1;
        }
        if (g_aspect11_active &&
            ((main_w == 1440u && main_h == 1080u) || (main_w == 1080u && main_h == 1440u) ||
             (main_w == 640u  && main_h == 480u)  || (main_w == 480u  && main_h == 640u))) {
            *out_rx = 1u;
            *out_ry = 1u;
            return 1;
        }
    }
    return 0;
}

static void note_pb_dims(uint32_t w, uint32_t h)
{
    if (w >= 360u && h >= 360u) {
        if (is_235_photo_dims(w, h))
            g_mpr_fp_pb_kind = 2;
        else if (is_11_photo_dims(w, h))
            g_mpr_fp_pb_kind = 1;
        else
            g_mpr_fp_pb_kind = 0;
        a7r3_dsb();
    }
}

__attribute__((noinline))
static uint32_t mpr_still_frame_param_hook(void *self, void *frame_p,
                                           uint32_t *content_info, uint32_t arg3,
                                           uint32_t b_valid, uint32_t ax,
                                           uint32_t ay, void *out_bb)
{
    uint8_t *fp_bytes = (uint8_t *)frame_p;
    uint8_t  orig_keep_ar = 1u;
    int      patched_keep_ar = 0;
    uint32_t orig_ci3 = 0u;
    int      patched_ci3 = 0;
    uint32_t rc;

    if (self && content_info &&
        a7r3_pm_readable((const uint8_t *)self + 0x44u, 8u) &&
        a7r3_pm_readable(content_info, 16u)) {
        uint32_t main_w = *(const uint32_t *)((const uint8_t *)self + 0x44u);
        uint32_t main_h = *(const uint32_t *)((const uint8_t *)self + 0x48u);
        uint32_t dw = content_info[0];
        uint32_t dh = content_info[1];
        uint32_t ci3 = content_info[3];
        uint32_t rx = 0u, ry = 0u;
        uint16_t frame_w = 0u;
        uint8_t  keep_ar = 0xffu;

        if (fp_bytes && a7r3_pm_readable(fp_bytes, 0x24u)) {
            keep_ar = fp_bytes[23u];
            frame_w = *(const uint16_t *)(fp_bytes + 32u);
        }

        note_pb_dims(main_w, main_h);

        if (resolve_custom_photo_ratio(main_w, main_h, &rx, &ry)) {
            /* Match orientation of dispSize (dw, dh), identical to Sony's 0x562a38. */
            if (dw > 0u && dh > 0u && ((dw >= dh) != (rx >= ry))) {
                uint32_t tmp = rx;
                rx = ry;
                ry = tmp;
            }
            while (rx > 2048u || ry > 2048u) {
                rx >>= 1;
                ry >>= 1;
            }
            if (rx > 0u && ry > 0u) {
                b_valid = 1u;
                ax = rx;
                ay = ry;
                if (fp_bytes && keep_ar == 0u && a7r3_pm_writable(fp_bytes, 0x24u)) {
                    orig_keep_ar = fp_bytes[23u];
                    fp_bytes[23u] = 1u;
                    patched_keep_ar = 1;
                }
                if (dw == 160u && dh == 120u && ci3 == 2u && frame_w > 320u &&
                    a7r3_pm_writable(content_info, 16u)) {
                    orig_ci3 = content_info[3];
                    content_info[3] = 0u;
                    patched_ci3 = 1;
                }
                if (g_mpr_fp_log_cnt < 4u) {
                    g_mpr_fp_log_cnt++;
                    a7r3_log_hex("SDK_ASPECT43_PB_AR_HIT=",
                                 ((unsigned long)(rx & 0xffffu) << 16) |
                                 (unsigned long)(ry & 0xffffu));
                }
            }
        }

        rc = mpr_fp_orig_tramp(self, frame_p, content_info, arg3,
                               b_valid, ax, ay, out_bb);
        if (patched_keep_ar && fp_bytes)
            fp_bytes[23u] = orig_keep_ar;
        if (patched_ci3 && content_info)
            content_info[3] = orig_ci3;
        return rc;
    }
    rc = mpr_fp_orig_tramp(self, frame_p, content_info, arg3,
                           b_valid, ax, ay, out_bb);
    return rc;
}

static void mpr_fp_patch_apply(unsigned long libmpr_base)
{
    static const uint16_t orig_hw[4] = { 0xe92du, 0x4ff0u, 0xb089u, 0xaf02u };
    uint16_t patch_hw[4];
    uint32_t fn;
    unsigned long site, page;
    volatile uint16_t *p;
    int already = 1, matches_orig = 1;
    unsigned i;

    if (!libmpr_base) {
        a7r3_log_hex("SDK_ASPECT43_PB_AR_FIX=", 0UL);
        return;
    }

    site = libmpr_base + LIBMPR_STILL_FP_OFF;
    if (!a7r3_pm_readable((const void *)site, 8u)) {
        a7r3_log_hex("SDK_ASPECT43_PB_AR_FIX=", 0UL);
        return;
    }

    fn = (uint32_t)(uintptr_t)&mpr_still_frame_param_hook;
    patch_hw[0] = 0xf8dfu;
    patch_hw[1] = 0xf000u;
    patch_hw[2] = (uint16_t)(fn & 0xffffu);
    patch_hw[3] = (uint16_t)(fn >> 16);

    p = (volatile uint16_t *)site;
    for (i = 0u; i < 4u; i++) {
        if (p[i] != orig_hw[i])
            matches_orig = 0;
        if (p[i] != patch_hw[i])
            already = 0;
    }
    if (already) {
        g_mpr_fp_resume = (uint32_t)(libmpr_base + LIBMPR_STILL_FP_RESUME_OFF);
        a7r3_dsb();
        g_mpr_fp_site = site;
        g_mpr_fp_patched = 1;
        a7r3_log_hex("SDK_ASPECT43_PB_AR_FIX=", 1UL);
        return;
    }
    if (!matches_orig) {
        a7r3_log_hex("SDK_ASPECT43_PB_AR_FIX=", 0UL);
        return;
    }

    g_mpr_fp_resume = (uint32_t)(libmpr_base + LIBMPR_STILL_FP_RESUME_OFF);
    g_mpr_fp_log_cnt = 0u;
    a7r3_dsb();

    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) != 0L) {
        g_mpr_fp_resume = 0u;
        a7r3_log_hex("SDK_ASPECT43_PB_AR_FIX=", 0UL);
        return;
    }
    for (i = 0u; i < 4u; i++)
        p[i] = patch_hw[i];
    a7r3_dsb();
    (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
    (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);

    g_mpr_fp_site = site;
    g_mpr_fp_patched = 1;
    a7r3_log_hex("SDK_ASPECT43_PB_AR_FIX=", 1UL);
}

static void mpr_fp_patch_restore(void)
{
    static const uint16_t orig_hw[4] = { 0xe92du, 0x4ff0u, 0xb089u, 0xaf02u };
    unsigned long site, page;
    volatile uint16_t *p;
    unsigned i;

    if (!g_mpr_fp_patched || !g_mpr_fp_site)
        return;

    site = g_mpr_fp_site;
    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
        p = (volatile uint16_t *)site;
        for (i = 0u; i < 4u; i++)
            p[i] = orig_hw[i];
        a7r3_dsb();
        (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
        (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
    }
    g_mpr_fp_patched = 0;
    g_mpr_fp_site = 0UL;
    g_mpr_fp_resume = 0u;
    g_mpr_fp_pb_kind = -1;
}

__attribute__((noinline))
static uint32_t mpr_play_still_img_hook(void *region_info, void *in_param, void *out_param)
{
    uint8_t *ctrl = NULL;
    uint8_t *ri = (uint8_t *)region_info;
    uint8_t  orig_valid = 0u;
    uint8_t  orig_ri_keep = 1u;
    uint32_t orig_ax = 0u, orig_ay = 0u;
    int patched_ctrl = 0;
    int patched_ri = 0;
    uint32_t rc;

    if (in_param && g_mpr_dcf_ptr_addr && g_mpr_dcf_get_size &&
        a7r3_pm_readable((const uint8_t *)in_param + 0x0cu, 4u) &&
        a7r3_pm_readable((const void *)g_mpr_dcf_ptr_addr, 4u)) {
        void *mp_dcf = *(void *const *)g_mpr_dcf_ptr_addr;
        ctrl = *(uint8_t *const *)((const uint8_t *)in_param + 0x0cu);
        if (mp_dcf && ctrl &&
            a7r3_pm_readable(mp_dcf, 16u) &&
            a7r3_pm_writable(ctrl, 0x24u)) {
            uint32_t main_w = 0u, main_h = 0u;
            uint32_t dcf_rc = g_mpr_dcf_get_size(mp_dcf, 0u, &main_w, &main_h);
            uint32_t rx = 0u, ry = 0u;
            uint32_t sn_w = 0u, sn_h = 0u;
            uint8_t  ri_keep = 0xffu;

            if ((dcf_rc != 0u || main_w < 360u || main_h < 360u) &&
                g_mpr_parse_carry_addr &&
                a7r3_pm_readable((const void *)g_mpr_parse_carry_addr, 16u)) {
                const uint8_t *pc = (const uint8_t *)g_mpr_parse_carry_addr;
                if (pc[0] != 0u) {
                    main_w = *(const uint32_t *)(pc + 8u);
                    main_h = *(const uint32_t *)(pc + 12u);
                }
            }
            if (ri && a7r3_pm_readable(ri, 0x20u))
                ri_keep = ri[0x17u];

            note_pb_dims(main_w, main_h);

            if (resolve_custom_photo_ratio(main_w, main_h, &rx, &ry)) {
                if (g_mpr_dcf_get_size(mp_dcf, 3u, &sn_w, &sn_h) == 0u &&
                    sn_w > 0u && sn_h > 0u && ((sn_w >= sn_h) != (rx >= ry))) {
                    uint32_t tmp = rx;
                    rx = ry;
                    ry = tmp;
                }
                while (rx > 2048u || ry > 2048u) {
                    rx >>= 1;
                    ry >>= 1;
                }
                if (rx > 0u && ry > 0u) {
                    orig_valid = ctrl[0x18u];
                    orig_ax = *(const uint32_t *)(ctrl + 0x1cu);
                    orig_ay = *(const uint32_t *)(ctrl + 0x20u);
                    ctrl[0x18u] = 1u;
                    *(uint32_t *)(ctrl + 0x1cu) = rx;
                    *(uint32_t *)(ctrl + 0x20u) = ry;
                    patched_ctrl = 1;
                    if (ri && ri_keep == 0u && a7r3_pm_writable(ri, 0x20u)) {
                        orig_ri_keep = ri[0x17u];
                        ri[0x17u] = 1u;
                        patched_ri = 1;
                    }
                    if (g_mpr_psi_log_cnt < 4u) {
                        g_mpr_psi_log_cnt++;
                        a7r3_log_hex("SDK_ASPECT43_PSI_HIT=",
                                     ((unsigned long)(rx & 0xffffu) << 16) |
                                     (unsigned long)(ry & 0xffffu));
                    }
                }
            }
        }
    }

    rc = g_mpr_psi_real ? g_mpr_psi_real(region_info, in_param, out_param) : 10u;

    if (patched_ri && ri)
        ri[0x17u] = orig_ri_keep;
    if (patched_ctrl && ctrl) {
        ctrl[0x18u] = orig_valid;
        *(uint32_t *)(ctrl + 0x1cu) = orig_ax;
        *(uint32_t *)(ctrl + 0x20u) = orig_ay;
    }
    return rc;
}

static void mpr_psi_patch_apply(unsigned long libmpr_base)
{
    static const uint16_t orig_hw[6] = {
        0xb580u, 0xaf00u, 0xe8bdu, 0x4080u, 0xf7fdu, 0xbcbau
    };
    uint16_t patch_hw[4];
    uint32_t fn;
    unsigned long site, page;
    volatile uint16_t *p;
    int already = 1, matches_orig = 1;
    unsigned i;

    if (!libmpr_base) {
        a7r3_log_hex("SDK_ASPECT43_PSI_FIX=", 0UL);
        return;
    }

    site = libmpr_base + LIBMPR_PLAY_STILL_IMG_OFF;
    if (!a7r3_pm_readable((const void *)site, 12u)) {
        a7r3_log_hex("SDK_ASPECT43_PSI_FIX=", 0UL);
        return;
    }

    fn = (uint32_t)(uintptr_t)&mpr_play_still_img_hook;
    patch_hw[0] = 0xf8dfu;
    patch_hw[1] = 0xf000u;
    patch_hw[2] = (uint16_t)(fn & 0xffffu);
    patch_hw[3] = (uint16_t)(fn >> 16);

    p = (volatile uint16_t *)site;
    for (i = 0u; i < 6u; i++) {
        if (p[i] != orig_hw[i])
            matches_orig = 0;
    }
    for (i = 0u; i < 4u; i++) {
        if (p[i] != patch_hw[i])
            already = 0;
    }
    if (already) {
        g_mpr_psi_real         = (mpr_psi_fn)(uintptr_t)(libmpr_base + LIBMPR_PLAY_STILL_IMG_CORE_OFF);
        g_mpr_dcf_ptr_addr     = libmpr_base + LIBMPR_DCF_GLOBAL_PTR_OFF;
        g_mpr_parse_carry_addr = libmpr_base + LIBMPR_PARSE_CARRY_OFF;
        g_mpr_dcf_get_size     = (mpr_dcf_get_size_fn)(uintptr_t)(libmpr_base + LIBMPR_DCF_GET_STILL_SIZE_OFF);
        a7r3_dsb();
        g_mpr_psi_site = site;
        g_mpr_psi_patched = 1;
        a7r3_log_hex("SDK_ASPECT43_PSI_FIX=", 1UL);
        return;
    }
    if (!matches_orig) {
        a7r3_log_hex("SDK_ASPECT43_PSI_FIX=", 0UL);
        return;
    }

    g_mpr_psi_real         = (mpr_psi_fn)(uintptr_t)(libmpr_base + LIBMPR_PLAY_STILL_IMG_CORE_OFF);
    g_mpr_dcf_ptr_addr     = libmpr_base + LIBMPR_DCF_GLOBAL_PTR_OFF;
    g_mpr_parse_carry_addr = libmpr_base + LIBMPR_PARSE_CARRY_OFF;
    g_mpr_dcf_get_size     = (mpr_dcf_get_size_fn)(uintptr_t)(libmpr_base + LIBMPR_DCF_GET_STILL_SIZE_OFF);
    g_mpr_psi_log_cnt      = 0u;
    a7r3_dsb();

    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) != 0L) {
        g_mpr_psi_real = NULL;
        a7r3_log_hex("SDK_ASPECT43_PSI_FIX=", 0UL);
        return;
    }
    for (i = 0u; i < 4u; i++)
        p[i] = patch_hw[i];
    a7r3_dsb();
    (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
    (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);

    g_mpr_psi_site = site;
    g_mpr_psi_patched = 1;
    a7r3_log_hex("SDK_ASPECT43_PSI_FIX=", 1UL);
}

static void mpr_psi_patch_restore(void)
{
    static const uint16_t orig_hw[4] = { 0xb580u, 0xaf00u, 0xe8bdu, 0x4080u };
    unsigned long site, page;
    volatile uint16_t *p;
    unsigned i;

    if (!g_mpr_psi_patched || !g_mpr_psi_site)
        return;

    site = g_mpr_psi_site;
    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
        p = (volatile uint16_t *)site;
        for (i = 0u; i < 4u; i++)
            p[i] = orig_hw[i];
        a7r3_dsb();
        (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
        (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
    }
    g_mpr_psi_patched = 0;
    g_mpr_psi_site = 0UL;
    g_mpr_psi_real = NULL;
    g_mpr_dcf_ptr_addr = 0UL;
    g_mpr_parse_carry_addr = 0UL;
    g_mpr_dcf_get_size = NULL;
}

__attribute__((noinline))
static uint32_t mpr_dsm_hook(void *param_v, void *out_rect)
{
    uint8_t *param = (uint8_t *)param_v;
    uint8_t  orig_fit = 0u, orig_skip = 0u, orig_valid = 0u;
    uint32_t orig_ax = 0u, orig_ay = 0u;
    int patched = 0;
    uint32_t rc;

    if (param && a7r3_pm_writable(param, 0xacu)) {
        uint32_t src_w = *(const uint32_t *)(param + 0x14u);
        uint32_t src_h = *(const uint32_t *)(param + 0x18u);
        uint32_t rx = 0u, ry = 0u;
        if (resolve_custom_photo_ratio(src_w, src_h, &rx, &ry)) {
            uint32_t rot = *(const uint32_t *)(param + 0x94u);
            if (rot == 1u || rot == 3u) {
                uint32_t tmp = rx;
                rx = ry;
                ry = tmp;
            }
            while (rx > 2048u || ry > 2048u) {
                rx >>= 1;
                ry >>= 1;
            }
            if (rx > 0u && ry > 0u) {
                orig_fit   = param[0x33u];
                orig_skip  = param[0xa0u];
                orig_valid = param[0xa1u];
                orig_ax    = *(const uint32_t *)(param + 0xa4u);
                orig_ay    = *(const uint32_t *)(param + 0xa8u);
                param[0x33u] = 1u;
                param[0xa0u] = 0u;
                param[0xa1u] = 1u;
                *(uint32_t *)(param + 0xa4u) = rx;
                *(uint32_t *)(param + 0xa8u) = ry;
                patched = 1;
                if (g_mpr_dsm_log_cnt < 4u) {
                    g_mpr_dsm_log_cnt++;
                    a7r3_log_hex("SDK_ASPECT43_DSM_HIT=",
                                 ((unsigned long)(rx & 0xffffu) << 16) |
                                 (unsigned long)(ry & 0xffffu));
                }
            }
        }
    }

    rc = g_mpr_dsm_real ? g_mpr_dsm_real(param_v, out_rect) : 10u;

    if (patched && param) {
        param[0x33u] = orig_fit;
        param[0xa0u] = orig_skip;
        param[0xa1u] = orig_valid;
        *(uint32_t *)(param + 0xa4u) = orig_ax;
        *(uint32_t *)(param + 0xa8u) = orig_ay;
    }
    return rc;
}

static void mpr_dsm_patch_apply(unsigned long libmpr_base)
{
    static const uint16_t orig_hw[6] = {
        0xb580u, 0xaf00u, 0xe8bdu, 0x4080u, 0xf7fdu, 0xb8deu
    };
    uint16_t patch_hw[4];
    uint32_t fn;
    unsigned long site, page;
    volatile uint16_t *p;
    int already = 1, matches_orig = 1;
    unsigned i;

    if (!libmpr_base) {
        a7r3_log_hex("SDK_ASPECT43_DSM_FIX=", 0UL);
        return;
    }

    site = libmpr_base + LIBMPR_DSM_OFF;
    if (!a7r3_pm_readable((const void *)site, 12u)) {
        a7r3_log_hex("SDK_ASPECT43_DSM_FIX=", 0UL);
        return;
    }

    fn = (uint32_t)(uintptr_t)&mpr_dsm_hook;
    patch_hw[0] = 0xf8dfu;
    patch_hw[1] = 0xf000u;
    patch_hw[2] = (uint16_t)(fn & 0xffffu);
    patch_hw[3] = (uint16_t)(fn >> 16);

    p = (volatile uint16_t *)site;
    for (i = 0u; i < 6u; i++) {
        if (p[i] != orig_hw[i])
            matches_orig = 0;
    }
    for (i = 0u; i < 4u; i++) {
        if (p[i] != patch_hw[i])
            already = 0;
    }
    if (already) {
        g_mpr_dsm_real = (mpr_dsm_fn)(uintptr_t)(libmpr_base + LIBMPR_DSM_CORE_OFF);
        a7r3_dsb();
        g_mpr_dsm_site = site;
        g_mpr_dsm_patched = 1;
        a7r3_log_hex("SDK_ASPECT43_DSM_FIX=", 1UL);
        return;
    }
    if (!matches_orig) {
        a7r3_log_hex("SDK_ASPECT43_DSM_FIX=", 0UL);
        return;
    }

    g_mpr_dsm_real = (mpr_dsm_fn)(uintptr_t)(libmpr_base + LIBMPR_DSM_CORE_OFF);
    g_mpr_dsm_log_cnt = 0u;
    a7r3_dsb();

    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) != 0L) {
        g_mpr_dsm_real = NULL;
        a7r3_log_hex("SDK_ASPECT43_DSM_FIX=", 0UL);
        return;
    }
    for (i = 0u; i < 4u; i++)
        p[i] = patch_hw[i];
    a7r3_dsb();
    (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
    (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);

    g_mpr_dsm_site = site;
    g_mpr_dsm_patched = 1;
    a7r3_log_hex("SDK_ASPECT43_DSM_FIX=", 1UL);
}

static void mpr_dsm_patch_restore(void)
{
    static const uint16_t orig_hw[4] = { 0xb580u, 0xaf00u, 0xe8bdu, 0x4080u };
    unsigned long site, page;
    volatile uint16_t *p;
    unsigned i;

    if (!g_mpr_dsm_patched || !g_mpr_dsm_site)
        return;

    site = g_mpr_dsm_site;
    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
        p = (volatile uint16_t *)site;
        for (i = 0u; i < 4u; i++)
            p[i] = orig_hw[i];
        a7r3_dsb();
        (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
        (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
    }
    g_mpr_dsm_patched = 0;
    g_mpr_dsm_site = 0UL;
    g_mpr_dsm_real = NULL;
}

/* Exact 82-byte (0x52) OBJEFFECT GroupingPlay stacked-photo cover layouts
 * matching Sony's Backup.bin 0x00350001..0x00350006 & 0x0035004c schema:
 *   +0x00: uint16_t canvas_w, canvas_h (1616x1080 landscape, 1440x1080 portrait)
 *   +0x04: uint16_t bg[8][4]           (8 stacked-card border rects: x, y, w, h)
 *   +0x44: uint16_t target[4]          (photo dst rect: x, y, w, h)
 *   +0x4c: uint8_t  c0[3], c1[3]       (YUV border colors: [68,128,128], [102,128,128]) */
struct obj_gp_layout {
    uint16_t canvas_w;
    uint16_t canvas_h;
    uint16_t bg[8][4];
    uint16_t tx, ty, tw, th;
    uint8_t  c0[3];
    uint8_t  c1[3];
};
_Static_assert(sizeof(struct obj_gp_layout) == 0x52u, "obj_gp_layout size mismatch");

static const struct obj_gp_layout g_gp_layout_235_land = {
    1616u, 1080u,
    {
        { 1476u, 212u,   12u, 568u },
        {  104u, 780u, 1384u,  12u },
        { 1510u, 248u,   12u, 566u },
        {  140u, 814u, 1382u,  12u },
        { 1488u, 212u,   22u, 580u },
        {  104u, 792u, 1406u,  22u },
        { 1522u, 248u,   22u, 578u },
        {  140u, 826u, 1404u,  22u }
    },
    68u, 180u, 1408u, 600u,
    { 68u, 128u, 128u },
    { 102u, 128u, 128u }
};

static const struct obj_gp_layout g_gp_layout_235_port = {
    1440u, 1080u,
    {
        { 866u,  76u,  12u, 804u },
        { 544u, 880u, 334u,  12u },
        { 898u, 108u,  12u, 804u },
        { 576u, 912u, 334u,  12u },
        { 878u,  76u,  20u, 816u },
        { 544u, 892u, 354u,  20u },
        { 910u, 108u,  20u, 816u },
        { 576u, 924u, 354u,  20u }
    },
    512u, 48u, 354u, 832u,
    { 68u, 128u, 128u },
    { 102u, 128u, 128u }
};

static const struct obj_gp_layout g_gp_layout_11_land = {
    1616u, 1080u,
    {
        { 1170u, 120u,  12u, 760u },
        {  412u, 880u, 770u,  12u },
        { 1204u, 156u,  12u, 758u },
        {  448u, 914u, 768u,  12u },
        { 1182u, 120u,  22u, 772u },
        {  412u, 892u, 792u,  22u },
        { 1216u, 156u,  22u, 770u },
        {  448u, 926u, 790u,  22u }
    },
    378u, 88u, 792u, 792u,
    { 68u, 128u, 128u },
    { 102u, 128u, 128u }
};

static uint16_t gp_udiv_small(uint32_t num, uint32_t den)
{
    uint32_t q = 0u, bit = 1u;
    if (den == 0u)
        return 0u;
    while ((den << 1) <= num && (den & 0x80000000u) == 0u) {
        den <<= 1;
        bit <<= 1;
    }
    while (bit != 0u) {
        if (num >= den) {
            num -= den;
            q |= bit;
        }
        den >>= 1;
        bit >>= 1;
    }
    return (uint16_t)q;
}

static void gp_scale_layout_640x480(const struct obj_gp_layout *src,
                                    uint32_t degree,
                                    struct obj_gp_layout *dst)
{
    uint16_t x_off = (src->canvas_w == 1616u) ? 50u : 80u;
    unsigned i;

    dst->canvas_w = 640u;
    dst->canvas_h = 480u;
    for (i = 0u; i < 8u; i++) {
        dst->bg[i][0] = (uint16_t)((x_off + gp_udiv_small(src->bg[i][0], 3u)) & ~1u);
        dst->bg[i][1] = gp_udiv_small((uint32_t)src->bg[i][1] << 2, 9u);
        dst->bg[i][2] = (uint16_t)((gp_udiv_small(src->bg[i][2], 3u) + 1u) & ~1u);
        dst->bg[i][3] = gp_udiv_small((uint32_t)src->bg[i][3] << 2, 9u);
    }
    dst->tx = (uint16_t)((x_off + gp_udiv_small(src->tx, 3u) + 2u) & ~3u);
    dst->tw = (uint16_t)(gp_udiv_small(src->tw, 3u) & ~1u);
    if (degree == 1u || degree == 3u) {
        dst->ty = (uint16_t)((gp_udiv_small((uint32_t)src->ty << 2, 9u) + 2u) & ~3u);
        dst->th = (uint16_t)(gp_udiv_small((uint32_t)src->th << 2, 9u) & ~1u);
    } else {
        dst->ty = gp_udiv_small((uint32_t)src->ty << 2, 9u);
        dst->th = gp_udiv_small((uint32_t)src->th << 2, 9u);
    }
    for (i = 0u; i < 3u; i++) {
        dst->c0[i] = src->c0[i];
        dst->c1[i] = src->c1[i];
    }
}

__attribute__((naked, noinline, target("arm")))
static uint32_t obj_gp_read_bk_tramp(void *self __attribute__((unused)))
{
    __asm__ volatile (
        "stmdb sp!, {r4, r5, r7, lr}\n\t"
        "sub   sp, sp, #0x48\n\t"
        "mov   r4, r0\n\t"
        "add   r7, sp, #0\n\t"
        "ldr   ip, 1f\n\t"
        "3:\n\t"
        "add   ip, pc, ip\n\t"
        "ldr   ip, [ip]\n\t"
        "bx    ip\n\t"
        ".align 2\n\t"
        "1: .word g_obj_gp_resume - (3b + 8)\n\t"
    );
}

__attribute__((noinline))
static uint32_t obj_gp_read_bk_hook(void *self)
{
    uint32_t rc = obj_gp_read_bk_tramp(self);
    if (rc == 0u && self && a7r3_pm_writable(self, 0x130u)) {
        const uint8_t *s = (const uint8_t *)self;
        uint16_t vw = *(const uint16_t *)(s + 0x84u);
        uint16_t vh = *(const uint16_t *)(s + 0x86u);
        uint16_t tw = *(const uint16_t *)(s + 0x8cu);
        uint16_t th = *(const uint16_t *)(s + 0x8eu);
        uint8_t  deg = s[0xcfu];
        int is_235 = is_235_photo_dims(vw, vh) || is_235_photo_dims(tw, th);

        if (is_235) {
            uint16_t rw = is_235_photo_dims(vw, vh) ? vw : tw;
            uint16_t rh = is_235_photo_dims(vw, vh) ? vh : th;
            int is_port = (deg == 1u || deg == 3u) ? (rw >= rh) : (rh > rw);
            const struct obj_gp_layout *lay = is_port ? &g_gp_layout_235_port
                                                      : &g_gp_layout_235_land;
            const uint8_t *src_b = (const uint8_t *)lay;
            uint8_t *dst_b = (uint8_t *)self + 0xdeu;
            unsigned bi;
            for (bi = 0u; bi < (unsigned)sizeof(*lay); bi++)
                dst_b[bi] = src_b[bi];
        }
    }
    return rc;
}

__attribute__((naked, noinline, target("arm")))
static uint32_t obj_gp_cache_load_tramp(uint32_t packed_wh __attribute__((unused)),
                                        uint32_t degree __attribute__((unused)),
                                        void *out_layout __attribute__((unused)))
{
    __asm__ volatile (
        "stmdb sp!, {r4, r5, r6, r7, r8, lr}\n\t"
        "sub   sp, sp, #8\n\t"
        "add   r7, sp, #0\n\t"
        "ldr   ip, 1f\n\t"
        "3:\n\t"
        "add   ip, pc, ip\n\t"
        "ldr   ip, [ip]\n\t"
        "bx    ip\n\t"
        ".align 2\n\t"
        "1: .word g_obj_gpc_resume - (3b + 8)\n\t"
    );
}

__attribute__((noinline))
static uint32_t obj_gp_cache_load_hook(uint32_t packed_wh, uint32_t degree, void *out_layout)
{
    uint32_t w = packed_wh & 0xffffu;
    uint32_t h = packed_wh >> 16;
    int is_235 = is_235_photo_dims(w, h);
    int is_11  = !is_235 && is_11_photo_dims(w, h);

    if (out_layout && (is_235 || is_11) && a7r3_pm_writable(out_layout, sizeof(struct obj_gp_layout))) {
        const struct obj_gp_layout *src;
        if (is_235) {
            int is_port = (degree == 1u || degree == 3u) ? (w >= h) : (h > w);
            src = is_port ? &g_gp_layout_235_port : &g_gp_layout_235_land;
        } else {
            src = &g_gp_layout_11_land;
        }
        gp_scale_layout_640x480(src, degree, (struct obj_gp_layout *)out_layout);
        return 0u;
    }
    return obj_gp_cache_load_tramp(packed_wh, degree, out_layout);
}

static void obj_gp_patches_apply(unsigned long obj_base)
{
    static const uint16_t orig_gp[4]  = { 0xb5b0u, 0xb092u, 0x4604u, 0xaf00u };
    static const uint16_t orig_gpc[4] = { 0xe92du, 0x41f0u, 0xb082u, 0xaf00u };
    uint16_t patch_hw[4];
    uint32_t fn;
    unsigned long site, page;
    volatile uint16_t *p;
    int already, matches_orig;
    unsigned i;
    unsigned long status = 0UL;

    if (!obj_base) {
        a7r3_log_hex("SDK_ASPECT43_GP_FIX=", 0UL);
        return;
    }

    /* 1. SequenceGroupingPlay::ReadBackupData (0x13e808) */
    site = obj_base + LIBOBJ_GP_READ_BK_OFF;
    if (a7r3_pm_readable((const void *)site, 8u)) {
        fn = (uint32_t)(uintptr_t)&obj_gp_read_bk_hook;
        patch_hw[0] = 0xf8dfu;
        patch_hw[1] = 0xf000u;
        patch_hw[2] = (uint16_t)(fn & 0xffffu);
        patch_hw[3] = (uint16_t)(fn >> 16);
        p = (volatile uint16_t *)site;
        already = 1;
        matches_orig = 1;
        for (i = 0u; i < 4u; i++) {
            if (p[i] != orig_gp[i]) matches_orig = 0;
            if (p[i] != patch_hw[i]) already = 0;
        }
        if (already) {
            g_obj_gp_resume = (uint32_t)(obj_base + LIBOBJ_GP_READ_BK_RESUME_OFF);
            a7r3_dsb();
            g_obj_gp_site = site;
            g_obj_gp_patched = 1;
            status |= 1UL;
        } else if (matches_orig) {
            g_obj_gp_resume = (uint32_t)(obj_base + LIBOBJ_GP_READ_BK_RESUME_OFF);
            a7r3_dsb();
            page = site & ~0xfffUL;
            if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
                for (i = 0u; i < 4u; i++)
                    p[i] = patch_hw[i];
                a7r3_dsb();
                (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
                (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
                g_obj_gp_site = site;
                g_obj_gp_patched = 1;
                status |= 1UL;
            } else {
                g_obj_gp_resume = 0u;
            }
        }
    }

    /* 2. SequenceCacheAttachGroupingPlay::LoadLayout (0x17c844) */
    site = obj_base + LIBOBJ_GP_CACHE_LOAD_OFF;
    if (a7r3_pm_readable((const void *)site, 8u)) {
        fn = (uint32_t)(uintptr_t)&obj_gp_cache_load_hook;
        patch_hw[0] = 0xf8dfu;
        patch_hw[1] = 0xf000u;
        patch_hw[2] = (uint16_t)(fn & 0xffffu);
        patch_hw[3] = (uint16_t)(fn >> 16);
        p = (volatile uint16_t *)site;
        already = 1;
        matches_orig = 1;
        for (i = 0u; i < 4u; i++) {
            if (p[i] != orig_gpc[i]) matches_orig = 0;
            if (p[i] != patch_hw[i]) already = 0;
        }
        if (already) {
            g_obj_gpc_resume = (uint32_t)(obj_base + LIBOBJ_GP_CACHE_LOAD_RESUME_OFF);
            a7r3_dsb();
            g_obj_gpc_site = site;
            g_obj_gpc_patched = 1;
            status |= 2UL;
        } else if (matches_orig) {
            g_obj_gpc_resume = (uint32_t)(obj_base + LIBOBJ_GP_CACHE_LOAD_RESUME_OFF);
            a7r3_dsb();
            page = site & ~0xfffUL;
            if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
                for (i = 0u; i < 4u; i++)
                    p[i] = patch_hw[i];
                a7r3_dsb();
                (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
                (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
                g_obj_gpc_site = site;
                g_obj_gpc_patched = 1;
                status |= 2UL;
            } else {
                g_obj_gpc_resume = 0u;
            }
        }
    }

    a7r3_log_hex("SDK_ASPECT43_GP_FIX=", status);
}

static void obj_gp_patches_restore(void)
{
    static const uint16_t orig_gp[4]  = { 0xb5b0u, 0xb092u, 0x4604u, 0xaf00u };
    static const uint16_t orig_gpc[4] = { 0xe92du, 0x41f0u, 0xb082u, 0xaf00u };
    unsigned long site, page;
    volatile uint16_t *p;
    unsigned i;

    if (g_obj_gp_patched && g_obj_gp_site) {
        site = g_obj_gp_site;
        page = site & ~0xfffUL;
        if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
            p = (volatile uint16_t *)site;
            for (i = 0u; i < 4u; i++)
                p[i] = orig_gp[i];
            a7r3_dsb();
            (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
            (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
        }
        g_obj_gp_patched = 0;
        g_obj_gp_site = 0UL;
        g_obj_gp_resume = 0u;
    }

    if (g_obj_gpc_patched && g_obj_gpc_site) {
        site = g_obj_gpc_site;
        page = site & ~0xfffUL;
        if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
            p = (volatile uint16_t *)site;
            for (i = 0u; i < 4u; i++)
                p[i] = orig_gpc[i];
            a7r3_dsb();
            (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
            (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
        }
        g_obj_gpc_patched = 0;
        g_obj_gpc_site = 0UL;
        g_obj_gpc_resume = 0u;
    }
}

static size_elem_query_fn g_size_is_grayout;
static size_elem_isgray_hlp_fn g_size_is_grayout_hlp;
static size_elem_query_fn g_size_get_aspect;
static size_elem_query_fn g_size_get_apsc;
static size_elem_val_for_lms_fn g_size_val_for_lms;
static volatile int g_size_setval_bypass;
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
static struct size43_slot g_size_slots[SIZE_PATCH_MAX];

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

    /* Do not free replaced sub-array entries via zda_pv() here: concurrent
     * im.elf reader threads during boot/UI can still hold pointers into the
     * previous table rows, causing a use-after-free crash & reboot. */
    (void)zda_pv;
    for (i = 0u; i < old_cnt; i++)
        g_still_old_ptrs[i] = NULL;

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
    if (cur != 0 && cur != 3 && !(cur == 2 && g_aspect235_active))
        return; /* Not 4:3, 1:1, or active 2.35:1 */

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

static int set_11_active(int on)
{
    int want = on ? 1 : 0;
    long rc;

    if (!g_aspect43_enabled)
        want = 0;
    if (want == g_aspect11_active)
        return 0;

    rc = aspect43_kcmd(want ? A7R3_ASPECT43_CMD_11_ON : A7R3_ASPECT43_CMD_11_OFF);
    if (rc < 0L) {
        a7r3_log_hex("SDK_ASPECT11_ERR=", (unsigned long)(-rc));
        return -1;
    }
    g_aspect11_active = want;
    a7r3_dsb();
    refresh_canvas_size_table();
    a7r3_log_hex("SDK_ASPECT11_SET=", (unsigned long)want);
    return 0;
}

static int set_235_active(int on)
{
    int want = on ? 1 : 0;
    long rc;

    if (!g_aspect43_enabled)
        want = 0;
    if (want == g_aspect235_active)
        return 0;

    rc = aspect43_kcmd(want ? A7R3_ASPECT43_CMD_235_ON : A7R3_ASPECT43_CMD_235_OFF);
    if (rc < 0L) {
        a7r3_log_hex("SDK_ASPECT235_ERR=", (unsigned long)(-rc));
        return -1;
    }
    g_aspect235_active = want;
    a7r3_dsb();
    refresh_canvas_size_table();
    a7r3_log_hex("SDK_ASPECT235_SET=", (unsigned long)want);
    return 0;
}

__attribute__((noinline))
static int aspect43_backup_read_hook(uint32_t id, void *out_buf)
{
    unsigned int len = 0u;

    if (g_aspect43_enabled && out_buf) {
        if (g_aspect235_active && a7r3_aspect235_lookup(id, out_buf, &len)) {
            g_bk_hits++;
            return (int)len;
        }
        if (g_aspect11_active && a7r3_aspect11_lookup(id, out_buf, &len)) {
            g_bk_hits++;
            return (int)len;
        }
        if (a7r3_aspect43_lookup(id, out_buf, &len)) {
            g_bk_hits++;
            return (int)len;
        }
    }
    return g_real_backup_read ? g_real_backup_read(id, out_buf) : -1;
}

__attribute__((noinline))
static uint32_t aspect43_backup_read_4b_hook(uint32_t id)
{
    uint32_t val = 0u;

    if (g_aspect43_enabled) {
        if (g_aspect235_active && a7r3_aspect235_lookup_u32(id, &val)) {
            g_bk_hits++;
            return val;
        }
        if (g_aspect11_active && a7r3_aspect11_lookup_u32(id, &val)) {
            g_bk_hits++;
            return val;
        }
        if (a7r3_aspect43_lookup_u32(id, &val)) {
            g_bk_hits++;
            return val;
        }
    }
    return g_real_backup_read_4b ? g_real_backup_read_4b(id) : 0u;
}

static unsigned badge235_nibble(int x, int y)
{
    unsigned idx = (unsigned)(y * A7R3_ASPECT_BADGE_W + x);
    uint8_t b = a7r3_badge_235_packed[idx >> 1];
    return (idx & 1u) ? (unsigned)(b & 0xfu) : (unsigned)((b >> 4) & 0xfu);
}

typedef int (*obj_resmgr_get_size_fn)(uint32_t res_id, uint16_t *w, uint16_t *h);
typedef int (*obj_resmgr_create_img_fn)(const void *param, void *img_data);
typedef void *(*obj_cip_ctor_fn)(void *self, uint16_t w, uint16_t h, int fmt);
typedef void (*obj_cip_set_arena_fn)(void *self, uint8_t arena_id);
typedef void *(*obj_imgdata_ctor_fn)(void *self);
typedef void *(*obj_imgdata_sys_get_fn)(void *self);
typedef void (*obj_imgdata_detach_fn)(void *self);
typedef void *(*obj_imgdata_dtor_fn)(void *self);
typedef uint32_t (*obj_imgdata_get_resid_fn)(const void *self);
typedef void (*obj_gfximg_clear_all_fn)(void *sys_img, const uint8_t ccolor[4]);
typedef void (*obj_gfximg_clear_rect_fn)(void *sys_img, const uint8_t ccolor[4],
                                         int16_t x, int16_t y, int16_t w, int16_t h);

/* Draw Sony-OEM-matched [2.35:1] badge centered in (w, h) using Sony's own
 * GraphicsImage::clear (GRM_gpermFillrect), which natively handles GPU texture tiling.
 *  - Across 47x32 (Main Menu / Playback), 70x60 (Custom-Key), and 76x40 (Fn strip),
 *    Sony's stock aspect icons all share the exact 46x28 pill (44x26 interior + 1px border).
 *  - When tint_orange != 0 (slot 3 = 0x0205d63a): renders in Sony Alpha selected orange-red
 *    (#EE660A) so Custom-Key / Fn selection highlights turn orange-red like stock icons! */
static void icon235_make_color(uint8_t out[4], unsigned lum, int tint_orange)
{
    if (!tint_orange) {
        out[0] = (uint8_t)lum;
        out[1] = (uint8_t)lum;
        out[2] = (uint8_t)lum;
        out[3] = 0xffu;
    } else {
        /* Map lum 0..221 (0x00..0xDD) smoothly onto #000000 .. #EE660A */
        unsigned r = (lum * 276u + 128u) >> 8;
        unsigned g = (lum * 118u + 128u) >> 8;
        unsigned b = (lum * 12u + 128u) >> 8;
        if (r > 255u) r = 255u;
        if (g > 255u) g = 255u;
        if (b > 255u) b = 255u;
        out[0] = (uint8_t)r;
        out[1] = (uint8_t)g;
        out[2] = (uint8_t)b;
        out[3] = 0xffu;
    }
}

static unsigned badge235_inner_nib(int x, int y)
{
    if ((x == 1 || x == A7R3_ASPECT_BADGE_W - 2) &&
        (y == 1 || y == A7R3_ASPECT_BADGE_H - 2))
        return 0xdu;
    return badge235_nibble(x, y);
}

static void render_235_menu_icon_gfx(obj_gfximg_clear_all_fn fn_clr_all,
                                     obj_gfximg_clear_rect_fn fn_clr_rect,
                                     void *sys_img, unsigned w, unsigned h,
                                     int tint_orange)
{
    static const uint8_t clr_trans[4] = { 0x00u, 0x00u, 0x00u, 0x00u };
    static const uint8_t clr_black[4] = { 0x00u, 0x00u, 0x00u, 0xffu };
    uint8_t clr_bg[4], clr_crn[4];
    /* Exact measured Sony OEM pill size across 47x32, 70x60, and 76x40 icons:
     * 46x28 outer (44x26 bright interior + 1px rounded black border). */
    const int pill_w = 46;
    const int pill_h = 28;
    int ox = ((int)w - pill_w) / 2;
    int oy = ((int)h - pill_h) / 2;
    int gx = ox + 3;
    int gy = oy + 2;
    int y;

    fn_clr_all(sys_img, clr_trans);
    if (ox < 0 || oy < 0)
        return;

    icon235_make_color(clr_bg, 0xddu, tint_orange);
    icon235_make_color(clr_crn, 0x66u, tint_orange);

    /* 1px rounded black border + 44x26 filled interior + 4 rounded inner corners */
    fn_clr_rect(sys_img, clr_black, (int16_t)(ox + 1), (int16_t)oy,
                (int16_t)(pill_w - 2), 1);
    fn_clr_rect(sys_img, clr_black, (int16_t)(ox + 1), (int16_t)(oy + pill_h - 1),
                (int16_t)(pill_w - 2), 1);
    fn_clr_rect(sys_img, clr_black, (int16_t)ox, (int16_t)(oy + 1),
                1, (int16_t)(pill_h - 2));
    fn_clr_rect(sys_img, clr_black, (int16_t)(ox + pill_w - 1), (int16_t)(oy + 1),
                1, (int16_t)(pill_h - 2));
    fn_clr_rect(sys_img, clr_bg, (int16_t)(ox + 1), (int16_t)(oy + 1),
                (int16_t)(pill_w - 2), (int16_t)(pill_h - 2));
    fn_clr_rect(sys_img, clr_crn, (int16_t)(ox + 1), (int16_t)(oy + 1), 1, 1);
    fn_clr_rect(sys_img, clr_crn, (int16_t)(ox + pill_w - 2), (int16_t)(oy + 1), 1, 1);
    fn_clr_rect(sys_img, clr_crn, (int16_t)(ox + 1), (int16_t)(oy + pill_h - 2), 1, 1);
    fn_clr_rect(sys_img, clr_crn, (int16_t)(ox + pill_w - 2), (int16_t)(oy + pill_h - 2), 1, 1);

    /* Center razor-sharp 1:1 39x24 glyphs inside 44x26 interior */
    for (y = 1; y < A7R3_ASPECT_BADGE_H - 1; y++) {
        int x = 1;
        while (x < A7R3_ASPECT_BADGE_W - 1) {
            unsigned nib = badge235_inner_nib(x, y);
            int x_end = x + 1;
            if (nib == 0xdu || nib == 0xfu) {
                x = x_end;
                continue;
            }
            while (x_end < A7R3_ASPECT_BADGE_W - 1 && badge235_inner_nib(x_end, y) == nib)
                x_end++;
            {
                uint8_t c[4];
                icon235_make_color(c, (nib << 4) | nib, tint_orange);
                fn_clr_rect(sys_img, c, (int16_t)(gx + x - 1), (int16_t)(gy + y - 1),
                            (int16_t)(x_end - x), 1);
            }
            x = x_end;
        }
    }
}

static void vu2_patch_key14_235_tables(uint32_t id_norm, uint32_t id_alt)
{
    unsigned t;

    if (!g_vu2_base || g_icon235_vu2_patched || !id_norm || !id_alt)
        return;

    /* Fail-closed: verify every single one of the 11 tables has {0xFFFFFFFF x3} at slot 0x4d9 */
    for (t = 0u; t < VU2_KEY14_TABLE_COUNT; t++) {
        const volatile uint32_t *entry =
            (const volatile uint32_t *)(g_vu2_base + g_vu2_key14_table_offs[t] +
                                        VU2_KEY14_SLOT_235 * 12u);
        if (!a7r3_pm_readable((const void *)entry, 12u) ||
            entry[0] != 0xffffffffu || entry[1] != 0xffffffffu || entry[2] != 0xffffffffu) {
            a7r3_log_hex("SDK_ICON235_VU2=", 0UL);
            return;
        }
    }

    for (t = 0u; t < VU2_KEY14_TABLE_COUNT; t++) {
        unsigned long addr = g_vu2_base + g_vu2_key14_table_offs[t] + VU2_KEY14_SLOT_235 * 12u;
        unsigned long page = addr & ~0xfffUL;
        unsigned long end  = (addr + 8u + 0xfffUL) & ~0xfffUL;
        volatile uint32_t *entry = (volatile uint32_t *)addr;
        if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, (long)(end - page), LIBMPR_PROT_RWX) == 0L) {
            entry[0] = id_norm;
            entry[1] = id_alt;
            a7r3_dsb();
            (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, (long)(end - page), LIBMPR_PROT_RX);
        } else {
            /* Roll back any already-patched tables on error */
            while (t > 0u) {
                t--;
                addr = g_vu2_base + g_vu2_key14_table_offs[t] + VU2_KEY14_SLOT_235 * 12u;
                page = addr & ~0xfffUL;
                end  = (addr + 8u + 0xfffUL) & ~0xfffUL;
                entry = (volatile uint32_t *)addr;
                if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, (long)(end - page), LIBMPR_PROT_RWX) == 0L) {
                    entry[0] = 0xffffffffu;
                    entry[1] = 0xffffffffu;
                    a7r3_dsb();
                    (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, (long)(end - page), LIBMPR_PROT_RX);
                }
            }
            a7r3_log_hex("SDK_ICON235_VU2=", 0UL);
            return;
        }
    }

    g_icon235_vu2_patched = 1;
    g_aspect235_recs[9].value = VU2_KEY14_SLOT_235;
    a7r3_dsb();
    a7r3_log_hex("SDK_ICON235_VU2=", 1UL);
}

static void vu2_restore_key14_235_tables(void)
{
    unsigned t;

    g_aspect235_recs[9].value = VU2_KEY14_STOCK_16_9;
    a7r3_dsb();

    if (!g_vu2_base || !g_icon235_vu2_patched)
        return;

    for (t = 0u; t < VU2_KEY14_TABLE_COUNT; t++) {
        unsigned long addr = g_vu2_base + g_vu2_key14_table_offs[t] + VU2_KEY14_SLOT_235 * 12u;
        unsigned long page = addr & ~0xfffUL;
        unsigned long end  = (addr + 8u + 0xfffUL) & ~0xfffUL;
        volatile uint32_t *entry = (volatile uint32_t *)addr;
        if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, (long)(end - page), LIBMPR_PROT_RWX) == 0L) {
            entry[0] = 0xffffffffu;
            entry[1] = 0xffffffffu;
            a7r3_dsb();
            (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, (long)(end - page), LIBMPR_PROT_RX);
        }
    }
    g_icon235_vu2_patched = 0;
}

/* Must only run on the UI thread (libra ResourceManager is UI-thread owned). */
static void ensure_235_menu_icons_on_ui(void)
{
    static const char *sz_tags[ICON235_SLOT_COUNT] = {
        "SDK_ICON235_SZ0=", "SDK_ICON235_SZ1=", "SDK_ICON235_SZ2=", "SDK_ICON235_SZ3=", "SDK_ICON235_SZ4="
    };
    static const char *id_tags[ICON235_SLOT_COUNT] = {
        "SDK_ICON235_ID0=", "SDK_ICON235_ID1=", "SDK_ICON235_ID2=", "SDK_ICON235_ID3=", "SDK_ICON235_ID4="
    };
    obj_resmgr_get_size_fn   fn_get_size;
    obj_resmgr_create_img_fn fn_create_img;
    obj_cip_ctor_fn          fn_cip_ctor;
    obj_cip_set_arena_fn     fn_cip_arena;
    obj_imgdata_ctor_fn      fn_img_ctor;
    obj_imgdata_sys_get_fn   fn_img_sys;
    obj_imgdata_detach_fn    fn_img_detach;
    obj_imgdata_dtor_fn      fn_img_dtor;
    obj_imgdata_get_resid_fn fn_img_resid;
    obj_gfximg_clear_all_fn  fn_clr_all;
    obj_gfximg_clear_rect_fn fn_clr_rect;
    unsigned slot;

    if (g_icon235_tried || !g_obj_base)
        return;
    g_icon235_tried = 1;

    fn_get_size   = (obj_resmgr_get_size_fn)(uintptr_t)(g_obj_base + OBJ_RESMGR_GET_IMG_SIZE_OFF);
    fn_create_img = (obj_resmgr_create_img_fn)(uintptr_t)(g_obj_base + OBJ_RESMGR_CREATE_IMAGE_OFF);
    fn_cip_ctor   = (obj_cip_ctor_fn)(uintptr_t)(g_obj_base + OBJ_CIP_CTOR_OFF);
    fn_cip_arena  = (obj_cip_set_arena_fn)(uintptr_t)(g_obj_base + OBJ_CIP_SET_ARENA_OFF);
    fn_img_ctor   = (obj_imgdata_ctor_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_CTOR_OFF);
    fn_img_sys    = (obj_imgdata_sys_get_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_SYS_GET_OFF);
    fn_img_detach = (obj_imgdata_detach_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_DETACH_OFF);
    fn_img_dtor   = (obj_imgdata_dtor_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_DTOR_OFF);
    fn_img_resid  = (obj_imgdata_get_resid_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_GET_RESID_OFF);
    fn_clr_all    = (obj_gfximg_clear_all_fn)(uintptr_t)(g_obj_base + OBJ_GFXIMG_CLEAR_ALL_OFF);
    fn_clr_rect   = (obj_gfximg_clear_rect_fn)(uintptr_t)(g_obj_base + OBJ_GFXIMG_CLEAR_RECT_OFF);

    for (slot = 0u; slot < ICON235_SLOT_COUNT; slot++) {
        uint16_t w = 0u, h = 0u;
        uint32_t param[8];
        uint32_t res_id = 0u;
        void *sys_img = NULL;
        unsigned i;

        if (!fn_get_size(g_icon235_donors[slot], &w, &h) ||
            w < (uint16_t)A7R3_ASPECT_BADGE_W || h < (uint16_t)A7R3_ASPECT_BADGE_H ||
            w > 128u || h > 128u) {
            a7r3_log_hex(sz_tags[slot], ((unsigned long)w << 16) | (unsigned long)h);
            continue;
        }
        a7r3_log_hex(sz_tags[slot], ((unsigned long)w << 16) | (unsigned long)h);

        for (i = 0u; i < 8u; i++) {
            param[i] = 0u;
            g_icon235_img[slot][i] = 0u;
        }
        fn_cip_ctor(param, w, h, 0x300);
        fn_cip_arena(param, 0x80u);
        fn_img_ctor(g_icon235_img[slot]);

        if (!fn_create_img(param, g_icon235_img[slot])) {
            fn_img_dtor(g_icon235_img[slot]);
            a7r3_log_hex(id_tags[slot], 0UL);
            continue;
        }

        res_id = fn_img_resid(g_icon235_img[slot]);
        sys_img = fn_img_sys(g_icon235_img[slot]);
        if (!res_id || !sys_img || !a7r3_pm_readable(sys_img, 32u)) {
            fn_img_detach(g_icon235_img[slot]);
            fn_img_dtor(g_icon235_img[slot]);
            a7r3_log_hex(id_tags[slot], 0UL);
            continue;
        }

        render_235_menu_icon_gfx(fn_clr_all, fn_clr_rect, sys_img, w, h, (slot == 3u) ? 1 : 0);

        g_icon235_valid[slot] = 1;
        g_icon235_resid[slot] = res_id;
        if (slot < 3u)
            g_aspect235_recs[1u + slot].value = res_id;
        a7r3_dsb();
        a7r3_log_hex(id_tags[slot], (unsigned long)res_id);
    }

    if (g_icon235_valid[0] && g_icon235_valid[3])
        vu2_patch_key14_235_tables(g_icon235_resid[0], g_icon235_resid[3]);
    else if (g_icon235_valid[0])
        vu2_patch_key14_235_tables(g_icon235_resid[0], g_icon235_resid[0]);
}

__attribute__((naked, noinline, target("arm")))
static int vu2_pbias_body_tramp(void *self __attribute__((unused)),
                                const char *model_name __attribute__((unused)))
{
    __asm__ volatile (
        "stmdb sp!, {r4, r5, r6, r7, r8, r9, sl, fp, lr}\n\t"
        "sub   sp, sp, #0x74\n\t"
        "add   r7, sp, #8\n\t"
        "ldr   ip, 1f\n\t"
        "3:\n\t"
        "add   ip, pc, ip\n\t"
        "ldr   ip, [ip]\n\t"
        "bx    ip\n\t"
        ".align 2\n\t"
        "1: .word g_vu2_pbias_body_resume - (3b + 8)\n\t"
    );
}

__attribute__((noinline))
static int vu2_pbias_body_hook(void *self, const char *model_name)
{
    int rc = vu2_pbias_body_tramp(self, model_name);
    if (rc != 0 && self && g_vu2_pas_icon_set_img &&
        a7r3_pm_readable(self, VU2_PBIAS_MODE_OFF + 4u)) {
        uint8_t *pas_icon = (uint8_t *)self + VU2_PBIAS_CHILD_ASPECT_OFF;
        uint32_t cur_res = *(const uint32_t *)(pas_icon + VU2_PAS_ICON_RESID_OFF);
        if (cur_res == VU2_RES_PB_ASPECT_4_3 ||
            cur_res == VU2_RES_PB_ASPECT_16_9 ||
            cur_res == VU2_RES_PB_ASPECT_3_2 ||
            cur_res == VU2_RES_PB_ASPECT_1_1) {
            uint32_t mode = *(const uint32_t *)((const uint8_t *)self + VU2_PBIAS_MODE_OFF);
            int kind = 0;

            if (mode == 0u) {
                /* Auto Review / StillRec preview */
                if (g_aspect43_enabled) {
                    if (a7r3_aspect43_is_235_active())
                        kind = 2;
                    else if (a7r3_aspect43_is_11_active())
                        kind = 1;
                }
            } else if (mode == 1u) {
                /* Playback (Single, Burst Group Cover, Inside Burst, Histogram):
                 * Query exact current photo (w, h) synchronously from model param 0xd0c
                 * so transitions between Burst Groups and Standalone photos never flash 4:3. */
                int got_dims = 0;
                if (model_name && g_vu2_ps_ctor && g_vu2_ps_dtor &&
                    g_vu2_wgt_get_mparam && g_vu2_ps_find_struct && g_vu2_param_get_ptr) {
                    uint32_t pl_buf[6];
                    g_vu2_ps_ctor(pl_buf, 0);
                    if (g_vu2_wgt_get_mparam(self, model_name, 0xd0cu, pl_buf, 0) != 0) {
                        void *p_ent = g_vu2_ps_find_struct(pl_buf, 0x11fffe3au);
                        if (p_ent) {
                            const uint8_t *p_dat = (const uint8_t *)g_vu2_param_get_ptr(p_ent);
                            if (p_dat && a7r3_pm_readable(p_dat, 0x20u)) {
                                uint32_t mw = *(const uint32_t *)(p_dat + 0x0cu);
                                uint32_t mh = *(const uint32_t *)(p_dat + 0x10u);
                                if (mw >= 360u && mh >= 360u) {
                                    got_dims = 1;
                                    if (is_235_photo_dims(mw, mh))
                                        kind = 2;
                                    else if (is_11_photo_dims(mw, mh))
                                        kind = 1;
                                }
                            }
                        }
                    }
                    g_vu2_ps_dtor(pl_buf);
                }
                if (!got_dims) {
                    int fp_kind = g_mpr_fp_pb_kind;
                    if (fp_kind >= 0) {
                        kind = fp_kind;
                    } else {
                        unsigned mw = 0u, mh = 0u;
                        (void)a7r3_pb_focus_main_info(&mw, &mh, NULL, NULL);
                        if (is_235_photo_dims(mw, mh))
                            kind = 2;
                        else if (is_11_photo_dims(mw, mh))
                            kind = 1;
                    }
                }
            }

            if (kind == 2) {
                ensure_235_menu_icons_on_ui();
                if (g_icon235_valid[4] && g_icon235_resid[4] != 0u)
                    g_vu2_pas_icon_set_img(pas_icon, g_icon235_resid[4]);
            } else if (kind == 1 && cur_res != VU2_RES_PB_ASPECT_1_1) {
                g_vu2_pas_icon_set_img(pas_icon, VU2_RES_PB_ASPECT_1_1);
            }
        }
    }
    return rc;
}

static void vu2_pbias_body_patch_apply(unsigned long vu2_base)
{
    static const uint16_t orig_hw[4] = { 0xe92du, 0x4ff0u, 0xb09du, 0xaf02u };
    uint16_t patch_hw[4];
    uint32_t fn;
    unsigned long site, page;
    volatile uint16_t *p;
    int already = 1, matches_orig = 1;
    unsigned i;

    if (!vu2_base) {
        a7r3_log_hex("SDK_ASPECT43_PBIAS_BODY=", 0UL);
        return;
    }

    site = vu2_base + VU2_PBIAS_BODY_OFF;
    if (!a7r3_pm_readable((const void *)site, 8u)) {
        a7r3_log_hex("SDK_ASPECT43_PBIAS_BODY=", 0UL);
        return;
    }

    fn = (uint32_t)(uintptr_t)&vu2_pbias_body_hook;
    patch_hw[0] = 0xf8dfu;
    patch_hw[1] = 0xf000u;
    patch_hw[2] = (uint16_t)(fn & 0xffffu);
    patch_hw[3] = (uint16_t)(fn >> 16);

    p = (volatile uint16_t *)site;
    for (i = 0u; i < 4u; i++) {
        if (p[i] != orig_hw[i]) matches_orig = 0;
        if (p[i] != patch_hw[i]) already = 0;
    }
    if (already) {
        g_vu2_pas_icon_set_img  = (vu2_pas_icon_set_img_fn)(uintptr_t)(vu2_base + VU2_PAS_ICON_SET_IMG_OFF);
        g_vu2_wgt_get_mparam    = (vu2_wgt_get_mparam_fn)(uintptr_t)(vu2_base + VU2_WGT_GET_MODEL_PARAM_OFF);
        g_vu2_ps_find_struct    = (vu2_ps_find_struct_fn)(uintptr_t)(vu2_base + VU2_PS_FIND_STRUCT_OFF);
        g_vu2_param_get_ptr     = (vu2_param_get_ptr_fn)(uintptr_t)(vu2_base + VU2_PARAM_GET_PTR_OFF);
        g_vu2_pbias_body_resume = (uint32_t)(vu2_base + VU2_PBIAS_BODY_RESUME_OFF);
        a7r3_dsb();
        g_vu2_pbias_body_site = site;
        g_vu2_pbias_body_patched = 1;
        a7r3_log_hex("SDK_ASPECT43_PBIAS_BODY=", 1UL);
        return;
    }
    if (!matches_orig) {
        a7r3_log_hex("SDK_ASPECT43_PBIAS_BODY=", 0UL);
        return;
    }

    g_vu2_pas_icon_set_img  = (vu2_pas_icon_set_img_fn)(uintptr_t)(vu2_base + VU2_PAS_ICON_SET_IMG_OFF);
    g_vu2_wgt_get_mparam    = (vu2_wgt_get_mparam_fn)(uintptr_t)(vu2_base + VU2_WGT_GET_MODEL_PARAM_OFF);
    g_vu2_ps_find_struct    = (vu2_ps_find_struct_fn)(uintptr_t)(vu2_base + VU2_PS_FIND_STRUCT_OFF);
    g_vu2_param_get_ptr     = (vu2_param_get_ptr_fn)(uintptr_t)(vu2_base + VU2_PARAM_GET_PTR_OFF);
    g_vu2_pbias_body_resume = (uint32_t)(vu2_base + VU2_PBIAS_BODY_RESUME_OFF);
    a7r3_dsb();

    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) != 0L) {
        g_vu2_pbias_body_resume = 0u;
        a7r3_log_hex("SDK_ASPECT43_PBIAS_BODY=", 0UL);
        return;
    }
    for (i = 0u; i < 4u; i++)
        p[i] = patch_hw[i];
    a7r3_dsb();
    (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
    (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);

    g_vu2_pbias_body_site = site;
    g_vu2_pbias_body_patched = 1;
    a7r3_log_hex("SDK_ASPECT43_PBIAS_BODY=", 1UL);
}

static void vu2_pbias_body_patch_restore(void)
{
    static const uint16_t orig_hw[4] = { 0xe92du, 0x4ff0u, 0xb09du, 0xaf02u };
    unsigned long site, page;
    volatile uint16_t *p;
    unsigned i;

    if (!g_vu2_pbias_body_patched || !g_vu2_pbias_body_site)
        return;

    site = g_vu2_pbias_body_site;
    page = site & ~0xfffUL;
    if (a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RWX) == 0L) {
        p = (volatile uint16_t *)site;
        for (i = 0u; i < 4u; i++)
            p[i] = orig_hw[i];
        a7r3_dsb();
        (void)a7r3_sys3(LIBMPR_SYS_CACHEFLUSH, (long)site, (long)(site + 8u), 0L);
        (void)a7r3_sys3(LIBMPR_SYS_MPROTECT, (long)page, 0x1000L, LIBMPR_PROT_RX);
    }
    g_vu2_pbias_body_patched = 0;
    g_vu2_pbias_body_site = 0UL;
    g_vu2_pbias_body_resume = 0u;
    g_vu2_pas_icon_set_img = NULL;
    g_vu2_wgt_get_mparam = NULL;
    g_vu2_ps_find_struct = NULL;
    g_vu2_param_get_ptr = NULL;
}

static void destroy_235_menu_icons(void)
{
    unsigned slot;

    vu2_restore_key14_235_tables();

    for (slot = 0u; slot < 3u; slot++)
        g_aspect235_recs[1u + slot].value = g_icon235_donors[slot];
    a7r3_dsb();

    if (g_obj_base) {
        obj_imgdata_detach_fn fn_img_detach =
            (obj_imgdata_detach_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_DETACH_OFF);
        obj_imgdata_dtor_fn fn_img_dtor =
            (obj_imgdata_dtor_fn)(uintptr_t)(g_obj_base + OBJ_IMGDATA_DTOR_OFF);
        for (slot = 0u; slot < ICON235_SLOT_COUNT; slot++) {
            if (g_icon235_valid[slot]) {
                fn_img_detach(g_icon235_img[slot]);
                fn_img_dtor(g_icon235_img[slot]);
                g_icon235_valid[slot] = 0;
                g_icon235_resid[slot] = 0u;
            }
        }
    }
    g_icon235_tried = 0;
}

static void init_aspect_child(struct aspect43_cmn_node *dst,
                              const struct aspect43_cmn_node *tmpl,
                              struct aspect43_cmn_node *parent,
                              int child_depth,
                              const void *props,
                              int order_idx)
{
    dst->vptr = tmpl->vptr;
    dst->children = NULL;
    dst->count = 0;
    dst->properties = props;
    dst->parent = parent;
    dst->depth = child_depth;
    dst->selected = -1;
    dst->selectable = order_idx;
    dst->physical = order_idx;
    dst->state = 1u;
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
    {
        unsigned free_idx = ASPECT_PATCH_MAX;
        int found = 0;
        for (i = 0u; i < ASPECT_PATCH_MAX; i++) {
            if (g_aspect_slots[i].node == node) {
                found = 1;
                break;
            }
            if (!g_aspect_slots[i].node && free_idx == ASPECT_PATCH_MAX)
                free_idx = i;
        }
        if (g_aspect43_enabled && node->count == 2 && !found && free_idx < ASPECT_PATCH_MAX) {
            int child_depth = (c0->depth > 0) ? c0->depth : (node->depth + 1);
            slot = &g_aspect_slots[free_idx];
            slot->node = node;
            slot->orig_children = node->children;
            slot->orig_count = node->count;

            init_aspect_child(&slot->node43, c0, node, child_depth,
                              (const void *)(g_cc_base + CC_ASPECT_4_3_PROPS_OFF), 3);
            init_aspect_child(&slot->node11, c0, node, child_depth,
                              (const void *)(g_cc_base + CC_ASPECT_1_1_PROPS_OFF), 4);
            init_aspect_child(&slot->node235, c0, node, child_depth,
                              &g_aspect235_props, 5);

            /* All 5 aspect ratios coexist natively: 3:2, 16:9, 4:3, 1:1, 2.35:1 */
            slot->children5[0] = (void *)c0;
            slot->children5[1] = (void *)c1;
            slot->children5[2] = &slot->node43;
            slot->children5[3] = &slot->node11;
            slot->children5[4] = &slot->node235;

            a7r3_dsb();
            node->children = slot->children5;
            a7r3_dsb();
            node->count = 5;
            a7r3_dsb();
        }
    }
    node_lock_release();
}

static void size_upgrade_node(struct aspect43_cmn_node *node)
{
    static const unsigned long stock_extra_offs[12] = {
        /* 4:3 (6) */
        CC_SIZE_L_38M_PROPS_OFF,
        CC_SIZE_M_16M_PROPS_OFF,
        CC_SIZE_S_9_4M_PROPS_OFF,
        CC_SIZE_L_16M_PROPS_OFF,
        CC_SIZE_M_9M_PROPS_OFF,
        CC_SIZE_S_4_0M_PROPS_OFF,
        /* 1:1 (6) */
        CC_SIZE_L_28M_PROPS_OFF,
        CC_SIZE_M_12M_PROPS_OFF,
        CC_SIZE_S_7_1M_PROPS_OFF,
        CC_SIZE_APSC_L_12M_PROPS_OFF,
        CC_SIZE_APSC_M_7_1M_PROPS_OFF,
        CC_SIZE_APSC_S_3_0M_PROPS_OFF,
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
    {
        unsigned free_idx = SIZE_PATCH_MAX;
        int found = 0;
        for (i = 0u; i < SIZE_PATCH_MAX; i++) {
            if (g_size_slots[i].node == node) {
                found = 1;
                break;
            }
            if (!g_size_slots[i].node && free_idx == SIZE_PATCH_MAX)
                free_idx = i;
        }
        if (g_aspect43_enabled && node->count == 12 && !found && free_idx < SIZE_PATCH_MAX) {
            int child_depth = (c0->depth > 0) ? c0->depth : (node->depth + 1);
            slot = &g_size_slots[free_idx];
            slot->node = node;
            slot->orig_children = node->children;
            slot->orig_count = node->count;

            for (k = 0u; k < 12u; k++)
                slot->children30[k] = node->children[k];

            for (k = 0u; k < SIZE_EXTRA_CNT; k++) {
                struct aspect43_cmn_node *dst = &slot->extra[k];
                const void *props_ptr = (k < 12u)
                    ? (const void *)(g_cc_base + stock_extra_offs[k])
                    : (const void *)&g_size235_props[k - 12u];
                dst->vptr = c0->vptr;
                dst->children = NULL;
                dst->count = 0;
                dst->properties = props_ptr;
                dst->parent = node;
                dst->depth = child_depth;
                dst->selected = -1;
                dst->selectable = (c0->selectable > 0) ? (12 + 1 + (int)k) : c0->selectable;
                dst->physical = (c0->physical > 0) ? (12 + 1 + (int)k) : c0->physical;
                dst->state = c0->state ? c0->state : 1u;
                slot->children30[12u + k] = dst;
            }

            a7r3_dsb();
            node->children = slot->children30;
            a7r3_dsb();
            node->count = (int)(12u + SIZE_EXTRA_CNT);
            a7r3_dsb();
        }
    }
    node_lock_release();
}

/* ---- viewUnified2 StlImageAspectRatio Element vtable hooks ---- */

__attribute__((noinline))
static int aspect_elem_get_value_hook(void *elem, int *out_val)
{
    int rc = g_real_aspect_elem_getval(elem, out_val);
    if (rc && out_val && g_aspect43_enabled) {
        if (g_aspect235_active && *out_val == ASPECT_MENU_VAL_16_9)
            *out_val = ASPECT_MENU_VAL_235_1;
        else if (g_aspect11_active && *out_val == ASPECT_MENU_VAL_4_3)
            *out_val = ASPECT_MENU_VAL_1_1;
    }
    return rc;
}

__attribute__((noinline))
static int aspect_elem_is_grayout_val_hook(void *elem, int val)
{
    if (g_aspect43_enabled) {
        if (val == ASPECT_MENU_VAL_235_1)
            return g_real_aspect_elem_grayval(elem, ASPECT_MENU_VAL_16_9);
        if (val == ASPECT_MENU_VAL_1_1)
            return g_real_aspect_elem_grayval(elem, ASPECT_MENU_VAL_4_3);
    }
    return g_real_aspect_elem_grayval(elem, val);
}

__attribute__((noinline))
static int aspect_elem_set_value_hook(void *elem, int val)
{
    int cur_be = -1;
    int rc;

    if (!g_aspect43_enabled)
        return g_real_aspect_elem_setval(elem, val);

    if (val == ASPECT_MENU_VAL_235_1) {
        int was_235 = g_aspect235_active;
        if (g_aspect11_active)
            (void)set_11_active(0);
        (void)g_real_aspect_elem_getval(elem, &cur_be);
        if (set_235_active(1) != 0)
            return 0;
        if (cur_be == ASPECT_MENU_VAL_16_9) {
            /* Force RTOS SetStillFormat reload when switching 16:9 -> 2.35:1 */
            (void)g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_3_2);
            a7r3_nanosleep_ms(40u);
        }
        rc = g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_16_9);
        if (!rc && !was_235)
            (void)set_235_active(0);
        a7r3_frame_mask_ui_pulse();
        return rc;
    }

    if (val == ASPECT_MENU_VAL_1_1) {
        int was_11 = g_aspect11_active;
        if (g_aspect235_active)
            (void)set_235_active(0);
        (void)g_real_aspect_elem_getval(elem, &cur_be);
        if (set_11_active(1) != 0)
            return 0;
        if (cur_be == ASPECT_MENU_VAL_4_3) {
            /* Force RTOS SetStillFormat reload when switching 4:3 -> 1:1 */
            (void)g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_3_2);
            a7r3_nanosleep_ms(40u);
        }
        rc = g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_4_3);
        if (!rc && !was_11)
            (void)set_11_active(0);
        a7r3_frame_mask_ui_pulse();
        return rc;
    }

    if (val == ASPECT_MENU_VAL_16_9) {
        if (g_aspect11_active)
            (void)set_11_active(0);
        if (g_aspect235_active) {
            (void)set_235_active(0);
            /* Force RTOS SetStillFormat reload when switching 2.35:1 -> 16:9 */
            (void)g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_3_2);
            a7r3_nanosleep_ms(40u);
        }
        rc = g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_16_9);
        a7r3_frame_mask_ui_pulse();
        return rc;
    }

    if (val == ASPECT_MENU_VAL_4_3) {
        if (g_aspect235_active)
            (void)set_235_active(0);
        if (g_aspect11_active) {
            (void)set_11_active(0);
            /* Force RTOS SetStillFormat reload when switching 1:1 -> 4:3 */
            (void)g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_3_2);
            a7r3_nanosleep_ms(40u);
        }
        rc = g_real_aspect_elem_setval(elem, ASPECT_MENU_VAL_4_3);
        a7r3_frame_mask_ui_pulse();
        return rc;
    }

    if (g_aspect235_active)
        (void)set_235_active(0);
    if (g_aspect11_active)
        (void)set_11_active(0);
    rc = g_real_aspect_elem_setval(elem, val);
    a7r3_frame_mask_ui_pulse();
    return rc;
}

/* ---- viewUnified2 StillImageSize Element vtable hooks ---- */

static int size_custom_mode(void *elem)
{
    int asp;

    if (!g_aspect43_enabled || !g_size_get_aspect || !g_size_get_apsc)
        return 0;
    asp = g_size_get_aspect(elem);
    if (asp == 0)
        return g_aspect11_active ? 2 : 1; /* 1:1 (multiplexed) or 4:3 */
    if (asp == 2 && g_aspect235_active)
        return 3; /* 2.35:1 (multiplexed) */
    return 0;
}

__attribute__((noinline))
static int size_elem_is_disable_val_hook(void *elem, int val)
{
    int mode;
    if (g_size_setval_bypass)
        return g_real_size_elem_disval(elem, val);
    mode = size_custom_mode(elem);
    if (mode != 0) {
        int apsc = g_size_get_apsc(elem);
        if (mode == 1) { /* 4:3 */
            if (apsc == 0)
                return (val == 0x5b || val == 0x5d || val == 0x5e) ? 0 : 1;
            if (apsc == 1)
                return (val == 0x09 || val == 0x3c || val == 0x67) ? 0 : 1;
            return 1;
        }
        if (mode == 2) { /* 1:1 */
            if (apsc == 0)
                return (val == 0x5c || val == 0x12 || val == 0x5f) ? 0 : 1;
            if (apsc == 1)
                return (val == 0x4d || val == 0x61 || val == 0x54) ? 0 : 1;
            return 1;
        }
        if (mode == 3) { /* 2.35:1 */
            if (apsc == 0)
                return (val == SIZE_VAL_235_FF_L || val == SIZE_VAL_235_FF_M ||
                        val == SIZE_VAL_235_FF_S) ? 0 : 1;
            if (apsc == 1)
                return (val == SIZE_VAL_235_AP_L || val == SIZE_VAL_235_AP_M ||
                        val == SIZE_VAL_235_AP_S) ? 0 : 1;
            return 1;
        }
    }
    if (g_aspect43_enabled && val >= SIZE_VAL_235_FF_L && val <= SIZE_VAL_235_AP_S)
        return 1;
    return g_real_size_elem_disval(elem, val);
}

__attribute__((noinline))
static int size_elem_is_grayout_val_hook(void *elem, int val)
{
    if (g_size_setval_bypass)
        return g_real_size_elem_grayval(elem, val);
    if (size_custom_mode(elem) != 0) {
        if (g_size_is_grayout && g_size_is_grayout(elem))
            return 1;
        return size_elem_is_disable_val_hook(elem, val);
    }
    if (g_aspect43_enabled && val >= SIZE_VAL_235_FF_L && val <= SIZE_VAL_235_AP_S)
        return 1;
    return g_real_size_elem_grayval(elem, val);
}

__attribute__((noinline))
static int size_elem_get_value_hook(void *elem, int *out_val)
{
    int mode;
    if (g_size_setval_bypass)
        return g_real_size_elem_getval(elem, out_val);
    mode = size_custom_mode(elem);
    if (mode == 0)
        return g_real_size_elem_getval(elem, out_val);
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
            static const int ff43[3]    = { 0x5b, 0x5d, 0x5e };
            static const int ap43[3]    = { 0x09, 0x3c, 0x67 };
            static const int ff11[3]    = { 0x5c, 0x12, 0x5f };
            static const int ap11[3]    = { 0x4d, 0x61, 0x54 };
            static const int ff235[3]   = { SIZE_VAL_235_FF_L, SIZE_VAL_235_FF_M, SIZE_VAL_235_FF_S };
            static const int ap235[3]   = { SIZE_VAL_235_AP_L, SIZE_VAL_235_AP_M, SIZE_VAL_235_AP_S };
            int apsc = g_size_get_apsc(elem);

            if (mode == 1)
                *out_val = (apsc == 0) ? ff43[lms] : (apsc == 1) ? ap43[lms] : -1;
            else if (mode == 2)
                *out_val = (apsc == 0) ? ff11[lms] : (apsc == 1) ? ap11[lms] : -1;
            else
                *out_val = (apsc == 0) ? ff235[lms] : (apsc == 1) ? ap235[lms] : -1;
            if (*out_val < 0)
                return 0;
        }
    }
    return 1;
}

__attribute__((noinline))
static int size_elem_set_value_hook(void *elem, int val)
{
    if (g_aspect43_enabled && val >= SIZE_VAL_235_FF_L && val <= SIZE_VAL_235_AP_S &&
        g_size_val_for_lms) {
        int lms = (val >= SIZE_VAL_235_AP_L)
            ? (val - SIZE_VAL_235_AP_L)
            : (val - SIZE_VAL_235_FF_L);
        int mapped = g_size_val_for_lms(elem, lms);
        int rc;
        if (mapped < 0 || mapped == 0x69)
            return 0;
        g_size_setval_bypass = 1;
        a7r3_dsb();
        rc = g_real_size_elem_setval(elem, mapped);
        g_size_setval_bypass = 0;
        a7r3_dsb();
        return rc;
    }
    return g_real_size_elem_setval(elem, val);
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
    for (i = 0u; i < ASPECT_PATCH_MAX; i++) {
        struct aspect43_cmn_node *node = g_aspect_slots[i].node;
        if (node && a7r3_pm_writable(node, sizeof(*node))) {
            if (node->selected >= g_aspect_slots[i].orig_count)
                node->selected = 0;
            node->count = g_aspect_slots[i].orig_count;
            a7r3_dsb();
            node->children = g_aspect_slots[i].orig_children;
            a7r3_dsb();
        }
        g_aspect_slots[i].node = NULL;
    }

    for (i = 0u; i < SIZE_PATCH_MAX; i++) {
        struct aspect43_cmn_node *node = g_size_slots[i].node;
        if (node && a7r3_pm_writable(node, sizeof(*node))) {
            if (node->selected >= g_size_slots[i].orig_count)
                node->selected = 0;
            node->count = g_size_slots[i].orig_count;
            a7r3_dsb();
            node->children = g_size_slots[i].orig_children;
            a7r3_dsb();
        }
        g_size_slots[i].node = NULL;
    }
    node_lock_release();
}

static void aspect_cleanup_before_dtor(struct aspect43_cmn_node *self)
{
    unsigned i;
    int k;

    if (!self)
        return;

    node_lock_acquire();
    for (i = 0u; i < ASPECT_PATCH_MAX; i++) {
        if (g_aspect_slots[i].node == self) {
            if (a7r3_pm_writable(self, sizeof(*self))) {
                self->count = g_aspect_slots[i].orig_count;
                a7r3_dsb();
                self->children = g_aspect_slots[i].orig_children;
                a7r3_dsb();
            }
            g_aspect_slots[i].node = NULL;
            node_lock_release();
            return;
        }
    }

    /* Handle clones whose children[] was shallow-copied from an upgraded node */
    if (a7r3_pm_readable(self, sizeof(*self)) &&
        self->children && self->count > 0 && self->count <= 64 &&
        a7r3_pm_writable(self->children, (size_t)self->count * sizeof(void *))) {
        uintptr_t lo = (uintptr_t)&g_aspect_slots[0];
        uintptr_t hi = (uintptr_t)&g_aspect_slots[ASPECT_PATCH_MAX];
        for (k = 0; k < self->count; k++) {
            uintptr_t p = (uintptr_t)self->children[k];
            if (p >= lo && p < hi)
                self->children[k] = NULL;
        }
        a7r3_dsb();
    }
    node_lock_release();
}

static void size_cleanup_before_dtor(struct aspect43_cmn_node *self)
{
    unsigned i;
    int k;

    if (!self)
        return;

    node_lock_acquire();
    for (i = 0u; i < SIZE_PATCH_MAX; i++) {
        if (g_size_slots[i].node == self) {
            if (a7r3_pm_writable(self, sizeof(*self))) {
                self->count = g_size_slots[i].orig_count;
                a7r3_dsb();
                self->children = g_size_slots[i].orig_children;
                a7r3_dsb();
            }
            g_size_slots[i].node = NULL;
            node_lock_release();
            return;
        }
    }

    if (a7r3_pm_readable(self, sizeof(*self)) &&
        self->children && self->count > 0 && self->count <= 64 &&
        a7r3_pm_writable(self->children, (size_t)self->count * sizeof(void *))) {
        uintptr_t lo = (uintptr_t)&g_size_slots[0];
        uintptr_t hi = (uintptr_t)&g_size_slots[SIZE_PATCH_MAX];
        for (k = 0; k < self->count; k++) {
            uintptr_t p = (uintptr_t)self->children[k];
            if (p >= lo && p < hi)
                self->children[k] = NULL;
        }
        a7r3_dsb();
    }
    node_lock_release();
}

__attribute__((noinline))
static void *aspect_d1_hook(struct aspect43_cmn_node *self)
{
    aspect_cleanup_before_dtor(self);
    return g_real_aspect_d1(self);
}

__attribute__((noinline))
static void *aspect_d0_hook(struct aspect43_cmn_node *self)
{
    aspect_cleanup_before_dtor(self);
    return g_real_aspect_d0(self);
}

__attribute__((noinline))
static void *size_d1_hook(struct aspect43_cmn_node *self)
{
    size_cleanup_before_dtor(self);
    return g_real_size_d1(self);
}

__attribute__((noinline))
static void *size_d0_hook(struct aspect43_cmn_node *self)
{
    size_cleanup_before_dtor(self);
    return g_real_size_d0(self);
}

__attribute__((noinline))
static int aspect_getsub_hook(struct aspect43_cmn_node *self,
                              void ***out_children, int *out_count)
{
    if (g_aspect43_enabled && self && g_cc_base) {
        ensure_235_menu_icons_on_ui();
        if (self->count == 2 &&
            self->properties == (const void *)(g_cc_base + CC_ASPECT_ROOT_PROPS_OFF)) {
            aspect_upgrade_node(self);
        }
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
    unsigned long bkp_base, mpr_base, libmpr_base, obj_base, cc_base, biz_base, vu2_base;
    volatile unsigned long *vt_slot;
    long rc, rc11, rc235;

    if (g_aspect43_installed)
        return 0;

    bkp_base    = a7r3_mod_base("/libbackup.so");
    biz_base    = a7r3_mod_base("/libBizFw.so");
    mpr_base    = a7r3_mod_base("/libmprctrl.so");
    libmpr_base = a7r3_mod_base("/libmpr.so");
    obj_base    = a7r3_mod_base("/libObj.so");
    cc_base     = a7r3_mod_base("/CautionConfig.so");
    vu2_base    = a7r3_mod_base("/viewUnified2.so");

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
    g_obj_base = obj_base;
    g_vu2_base = vu2_base;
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

    vt_slot = (volatile unsigned long *)(cc_base + CC_ASPECT_VTABLE_D1_SLOT);
    if (a7r3_pm_writable((const void *)vt_slot, 4u) &&
        *vt_slot == (cc_base + CC_ASPECT_D1_REAL)) {
        g_orig_aspect_d1 = *vt_slot;
        g_real_aspect_d1 = (cmn_dtor_fn)(uintptr_t)(*vt_slot);
        a7r3_dsb();
        *vt_slot = (unsigned long)(uintptr_t)&aspect_d1_hook;
        a7r3_dsb();
        g_aspect_d1_slot = vt_slot;
    }

    vt_slot = (volatile unsigned long *)(cc_base + CC_ASPECT_VTABLE_D0_SLOT);
    if (a7r3_pm_writable((const void *)vt_slot, 4u) &&
        *vt_slot == (cc_base + CC_ASPECT_D0_REAL)) {
        g_orig_aspect_d0 = *vt_slot;
        g_real_aspect_d0 = (cmn_dtor_fn)(uintptr_t)(*vt_slot);
        a7r3_dsb();
        *vt_slot = (unsigned long)(uintptr_t)&aspect_d0_hook;
        a7r3_dsb();
        g_aspect_d0_slot = vt_slot;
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

    vt_slot = (volatile unsigned long *)(cc_base + CC_SIZE_VTABLE_D1_SLOT);
    if (a7r3_pm_writable((const void *)vt_slot, 4u) &&
        *vt_slot == (cc_base + CC_SIZE_D1_REAL)) {
        g_orig_size_d1 = *vt_slot;
        g_real_size_d1 = (cmn_dtor_fn)(uintptr_t)(*vt_slot);
        a7r3_dsb();
        *vt_slot = (unsigned long)(uintptr_t)&size_d1_hook;
        a7r3_dsb();
        g_size_d1_slot = vt_slot;
    }

    vt_slot = (volatile unsigned long *)(cc_base + CC_SIZE_VTABLE_D0_SLOT);
    if (a7r3_pm_writable((const void *)vt_slot, 4u) &&
        *vt_slot == (cc_base + CC_SIZE_D0_REAL)) {
        g_orig_size_d0 = *vt_slot;
        g_real_size_d0 = (cmn_dtor_fn)(uintptr_t)(*vt_slot);
        a7r3_dsb();
        *vt_slot = (unsigned long)(uintptr_t)&size_d0_hook;
        a7r3_dsb();
        g_size_d0_slot = vt_slot;
    }

    a7r3_log_hex("SDK_ASPECT43_DTOR_VT=",
                 (g_aspect_d1_slot ? 1UL : 0UL) |
                 (g_aspect_d0_slot ? 2UL : 0UL) |
                 (g_size_d1_slot   ? 4UL : 0UL) |
                 (g_size_d0_slot   ? 8UL : 0UL));

    /* Hook viewUnified2 StlImageAspectRatio element vtable (getValue / isValueGrayedOut / setValue) */
    {
        volatile unsigned long *vt_getval  = (volatile unsigned long *)(vu2_base + VU2_ASPECT_ELEM_VT_GETVAL_SLOT);
        volatile unsigned long *vt_grayval = (volatile unsigned long *)(vu2_base + VU2_ASPECT_ELEM_VT_GRAYVAL_SLOT);
        volatile unsigned long *vt_setval  = (volatile unsigned long *)(vu2_base + VU2_ASPECT_ELEM_VT_SETVAL_SLOT);
        if (a7r3_pm_writable((const void *)vt_getval, 4u) &&
            a7r3_pm_writable((const void *)vt_grayval, 4u) &&
            a7r3_pm_writable((const void *)vt_setval, 4u) &&
            *vt_getval  == (vu2_base + VU2_ASPECT_ELEM_GETVAL_REAL) &&
            *vt_grayval == (vu2_base + VU2_ASPECT_ELEM_GRAYVAL_REAL) &&
            *vt_setval  == (vu2_base + VU2_ASPECT_ELEM_SETVAL_REAL)) {
            g_orig_aspect_elem_getval  = *vt_getval;
            g_orig_aspect_elem_grayval = *vt_grayval;
            g_orig_aspect_elem_setval  = *vt_setval;
            g_real_aspect_elem_getval  = (elem_getval_fn)(uintptr_t)(*vt_getval);
            g_real_aspect_elem_grayval = (elem_qval_fn)(uintptr_t)(*vt_grayval);
            g_real_aspect_elem_setval  = (elem_setval_fn)(uintptr_t)(*vt_setval);

            a7r3_dsb();
            *vt_getval  = (unsigned long)(uintptr_t)&aspect_elem_get_value_hook;
            *vt_grayval = (unsigned long)(uintptr_t)&aspect_elem_is_grayout_val_hook;
            *vt_setval  = (unsigned long)(uintptr_t)&aspect_elem_set_value_hook;
            a7r3_dsb();

            g_aspect_elem_getval_slot  = vt_getval;
            g_aspect_elem_grayval_slot = vt_grayval;
            g_aspect_elem_setval_slot  = vt_setval;
            a7r3_log_hex("SDK_ASPECT43_ASP_VT=", 1UL);
        } else {
            a7r3_log_hex("SDK_ASPECT43_ASP_VT=", 0UL);
        }
    }

    /* Hook viewUnified2 StillImageSize element vtable */
    {
        volatile unsigned long *vt_getval  = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_GETVAL_SLOT);
        volatile unsigned long *vt_grayval = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_GRAYVAL_SLOT);
        volatile unsigned long *vt_disval  = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_DISVAL_SLOT);
        volatile unsigned long *vt_setval  = (volatile unsigned long *)(vu2_base + VU2_SIZE_ELEM_VT_SETVAL_SLOT);
        if (a7r3_pm_writable((const void *)vt_getval, 4u) &&
            a7r3_pm_writable((const void *)vt_grayval, 4u) &&
            a7r3_pm_writable((const void *)vt_disval, 4u) &&
            a7r3_pm_writable((const void *)vt_setval, 4u) &&
            *vt_getval  == (vu2_base + VU2_SIZE_ELEM_GETVAL_REAL) &&
            *vt_grayval == (vu2_base + VU2_SIZE_ELEM_GRAYVAL_REAL) &&
            *vt_disval  == (vu2_base + VU2_SIZE_ELEM_DISVAL_REAL) &&
            *vt_setval  == (vu2_base + VU2_SIZE_ELEM_SETVAL_REAL)) {
            g_size_is_grayout     = (size_elem_query_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_ISGRAY_REAL);
            g_size_is_grayout_hlp = (size_elem_isgray_hlp_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_ISGRAY_HLP_REAL);
            g_size_get_aspect     = (size_elem_query_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_GET_ASPECT_REAL);
            g_size_get_apsc       = (size_elem_query_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_GET_APSC_REAL);
            g_size_val_for_lms    = (size_elem_val_for_lms_fn)(uintptr_t)(vu2_base + VU2_SIZE_ELEM_VAL_FOR_LMS_REAL);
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
            g_orig_size_elem_setval  = *vt_setval;
            g_real_size_elem_getval  = (elem_getval_fn)(uintptr_t)(*vt_getval);
            g_real_size_elem_grayval = (elem_qval_fn)(uintptr_t)(*vt_grayval);
            g_real_size_elem_disval  = (elem_qval_fn)(uintptr_t)(*vt_disval);
            g_real_size_elem_setval  = (elem_setval_fn)(uintptr_t)(*vt_setval);

            a7r3_dsb();
            *vt_getval  = (unsigned long)(uintptr_t)&size_elem_get_value_hook;
            *vt_grayval = (unsigned long)(uintptr_t)&size_elem_is_grayout_val_hook;
            *vt_disval  = (unsigned long)(uintptr_t)&size_elem_is_disable_val_hook;
            *vt_setval  = (unsigned long)(uintptr_t)&size_elem_set_value_hook;
            a7r3_dsb();

            g_size_elem_getval_slot  = vt_getval;
            g_size_elem_grayval_slot = vt_grayval;
            g_size_elem_disval_slot  = vt_disval;
            g_size_elem_setval_slot  = vt_setval;
            a7r3_log_hex("SDK_ASPECT43_SIZE_VT=", 1UL);
        } else {
            a7r3_log_hex("SDK_ASPECT43_SIZE_VT=", 0UL);
        }
    }

    /* Hook ACT_IconImageSizePb (Playback aspect/size icon) to capture runtime screen position */
    {
        volatile unsigned long *vt_d1  = (volatile unsigned long *)(vu2_base + VU2_PBIAS_VT_D1_SLOT);
        volatile unsigned long *vt_d0  = (volatile unsigned long *)(vu2_base + VU2_PBIAS_VT_D0_SLOT);
        volatile unsigned long *vt_upd = (volatile unsigned long *)(vu2_base + VU2_PBIAS_VT_UPDATE_SLOT);
        g_elem_world_pos = (elem_world_pos_fn)(uintptr_t)(obj_base + OBJ_ELEM_GET_WORLD_POS_REAL);
        if (a7r3_pm_writable((const void *)vt_d1, 4u) &&
            a7r3_pm_writable((const void *)vt_d0, 4u) &&
            a7r3_pm_writable((const void *)vt_upd, 4u) &&
            *vt_d1  == (vu2_base + VU2_PBIAS_D1_REAL) &&
            *vt_d0  == (vu2_base + VU2_PBIAS_D0_REAL) &&
            *vt_upd == (vu2_base + VU2_PBIAS_UPDATE_REAL)) {
            g_orig_pbias_d1  = *vt_d1;
            g_orig_pbias_d0  = *vt_d0;
            g_orig_pbias_upd = *vt_upd;
            g_real_pbias_d1  = (pbias_dtor_fn)(uintptr_t)(*vt_d1);
            g_real_pbias_d0  = (pbias_dtor_fn)(uintptr_t)(*vt_d0);
            g_real_pbias_upd = (pbias_update_fn)(uintptr_t)(*vt_upd);
            a7r3_dsb();
            *vt_d1  = (unsigned long)(uintptr_t)&pbias_d1_hook;
            *vt_d0  = (unsigned long)(uintptr_t)&pbias_d0_hook;
            *vt_upd = (unsigned long)(uintptr_t)&pbias_update_hook;
            a7r3_dsb();
            g_pbias_d1_slot  = vt_d1;
            g_pbias_d0_slot  = vt_d0;
            g_pbias_upd_slot = vt_upd;
            a7r3_log_hex("SDK_ASPECT43_PBIAS_VT=", 1UL);
        } else {
            a7r3_log_hex("SDK_ASPECT43_PBIAS_VT=", 0UL);
        }
    }

    /* Copy matched stock megapixel icons (28M / 11M / 6.8M / 3.0M) from CautionConfig.so */
    copy_size_icons_from_cc(g_size235_recs[0], CC_SIZE_L_28M_PROPS_OFF);
    copy_size_icons_from_cc(g_size235_recs[1], CC_SIZE_M_11M_PROPS_OFF);
    copy_size_icons_from_cc(g_size235_recs[2], CC_SIZE_M_6_8M_PROPS_OFF);
    copy_size_icons_from_cc(g_size235_recs[3], CC_SIZE_M_11M_PROPS_OFF);
    copy_size_icons_from_cc(g_size235_recs[4], CC_SIZE_M_6_8M_PROPS_OFF);
    copy_size_icons_from_cc(g_size235_recs[5], CC_SIZE_APSC_S_3_0M_PROPS_OFF);

    /* Raise libmpr.so Playback Panorama ratio threshold from 17/9 (1.89:1) to 3.0:1
     * so 2.35:1 stills are treated as normal photos with full playback zoom, and force
     * true mainPictureSize aspect ratio in StillDecoderFilter::SetPlayStillFrameParam_Helper
     * so 2.35:1 / 1:1 stills render unstretched across ScreenNail and Main decode paths. */
    mpr_pano_patch_apply(libmpr_base);
    mpr_fp_patch_apply(libmpr_base);
    mpr_psi_patch_apply(libmpr_base);
    mpr_dsm_patch_apply(libmpr_base);
    obj_gp_patches_apply(obj_base);
    vu2_pbias_body_patch_apply(vu2_base);

    build_aspect_badges();

    g_aspect43_ready = 1;
    g_aspect43_enabled = rc ? 1 : 0;
    rc11 = aspect43_kcmd(A7R3_ASPECT43_CMD_11_QUERY);
    g_aspect11_active = (g_aspect43_enabled && rc11 > 0L) ? 1 : 0;
    rc235 = aspect43_kcmd(A7R3_ASPECT43_CMD_235_QUERY);
    g_aspect235_active = (g_aspect43_enabled && rc235 > 0L) ? 1 : 0;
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

    a7r3_fb_aspect_badge_hide();
    a7r3_fb_aspect_badge_pump();
    g_badge_shown = 0;
    g_badge_cur_kind = 0;

    vu2_pbias_body_patch_restore();
    obj_gp_patches_restore();
    mpr_dsm_patch_restore();
    mpr_psi_patch_restore();
    mpr_fp_patch_restore();
    mpr_pano_patch_restore();

    if (g_pbias_d1_slot) {
        *g_pbias_d1_slot = g_orig_pbias_d1;
        g_pbias_d1_slot = NULL;
    }
    if (g_pbias_d0_slot) {
        *g_pbias_d0_slot = g_orig_pbias_d0;
        g_pbias_d0_slot = NULL;
    }
    if (g_pbias_upd_slot) {
        *g_pbias_upd_slot = g_orig_pbias_upd;
        g_pbias_upd_slot = NULL;
    }
    g_pb_aspect_wgt = NULL;
    g_pb_aspect_pos_valid = 0;

    if (g_aspect_elem_getval_slot) {
        *g_aspect_elem_getval_slot = g_orig_aspect_elem_getval;
        g_aspect_elem_getval_slot = NULL;
    }
    if (g_aspect_elem_grayval_slot) {
        *g_aspect_elem_grayval_slot = g_orig_aspect_elem_grayval;
        g_aspect_elem_grayval_slot = NULL;
    }
    if (g_aspect_elem_setval_slot) {
        *g_aspect_elem_setval_slot = g_orig_aspect_elem_setval;
        g_aspect_elem_setval_slot = NULL;
    }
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
    if (g_size_elem_setval_slot) {
        *g_size_elem_setval_slot = g_orig_size_elem_setval;
        g_size_elem_setval_slot = NULL;
    }
    if (g_aspect_vt_slot) {
        *g_aspect_vt_slot = g_orig_aspect_getsub;
        g_aspect_vt_slot = NULL;
    }
    if (g_aspect_d1_slot) {
        *g_aspect_d1_slot = g_orig_aspect_d1;
        g_aspect_d1_slot = NULL;
    }
    if (g_aspect_d0_slot) {
        *g_aspect_d0_slot = g_orig_aspect_d0;
        g_aspect_d0_slot = NULL;
    }
    if (g_size_vt_slot) {
        *g_size_vt_slot = g_orig_size_getsub;
        g_size_vt_slot = NULL;
    }
    if (g_size_d1_slot) {
        *g_size_d1_slot = g_orig_size_d1;
        g_size_d1_slot = NULL;
    }
    if (g_size_d0_slot) {
        *g_size_d0_slot = g_orig_size_d0;
        g_size_d0_slot = NULL;
    }
    a7r3_dsb();

    restore_got_slots();
    a7r3_nanosleep_ms(15u);

    destroy_235_menu_icons();

    g_cc_base = 0UL;
    g_bizfw_base = 0UL;
    g_obj_base = 0UL;
    g_vu2_base = 0UL;
    g_mprctrl_base = 0UL;
    g_saved_menu_root = NULL;
    g_aspect11_active = 0;
    g_aspect235_active = 0;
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

int a7r3_aspect43_is_11_active(void)
{
    return (g_aspect43_enabled && g_aspect11_active) ? 1 : 0;
}

int a7r3_aspect43_is_235_active(void)
{
    return (g_aspect43_enabled && g_aspect235_active) ? 1 : 0;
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
        /* Dynamic 2.35:1 ResourceManager icons are created lazily on the Stella UI thread
         * via a7r3_aspect43_ui_pulse / on_menu_root / on_popup_open / aspect_getsub_hook. */
        refresh_canvas_size_table();
        refresh_mprctrl_still_mgr();
        upgrade_known_nodes();
        a7r3_log_hex("SDK_ASPECT43_SET=", 1UL);
    } else {
        /* Revert active 4:3 back to 3:2 while hooks and Backup table are still on. */
        revert_aspect_to_3_2();
        restore_all_nodes();
        g_aspect11_active = 0;
        g_aspect235_active = 0;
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
    if (g_aspect43_enabled) {
        ensure_235_menu_icons_on_ui();
        upgrade_known_nodes();
    }
}

void a7r3_aspect43_on_popup_open(void *node)
{
    struct aspect43_cmn_node *n = (struct aspect43_cmn_node *)node;

    if (!g_aspect43_enabled || !n || !g_cc_base ||
        !a7r3_pm_readable(n, sizeof(*n)))
        return;

    ensure_235_menu_icons_on_ui();

    if (n->properties == (const void *)(g_cc_base + CC_ASPECT_ROOT_PROPS_OFF))
        aspect_upgrade_node(n);
    else if (n->properties == (const void *)(g_cc_base + CC_SIZE_ROOT_PROPS_OFF))
        size_upgrade_node(n);
}

void a7r3_aspect43_ui_pulse(void)
{
    if (!g_aspect43_installed || !g_aspect43_enabled || g_icon235_tried)
        return;
    ensure_235_menu_icons_on_ui();
}

void a7r3_aspect43_tick(void)
{
    int want_kind = 0; /* 0=none, 1=1:1, 2=2.35:1 */
    int want_x = A7R3_ASPECT_BADGE_LV_X;
    int want_y = A7R3_ASPECT_BADGE_LV_Y;
    int want_mode = A7R3_FB_ASPECT_MODE_REPLACE;

    if (!g_aspect43_installed || !g_badges_built)
        return;

    if (a7r3_frame_mask_in_auto_review() &&
        !a7r3_menu_touch_menu_open() &&
        !a7r3_menu_touch_wb_open()) {
        int ar_kind = 0;
        if (a7r3_aspect43_is_235_active())
            ar_kind = 2;
        else if (a7r3_aspect43_is_11_active())
            ar_kind = 1;
        /* When native ACT_IconImageSizePb hook is active with slot 4 icon ready,
         * Auto Review draws the native 47x32 icon directly on the UI thread with zero flash. */
        if (ar_kind != 0 && a7r3_pb_focus_disp_mode() != 1 &&
            !(g_vu2_pbias_body_patched && (ar_kind == 1 || g_icon235_valid[4]))) {
            if (g_pb_aspect_pos_valid) {
                want_kind = ar_kind;
                want_x = g_pb_aspect_x + 3;
                want_y = g_pb_aspect_y + 3;
                if (want_x + A7R3_ASPECT_BADGE_W > (int)A7R3_FB_W)
                    want_x = (int)A7R3_FB_W - A7R3_ASPECT_BADGE_W;
                if (want_y + A7R3_ASPECT_BADGE_H > (int)A7R3_FB_H)
                    want_y = (int)A7R3_FB_H - A7R3_ASPECT_BADGE_H;
                want_mode = A7R3_FB_ASPECT_MODE_REPLACE;
            }
        }
    } else if (a7r3_pb_focus_is_liveview()) {
        g_mpr_fp_pb_kind = -1;
        if (a7r3_disp_has_left_bar() &&
            !a7r3_menu_touch_menu_open() &&
            !a7r3_menu_touch_fn_open() &&
            !a7r3_menu_touch_wb_open()) {
            if (a7r3_aspect43_is_235_active())
                want_kind = 2;
            else if (a7r3_aspect43_is_11_active())
                want_kind = 1;
            want_x = A7R3_ASPECT_BADGE_LV_X;
            want_y = A7R3_ASPECT_BADGE_LV_Y;
            want_mode = A7R3_FB_ASPECT_MODE_REPLACE;
        }
    } else if (a7r3_pb_focus_in_playback() &&
               !a7r3_pb_focus_is_movie() &&
               !a7r3_menu_touch_menu_open()) {
        unsigned mw = 0u, mh = 0u;
        int pb_kind = 0;
        int fp_kind = g_mpr_fp_pb_kind;
        if (fp_kind >= 0) {
            pb_kind = fp_kind;
        } else {
            (void)a7r3_pb_focus_main_info(&mw, &mh, NULL, NULL);
            if (is_235_photo_dims(mw, mh))
                pb_kind = 2;
            else if (is_11_photo_dims(mw, mh))
                pb_kind = 1;
        }
        /* Native ACT_IconImageSizePb hook draws 2.35:1 (slot 4) and 1:1 (0x020ce02b)
         * synchronously on the UI thread; keep OSD pill only as fallback if slot 4 isn't ready. */
        if (pb_kind != 0 &&
            !(g_vu2_pbias_body_patched && (pb_kind == 1 || g_icon235_valid[4]))) {
            int disp = a7r3_pb_focus_disp_mode();
            if (disp != 1) { /* hide on clean no-UI playback screen */
                if (g_pb_aspect_pos_valid) {
                    want_kind = pb_kind;
                    want_x = g_pb_aspect_x + 3;
                    want_y = g_pb_aspect_y + 3;
                    if (want_x + A7R3_ASPECT_BADGE_W > (int)A7R3_FB_W)
                        want_x = (int)A7R3_FB_W - A7R3_ASPECT_BADGE_W;
                    if (want_y + A7R3_ASPECT_BADGE_H > (int)A7R3_FB_H)
                        want_y = (int)A7R3_FB_H - A7R3_ASPECT_BADGE_H;
                    want_mode = A7R3_FB_ASPECT_MODE_REPLACE;
                } else if (disp == 0) {
                    want_kind = pb_kind;
                    want_x = A7R3_ASPECT_BADGE_LV_X;
                    want_y = A7R3_ASPECT_BADGE_LV_Y;
                    want_mode = A7R3_FB_ASPECT_MODE_EMPTY;
                }
            }
        }
    }

    if (want_kind != 0) {
        if (!g_badge_shown || want_kind != g_badge_cur_kind ||
            want_x != g_badge_cur_x || want_y != g_badge_cur_y ||
            want_mode != g_badge_cur_mode) {
            const uint16_t *pix = (want_kind == 2) ? g_badge235_pix : g_badge11_pix;
            if (a7r3_fb_aspect_badge_set(want_x, want_y,
                                         A7R3_ASPECT_BADGE_W, A7R3_ASPECT_BADGE_H,
                                         want_mode, pix) == 0) {
                g_badge_shown = 1;
                g_badge_cur_kind = want_kind;
                g_badge_cur_x = want_x;
                g_badge_cur_y = want_y;
                g_badge_cur_mode = want_mode;
            }
        }
        a7r3_fb_aspect_badge_pump();
    } else if (g_badge_shown) {
        a7r3_fb_aspect_badge_hide();
        a7r3_fb_aspect_badge_pump();
        g_badge_shown = 0;
        g_badge_cur_kind = 0;
    }
}
