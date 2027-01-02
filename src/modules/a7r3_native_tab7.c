#include "a7r3_native_tab7.h"
#include "a7r3_dual_hud.h"
#include "a7r3_input.h"
#include "a7r3_ev_dial.h"
#include "a7r3_menu_touch.h"
#include "a7r3_pb_focus.h"
#include "a7r3_shutter_sfx.h"
#include "a7r3_frame_mask.h"
#include "a7r3_lut.h"
#include "a7r3_lut_view.h"
#include "a7r3_bulb14.h"
#include "a7r3_aspect43.h"
#include "a7r3_staple_track.h"
#include "a7r3_wifi5g.h"
#include "a7r3_pb_wave.h"
#include "a7r3_lv_wave.h"
#include "a7r3_focus_bracket.h"
#include "a7r3_focus_bracket_view.h"
#include "a7r3_radial_menu.h"
#include "a7r3_video_mod.h"
#include "a7r3_display_cal.h"
#include "a7r3_long_exp.h"
#include "a7r3_perf_fix.h"
#include "a7r3_rear_lcd60.h"
#include "a7r3_double_exp.h"
#include "a7r3_liro.h"
#include "a7r3_wb_ext.h"
#include "a7r3_ptp_raw.h"
#include "a7r3_af_limit.h"
#include "a7r3_gyro_log.h"
#include "a7r3_laea5.h"
#include "a7r3_pixel_bin.h"
#include "a7r3_ftp_sync.h"
#include "a7r3_aed_switcher.h"
#include "a7r3_fb.h"
#include "a7r3_aed_boost.h"
#include "a7r3_dof_hud.h"
#include "a7r3_vis_trig.h"
#include "a7r3_astrotracer.h"
#include "a7r3_version.h"
#include "a7r3_raw_overrides.h"
#include "../kmod/a7r3_fl4_abi.h"
#include "a7r3_config.h"
#include "a7r3_sys.h"
#include "a7r3_i18n.h"


struct a7r3_i18n_text_ref {
    const char *literal;
    uint16_t msg_id;
};

static const char *a7r3_i18n_text_ref_get(const struct a7r3_i18n_text_ref *ref)
{
    if (!ref)
        return "?";
    if (ref->msg_id < (uint16_t)A7R3_MSG_COUNT)
        return a7r3_tr((enum a7r3_msg_id)ref->msg_id);
    return ref->literal ? ref->literal : "?";
}
/* Verified A7R3 v3.10 viewUnified2.so & libObj.so offsets */
#define VU2_MENU_ROOT_OFF         0x00a51c60UL
#define VU2_MLT_UPDATE_SLOT       0x008bcb7cUL /* PAS_MenuListTab vtable +0x1ac */
#define VU2_MLT_UPDATE_REAL       0x0056ef3dUL /* Thumb */
#define VU2_MLT_PLACE_WGT_REAL    0x0056d71bUL /* Thumb */
#define VU2_MLT_GET_ROW_CNT_REAL  0x0056d5c3UL /* Thumb: int(mlt*, int cat, int page) */
#define VU2_MLT_TAB_COUNT_OFF     0x1c8u
#define VU2_MLT_TAB_BG_OFF        0x960u
#define VU2_MLT_TAB6_ICON_OFF     0x1840u      /* 0xb80 + 6 * 0x220 */
#define VU2_MLT_TAB6_BAR_OFF      0x2720u      /* 0x1a60 + 6 * 0x220 */
#define GEN_ICON_SET_IMG_VT_IDX   (0x104u / 4u)
#define SONY_TAB_BG_6TAB          0x020cc146u

#define VU2_PROC_MGR_GUARD        0x00a48b0cUL
#define VU2_PROC_MGR_INST         0x00a48b10UL
#define VU2_PROC_MGR_VPTR         0x00867ae0UL
#define PROC_MGR_VT_COPY_WORDS    28u          /* -2 RTTI/offset words + 26 slots */
#define VU2_POPUP_OPEN_GOT        0x008cc46cUL
#define VU2_POPUP_OPEN_REAL       0x0053c8c5UL /* Thumb */
#define VU2_POPUP_OPEN_PLT0       0x00152c38UL /* viewUnified2.so .plt[0] lazy stub */
#define VU2_POPUP_OPEN_FLAG_OFF   0x15ad6u

#define LIBOBJ_TEXT_SETSTR_ID_GOT    0x0121aa9cUL
#define LIBOBJ_TEXT_SETSTR_ID_REAL   0x005dbe09UL /* Thumb */
#define LIBOBJ_TEXT_SETSTR_CSTR_REAL 0x005dbfa1UL /* Thumb */
#define LIBOBJ_ICON_SET_SCALING      0x003cfc4fUL /* Thumb: GEN_Icon::setScalingFlag(bool) */
#define LIBOBJ_ICON_SET_FILTER       0x003cfe91UL /* Thumb: GEN_Icon::setImageFilter(bool) */
#define LIBOBJ_RES_GET_IMG_SIZE      0x005c63e5UL /* Thumb: ResourceManager::getImageSize */

#define SONY_TAB7_BG_NORM            0x0205d9b5u
#define SONY_TAB7_FG_ICON            0x0205cb79u

/* Sony native string / icon IDs reused for ON/OFF option rows */
#define SONY_STR_ON               0x0204e109u
#define SONY_STR_OFF              0x0204e0d2u
#define SONY_ICON_ON              0x020ce47eu
#define SONY_ICON_OFF             0x020ce47cu
#define SONY_STAT_ON              0x020ce47du
#define SONY_STAT_OFF             0x020ce491u

/* Sony native MovieRecordingSetting proc_id (ViewSettingMenu / CautionConfig) */
#define PROC_ID_MOVIE_RECORDING_SETTING 8

/* Custom virtual proc_ids (far above Sony's 0x259 range) */
#define PROC_ID_EXT_BASE          0x7f01
#define PROC_ID_EXT_EV_SHIELD     0x7f01
#define PROC_ID_EXT_DUAL_HUD      0x7f02
#define PROC_ID_EXT_PB_FOCUS      0x7f03
#define PROC_ID_EXT_SFX_ENABLE    0x7f04
#define PROC_ID_EXT_SFX_VOL       0x7f05
#define PROC_ID_EXT_SFX_PREVIEW   0x7f06
#define PROC_ID_EXT_SFX_SELECT    0x7f07
#define PROC_ID_EXT_SFX_RESCAN    0x7f08
#define PROC_ID_EXT_RESET_ALL     0x7f09
#define PROC_ID_EXT_MENU_TOUCH    0x7f0a
#define PROC_ID_EXT_FRAME_MASK       0x7f0b
#define PROC_ID_EXT_FRAME_MASK_STYLE 0x7f0c
#define PROC_ID_EXT_LUT_SELECT       0x7f0d
#define PROC_ID_EXT_LUT_STRENGTH     0x7f0e
#define PROC_ID_EXT_LUT_CONTRAST     0x7f0f
#define PROC_ID_EXT_LUT_SAT          0x7f10
#define PROC_ID_EXT_LUT_FADE         0x7f11
#define PROC_ID_EXT_LUT_RESCAN       0x7f12
#define PROC_ID_EXT_BULB14           0x7f13
#define PROC_ID_EXT_ASPECT43         0x7f14
#define PROC_ID_EXT_WIFI5G           0x7f15
#define PROC_ID_EXT_LUT_HIGHLIGHTS   0x7f16
#define PROC_ID_EXT_LUT_SHADOWS      0x7f17
#define PROC_ID_EXT_LUT_PACK         0x7f18
#define PROC_ID_EXT_LUT_SUBMENU      0x7f19
#define PROC_ID_EXT_SFX_SUBMENU      0x7f1a
#define PROC_ID_EXT_FB_SUBMENU       0x7f1b
#define PROC_ID_EXT_FB_START         0x7f1c
#define PROC_ID_EXT_FB_SHOTS         0x7f1d
#define PROC_ID_EXT_FB_STEP          0x7f1e
#define PROC_ID_EXT_FB_DIR           0x7f1f
#define PROC_ID_EXT_FB_RETURN        0x7f21
#define PROC_ID_EXT_FB_GROUP         0x7f22
#define PROC_ID_EXT_FB_HUD           0x7f4c
#define PROC_ID_EXT_FB_SHORTCUT      0x7f4d
#define PROC_ID_EXT_FB_VIEW_OPEN     0x7f4e
#define PROC_ID_EXT_RADIAL_SHORTCUT  0x7f4f
#define PROC_ID_EXT_VID_SUBMENU      0x7f23
#define PROC_ID_EXT_VID_ENABLE       0x7f24
#define PROC_ID_EXT_VID_OS_MODE      0x7f25
#define PROC_ID_EXT_VID_GOP_MODE     0x7f26
#define PROC_ID_EXT_VID_MAX_TIER     0x7f27
#define PROC_ID_EXT_VID_CODEC        0x7f28
#define PROC_ID_EXT_DISPLAY_CAL      0x7f29
#define PROC_ID_EXT_PERF_FIX         0x7f2a
#define PROC_ID_EXT_LUT_LIVE_PICK    0x7f2b
#define PROC_ID_EXT_LUT_SHORTCUT     0x7f2c
#define PROC_ID_EXT_LUT_SIDE         0x7f2d
#define PROC_ID_EXT_LUT_S1_EXIT      0x7f2e
#define PROC_ID_EXT_DCAL_SUBMENU     0x7f2f
#define PROC_ID_EXT_DCAL_LIVE        0x7f30
#define PROC_ID_EXT_DCAL_TEMP        0x7f31
#define PROC_ID_EXT_DCAL_TINT        0x7f32
#define PROC_ID_EXT_DCAL_SAT         0x7f33
#define PROC_ID_EXT_DCAL_HUE         0x7f34
#define PROC_ID_EXT_DCAL_RGAIN       0x7f35
#define PROC_ID_EXT_DCAL_GGAIN       0x7f36
#define PROC_ID_EXT_DCAL_BGAIN       0x7f37
#define PROC_ID_EXT_DCAL_SAVE_SD     0x7f38
#define PROC_ID_EXT_DCAL_RESET       0x7f39
#define PROC_ID_EXT_DCAL_SHORTCUT    0x7f3a
#define PROC_ID_EXT_DCAL_SIDE        0x7f3b
#define PROC_ID_EXT_DCAL_S1_EXIT     0x7f3c
#define PROC_ID_EXT_DCAL_OPEN_TONE   0x7f94
#define PROC_ID_EXT_DCAL_OPEN_BASIC  0x7f95
#define PROC_ID_EXT_STAPLE           0x7f3d
#define PROC_ID_EXT_CFG_AUTOSAVE     0x7f3e
#define PROC_ID_EXT_CFG_SAVE         0x7f3f
#define PROC_ID_EXT_LONG_EXP         0x7f40
#define PROC_ID_EXT_PB_WAVE          0x7f41
#define PROC_ID_EXT_PBE_SUBMENU      0x7f42
#define PROC_ID_EXT_LUT_MODE         0x7f43
#define PROC_ID_EXT_VID_NR_MODE      0x7f44
#define PROC_ID_EXT_VID_DCV          0x7f45
#define PROC_ID_EXT_REAR_LCD60       0x7f46
#define PROC_ID_EXT_EV_SUBMENU       0x7f47
#define PROC_ID_EXT_EV_HOLD_KEY      0x7f48
#define PROC_ID_EXT_REC_FRAME        0x7f49
#define PROC_ID_EXT_VID_CHROMA       0x7f4a
#define PROC_ID_EXT_LV_WAVE          0x7f4b
#define PROC_ID_EXT_DEXP_SUBMENU     0x7f50
#define PROC_ID_EXT_DEXP_ENABLE      0x7f51
#define PROC_ID_EXT_DEXP_BLEND       0x7f52
#define PROC_ID_EXT_DEXP_GHOST       0x7f53
#define PROC_ID_EXT_DEXP_QUALITY     0x7f54
#define PROC_ID_EXT_DEXP_CLEAR       0x7f55
#define PROC_ID_EXT_DEXP_BROWSE      0x7f56
#define PROC_ID_EXT_DEXP_HIDEKEY     0x7f57
#define PROC_ID_EXT_UI_LANG           0x7f58
#define PROC_ID_EXT_RAWOV_SUBMENU    0x7f59
#define PROC_ID_EXT_RAWOV_ALL        0x7f5a
#define PROC_ID_EXT_RAWOV_PGA        0x7f5b
#define PROC_ID_EXT_RAWOV_LIM28      0x7f5c
#define PROC_ID_EXT_RAWOV_SHD        0x7f5d
#define PROC_ID_EXT_RAWOV_LGA        0x7f5e
#define PROC_ID_EXT_RAWOV_MXCM       0x7f5f /* keep SUBMENU..MXCM contiguous */
#define PROC_ID_EXT_WB_SUBMENU       0x7f60
#define PROC_ID_EXT_WB_MODE          0x7f61
#define PROC_ID_EXT_WB_LOCK          0x7f62
#define PROC_ID_EXT_WB_DAMP          0x7f63
#define PROC_ID_EXT_WB_SAMPLE        0x7f64
#define PROC_ID_EXT_WB_BOX_POS       0x7f65
#define PROC_ID_EXT_WB_CAP_REF       0x7f66
#define PROC_ID_EXT_WB_KELVIN        0x7f67
#define PROC_ID_EXT_WB_TINT          0x7f68
#define PROC_ID_EXT_WB_STRB_R        0x7f69
#define PROC_ID_EXT_WB_STRB_B        0x7f6a
#define PROC_ID_EXT_WB_SAVE_SD       0x7f6b
#define PROC_ID_EXT_WB_LOAD_SD       0x7f6c
#define PROC_ID_EXT_WB_OPEN_VIEW     0x7f6d
#define PROC_ID_EXT_WB_SHORTCUT      0x7f6e
#define PROC_ID_EXT_WB_TAKEOVER      0x7f6f
#define PROC_ID_EXT_WB_WP_ASSIST     0x7f70
#define PROC_ID_EXT_WB_CLAMP         0x7f71
#define PROC_ID_EXT_WB_ZWARM         0x7f72
#define PROC_ID_EXT_WB_ZMID          0x7f73
#define PROC_ID_EXT_WB_ZCOOL         0x7f74
#define PROC_ID_EXT_PTP_RAW          0x7f7e
#define PROC_ID_EXT_LAEA5            0x7f80
#define PROC_ID_EXT_PIXEL_BIN        0x7f81
#define PROC_ID_EXT_VERSION          0x7f82
#define PROC_ID_EXT_VER_VER          0x7f83
#define PROC_ID_EXT_VER_DATE         0x7f84
#define PROC_ID_EXT_VER_AUTHOR       0x7f85
#define PROC_ID_EXT_VER_NOTE         0x7f86
#define PROC_ID_EXT_VER_LOADER       0x7f96
#define PROC_ID_EXT_AF_LIMIT         0x7f98
#define PROC_ID_EXT_AED_MODEL        0x7f97
#define PROC_ID_EXT_FTP_SYNC         0x7f87
#define PROC_ID_EXT_FTP_SCAN         0x7f88
#define PROC_ID_EXT_FTP_SUBMENU      0x7f89
#define PROC_ID_EXT_FTP_STAT_WIFI    0x7f8a
#define PROC_ID_EXT_FTP_STAT_IP      0x7f8b
#define PROC_ID_EXT_FTP_STAT_FTP     0x7f8c
#define PROC_ID_EXT_FTP_STAT_CFG     0x7f8d
#define PROC_ID_EXT_FTP_MODE         0x7f8e
#define PROC_ID_EXT_FTP_CLEAR        0x7f8f
#define PROC_ID_EXT_VIS_TRIG_MODE    0x7f90
#define PROC_ID_EXT_VIS_TRIG_SENS    0x7f91
#define PROC_ID_EXT_VIS_TRIG_SUBMENU 0x7f92
#define PROC_ID_EXT_VIS_TRIG_ZONE    0x7f93
#define PROC_ID_EXT_RADIAL_CFG       0x7f75
#define PROC_ID_EXT_RADIAL_SUBMENU   0x7f76
#define PROC_ID_EXT_RADIAL_TRIG      0x7f77
#define PROC_ID_EXT_LIRO_MENU        0x7f78
#define PROC_ID_EXT_GRP_DISP         0x7f79
#define PROC_ID_EXT_GRP_SHOOT        0x7f7a
#define PROC_ID_EXT_GRP_LCD          0x7f7b
#define PROC_ID_EXT_GRP_BODY         0x7f7c
#define PROC_ID_EXT_GRP_CFG          0x7f7d
#define PROC_ID_EXT_GYRO_LOG         0x7f7f
#define PROC_ID_EXT_AED_BOOST        0x7f99
#define PROC_ID_EXT_DOF_ENABLE       0x7f9a
#define PROC_ID_EXT_DOF_POS          0x7f9b
#define PROC_ID_EXT_DOF_STYLE        0x7f9c
#define PROC_ID_EXT_DOF_FOCAL        0x7f9d
#define PROC_ID_EXT_DOF_DIST         0x7f9e
#define PROC_ID_EXT_DOF_RANGE        0x7f9f
#define PROC_ID_EXT_DOF_HYPER        0x7fa0
#define PROC_ID_EXT_DOF_MAG          0x7fa1
#define PROC_ID_EXT_DOF_BAR          0x7fa2
#define PROC_ID_EXT_DOF_SUBMENU      0x7fa3
#define PROC_ID_EXT_ASTRO_SUBMENU    0x7fa4
#define PROC_ID_EXT_ASTRO_ENABLE     0x7fa5
#define PROC_ID_EXT_ASTRO_LAT        0x7fa6
#define PROC_ID_EXT_ASTRO_AZ         0x7fa7
#define PROC_ID_EXT_ASTRO_ROLL       0x7fa8
#define PROC_ID_EXT_ASTRO_FOCAL      0x7fa9
#define PROC_ID_EXT_ASTRO_STROKE     0x7faa
#define PROC_ID_EXT_ASTRO_POL        0x7fab
#define PROC_ID_EXT_ASTRO_TEST       0x7fac
#define PROC_ID_EXT_ASTRO_STAT       0x7fad
#define PROC_ID_EXT_MAX              0x7fad

/* Custom synthetic string resource IDs */
#define STR_SYN_BASE              0x7f010000u
#define STR_SYN_LANG_TITLE         0x7f010702u
#define STR_SYN_LANG_GUIDE         0x7f010703u
#define STR_SYN_LANG_OPT_BASE      0x7f010704u
#define STR_SYN_TAB_TITLE         0x7f010001u
#define STR_SYN_EV_SHIELD_T       0x7f010002u
#define STR_SYN_EV_SHIELD_G       0x7f010003u
#define STR_SYN_DUAL_HUD_T        0x7f010004u
#define STR_SYN_DUAL_HUD_G        0x7f010005u
#define STR_SYN_PB_FOCUS_T        0x7f010006u
#define STR_SYN_PB_FOCUS_G        0x7f010007u
#define STR_SYN_SFX_EN_T          0x7f010008u
#define STR_SYN_SFX_EN_G          0x7f010009u
#define STR_SYN_SFX_VOL_T         0x7f01000au
#define STR_SYN_SFX_VOL_G         0x7f01000bu
#define STR_SYN_SFX_PREV_T        0x7f01000cu
#define STR_SYN_SFX_PREV_G        0x7f01000du
#define STR_SYN_SFX_SEL_T         0x7f01000eu
#define STR_SYN_SFX_SEL_G         0x7f01000fu
#define STR_SYN_SFX_SCAN_T        0x7f010010u
#define STR_SYN_SFX_SCAN_G        0x7f010011u
#define STR_SYN_RESET_T           0x7f010012u
#define STR_SYN_RESET_G           0x7f010013u
#define STR_SYN_VOL_LOW           0x7f010014u
#define STR_SYN_VOL_MID           0x7f010015u
#define STR_SYN_VOL_HIGH          0x7f010016u
#define STR_SYN_TOUCH_T           0x7f010017u
#define STR_SYN_TOUCH_G           0x7f010018u
#define STR_SYN_SFX_MODE_OFF      0x7f010019u
#define STR_SYN_SFX_MODE_MECH     0x7f01001au
#define STR_SYN_SFX_MODE_ESHUT    0x7f01001bu
#define STR_SYN_SFX_MODE_BOTH     0x7f01001cu
#define STR_SYN_SFX_SCAN_DONE     0x7f01001du
#define STR_SYN_SFX_SCAN_OK       0x7f01001eu
#define STR_SYN_PB_SMALL          0x7f01001fu
#define STR_SYN_PB_LARGE          0x7f010020u
#define STR_SYN_MASK_T            0x7f010021u
#define STR_SYN_MASK_G            0x7f010022u
#define STR_SYN_MASK_11           0x7f010023u
#define STR_SYN_MASK_235          0x7f010024u
#define STR_SYN_MASK_43           0x7f010025u
#define STR_SYN_MASK_STYLE_T      0x7f010026u
#define STR_SYN_MASK_STYLE_G      0x7f010027u
#define STR_SYN_MASK_STYLE_SEMI   0x7f010028u
#define STR_SYN_MASK_STYLE_SOLID  0x7f010029u
#define STR_SYN_MASK_STYLE_LINE   0x7f01002au
#define STR_SYN_LUT_SEL_T         0x7f01002bu
#define STR_SYN_LUT_SEL_G         0x7f01002cu
#define STR_SYN_LUT_STR_T         0x7f01002du
#define STR_SYN_LUT_STR_G         0x7f01002eu
#define STR_SYN_LUT_CON_T         0x7f01002fu
#define STR_SYN_LUT_CON_G         0x7f010030u
#define STR_SYN_LUT_SAT_T         0x7f010031u
#define STR_SYN_LUT_SAT_G         0x7f010032u
#define STR_SYN_LUT_FADE_T        0x7f010033u
#define STR_SYN_LUT_FADE_G        0x7f010034u
#define STR_SYN_LUT_SCAN_T        0x7f010035u
#define STR_SYN_LUT_SCAN_G        0x7f010036u
#define STR_SYN_LUT_SCAN_DONE     0x7f010037u
#define STR_SYN_LUT_SCAN_OK       0x7f010038u
#define STR_SYN_BULB14_T          0x7f010039u
#define STR_SYN_BULB14_G          0x7f01003au
#define STR_SYN_ASPECT43_T        0x7f01003bu
#define STR_SYN_ASPECT43_G        0x7f01003cu
#define STR_SYN_WIFI5G_T          0x7f01003du
#define STR_SYN_WIFI5G_G          0x7f01003eu
#define STR_SYN_LUT_HL_T          0x7f010040u
#define STR_SYN_LUT_HL_G          0x7f010041u
#define STR_SYN_LUT_SH_T          0x7f010042u
#define STR_SYN_LUT_SH_G          0x7f010043u
#define STR_SYN_LUT_PACK_T        0x7f010044u
#define STR_SYN_LUT_PACK_G        0x7f010045u
#define STR_SYN_LUT_SUB_T         0x7f010046u
#define STR_SYN_LUT_SUB_G         0x7f010047u
#define STR_SYN_SFX_SUB_T         0x7f010048u
#define STR_SYN_SFX_SUB_G         0x7f010049u
#define STR_SYN_LUT_LVL_BASE      0x7f010050u /* 7 items: -6,-4,-2,0,+2,+4,+6 */
#define STR_SYN_LUT_FADE_BASE     0x7f010060u /* 10 items: 0..9 */
#define STR_SYN_WIFI5G_OPT_BASE   0x7f010070u /* 6 items: 关闭/自动/36/44/149/161 */
#define STR_SYN_SFX_ITEM_BASE     0x7f010080u /* up to 17 SFX items */
#define STR_SYN_LUT_ITEM_BASE     0x7f010100u /* up to 65 LUT items */
#define STR_SYN_LUT_PACK_BASE     0x7f010180u /* up to 16 LUT packs */
#define STR_SYN_LUT_STR_BASE      0x7f010200u /* 20 items: 10%..200% */
#define STR_SYN_FB_SUB_T          0x7f010220u
#define STR_SYN_FB_SUB_G          0x7f010221u
#define STR_SYN_FB_START_T        0x7f010222u
#define STR_SYN_FB_START_G        0x7f010223u
#define STR_SYN_FB_SHOTS_T        0x7f010224u
#define STR_SYN_FB_SHOTS_G        0x7f010225u
#define STR_SYN_FB_STEP_T         0x7f010226u
#define STR_SYN_FB_STEP_G         0x7f010227u
#define STR_SYN_FB_DIR_T          0x7f010228u
#define STR_SYN_FB_DIR_G          0x7f010229u
#define STR_SYN_FB_DIR_FAR        0x7f01022au
#define STR_SYN_FB_DIR_NEAR       0x7f01022bu
#define STR_SYN_FB_DIR_AROUND     0x7f0102beu
#define STR_SYN_FB_RET_T          0x7f01022eu
#define STR_SYN_FB_RET_G          0x7f01022fu
#define STR_SYN_FB_SHOTS_BASE     0x7f010230u /* 8 items: 3..99 */
#define STR_SYN_FB_STEP_BASE      0x7f010240u /* 10 items: 1..10 */
#define STR_SYN_FB_GRP_T          0x7f01025au
#define STR_SYN_FB_GRP_G          0x7f01025bu
#define STR_SYN_FB_HUD_T          0x7f01025cu
#define STR_SYN_FB_HUD_G          0x7f01025du
#define STR_SYN_FB_KEY_T          0x7f01025eu
#define STR_SYN_FB_KEY_G          0x7f01025fu
#define STR_SYN_VID_SUB_T         0x7f010260u
#define STR_SYN_VID_SUB_G         0x7f010261u
#define STR_SYN_VID_EN_T          0x7f010262u
#define STR_SYN_VID_EN_G          0x7f010263u
#define STR_SYN_VID_OS_T          0x7f010264u
#define STR_SYN_VID_OS_G          0x7f010265u
#define STR_SYN_VID_GOP_T         0x7f010266u
#define STR_SYN_VID_GOP_G         0x7f010267u
#define STR_SYN_VID_TIER_T        0x7f010268u
#define STR_SYN_VID_TIER_G        0x7f010269u
#define STR_SYN_VID_CODEC_T       0x7f01026au
#define STR_SYN_VID_CODEC_G       0x7f01026bu
#define STR_SYN_VID_OS_BASE       0x7f010270u /* 3 items */
#define STR_SYN_VID_GOP_BASE      0x7f010280u /* 3 items */
#define STR_SYN_VID_TIER_BASE     0x7f010290u /* 2 items */
#define STR_SYN_VID_CODEC_BASE    0x7f0102a0u /* 2 items */
#define STR_SYN_DCAL_T            0x7f0102b0u
#define STR_SYN_DCAL_G            0x7f0102b1u
#define STR_SYN_PERF_T            0x7f0102b2u
#define STR_SYN_PERF_G            0x7f0102b3u
#define STR_SYN_LUTVIEW_OPEN_T    0x7f0102b4u
#define STR_SYN_LUTVIEW_OPEN_G    0x7f0102b5u
#define STR_SYN_LUTVIEW_KEY_T     0x7f0102b6u
#define STR_SYN_LUTVIEW_KEY_G     0x7f0102b7u
#define STR_SYN_LUTVIEW_SIDE_T    0x7f0102b8u
#define STR_SYN_LUTVIEW_SIDE_G    0x7f0102b9u
#define STR_SYN_LUTVIEW_S1_T      0x7f0102bau
#define STR_SYN_LUTVIEW_S1_G      0x7f0102bbu
#define STR_SYN_FB_OPEN_T         0x7f0102bcu
#define STR_SYN_FB_OPEN_G         0x7f0102bdu
#define STR_SYN_DCAL_OPT_BASE     0x7f0102c0u /* 7 items */
#define STR_SYN_LUTVIEW_KEY_BASE  0x7f0102d0u /* 7 items */
#define STR_SYN_LUTVIEW_SIDE_BASE 0x7f0102d8u /* 2 items */
#define STR_SYN_VID_PRESET_BASE   0x7f010300u /* up to 64 preset title/guide pairs */
#define STR_SYN_DCAL_SUB_T        0x7f010400u
#define STR_SYN_DCAL_SUB_G        0x7f010401u
#define STR_SYN_DCAL_LIVE_T       0x7f010402u
#define STR_SYN_DCAL_LIVE_G       0x7f010403u
#define STR_SYN_DCAL_TEMP_T       0x7f010404u
#define STR_SYN_DCAL_TEMP_G       0x7f010405u
#define STR_SYN_DCAL_TINT_T       0x7f010406u
#define STR_SYN_DCAL_TINT_G       0x7f010407u
#define STR_SYN_DCAL_SAT_T        0x7f010408u
#define STR_SYN_DCAL_SAT_G        0x7f010409u
#define STR_SYN_DCAL_HUE_T        0x7f01040au
#define STR_SYN_DCAL_HUE_G        0x7f01040bu
#define STR_SYN_DCAL_RGAIN_T      0x7f01040cu
#define STR_SYN_DCAL_RGAIN_G      0x7f01040du
#define STR_SYN_DCAL_GGAIN_T      0x7f01040eu
#define STR_SYN_DCAL_GGAIN_G      0x7f01040fu
#define STR_SYN_DCAL_BGAIN_T      0x7f010410u
#define STR_SYN_DCAL_BGAIN_G      0x7f010411u
#define STR_SYN_DCAL_SAVE_T       0x7f010412u
#define STR_SYN_DCAL_SAVE_G       0x7f010413u
#define STR_SYN_DCAL_RESET_T      0x7f010414u
#define STR_SYN_DCAL_RESET_G      0x7f010415u
#define STR_SYN_DCAL_KEY_T        0x7f010416u
#define STR_SYN_DCAL_KEY_G        0x7f010417u
#define STR_SYN_DCAL_SIDE_T       0x7f010418u
#define STR_SYN_DCAL_SIDE_G       0x7f010419u
#define STR_SYN_DCAL_S1_T         0x7f01041au
#define STR_SYN_DCAL_S1_G         0x7f01041bu
#define STR_SYN_DCAL_LVL_BASE     0x7f010420u /* 21 items: -10..0..+10 */
#define STR_SYN_STAPLE_T          0x7f010440u
#define STR_SYN_STAPLE_G          0x7f010441u
#define STR_SYN_CFG_AUTO_T        0x7f010442u
#define STR_SYN_CFG_AUTO_G        0x7f010443u
#define STR_SYN_CFG_SAVE_T        0x7f010444u
#define STR_SYN_CFG_SAVE_G        0x7f010445u
#define STR_SYN_LEXP_T            0x7f010446u
#define STR_SYN_LEXP_G            0x7f010447u
#define STR_SYN_LEXP_OPT_BASE     0x7f010450u /* 4 items */
#define STR_SYN_PBWAVE_T          0x7f010460u
#define STR_SYN_PBWAVE_G          0x7f010461u
#define STR_SYN_PBWAVE_LUMA       0x7f010462u
#define STR_SYN_PBE_SUB_T         0x7f010464u
#define STR_SYN_PBE_SUB_G         0x7f010465u
#define STR_SYN_PBWAVE_PARADE     0x7f010466u
#define STR_SYN_PBWAVE_WAVEVEC    0x7f010467u
#define STR_SYN_PBWAVE_FALSECOLOR 0x7f010468u
#define STR_SYN_LUT_MODE_T        0x7f010470u
#define STR_SYN_LUT_MODE_G        0x7f010471u
#define STR_SYN_LUT_MODE_BASE     0x7f010472u /* 4 items */
#define STR_SYN_VID_NR_T          0x7f010480u
#define STR_SYN_VID_NR_G          0x7f010481u
#define STR_SYN_VID_DCV_T         0x7f010482u
#define STR_SYN_VID_DCV_G         0x7f010483u
#define STR_SYN_RLCD60_T          0x7f010484u
#define STR_SYN_RLCD60_G          0x7f010485u
#define STR_SYN_VID_NR_BASE       0x7f010490u /* 3 items */
#define STR_SYN_VID_DCV_BASE      0x7f010498u /* 2 items */
#define STR_SYN_EV_SUB_T          0x7f0104a0u
#define STR_SYN_EV_SUB_G          0x7f0104a1u
#define STR_SYN_EV_HOLD_T         0x7f0104a2u
#define STR_SYN_EV_HOLD_G         0x7f0104a3u
#define STR_SYN_EV_HOLD_BASE      0x7f0104b0u /* 9 items: 关闭/Fn/MENU/C1~C4/AEL/录像键 */
#define STR_SYN_REC_FRAME_T       0x7f0104c0u
#define STR_SYN_REC_FRAME_G       0x7f0104c1u
#define STR_SYN_VID_CHROMA_T      0x7f0104c2u
#define STR_SYN_VID_CHROMA_G      0x7f0104c3u
#define STR_SYN_VID_CHROMA_BASE   0x7f0104c4u /* 3 items */
#define STR_SYN_LVWAVE_T          0x7f0104d0u
#define STR_SYN_LVWAVE_G          0x7f0104d1u
#define STR_SYN_LVWAVE_LUMA       0x7f0104d2u
#define STR_SYN_LVWAVE_PARADE     0x7f0104d3u
#define STR_SYN_LVWAVE_WAVEVEC    0x7f0104d4u
#define STR_SYN_LVWAVE_FALSECOLOR 0x7f0104d5u
#define STR_SYN_DEXP_SUB_T        0x7f010500u
#define STR_SYN_DEXP_SUB_G        0x7f010501u
#define STR_SYN_DEXP_EN_T         0x7f010502u
#define STR_SYN_DEXP_EN_G         0x7f010503u
#define STR_SYN_DEXP_BLEND_T      0x7f010504u
#define STR_SYN_DEXP_BLEND_G      0x7f010505u
#define STR_SYN_DEXP_GHOST_T      0x7f010506u
#define STR_SYN_DEXP_GHOST_G      0x7f010507u
#define STR_SYN_DEXP_QUAL_T       0x7f010508u
#define STR_SYN_DEXP_QUAL_G       0x7f010509u
#define STR_SYN_DEXP_CLR_T        0x7f01050au
#define STR_SYN_DEXP_CLR_G        0x7f01050bu
#define STR_SYN_DEXP_BR_T         0x7f01050cu
#define STR_SYN_DEXP_BR_G         0x7f01050du
#define STR_SYN_DEXP_HK_T         0x7f01050eu
#define STR_SYN_DEXP_HK_G         0x7f01050fu
#define STR_SYN_DEXP_EN_BASE      0x7f010510u /* 2 items: 关/开 */
#define STR_SYN_DEXP_BLEND_BASE   0x7f010514u /* 5 items */
#define STR_SYN_DEXP_GHOST_BASE   0x7f010520u /* 4 items */
#define STR_SYN_DEXP_QUAL_BASE    0x7f010528u /* 3 items */
#define STR_SYN_DEXP_HK_BASE      0x7f010530u /* 6 items */
#define STR_SYN_RADIAL_SHORTCUT_T 0x7f0104e0u
#define STR_SYN_RADIAL_SHORTCUT_G 0x7f0104e1u
/* AWB增强 (page 5 -> 2-page submenu) */
#define STR_SYN_WB_SUB_T          0x7f010540u
#define STR_SYN_WB_SUB_G          0x7f010541u
#define STR_SYN_LIRO_MENU_T       0x7f0105f0u
#define STR_SYN_LIRO_MENU_G       0x7f0105f1u
#define STR_SYN_PTP_RAW_T         0x7f010700u
#define STR_SYN_PTP_RAW_G         0x7f010701u
#define STR_SYN_LAEA5_T           0x7f010740u
#define STR_SYN_LAEA5_G           0x7f010741u
#define STR_SYN_PBIN_T            0x7f010742u
#define STR_SYN_PBIN_G            0x7f010743u
#define STR_SYN_VER_T             0x7f010744u
#define STR_SYN_VER_G             0x7f010745u
#define STR_SYN_VER_VER_T         0x7f010746u
#define STR_SYN_VER_DATE_T        0x7f010747u
#define STR_SYN_VER_AUTHOR_T      0x7f010748u
#define STR_SYN_VER_NOTE_T        0x7f010749u
#define STR_SYN_VER_LOADER_T      0x7f01074au
#define STR_SYN_AFLIM_T           0x7f01074bu
#define STR_SYN_AFLIM_G           0x7f01074cu
#define STR_SYN_GYRO_LOG_T        0x7f010710u
#define STR_SYN_GYRO_LOG_G        0x7f010711u
#define STR_SYN_FTP_SYNC_T        0x7f010720u
#define STR_SYN_FTP_SYNC_G        0x7f010721u
#define STR_SYN_FTP_SCAN_T        0x7f010722u
#define STR_SYN_FTP_SCAN_G        0x7f010723u
#define STR_SYN_FTP_MENU_T        0x7f010724u
#define STR_SYN_FTP_MENU_G        0x7f010725u
#define STR_SYN_FTP_SWIFI_T       0x7f010726u
#define STR_SYN_FTP_SIP_T         0x7f010727u
#define STR_SYN_FTP_SFTP_T        0x7f010728u
#define STR_SYN_FTP_SCFG_T        0x7f010729u
#define STR_SYN_FTP_MODE_T        0x7f01072au
#define STR_SYN_FTP_MODE_G        0x7f01072bu
#define STR_SYN_FTP_MODE_RAW      0x7f01072cu
#define STR_SYN_FTP_MODE_RJ       0x7f01072du
#define STR_SYN_FTP_MODE_JPG      0x7f01072eu
#define STR_SYN_FTP_CLEAR_T       0x7f01072fu
#define STR_SYN_FTP_CLEAR_G       0x7f010730u
#define STR_SYN_AED_MODEL_T       0x7f010731u
#define STR_SYN_AED_MODEL_G       0x7f010732u
#define STR_SYN_AED_M_SCAN        0x7f01080fu
#define STR_SYN_AED_M_FAC         0x7f010733u
#define STR_SYN_AED_M_DYN_BASE    0x7f010810u /* 12 dynamic slots: 0x7f010810..0x7f01081b */
#define STR_SYN_AED_BST_T         0x7f010737u
#define STR_SYN_AED_BST_G         0x7f010738u
#define STR_SYN_DOF_EN_T          0x7f010820u
#define STR_SYN_DOF_EN_G          0x7f010821u
#define STR_SYN_DOF_POS_T         0x7f010822u
#define STR_SYN_DOF_POS_G         0x7f010823u
#define STR_SYN_DOF_POS_TOP       0x7f010824u
#define STR_SYN_DOF_POS_BOT       0x7f010825u
#define STR_SYN_DOF_STY_T         0x7f010826u
#define STR_SYN_DOF_STY_G         0x7f010827u
#define STR_SYN_DOF_STY_OUT       0x7f010828u
#define STR_SYN_DOF_STY_PILL      0x7f010829u
#define STR_SYN_DOF_FOC_T         0x7f01082au
#define STR_SYN_DOF_FOC_G         0x7f01082bu
#define STR_SYN_DOF_DST_T         0x7f01082cu
#define STR_SYN_DOF_DST_G         0x7f01082du
#define STR_SYN_DOF_RNG_T         0x7f01082eu
#define STR_SYN_DOF_RNG_G         0x7f01082fu
#define STR_SYN_DOF_HYP_T         0x7f010830u
#define STR_SYN_DOF_HYP_G         0x7f010831u
#define STR_SYN_DOF_MAG_T         0x7f010832u
#define STR_SYN_DOF_MAG_G         0x7f010833u
#define STR_SYN_DOF_BAR_T         0x7f010834u
#define STR_SYN_DOF_BAR_G         0x7f010835u
#define STR_SYN_DOF_SUB_T         0x7f010836u
#define STR_SYN_DOF_SUB_G         0x7f010837u
#define STR_SYN_PAGE_SHOOT1_T     0x7f010838u
#define STR_SYN_PAGE_SHOOT2_T     0x7f010839u
#define STR_SYN_PAGE_DISP_T       0x7f01083au
#define STR_SYN_PAGE_EXT_T        0x7f01083bu
#define STR_SYN_PAGE_CFG_T        0x7f01083cu
#define STR_SYN_RAWOV_SUB_T       0x7f010780u
#define STR_SYN_RAWOV_SUB_G       0x7f010781u
#define STR_SYN_RAWOV_ALL_T       0x7f010782u
#define STR_SYN_RAWOV_ALL_G       0x7f010783u
#define STR_SYN_RAWOV_PGA_T       0x7f010784u
#define STR_SYN_RAWOV_PGA_G       0x7f010785u
#define STR_SYN_RAWOV_LIM28_T     0x7f010786u
#define STR_SYN_RAWOV_LIM28_G     0x7f010787u
#define STR_SYN_RAWOV_SHD_T       0x7f010788u
#define STR_SYN_RAWOV_SHD_G       0x7f010789u
#define STR_SYN_RAWOV_LGA_T       0x7f01078au
#define STR_SYN_RAWOV_LGA_G       0x7f01078bu
#define STR_SYN_RAWOV_MXCM_T      0x7f01078cu
#define STR_SYN_RAWOV_MXCM_G      0x7f01078du
#define STR_SYN_WB_MODE_T         0x7f010542u
#define STR_SYN_WB_MODE_G         0x7f010543u
#define STR_SYN_WB_LOCK_T         0x7f010544u
#define STR_SYN_WB_LOCK_G         0x7f010545u
#define STR_SYN_WB_DAMP_T         0x7f010546u
#define STR_SYN_WB_DAMP_G         0x7f010547u
#define STR_SYN_WB_SAMPLE_T       0x7f010548u
#define STR_SYN_WB_SAMPLE_G       0x7f010549u
#define STR_SYN_WB_BOX_T          0x7f01054au
#define STR_SYN_WB_BOX_G          0x7f01054bu
#define STR_SYN_WB_REF_T          0x7f01054cu
#define STR_SYN_WB_REF_G          0x7f01054du
#define STR_SYN_WB_K_T            0x7f01054eu
#define STR_SYN_WB_K_G            0x7f01054fu
#define STR_SYN_WB_TINT_T         0x7f010550u
#define STR_SYN_WB_TINT_G         0x7f010551u
#define STR_SYN_WB_SR_T           0x7f010552u
#define STR_SYN_WB_SR_G           0x7f010553u
#define STR_SYN_WB_SB_T           0x7f010554u
#define STR_SYN_WB_SB_G           0x7f010555u
#define STR_SYN_WB_SAVE_T         0x7f010556u
#define STR_SYN_WB_SAVE_G         0x7f010557u
#define STR_SYN_WB_LOAD_T         0x7f010558u
#define STR_SYN_WB_LOAD_G         0x7f010559u
#define STR_SYN_WB_MODE_BASE      0x7f010560u /* 5 items */
#define STR_SYN_WB_LOCK_BASE      0x7f010568u /* 5 items */
#define STR_SYN_WB_DAMP_BASE      0x7f010570u /* 5 items */
#define STR_SYN_WB_BOX_BASE       0x7f010578u /* 5 items */
#define STR_SYN_WB_K_BASE         0x7f010580u /* 11 items */
#define STR_SYN_WB_TINT_BASE      0x7f010590u /* 7 items */
#define STR_SYN_WB_SR_BASE        0x7f010598u /* 7 items */
#define STR_SYN_WB_SB_BASE        0x7f0105a0u /* 7 items */
#define STR_SYN_WB_OPEN_T         0x7f0105a8u
#define STR_SYN_WB_OPEN_G         0x7f0105a9u
#define STR_SYN_WB_KEY_T          0x7f0105aau
#define STR_SYN_WB_KEY_G          0x7f0105abu
#define STR_SYN_WB_TAKE_T         0x7f0105acu
#define STR_SYN_WB_TAKE_G         0x7f0105adu
#define STR_SYN_WB_WP_T           0x7f0105aeu
#define STR_SYN_WB_WP_G           0x7f0105afu
#define STR_SYN_WB_CLM_T          0x7f0105b0u
#define STR_SYN_WB_CLM_G          0x7f0105b1u
#define STR_SYN_WB_ZW_T           0x7f0105b2u
#define STR_SYN_WB_ZW_G           0x7f0105b3u
#define STR_SYN_WB_ZM_T           0x7f0105b4u
#define STR_SYN_WB_ZM_G           0x7f0105b5u
#define STR_SYN_WB_ZC_T           0x7f0105b6u
#define STR_SYN_WB_ZC_G           0x7f0105b7u
#define STR_SYN_WB_WP_BASE        0x7f0105b8u /* 3 items */
#define STR_SYN_WB_CLM_BASE       0x7f0105bcu /* 3 items */
#define STR_SYN_WB_ZP_BASE        0x7f0105c0u /* 5 items (-20,-10,0,+10,+20) */
#define STR_SYN_WB_GM_BASE        0x7f0105c8u /* 5 items (-8,-4,0,+4,+8) */
#define STR_SYN_RAD_CFG_T         0x7f0105d0u
#define STR_SYN_RAD_CFG_G         0x7f0105d1u
#define STR_SYN_RAD_SUB_T         0x7f0105d2u
#define STR_SYN_RAD_SUB_G         0x7f0105d3u
#define STR_SYN_RAD_TRIG_T        0x7f0105d4u
#define STR_SYN_RAD_TRIG_G        0x7f0105d5u
#define STR_SYN_RAD_TRIG_BASE     0x7f0105d8u /* 2 items */
#define STR_SYN_RAD_KEY_BASE      0x7f0105e0u /* 8 items (Off,Fn,MENU,C1..C4,JoyCenter) */
#define STR_SYN_GRP_DISP_T        0x7f0105f2u
#define STR_SYN_GRP_DISP_G        0x7f0105f3u
#define STR_SYN_GRP_SHOOT_T       0x7f0105f4u
#define STR_SYN_GRP_SHOOT_G       0x7f0105f5u
#define STR_SYN_GRP_LCD_T         0x7f0105f6u
#define STR_SYN_GRP_LCD_G         0x7f0105f7u
#define STR_SYN_GRP_BODY_T        0x7f0105f8u
#define STR_SYN_GRP_BODY_G        0x7f0105f9u
#define STR_SYN_GRP_CFG_T         0x7f0105fau
#define STR_SYN_GRP_CFG_G         0x7f0105fbu

#define A7R3_WB_UI_MODE_CNT       5
#define A7R3_WB_UI_BOX_CNT        5
#define A7R3_WB_UI_K_CNT          11
#define A7R3_WB_UI_TINT_CNT       7
#define A7R3_WB_UI_STRB_CNT       7
#define STR_SYN_VTRIG_SUB_T       0x7f010750u
#define STR_SYN_VTRIG_SUB_G       0x7f010751u
#define STR_SYN_VTRIG_MODE_T      0x7f010752u
#define STR_SYN_VTRIG_MODE_G      0x7f010753u
#define STR_SYN_VTRIG_MODE_BASE   0x7f010754u /* 3 items: 关/雷电烟花/运动抓拍(beta) */
#define STR_SYN_VTRIG_SENS_T      0x7f010758u
#define STR_SYN_VTRIG_SENS_G      0x7f010759u
#define STR_SYN_VTRIG_SENS_BASE   0x7f01075au /* 3 items: 低敏/中敏/高敏 */
#define STR_SYN_VTRIG_ZONE_T      0x7f010760u
#define STR_SYN_VTRIG_ZONE_G      0x7f010761u
#define STR_SYN_VTRIG_ZONE_BASE   0x7f010762u /* 2 items: 全屏检测/中心50% */
#define STR_SYN_DCAL_OPEN_TONE_T  0x7f010770u
#define STR_SYN_DCAL_OPEN_TONE_G  0x7f010771u
#define STR_SYN_DCAL_OPEN_BASIC_T 0x7f010772u
#define STR_SYN_DCAL_OPEN_BASIC_G 0x7f010773u
/* Astrotracer (0x7f010860..0x7f0108cc, disjoint from PR #46 DoF HUD 0x7f010820..0x7f01084x) */
#define STR_SYN_ASTRO_SUB_T       0x7f010860u
#define STR_SYN_ASTRO_SUB_G       0x7f010861u
#define STR_SYN_ASTRO_EN_T        0x7f010862u
#define STR_SYN_ASTRO_EN_G        0x7f010863u
#define STR_SYN_ASTRO_LAT_T       0x7f010864u
#define STR_SYN_ASTRO_LAT_G       0x7f010865u
#define STR_SYN_ASTRO_AZ_T        0x7f010866u
#define STR_SYN_ASTRO_AZ_G        0x7f010867u
#define STR_SYN_ASTRO_ROLL_T      0x7f010868u
#define STR_SYN_ASTRO_ROLL_G      0x7f010869u
#define STR_SYN_ASTRO_FOCAL_T     0x7f01086au
#define STR_SYN_ASTRO_FOCAL_G     0x7f01086bu
#define STR_SYN_ASTRO_STROKE_T    0x7f01086cu
#define STR_SYN_ASTRO_STROKE_G    0x7f01086du
#define STR_SYN_ASTRO_POL_T       0x7f01086eu
#define STR_SYN_ASTRO_POL_G       0x7f01086fu
#define STR_SYN_ASTRO_TEST_T      0x7f010870u
#define STR_SYN_ASTRO_TEST_G      0x7f010871u
#define STR_SYN_ASTRO_STAT_T      0x7f010872u
#define STR_SYN_ASTRO_STAT_G      0x7f010873u
#define STR_SYN_ASTRO_LAT_BASE    0x7f010880u /* 26 items: 60S..65N */
#define STR_SYN_ASTRO_AZ_BASE     0x7f0108a0u /* 16 items: N..NNW */
#define STR_SYN_ASTRO_FOCAL_BASE  0x7f0108b0u /* 10 items: Auto, 14..200mm */
#define STR_SYN_ASTRO_STROKE_BASE 0x7f0108c0u /* 2 items: Center, Full */
#define STR_SYN_ASTRO_POL_BASE    0x7f0108c8u /* 5 items: axis polarity */

/* Exact 40-byte A7R3 CmnViewSettingNode layout */
struct cmn_setting_prop_rec {
    int32_t key;
    int32_t kind;
    uint32_t value;
};

struct cmn_setting_props {
    const struct cmn_setting_prop_rec *recs;
    int count;
};

struct cmn_setting_node {
    unsigned vptr;
    void **children;
    int count;
    const struct cmn_setting_props *properties;
    void *parent;
    int depth;
    int selected;
    int selectable;
    int physical;
    unsigned state;
};

/* CmnViewSettingNode::setItemSelectedBySRNum(int): counts from 1 */
#define NODE_VT_SELECT_BY_SRNUM   (0xc0u / 4u)
typedef int  (*node_select_fn)(struct cmn_setting_node *self, int sr_num);

typedef int  (*mlt_update_fn)(void *self);
typedef void (*mlt_place_wgt_fn)(void *self, void *widget, const int16_t rect[4], int visible);
typedef int  (*mlt_get_row_cnt_fn)(void *self, int cat, int page);
typedef void (*gen_icon_set_img_fn)(void *icon, unsigned res_id, int flag);
typedef void (*gen_icon_set_bool_fn)(void *icon, int flag);
typedef void (*res_get_img_size_fn)(unsigned res_id, uint16_t *out_w, uint16_t *out_h);
typedef void (*text_setstr_id_fn)(void *sprite, unsigned res_id);
typedef void (*text_setstr_cstr_fn)(void *sprite, const char *utf8);
typedef int  (*popup_open_fn)(void *popup, void *open_info, void *node);

typedef int (*mgr_get_value_fn)(void *mgr, int proc_id, int *out_val);
typedef int (*mgr_set_value_fn)(void *mgr, int proc_id, int val);
typedef int (*mgr_query_fn)(void *mgr, int proc_id);
typedef int (*mgr_query_val_fn)(void *mgr, int proc_id, int val);
typedef int (*mgr_exec_fn)(void *mgr, int proc_id);

/* Hook state */
static int g_tab7_installed;
static unsigned long g_vu2_base;
static unsigned long g_obj_base;

static struct cmn_setting_node *g_root_node;
static void **g_orig_root_children;
static int g_orig_root_count;
static void *g_root_children7[7];

static volatile unsigned long *g_mlt_update_slot;
static unsigned long g_orig_mlt_update;
static mlt_update_fn g_real_mlt_update;
static mlt_place_wgt_fn g_mlt_place_wgt;
static mlt_get_row_cnt_fn g_mlt_get_row_cnt;
static gen_icon_set_bool_fn g_icon_set_scaling;
static gen_icon_set_bool_fn g_icon_set_filter;
static uint16_t g_tab7_fg_w;
static uint16_t g_tab7_fg_h;

static unsigned long g_mgr_vt_raw[PROC_MGR_VT_COPY_WORDS];
static volatile unsigned long *g_mgr_vptr_slot;
static unsigned long g_orig_mgr_vptr;
static mgr_get_value_fn g_real_get_value;
static mgr_set_value_fn g_real_set_value;
static void *g_last_native_mgr;   /* last CmnViewProcessDataMgr* seen by hooks */
static mgr_query_fn     g_real_is_grayout;
static mgr_query_val_fn g_real_is_grayout_val;
static mgr_query_fn     g_real_is_disable;
static mgr_query_val_fn g_real_is_disable_val;
static mgr_exec_fn      g_real_exec;

static volatile unsigned long *g_text_setstr_got;
static unsigned long g_orig_text_setstr_got;
static text_setstr_id_fn g_real_text_setstr_id;
static text_setstr_cstr_fn g_real_text_setstr_cstr;

static volatile unsigned long *g_popup_open_got;
static unsigned long g_orig_popup_open_got;
static popup_open_fn g_real_popup_open;
static void *volatile g_last_mlt;
static void *volatile g_last_popup;
static volatile int g_scan_popup_opening;
static char g_scan_popup_msg[64];
static char g_scan_row_msg[32];
static char g_lut_scan_popup_msg[64];
static char g_lut_scan_row_msg[32];

static volatile unsigned g_mlt_hits;
static volatile unsigned g_mgr_hits;
static volatile unsigned g_text_hits;
static unsigned g_last_mlt_hits;
static unsigned g_last_mgr_hits;
static unsigned g_last_text_hits;

/* =========================================================================
 * Custom CmnViewSettingNode Tree for Tab 6 (2 Pages, 9 Native Setting Items)
 * ========================================================================= */

static const struct cmn_setting_prop_rec g_tab7_recs[] = {
    { 0x00, 0, 0xffffffffu },
    { 0x02, 0, SONY_TAB7_FG_ICON }, /* Foreground white icon overlay (paired with 0x0205d9b5/b7/b4) */
    { 0x06, 0, 0xffffffffu },
    { 0x13, 1, 2u },                /* Tab theme group */
    { 0x1d, 0, SONY_TAB7_BG_NORM }, /* Sony unused 7th tab background normal */
    { 0x1e, 0, 0x0205d9b7u },       /* Sony unused 7th tab background active */
    { 0x1f, 0, 0x0205d9b4u },       /* Sony unused 7th tab background highlight */
};
static const struct cmn_setting_props g_tab7_props = { g_tab7_recs, 7 };

static const struct cmn_setting_prop_rec g_page1_recs[] = {
    { 0x00, 0, STR_SYN_PAGE_SHOOT1_T },
    { 0x06, 0, STR_SYN_PAGE_SHOOT1_T },
    { 0x0b, 1, 1u },
};
static const struct cmn_setting_props g_page1_props = { g_page1_recs, 3 };

static const struct cmn_setting_prop_rec g_page2_recs[] = {
    { 0x00, 0, STR_SYN_PAGE_SHOOT2_T },
    { 0x06, 0, STR_SYN_PAGE_SHOOT2_T },
    { 0x0b, 1, 2u },
};
static const struct cmn_setting_props g_page2_props = { g_page2_recs, 3 };

static const struct cmn_setting_prop_rec g_page3_recs[] = {
    { 0x00, 0, STR_SYN_PAGE_DISP_T },
    { 0x06, 0, STR_SYN_PAGE_DISP_T },
    { 0x0b, 1, 3u },
};
static const struct cmn_setting_props g_page3_props = { g_page3_recs, 3 };

static const struct cmn_setting_prop_rec g_page4_recs[] = {
    { 0x00, 0, STR_SYN_PAGE_EXT_T },
    { 0x06, 0, STR_SYN_PAGE_EXT_T },
    { 0x0b, 1, 4u },
};
static const struct cmn_setting_props g_page4_props = { g_page4_recs, 3 };

static const struct cmn_setting_prop_rec g_page5_recs[] = {
    { 0x00, 0, STR_SYN_PAGE_CFG_T },
    { 0x06, 0, STR_SYN_PAGE_CFG_T },
    { 0x0b, 1, 5u },
};
static const struct cmn_setting_props g_page5_props = { g_page5_recs, 3 };

static const struct cmn_setting_prop_rec g_subpage_recs[] = {
    { 0x0b, 1, 2u },
};
static const struct cmn_setting_props g_subpage_props = { g_subpage_recs, 1 };

#define DECL_TOGGLE_ITEM(TAG, STR_T, STR_G, PROC_ID) \
    static const struct cmn_setting_prop_rec TAG##_recs[] = { \
        { 0x00, 0, (STR_T) }, \
        { 0x06, 0, (STR_G) }, \
        { 0x0b, 1, 2u }, \
        { 0x0c, 1, 0u }, /* style 0: level-2 option list popup */ \
        { 0x0e, 1, (uint32_t)(PROC_ID) }, \
        { 0x20, 1, 0u }, \
    }; \
    static const struct cmn_setting_props TAG##_props = { TAG##_recs, 6 };

#define DECL_SUBMENU_ITEM(TAG, STR_T, STR_G, PROC_ID) \
    static const struct cmn_setting_prop_rec TAG##_recs[] = { \
        { 0x00, 0, (STR_T) }, \
        { 0x06, 0, (STR_G) }, \
        { 0x0b, 1, 0u }, \
        { 0x0c, 1, 3u }, /* style 3: PAS_MenuListCategorizedItem sub-menu */ \
        { 0x0e, 1, (uint32_t)(PROC_ID) }, \
    }; \
    static const struct cmn_setting_props TAG##_props = { TAG##_recs, 5 };

DECL_SUBMENU_ITEM(g_sub_lut_root,  STR_SYN_LUT_SUB_T,  STR_SYN_LUT_SUB_G,  PROC_ID_EXT_LUT_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_sfx_root,  STR_SYN_SFX_SUB_T,  STR_SYN_SFX_SUB_G,  PROC_ID_EXT_SFX_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_fb_root,   STR_SYN_FB_SUB_T,   STR_SYN_FB_SUB_G,   PROC_ID_EXT_FB_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_dexp_root, STR_SYN_DEXP_SUB_T, STR_SYN_DEXP_SUB_G, PROC_ID_EXT_DEXP_SUBMENU)
DECL_TOGGLE_ITEM(g_dexp_en,        STR_SYN_DEXP_EN_T,  STR_SYN_DEXP_EN_G,  PROC_ID_EXT_DEXP_ENABLE)
DECL_TOGGLE_ITEM(g_dexp_blend,     STR_SYN_DEXP_BLEND_T, STR_SYN_DEXP_BLEND_G, PROC_ID_EXT_DEXP_BLEND)
DECL_TOGGLE_ITEM(g_dexp_ghost,     STR_SYN_DEXP_GHOST_T, STR_SYN_DEXP_GHOST_G, PROC_ID_EXT_DEXP_GHOST)
DECL_TOGGLE_ITEM(g_dexp_qual,      STR_SYN_DEXP_QUAL_T,  STR_SYN_DEXP_QUAL_G,  PROC_ID_EXT_DEXP_QUALITY)
DECL_TOGGLE_ITEM(g_dexp_hk,        STR_SYN_DEXP_HK_T,    STR_SYN_DEXP_HK_G,    PROC_ID_EXT_DEXP_HIDEKEY)
DECL_SUBMENU_ITEM(g_sub_vid_root,  STR_SYN_VID_SUB_T,  STR_SYN_VID_SUB_G,  PROC_ID_EXT_VID_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_dcal_root, STR_SYN_DCAL_SUB_T, STR_SYN_DCAL_SUB_G, PROC_ID_EXT_DCAL_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_pbe_root,  STR_SYN_PBE_SUB_T,  STR_SYN_PBE_SUB_G,  PROC_ID_EXT_PBE_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_rawov_root, STR_SYN_RAWOV_SUB_T, STR_SYN_RAWOV_SUB_G, PROC_ID_EXT_RAWOV_SUBMENU)
DECL_TOGGLE_ITEM(g_rawov_all, STR_SYN_RAWOV_ALL_T, STR_SYN_RAWOV_ALL_G, PROC_ID_EXT_RAWOV_ALL)
DECL_TOGGLE_ITEM(g_rawov_pga, STR_SYN_RAWOV_PGA_T, STR_SYN_RAWOV_PGA_G, PROC_ID_EXT_RAWOV_PGA)
DECL_TOGGLE_ITEM(g_rawov_lim28, STR_SYN_RAWOV_LIM28_T, STR_SYN_RAWOV_LIM28_G, PROC_ID_EXT_RAWOV_LIM28)
DECL_TOGGLE_ITEM(g_rawov_shd, STR_SYN_RAWOV_SHD_T, STR_SYN_RAWOV_SHD_G, PROC_ID_EXT_RAWOV_SHD)
DECL_TOGGLE_ITEM(g_rawov_lga, STR_SYN_RAWOV_LGA_T, STR_SYN_RAWOV_LGA_G, PROC_ID_EXT_RAWOV_LGA)
DECL_TOGGLE_ITEM(g_rawov_mxcm, STR_SYN_RAWOV_MXCM_T, STR_SYN_RAWOV_MXCM_G, PROC_ID_EXT_RAWOV_MXCM)
DECL_SUBMENU_ITEM(g_sub_ev_root,   STR_SYN_EV_SUB_T,   STR_SYN_EV_SUB_G,   PROC_ID_EXT_EV_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_wb_root,   STR_SYN_WB_SUB_T,   STR_SYN_WB_SUB_G,   PROC_ID_EXT_WB_SUBMENU)
DECL_SUBMENU_ITEM(g_grp_disp_root, STR_SYN_GRP_DISP_T, STR_SYN_GRP_DISP_G, PROC_ID_EXT_GRP_DISP)
DECL_SUBMENU_ITEM(g_grp_shoot_root,STR_SYN_GRP_SHOOT_T,STR_SYN_GRP_SHOOT_G,PROC_ID_EXT_GRP_SHOOT)
DECL_SUBMENU_ITEM(g_grp_cfg_root,  STR_SYN_GRP_CFG_T,  STR_SYN_GRP_CFG_G,  PROC_ID_EXT_GRP_CFG)
DECL_TOGGLE_ITEM(g_wb_mode,        STR_SYN_WB_MODE_T,  STR_SYN_WB_MODE_G,  PROC_ID_EXT_WB_MODE)
DECL_TOGGLE_ITEM(g_wb_lock,        STR_SYN_WB_LOCK_T,  STR_SYN_WB_LOCK_G,  PROC_ID_EXT_WB_LOCK)
DECL_TOGGLE_ITEM(g_wb_damp,        STR_SYN_WB_DAMP_T,  STR_SYN_WB_DAMP_G,  PROC_ID_EXT_WB_DAMP)
DECL_TOGGLE_ITEM(g_wb_box,         STR_SYN_WB_BOX_T,   STR_SYN_WB_BOX_G,   PROC_ID_EXT_WB_BOX_POS)
DECL_TOGGLE_ITEM(g_wb_k,           STR_SYN_WB_K_T,     STR_SYN_WB_K_G,     PROC_ID_EXT_WB_KELVIN)
DECL_TOGGLE_ITEM(g_wb_tint,        STR_SYN_WB_TINT_T,  STR_SYN_WB_TINT_G,  PROC_ID_EXT_WB_TINT)
DECL_TOGGLE_ITEM(g_wb_sr,          STR_SYN_WB_SR_T,    STR_SYN_WB_SR_G,    PROC_ID_EXT_WB_STRB_R)
DECL_TOGGLE_ITEM(g_wb_sb,          STR_SYN_WB_SB_T,    STR_SYN_WB_SB_G,    PROC_ID_EXT_WB_STRB_B)
DECL_SUBMENU_ITEM(g_sub_vtrig_root, STR_SYN_VTRIG_SUB_T, STR_SYN_VTRIG_SUB_G, PROC_ID_EXT_VIS_TRIG_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_dof_root,   STR_SYN_DOF_SUB_T,   STR_SYN_DOF_SUB_G,   PROC_ID_EXT_DOF_SUBMENU)
DECL_SUBMENU_ITEM(g_sub_astro_root, STR_SYN_ASTRO_SUB_T, STR_SYN_ASTRO_SUB_G, PROC_ID_EXT_ASTRO_SUBMENU)

#define DECL_EXEC_ITEM(TAG, STR_T, STR_G, PROC_ID) \
    static const struct cmn_setting_prop_rec TAG##_recs[] = { \
        { 0x00, 0, (STR_T) }, \
        { 0x06, 0, (STR_G) }, \
        { 0x0b, 1, 2u }, \
        { 0x0c, 1, 4u }, /* style 4: direct action item */ \
        { 0x0e, 1, (uint32_t)(PROC_ID) }, \
        { 0x20, 1, 0u }, \
    }; \
    static const struct cmn_setting_props TAG##_props = { TAG##_recs, 6 };

DECL_TOGGLE_ITEM(g_p1_ev,   STR_SYN_EV_SHIELD_T, STR_SYN_EV_SHIELD_G, PROC_ID_EXT_EV_SHIELD)
DECL_TOGGLE_ITEM(g_ev_hold_item, STR_SYN_EV_HOLD_T, STR_SYN_EV_HOLD_G, PROC_ID_EXT_EV_HOLD_KEY)
DECL_TOGGLE_ITEM(g_p1_dual, STR_SYN_DUAL_HUD_T,  STR_SYN_DUAL_HUD_G,  PROC_ID_EXT_DUAL_HUD)
DECL_TOGGLE_ITEM(g_p1_pb,   STR_SYN_PB_FOCUS_T,  STR_SYN_PB_FOCUS_G,  PROC_ID_EXT_PB_FOCUS)
DECL_TOGGLE_ITEM(g_p1_tch,  STR_SYN_TOUCH_T,     STR_SYN_TOUCH_G,     PROC_ID_EXT_MENU_TOUCH)
DECL_TOGGLE_ITEM(g_p1_sfx,  STR_SYN_SFX_EN_T,    STR_SYN_SFX_EN_G,    PROC_ID_EXT_SFX_ENABLE)
DECL_TOGGLE_ITEM(g_p1_vol,  STR_SYN_SFX_VOL_T,   STR_SYN_SFX_VOL_G,   PROC_ID_EXT_SFX_VOL)

DECL_TOGGLE_ITEM(g_p2_sel,  STR_SYN_SFX_SEL_T,   STR_SYN_SFX_SEL_G,   PROC_ID_EXT_SFX_SELECT)
DECL_EXEC_ITEM  (g_p2_prv,  STR_SYN_SFX_PREV_T,  STR_SYN_SFX_PREV_G,  PROC_ID_EXT_SFX_PREVIEW)
DECL_TOGGLE_ITEM(g_p2_scan,   STR_SYN_SFX_SCAN_T,   STR_SYN_SFX_SCAN_G,   PROC_ID_EXT_SFX_RESCAN)
DECL_TOGGLE_ITEM(g_p2_mask,   STR_SYN_MASK_T,       STR_SYN_MASK_G,       PROC_ID_EXT_FRAME_MASK)
DECL_TOGGLE_ITEM(g_p2_mstyle, STR_SYN_MASK_STYLE_T, STR_SYN_MASK_STYLE_G, PROC_ID_EXT_FRAME_MASK_STYLE)
DECL_EXEC_ITEM  (g_p2_rst,    STR_SYN_RESET_T,      STR_SYN_RESET_G,      PROC_ID_EXT_RESET_ALL)

DECL_TOGGLE_ITEM(g_p3_lut_sel,  STR_SYN_LUT_SEL_T,  STR_SYN_LUT_SEL_G,  PROC_ID_EXT_LUT_SELECT)
DECL_TOGGLE_ITEM(g_p3_lut_str,  STR_SYN_LUT_STR_T,  STR_SYN_LUT_STR_G,  PROC_ID_EXT_LUT_STRENGTH)
DECL_TOGGLE_ITEM(g_p3_lut_con,  STR_SYN_LUT_CON_T,  STR_SYN_LUT_CON_G,  PROC_ID_EXT_LUT_CONTRAST)
DECL_TOGGLE_ITEM(g_p3_lut_sat,  STR_SYN_LUT_SAT_T,  STR_SYN_LUT_SAT_G,  PROC_ID_EXT_LUT_SAT)
DECL_TOGGLE_ITEM(g_p3_lut_fade, STR_SYN_LUT_FADE_T, STR_SYN_LUT_FADE_G, PROC_ID_EXT_LUT_FADE)
DECL_TOGGLE_ITEM(g_p3_lut_scan, STR_SYN_LUT_SCAN_T, STR_SYN_LUT_SCAN_G, PROC_ID_EXT_LUT_RESCAN)
DECL_TOGGLE_ITEM(g_p4_bulb14,   STR_SYN_BULB14_T,   STR_SYN_BULB14_G,   PROC_ID_EXT_BULB14)
DECL_TOGGLE_ITEM(g_p4_aspect43, STR_SYN_ASPECT43_T, STR_SYN_ASPECT43_G, PROC_ID_EXT_ASPECT43)
DECL_TOGGLE_ITEM(g_p4_staple,   STR_SYN_STAPLE_T,   STR_SYN_STAPLE_G,   PROC_ID_EXT_STAPLE)
DECL_TOGGLE_ITEM(g_p4_rlcd60,   STR_SYN_RLCD60_T,   STR_SYN_RLCD60_G,   PROC_ID_EXT_REAR_LCD60)
DECL_TOGGLE_ITEM(g_p4_ptp_raw,  STR_SYN_PTP_RAW_T,  STR_SYN_PTP_RAW_G,  PROC_ID_EXT_PTP_RAW)
DECL_TOGGLE_ITEM(g_p4_laea5,    STR_SYN_LAEA5_T,    STR_SYN_LAEA5_G,    PROC_ID_EXT_LAEA5)
DECL_TOGGLE_ITEM(g_p4_pbin,     STR_SYN_PBIN_T,     STR_SYN_PBIN_G,     PROC_ID_EXT_PIXEL_BIN)
DECL_SUBMENU_ITEM(g_p4_ftp_menu,  STR_SYN_FTP_MENU_T,  STR_SYN_FTP_MENU_G,  PROC_ID_EXT_FTP_SUBMENU)
DECL_TOGGLE_ITEM (g_p4_ftp_sync,  STR_SYN_FTP_SYNC_T,  STR_SYN_FTP_SYNC_G,  PROC_ID_EXT_FTP_SYNC)
DECL_EXEC_ITEM   (g_p4_ftp_scan,  STR_SYN_FTP_SCAN_T,  STR_SYN_FTP_SCAN_G,  PROC_ID_EXT_FTP_SCAN)
DECL_EXEC_ITEM   (g_p4_ftp_clear, STR_SYN_FTP_CLEAR_T, STR_SYN_FTP_CLEAR_G, PROC_ID_EXT_FTP_CLEAR)
DECL_EXEC_ITEM   (g_ftp_row_wifi, STR_SYN_FTP_SWIFI_T, STR_SYN_FTP_MENU_G,  PROC_ID_EXT_FTP_STAT_WIFI)
DECL_EXEC_ITEM   (g_ftp_row_ip,   STR_SYN_FTP_SIP_T,   STR_SYN_FTP_MENU_G,  PROC_ID_EXT_FTP_STAT_IP)
DECL_EXEC_ITEM   (g_ftp_row_ftp,  STR_SYN_FTP_SFTP_T,  STR_SYN_FTP_MENU_G,  PROC_ID_EXT_FTP_STAT_FTP)
DECL_TOGGLE_ITEM (g_p4_ftp_mode,  STR_SYN_FTP_MODE_T,  STR_SYN_FTP_MODE_G,  PROC_ID_EXT_FTP_MODE)
DECL_TOGGLE_ITEM (g_p4_aed_model, STR_SYN_AED_MODEL_T, STR_SYN_AED_MODEL_G, PROC_ID_EXT_AED_MODEL)
DECL_TOGGLE_ITEM (g_p4_aed_boost, STR_SYN_AED_BST_T,   STR_SYN_AED_BST_G,   PROC_ID_EXT_AED_BOOST)
DECL_TOGGLE_ITEM (g_dof_en,       STR_SYN_DOF_EN_T,    STR_SYN_DOF_EN_G,    PROC_ID_EXT_DOF_ENABLE)
DECL_TOGGLE_ITEM (g_dof_pos,      STR_SYN_DOF_POS_T,   STR_SYN_DOF_POS_G,   PROC_ID_EXT_DOF_POS)
DECL_TOGGLE_ITEM (g_dof_style,    STR_SYN_DOF_STY_T,   STR_SYN_DOF_STY_G,   PROC_ID_EXT_DOF_STYLE)
DECL_TOGGLE_ITEM (g_dof_focal,    STR_SYN_DOF_FOC_T,   STR_SYN_DOF_FOC_G,   PROC_ID_EXT_DOF_FOCAL)
DECL_TOGGLE_ITEM (g_dof_dist,     STR_SYN_DOF_DST_T,   STR_SYN_DOF_DST_G,   PROC_ID_EXT_DOF_DIST)
DECL_TOGGLE_ITEM (g_dof_range,    STR_SYN_DOF_RNG_T,   STR_SYN_DOF_RNG_G,   PROC_ID_EXT_DOF_RANGE)
DECL_TOGGLE_ITEM (g_dof_hyper,    STR_SYN_DOF_HYP_T,   STR_SYN_DOF_HYP_G,   PROC_ID_EXT_DOF_HYPER)
DECL_TOGGLE_ITEM (g_dof_mag,      STR_SYN_DOF_MAG_T,   STR_SYN_DOF_MAG_G,   PROC_ID_EXT_DOF_MAG)
DECL_TOGGLE_ITEM (g_dof_bar,      STR_SYN_DOF_BAR_T,   STR_SYN_DOF_BAR_G,   PROC_ID_EXT_DOF_BAR)
DECL_SUBMENU_ITEM(g_p3_ver,       STR_SYN_VER_T,        STR_SYN_VER_G, PROC_ID_EXT_VERSION)
DECL_EXEC_ITEM   (g_ver_row_ver,  STR_SYN_VER_VER_T,    STR_SYN_VER_G, PROC_ID_EXT_VER_VER)
DECL_EXEC_ITEM   (g_ver_row_date, STR_SYN_VER_DATE_T,   STR_SYN_VER_G, PROC_ID_EXT_VER_DATE)
DECL_EXEC_ITEM   (g_ver_row_auth, STR_SYN_VER_AUTHOR_T, STR_SYN_VER_G, PROC_ID_EXT_VER_AUTHOR)
DECL_EXEC_ITEM   (g_ver_row_note, STR_SYN_VER_NOTE_T,   STR_SYN_VER_G, PROC_ID_EXT_VER_NOTE)
DECL_EXEC_ITEM   (g_ver_row_ldr,  STR_SYN_VER_LOADER_T, STR_SYN_VER_G, PROC_ID_EXT_VER_LOADER)
DECL_EXEC_ITEM   (g_p4_af_limit,  STR_SYN_AFLIM_T,      STR_SYN_AFLIM_G, PROC_ID_EXT_AF_LIMIT)
DECL_TOGGLE_ITEM(g_p4_cfg_auto, STR_SYN_CFG_AUTO_T, STR_SYN_CFG_AUTO_G, PROC_ID_EXT_CFG_AUTOSAVE)
DECL_EXEC_ITEM  (g_p4_cfg_save, STR_SYN_CFG_SAVE_T, STR_SYN_CFG_SAVE_G, PROC_ID_EXT_CFG_SAVE)
DECL_TOGGLE_ITEM(g_p4_ui_lang, STR_SYN_LANG_TITLE, STR_SYN_LANG_GUIDE, PROC_ID_EXT_UI_LANG)
DECL_TOGGLE_ITEM(g_p4_lexp,     STR_SYN_LEXP_T,     STR_SYN_LEXP_G,     PROC_ID_EXT_LONG_EXP)
DECL_TOGGLE_ITEM(g_p4_pbwave,   STR_SYN_PBWAVE_T,   STR_SYN_PBWAVE_G,   PROC_ID_EXT_PB_WAVE)
DECL_TOGGLE_ITEM(g_p4_lvwave,   STR_SYN_LVWAVE_T,   STR_SYN_LVWAVE_G,   PROC_ID_EXT_LV_WAVE)
DECL_TOGGLE_ITEM(g_p4_radial_key, STR_SYN_RADIAL_SHORTCUT_T, STR_SYN_RADIAL_SHORTCUT_G, PROC_ID_EXT_RADIAL_SHORTCUT)
DECL_TOGGLE_ITEM(g_p4_liro,     STR_SYN_LIRO_MENU_T, STR_SYN_LIRO_MENU_G, PROC_ID_EXT_LIRO_MENU)
DECL_TOGGLE_ITEM(g_p5_gyro_log, STR_SYN_GYRO_LOG_T,  STR_SYN_GYRO_LOG_G,  PROC_ID_EXT_GYRO_LOG)
DECL_TOGGLE_ITEM(g_p5_vtrig_mode, STR_SYN_VTRIG_MODE_T, STR_SYN_VTRIG_MODE_G, PROC_ID_EXT_VIS_TRIG_MODE)
DECL_TOGGLE_ITEM(g_p5_vtrig_sens, STR_SYN_VTRIG_SENS_T, STR_SYN_VTRIG_SENS_G, PROC_ID_EXT_VIS_TRIG_SENS)
DECL_TOGGLE_ITEM(g_p5_vtrig_zone, STR_SYN_VTRIG_ZONE_T, STR_SYN_VTRIG_ZONE_G, PROC_ID_EXT_VIS_TRIG_ZONE)
DECL_TOGGLE_ITEM(g_astro_en,     STR_SYN_ASTRO_EN_T,     STR_SYN_ASTRO_EN_G,     PROC_ID_EXT_ASTRO_ENABLE)
DECL_TOGGLE_ITEM(g_astro_lat,    STR_SYN_ASTRO_LAT_T,    STR_SYN_ASTRO_LAT_G,    PROC_ID_EXT_ASTRO_LAT)
DECL_TOGGLE_ITEM(g_astro_az,     STR_SYN_ASTRO_AZ_T,     STR_SYN_ASTRO_AZ_G,     PROC_ID_EXT_ASTRO_AZ)
DECL_TOGGLE_ITEM(g_astro_roll,   STR_SYN_ASTRO_ROLL_T,   STR_SYN_ASTRO_ROLL_G,   PROC_ID_EXT_ASTRO_ROLL)
DECL_TOGGLE_ITEM(g_astro_focal,  STR_SYN_ASTRO_FOCAL_T,  STR_SYN_ASTRO_FOCAL_G,  PROC_ID_EXT_ASTRO_FOCAL)
DECL_TOGGLE_ITEM(g_astro_stroke, STR_SYN_ASTRO_STROKE_T, STR_SYN_ASTRO_STROKE_G, PROC_ID_EXT_ASTRO_STROKE)
DECL_TOGGLE_ITEM(g_astro_pol,    STR_SYN_ASTRO_POL_T,    STR_SYN_ASTRO_POL_G,    PROC_ID_EXT_ASTRO_POL)
DECL_EXEC_ITEM  (g_astro_test,   STR_SYN_ASTRO_TEST_T,   STR_SYN_ASTRO_TEST_G,   PROC_ID_EXT_ASTRO_TEST)
DECL_EXEC_ITEM  (g_astro_stat,   STR_SYN_ASTRO_STAT_T,   STR_SYN_ASTRO_STAT_G,   PROC_ID_EXT_ASTRO_STAT)
DECL_TOGGLE_ITEM(g_p4_wifi5g,   STR_SYN_WIFI5G_T,   STR_SYN_WIFI5G_G,   PROC_ID_EXT_WIFI5G)
DECL_TOGGLE_ITEM(g_p4_lut_hl,   STR_SYN_LUT_HL_T,   STR_SYN_LUT_HL_G,   PROC_ID_EXT_LUT_HIGHLIGHTS)
DECL_TOGGLE_ITEM(g_p4_lut_sh,   STR_SYN_LUT_SH_T,   STR_SYN_LUT_SH_G,   PROC_ID_EXT_LUT_SHADOWS)
DECL_TOGGLE_ITEM(g_p4_lut_pack, STR_SYN_LUT_PACK_T, STR_SYN_LUT_PACK_G, PROC_ID_EXT_LUT_PACK)

DECL_EXEC_ITEM  (g_fb_start,    STR_SYN_FB_START_T, STR_SYN_FB_START_G, PROC_ID_EXT_FB_START)
DECL_EXEC_ITEM  (g_dexp_clr,    STR_SYN_DEXP_CLR_T, STR_SYN_DEXP_CLR_G, PROC_ID_EXT_DEXP_CLEAR)
DECL_EXEC_ITEM  (g_dexp_br,     STR_SYN_DEXP_BR_T,  STR_SYN_DEXP_BR_G,  PROC_ID_EXT_DEXP_BROWSE)
DECL_TOGGLE_ITEM(g_wb_sample,   STR_SYN_WB_SAMPLE_T,STR_SYN_WB_SAMPLE_G,PROC_ID_EXT_WB_SAMPLE)
DECL_EXEC_ITEM  (g_wb_open,     STR_SYN_WB_OPEN_T,  STR_SYN_WB_OPEN_G,  PROC_ID_EXT_WB_OPEN_VIEW)
DECL_TOGGLE_ITEM(g_wb_key,      STR_SYN_WB_KEY_T,   STR_SYN_WB_KEY_G,   PROC_ID_EXT_WB_SHORTCUT)
DECL_TOGGLE_ITEM(g_wb_take,     STR_SYN_WB_TAKE_T,  STR_SYN_WB_TAKE_G,  PROC_ID_EXT_WB_TAKEOVER)
DECL_TOGGLE_ITEM(g_wb_wp,       STR_SYN_WB_WP_T,    STR_SYN_WB_WP_G,    PROC_ID_EXT_WB_WP_ASSIST)
DECL_TOGGLE_ITEM(g_wb_clm,      STR_SYN_WB_CLM_T,   STR_SYN_WB_CLM_G,   PROC_ID_EXT_WB_CLAMP)
DECL_TOGGLE_ITEM(g_wb_zw,       STR_SYN_WB_ZW_T,    STR_SYN_WB_ZW_G,    PROC_ID_EXT_WB_ZWARM)
DECL_TOGGLE_ITEM(g_wb_zm,       STR_SYN_WB_ZM_T,    STR_SYN_WB_ZM_G,    PROC_ID_EXT_WB_ZMID)
DECL_TOGGLE_ITEM(g_wb_zc,       STR_SYN_WB_ZC_T,    STR_SYN_WB_ZC_G,    PROC_ID_EXT_WB_ZCOOL)
DECL_SUBMENU_ITEM(g_sub_rad_root, STR_SYN_RAD_SUB_T, STR_SYN_RAD_SUB_G, PROC_ID_EXT_RADIAL_SUBMENU)
DECL_TOGGLE_ITEM(g_rad_trig,    STR_SYN_RAD_TRIG_T, STR_SYN_RAD_TRIG_G, PROC_ID_EXT_RADIAL_TRIG)
DECL_EXEC_ITEM  (g_rad_cfg,     STR_SYN_RAD_CFG_T,  STR_SYN_RAD_CFG_G,  PROC_ID_EXT_RADIAL_CFG)
DECL_EXEC_ITEM  (g_wb_ref,      STR_SYN_WB_REF_T,   STR_SYN_WB_REF_G,   PROC_ID_EXT_WB_CAP_REF)
DECL_EXEC_ITEM  (g_wb_save,     STR_SYN_WB_SAVE_T,  STR_SYN_WB_SAVE_G,  PROC_ID_EXT_WB_SAVE_SD)
DECL_EXEC_ITEM  (g_wb_load,     STR_SYN_WB_LOAD_T,  STR_SYN_WB_LOAD_G,  PROC_ID_EXT_WB_LOAD_SD)
DECL_TOGGLE_ITEM(g_fb_shots,    STR_SYN_FB_SHOTS_T, STR_SYN_FB_SHOTS_G, PROC_ID_EXT_FB_SHOTS)
DECL_TOGGLE_ITEM(g_fb_step,     STR_SYN_FB_STEP_T,  STR_SYN_FB_STEP_G,  PROC_ID_EXT_FB_STEP)
DECL_TOGGLE_ITEM(g_fb_dir,      STR_SYN_FB_DIR_T,   STR_SYN_FB_DIR_G,   PROC_ID_EXT_FB_DIR)
DECL_TOGGLE_ITEM(g_fb_grp,      STR_SYN_FB_GRP_T,   STR_SYN_FB_GRP_G,   PROC_ID_EXT_FB_GROUP)
DECL_TOGGLE_ITEM(g_fb_ret,      STR_SYN_FB_RET_T,   STR_SYN_FB_RET_G,   PROC_ID_EXT_FB_RETURN)
DECL_TOGGLE_ITEM(g_fb_hud,      STR_SYN_FB_HUD_T,   STR_SYN_FB_HUD_G,   PROC_ID_EXT_FB_HUD)
DECL_TOGGLE_ITEM(g_fb_key,      STR_SYN_FB_KEY_T,   STR_SYN_FB_KEY_G,   PROC_ID_EXT_FB_SHORTCUT)
DECL_EXEC_ITEM  (g_fb_open,     STR_SYN_FB_OPEN_T,  STR_SYN_FB_OPEN_G,  PROC_ID_EXT_FB_VIEW_OPEN)
DECL_TOGGLE_ITEM(g_vid_en,      STR_SYN_VID_EN_T,   STR_SYN_VID_EN_G,   PROC_ID_EXT_VID_ENABLE)
DECL_TOGGLE_ITEM(g_vid_os,      STR_SYN_VID_OS_T,   STR_SYN_VID_OS_G,   PROC_ID_EXT_VID_OS_MODE)
DECL_TOGGLE_ITEM(g_vid_gop,     STR_SYN_VID_GOP_T,  STR_SYN_VID_GOP_G,  PROC_ID_EXT_VID_GOP_MODE)
DECL_TOGGLE_ITEM(g_vid_tier,    STR_SYN_VID_TIER_T, STR_SYN_VID_TIER_G, PROC_ID_EXT_VID_MAX_TIER)
DECL_TOGGLE_ITEM(g_vid_codec,   STR_SYN_VID_CODEC_T,STR_SYN_VID_CODEC_G,PROC_ID_EXT_VID_CODEC)
DECL_TOGGLE_ITEM(g_vid_nr,      STR_SYN_VID_NR_T,   STR_SYN_VID_NR_G,   PROC_ID_EXT_VID_NR_MODE)
DECL_TOGGLE_ITEM(g_vid_dcv,     STR_SYN_VID_DCV_T,  STR_SYN_VID_DCV_G,  PROC_ID_EXT_VID_DCV)
DECL_TOGGLE_ITEM(g_vid_rec_frame, STR_SYN_REC_FRAME_T, STR_SYN_REC_FRAME_G, PROC_ID_EXT_REC_FRAME)
DECL_TOGGLE_ITEM(g_vid_chroma,    STR_SYN_VID_CHROMA_T, STR_SYN_VID_CHROMA_G, PROC_ID_EXT_VID_CHROMA)
DECL_TOGGLE_ITEM(g_p3_dcal,     STR_SYN_DCAL_T,        STR_SYN_DCAL_G,        PROC_ID_EXT_DISPLAY_CAL)
DECL_EXEC_ITEM  (g_dcal_live,   STR_SYN_DCAL_LIVE_T,   STR_SYN_DCAL_LIVE_G,   PROC_ID_EXT_DCAL_LIVE)
DECL_TOGGLE_ITEM(g_dcal_temp,   STR_SYN_DCAL_TEMP_T,   STR_SYN_DCAL_TEMP_G,   PROC_ID_EXT_DCAL_TEMP)
DECL_TOGGLE_ITEM(g_dcal_tint,   STR_SYN_DCAL_TINT_T,   STR_SYN_DCAL_TINT_G,   PROC_ID_EXT_DCAL_TINT)
DECL_TOGGLE_ITEM(g_dcal_sat,    STR_SYN_DCAL_SAT_T,    STR_SYN_DCAL_SAT_G,    PROC_ID_EXT_DCAL_SAT)
DECL_TOGGLE_ITEM(g_dcal_hue,    STR_SYN_DCAL_HUE_T,    STR_SYN_DCAL_HUE_G,    PROC_ID_EXT_DCAL_HUE)
DECL_TOGGLE_ITEM(g_dcal_rgain,  STR_SYN_DCAL_RGAIN_T,  STR_SYN_DCAL_RGAIN_G,  PROC_ID_EXT_DCAL_RGAIN)
DECL_TOGGLE_ITEM(g_dcal_ggain,  STR_SYN_DCAL_GGAIN_T,  STR_SYN_DCAL_GGAIN_G,  PROC_ID_EXT_DCAL_GGAIN)
DECL_TOGGLE_ITEM(g_dcal_bgain,  STR_SYN_DCAL_BGAIN_T,  STR_SYN_DCAL_BGAIN_G,  PROC_ID_EXT_DCAL_BGAIN)
DECL_EXEC_ITEM  (g_dcal_save,   STR_SYN_DCAL_SAVE_T,   STR_SYN_DCAL_SAVE_G,   PROC_ID_EXT_DCAL_SAVE_SD)
DECL_EXEC_ITEM  (g_dcal_reset,  STR_SYN_DCAL_RESET_T,  STR_SYN_DCAL_RESET_G,  PROC_ID_EXT_DCAL_RESET)
DECL_TOGGLE_ITEM(g_dcal_key,    STR_SYN_DCAL_KEY_T,    STR_SYN_DCAL_KEY_G,    PROC_ID_EXT_DCAL_SHORTCUT)
DECL_TOGGLE_ITEM(g_dcal_side,   STR_SYN_DCAL_SIDE_T,   STR_SYN_DCAL_SIDE_G,   PROC_ID_EXT_DCAL_SIDE)
DECL_TOGGLE_ITEM(g_dcal_s1,     STR_SYN_DCAL_S1_T,     STR_SYN_DCAL_S1_G,     PROC_ID_EXT_DCAL_S1_EXIT)
DECL_EXEC_ITEM  (g_dcal_open_tone,  STR_SYN_DCAL_OPEN_TONE_T,  STR_SYN_DCAL_OPEN_TONE_G,  PROC_ID_EXT_DCAL_OPEN_TONE)
DECL_EXEC_ITEM  (g_dcal_open_basic, STR_SYN_DCAL_OPEN_BASIC_T, STR_SYN_DCAL_OPEN_BASIC_G, PROC_ID_EXT_DCAL_OPEN_BASIC)
DECL_TOGGLE_ITEM(g_p3_perf,     STR_SYN_PERF_T,        STR_SYN_PERF_G,        PROC_ID_EXT_PERF_FIX)
DECL_EXEC_ITEM  (g_p4_lut_open, STR_SYN_LUTVIEW_OPEN_T,STR_SYN_LUTVIEW_OPEN_G,PROC_ID_EXT_LUT_LIVE_PICK)
DECL_TOGGLE_ITEM(g_p4_lut_key,  STR_SYN_LUTVIEW_KEY_T, STR_SYN_LUTVIEW_KEY_G, PROC_ID_EXT_LUT_SHORTCUT)
DECL_TOGGLE_ITEM(g_p4_lut_side, STR_SYN_LUTVIEW_SIDE_T,STR_SYN_LUTVIEW_SIDE_G,PROC_ID_EXT_LUT_SIDE)
DECL_TOGGLE_ITEM(g_p4_lut_s1,   STR_SYN_LUTVIEW_S1_T,  STR_SYN_LUTVIEW_S1_G,  PROC_ID_EXT_LUT_S1_EXIT)
DECL_TOGGLE_ITEM(g_sub_lut_mode, STR_SYN_LUT_MODE_T,   STR_SYN_LUT_MODE_G,    PROC_ID_EXT_LUT_MODE)

#define DECL_OPT_REC(TAG, STR_T, STR_G, ICON, STAT, VAL) \
    static const struct cmn_setting_prop_rec TAG##_recs[] = { \
        { 0x00, 0, (STR_T) }, \
        { 0x01, 0, (ICON) }, \
        { 0x05, 0, (STAT) }, \
        { 0x06, 0, (STR_G) }, \
        { 0x0b, 1, 0u }, \
        { 0x0c, 1, 1u }, \
        { 0x0f, 1, (uint32_t)(VAL) }, \
        { 0x10, 1, (uint32_t)(VAL) }, \
    }; \
    static const struct cmn_setting_props TAG##_props = { TAG##_recs, 8 };

/* Shared ON/OFF option children for binary toggles */
DECL_OPT_REC(g_opt_on_ev,   SONY_STR_ON,  STR_SYN_EV_SHIELD_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_ev,  SONY_STR_OFF, STR_SYN_EV_SHIELD_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dh,   SONY_STR_ON,  STR_SYN_DUAL_HUD_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dh,  SONY_STR_OFF, STR_SYN_DUAL_HUD_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_tch,    SONY_STR_ON,  STR_SYN_TOUCH_G,     SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_tch,   SONY_STR_OFF, STR_SYN_TOUCH_G,     SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_bulb14,   SONY_STR_ON,  STR_SYN_BULB14_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_bulb14,  SONY_STR_OFF, STR_SYN_BULB14_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_aspect43, SONY_STR_ON,  STR_SYN_ASPECT43_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_aspect43,SONY_STR_OFF, STR_SYN_ASPECT43_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_fb_ret,   SONY_STR_ON,  STR_SYN_FB_RET_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_fb_ret,  SONY_STR_OFF, STR_SYN_FB_RET_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_fb_grp,   SONY_STR_ON,  STR_SYN_FB_GRP_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_fb_grp,  SONY_STR_OFF, STR_SYN_FB_GRP_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_fb_hud,   SONY_STR_ON,  STR_SYN_FB_HUD_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_fb_hud,  SONY_STR_OFF, STR_SYN_FB_HUD_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_liro,     SONY_STR_ON,  STR_SYN_LIRO_MENU_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_liro,    SONY_STR_OFF, STR_SYN_LIRO_MENU_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_gyro_log, SONY_STR_ON,  STR_SYN_GYRO_LOG_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_gyro_log,SONY_STR_OFF, STR_SYN_GYRO_LOG_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_vid_en,   SONY_STR_ON,  STR_SYN_VID_EN_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_vid_en,  SONY_STR_OFF, STR_SYN_VID_EN_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_perf,     SONY_STR_ON,  STR_SYN_PERF_G,       SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_perf,    SONY_STR_OFF, STR_SYN_PERF_G,       SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_wb_take,  SONY_STR_ON,  STR_SYN_WB_TAKE_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_wb_take, SONY_STR_OFF, STR_SYN_WB_TAKE_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_wb_samp,  SONY_STR_ON,  STR_SYN_WB_SAMPLE_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_wb_samp, SONY_STR_OFF, STR_SYN_WB_SAMPLE_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_lut_s1,   SONY_STR_ON,  STR_SYN_LUTVIEW_S1_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_lut_s1,  SONY_STR_OFF, STR_SYN_LUTVIEW_S1_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dcal_s1,  SONY_STR_ON,  STR_SYN_DCAL_S1_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dcal_s1, SONY_STR_OFF, STR_SYN_DCAL_S1_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_staple,   SONY_STR_ON,  STR_SYN_STAPLE_G,     SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_staple,  SONY_STR_OFF, STR_SYN_STAPLE_G,     SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_cfg_auto, SONY_STR_ON,  STR_SYN_CFG_AUTO_G,   SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_cfg_auto,SONY_STR_OFF, STR_SYN_CFG_AUTO_G,   SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rlcd60,   SONY_STR_ON,  STR_SYN_RLCD60_G,     SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rlcd60,  SONY_STR_OFF, STR_SYN_RLCD60_G,     SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_ptp_raw,  SONY_STR_ON,  STR_SYN_PTP_RAW_G,    SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_ptp_raw, SONY_STR_OFF, STR_SYN_PTP_RAW_G,    SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_laea5,    SONY_STR_ON,  STR_SYN_LAEA5_G,      SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_laea5,   SONY_STR_OFF, STR_SYN_LAEA5_G,      SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_pbin,     SONY_STR_ON,  STR_SYN_PBIN_G,       SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_pbin,    SONY_STR_OFF, STR_SYN_PBIN_G,       SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_aed_boost,  SONY_STR_ON,  STR_SYN_AED_BST_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_aed_boost, SONY_STR_OFF, STR_SYN_AED_BST_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_en,     SONY_STR_ON,  STR_SYN_DOF_EN_G,   SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_en,    SONY_STR_OFF, STR_SYN_DOF_EN_G,   SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_foc,    SONY_STR_ON,  STR_SYN_DOF_FOC_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_foc,   SONY_STR_OFF, STR_SYN_DOF_FOC_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_dst,    SONY_STR_ON,  STR_SYN_DOF_DST_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_dst,   SONY_STR_OFF, STR_SYN_DOF_DST_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_rng,    SONY_STR_ON,  STR_SYN_DOF_RNG_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_rng,   SONY_STR_OFF, STR_SYN_DOF_RNG_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_hyp,    SONY_STR_ON,  STR_SYN_DOF_HYP_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_hyp,   SONY_STR_OFF, STR_SYN_DOF_HYP_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_mag,    SONY_STR_ON,  STR_SYN_DOF_MAG_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_mag,   SONY_STR_OFF, STR_SYN_DOF_MAG_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_dof_bar,    SONY_STR_ON,  STR_SYN_DOF_BAR_G,  SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_dof_bar,   SONY_STR_OFF, STR_SYN_DOF_BAR_G,  SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_dof_pos_top,   STR_SYN_DOF_POS_TOP, STR_SYN_DOF_POS_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_dof_pos_bot,   STR_SYN_DOF_POS_BOT, STR_SYN_DOF_POS_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_dof_sty_out,   STR_SYN_DOF_STY_OUT, STR_SYN_DOF_STY_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_dof_sty_pill,  STR_SYN_DOF_STY_PILL, STR_SYN_DOF_STY_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_on_astro_en,    SONY_STR_ON,  STR_SYN_ASTRO_EN_G,   SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_astro_en,   SONY_STR_OFF, STR_SYN_ASTRO_EN_G,   SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_astro_roll,  SONY_STR_ON,  STR_SYN_ASTRO_ROLL_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_astro_roll, SONY_STR_OFF, STR_SYN_ASTRO_ROLL_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_ftp,      SONY_STR_ON,  STR_SYN_FTP_SYNC_G,   SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_ftp,     SONY_STR_OFF, STR_SYN_FTP_SYNC_G,   SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_ftp_m_raw,   STR_SYN_FTP_MODE_RAW, STR_SYN_FTP_MODE_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_ftp_m_rj,    STR_SYN_FTP_MODE_RJ,  STR_SYN_FTP_MODE_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_ftp_m_jpg,   STR_SYN_FTP_MODE_JPG, STR_SYN_FTP_MODE_G, 0u, 0u, 2u)
DECL_OPT_REC(g_opt_aed_m_scan,  STR_SYN_AED_M_SCAN,          STR_SYN_AED_MODEL_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_aed_m_fac,   STR_SYN_AED_M_FAC,           STR_SYN_AED_MODEL_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_aed_m_d0,    STR_SYN_AED_M_DYN_BASE + 0u, STR_SYN_AED_MODEL_G, 0u, 0u, 2u)
DECL_OPT_REC(g_opt_aed_m_d1,    STR_SYN_AED_M_DYN_BASE + 1u, STR_SYN_AED_MODEL_G, 0u, 0u, 3u)
DECL_OPT_REC(g_opt_aed_m_d2,    STR_SYN_AED_M_DYN_BASE + 2u, STR_SYN_AED_MODEL_G, 0u, 0u, 4u)
DECL_OPT_REC(g_opt_aed_m_d3,    STR_SYN_AED_M_DYN_BASE + 3u, STR_SYN_AED_MODEL_G, 0u, 0u, 5u)
DECL_OPT_REC(g_opt_aed_m_d4,    STR_SYN_AED_M_DYN_BASE + 4u, STR_SYN_AED_MODEL_G, 0u, 0u, 6u)
DECL_OPT_REC(g_opt_aed_m_d5,    STR_SYN_AED_M_DYN_BASE + 5u, STR_SYN_AED_MODEL_G, 0u, 0u, 7u)
DECL_OPT_REC(g_opt_aed_m_d6,    STR_SYN_AED_M_DYN_BASE + 6u, STR_SYN_AED_MODEL_G, 0u, 0u, 8u)
DECL_OPT_REC(g_opt_aed_m_d7,    STR_SYN_AED_M_DYN_BASE + 7u, STR_SYN_AED_MODEL_G, 0u, 0u, 9u)
DECL_OPT_REC(g_opt_aed_m_d8,    STR_SYN_AED_M_DYN_BASE + 8u, STR_SYN_AED_MODEL_G, 0u, 0u, 10u)
DECL_OPT_REC(g_opt_aed_m_d9,    STR_SYN_AED_M_DYN_BASE + 9u, STR_SYN_AED_MODEL_G, 0u, 0u, 11u)
DECL_OPT_REC(g_opt_aed_m_d10,   STR_SYN_AED_M_DYN_BASE + 10u, STR_SYN_AED_MODEL_G, 0u, 0u, 12u)
DECL_OPT_REC(g_opt_aed_m_d11,   STR_SYN_AED_M_DYN_BASE + 11u, STR_SYN_AED_MODEL_G, 0u, 0u, 13u)
DECL_OPT_REC(g_opt_on_rawov_all,  SONY_STR_ON,  STR_SYN_RAWOV_ALL_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rawov_all, SONY_STR_OFF, STR_SYN_RAWOV_ALL_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rawov_pga,  SONY_STR_ON,  STR_SYN_RAWOV_PGA_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rawov_pga, SONY_STR_OFF, STR_SYN_RAWOV_PGA_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rawov_lim28,  SONY_STR_ON,  STR_SYN_RAWOV_LIM28_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rawov_lim28, SONY_STR_OFF, STR_SYN_RAWOV_LIM28_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rawov_shd,  SONY_STR_ON,  STR_SYN_RAWOV_SHD_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rawov_shd, SONY_STR_OFF, STR_SYN_RAWOV_SHD_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rawov_lga,  SONY_STR_ON,  STR_SYN_RAWOV_LGA_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rawov_lga, SONY_STR_OFF, STR_SYN_RAWOV_LGA_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rawov_mxcm,  SONY_STR_ON,  STR_SYN_RAWOV_MXCM_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rawov_mxcm, SONY_STR_OFF, STR_SYN_RAWOV_MXCM_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)
DECL_OPT_REC(g_opt_on_rec_frame,  SONY_STR_ON,  STR_SYN_REC_FRAME_G, SONY_ICON_ON,  SONY_STAT_ON,  0u)
DECL_OPT_REC(g_opt_off_rec_frame, SONY_STR_OFF, STR_SYN_REC_FRAME_G, SONY_ICON_OFF, SONY_STAT_OFF, 1u)

/* Focus bracket direction options (0=Near->Far, 1=Far->Near) */
DECL_OPT_REC(g_opt_fb_dir_far,  STR_SYN_FB_DIR_FAR,  STR_SYN_FB_DIR_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_fb_dir_near, STR_SYN_FB_DIR_NEAR, STR_SYN_FB_DIR_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_fb_dir_around, STR_SYN_FB_DIR_AROUND, STR_SYN_FB_DIR_G, 0u, 0u, 2u)

/* Playback focus reticle style options (0=Off, 1=Small, 2=Large) */
DECL_OPT_REC(g_opt_pb_m0, STR_SYN_SFX_MODE_OFF, STR_SYN_PB_FOCUS_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_pb_m1, STR_SYN_PB_SMALL,     STR_SYN_PB_FOCUS_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_pb_m2, STR_SYN_PB_LARGE,     STR_SYN_PB_FOCUS_G, 0u, 0u, 2u)

/* Playback scopes options (0=Off, 1=Luma, 2=Parade, 3=Wave+Vec, 4=FalseColor) */
DECL_OPT_REC(g_opt_pbwave_m0, STR_SYN_SFX_MODE_OFF,      STR_SYN_PBWAVE_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_pbwave_m1, STR_SYN_PBWAVE_LUMA,       STR_SYN_PBWAVE_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_pbwave_m2, STR_SYN_PBWAVE_PARADE,     STR_SYN_PBWAVE_G, 0u, 0u, 2u)
DECL_OPT_REC(g_opt_pbwave_m3, STR_SYN_PBWAVE_WAVEVEC,    STR_SYN_PBWAVE_G, 0u, 0u, 3u)
DECL_OPT_REC(g_opt_pbwave_m4, STR_SYN_PBWAVE_FALSECOLOR, STR_SYN_PBWAVE_G, 0u, 0u, 4u)

/* Live-View scopes options (0=Off, 1=Luma, 2=Parade, 3=Wave+Vec, 4=FalseColor) */
DECL_OPT_REC(g_opt_lvwave_m0, STR_SYN_SFX_MODE_OFF,      STR_SYN_LVWAVE_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_lvwave_m1, STR_SYN_LVWAVE_LUMA,       STR_SYN_LVWAVE_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_lvwave_m2, STR_SYN_LVWAVE_PARADE,     STR_SYN_LVWAVE_G, 0u, 0u, 2u)
DECL_OPT_REC(g_opt_lvwave_m3, STR_SYN_LVWAVE_WAVEVEC,    STR_SYN_LVWAVE_G, 0u, 0u, 3u)
DECL_OPT_REC(g_opt_lvwave_m4, STR_SYN_LVWAVE_FALSECOLOR, STR_SYN_LVWAVE_G, 0u, 0u, 4u)

/* Live-view framing mask options (0=Off, 1=4:3, 2=1:1, 3=2.35:1) */
DECL_OPT_REC(g_opt_mask_m0, STR_SYN_SFX_MODE_OFF, STR_SYN_MASK_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_mask_m1, STR_SYN_MASK_43,      STR_SYN_MASK_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_mask_m2, STR_SYN_MASK_11,      STR_SYN_MASK_G, 0u, 0u, 2u)
DECL_OPT_REC(g_opt_mask_m3, STR_SYN_MASK_235,     STR_SYN_MASK_G, 0u, 0u, 3u)

/* Live-view framing mask display style options (0=Semi, 1=Solid, 2=Line) */
DECL_OPT_REC(g_opt_mstyle_m0, STR_SYN_MASK_STYLE_SEMI,  STR_SYN_MASK_STYLE_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_mstyle_m1, STR_SYN_MASK_STYLE_SOLID, STR_SYN_MASK_STYLE_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_mstyle_m2, STR_SYN_MASK_STYLE_LINE,  STR_SYN_MASK_STYLE_G, 0u, 0u, 2u)

/* Shutter SFX mode options (0=Off, 1=Mech, 2=EShut, 3=Both) */
DECL_OPT_REC(g_opt_sfx_m0, STR_SYN_SFX_MODE_OFF,   STR_SYN_SFX_EN_G, 0u, 0u, A7R3_SFX_MODE_OFF)
DECL_OPT_REC(g_opt_sfx_m1, STR_SYN_SFX_MODE_MECH,  STR_SYN_SFX_EN_G, 0u, 0u, A7R3_SFX_MODE_MECH)
DECL_OPT_REC(g_opt_sfx_m2, STR_SYN_SFX_MODE_ESHUT, STR_SYN_SFX_EN_G, 0u, 0u, A7R3_SFX_MODE_ESHUT)
DECL_OPT_REC(g_opt_sfx_m3, STR_SYN_SFX_MODE_BOTH,  STR_SYN_SFX_EN_G, 0u, 0u, A7R3_SFX_MODE_BOTH)

/* SD scan completion options (2 children required for ViewSettingMenu Level-2 popup) */
DECL_OPT_REC(g_opt_scan_done,     STR_SYN_SFX_SCAN_DONE, STR_SYN_SFX_SCAN_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_scan_ok,       STR_SYN_SFX_SCAN_OK,   STR_SYN_SFX_SCAN_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_lut_scan_done, STR_SYN_LUT_SCAN_DONE, STR_SYN_LUT_SCAN_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_lut_scan_ok,   STR_SYN_LUT_SCAN_OK,   STR_SYN_LUT_SCAN_G, 0u, 0u, 1u)

/* Volume options (0=Low, 1=Mid, 2=High) */
DECL_OPT_REC(g_opt_vol0, STR_SYN_VOL_LOW,  STR_SYN_SFX_VOL_G, 0u, 0u, 0u)
DECL_OPT_REC(g_opt_vol1, STR_SYN_VOL_MID,  STR_SYN_SFX_VOL_G, 0u, 0u, 1u)
DECL_OPT_REC(g_opt_vol2, STR_SYN_VOL_HIGH, STR_SYN_SFX_VOL_G, 0u, 0u, 2u)

/* Sound track dynamic option table (0..16) */
static struct cmn_setting_prop_rec g_sfx_opt_recs[A7R3_SFX_MAX_TOTAL][8];
static struct cmn_setting_props g_sfx_opt_props[A7R3_SFX_MAX_TOTAL];
static struct cmn_setting_node g_sfx_opt_nodes[A7R3_SFX_MAX_TOTAL];
static void *g_sfx_opt_ptrs[A7R3_SFX_MAX_TOTAL];

/* LUT Page 3 dynamic option tables */
static struct cmn_setting_prop_rec g_lut_opt_recs[A7R3_LUT_MAX_TOTAL][8];
static struct cmn_setting_props g_lut_opt_props[A7R3_LUT_MAX_TOTAL];
static struct cmn_setting_node g_lut_opt_nodes[A7R3_LUT_MAX_TOTAL];
static void *g_lut_opt_ptrs[A7R3_LUT_MAX_TOTAL];

static struct cmn_setting_prop_rec g_lut_str_recs[20][8];
static struct cmn_setting_props g_lut_str_props[20];
static struct cmn_setting_node g_lut_str_nodes[20];
static void *g_lut_str_ptrs[20];

static struct cmn_setting_prop_rec g_lut_con_recs[7][8];
static struct cmn_setting_props g_lut_con_props[7];
static struct cmn_setting_node g_lut_con_nodes[7];
static void *g_lut_con_ptrs[7];

static struct cmn_setting_prop_rec g_lut_sat_recs[7][8];
static struct cmn_setting_props g_lut_sat_props[7];
static struct cmn_setting_node g_lut_sat_nodes[7];
static void *g_lut_sat_ptrs[7];

static struct cmn_setting_prop_rec g_lut_fade_recs[10][8];
static struct cmn_setting_props g_lut_fade_props[10];
static struct cmn_setting_node g_lut_fade_nodes[10];
static void *g_lut_fade_ptrs[10];

static struct cmn_setting_prop_rec g_lut_hl_recs[7][8];
static struct cmn_setting_props g_lut_hl_props[7];
static struct cmn_setting_node g_lut_hl_nodes[7];
static void *g_lut_hl_ptrs[7];

static struct cmn_setting_prop_rec g_lut_sh_recs[7][8];
static struct cmn_setting_props g_lut_sh_props[7];
static struct cmn_setting_node g_lut_sh_nodes[7];
static void *g_lut_sh_ptrs[7];

static struct cmn_setting_prop_rec g_lut_pack_recs[A7R3_LUT_MAX_PACKS][8];
static struct cmn_setting_props g_lut_pack_props[A7R3_LUT_MAX_PACKS];
static struct cmn_setting_node g_lut_pack_nodes[A7R3_LUT_MAX_PACKS];
static void *g_lut_pack_ptrs[A7R3_LUT_MAX_PACKS];

/* 5GHz Wi-Fi multi-channel options (0..5) */
static struct cmn_setting_prop_rec g_wifi5g_opt_recs[A7R3_WIFI5G_MODE_COUNT][8];
static struct cmn_setting_props g_wifi5g_opt_props[A7R3_WIFI5G_MODE_COUNT];
static struct cmn_setting_node g_wifi5g_opt_nodes[A7R3_WIFI5G_MODE_COUNT];
static void *g_wifi5g_opt_ptrs[A7R3_WIFI5G_MODE_COUNT];

/* Focus Bracketing sub-menu dynamic option tables */
static struct cmn_setting_prop_rec g_fb_shots_opt_recs[A7R3_FB_SHOTS_COUNT][8];
static struct cmn_setting_props g_fb_shots_opt_props[A7R3_FB_SHOTS_COUNT];
static struct cmn_setting_node g_fb_shots_opt_nodes[A7R3_FB_SHOTS_COUNT];
static void *g_fb_shots_ptrs[A7R3_FB_SHOTS_COUNT];

static struct cmn_setting_prop_rec g_fb_step_opt_recs[A7R3_FB_STEP_COUNT][8];
static struct cmn_setting_props g_fb_step_opt_props[A7R3_FB_STEP_COUNT];
static struct cmn_setting_node g_fb_step_opt_nodes[A7R3_FB_STEP_COUNT];
static void *g_fb_step_ptrs[A7R3_FB_STEP_COUNT];

static struct cmn_setting_node g_fb_dir_nodes[3];
static void *g_fb_dir_ptrs[3] = { &g_fb_dir_nodes[0], &g_fb_dir_nodes[1], &g_fb_dir_nodes[2] };

/* Video enhancement sub-menu dynamic option tables */
static struct cmn_setting_prop_rec g_vid_os_opt_recs[A7R3_VID_OS_OPT_COUNT][8];
static struct cmn_setting_props g_vid_os_opt_props[A7R3_VID_OS_OPT_COUNT];
static struct cmn_setting_node g_vid_os_opt_nodes[A7R3_VID_OS_OPT_COUNT];
static void *g_vid_os_ptrs[A7R3_VID_OS_OPT_COUNT];

static struct cmn_setting_prop_rec g_vid_gop_opt_recs[A7R3_VID_GOP_OPT_COUNT][8];
static struct cmn_setting_props g_vid_gop_opt_props[A7R3_VID_GOP_OPT_COUNT];
static struct cmn_setting_node g_vid_gop_opt_nodes[A7R3_VID_GOP_OPT_COUNT];
static void *g_vid_gop_ptrs[A7R3_VID_GOP_OPT_COUNT];

static struct cmn_setting_prop_rec g_vid_tier_opt_recs[A7R3_VID_TIER_OPT_COUNT][8];
static struct cmn_setting_props g_vid_tier_opt_props[A7R3_VID_TIER_OPT_COUNT];
static struct cmn_setting_node g_vid_tier_opt_nodes[A7R3_VID_TIER_OPT_COUNT];
static void *g_vid_tier_ptrs[A7R3_VID_TIER_OPT_COUNT];

static struct cmn_setting_prop_rec g_vid_codec_opt_recs[A7R3_VID_CODEC_OPT_COUNT][8];
static struct cmn_setting_props g_vid_codec_opt_props[A7R3_VID_CODEC_OPT_COUNT];
static struct cmn_setting_node g_vid_codec_opt_nodes[A7R3_VID_CODEC_OPT_COUNT];
static void *g_vid_codec_ptrs[A7R3_VID_CODEC_OPT_COUNT];

static struct cmn_setting_prop_rec g_vid_nr_opt_recs[A7R3_VID_NR_OPT_COUNT][8];
static struct cmn_setting_props g_vid_nr_opt_props[A7R3_VID_NR_OPT_COUNT];
static struct cmn_setting_node g_vid_nr_opt_nodes[A7R3_VID_NR_OPT_COUNT];
static void *g_vid_nr_ptrs[A7R3_VID_NR_OPT_COUNT];

static struct cmn_setting_prop_rec g_vid_dcv_opt_recs[A7R3_VID_DCV_OPT_COUNT][8];
static struct cmn_setting_props g_vid_dcv_opt_props[A7R3_VID_DCV_OPT_COUNT];
static struct cmn_setting_node g_vid_dcv_opt_nodes[A7R3_VID_DCV_OPT_COUNT];
static void *g_vid_dcv_ptrs[A7R3_VID_DCV_OPT_COUNT];

static struct cmn_setting_prop_rec g_vid_chroma_opt_recs[A7R3_VID_CHROMA_OPT_COUNT][8];
static struct cmn_setting_props g_vid_chroma_opt_props[A7R3_VID_CHROMA_OPT_COUNT];
static struct cmn_setting_node g_vid_chroma_opt_nodes[A7R3_VID_CHROMA_OPT_COUNT];
static void *g_vid_chroma_ptrs[A7R3_VID_CHROMA_OPT_COUNT];

/* DisplayCal preset options (0..5) and 7 coarse basic slider options (0..20 -> -30..+30 step 3) */
#define DCAL_NATIVE_PARAMS 7
static struct cmn_setting_prop_rec g_dcal_opt_recs[A7R3_DCAL_PRESET_COUNT][8];
static struct cmn_setting_props g_dcal_opt_props[A7R3_DCAL_PRESET_COUNT];
static struct cmn_setting_node g_dcal_opt_nodes[A7R3_DCAL_PRESET_COUNT];
static void *g_dcal_opt_ptrs[A7R3_DCAL_PRESET_COUNT];

static struct cmn_setting_prop_rec g_dcal_lvl_opt_recs[DCAL_NATIVE_PARAMS][A7R3_DCAL_SLIDER_STEPS][8];
static struct cmn_setting_props g_dcal_lvl_opt_props[DCAL_NATIVE_PARAMS][A7R3_DCAL_SLIDER_STEPS];
static struct cmn_setting_node g_dcal_lvl_opt_nodes[DCAL_NATIVE_PARAMS][A7R3_DCAL_SLIDER_STEPS];
static void *g_dcal_lvl_opt_ptrs[DCAL_NATIVE_PARAMS][A7R3_DCAL_SLIDER_STEPS];

/* Live-view LUT & DisplayCal shortcut options (0..6) and sidebar position (0..1) */
static struct cmn_setting_prop_rec g_lutview_key_recs[A7R3_LUTVIEW_SHORTCUT_COUNT][8];
static struct cmn_setting_props g_lutview_key_props[A7R3_LUTVIEW_SHORTCUT_COUNT];
static struct cmn_setting_node g_lutview_key_nodes[A7R3_LUTVIEW_SHORTCUT_COUNT];
static void *g_lutview_key_ptrs[A7R3_LUTVIEW_SHORTCUT_COUNT];

static struct cmn_setting_prop_rec g_lutview_side_recs[A7R3_LUTVIEW_SIDE_COUNT][8];
static struct cmn_setting_props g_lutview_side_props[A7R3_LUTVIEW_SIDE_COUNT];
static struct cmn_setting_node g_lutview_side_nodes[A7R3_LUTVIEW_SIDE_COUNT];
static void *g_lutview_side_ptrs[A7R3_LUTVIEW_SIDE_COUNT];

/* Focus-bracket sidebar shortcut options (0=Off,1=Fn,2=MENU,3..6=C1..C4) */
static struct cmn_setting_prop_rec g_fb_keyopt_recs[A7R3_FBVIEW_SHORTCUT_COUNT][8];
static struct cmn_setting_props g_fb_keyopt_props[A7R3_FBVIEW_SHORTCUT_COUNT];
static struct cmn_setting_node g_fb_keyopt_nodes[A7R3_FBVIEW_SHORTCUT_COUNT];
static void *g_fb_keyopt_ptrs[A7R3_FBVIEW_SHORTCUT_COUNT];

/* Circular quick-menu shortcut options (0=Off,1=Fn,2=MENU,3..6=C1..C4) */
static struct cmn_setting_prop_rec g_radial_key_recs[A7R3_RADIAL_SHORTCUT_COUNT][8];
static struct cmn_setting_props g_radial_key_props[A7R3_RADIAL_SHORTCUT_COUNT];
static struct cmn_setting_node g_radial_key_nodes[A7R3_RADIAL_SHORTCUT_COUNT];
static void *g_radial_key_ptrs[A7R3_RADIAL_SHORTCUT_COUNT];

static struct cmn_setting_prop_rec g_lut_mode_recs[A7R3_LUT_MODE_COUNT][8];
static struct cmn_setting_props g_lut_mode_props[A7R3_LUT_MODE_COUNT];
static struct cmn_setting_node g_lut_mode_nodes[A7R3_LUT_MODE_COUNT];
static void *g_lut_mode_ptrs[A7R3_LUT_MODE_COUNT];

static struct cmn_setting_prop_rec g_dcal_key_opt_recs[A7R3_DCAL_SHORTCUT_COUNT][8];
static struct cmn_setting_props g_dcal_key_opt_props[A7R3_DCAL_SHORTCUT_COUNT];
static struct cmn_setting_node g_dcal_key_nodes[A7R3_DCAL_SHORTCUT_COUNT];
static void *g_dcal_key_ptrs[A7R3_DCAL_SHORTCUT_COUNT];

static struct cmn_setting_prop_rec g_dcal_side_opt_recs[A7R3_DCAL_SIDE_COUNT][8];
static struct cmn_setting_props g_dcal_side_opt_props[A7R3_DCAL_SIDE_COUNT];
static struct cmn_setting_node g_dcal_side_nodes[A7R3_DCAL_SIDE_COUNT];
static void *g_dcal_side_ptrs[A7R3_DCAL_SIDE_COUNT];

static struct cmn_setting_prop_rec g_ev_hold_opt_recs[A7R3_EV_HOLD_COUNT][8];
static struct cmn_setting_props g_ev_hold_opt_props[A7R3_EV_HOLD_COUNT];
static struct cmn_setting_node g_ev_hold_opt_nodes[A7R3_EV_HOLD_COUNT];
static void *g_ev_hold_opt_ptrs[A7R3_EV_HOLD_COUNT];

static struct cmn_setting_node g_opt_nodes_onoff[80];
static void *g_ev_opt_ptrs[2]         = { &g_opt_nodes_onoff[0],  &g_opt_nodes_onoff[1] };
static void *g_dh_opt_ptrs[2]         = { &g_opt_nodes_onoff[2],  &g_opt_nodes_onoff[3] };
static void *g_tch_opt_ptrs[2]        = { &g_opt_nodes_onoff[4],  &g_opt_nodes_onoff[5] };
static void *g_bulb14_opt_ptrs[2]     = { &g_opt_nodes_onoff[6],  &g_opt_nodes_onoff[7] };
static void *g_aspect43_opt_ptrs[2]   = { &g_opt_nodes_onoff[8],  &g_opt_nodes_onoff[9] };
static void *g_fb_ret_opt_ptrs[2]     = { &g_opt_nodes_onoff[10], &g_opt_nodes_onoff[11] };
static void *g_fb_grp_opt_ptrs[2]     = { &g_opt_nodes_onoff[12], &g_opt_nodes_onoff[13] };
static void *g_fb_hud_opt_ptrs[2]     = { &g_opt_nodes_onoff[30], &g_opt_nodes_onoff[31] };
static void *g_liro_opt_ptrs[2]       = { &g_opt_nodes_onoff[36], &g_opt_nodes_onoff[37] };
static void *g_ptp_raw_opt_ptrs[2]    = { &g_opt_nodes_onoff[38], &g_opt_nodes_onoff[39] };
static void *g_gyro_log_opt_ptrs[2]   = { &g_opt_nodes_onoff[40], &g_opt_nodes_onoff[41] };
static void *g_laea5_opt_ptrs[2]      = { &g_opt_nodes_onoff[42], &g_opt_nodes_onoff[43] };
static void *g_pbin_opt_ptrs[2]       = { &g_opt_nodes_onoff[44], &g_opt_nodes_onoff[45] };
static void *g_ftp_opt_ptrs[2]        = { &g_opt_nodes_onoff[46], &g_opt_nodes_onoff[47] };
static void *g_rawov_opt_ptrs[6][2] = {
    { &g_opt_nodes_onoff[48], &g_opt_nodes_onoff[49] },
    { &g_opt_nodes_onoff[50], &g_opt_nodes_onoff[51] },
    { &g_opt_nodes_onoff[52], &g_opt_nodes_onoff[53] },
    { &g_opt_nodes_onoff[54], &g_opt_nodes_onoff[55] },
    { &g_opt_nodes_onoff[56], &g_opt_nodes_onoff[57] },
    { &g_opt_nodes_onoff[58], &g_opt_nodes_onoff[59] },
};
static void *g_aed_boost_opt_ptrs[2]  = { &g_opt_nodes_onoff[60], &g_opt_nodes_onoff[61] };
static void *g_dof_en_opt_ptrs[2]     = { &g_opt_nodes_onoff[62], &g_opt_nodes_onoff[63] };
static void *g_dof_foc_opt_ptrs[2]    = { &g_opt_nodes_onoff[64], &g_opt_nodes_onoff[65] };
static void *g_dof_dst_opt_ptrs[2]    = { &g_opt_nodes_onoff[66], &g_opt_nodes_onoff[67] };
static void *g_dof_rng_opt_ptrs[2]    = { &g_opt_nodes_onoff[68], &g_opt_nodes_onoff[69] };
static void *g_dof_hyp_opt_ptrs[2]    = { &g_opt_nodes_onoff[70], &g_opt_nodes_onoff[71] };
static void *g_dof_mag_opt_ptrs[2]    = { &g_opt_nodes_onoff[72], &g_opt_nodes_onoff[73] };
static void *g_dof_bar_opt_ptrs[2]    = { &g_opt_nodes_onoff[74], &g_opt_nodes_onoff[75] };
static struct cmn_setting_node g_dof_pos_nodes[2];
static void *g_dof_pos_ptrs[2]        = { &g_dof_pos_nodes[0], &g_dof_pos_nodes[1] };
static struct cmn_setting_node g_dof_sty_nodes[2];
static void *g_dof_sty_ptrs[2]        = { &g_dof_sty_nodes[0], &g_dof_sty_nodes[1] };
static void *g_astro_en_opt_ptrs[2]   = { &g_opt_nodes_onoff[76], &g_opt_nodes_onoff[77] };
static void *g_astro_roll_opt_ptrs[2] = { &g_opt_nodes_onoff[78], &g_opt_nodes_onoff[79] };
static void *g_vid_en_opt_ptrs[2]     = { &g_opt_nodes_onoff[14], &g_opt_nodes_onoff[15] };
static void *g_perf_opt_ptrs[2]       = { &g_opt_nodes_onoff[16], &g_opt_nodes_onoff[17] };
static void *g_lutview_s1_opt_ptrs[2] = { &g_opt_nodes_onoff[18], &g_opt_nodes_onoff[19] };
static void *g_dcal_s1_opt_ptrs[2]    = { &g_opt_nodes_onoff[20], &g_opt_nodes_onoff[21] };
static void *g_staple_opt_ptrs[2]     = { &g_opt_nodes_onoff[22], &g_opt_nodes_onoff[23] };
static void *g_cfg_auto_opt_ptrs[2]   = { &g_opt_nodes_onoff[24], &g_opt_nodes_onoff[25] };
static void *g_rlcd60_opt_ptrs[2]     = { &g_opt_nodes_onoff[26], &g_opt_nodes_onoff[27] };
static void *g_rec_frame_opt_ptrs[2]  = { &g_opt_nodes_onoff[28], &g_opt_nodes_onoff[29] };
static void *g_wb_take_opt_ptrs[2]    = { &g_opt_nodes_onoff[32], &g_opt_nodes_onoff[33] };
static void *g_wb_samp_opt_ptrs[2]    = { &g_opt_nodes_onoff[34], &g_opt_nodes_onoff[35] };

static struct cmn_setting_node g_pbwave_mode_nodes[A7R3_PB_WAVE_MODE_COUNT];
static void *g_pbwave_mode_ptrs[A7R3_PB_WAVE_MODE_COUNT] = {
    &g_pbwave_mode_nodes[0], &g_pbwave_mode_nodes[1], &g_pbwave_mode_nodes[2],
    &g_pbwave_mode_nodes[3], &g_pbwave_mode_nodes[4]
};
static struct cmn_setting_node g_lvwave_mode_nodes[A7R3_LV_WAVE_MODE_COUNT];
static void *g_lvwave_mode_ptrs[A7R3_LV_WAVE_MODE_COUNT] = {
    &g_lvwave_mode_nodes[0], &g_lvwave_mode_nodes[1], &g_lvwave_mode_nodes[2],
    &g_lvwave_mode_nodes[3], &g_lvwave_mode_nodes[4]
};
static struct cmn_setting_node g_pb_mode_nodes[3];
static void *g_pb_mode_ptrs[3]   = {
    &g_pb_mode_nodes[0], &g_pb_mode_nodes[1], &g_pb_mode_nodes[2]
};

static struct cmn_setting_node g_mask_mode_nodes[4];
static void *g_mask_mode_ptrs[4] = {
    &g_mask_mode_nodes[0], &g_mask_mode_nodes[1],
    &g_mask_mode_nodes[2], &g_mask_mode_nodes[3]
};

static struct cmn_setting_node g_mstyle_nodes[3];
static void *g_mstyle_ptrs[3] = {
    &g_mstyle_nodes[0], &g_mstyle_nodes[1], &g_mstyle_nodes[2]
};

static struct cmn_setting_node g_sfx_mode_nodes[4];
static void *g_sfx_mode_ptrs[4]  = {
    &g_sfx_mode_nodes[0], &g_sfx_mode_nodes[1],
    &g_sfx_mode_nodes[2], &g_sfx_mode_nodes[3]
};

static struct cmn_setting_node g_scan_opt_nodes[2];
static void *g_scan_opt_ptrs[2] = { &g_scan_opt_nodes[0], &g_scan_opt_nodes[1] };

static struct cmn_setting_node g_lut_scan_opt_nodes[2];
static void *g_lut_scan_opt_ptrs[2] = { &g_lut_scan_opt_nodes[0], &g_lut_scan_opt_nodes[1] };

static struct cmn_setting_node g_vol_nodes[3];
static void *g_vol_ptrs[3] = { &g_vol_nodes[0], &g_vol_nodes[1], &g_vol_nodes[2] };

/* Tab 7 pure native Level-2 layout: 5 categorized pages
 *   Page 1: 拍摄功能增强 1 (6 items)
 *   Page 2: 拍摄功能增强 2 (4 items)
 *   Page 3: 显示功能增强   (5 items)
 *   Page 4: 功能拓展       (6 items)
 *   Page 5: 拓展菜单设置   (3 items, ALWAYS the last page)
 */
static struct cmn_setting_node g_p1_nodes[6];
static void *g_p1_ptrs[6] = {
    &g_p1_nodes[0], &g_p1_nodes[1], &g_p1_nodes[2],
    &g_p1_nodes[3], &g_p1_nodes[4], &g_p1_nodes[5]
};

static struct cmn_setting_node g_p2_nodes[4];
static void *g_p2_ptrs[4] = {
    &g_p2_nodes[0], &g_p2_nodes[1], &g_p2_nodes[2], &g_p2_nodes[3]
};

static struct cmn_setting_node g_p3_nodes[5];
static void *g_p3_ptrs[5] = {
    &g_p3_nodes[0], &g_p3_nodes[1], &g_p3_nodes[2],
    &g_p3_nodes[3], &g_p3_nodes[4]
};
static struct cmn_setting_node g_p4_nodes[6];
static void *g_p4_ptrs[6] = {
    &g_p4_nodes[0], &g_p4_nodes[1], &g_p4_nodes[2],
    &g_p4_nodes[3], &g_p4_nodes[4], &g_p4_nodes[5]
};
static struct cmn_setting_node g_p5_nodes[3];
static void *g_p5_ptrs[3] = {
    &g_p5_nodes[0], &g_p5_nodes[1], &g_p5_nodes[2]
};

static struct cmn_setting_node g_opt_nodes_aed_model[1 + A7R3_AED_SLOT_COUNT];
static void *g_aed_model_ptrs[1 + A7R3_AED_SLOT_COUNT] = {
    &g_opt_nodes_aed_model[0],  &g_opt_nodes_aed_model[1],  &g_opt_nodes_aed_model[2],
    &g_opt_nodes_aed_model[3],  &g_opt_nodes_aed_model[4],  &g_opt_nodes_aed_model[5],
    &g_opt_nodes_aed_model[6],  &g_opt_nodes_aed_model[7],  &g_opt_nodes_aed_model[8],
    &g_opt_nodes_aed_model[9],  &g_opt_nodes_aed_model[10], &g_opt_nodes_aed_model[11],
    &g_opt_nodes_aed_model[12], &g_opt_nodes_aed_model[13]
};

static struct cmn_setting_node g_opt_nodes_ftp_mode[3];
static void *g_ftp_mode_ptrs[3] = {
    &g_opt_nodes_ftp_mode[0], &g_opt_nodes_ftp_mode[1], &g_opt_nodes_ftp_mode[2]
};
static struct cmn_setting_node g_sub_ftp_nodes[7];
static void *g_sub_ftp_p1_ptrs[6] = {
    &g_sub_ftp_nodes[0], &g_sub_ftp_nodes[1], &g_sub_ftp_nodes[2],
    &g_sub_ftp_nodes[3], &g_sub_ftp_nodes[4], &g_sub_ftp_nodes[5]
};
static void *g_sub_ftp_p2_ptrs[1] = { &g_sub_ftp_nodes[6] };
static struct cmn_setting_node g_sub_ftp_pages[2];
static void *g_sub_ftp_page_ptrs[2] = { &g_sub_ftp_pages[0], &g_sub_ftp_pages[1] };

/* Group 1: DISP增强 (5 items) */
static struct cmn_setting_node g_grp_disp_nodes[5];
static void *g_grp_disp_ptrs[5] = {
    &g_grp_disp_nodes[0], &g_grp_disp_nodes[1], &g_grp_disp_nodes[2],
    &g_grp_disp_nodes[3], &g_grp_disp_nodes[4]
};
static struct cmn_setting_node g_grp_disp_page;
static void *g_grp_disp_page_ptrs[1] = { &g_grp_disp_page };

/* Sub-menu: 光学景深 HUD (2 pages: 6 + 3 items, top-level Page 5) */
static struct cmn_setting_node g_sub_dof_nodes[9];
static void *g_sub_dof_p1_ptrs[6] = {
    &g_sub_dof_nodes[0], &g_sub_dof_nodes[1], &g_sub_dof_nodes[2],
    &g_sub_dof_nodes[3], &g_sub_dof_nodes[4], &g_sub_dof_nodes[5]
};
static void *g_sub_dof_p2_ptrs[3] = {
    &g_sub_dof_nodes[6], &g_sub_dof_nodes[7], &g_sub_dof_nodes[8]
};
static struct cmn_setting_node g_sub_dof_pages[2];
static void *g_sub_dof_page_ptrs[2] = { &g_sub_dof_pages[0], &g_sub_dof_pages[1] };

static struct cmn_setting_node g_p5_nodes[3];
static void *g_p5_ptrs[3] = {
    &g_p5_nodes[0], &g_p5_nodes[1], &g_p5_nodes[2]
};

/* Group 2: 拍摄功能增强 (2 pages: 6 + 4 = 10 items — max 6 items/page) */
static struct cmn_setting_node g_grp_shoot_nodes[10];
static void *g_grp_shoot_p1_ptrs[6] = {
    &g_grp_shoot_nodes[0], &g_grp_shoot_nodes[1], &g_grp_shoot_nodes[2],
    &g_grp_shoot_nodes[3], &g_grp_shoot_nodes[4], &g_grp_shoot_nodes[5]
};
static void *g_grp_shoot_p2_ptrs[4] = {
    &g_grp_shoot_nodes[6], &g_grp_shoot_nodes[7],
    &g_grp_shoot_nodes[8], &g_grp_shoot_nodes[9]
};
static struct cmn_setting_node g_grp_shoot_pages[2];
static void *g_grp_shoot_page_ptrs[2] = { &g_grp_shoot_pages[0], &g_grp_shoot_pages[1] };

/* Sub-menu: 星野防抖追星 Astrotracer (Tab 7 Page 5 top-level, 2 pages: 6 + 3 items) */
static struct cmn_setting_prop_rec g_astro_lat_opt_recs[A7R3_ASTRO_LAT_COUNT][8];
static struct cmn_setting_props    g_astro_lat_opt_props[A7R3_ASTRO_LAT_COUNT];
static struct cmn_setting_node     g_astro_lat_nodes[A7R3_ASTRO_LAT_COUNT];
static void *g_astro_lat_ptrs[A7R3_ASTRO_LAT_COUNT];

static struct cmn_setting_prop_rec g_astro_az_opt_recs[A7R3_ASTRO_AZ_COUNT][8];
static struct cmn_setting_props    g_astro_az_opt_props[A7R3_ASTRO_AZ_COUNT];
static struct cmn_setting_node     g_astro_az_nodes[A7R3_ASTRO_AZ_COUNT];
static void *g_astro_az_ptrs[A7R3_ASTRO_AZ_COUNT];

static struct cmn_setting_prop_rec g_astro_focal_opt_recs[A7R3_ASTRO_FOCAL_COUNT][8];
static struct cmn_setting_props    g_astro_focal_opt_props[A7R3_ASTRO_FOCAL_COUNT];
static struct cmn_setting_node     g_astro_focal_nodes[A7R3_ASTRO_FOCAL_COUNT];
static void *g_astro_focal_ptrs[A7R3_ASTRO_FOCAL_COUNT];

static struct cmn_setting_prop_rec g_astro_stroke_opt_recs[A7R3_ASTRO_STROKE_COUNT][8];
static struct cmn_setting_props    g_astro_stroke_opt_props[A7R3_ASTRO_STROKE_COUNT];
static struct cmn_setting_node     g_astro_stroke_nodes[A7R3_ASTRO_STROKE_COUNT];
static void *g_astro_stroke_ptrs[A7R3_ASTRO_STROKE_COUNT];

static struct cmn_setting_prop_rec g_astro_pol_opt_recs[A7R3_ASTRO_POL_COUNT][8];
static struct cmn_setting_props    g_astro_pol_opt_props[A7R3_ASTRO_POL_COUNT];
static struct cmn_setting_node     g_astro_pol_nodes[A7R3_ASTRO_POL_COUNT];
static void *g_astro_pol_ptrs[A7R3_ASTRO_POL_COUNT];

static struct cmn_setting_node g_sub_astro_nodes[9];
static void *g_sub_astro_p1_ptrs[6] = {
    &g_sub_astro_nodes[0], &g_sub_astro_nodes[1], &g_sub_astro_nodes[2],
    &g_sub_astro_nodes[3], &g_sub_astro_nodes[4], &g_sub_astro_nodes[5]
};
static void *g_sub_astro_p2_ptrs[3] = {
    &g_sub_astro_nodes[6], &g_sub_astro_nodes[7], &g_sub_astro_nodes[8]
};
static struct cmn_setting_node g_sub_astro_pages[2];
static void *g_sub_astro_page_ptrs[2] = { &g_sub_astro_pages[0], &g_sub_astro_pages[1] };

/* Language selector option table (Chinese / English). */
static struct cmn_setting_prop_rec g_lang_opt_recs[2][8];
static struct cmn_setting_props g_lang_opt_props[2];
static struct cmn_setting_node g_lang_opt_nodes[2];
static void *g_lang_opt_ptrs[2];

/* Group 3: 设定保存与重置 (3 items) */
static struct cmn_setting_node g_grp_cfg_nodes[3];
static void *g_grp_cfg_ptrs[3] = {
    &g_grp_cfg_nodes[0], &g_grp_cfg_nodes[1], &g_grp_cfg_nodes[2]
};
static struct cmn_setting_node g_grp_cfg_page;
static void *g_grp_cfg_page_ptrs[1] = { &g_grp_cfg_page };

/* Sub-menu: 版本信息 (native Sony style read-only info card) */
static struct cmn_setting_node g_sub_ver_nodes[5];
static void *g_sub_ver_ptrs[5] = {
    &g_sub_ver_nodes[0], &g_sub_ver_nodes[1],
    &g_sub_ver_nodes[2], &g_sub_ver_nodes[3],
    &g_sub_ver_nodes[4]
};
static struct cmn_setting_node g_sub_ver_page;
static void *g_sub_ver_page_ptrs[1] = { &g_sub_ver_page };

static struct cmn_setting_prop_rec g_lexp_opt_recs[A7R3_LEXP_PRESET_COUNT][8];
static struct cmn_setting_props g_lexp_opt_props[A7R3_LEXP_PRESET_COUNT];
static struct cmn_setting_node g_lexp_opt_nodes[A7R3_LEXP_PRESET_COUNT];
static void *g_lexp_opt_ptrs[A7R3_LEXP_PRESET_COUNT];

static struct cmn_setting_prop_rec g_dexp_en_opt_recs[2][8];
static struct cmn_setting_props    g_dexp_en_opt_props[2];
static struct cmn_setting_node     g_dexp_en_nodes[2];
static void *g_dexp_en_ptrs[2];

static struct cmn_setting_prop_rec g_dexp_blend_opt_recs[A7R3_DEXP_BLEND_COUNT][8];
static struct cmn_setting_props    g_dexp_blend_opt_props[A7R3_DEXP_BLEND_COUNT];
static struct cmn_setting_node     g_dexp_blend_nodes[A7R3_DEXP_BLEND_COUNT];
static void *g_dexp_blend_ptrs[A7R3_DEXP_BLEND_COUNT];

static struct cmn_setting_prop_rec g_dexp_ghost_opt_recs[A7R3_DEXP_GHOST_COUNT][8];
static struct cmn_setting_props    g_dexp_ghost_opt_props[A7R3_DEXP_GHOST_COUNT];
static struct cmn_setting_node     g_dexp_ghost_nodes[A7R3_DEXP_GHOST_COUNT];
static void *g_dexp_ghost_ptrs[A7R3_DEXP_GHOST_COUNT];

static struct cmn_setting_prop_rec g_dexp_qual_opt_recs[A7R3_DEXP_QUAL_COUNT][8];
static struct cmn_setting_props    g_dexp_qual_opt_props[A7R3_DEXP_QUAL_COUNT];
static struct cmn_setting_node     g_dexp_qual_nodes[A7R3_DEXP_QUAL_COUNT];
static void *g_dexp_qual_ptrs[A7R3_DEXP_QUAL_COUNT];

static struct cmn_setting_prop_rec g_dexp_hk_opt_recs[A7R3_DEXP_HKEY_COUNT][8];
static struct cmn_setting_props    g_dexp_hk_opt_props[A7R3_DEXP_HKEY_COUNT];
static struct cmn_setting_node     g_dexp_hk_nodes[A7R3_DEXP_HKEY_COUNT];
static void *g_dexp_hk_ptrs[A7R3_DEXP_HKEY_COUNT];

static struct cmn_setting_node g_sub_dexp_nodes[7];
static void *g_sub_dexp_p1_ptrs[6] = {
    &g_sub_dexp_nodes[0], &g_sub_dexp_nodes[1], &g_sub_dexp_nodes[2],
    &g_sub_dexp_nodes[3], &g_sub_dexp_nodes[4], &g_sub_dexp_nodes[5]
};
static void *g_sub_dexp_p2_ptrs[1] = { &g_sub_dexp_nodes[6] };
static struct cmn_setting_node g_sub_dexp_pages[2];
static void *g_sub_dexp_page_ptrs[2] = { &g_sub_dexp_pages[0], &g_sub_dexp_pages[1] };

/* AWB增强二级菜单（4 页） */
static int g_wb_box_idx;
static struct cmn_setting_prop_rec g_wb_mode_opt_recs[A7R3_WB_UI_MODE_CNT][8];
static struct cmn_setting_props    g_wb_mode_opt_props[A7R3_WB_UI_MODE_CNT];
static struct cmn_setting_node     g_wb_mode_nodes[A7R3_WB_UI_MODE_CNT];
static void *g_wb_mode_ptrs[A7R3_WB_UI_MODE_CNT];

/* 视觉自动抓拍二级菜单：抓拍模式 + 抓拍灵敏度 + 检测区域 */
static struct cmn_setting_prop_rec g_vtrig_mode_opt_recs[A7R3_VTRIG_MODE_COUNT][8];
static struct cmn_setting_props    g_vtrig_mode_opt_props[A7R3_VTRIG_MODE_COUNT];
static struct cmn_setting_node     g_vtrig_mode_nodes[A7R3_VTRIG_MODE_COUNT];
static void *g_vtrig_mode_ptrs[A7R3_VTRIG_MODE_COUNT];

static struct cmn_setting_prop_rec g_vtrig_sens_opt_recs[A7R3_VTRIG_SENS_COUNT][8];
static struct cmn_setting_props    g_vtrig_sens_opt_props[A7R3_VTRIG_SENS_COUNT];
static struct cmn_setting_node     g_vtrig_sens_nodes[A7R3_VTRIG_SENS_COUNT];
static void *g_vtrig_sens_ptrs[A7R3_VTRIG_SENS_COUNT];

static struct cmn_setting_prop_rec g_vtrig_zone_opt_recs[A7R3_VTRIG_ZONE_COUNT][8];
static struct cmn_setting_props    g_vtrig_zone_opt_props[A7R3_VTRIG_ZONE_COUNT];
static struct cmn_setting_node     g_vtrig_zone_nodes[A7R3_VTRIG_ZONE_COUNT];
static void *g_vtrig_zone_ptrs[A7R3_VTRIG_ZONE_COUNT];

static struct cmn_setting_node g_sub_vtrig_nodes[3];
static void *g_sub_vtrig_ptrs[3] = {
    &g_sub_vtrig_nodes[0], &g_sub_vtrig_nodes[1], &g_sub_vtrig_nodes[2]
};
static struct cmn_setting_node g_sub_vtrig_page;
static void *g_sub_vtrig_page_ptrs[1] = { &g_sub_vtrig_page };

static struct cmn_setting_prop_rec g_wb_lock_opt_recs[A7R3_WBL_COUNT][8];
static struct cmn_setting_props    g_wb_lock_opt_props[A7R3_WBL_COUNT];
static struct cmn_setting_node     g_wb_lock_nodes[A7R3_WBL_COUNT];
static void *g_wb_lock_ptrs[A7R3_WBL_COUNT];

static struct cmn_setting_prop_rec g_wb_damp_opt_recs[A7R3_WB_DAMP_COUNT][8];
static struct cmn_setting_props    g_wb_damp_opt_props[A7R3_WB_DAMP_COUNT];
static struct cmn_setting_node     g_wb_damp_nodes[A7R3_WB_DAMP_COUNT];
static void *g_wb_damp_ptrs[A7R3_WB_DAMP_COUNT];

static struct cmn_setting_prop_rec g_wb_box_opt_recs[A7R3_WB_UI_BOX_CNT][8];
static struct cmn_setting_props    g_wb_box_opt_props[A7R3_WB_UI_BOX_CNT];
static struct cmn_setting_node     g_wb_box_nodes[A7R3_WB_UI_BOX_CNT];
static void *g_wb_box_ptrs[A7R3_WB_UI_BOX_CNT];

static struct cmn_setting_prop_rec g_wb_k_opt_recs[A7R3_WB_UI_K_CNT][8];
static struct cmn_setting_props    g_wb_k_opt_props[A7R3_WB_UI_K_CNT];
static struct cmn_setting_node     g_wb_k_nodes[A7R3_WB_UI_K_CNT];
static void *g_wb_k_ptrs[A7R3_WB_UI_K_CNT];

static struct cmn_setting_prop_rec g_wb_tint_opt_recs[A7R3_WB_UI_TINT_CNT][8];
static struct cmn_setting_props    g_wb_tint_opt_props[A7R3_WB_UI_TINT_CNT];
static struct cmn_setting_node     g_wb_tint_nodes[A7R3_WB_UI_TINT_CNT];
static void *g_wb_tint_ptrs[A7R3_WB_UI_TINT_CNT];

static struct cmn_setting_prop_rec g_wb_sr_opt_recs[A7R3_WB_UI_STRB_CNT][8];
static struct cmn_setting_props    g_wb_sr_opt_props[A7R3_WB_UI_STRB_CNT];
static struct cmn_setting_node     g_wb_sr_nodes[A7R3_WB_UI_STRB_CNT];
static void *g_wb_sr_ptrs[A7R3_WB_UI_STRB_CNT];

static struct cmn_setting_prop_rec g_wb_sb_opt_recs[A7R3_WB_UI_STRB_CNT][8];
static struct cmn_setting_props    g_wb_sb_opt_props[A7R3_WB_UI_STRB_CNT];
static struct cmn_setting_node     g_wb_sb_nodes[A7R3_WB_UI_STRB_CNT];
static void *g_wb_sb_ptrs[A7R3_WB_UI_STRB_CNT];

static struct cmn_setting_prop_rec g_wb_wp_opt_recs[3][8];
static struct cmn_setting_props    g_wb_wp_opt_props[3];
static struct cmn_setting_node     g_wb_wp_nodes[3];
static void *g_wb_wp_ptrs[3];

static struct cmn_setting_prop_rec g_wb_clm_opt_recs[3][8];
static struct cmn_setting_props    g_wb_clm_opt_props[3];
static struct cmn_setting_node     g_wb_clm_nodes[3];
static void *g_wb_clm_ptrs[3];

static struct cmn_setting_prop_rec g_wb_zp_opt_recs[5][8];
static struct cmn_setting_props    g_wb_zp_opt_props[5];
static struct cmn_setting_node     g_wb_zp_nodes[5];
static void *g_wb_zp_ptrs[5];

static struct cmn_setting_prop_rec g_wb_gm_opt_recs[5][8];
static struct cmn_setting_props    g_wb_gm_opt_props[5];
static struct cmn_setting_node     g_wb_gm_nodes[5];
static void *g_wb_gm_ptrs[5];

static struct cmn_setting_prop_rec g_wb_zc_opt_recs[5][8];
static struct cmn_setting_props    g_wb_zc_opt_props[5];
static struct cmn_setting_node     g_wb_zc_nodes[5];
static void *g_wb_zc_ptrs[5];

static struct cmn_setting_prop_rec g_wb_key_opt_recs[A7R3_FBVIEW_SHORTCUT_COUNT][8];
static struct cmn_setting_props    g_wb_key_opt_props[A7R3_FBVIEW_SHORTCUT_COUNT];
static struct cmn_setting_node     g_wb_key_opt_nodes[A7R3_FBVIEW_SHORTCUT_COUNT];
static void *g_wb_key_opt_ptrs[A7R3_FBVIEW_SHORTCUT_COUNT];

static struct cmn_setting_node g_sub_wb_p1_nodes[6];
static void *g_sub_wb_p1_ptrs[6] = {
    &g_sub_wb_p1_nodes[0], &g_sub_wb_p1_nodes[1], &g_sub_wb_p1_nodes[2],
    &g_sub_wb_p1_nodes[3], &g_sub_wb_p1_nodes[4], &g_sub_wb_p1_nodes[5]
};
static struct cmn_setting_node g_sub_wb_p2_nodes[6];
static void *g_sub_wb_p2_ptrs[6] = {
    &g_sub_wb_p2_nodes[0], &g_sub_wb_p2_nodes[1], &g_sub_wb_p2_nodes[2],
    &g_sub_wb_p2_nodes[3], &g_sub_wb_p2_nodes[4], &g_sub_wb_p2_nodes[5]
};
static struct cmn_setting_node g_sub_wb_p3_nodes[6];
static void *g_sub_wb_p3_ptrs[6] = {
    &g_sub_wb_p3_nodes[0], &g_sub_wb_p3_nodes[1], &g_sub_wb_p3_nodes[2],
    &g_sub_wb_p3_nodes[3], &g_sub_wb_p3_nodes[4], &g_sub_wb_p3_nodes[5]
};
static struct cmn_setting_node g_sub_wb_p4_nodes[2];
static void *g_sub_wb_p4_ptrs[2] = { &g_sub_wb_p4_nodes[0], &g_sub_wb_p4_nodes[1] };
static struct cmn_setting_node g_sub_wb_pages[4];
static void *g_sub_wb_page_ptrs[4] = {
    &g_sub_wb_pages[0], &g_sub_wb_pages[1], &g_sub_wb_pages[2], &g_sub_wb_pages[3]
};

static struct cmn_setting_prop_rec g_rad_trig_opt_recs[2][8];
static struct cmn_setting_props    g_rad_trig_opt_props[2];
static struct cmn_setting_node     g_rad_trig_opt_nodes[2];
static void                       *g_rad_trig_opt_ptrs[2];

static struct cmn_setting_node g_sub_rad_nodes[3];
static void *g_sub_rad_ptrs[3] = {
    &g_sub_rad_nodes[0], &g_sub_rad_nodes[1], &g_sub_rad_nodes[2]
};
static struct cmn_setting_node g_sub_rad_page;
static void *g_sub_rad_page_ptrs[1] = { &g_sub_rad_page };

/* 相册显示增强二级菜单：相册焦点 + 波形图 */
static struct cmn_setting_node g_sub_pbe_nodes[2];
static void *g_sub_pbe_ptrs[2] = { &g_sub_pbe_nodes[0], &g_sub_pbe_nodes[1] };
static struct cmn_setting_node g_sub_pbe_page;
static void *g_sub_pbe_page_ptrs[1] = { &g_sub_pbe_page };

/* 曝光补偿波轮二级菜单：屏蔽物理波轮 + 长按按键+波轮调EV */
static struct cmn_setting_node g_sub_rawov_nodes[6];
static void *g_sub_rawov_ptrs[6] = {
    &g_sub_rawov_nodes[0], &g_sub_rawov_nodes[1], &g_sub_rawov_nodes[2],
    &g_sub_rawov_nodes[3], &g_sub_rawov_nodes[4], &g_sub_rawov_nodes[5]
};
static struct cmn_setting_node g_sub_rawov_page;
static void *g_sub_rawov_page_ptrs[1] = { &g_sub_rawov_page };

static struct cmn_setting_node g_sub_ev_nodes[2];
static void *g_sub_ev_ptrs[2] = { &g_sub_ev_nodes[0], &g_sub_ev_nodes[1] };
static struct cmn_setting_node g_sub_ev_page;
static void *g_sub_ev_page_ptrs[1] = { &g_sub_ev_page };

static struct cmn_setting_node g_sub_vid_p1_nodes[5];
static void *g_sub_vid_p1_ptrs[5] = {
    &g_sub_vid_p1_nodes[0], &g_sub_vid_p1_nodes[1],
    &g_sub_vid_p1_nodes[2], &g_sub_vid_p1_nodes[3], &g_sub_vid_p1_nodes[4]
};
static struct cmn_setting_node g_sub_vid_p2_nodes[5];
static void *g_sub_vid_p2_ptrs[5] = {
    &g_sub_vid_p2_nodes[0], &g_sub_vid_p2_nodes[1],
    &g_sub_vid_p2_nodes[2], &g_sub_vid_p2_nodes[3], &g_sub_vid_p2_nodes[4]
};
static struct cmn_setting_node g_sub_vid_pages[2];
static void *g_sub_vid_page_ptrs[2] = { &g_sub_vid_pages[0], &g_sub_vid_pages[1] };

static struct cmn_setting_node g_sub_lut_p1_nodes[5];
static void *g_sub_lut_p1_ptrs[5] = {
    &g_sub_lut_p1_nodes[0], &g_sub_lut_p1_nodes[1],
    &g_sub_lut_p1_nodes[2], &g_sub_lut_p1_nodes[3],
    &g_sub_lut_p1_nodes[4]
};
static struct cmn_setting_node g_sub_lut_p2_nodes[6];
static void *g_sub_lut_p2_ptrs[6] = {
    &g_sub_lut_p2_nodes[0], &g_sub_lut_p2_nodes[1], &g_sub_lut_p2_nodes[2],
    &g_sub_lut_p2_nodes[3], &g_sub_lut_p2_nodes[4], &g_sub_lut_p2_nodes[5]
};
static struct cmn_setting_node g_sub_lut_p3_nodes[3];
static void *g_sub_lut_p3_ptrs[3] = {
    &g_sub_lut_p3_nodes[0], &g_sub_lut_p3_nodes[1], &g_sub_lut_p3_nodes[2]
};
static struct cmn_setting_node g_sub_lut_pages[3];
static void *g_sub_lut_page_ptrs[3] = {
    &g_sub_lut_pages[0], &g_sub_lut_pages[1], &g_sub_lut_pages[2]
};

static struct cmn_setting_node g_sub_sfx_nodes[5];
static void *g_sub_sfx_ptrs[5] = {
    &g_sub_sfx_nodes[0], &g_sub_sfx_nodes[1], &g_sub_sfx_nodes[2],
    &g_sub_sfx_nodes[3], &g_sub_sfx_nodes[4]
};
static struct cmn_setting_node g_sub_sfx_page;
static void *g_sub_sfx_page_ptrs[1] = { &g_sub_sfx_page };

static struct cmn_setting_node g_sub_fb_p1_nodes[6];
static void *g_sub_fb_p1_ptrs[6] = {
    &g_sub_fb_p1_nodes[0], &g_sub_fb_p1_nodes[1], &g_sub_fb_p1_nodes[2],
    &g_sub_fb_p1_nodes[3], &g_sub_fb_p1_nodes[4], &g_sub_fb_p1_nodes[5]
};
static struct cmn_setting_node g_sub_fb_p2_nodes[3];
static void *g_sub_fb_p2_ptrs[3] = {
    &g_sub_fb_p2_nodes[0], &g_sub_fb_p2_nodes[1], &g_sub_fb_p2_nodes[2]
};
static struct cmn_setting_node g_sub_fb_pages[2];
static void *g_sub_fb_page_ptrs[2] = { &g_sub_fb_pages[0], &g_sub_fb_pages[1] };

static struct cmn_setting_node g_sub_dcal_p1_nodes[5];
static void *g_sub_dcal_p1_ptrs[5] = {
    &g_sub_dcal_p1_nodes[0], &g_sub_dcal_p1_nodes[1], &g_sub_dcal_p1_nodes[2],
    &g_sub_dcal_p1_nodes[3], &g_sub_dcal_p1_nodes[4]
};
static struct cmn_setting_node g_sub_dcal_p2_nodes[4];
static void *g_sub_dcal_p2_ptrs[4] = {
    &g_sub_dcal_p2_nodes[0], &g_sub_dcal_p2_nodes[1],
    &g_sub_dcal_p2_nodes[2], &g_sub_dcal_p2_nodes[3]
};
static struct cmn_setting_node g_sub_dcal_p3_nodes[5];
static void *g_sub_dcal_p3_ptrs[5] = {
    &g_sub_dcal_p3_nodes[0], &g_sub_dcal_p3_nodes[1], &g_sub_dcal_p3_nodes[2],
    &g_sub_dcal_p3_nodes[3], &g_sub_dcal_p3_nodes[4]
};
static struct cmn_setting_node g_sub_dcal_p4_nodes[2];
static void *g_sub_dcal_p4_ptrs[2] = {
    &g_sub_dcal_p4_nodes[0], &g_sub_dcal_p4_nodes[1]
};
static struct cmn_setting_node g_sub_dcal_pages[4];
static void *g_sub_dcal_page_ptrs[4] = {
    &g_sub_dcal_pages[0], &g_sub_dcal_pages[1], &g_sub_dcal_pages[2], &g_sub_dcal_pages[3]
};

#define NODE_LUT_SEL   (&g_sub_lut_p1_nodes[0])
#define NODE_LUT_PACK  (&g_sub_lut_p1_nodes[1])
#define NODE_LUT_SCAN  (&g_sub_lut_p1_nodes[2])
#define NODE_SFX_SEL   (&g_sub_sfx_nodes[1])
#define NODE_SFX_SCAN  (&g_sub_sfx_nodes[4])

static struct cmn_setting_node g_page_nodes[5];
static void *g_tab7_page_ptrs[5] = {
    &g_page_nodes[0], &g_page_nodes[1], &g_page_nodes[2], &g_page_nodes[3], &g_page_nodes[4]
};

static struct cmn_setting_node g_tab7_node;

static void zero_node(struct cmn_setting_node *n, unsigned vptr,
                      void **children, int count,
                      const struct cmn_setting_props *props)
{
    n->vptr = vptr;
    n->children = children;
    n->count = count;
    n->properties = props;
    n->parent = NULL;
    n->depth = 0;
    n->selected = -1;
    n->selectable = 1;
    n->physical = -1;
    n->state = 0u;
}

static void init_seq_opt_table(unsigned node_vptr,
                               struct cmn_setting_prop_rec (*recs)[8],
                               struct cmn_setting_props *props,
                               struct cmn_setting_node *nodes,
                               void **ptrs,
                               unsigned count,
                               uint32_t str_base,
                               uint32_t guide_id)
{
    unsigned i;
    for (i = 0u; i < count; i++) {
        uint32_t sid = str_base + i;
        recs[i][0] = (struct cmn_setting_prop_rec){ 0x00, 0, sid };
        recs[i][1] = (struct cmn_setting_prop_rec){ 0x01, 0, 0u };
        recs[i][2] = (struct cmn_setting_prop_rec){ 0x05, 0, 0u };
        recs[i][3] = (struct cmn_setting_prop_rec){ 0x06, 0, guide_id };
        recs[i][4] = (struct cmn_setting_prop_rec){ 0x0b, 1, 0u };
        recs[i][5] = (struct cmn_setting_prop_rec){ 0x0c, 1, 1u };
        recs[i][6] = (struct cmn_setting_prop_rec){ 0x0f, 1, i };
        recs[i][7] = (struct cmn_setting_prop_rec){ 0x10, 1, i };
        props[i].recs = recs[i];
        props[i].count = 8;
        zero_node(&nodes[i], node_vptr, NULL, 0, &props[i]);
        ptrs[i] = &nodes[i];
    }
}

static void build_native_tree_nodes(unsigned node_vptr)
{
    unsigned i;
    static const struct cmn_setting_props *const onoff_props[80] = {
        &g_opt_on_ev_props,        &g_opt_off_ev_props,
        &g_opt_on_dh_props,        &g_opt_off_dh_props,
        &g_opt_on_tch_props,       &g_opt_off_tch_props,
        &g_opt_on_bulb14_props,    &g_opt_off_bulb14_props,
        &g_opt_on_aspect43_props,  &g_opt_off_aspect43_props,
        &g_opt_on_fb_ret_props,    &g_opt_off_fb_ret_props,
        &g_opt_on_fb_grp_props,    &g_opt_off_fb_grp_props,
        &g_opt_on_vid_en_props,    &g_opt_off_vid_en_props,
        &g_opt_on_perf_props,      &g_opt_off_perf_props,
        &g_opt_on_lut_s1_props,    &g_opt_off_lut_s1_props,
        &g_opt_on_dcal_s1_props,   &g_opt_off_dcal_s1_props,
        &g_opt_on_staple_props,    &g_opt_off_staple_props,
        &g_opt_on_cfg_auto_props,  &g_opt_off_cfg_auto_props,
        &g_opt_on_rlcd60_props,    &g_opt_off_rlcd60_props,
        &g_opt_on_rec_frame_props, &g_opt_off_rec_frame_props,
        &g_opt_on_fb_hud_props,    &g_opt_off_fb_hud_props,
        &g_opt_on_wb_take_props,   &g_opt_off_wb_take_props,
        &g_opt_on_wb_samp_props,   &g_opt_off_wb_samp_props,
        &g_opt_on_liro_props,      &g_opt_off_liro_props,
        &g_opt_on_ptp_raw_props,   &g_opt_off_ptp_raw_props,
        &g_opt_on_gyro_log_props,  &g_opt_off_gyro_log_props,
        &g_opt_on_laea5_props,     &g_opt_off_laea5_props,
        &g_opt_on_pbin_props,      &g_opt_off_pbin_props,
        &g_opt_on_ftp_props,       &g_opt_off_ftp_props,
        &g_opt_on_rawov_all_props, &g_opt_off_rawov_all_props,
        &g_opt_on_rawov_pga_props, &g_opt_off_rawov_pga_props,
        &g_opt_on_rawov_lim28_props, &g_opt_off_rawov_lim28_props,
        &g_opt_on_rawov_shd_props, &g_opt_off_rawov_shd_props,
        &g_opt_on_rawov_lga_props, &g_opt_off_rawov_lga_props,
        &g_opt_on_rawov_mxcm_props, &g_opt_off_rawov_mxcm_props,
        &g_opt_on_aed_boost_props, &g_opt_off_aed_boost_props,
        &g_opt_on_dof_en_props,    &g_opt_off_dof_en_props,
        &g_opt_on_dof_foc_props,   &g_opt_off_dof_foc_props,
        &g_opt_on_dof_dst_props,   &g_opt_off_dof_dst_props,
        &g_opt_on_dof_rng_props,   &g_opt_off_dof_rng_props,
        &g_opt_on_dof_hyp_props,   &g_opt_off_dof_hyp_props,
        &g_opt_on_dof_mag_props,   &g_opt_off_dof_mag_props,
        &g_opt_on_dof_bar_props,   &g_opt_off_dof_bar_props,
        &g_opt_on_astro_en_props,  &g_opt_off_astro_en_props,
        &g_opt_on_astro_roll_props, &g_opt_off_astro_roll_props,
    };

    for (i = 0u; i < 80u; i++)
        zero_node(&g_opt_nodes_onoff[i], node_vptr, NULL, 0, onoff_props[i]);

    zero_node(&g_dof_pos_nodes[0], node_vptr, NULL, 0, &g_opt_dof_pos_top_props);
    zero_node(&g_dof_pos_nodes[1], node_vptr, NULL, 0, &g_opt_dof_pos_bot_props);
    zero_node(&g_dof_sty_nodes[0], node_vptr, NULL, 0, &g_opt_dof_sty_out_props);
    zero_node(&g_dof_sty_nodes[1], node_vptr, NULL, 0, &g_opt_dof_sty_pill_props);

    zero_node(&g_fb_dir_nodes[0], node_vptr, NULL, 0, &g_opt_fb_dir_far_props);
    zero_node(&g_fb_dir_nodes[1], node_vptr, NULL, 0, &g_opt_fb_dir_near_props);
    zero_node(&g_fb_dir_nodes[2], node_vptr, NULL, 0, &g_opt_fb_dir_around_props);

    zero_node(&g_pbwave_mode_nodes[0], node_vptr, NULL, 0, &g_opt_pbwave_m0_props);
    zero_node(&g_pbwave_mode_nodes[1], node_vptr, NULL, 0, &g_opt_pbwave_m1_props);
    zero_node(&g_pbwave_mode_nodes[2], node_vptr, NULL, 0, &g_opt_pbwave_m2_props);
    zero_node(&g_pbwave_mode_nodes[3], node_vptr, NULL, 0, &g_opt_pbwave_m3_props);
    zero_node(&g_pbwave_mode_nodes[4], node_vptr, NULL, 0, &g_opt_pbwave_m4_props);

    zero_node(&g_lvwave_mode_nodes[0], node_vptr, NULL, 0, &g_opt_lvwave_m0_props);
    zero_node(&g_lvwave_mode_nodes[1], node_vptr, NULL, 0, &g_opt_lvwave_m1_props);
    zero_node(&g_lvwave_mode_nodes[2], node_vptr, NULL, 0, &g_opt_lvwave_m2_props);
    zero_node(&g_lvwave_mode_nodes[3], node_vptr, NULL, 0, &g_opt_lvwave_m3_props);
    zero_node(&g_lvwave_mode_nodes[4], node_vptr, NULL, 0, &g_opt_lvwave_m4_props);

    zero_node(&g_pb_mode_nodes[0], node_vptr, NULL, 0, &g_opt_pb_m0_props);
    zero_node(&g_pb_mode_nodes[1], node_vptr, NULL, 0, &g_opt_pb_m1_props);
    zero_node(&g_pb_mode_nodes[2], node_vptr, NULL, 0, &g_opt_pb_m2_props);

    zero_node(&g_mask_mode_nodes[0], node_vptr, NULL, 0, &g_opt_mask_m0_props);
    zero_node(&g_mask_mode_nodes[1], node_vptr, NULL, 0, &g_opt_mask_m1_props);
    zero_node(&g_mask_mode_nodes[2], node_vptr, NULL, 0, &g_opt_mask_m2_props);
    zero_node(&g_mask_mode_nodes[3], node_vptr, NULL, 0, &g_opt_mask_m3_props);

    zero_node(&g_mstyle_nodes[0], node_vptr, NULL, 0, &g_opt_mstyle_m0_props);
    zero_node(&g_mstyle_nodes[1], node_vptr, NULL, 0, &g_opt_mstyle_m1_props);
    zero_node(&g_mstyle_nodes[2], node_vptr, NULL, 0, &g_opt_mstyle_m2_props);

    zero_node(&g_sfx_mode_nodes[0], node_vptr, NULL, 0, &g_opt_sfx_m0_props);
    zero_node(&g_sfx_mode_nodes[1], node_vptr, NULL, 0, &g_opt_sfx_m1_props);
    zero_node(&g_sfx_mode_nodes[2], node_vptr, NULL, 0, &g_opt_sfx_m2_props);
    zero_node(&g_sfx_mode_nodes[3], node_vptr, NULL, 0, &g_opt_sfx_m3_props);
    zero_node(&g_scan_opt_nodes[0], node_vptr, NULL, 0, &g_opt_scan_done_props);
    zero_node(&g_scan_opt_nodes[1], node_vptr, NULL, 0, &g_opt_scan_ok_props);
    zero_node(&g_lut_scan_opt_nodes[0], node_vptr, NULL, 0, &g_opt_lut_scan_done_props);
    zero_node(&g_lut_scan_opt_nodes[1], node_vptr, NULL, 0, &g_opt_lut_scan_ok_props);

    zero_node(&g_vol_nodes[0], node_vptr, NULL, 0, &g_opt_vol0_props);
    zero_node(&g_vol_nodes[1], node_vptr, NULL, 0, &g_opt_vol1_props);
    zero_node(&g_vol_nodes[2], node_vptr, NULL, 0, &g_opt_vol2_props);

    init_seq_opt_table(node_vptr, g_sfx_opt_recs, g_sfx_opt_props,
                       g_sfx_opt_nodes, g_sfx_opt_ptrs,
                       A7R3_SFX_MAX_TOTAL, STR_SYN_SFX_ITEM_BASE, STR_SYN_SFX_SEL_G);
    init_seq_opt_table(node_vptr, g_lut_opt_recs, g_lut_opt_props,
                       g_lut_opt_nodes, g_lut_opt_ptrs,
                       A7R3_LUT_MAX_TOTAL, STR_SYN_LUT_ITEM_BASE, STR_SYN_LUT_SEL_G);
    init_seq_opt_table(node_vptr, g_lut_str_recs, g_lut_str_props,
                       g_lut_str_nodes, g_lut_str_ptrs,
                       20u, STR_SYN_LUT_STR_BASE, STR_SYN_LUT_STR_G);
    init_seq_opt_table(node_vptr, g_lut_con_recs, g_lut_con_props,
                       g_lut_con_nodes, g_lut_con_ptrs,
                       7u, STR_SYN_LUT_LVL_BASE, STR_SYN_LUT_CON_G);
    init_seq_opt_table(node_vptr, g_lut_sat_recs, g_lut_sat_props,
                       g_lut_sat_nodes, g_lut_sat_ptrs,
                       7u, STR_SYN_LUT_LVL_BASE, STR_SYN_LUT_SAT_G);
    init_seq_opt_table(node_vptr, g_lut_fade_recs, g_lut_fade_props,
                       g_lut_fade_nodes, g_lut_fade_ptrs,
                       10u, STR_SYN_LUT_FADE_BASE, STR_SYN_LUT_FADE_G);
    init_seq_opt_table(node_vptr, g_lut_hl_recs, g_lut_hl_props,
                       g_lut_hl_nodes, g_lut_hl_ptrs,
                       7u, STR_SYN_LUT_LVL_BASE, STR_SYN_LUT_HL_G);
    init_seq_opt_table(node_vptr, g_lut_sh_recs, g_lut_sh_props,
                       g_lut_sh_nodes, g_lut_sh_ptrs,
                       7u, STR_SYN_LUT_LVL_BASE, STR_SYN_LUT_SH_G);
    init_seq_opt_table(node_vptr, g_lut_pack_recs, g_lut_pack_props,
                       g_lut_pack_nodes, g_lut_pack_ptrs,
                       A7R3_LUT_MAX_PACKS, STR_SYN_LUT_PACK_BASE, STR_SYN_LUT_PACK_G);
    init_seq_opt_table(node_vptr, g_wifi5g_opt_recs, g_wifi5g_opt_props,
                       g_wifi5g_opt_nodes, g_wifi5g_opt_ptrs,
                       A7R3_WIFI5G_MODE_COUNT, STR_SYN_WIFI5G_OPT_BASE, STR_SYN_WIFI5G_G);
    init_seq_opt_table(node_vptr, g_lang_opt_recs, g_lang_opt_props,
                       g_lang_opt_nodes, g_lang_opt_ptrs,
                       2u, STR_SYN_LANG_OPT_BASE, STR_SYN_LANG_GUIDE);
    init_seq_opt_table(node_vptr, g_fb_shots_opt_recs, g_fb_shots_opt_props,
                       g_fb_shots_opt_nodes, g_fb_shots_ptrs,
                       A7R3_FB_SHOTS_COUNT, STR_SYN_FB_SHOTS_BASE, STR_SYN_FB_SHOTS_G);
    init_seq_opt_table(node_vptr, g_fb_step_opt_recs, g_fb_step_opt_props,
                       g_fb_step_opt_nodes, g_fb_step_ptrs,
                       A7R3_FB_STEP_COUNT, STR_SYN_FB_STEP_BASE, STR_SYN_FB_STEP_G);
    init_seq_opt_table(node_vptr, g_vid_os_opt_recs, g_vid_os_opt_props,
                       g_vid_os_opt_nodes, g_vid_os_ptrs,
                       A7R3_VID_OS_OPT_COUNT, STR_SYN_VID_OS_BASE, STR_SYN_VID_OS_G);
    init_seq_opt_table(node_vptr, g_vid_gop_opt_recs, g_vid_gop_opt_props,
                       g_vid_gop_opt_nodes, g_vid_gop_ptrs,
                       A7R3_VID_GOP_OPT_COUNT, STR_SYN_VID_GOP_BASE, STR_SYN_VID_GOP_G);
    init_seq_opt_table(node_vptr, g_vid_tier_opt_recs, g_vid_tier_opt_props,
                       g_vid_tier_opt_nodes, g_vid_tier_ptrs,
                       A7R3_VID_TIER_OPT_COUNT, STR_SYN_VID_TIER_BASE, STR_SYN_VID_TIER_G);
    init_seq_opt_table(node_vptr, g_vid_codec_opt_recs, g_vid_codec_opt_props,
                       g_vid_codec_opt_nodes, g_vid_codec_ptrs,
                       A7R3_VID_CODEC_OPT_COUNT, STR_SYN_VID_CODEC_BASE, STR_SYN_VID_CODEC_G);
    init_seq_opt_table(node_vptr, g_vid_nr_opt_recs, g_vid_nr_opt_props,
                       g_vid_nr_opt_nodes, g_vid_nr_ptrs,
                       A7R3_VID_NR_OPT_COUNT, STR_SYN_VID_NR_BASE, STR_SYN_VID_NR_G);
    init_seq_opt_table(node_vptr, g_vid_dcv_opt_recs, g_vid_dcv_opt_props,
                       g_vid_dcv_opt_nodes, g_vid_dcv_ptrs,
                       A7R3_VID_DCV_OPT_COUNT, STR_SYN_VID_DCV_BASE, STR_SYN_VID_DCV_G);
    init_seq_opt_table(node_vptr, g_vid_chroma_opt_recs, g_vid_chroma_opt_props,
                       g_vid_chroma_opt_nodes, g_vid_chroma_ptrs,
                       A7R3_VID_CHROMA_OPT_COUNT, STR_SYN_VID_CHROMA_BASE, STR_SYN_VID_CHROMA_G);
    init_seq_opt_table(node_vptr, g_dcal_opt_recs, g_dcal_opt_props,
                       g_dcal_opt_nodes, g_dcal_opt_ptrs,
                       A7R3_DCAL_PRESET_COUNT, STR_SYN_DCAL_OPT_BASE, STR_SYN_DCAL_G);
    {
        static const unsigned dcal_guides[DCAL_NATIVE_PARAMS] = {
            STR_SYN_DCAL_TEMP_G,  STR_SYN_DCAL_TINT_G, STR_SYN_DCAL_SAT_G,
            STR_SYN_DCAL_HUE_G,   STR_SYN_DCAL_RGAIN_G, STR_SYN_DCAL_GGAIN_G,
            STR_SYN_DCAL_BGAIN_G
        };
        for (i = 0u; i < (unsigned)DCAL_NATIVE_PARAMS; i++) {
            init_seq_opt_table(node_vptr,
                               g_dcal_lvl_opt_recs[i], g_dcal_lvl_opt_props[i],
                               g_dcal_lvl_opt_nodes[i], g_dcal_lvl_opt_ptrs[i],
                               A7R3_DCAL_SLIDER_STEPS, STR_SYN_DCAL_LVL_BASE, dcal_guides[i]);
        }
    }
    init_seq_opt_table(node_vptr, g_lutview_key_recs, g_lutview_key_props,
                       g_lutview_key_nodes, g_lutview_key_ptrs,
                       A7R3_LUTVIEW_SHORTCUT_COUNT, STR_SYN_LUTVIEW_KEY_BASE, STR_SYN_LUTVIEW_KEY_G);
    init_seq_opt_table(node_vptr, g_fb_keyopt_recs, g_fb_keyopt_props,
                       g_fb_keyopt_nodes, g_fb_keyopt_ptrs,
                       A7R3_FBVIEW_SHORTCUT_COUNT, STR_SYN_LUTVIEW_KEY_BASE, STR_SYN_FB_KEY_G);
    init_seq_opt_table(node_vptr, g_radial_key_recs, g_radial_key_props,
                       g_radial_key_nodes, g_radial_key_ptrs,
                       A7R3_RADIAL_SHORTCUT_COUNT, STR_SYN_RAD_KEY_BASE, STR_SYN_RADIAL_SHORTCUT_G);
    init_seq_opt_table(node_vptr, g_rad_trig_opt_recs, g_rad_trig_opt_props,
                       g_rad_trig_opt_nodes, g_rad_trig_opt_ptrs,
                       A7R3_RAD_TRIG_COUNT, STR_SYN_RAD_TRIG_BASE, STR_SYN_RAD_TRIG_G);
    init_seq_opt_table(node_vptr, g_lutview_side_recs, g_lutview_side_props,
                       g_lutview_side_nodes, g_lutview_side_ptrs,
                       A7R3_LUTVIEW_SIDE_COUNT, STR_SYN_LUTVIEW_SIDE_BASE, STR_SYN_LUTVIEW_SIDE_G);
    init_seq_opt_table(node_vptr, g_lut_mode_recs, g_lut_mode_props,
                       g_lut_mode_nodes, g_lut_mode_ptrs,
                       A7R3_LUT_MODE_COUNT, STR_SYN_LUT_MODE_BASE, STR_SYN_LUT_MODE_G);
    init_seq_opt_table(node_vptr, g_dcal_key_opt_recs, g_dcal_key_opt_props,
                       g_dcal_key_nodes, g_dcal_key_ptrs,
                       A7R3_DCAL_SHORTCUT_COUNT, STR_SYN_LUTVIEW_KEY_BASE, STR_SYN_DCAL_KEY_G);
    init_seq_opt_table(node_vptr, g_dcal_side_opt_recs, g_dcal_side_opt_props,
                       g_dcal_side_nodes, g_dcal_side_ptrs,
                       A7R3_DCAL_SIDE_COUNT, STR_SYN_LUTVIEW_SIDE_BASE, STR_SYN_DCAL_SIDE_G);
    init_seq_opt_table(node_vptr, g_lexp_opt_recs, g_lexp_opt_props,
                       g_lexp_opt_nodes, g_lexp_opt_ptrs,
                       A7R3_LEXP_PRESET_COUNT, STR_SYN_LEXP_OPT_BASE, STR_SYN_LEXP_G);
    init_seq_opt_table(node_vptr, g_ev_hold_opt_recs, g_ev_hold_opt_props,
                       g_ev_hold_opt_nodes, g_ev_hold_opt_ptrs,
                       A7R3_EV_HOLD_COUNT, STR_SYN_EV_HOLD_BASE, STR_SYN_EV_HOLD_G);
    init_seq_opt_table(node_vptr, g_dexp_en_opt_recs, g_dexp_en_opt_props,
                       g_dexp_en_nodes, g_dexp_en_ptrs,
                       2, STR_SYN_DEXP_EN_BASE, STR_SYN_DEXP_EN_G);
    init_seq_opt_table(node_vptr, g_dexp_blend_opt_recs, g_dexp_blend_opt_props,
                       g_dexp_blend_nodes, g_dexp_blend_ptrs,
                       A7R3_DEXP_BLEND_COUNT, STR_SYN_DEXP_BLEND_BASE, STR_SYN_DEXP_BLEND_G);
    init_seq_opt_table(node_vptr, g_dexp_ghost_opt_recs, g_dexp_ghost_opt_props,
                       g_dexp_ghost_nodes, g_dexp_ghost_ptrs,
                       A7R3_DEXP_GHOST_COUNT, STR_SYN_DEXP_GHOST_BASE, STR_SYN_DEXP_GHOST_G);
    init_seq_opt_table(node_vptr, g_dexp_qual_opt_recs, g_dexp_qual_opt_props,
                       g_dexp_qual_nodes, g_dexp_qual_ptrs,
                       A7R3_DEXP_QUAL_COUNT, STR_SYN_DEXP_QUAL_BASE, STR_SYN_DEXP_QUAL_G);
    init_seq_opt_table(node_vptr, g_dexp_hk_opt_recs, g_dexp_hk_opt_props,
                       g_dexp_hk_nodes, g_dexp_hk_ptrs,
                       A7R3_DEXP_HKEY_COUNT, STR_SYN_DEXP_HK_BASE, STR_SYN_DEXP_HK_G);
    init_seq_opt_table(node_vptr, g_vtrig_mode_opt_recs, g_vtrig_mode_opt_props,
                       g_vtrig_mode_nodes, g_vtrig_mode_ptrs,
                       A7R3_VTRIG_MODE_COUNT, STR_SYN_VTRIG_MODE_BASE, STR_SYN_VTRIG_MODE_G);
    init_seq_opt_table(node_vptr, g_vtrig_sens_opt_recs, g_vtrig_sens_opt_props,
                       g_vtrig_sens_nodes, g_vtrig_sens_ptrs,
                       A7R3_VTRIG_SENS_COUNT, STR_SYN_VTRIG_SENS_BASE, STR_SYN_VTRIG_SENS_G);
    init_seq_opt_table(node_vptr, g_vtrig_zone_opt_recs, g_vtrig_zone_opt_props,
                       g_vtrig_zone_nodes, g_vtrig_zone_ptrs,
                       A7R3_VTRIG_ZONE_COUNT, STR_SYN_VTRIG_ZONE_BASE, STR_SYN_VTRIG_ZONE_G);
    init_seq_opt_table(node_vptr, g_astro_lat_opt_recs, g_astro_lat_opt_props,
                       g_astro_lat_nodes, g_astro_lat_ptrs,
                       A7R3_ASTRO_LAT_COUNT, STR_SYN_ASTRO_LAT_BASE, STR_SYN_ASTRO_LAT_G);
    init_seq_opt_table(node_vptr, g_astro_az_opt_recs, g_astro_az_opt_props,
                       g_astro_az_nodes, g_astro_az_ptrs,
                       A7R3_ASTRO_AZ_COUNT, STR_SYN_ASTRO_AZ_BASE, STR_SYN_ASTRO_AZ_G);
    init_seq_opt_table(node_vptr, g_astro_focal_opt_recs, g_astro_focal_opt_props,
                       g_astro_focal_nodes, g_astro_focal_ptrs,
                       A7R3_ASTRO_FOCAL_COUNT, STR_SYN_ASTRO_FOCAL_BASE, STR_SYN_ASTRO_FOCAL_G);
    init_seq_opt_table(node_vptr, g_astro_stroke_opt_recs, g_astro_stroke_opt_props,
                       g_astro_stroke_nodes, g_astro_stroke_ptrs,
                       A7R3_ASTRO_STROKE_COUNT, STR_SYN_ASTRO_STROKE_BASE, STR_SYN_ASTRO_STROKE_G);
    init_seq_opt_table(node_vptr, g_astro_pol_opt_recs, g_astro_pol_opt_props,
                       g_astro_pol_nodes, g_astro_pol_ptrs,
                       A7R3_ASTRO_POL_COUNT, STR_SYN_ASTRO_POL_BASE, STR_SYN_ASTRO_POL_G);

    init_seq_opt_table(node_vptr, g_wb_mode_opt_recs, g_wb_mode_opt_props,
                       g_wb_mode_nodes, g_wb_mode_ptrs,
                       A7R3_WB_UI_MODE_CNT, STR_SYN_WB_MODE_BASE, STR_SYN_WB_MODE_G);
    init_seq_opt_table(node_vptr, g_wb_lock_opt_recs, g_wb_lock_opt_props,
                       g_wb_lock_nodes, g_wb_lock_ptrs,
                       A7R3_WBL_COUNT, STR_SYN_WB_LOCK_BASE, STR_SYN_WB_LOCK_G);
    init_seq_opt_table(node_vptr, g_wb_damp_opt_recs, g_wb_damp_opt_props,
                       g_wb_damp_nodes, g_wb_damp_ptrs,
                       A7R3_WB_DAMP_COUNT, STR_SYN_WB_DAMP_BASE, STR_SYN_WB_DAMP_G);
    init_seq_opt_table(node_vptr, g_wb_box_opt_recs, g_wb_box_opt_props,
                       g_wb_box_nodes, g_wb_box_ptrs,
                       A7R3_WB_UI_BOX_CNT, STR_SYN_WB_BOX_BASE, STR_SYN_WB_BOX_G);
    init_seq_opt_table(node_vptr, g_wb_k_opt_recs, g_wb_k_opt_props,
                       g_wb_k_nodes, g_wb_k_ptrs,
                       A7R3_WB_UI_K_CNT, STR_SYN_WB_K_BASE, STR_SYN_WB_K_G);
    init_seq_opt_table(node_vptr, g_wb_tint_opt_recs, g_wb_tint_opt_props,
                       g_wb_tint_nodes, g_wb_tint_ptrs,
                       A7R3_WB_UI_TINT_CNT, STR_SYN_WB_TINT_BASE, STR_SYN_WB_TINT_G);
    init_seq_opt_table(node_vptr, g_wb_sr_opt_recs, g_wb_sr_opt_props,
                       g_wb_sr_nodes, g_wb_sr_ptrs,
                       A7R3_WB_UI_STRB_CNT, STR_SYN_WB_SR_BASE, STR_SYN_WB_SR_G);
    init_seq_opt_table(node_vptr, g_wb_sb_opt_recs, g_wb_sb_opt_props,
                       g_wb_sb_nodes, g_wb_sb_ptrs,
                       A7R3_WB_UI_STRB_CNT, STR_SYN_WB_SB_BASE, STR_SYN_WB_SB_G);

    /* Group 1: DISP增强 (1 page, 5 items) */
    zero_node(&g_grp_disp_nodes[0], node_vptr, g_dh_opt_ptrs,       2,                       &g_p1_dual_props);
    zero_node(&g_grp_disp_nodes[1], node_vptr, g_mask_mode_ptrs,    4,                       &g_p2_mask_props);
    zero_node(&g_grp_disp_nodes[2], node_vptr, g_mstyle_ptrs,       3,                       &g_p2_mstyle_props);
    zero_node(&g_grp_disp_nodes[3], node_vptr, g_perf_opt_ptrs,     2,                       &g_p3_perf_props);
    zero_node(&g_grp_disp_nodes[4], node_vptr, g_lvwave_mode_ptrs,  A7R3_LV_WAVE_MODE_COUNT, &g_p4_lvwave_props);
    zero_node(&g_grp_disp_page,     node_vptr, g_grp_disp_ptrs,     5,                       &g_subpage_props);

    /* Sub-menu: 光学景深 HUD (2 pages: 6 + 3 items) */
    zero_node(&g_sub_dof_nodes[0],  node_vptr, g_dof_en_opt_ptrs,   2,                       &g_dof_en_props);
    zero_node(&g_sub_dof_nodes[1],  node_vptr, g_dof_pos_ptrs,      A7R3_DOFHUD_POS_COUNT,   &g_dof_pos_props);
    zero_node(&g_sub_dof_nodes[2],  node_vptr, g_dof_sty_ptrs,      A7R3_DOFHUD_STYLE_COUNT, &g_dof_style_props);
    zero_node(&g_sub_dof_nodes[3],  node_vptr, g_dof_foc_opt_ptrs,  2,                       &g_dof_focal_props);
    zero_node(&g_sub_dof_nodes[4],  node_vptr, g_dof_dst_opt_ptrs,  2,                       &g_dof_dist_props);
    zero_node(&g_sub_dof_nodes[5],  node_vptr, g_dof_rng_opt_ptrs,  2,                       &g_dof_range_props);
    zero_node(&g_sub_dof_pages[0],  node_vptr, g_sub_dof_p1_ptrs,   6,                       &g_subpage_props);

    zero_node(&g_sub_dof_nodes[6],  node_vptr, g_dof_hyp_opt_ptrs,  2,                       &g_dof_hyper_props);
    zero_node(&g_sub_dof_nodes[7],  node_vptr, g_dof_mag_opt_ptrs,  2,                       &g_dof_mag_props);
    zero_node(&g_sub_dof_nodes[8],  node_vptr, g_dof_bar_opt_ptrs,  2,                       &g_dof_bar_props);
    zero_node(&g_sub_dof_pages[1],  node_vptr, g_sub_dof_p2_ptrs,   3,                       &g_subpage_props);

    /* Group 2: 拍摄功能增强 (2 pages: 6 + 4 items, incl. AED 模型切换 & 对焦区域限制) */
    zero_node(&g_grp_shoot_nodes[0], node_vptr, g_aspect43_opt_ptrs, 2,                      &g_p4_aspect43_props);
    zero_node(&g_grp_shoot_nodes[1], node_vptr, g_bulb14_opt_ptrs,   2,                      &g_p4_bulb14_props);
    zero_node(&g_grp_shoot_nodes[2], node_vptr, g_lexp_opt_ptrs,     A7R3_LEXP_PRESET_COUNT, &g_p4_lexp_props);
    zero_node(&g_grp_shoot_nodes[3], node_vptr, g_staple_opt_ptrs,   2,                      &g_p4_staple_props);
    zero_node(&g_grp_shoot_nodes[4], node_vptr, g_liro_opt_ptrs,     2,                      &g_p4_liro_props);
    zero_node(&g_grp_shoot_nodes[5], node_vptr, g_laea5_opt_ptrs,    2,                      &g_p4_laea5_props);
    zero_node(&g_grp_shoot_pages[0], node_vptr, g_grp_shoot_p1_ptrs, 6,                      &g_subpage_props);
    zero_node(&g_grp_shoot_nodes[6], node_vptr, g_pbin_opt_ptrs,     2,                      &g_p4_pbin_props);
    zero_node(&g_grp_shoot_nodes[7], node_vptr, g_aed_boost_opt_ptrs, 2,                     &g_p4_aed_boost_props);
    zero_node(&g_grp_shoot_nodes[9], node_vptr, NULL,                0,                      &g_p4_af_limit_props);
    zero_node(&g_grp_shoot_pages[1], node_vptr, g_grp_shoot_p2_ptrs, 4,                      &g_subpage_props);

    /* Sub-menu: 星野防抖追星 Astrotracer (Tab 7 Page 5 top-level, 2 pages: 6 + 3 items) */
    zero_node(&g_sub_astro_nodes[0], node_vptr, g_astro_en_opt_ptrs,     2,                       &g_astro_en_props);
    zero_node(&g_sub_astro_nodes[1], node_vptr, g_astro_lat_ptrs,        A7R3_ASTRO_LAT_COUNT,    &g_astro_lat_props);
    zero_node(&g_sub_astro_nodes[2], node_vptr, g_astro_az_ptrs,         A7R3_ASTRO_AZ_COUNT,     &g_astro_az_props);
    zero_node(&g_sub_astro_nodes[3], node_vptr, g_astro_roll_opt_ptrs,   2,                       &g_astro_roll_props);
    zero_node(&g_sub_astro_nodes[4], node_vptr, g_astro_focal_ptrs,      A7R3_ASTRO_FOCAL_COUNT,  &g_astro_focal_props);
    zero_node(&g_sub_astro_nodes[5], node_vptr, g_astro_stroke_ptrs,     A7R3_ASTRO_STROKE_COUNT, &g_astro_stroke_props);
    zero_node(&g_sub_astro_pages[0], node_vptr, g_sub_astro_p1_ptrs,     6,                       &g_subpage_props);
    zero_node(&g_sub_astro_nodes[6], node_vptr, g_astro_pol_ptrs,        A7R3_ASTRO_POL_COUNT,    &g_astro_pol_props);
    zero_node(&g_sub_astro_nodes[7], node_vptr, NULL,                    0,                       &g_astro_test_props);
    zero_node(&g_sub_astro_nodes[8], node_vptr, NULL,                    0,                       &g_astro_stat_props);
    zero_node(&g_sub_astro_pages[1], node_vptr, g_sub_astro_p2_ptrs,     3,                       &g_subpage_props);

    /* Group 3: 设定保存与重置 (1 page, 3 items) */
    zero_node(&g_grp_cfg_nodes[0], node_vptr, g_cfg_auto_opt_ptrs, 2, &g_p4_cfg_auto_props);
    zero_node(&g_grp_cfg_nodes[1], node_vptr, NULL,                0, &g_p4_cfg_save_props);
    zero_node(&g_grp_cfg_nodes[2], node_vptr, NULL,                0, &g_p2_rst_props);
    zero_node(&g_grp_cfg_page,     node_vptr, g_grp_cfg_ptrs,      3, &g_subpage_props);

    /* Radial menu submenu */
    zero_node(&g_sub_rad_nodes[0], node_vptr, g_radial_key_ptrs,   A7R3_RADIAL_SHORTCUT_COUNT, &g_p4_radial_key_props);
    zero_node(&g_sub_rad_nodes[1], node_vptr, g_rad_trig_opt_ptrs, A7R3_RAD_TRIG_COUNT,        &g_rad_trig_props);
    zero_node(&g_sub_rad_nodes[2], node_vptr, NULL,                0,                          &g_rad_cfg_props);
    zero_node(&g_sub_rad_page,     node_vptr, g_sub_rad_ptrs,      3,                          &g_subpage_props);

    /* Top-level Page 1 — 拍摄功能增强 1 (6 items):
     * 拍摄功能增强, 视频功能增强, AWB增强, RAW旁路, 视觉自动抓拍, LUT */
    zero_node(&g_p1_nodes[0], node_vptr, g_grp_shoot_page_ptrs, 2, &g_grp_shoot_root_props);
    zero_node(&g_p1_nodes[1], node_vptr, g_sub_vid_page_ptrs,   2, &g_sub_vid_root_props);
    zero_node(&g_p1_nodes[2], node_vptr, g_sub_wb_page_ptrs,    4, &g_sub_wb_root_props);
    zero_node(&g_p1_nodes[3], node_vptr, g_sub_rawov_page_ptrs, 1, &g_sub_rawov_root_props);
    zero_node(&g_p1_nodes[4], node_vptr, g_sub_vtrig_page_ptrs, 1, &g_sub_vtrig_root_props);
    zero_node(&g_p1_nodes[5], node_vptr, g_sub_lut_page_ptrs,   3, &g_sub_lut_root_props);

    /* Top-level Page 2 — 拍摄功能增强 2 (4 items):
     * 包围对焦, 机内双重曝光, USB RAW直出, 星野防抖追星 */
    zero_node(&g_p2_nodes[0], node_vptr, g_sub_fb_page_ptrs,    2, &g_sub_fb_root_props);
    zero_node(&g_p2_nodes[1], node_vptr, g_sub_dexp_page_ptrs,  2, &g_sub_dexp_root_props);
    zero_node(&g_p2_nodes[2], node_vptr, g_ptp_raw_opt_ptrs,    2, &g_p4_ptp_raw_props);
    zero_node(&g_p2_nodes[3], node_vptr, g_sub_astro_page_ptrs, 2, &g_sub_astro_root_props);

    /* Top-level Page 3 — 显示功能增强 (5 items):
     * DISP增强, 光学景深 HUD, 相册显示增强, 机背屏幕校色, 机背屏60fps取景 */
    zero_node(&g_p3_nodes[0], node_vptr, g_grp_disp_page_ptrs, 1, &g_grp_disp_root_props);
    zero_node(&g_p3_nodes[1], node_vptr, g_sub_dof_page_ptrs,  2, &g_sub_dof_root_props);
    zero_node(&g_p3_nodes[2], node_vptr, g_sub_pbe_page_ptrs,  1, &g_sub_pbe_root_props);
    zero_node(&g_p3_nodes[3], node_vptr, g_sub_dcal_page_ptrs, 4, &g_sub_dcal_root_props);
    zero_node(&g_p3_nodes[4], node_vptr, g_rlcd60_opt_ptrs,    2, &g_p4_rlcd60_props);

    /* Sub-menu: 版本信息 (native Sony style read-only info card) */
    zero_node(&g_sub_ver_nodes[0], node_vptr, NULL, 0, &g_ver_row_ver_props);
    zero_node(&g_sub_ver_nodes[1], node_vptr, NULL, 0, &g_ver_row_date_props);
    zero_node(&g_sub_ver_nodes[2], node_vptr, NULL, 0, &g_ver_row_auth_props);
    zero_node(&g_sub_ver_nodes[3], node_vptr, NULL, 0, &g_ver_row_note_props);
    zero_node(&g_sub_ver_nodes[4], node_vptr, NULL, 0, &g_ver_row_ldr_props);
    zero_node(&g_sub_ver_page,     node_vptr, g_sub_ver_ptrs, 5, &g_subpage_props);

    /* Top-level Page 4 — 功能拓展 (6 items):
     * 快门音效, 菜单触摸, 曝光补偿波轮, 圆环菜单, 5GHz Wi-Fi, FTP传图 */
    zero_node(&g_p4_nodes[0], node_vptr, g_sub_sfx_page_ptrs, 1,                      &g_sub_sfx_root_props);
    zero_node(&g_p4_nodes[1], node_vptr, g_tch_opt_ptrs,      2,                      &g_p1_tch_props);
    zero_node(&g_p4_nodes[2], node_vptr, g_sub_ev_page_ptrs,  1,                      &g_sub_ev_root_props);
    zero_node(&g_p4_nodes[3], node_vptr, g_sub_rad_page_ptrs, 1,                      &g_sub_rad_root_props);
    zero_node(&g_p4_nodes[4], node_vptr, g_wifi5g_opt_ptrs,   A7R3_WIFI5G_MODE_COUNT, &g_p4_wifi5g_props);
    zero_node(&g_p4_nodes[5], node_vptr, g_sub_ftp_page_ptrs, 2,                      &g_p4_ftp_menu_props);

    /* Top-level Page 5 — 拓展菜单设置 (3 items, ALWAYS the last page):
     * 语言设定, 设定保存与重置, 版本信息 */
    zero_node(&g_p5_nodes[0], node_vptr, g_lang_opt_ptrs,     2, &g_p4_ui_lang_props);
    zero_node(&g_p5_nodes[1], node_vptr, g_grp_cfg_page_ptrs, 1, &g_grp_cfg_root_props);
    zero_node(&g_p5_nodes[2], node_vptr, g_sub_ver_page_ptrs, 1, &g_p3_ver_props);

    /* Sub-menu: 视觉自动抓拍（抓拍模式 + 抓拍灵敏度 + 检测区域，1 个子页 3 项） */
    zero_node(&g_sub_vtrig_nodes[0], node_vptr, g_vtrig_mode_ptrs, A7R3_VTRIG_MODE_COUNT, &g_p5_vtrig_mode_props);
    zero_node(&g_sub_vtrig_nodes[1], node_vptr, g_vtrig_sens_ptrs, A7R3_VTRIG_SENS_COUNT, &g_p5_vtrig_sens_props);
    zero_node(&g_sub_vtrig_nodes[2], node_vptr, g_vtrig_zone_ptrs, A7R3_VTRIG_ZONE_COUNT, &g_p5_vtrig_zone_props);
    zero_node(&g_sub_vtrig_page,     node_vptr, g_sub_vtrig_ptrs,  3,                     &g_subpage_props);

    /* Sub-menu: In-camera double exposure (JPEG-only pure-C codec) */
    zero_node(&g_opt_nodes_ftp_mode[0], node_vptr, NULL, 0, &g_opt_ftp_m_raw_props);
    zero_node(&g_opt_nodes_ftp_mode[1], node_vptr, NULL, 0, &g_opt_ftp_m_rj_props);
    zero_node(&g_opt_nodes_ftp_mode[2], node_vptr, NULL, 0, &g_opt_ftp_m_jpg_props);
    zero_node(&g_sub_ftp_nodes[0], node_vptr, g_ftp_opt_ptrs,  2, &g_p4_ftp_sync_props);
    zero_node(&g_sub_ftp_nodes[1], node_vptr, g_ftp_mode_ptrs, 3, &g_p4_ftp_mode_props);
    zero_node(&g_sub_ftp_nodes[2], node_vptr, NULL,            0, &g_p4_ftp_scan_props);
    zero_node(&g_sub_ftp_nodes[3], node_vptr, NULL,            0, &g_p4_ftp_clear_props);
    zero_node(&g_sub_ftp_nodes[4], node_vptr, NULL,            0, &g_ftp_row_wifi_props);
    zero_node(&g_sub_ftp_nodes[5], node_vptr, NULL,            0, &g_ftp_row_ftp_props);
    zero_node(&g_sub_ftp_nodes[6], node_vptr, NULL,            0, &g_ftp_row_ip_props);
    zero_node(&g_sub_ftp_pages[0], node_vptr, g_sub_ftp_p1_ptrs, 6, &g_subpage_props);
    zero_node(&g_sub_ftp_pages[1], node_vptr, g_sub_ftp_p2_ptrs, 1, &g_subpage_props);

    {
        static const struct cmn_setting_props *const aed_dyn_props[A7R3_AED_MAX_MODELS] = {
            &g_opt_aed_m_d0_props, &g_opt_aed_m_d1_props, &g_opt_aed_m_d2_props,
            &g_opt_aed_m_d3_props, &g_opt_aed_m_d4_props, &g_opt_aed_m_d5_props,
            &g_opt_aed_m_d6_props, &g_opt_aed_m_d7_props, &g_opt_aed_m_d8_props,
            &g_opt_aed_m_d9_props, &g_opt_aed_m_d10_props, &g_opt_aed_m_d11_props
        };
        int aed_n = a7r3_aed_switcher_get_count();
        int ai;
        if (aed_n < 0) aed_n = 0;
        if (aed_n > A7R3_AED_MAX_MODELS) aed_n = A7R3_AED_MAX_MODELS;
        zero_node(&g_opt_nodes_aed_model[0], node_vptr, NULL, 0, &g_opt_aed_m_scan_props);
        zero_node(&g_opt_nodes_aed_model[1], node_vptr, NULL, 0, &g_opt_aed_m_fac_props);
        for (ai = 0; ai < A7R3_AED_MAX_MODELS; ai++)
            zero_node(&g_opt_nodes_aed_model[2 + ai], node_vptr, NULL, 0, aed_dyn_props[ai]);
        zero_node(&g_grp_shoot_nodes[8], node_vptr, g_aed_model_ptrs, (unsigned)(2 + aed_n), &g_p4_aed_model_props);
    }

    zero_node(&g_sub_dexp_nodes[0], node_vptr, g_dexp_en_ptrs,    2,                     &g_dexp_en_props);
    zero_node(&g_sub_dexp_nodes[1], node_vptr, g_dexp_blend_ptrs, A7R3_DEXP_BLEND_COUNT, &g_dexp_blend_props);
    zero_node(&g_sub_dexp_nodes[2], node_vptr, g_dexp_ghost_ptrs, A7R3_DEXP_GHOST_COUNT, &g_dexp_ghost_props);
    zero_node(&g_sub_dexp_nodes[3], node_vptr, g_dexp_qual_ptrs,  A7R3_DEXP_QUAL_COUNT,  &g_dexp_qual_props);
    zero_node(&g_sub_dexp_nodes[4], node_vptr, g_dexp_hk_ptrs,    A7R3_DEXP_HKEY_COUNT,  &g_dexp_hk_props);
    zero_node(&g_sub_dexp_nodes[5], node_vptr, NULL,              0,                     &g_dexp_br_props);
    zero_node(&g_sub_dexp_nodes[6], node_vptr, NULL,              0,                     &g_dexp_clr_props);
    zero_node(&g_sub_dexp_pages[0], node_vptr, g_sub_dexp_p1_ptrs, 6,                    &g_subpage_props);
    zero_node(&g_sub_dexp_pages[1], node_vptr, g_sub_dexp_p2_ptrs, 1,                    &g_subpage_props);

    /* Sub-menu 4: Video high-bitrate, 1080p oversampling, Movie NR & DCV Soft */
    zero_node(&g_sub_vid_p1_nodes[0], node_vptr, g_vid_en_opt_ptrs,  2,                        &g_vid_en_props);
    zero_node(&g_sub_vid_p1_nodes[1], node_vptr, g_vid_os_ptrs,      A7R3_VID_OS_OPT_COUNT,    &g_vid_os_props);
    zero_node(&g_sub_vid_p1_nodes[2], node_vptr, g_vid_gop_ptrs,     A7R3_VID_GOP_OPT_COUNT,   &g_vid_gop_props);
    zero_node(&g_sub_vid_p1_nodes[3], node_vptr, g_vid_tier_ptrs,    A7R3_VID_TIER_OPT_COUNT,  &g_vid_tier_props);
    zero_node(&g_sub_vid_p1_nodes[4], node_vptr, g_vid_codec_ptrs,   A7R3_VID_CODEC_OPT_COUNT, &g_vid_codec_props);
    zero_node(&g_sub_vid_pages[0],    node_vptr, g_sub_vid_p1_ptrs,  5,                        &g_subpage_props);

    zero_node(&g_sub_vid_p2_nodes[0], node_vptr, g_vid_nr_ptrs,        A7R3_VID_NR_OPT_COUNT,     &g_vid_nr_props);
    zero_node(&g_sub_vid_p2_nodes[1], node_vptr, g_vid_dcv_ptrs,       A7R3_VID_DCV_OPT_COUNT,    &g_vid_dcv_props);
    zero_node(&g_sub_vid_p2_nodes[2], node_vptr, g_rec_frame_opt_ptrs, 2,                         &g_vid_rec_frame_props);
    zero_node(&g_sub_vid_p2_nodes[3], node_vptr, g_vid_chroma_ptrs,    A7R3_VID_CHROMA_OPT_COUNT, &g_vid_chroma_props);
    zero_node(&g_sub_vid_p2_nodes[4], node_vptr, g_gyro_log_opt_ptrs,  2,                         &g_p5_gyro_log_props);
    zero_node(&g_sub_vid_pages[1],    node_vptr, g_sub_vid_p2_ptrs,    5,                         &g_subpage_props);

    /* Sub-menu 1 Page 1: LUT selection, packs, SD rescan, Tone/PP mode & live sidebar launch */
    zero_node(&g_sub_lut_p1_nodes[0], node_vptr, g_lut_opt_ptrs,      A7R3_LUT_MAX_TOTAL,  &g_p3_lut_sel_props);
    zero_node(&g_sub_lut_p1_nodes[1], node_vptr, g_lut_pack_ptrs,     A7R3_LUT_MAX_PACKS,  &g_p4_lut_pack_props);
    zero_node(&g_sub_lut_p1_nodes[2], node_vptr, g_lut_scan_opt_ptrs, 2,                   &g_p3_lut_scan_props);
    zero_node(&g_sub_lut_p1_nodes[3], node_vptr, g_lut_mode_ptrs,     A7R3_LUT_MODE_COUNT, &g_sub_lut_mode_props);
    zero_node(&g_sub_lut_p1_nodes[4], node_vptr, NULL,                0,                   &g_p4_lut_open_props);
    zero_node(&g_sub_lut_pages[0], node_vptr, g_sub_lut_p1_ptrs, 5, &g_subpage_props);

    /* Sub-menu 1 Page 2: All 6 LUT tone/color fine-tuning parameters */
    zero_node(&g_sub_lut_p2_nodes[0], node_vptr, g_lut_str_ptrs,  20, &g_p3_lut_str_props);
    zero_node(&g_sub_lut_p2_nodes[1], node_vptr, g_lut_con_ptrs,  7,  &g_p3_lut_con_props);
    zero_node(&g_sub_lut_p2_nodes[2], node_vptr, g_lut_sat_ptrs,  7,  &g_p3_lut_sat_props);
    zero_node(&g_sub_lut_p2_nodes[3], node_vptr, g_lut_hl_ptrs,   7,  &g_p4_lut_hl_props);
    zero_node(&g_sub_lut_p2_nodes[4], node_vptr, g_lut_sh_ptrs,   7,  &g_p4_lut_sh_props);
    zero_node(&g_sub_lut_p2_nodes[5], node_vptr, g_lut_fade_ptrs, 10, &g_p3_lut_fade_props);
    zero_node(&g_sub_lut_pages[1], node_vptr, g_sub_lut_p2_ptrs, 6, &g_subpage_props);

    /* Sub-menu 1 Page 3: Live-view 1/4-screen LUT sidebar settings */
    zero_node(&g_sub_lut_p3_nodes[0], node_vptr, g_lutview_key_ptrs,    A7R3_LUTVIEW_SHORTCUT_COUNT, &g_p4_lut_key_props);
    zero_node(&g_sub_lut_p3_nodes[1], node_vptr, g_lutview_side_ptrs,   A7R3_LUTVIEW_SIDE_COUNT,     &g_p4_lut_side_props);
    zero_node(&g_sub_lut_p3_nodes[2], node_vptr, g_lutview_s1_opt_ptrs, 2,                           &g_p4_lut_s1_props);
    zero_node(&g_sub_lut_pages[2], node_vptr, g_sub_lut_p3_ptrs, 3, &g_subpage_props);

    /* Sub-menu 2: Custom shutter SFX settings */
    zero_node(&g_sub_sfx_nodes[0], node_vptr, g_sfx_mode_ptrs,     4,                  &g_p1_sfx_props);
    zero_node(&g_sub_sfx_nodes[1], node_vptr, g_sfx_opt_ptrs,      A7R3_SFX_MAX_TOTAL, &g_p2_sel_props);
    zero_node(&g_sub_sfx_nodes[2], node_vptr, g_vol_ptrs,          3,                  &g_p1_vol_props);
    zero_node(&g_sub_sfx_nodes[3], node_vptr, NULL,                0,                  &g_p2_prv_props);
    zero_node(&g_sub_sfx_nodes[4], node_vptr, g_scan_opt_ptrs,     2,                  &g_p2_scan_props);
    zero_node(&g_sub_sfx_page, node_vptr, g_sub_sfx_ptrs, 5, &g_subpage_props);

    /* Sub-menu: 相册显示增强（相册焦点 + 波形图，1 个子页 2 项） */
    zero_node(&g_sub_pbe_nodes[0], node_vptr, g_pb_mode_ptrs,     3, &g_p1_pb_props);
    zero_node(&g_sub_pbe_nodes[1], node_vptr, g_pbwave_mode_ptrs, A7R3_PB_WAVE_MODE_COUNT, &g_p4_pbwave_props);
    zero_node(&g_sub_pbe_page, node_vptr, g_sub_pbe_ptrs, 2, &g_subpage_props);

    /* Sub-menu: RAW 处理旁路 */
    zero_node(&g_sub_rawov_nodes[0], node_vptr, g_rawov_opt_ptrs[0], 2, &g_rawov_all_props);
    zero_node(&g_sub_rawov_nodes[1], node_vptr, g_rawov_opt_ptrs[1], 2, &g_rawov_pga_props);
    zero_node(&g_sub_rawov_nodes[2], node_vptr, g_rawov_opt_ptrs[2], 2, &g_rawov_lim28_props);
    zero_node(&g_sub_rawov_nodes[3], node_vptr, g_rawov_opt_ptrs[3], 2, &g_rawov_shd_props);
    zero_node(&g_sub_rawov_nodes[4], node_vptr, g_rawov_opt_ptrs[4], 2, &g_rawov_lga_props);
    zero_node(&g_sub_rawov_nodes[5], node_vptr, g_rawov_opt_ptrs[5], 2, &g_rawov_mxcm_props);
    zero_node(&g_sub_rawov_page, node_vptr, g_sub_rawov_ptrs, 6, &g_subpage_props);

    /* Sub-menu: 曝光补偿波轮（屏蔽物理波轮 + 长按按键+波轮调EV） */
    zero_node(&g_sub_ev_nodes[0], node_vptr, g_ev_opt_ptrs,      2,                  &g_p1_ev_props);
    zero_node(&g_sub_ev_nodes[1], node_vptr, g_ev_hold_opt_ptrs, A7R3_EV_HOLD_COUNT, &g_ev_hold_item_props);
    zero_node(&g_sub_ev_page, node_vptr, g_sub_ev_ptrs, 2, &g_subpage_props);

    /* Sub-menu 3: Focus Bracketing settings (1 sub-page, 6 items) */
    zero_node(&g_sub_fb_p1_nodes[0], node_vptr, NULL,              0,                   &g_fb_start_props);
    zero_node(&g_sub_fb_p1_nodes[1], node_vptr, g_fb_shots_ptrs,   A7R3_FB_SHOTS_COUNT, &g_fb_shots_props);
    zero_node(&g_sub_fb_p1_nodes[2], node_vptr, g_fb_step_ptrs,    A7R3_FB_STEP_COUNT,  &g_fb_step_props);
    zero_node(&g_sub_fb_p1_nodes[3], node_vptr, g_fb_dir_ptrs,     3,                   &g_fb_dir_props);
    zero_node(&g_sub_fb_p1_nodes[4], node_vptr, g_fb_grp_opt_ptrs, 2,                   &g_fb_grp_props);
    zero_node(&g_sub_fb_p1_nodes[5], node_vptr, g_fb_ret_opt_ptrs, 2,                   &g_fb_ret_props);
    zero_node(&g_sub_fb_pages[0], node_vptr, g_sub_fb_p1_ptrs, 6, &g_subpage_props);
    zero_node(&g_sub_fb_p2_nodes[0], node_vptr, g_fb_hud_opt_ptrs, 2,                        &g_fb_hud_props);
    zero_node(&g_sub_fb_p2_nodes[1], node_vptr, g_fb_keyopt_ptrs,     A7R3_FBVIEW_SHORTCUT_COUNT, &g_fb_key_props);
    zero_node(&g_sub_fb_p2_nodes[2], node_vptr, NULL,              0,                        &g_fb_open_props);
    zero_node(&g_sub_fb_pages[1], node_vptr, g_sub_fb_p2_ptrs,    3, &g_subpage_props);

    /* Sub-menu 5: Display calibration (3 sub-pages) */
    zero_node(&g_sub_dcal_p1_nodes[0], node_vptr, NULL,              0,                        &g_dcal_live_props);
    zero_node(&g_sub_dcal_p1_nodes[1], node_vptr, g_dcal_key_ptrs,   A7R3_DCAL_SHORTCUT_COUNT, &g_dcal_key_props);
    zero_node(&g_sub_dcal_p1_nodes[2], node_vptr, g_dcal_side_ptrs,  A7R3_DCAL_SIDE_COUNT,     &g_dcal_side_props);
    zero_node(&g_sub_dcal_p1_nodes[3], node_vptr, g_dcal_s1_opt_ptrs,2,                        &g_dcal_s1_props);
    zero_node(&g_sub_dcal_p1_nodes[4], node_vptr, g_dcal_opt_ptrs,   A7R3_DCAL_PRESET_COUNT,   &g_p3_dcal_props);
    zero_node(&g_sub_dcal_pages[0], node_vptr, g_sub_dcal_p1_ptrs, 5, &g_subpage_props);

    zero_node(&g_sub_dcal_p2_nodes[0], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_TEMP], A7R3_DCAL_SLIDER_STEPS, &g_dcal_temp_props);
    zero_node(&g_sub_dcal_p2_nodes[1], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_TINT], A7R3_DCAL_SLIDER_STEPS, &g_dcal_tint_props);
    zero_node(&g_sub_dcal_p2_nodes[2], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_SAT],  A7R3_DCAL_SLIDER_STEPS, &g_dcal_sat_props);
    zero_node(&g_sub_dcal_p2_nodes[3], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_HUE],  A7R3_DCAL_SLIDER_STEPS, &g_dcal_hue_props);
    zero_node(&g_sub_dcal_pages[1], node_vptr, g_sub_dcal_p2_ptrs, 4, &g_subpage_props);

    zero_node(&g_sub_dcal_p3_nodes[0], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_RGAIN], A7R3_DCAL_SLIDER_STEPS, &g_dcal_rgain_props);
    zero_node(&g_sub_dcal_p3_nodes[1], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_GGAIN], A7R3_DCAL_SLIDER_STEPS, &g_dcal_ggain_props);
    zero_node(&g_sub_dcal_p3_nodes[2], node_vptr, g_dcal_lvl_opt_ptrs[A7R3_DCAL_PARAM_BGAIN], A7R3_DCAL_SLIDER_STEPS, &g_dcal_bgain_props);
    zero_node(&g_sub_dcal_p3_nodes[3], node_vptr, NULL,                                       0,                      &g_dcal_save_props);
    zero_node(&g_sub_dcal_p3_nodes[4], node_vptr, NULL,                                       0,                      &g_dcal_reset_props);
    zero_node(&g_sub_dcal_pages[2], node_vptr, g_sub_dcal_p3_ptrs, 5, &g_subpage_props);

    init_seq_opt_table(node_vptr, g_wb_wp_opt_recs, g_wb_wp_opt_props,
                       g_wb_wp_nodes, g_wb_wp_ptrs,
                       3, STR_SYN_WB_WP_BASE, STR_SYN_WB_WP_G);
    init_seq_opt_table(node_vptr, g_wb_clm_opt_recs, g_wb_clm_opt_props,
                       g_wb_clm_nodes, g_wb_clm_ptrs,
                       3, STR_SYN_WB_CLM_BASE, STR_SYN_WB_CLM_G);
    init_seq_opt_table(node_vptr, g_wb_zp_opt_recs, g_wb_zp_opt_props,
                       g_wb_zp_nodes, g_wb_zp_ptrs,
                       5, STR_SYN_WB_ZP_BASE, STR_SYN_WB_ZW_G);
    init_seq_opt_table(node_vptr, g_wb_gm_opt_recs, g_wb_gm_opt_props,
                       g_wb_gm_nodes, g_wb_gm_ptrs,
                       5, STR_SYN_WB_GM_BASE, STR_SYN_WB_ZM_G);
    init_seq_opt_table(node_vptr, g_wb_zc_opt_recs, g_wb_zc_opt_props,
                       g_wb_zc_nodes, g_wb_zc_ptrs,
                       5, STR_SYN_WB_ZP_BASE, STR_SYN_WB_ZC_G);
    init_seq_opt_table(node_vptr, g_wb_key_opt_recs, g_wb_key_opt_props,
                       g_wb_key_opt_nodes, g_wb_key_opt_ptrs,
                       A7R3_FBVIEW_SHORTCUT_COUNT, STR_SYN_LUTVIEW_KEY_BASE, STR_SYN_WB_KEY_G);

    /* Sub-menu: AWB增强 (4 sub-pages: 浮窗与核心 / 色温与采白 / AWB+与闪光 / SD预设) */
    zero_node(&g_sub_wb_p1_nodes[0], node_vptr, NULL,              0,                           &g_wb_open_props);
    zero_node(&g_sub_wb_p1_nodes[1], node_vptr, g_wb_key_opt_ptrs, A7R3_FBVIEW_SHORTCUT_COUNT,  &g_wb_key_props);
    zero_node(&g_sub_wb_p1_nodes[2], node_vptr, g_wb_take_opt_ptrs,2,                           &g_wb_take_props);
    zero_node(&g_sub_wb_p1_nodes[3], node_vptr, g_wb_mode_ptrs,    A7R3_WB_UI_MODE_CNT,         &g_wb_mode_props);
    zero_node(&g_sub_wb_p1_nodes[4], node_vptr, g_wb_lock_ptrs,    A7R3_WBL_COUNT,              &g_wb_lock_props);
    zero_node(&g_sub_wb_p1_nodes[5], node_vptr, g_wb_damp_ptrs,    A7R3_WB_DAMP_COUNT,          &g_wb_damp_props);
    zero_node(&g_sub_wb_pages[0],    node_vptr, g_sub_wb_p1_ptrs,  6, &g_subpage_props);

    zero_node(&g_sub_wb_p2_nodes[0], node_vptr, g_wb_samp_opt_ptrs,2,                   &g_wb_sample_props);
    zero_node(&g_sub_wb_p2_nodes[1], node_vptr, g_wb_box_ptrs,     A7R3_WB_UI_BOX_CNT,  &g_wb_box_props);
    zero_node(&g_sub_wb_p2_nodes[2], node_vptr, NULL,              0,                   &g_wb_ref_props);
    zero_node(&g_sub_wb_p2_nodes[3], node_vptr, g_wb_k_ptrs,       A7R3_WB_UI_K_CNT,    &g_wb_k_props);
    zero_node(&g_sub_wb_p2_nodes[4], node_vptr, g_wb_tint_ptrs,    A7R3_WB_UI_TINT_CNT, &g_wb_tint_props);
    zero_node(&g_sub_wb_p2_nodes[5], node_vptr, g_wb_wp_ptrs,      3,                   &g_wb_wp_props);
    zero_node(&g_sub_wb_pages[1],    node_vptr, g_sub_wb_p2_ptrs,  6, &g_subpage_props);

    zero_node(&g_sub_wb_p3_nodes[0], node_vptr, g_wb_zp_ptrs,      5,                   &g_wb_zw_props);
    zero_node(&g_sub_wb_p3_nodes[1], node_vptr, g_wb_gm_ptrs,      5,                   &g_wb_zm_props);
    zero_node(&g_sub_wb_p3_nodes[2], node_vptr, g_wb_zc_ptrs,      5,                   &g_wb_zc_props);
    zero_node(&g_sub_wb_p3_nodes[3], node_vptr, g_wb_clm_ptrs,   3,                   &g_wb_clm_props);
    zero_node(&g_sub_wb_p3_nodes[4], node_vptr, g_wb_sr_ptrs,    A7R3_WB_UI_STRB_CNT, &g_wb_sr_props);
    zero_node(&g_sub_wb_p3_nodes[5], node_vptr, g_wb_sb_ptrs,    A7R3_WB_UI_STRB_CNT, &g_wb_sb_props);
    zero_node(&g_sub_wb_pages[2],    node_vptr, g_sub_wb_p3_ptrs, 6, &g_subpage_props);

    zero_node(&g_sub_wb_p4_nodes[0], node_vptr, NULL,            0,                   &g_wb_save_props);
    zero_node(&g_sub_wb_p4_nodes[1], node_vptr, NULL,            0,                   &g_wb_load_props);
    zero_node(&g_sub_wb_pages[3],    node_vptr, g_sub_wb_p4_ptrs, 2, &g_subpage_props);

    zero_node(&g_sub_dcal_p4_nodes[0], node_vptr, NULL, 0, &g_dcal_open_tone_props);
    zero_node(&g_sub_dcal_p4_nodes[1], node_vptr, NULL, 0, &g_dcal_open_basic_props);
    zero_node(&g_sub_dcal_pages[3], node_vptr, g_sub_dcal_p4_ptrs, 2, &g_subpage_props);

    zero_node(&g_page_nodes[0], node_vptr, g_p1_ptrs, 6, &g_page1_props);
    zero_node(&g_page_nodes[1], node_vptr, g_p2_ptrs, 4, &g_page2_props);
    zero_node(&g_page_nodes[2], node_vptr, g_p3_ptrs, 5, &g_page3_props);
    zero_node(&g_page_nodes[3], node_vptr, g_p4_ptrs, 6, &g_page4_props);
    zero_node(&g_page_nodes[4], node_vptr, g_p5_ptrs, 3, &g_page5_props);

    zero_node(&g_tab7_node, node_vptr, g_tab7_page_ptrs, 5, &g_tab7_props);
}

/* =========================================================================
 * Hook 1: TextSprite::SetString(res_id) -> resolve synthetic UTF-8 strings
 * ========================================================================= */

static unsigned append_cstr(char *dst, unsigned pos, unsigned cap, const char *s)
{
    while (*s && pos + 1u < cap)
        dst[pos++] = *s++;
    dst[pos] = '\0';
    return pos;
}

static unsigned append_i32_tab7(char *dst, unsigned pos, unsigned cap, int32_t v, int force_plus)
{
    char tmp[12];
    unsigned n = 0u;
    uint32_t u;
    if (v < 0) {
        if (pos + 1u < cap) dst[pos++] = '-';
        u = (uint32_t)(0u - (uint32_t)v);
    } else {
        if (force_plus && pos + 1u < cap) dst[pos++] = '+';
        u = (uint32_t)v;
    }
    if (u == 0u) {
        if (pos + 1u < cap) dst[pos++] = '0';
        dst[pos] = '\0';
        return pos;
    }
    while (u > 0u) {
        uint32_t q = (uint32_t)(((uint64_t)u * 0xCCCCCCCDULL) >> 35);
        uint32_t r = u - q * 10u;
        tmp[n++] = (char)('0' + r);
        u = q;
    }
    while (n > 0u && pos + 1u < cap)
        dst[pos++] = tmp[--n];
    dst[pos] = '\0';
    return pos;
}

static void format_scan_strings(int cnt)
{
    unsigned ucnt = (cnt < 0) ? 0u : (unsigned)cnt;
    enum a7r3_msg_id row_id = (ucnt == 1u) ? MSG_SFX_SCAN_ROW_ONE : MSG_SFX_SCAN_ROW_OTHER;
    a7r3_tr_fmt_u(g_scan_row_msg, (unsigned)sizeof(g_scan_row_msg), row_id, ucnt);
    if (cnt > 0) {
        enum a7r3_msg_id pop_id = (ucnt == 1u) ? MSG_SFX_SCAN_POPUP_ONE : MSG_SFX_SCAN_POPUP_OTHER;
        a7r3_tr_fmt_u(g_scan_popup_msg, (unsigned)sizeof(g_scan_popup_msg), pop_id, ucnt);
    } else {
        append_cstr(g_scan_popup_msg, 0u, (unsigned)sizeof(g_scan_popup_msg),
                    a7r3_tr(MSG_T7_001));
    }
}

static void format_lut_scan_strings(int cnt)
{
    unsigned ucnt = (cnt <= 0) ? 0u : (unsigned)cnt;
    enum a7r3_msg_id row_id;
    if (!a7r3_lut_is_ready()) {
        append_cstr(g_lut_scan_row_msg, 0u, (unsigned)sizeof(g_lut_scan_row_msg),
                    a7r3_tr(MSG_T7_002));
        append_cstr(g_lut_scan_popup_msg, 0u, (unsigned)sizeof(g_lut_scan_popup_msg),
                    a7r3_tr(MSG_T7_003));
        return;
    }
    row_id = (ucnt == 1u) ? MSG_LUT_SCAN_ROW_ONE : MSG_LUT_SCAN_ROW_OTHER;
    a7r3_tr_fmt_u(g_lut_scan_row_msg, (unsigned)sizeof(g_lut_scan_row_msg), row_id, ucnt);
    if (cnt > 0) {
        enum a7r3_msg_id pop_id = (ucnt == 1u) ? MSG_LUT_SCAN_POPUP_ONE : MSG_LUT_SCAN_POPUP_OTHER;
        a7r3_tr_fmt_u(g_lut_scan_popup_msg, (unsigned)sizeof(g_lut_scan_popup_msg), pop_id, ucnt);
    } else {
        append_cstr(g_lut_scan_popup_msg, 0u, (unsigned)sizeof(g_lut_scan_popup_msg),
                    a7r3_tr(MSG_T7_004));
    }
}
static int any_popup_open(void)
{
    if (g_scan_popup_opening)
        return 1;
    if (g_last_popup &&
        a7r3_pm_readable(g_last_popup, 0x6312u) &&
        *((const uint8_t *)g_last_popup + 0x630eu) == 1u)
        return 1;
    if (g_last_mlt &&
        a7r3_pm_readable(g_last_mlt, VU2_POPUP_OPEN_FLAG_OFF + 4u) &&
        *((const uint8_t *)g_last_mlt + VU2_POPUP_OPEN_FLAG_OFF) == 1u)
        return 1;
    return 0;
}

static const char *rawov_guide(const char *text)
{
    if (!a7r3_raw_overrides_has_kmod())
        return A7R3_TR("未加载 a7r3_fl4.ko 内核模块，当前不可用", "Not available: a7r3_fl4.ko is not loaded");
    if (!a7r3_raw_overrides_is_ready())
        return A7R3_TR("固件或内存校验未通过，当前不可用；可用「恢复全部默认设置」恢复原厂处理",
                       "Safety check failed. Reset All Defaults restores stock");
    if (a7r3_raw_overrides_was_refused())
        return A7R3_TR("上次切换未通过安全检查，请以当前显示的开关状态为准",
                       "The last change was refused. The settings shown are the real ones");
    return text;
}

static const char *lookup_synthetic_utf8(unsigned res_id)
{
    static const char *const lut_str_labels[20] = {
        "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%",
        "110%", "120%", "130%", "140%", "150%", "160%", "170%", "180%", "190%", "200%"
    };
    static const char *const lut_lvl_labels[7] = {
        "-6", "-4", "-2", "0", "+2", "+4", "+6"
    };
    static const char *const lut_fade_labels[10] = {
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9"
    };
    static const struct a7r3_i18n_text_ref wifi5g_mode_labels[A7R3_WIFI5G_MODE_COUNT] = {
        { NULL, (uint16_t)MSG_COMMON_OFF },
        { NULL, (uint16_t)MSG_T7_005 },
        { NULL, (uint16_t)MSG_T7_006 },
        { NULL, (uint16_t)MSG_T7_007 },
        { NULL, (uint16_t)MSG_T7_008 },
        { NULL, (uint16_t)MSG_T7_009 }
    };
    static const struct a7r3_i18n_text_ref fb_shots_labels[A7R3_FB_SHOTS_COUNT] = {
        { NULL, (uint16_t)MSG_T7_010 },
        { NULL, (uint16_t)MSG_T7_011 },
        { NULL, (uint16_t)MSG_T7_012 },
        { NULL, (uint16_t)MSG_T7_013 },
        { NULL, (uint16_t)MSG_T7_014 },
        { NULL, (uint16_t)MSG_T7_015 },
        { NULL, (uint16_t)MSG_T7_016 },
        { NULL, (uint16_t)MSG_T7_017 },
        { NULL, (uint16_t)MSG_T7_018 }
    };
    static const struct a7r3_i18n_text_ref fb_step_labels[A7R3_FB_STEP_COUNT] = {
        { NULL, (uint16_t)MSG_T7_019 },
        { NULL, (uint16_t)MSG_T7_020 },
        { NULL, (uint16_t)MSG_T7_021 },
        { NULL, (uint16_t)MSG_T7_022 },
        { NULL, (uint16_t)MSG_T7_023 },
        { NULL, (uint16_t)MSG_T7_024 },
        { NULL, (uint16_t)MSG_T7_025 },
        { NULL, (uint16_t)MSG_T7_026 },
        { NULL, (uint16_t)MSG_T7_027 },
        { NULL, (uint16_t)MSG_T7_028 }
    };
    static const struct a7r3_i18n_text_ref vid_os_labels[A7R3_VID_OS_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_T7_029 },
        { NULL, (uint16_t)MSG_T7_030 },
        { NULL, (uint16_t)MSG_T7_031 }
    };
    static const struct a7r3_i18n_text_ref vid_gop_labels[A7R3_VID_GOP_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_T7_032 },
        { NULL, (uint16_t)MSG_T7_033 },
        { NULL, (uint16_t)MSG_T7_034 }
    };
    static const struct a7r3_i18n_text_ref vid_codec_labels[A7R3_VID_CODEC_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_T7_035 },
        { "H.265 (4K 60M)", (uint16_t)A7R3_MSG_COUNT }
    };
    static const struct a7r3_i18n_text_ref vid_tier_labels[A7R3_VID_TIER_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_T7_036 },
        { NULL, (uint16_t)MSG_T7_037 }
    };
    static const struct a7r3_i18n_text_ref vid_nr_labels[A7R3_VID_NR_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_T7_032 },
        { NULL, (uint16_t)MSG_T7_038 },
        { NULL, (uint16_t)MSG_T7_039 }
    };
    static const struct a7r3_i18n_text_ref vid_dcv_labels[A7R3_VID_DCV_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_COMMON_OFF },
        { NULL, (uint16_t)MSG_T7_040 }
    };
    static const struct a7r3_i18n_text_ref vid_chroma_labels[A7R3_VID_CHROMA_OPT_COUNT] = {
        { NULL, (uint16_t)MSG_T7_041 },
        { "4:2:2 8-bit", (uint16_t)A7R3_MSG_COUNT },
        { NULL, (uint16_t)MSG_T7_042 }
    };
    static const struct a7r3_i18n_text_ref dcal_opt_labels[A7R3_DCAL_PRESET_COUNT] = {
        { NULL, (uint16_t)MSG_T7_043 },
        { NULL, (uint16_t)MSG_T7_044 },
        { NULL, (uint16_t)MSG_T7_045 },
        { NULL, (uint16_t)MSG_T7_046 },
        { NULL, (uint16_t)MSG_T7_047 },
        { NULL, (uint16_t)MSG_T7_048 },
        { "天文红屏", (uint16_t)A7R3_MSG_COUNT }
    };
    static const char *const dcal_lvl_labels[A7R3_DCAL_SLIDER_STEPS] = {
        "-30", "-27", "-24", "-21", "-18", "-15", "-12", "-9", "-6", "-3",
        "0",
        "+3", "+6", "+9", "+12", "+15", "+18", "+21", "+24", "+27", "+30"
    };
    static const struct a7r3_i18n_text_ref lutview_key_labels[A7R3_LUTVIEW_SHORTCUT_COUNT] = {
        { NULL, (uint16_t)MSG_COMMON_OFF },
        { NULL, (uint16_t)MSG_T7_049 },
        { NULL, (uint16_t)MSG_T7_050 },
        { NULL, (uint16_t)MSG_T7_051 },
        { NULL, (uint16_t)MSG_T7_052 },
        { NULL, (uint16_t)MSG_T7_053 },
        { NULL, (uint16_t)MSG_T7_054 }
    };
    static const struct a7r3_i18n_text_ref lutview_side_labels[A7R3_LUTVIEW_SIDE_COUNT] = {
        { NULL, (uint16_t)MSG_T7_055 },
        { NULL, (uint16_t)MSG_T7_056 }
    };
    static const struct a7r3_i18n_text_ref lexp_preset_labels[A7R3_LEXP_PRESET_COUNT] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { NULL, (uint16_t)MSG_T7_058 },
        { NULL, (uint16_t)MSG_T7_059 },
        { NULL, (uint16_t)MSG_T7_060 }
    };
    static const struct a7r3_i18n_text_ref lut_mode_labels[A7R3_LUT_MODE_COUNT] = {
        { NULL, (uint16_t)MSG_T7_061 },
        { NULL, (uint16_t)MSG_T7_062 },
        { NULL, (uint16_t)MSG_T7_063 },
        { NULL, (uint16_t)MSG_T7_064 }
    };
    static const struct a7r3_i18n_text_ref ev_hold_labels[A7R3_EV_HOLD_COUNT] = {
        { NULL, (uint16_t)MSG_COMMON_OFF },
        { NULL, (uint16_t)MSG_T7_049 },
        { NULL, (uint16_t)MSG_T7_050 },
        { NULL, (uint16_t)MSG_T7_051 },
        { NULL, (uint16_t)MSG_T7_052 },
        { NULL, (uint16_t)MSG_T7_053 },
        { NULL, (uint16_t)MSG_T7_054 },
        { NULL, (uint16_t)MSG_T7_065 },
        { NULL, (uint16_t)MSG_T7_066 }
    };
    static const struct a7r3_i18n_text_ref dexp_en_labels[2] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { NULL, (uint16_t)MSG_T7_067 }
    };
    static const struct a7r3_i18n_text_ref wb_mode_labels[A7R3_WB_UI_MODE_CNT] = {
        { NULL, (uint16_t)MSG_T7_068 },
        { NULL, (uint16_t)MSG_T7_069 },
        { NULL, (uint16_t)MSG_T7_070 },
        { NULL, (uint16_t)MSG_T7_071 },
        { NULL, (uint16_t)MSG_T7_072 }
    };
    static const struct a7r3_i18n_text_ref wb_lock_labels[A7R3_WBL_COUNT] = {
        { NULL, (uint16_t)MSG_COMMON_OFF },
        { NULL, (uint16_t)MSG_T7_073 },
        { NULL, (uint16_t)MSG_T7_074 },
        { NULL, (uint16_t)MSG_T7_075 },
        { NULL, (uint16_t)MSG_T7_076 }
    };
    static const struct a7r3_i18n_text_ref wb_damp_labels[A7R3_WB_DAMP_COUNT] = {
        { NULL, (uint16_t)MSG_T7_032 },
        { NULL, (uint16_t)MSG_T7_077 },
        { NULL, (uint16_t)MSG_T7_078 },
        { NULL, (uint16_t)MSG_T7_079 },
        { NULL, (uint16_t)MSG_T7_080 }
    };
    static const struct a7r3_i18n_text_ref wb_box_labels[A7R3_WB_UI_BOX_CNT] = {
        { NULL, (uint16_t)MSG_T7_081 },
        { NULL, (uint16_t)MSG_T7_082 },
        { NULL, (uint16_t)MSG_T7_083 },
        { NULL, (uint16_t)MSG_T7_084 },
        { NULL, (uint16_t)MSG_T7_085 }
    };
    static const char *const wb_k_labels[A7R3_WB_UI_K_CNT] = {
        "1500K", "2000K", "2500K", "3200K", "4000K",
        "5500K", "6500K", "8000K", "10000K", "12500K", "15000K"
    };
    static const char *const wb_tint_labels[A7R3_WB_UI_TINT_CNT] = {
        "G10", "G6", "G3", "0", "M3", "M6", "M10"
    };
    static const char *const wb_strb_labels[A7R3_WB_UI_STRB_CNT] = {
        "-30%", "-20%", "-10%", "0%", "+10%", "+20%", "+30%"
    };
    static const struct a7r3_i18n_text_ref dexp_blend_labels[A7R3_DEXP_BLEND_COUNT] = {
        { NULL, (uint16_t)MSG_T7_086 },
        { NULL, (uint16_t)MSG_T7_087 },
        { NULL, (uint16_t)MSG_T7_088 },
        { NULL, (uint16_t)MSG_T7_089 },
        { NULL, (uint16_t)MSG_T7_090 }
    };
    static const struct a7r3_i18n_text_ref dexp_ghost_labels[A7R3_DEXP_GHOST_COUNT] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { "25%", (uint16_t)A7R3_MSG_COUNT },
        { "40%", (uint16_t)A7R3_MSG_COUNT },
        { "55%", (uint16_t)A7R3_MSG_COUNT }
    };
    static const struct a7r3_i18n_text_ref dexp_qual_labels[A7R3_DEXP_QUAL_COUNT] = {
        { NULL, (uint16_t)MSG_T7_091 },
        { NULL, (uint16_t)MSG_T7_092 },
        { NULL, (uint16_t)MSG_T7_093 }
    };
    static const struct a7r3_i18n_text_ref dexp_hk_labels[A7R3_DEXP_HKEY_COUNT] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { "C1", (uint16_t)A7R3_MSG_COUNT },
        { "C2", (uint16_t)A7R3_MSG_COUNT },
        { "C3", (uint16_t)A7R3_MSG_COUNT },
        { NULL, (uint16_t)MSG_T7_094 },
        { "AEL", (uint16_t)A7R3_MSG_COUNT }
    };
    static const char *const vtrig_mode_labels[A7R3_VTRIG_MODE_COUNT] = {
        "关", "雷电 / 烟花", "运动物体 (beta)"
    };
    static const char *const vtrig_mode_labels_en[A7R3_VTRIG_MODE_COUNT] = {
        "Off", "Lightning / Fireworks", "Motion (beta)"
    };
    static const char *const vtrig_sens_labels[A7R3_VTRIG_SENS_COUNT] = {
        "低敏 (抗误触)", "中敏 (推荐)", "高敏 (微弱变化)"
    };
    static const char *const vtrig_sens_labels_en[A7R3_VTRIG_SENS_COUNT] = {
        "Low (Anti-false)", "Medium (Rec.)", "High (Subtle)"
    };
    static const char *const vtrig_zone_labels[A7R3_VTRIG_ZONE_COUNT] = {
        "全屏检测", "中心 50% (抗边缘误触)"
    };
    static const char *const vtrig_zone_labels_en[A7R3_VTRIG_ZONE_COUNT] = {
        "Full Frame", "Center 50% (Edge-safe)"
    };

    if (res_id >= STR_SYN_SFX_ITEM_BASE &&
        res_id < STR_SYN_SFX_ITEM_BASE + A7R3_SFX_MAX_TOTAL) {
        int idx = (int)(res_id - STR_SYN_SFX_ITEM_BASE);
        return a7r3_shutter_sfx_name(idx);
    }
    if (res_id >= STR_SYN_LUT_ITEM_BASE &&
        res_id < STR_SYN_LUT_ITEM_BASE + A7R3_LUT_MAX_TOTAL) {
        int idx = (int)(res_id - STR_SYN_LUT_ITEM_BASE);
        if (idx >= a7r3_lut_count())
            return a7r3_tr(MSG_T7_095);
        return a7r3_lut_get_name(idx);
    }
    if (res_id >= STR_SYN_LUT_PACK_BASE &&
        res_id < STR_SYN_LUT_PACK_BASE + A7R3_LUT_MAX_PACKS) {
        int idx = (int)(res_id - STR_SYN_LUT_PACK_BASE);
        return a7r3_lut_pack_name(idx);
    }
    if (res_id >= STR_SYN_LUT_STR_BASE && res_id < STR_SYN_LUT_STR_BASE + 20u)
        return lut_str_labels[res_id - STR_SYN_LUT_STR_BASE];
    if (res_id >= STR_SYN_LUT_LVL_BASE && res_id < STR_SYN_LUT_LVL_BASE + 7u)
        return lut_lvl_labels[res_id - STR_SYN_LUT_LVL_BASE];
    if (res_id >= STR_SYN_LUT_FADE_BASE && res_id < STR_SYN_LUT_FADE_BASE + 10u)
        return lut_fade_labels[res_id - STR_SYN_LUT_FADE_BASE];
    if (res_id >= STR_SYN_WIFI5G_OPT_BASE &&
        res_id < STR_SYN_WIFI5G_OPT_BASE + (unsigned)A7R3_WIFI5G_MODE_COUNT)
        return a7r3_i18n_text_ref_get(&wifi5g_mode_labels[res_id - STR_SYN_WIFI5G_OPT_BASE]);
    if (res_id >= STR_SYN_FB_SHOTS_BASE &&
        res_id < STR_SYN_FB_SHOTS_BASE + (unsigned)A7R3_FB_SHOTS_COUNT)
        return a7r3_i18n_text_ref_get(&fb_shots_labels[res_id - STR_SYN_FB_SHOTS_BASE]);
    if (res_id >= STR_SYN_FB_STEP_BASE &&
        res_id < STR_SYN_FB_STEP_BASE + (unsigned)A7R3_FB_STEP_COUNT)
        return a7r3_i18n_text_ref_get(&fb_step_labels[res_id - STR_SYN_FB_STEP_BASE]);
    if (res_id >= STR_SYN_VID_OS_BASE &&
        res_id < STR_SYN_VID_OS_BASE + (unsigned)A7R3_VID_OS_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_os_labels[res_id - STR_SYN_VID_OS_BASE]);
    if (res_id >= STR_SYN_VID_GOP_BASE &&
        res_id < STR_SYN_VID_GOP_BASE + (unsigned)A7R3_VID_GOP_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_gop_labels[res_id - STR_SYN_VID_GOP_BASE]);
    if (res_id >= STR_SYN_VID_TIER_BASE &&
        res_id < STR_SYN_VID_TIER_BASE + (unsigned)A7R3_VID_TIER_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_tier_labels[res_id - STR_SYN_VID_TIER_BASE]);
    if (res_id >= STR_SYN_VID_CODEC_BASE &&
        res_id < STR_SYN_VID_CODEC_BASE + (unsigned)A7R3_VID_CODEC_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_codec_labels[res_id - STR_SYN_VID_CODEC_BASE]);
    if (res_id >= STR_SYN_DCAL_OPT_BASE &&
        res_id < STR_SYN_DCAL_OPT_BASE + (unsigned)A7R3_DCAL_PRESET_COUNT) {
        if (res_id == STR_SYN_DCAL_OPT_BASE + (unsigned)A7R3_DCAL_PRESET_RED)
            return A7R3_TR("天文红屏", "Astro Red");
        return a7r3_i18n_text_ref_get(&dcal_opt_labels[res_id - STR_SYN_DCAL_OPT_BASE]);
    }
    if (res_id >= STR_SYN_DCAL_LVL_BASE &&
        res_id < STR_SYN_DCAL_LVL_BASE + (unsigned)A7R3_DCAL_SLIDER_STEPS)
        return dcal_lvl_labels[res_id - STR_SYN_DCAL_LVL_BASE];
    if (res_id >= STR_SYN_LUTVIEW_KEY_BASE &&
        res_id < STR_SYN_LUTVIEW_KEY_BASE + (unsigned)A7R3_LUTVIEW_SHORTCUT_COUNT)
        return a7r3_i18n_text_ref_get(&lutview_key_labels[res_id - STR_SYN_LUTVIEW_KEY_BASE]);
    if (res_id >= STR_SYN_LUTVIEW_SIDE_BASE &&
        res_id < STR_SYN_LUTVIEW_SIDE_BASE + (unsigned)A7R3_LUTVIEW_SIDE_COUNT)
        return a7r3_i18n_text_ref_get(&lutview_side_labels[res_id - STR_SYN_LUTVIEW_SIDE_BASE]);
    if (res_id >= STR_SYN_LEXP_OPT_BASE &&
        res_id < STR_SYN_LEXP_OPT_BASE + (unsigned)A7R3_LEXP_PRESET_COUNT)
        return a7r3_i18n_text_ref_get(&lexp_preset_labels[res_id - STR_SYN_LEXP_OPT_BASE]);
    if (res_id >= STR_SYN_LUT_MODE_BASE &&
        res_id < STR_SYN_LUT_MODE_BASE + (unsigned)A7R3_LUT_MODE_COUNT)
        return a7r3_i18n_text_ref_get(&lut_mode_labels[res_id - STR_SYN_LUT_MODE_BASE]);
    if (res_id >= STR_SYN_VID_NR_BASE &&
        res_id < STR_SYN_VID_NR_BASE + (unsigned)A7R3_VID_NR_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_nr_labels[res_id - STR_SYN_VID_NR_BASE]);
    if (res_id >= STR_SYN_VID_DCV_BASE &&
        res_id < STR_SYN_VID_DCV_BASE + (unsigned)A7R3_VID_DCV_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_dcv_labels[res_id - STR_SYN_VID_DCV_BASE]);
    if (res_id >= STR_SYN_VID_CHROMA_BASE &&
        res_id < STR_SYN_VID_CHROMA_BASE + (unsigned)A7R3_VID_CHROMA_OPT_COUNT)
        return a7r3_i18n_text_ref_get(&vid_chroma_labels[res_id - STR_SYN_VID_CHROMA_BASE]);
    if (res_id >= STR_SYN_DEXP_EN_BASE && res_id < STR_SYN_DEXP_EN_BASE + 2u)
        return a7r3_i18n_text_ref_get(&dexp_en_labels[res_id - STR_SYN_DEXP_EN_BASE]);
    if (res_id >= STR_SYN_DEXP_BLEND_BASE &&
        res_id < STR_SYN_DEXP_BLEND_BASE + (unsigned)A7R3_DEXP_BLEND_COUNT)
        return a7r3_i18n_text_ref_get(&dexp_blend_labels[res_id - STR_SYN_DEXP_BLEND_BASE]);
    if (res_id >= STR_SYN_DEXP_GHOST_BASE &&
        res_id < STR_SYN_DEXP_GHOST_BASE + (unsigned)A7R3_DEXP_GHOST_COUNT)
        return a7r3_i18n_text_ref_get(&dexp_ghost_labels[res_id - STR_SYN_DEXP_GHOST_BASE]);
    if (res_id >= STR_SYN_DEXP_QUAL_BASE &&
        res_id < STR_SYN_DEXP_QUAL_BASE + (unsigned)A7R3_DEXP_QUAL_COUNT)
        return a7r3_i18n_text_ref_get(&dexp_qual_labels[res_id - STR_SYN_DEXP_QUAL_BASE]);
    if (res_id >= STR_SYN_DEXP_HK_BASE &&
        res_id < STR_SYN_DEXP_HK_BASE + (unsigned)A7R3_DEXP_HKEY_COUNT)
        return a7r3_i18n_text_ref_get(&dexp_hk_labels[res_id - STR_SYN_DEXP_HK_BASE]);
    if (res_id >= STR_SYN_WB_MODE_BASE &&
        res_id < STR_SYN_WB_MODE_BASE + (unsigned)A7R3_WB_UI_MODE_CNT)
        return a7r3_i18n_text_ref_get(&wb_mode_labels[res_id - STR_SYN_WB_MODE_BASE]);
    if (res_id >= STR_SYN_WB_LOCK_BASE &&
        res_id < STR_SYN_WB_LOCK_BASE + (unsigned)A7R3_WBL_COUNT)
        return a7r3_i18n_text_ref_get(&wb_lock_labels[res_id - STR_SYN_WB_LOCK_BASE]);
    if (res_id >= STR_SYN_WB_DAMP_BASE &&
        res_id < STR_SYN_WB_DAMP_BASE + (unsigned)A7R3_WB_DAMP_COUNT)
        return a7r3_i18n_text_ref_get(&wb_damp_labels[res_id - STR_SYN_WB_DAMP_BASE]);
    if (res_id >= STR_SYN_WB_BOX_BASE &&
        res_id < STR_SYN_WB_BOX_BASE + (unsigned)A7R3_WB_UI_BOX_CNT)
        return a7r3_i18n_text_ref_get(&wb_box_labels[res_id - STR_SYN_WB_BOX_BASE]);
    if (res_id >= STR_SYN_WB_K_BASE &&
        res_id < STR_SYN_WB_K_BASE + (unsigned)A7R3_WB_UI_K_CNT)
        return wb_k_labels[res_id - STR_SYN_WB_K_BASE];
    if (res_id >= STR_SYN_WB_TINT_BASE &&
        res_id < STR_SYN_WB_TINT_BASE + (unsigned)A7R3_WB_UI_TINT_CNT)
        return wb_tint_labels[res_id - STR_SYN_WB_TINT_BASE];
    if (res_id >= STR_SYN_WB_SR_BASE &&
        res_id < STR_SYN_WB_SR_BASE + (unsigned)A7R3_WB_UI_STRB_CNT)
        return wb_strb_labels[res_id - STR_SYN_WB_SR_BASE];
    if (res_id >= STR_SYN_WB_SB_BASE &&
        res_id < STR_SYN_WB_SB_BASE + (unsigned)A7R3_WB_UI_STRB_CNT)
        return wb_strb_labels[res_id - STR_SYN_WB_SB_BASE];
    if (res_id >= STR_SYN_WB_WP_BASE && res_id < STR_SYN_WB_WP_BASE + 3u) {
        static const struct a7r3_i18n_text_ref k_wp_l[3] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { "20%", (uint16_t)A7R3_MSG_COUNT },
        { "40%", (uint16_t)A7R3_MSG_COUNT }
    };
        return a7r3_i18n_text_ref_get(&k_wp_l[res_id - STR_SYN_WB_WP_BASE]);
    }
    if (res_id >= STR_SYN_WB_CLM_BASE && res_id < STR_SYN_WB_CLM_BASE + 3u) {
        static const struct a7r3_i18n_text_ref k_clm_l[3] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { NULL, (uint16_t)MSG_T7_096 },
        { NULL, (uint16_t)MSG_T7_097 }
    };
        return a7r3_i18n_text_ref_get(&k_clm_l[res_id - STR_SYN_WB_CLM_BASE]);
    }
    if (res_id >= STR_SYN_WB_ZP_BASE && res_id < STR_SYN_WB_ZP_BASE + 5u) {
        static const char *const k_zp_l[5] = { "-20%", "-10%", "0%", "+10%", "+20%" };
        return k_zp_l[res_id - STR_SYN_WB_ZP_BASE];
    }
    if (res_id >= STR_SYN_RAD_KEY_BASE && res_id < STR_SYN_RAD_KEY_BASE + 8u) {
        static const struct a7r3_i18n_text_ref k_rkey_l[8] = {
        { NULL, (uint16_t)MSG_T7_057 },
        { "Fn", (uint16_t)A7R3_MSG_COUNT },
        { "MENU", (uint16_t)A7R3_MSG_COUNT },
        { "C1", (uint16_t)A7R3_MSG_COUNT },
        { "C2", (uint16_t)A7R3_MSG_COUNT },
        { "C3", (uint16_t)A7R3_MSG_COUNT },
        { "C4", (uint16_t)A7R3_MSG_COUNT },
        { NULL, (uint16_t)MSG_T7_098 }
    };
        return a7r3_i18n_text_ref_get(&k_rkey_l[res_id - STR_SYN_RAD_KEY_BASE]);
    }
    if (res_id >= STR_SYN_RAD_TRIG_BASE && res_id < STR_SYN_RAD_TRIG_BASE + 2u) {
        static const struct a7r3_i18n_text_ref k_trig_l[2] = {
        { NULL, (uint16_t)MSG_T7_099 },
        { NULL, (uint16_t)MSG_T7_100 }
    };
        return a7r3_i18n_text_ref_get(&k_trig_l[res_id - STR_SYN_RAD_TRIG_BASE]);
    }
    if (res_id >= STR_SYN_WB_GM_BASE && res_id < STR_SYN_WB_GM_BASE + 5u) {
        static const char *const k_gm_l[5] = { "-8", "-4", "0", "+4", "+8" };
        return k_gm_l[res_id - STR_SYN_WB_GM_BASE];
    }
    if (res_id >= STR_SYN_VID_PRESET_BASE && res_id <= 0x7f0103ffu)
        return a7r3_video_mod_lookup_utf8(res_id);
    if (res_id >= STR_SYN_EV_HOLD_BASE &&
        res_id < STR_SYN_EV_HOLD_BASE + (unsigned)A7R3_EV_HOLD_COUNT)
        return a7r3_i18n_text_ref_get(&ev_hold_labels[res_id - STR_SYN_EV_HOLD_BASE]);
    if (res_id >= STR_SYN_LANG_OPT_BASE && res_id < STR_SYN_LANG_OPT_BASE + 2u)
        return a7r3_tr((res_id == STR_SYN_LANG_OPT_BASE) ? MSG_LANG_OPT_ZH : MSG_LANG_OPT_EN);
    if (res_id >= STR_SYN_VTRIG_MODE_BASE &&
        res_id < STR_SYN_VTRIG_MODE_BASE + (unsigned)A7R3_VTRIG_MODE_COUNT) {
        unsigned idx = res_id - STR_SYN_VTRIG_MODE_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN)
            ? vtrig_mode_labels_en[idx] : vtrig_mode_labels[idx];
    }
    if (res_id >= STR_SYN_VTRIG_SENS_BASE &&
        res_id < STR_SYN_VTRIG_SENS_BASE + (unsigned)A7R3_VTRIG_SENS_COUNT) {
        unsigned idx = res_id - STR_SYN_VTRIG_SENS_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN)
            ? vtrig_sens_labels_en[idx] : vtrig_sens_labels[idx];
    }
    if (res_id >= STR_SYN_VTRIG_ZONE_BASE &&
        res_id < STR_SYN_VTRIG_ZONE_BASE + (unsigned)A7R3_VTRIG_ZONE_COUNT) {
        unsigned idx = res_id - STR_SYN_VTRIG_ZONE_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN)
            ? vtrig_zone_labels_en[idx] : vtrig_zone_labels[idx];
    }
    if (res_id >= STR_SYN_ASTRO_LAT_BASE &&
        res_id < STR_SYN_ASTRO_LAT_BASE + (unsigned)A7R3_ASTRO_LAT_COUNT) {
        static const char *const astro_lat_labels[A7R3_ASTRO_LAT_COUNT] = {
            "60S", "55S", "50S", "45S", "40S", "35S", "30S", "25S", "20S", "15S", "10S", "5S",
            "0",
            "5N", "10N", "15N", "20N", "25N", "30N", "35N", "40N", "45N", "50N", "55N", "60N", "65N"
        };
        return astro_lat_labels[res_id - STR_SYN_ASTRO_LAT_BASE];
    }
    if (res_id >= STR_SYN_ASTRO_AZ_BASE &&
        res_id < STR_SYN_ASTRO_AZ_BASE + (unsigned)A7R3_ASTRO_AZ_COUNT) {
        static const char *const astro_az_zh[A7R3_ASTRO_AZ_COUNT] = {
            "北 N (0)",    "北东北 NNE (22)", "东北 NE (45)",  "东东北 ENE (67)",
            "东 E (90)",   "东东南 ESE (112)", "东南 SE (135)", "南东南 SSE (157)",
            "南 S (180)",  "南西南 SSW (202)", "西南 SW (225)", "西西南 WSW (247)",
            "西 W (270)",  "西西北 WNW (292)", "西北 NW (315)", "北西北 NNW (337)"
        };
        static const char *const astro_az_en[A7R3_ASTRO_AZ_COUNT] = {
            "N (0)",    "NNE (22)",  "NE (45)",  "ENE (67)",
            "E (90)",   "ESE (112)", "SE (135)", "SSE (157)",
            "S (180)",  "SSW (202)", "SW (225)", "WSW (247)",
            "W (270)",  "WNW (292)", "NW (315)", "NNW (337)"
        };
        unsigned idx = res_id - STR_SYN_ASTRO_AZ_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN) ? astro_az_en[idx] : astro_az_zh[idx];
    }
    if (res_id >= STR_SYN_ASTRO_FOCAL_BASE &&
        res_id < STR_SYN_ASTRO_FOCAL_BASE + (unsigned)A7R3_ASTRO_FOCAL_COUNT) {
        static const char *const astro_focal_zh[A7R3_ASTRO_FOCAL_COUNT] = {
            "自动 (E卡口镜头)", "14mm", "20mm", "24mm", "28mm",
            "35mm", "50mm", "85mm", "135mm", "200mm"
        };
        static const char *const astro_focal_en[A7R3_ASTRO_FOCAL_COUNT] = {
            "Auto (E-Mount)", "14mm", "20mm", "24mm", "28mm",
            "35mm", "50mm", "85mm", "135mm", "200mm"
        };
        unsigned idx = res_id - STR_SYN_ASTRO_FOCAL_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN) ? astro_focal_en[idx] : astro_focal_zh[idx];
    }
    if (res_id >= STR_SYN_ASTRO_STROKE_BASE &&
        res_id < STR_SYN_ASTRO_STROKE_BASE + (unsigned)A7R3_ASTRO_STROKE_COUNT) {
        static const char *const astro_stroke_zh[A7R3_ASTRO_STROKE_COUNT] = {
            "居中起步 (即拍)", "全行程 (需2s自拍)"
        };
        static const char *const astro_stroke_en[A7R3_ASTRO_STROKE_COUNT] = {
            "Center (Instant)", "Full (2s Timer)"
        };
        unsigned idx = res_id - STR_SYN_ASTRO_STROKE_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN) ? astro_stroke_en[idx] : astro_stroke_zh[idx];
    }
    if (res_id >= STR_SYN_ASTRO_POL_BASE &&
        res_id < STR_SYN_ASTRO_POL_BASE + (unsigned)A7R3_ASTRO_POL_COUNT) {
        static const char *const astro_pol_zh[A7R3_ASTRO_POL_COUNT] = {
            "标准", "水平反向", "垂直反向", "双向反向", "水平/垂直互换"
        };
        static const char *const astro_pol_en[A7R3_ASTRO_POL_COUNT] = {
            "Standard", "Invert H", "Invert V", "Invert H+V", "Swap H/V"
        };
        unsigned idx = res_id - STR_SYN_ASTRO_POL_BASE;
        return (a7r3_i18n_get_lang() == A7R3_LANG_EN) ? astro_pol_en[idx] : astro_pol_zh[idx];
    }

    switch (res_id) {
    case STR_SYN_LANG_TITLE: return a7r3_tr(MSG_LANG_TITLE);
    case STR_SYN_LANG_GUIDE: return a7r3_tr(MSG_LANG_GUIDE);
    case STR_SYN_TAB_TITLE:   return a7r3_tr(MSG_T7_101);
    case STR_SYN_EV_SUB_T:    return a7r3_tr(MSG_T7_102);
    case STR_SYN_EV_SUB_G:    return a7r3_tr(MSG_T7_103);
    case STR_SYN_EV_SHIELD_T: return a7r3_tr(MSG_T7_104);
    case STR_SYN_EV_SHIELD_G: return a7r3_tr(MSG_T7_105);
    case STR_SYN_EV_HOLD_T:   return a7r3_tr(MSG_T7_106);
    case STR_SYN_EV_HOLD_G:
        if (!a7r3_ev_dial_is_ready())
            return a7r3_tr(MSG_T7_107);
        if (!a7r3_input_get_ev_dial_shield())
            return a7r3_tr(MSG_T7_108);
        return a7r3_tr(MSG_T7_109);
    case STR_SYN_DUAL_HUD_T:  return a7r3_tr(MSG_T7_110);
    case STR_SYN_DUAL_HUD_G:
        if (!a7r3_dual_hud_has_payload())
            return a7r3_tr(MSG_T7_111);
        return a7r3_dual_hud_has_v2()
            ? a7r3_tr(MSG_T7_112)
            : a7r3_tr(MSG_T7_113);
    case STR_SYN_PB_FOCUS_T:  return a7r3_tr(MSG_T7_114);
    case STR_SYN_PB_FOCUS_G:  return a7r3_tr(MSG_T7_115);
    case STR_SYN_PB_SMALL:    return a7r3_tr(MSG_T7_116);
    case STR_SYN_PB_LARGE:    return a7r3_tr(MSG_T7_117);
    case STR_SYN_TOUCH_T:     return a7r3_tr(MSG_T7_118);
    case STR_SYN_TOUCH_G:     return a7r3_tr(MSG_T7_119);
    case STR_SYN_SFX_EN_T:    return a7r3_tr(MSG_T7_120);
    case STR_SYN_SFX_EN_G:    return a7r3_tr(MSG_T7_121);
    case STR_SYN_SFX_MODE_OFF:   return a7r3_tr(MSG_COMMON_OFF);
    case STR_SYN_SFX_MODE_MECH:  return a7r3_tr(MSG_T7_122);
    case STR_SYN_SFX_MODE_ESHUT: return a7r3_tr(MSG_T7_123);
    case STR_SYN_SFX_MODE_BOTH:  return a7r3_tr(MSG_T7_124);
    case STR_SYN_SFX_VOL_T:   return a7r3_tr(MSG_T7_125);
    case STR_SYN_SFX_VOL_G:   return a7r3_tr(MSG_T7_126);
    case STR_SYN_SFX_PREV_T:  return a7r3_tr(MSG_T7_127);
    case STR_SYN_SFX_PREV_G:  return a7r3_tr(MSG_T7_128);
    case STR_SYN_SFX_SEL_T:   return a7r3_tr(MSG_T7_129);
    case STR_SYN_SFX_SEL_G:   return a7r3_tr(MSG_T7_130);
    case STR_SYN_SFX_SCAN_T:  return a7r3_tr(MSG_T7_131);
    case STR_SYN_SFX_SCAN_G:  return a7r3_tr(MSG_T7_132);
    case STR_SYN_SFX_SCAN_DONE: {
        int in_popup = any_popup_open();
        if (in_popup) {
            if (g_scan_popup_msg[0] == '\0')
                format_scan_strings(a7r3_shutter_sfx_sd_count());
            return g_scan_popup_msg;
        }
        format_scan_strings(a7r3_shutter_sfx_sd_count());
        return g_scan_row_msg;
    }
    case STR_SYN_SFX_SCAN_OK: return a7r3_tr(MSG_T7_133);
    case STR_SYN_LUT_SCAN_DONE: {
        int cnt = a7r3_lut_count() - 1;
        int in_popup = any_popup_open();
        format_lut_scan_strings(cnt);
        return in_popup ? g_lut_scan_popup_msg : g_lut_scan_row_msg;
    }
    case STR_SYN_LUT_SCAN_OK: return a7r3_tr(MSG_T7_133);
    case STR_SYN_LUT_SEL_T:   return a7r3_tr(MSG_T7_134);
    case STR_SYN_LUT_SEL_G:
        return a7r3_lut_is_ready()
            ? a7r3_tr(MSG_T7_135)
            : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_STR_T:   return a7r3_tr(MSG_T7_137);
    case STR_SYN_LUT_STR_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_138) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_CON_T:   return a7r3_tr(MSG_T7_139);
    case STR_SYN_LUT_CON_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_140) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_SAT_T:   return a7r3_tr(MSG_T7_141);
    case STR_SYN_LUT_SAT_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_142) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_FADE_T:  return a7r3_tr(MSG_T7_143);
    case STR_SYN_LUT_FADE_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_144) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_SCAN_T:  return a7r3_tr(MSG_T7_145);
    case STR_SYN_LUT_SCAN_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_146) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_HL_T:    return a7r3_tr(MSG_T7_147);
    case STR_SYN_LUT_HL_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_148) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_SH_T:    return a7r3_tr(MSG_T7_149);
    case STR_SYN_LUT_SH_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_150) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_PACK_T:  return a7r3_tr(MSG_T7_151);
    case STR_SYN_LUT_PACK_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_152) : a7r3_tr(MSG_T7_136);
    case STR_SYN_LUT_SUB_T:   return a7r3_tr(MSG_T7_153);
    case STR_SYN_LUT_SUB_G:
        return a7r3_lut_is_ready() ? a7r3_tr(MSG_T7_154) : a7r3_tr(MSG_T7_136);
    case STR_SYN_SFX_SUB_T:   return a7r3_tr(MSG_T7_155);
    case STR_SYN_SFX_SUB_G:   return a7r3_tr(MSG_T7_156);
    case STR_SYN_BULB14_T:    return a7r3_tr(MSG_T7_157);
    case STR_SYN_BULB14_G:
        return a7r3_bulb14_is_ready()
            ? a7r3_tr(MSG_T7_158)
            : a7r3_tr(MSG_T7_136);
    case STR_SYN_ASPECT43_T:  return a7r3_tr(MSG_T7_159);
    case STR_SYN_ASPECT43_G:
        return a7r3_aspect43_is_ready()
            ? a7r3_tr(MSG_T7_160)
            : a7r3_tr(MSG_T7_136);
    case STR_SYN_WIFI5G_T:    return a7r3_tr(MSG_WIFI5G_TITLE);
    case STR_SYN_WIFI5G_G:
        return a7r3_wifi5g_is_ready()
            ? a7r3_tr(MSG_T7_161)
            : a7r3_tr(MSG_T7_162);
    case STR_SYN_MASK_T:            return a7r3_tr(MSG_T7_163);
    case STR_SYN_MASK_G:            return a7r3_tr(MSG_T7_164);
    case STR_SYN_MASK_43:           return "4:3";
    case STR_SYN_MASK_11:           return "1:1";
    case STR_SYN_MASK_235:          return "2.35:1";
    case STR_SYN_MASK_STYLE_T:      return a7r3_tr(MSG_T7_165);
    case STR_SYN_MASK_STYLE_G:      return a7r3_tr(MSG_T7_166);
    case STR_SYN_MASK_STYLE_SEMI:   return a7r3_tr(MSG_T7_167);
    case STR_SYN_MASK_STYLE_SOLID:  return a7r3_tr(MSG_T7_168);
    case STR_SYN_MASK_STYLE_LINE:   return a7r3_tr(MSG_T7_169);
    case STR_SYN_RESET_T:     return a7r3_tr(MSG_T7_170);
    case STR_SYN_RESET_G:     return a7r3_tr(MSG_T7_171);
    case STR_SYN_VOL_LOW:     return a7r3_tr(MSG_T7_172);
    case STR_SYN_VOL_MID:     return a7r3_tr(MSG_T7_173);
    case STR_SYN_VOL_HIGH:    return a7r3_tr(MSG_T7_174);
    case STR_SYN_FB_SUB_T:    return a7r3_tr(MSG_T7_175);
    case STR_SYN_FB_SUB_G:    return a7r3_tr(MSG_T7_176);
    case STR_SYN_FB_START_T:
        return a7r3_focus_bracket_is_running() ? a7r3_tr(MSG_T7_177) : a7r3_tr(MSG_T7_178);
    case STR_SYN_FB_START_G:
        return a7r3_tr(MSG_T7_179);
    case STR_SYN_FB_SHOTS_T:  return a7r3_tr(MSG_T7_180);
    case STR_SYN_FB_SHOTS_G:  return a7r3_tr(MSG_T7_181);
    case STR_SYN_FB_STEP_T:   return a7r3_tr(MSG_T7_182);
    case STR_SYN_FB_STEP_G:   return a7r3_tr(MSG_T7_183);
    case STR_SYN_FB_DIR_T:    return a7r3_tr(MSG_T7_184);
    case STR_SYN_FB_DIR_G:    return a7r3_tr(MSG_T7_185);
    case STR_SYN_FB_DIR_FAR:  return a7r3_tr(MSG_T7_186);
    case STR_SYN_FB_DIR_NEAR: return a7r3_tr(MSG_T7_187);
    case STR_SYN_FB_DIR_AROUND: return a7r3_tr(MSG_T7_188);
    case STR_SYN_FB_RET_T:    return a7r3_tr(MSG_T7_189);
    case STR_SYN_FB_RET_G:    return a7r3_tr(MSG_T7_190);
    case STR_SYN_FB_GRP_T:    return a7r3_tr(MSG_T7_191);
    case STR_SYN_FB_GRP_G:    return a7r3_tr(MSG_T7_192);
    case STR_SYN_FB_HUD_T:    return a7r3_tr(MSG_T7_193);
    case STR_SYN_FB_HUD_G:    return a7r3_tr(MSG_T7_194);
    case STR_SYN_FB_KEY_T:    return a7r3_tr(MSG_T7_195);
    case STR_SYN_FB_KEY_G:    return a7r3_tr(MSG_T7_196);
    case STR_SYN_FB_OPEN_T:   return a7r3_tr(MSG_T7_197);
    case STR_SYN_FB_OPEN_G:   return a7r3_tr(MSG_T7_198);
    case STR_SYN_VID_SUB_T:   return a7r3_tr(MSG_T7_199);
    case STR_SYN_VID_SUB_G:
        return (a7r3_video_mod_is_ready() || a7r3_video_mod_nr_is_ready() ||
                a7r3_video_mod_dcv_is_ready() || a7r3_frame_mask_rec_frame_is_ready())
            ? a7r3_tr(MSG_T7_200)
            : a7r3_tr(MSG_T7_136);
    case STR_SYN_REC_FRAME_T: return a7r3_tr(MSG_T7_201);
    case STR_SYN_REC_FRAME_G:
        return a7r3_frame_mask_rec_frame_is_ready()
            ? a7r3_tr(MSG_T7_202)
            : a7r3_tr(MSG_T7_203);
    case STR_SYN_VID_CHROMA_T: return a7r3_tr(MSG_T7_204);
    case STR_SYN_VID_CHROMA_G:
        return a7r3_video_mod_is_ready()
            ? a7r3_tr(MSG_T7_205)
            : a7r3_tr(MSG_T7_136);
    case STR_SYN_VID_NR_T:    return a7r3_tr(MSG_T7_206);
    case STR_SYN_VID_NR_G:
        return a7r3_video_mod_nr_is_ready()
            ? a7r3_tr(MSG_T7_207)
            : a7r3_tr(MSG_T7_208);
    case STR_SYN_VID_DCV_T:   return a7r3_tr(MSG_T7_209);
    case STR_SYN_VID_DCV_G:
        return a7r3_video_mod_dcv_is_ready()
            ? a7r3_tr(MSG_T7_210)
            : a7r3_tr(MSG_T7_211);
    case STR_SYN_RLCD60_T:    return a7r3_tr(MSG_T7_212);
    case STR_SYN_RLCD60_G:
        return a7r3_rear_lcd60_is_ready()
            ? a7r3_tr(MSG_T7_213)
            : a7r3_tr(MSG_T7_214);
    case STR_SYN_PTP_RAW_T:   return a7r3_tr(MSG_T7_215);
    case STR_SYN_PTP_RAW_G:
        return a7r3_ptp_raw_is_ready()
            ? a7r3_tr(MSG_T7_216)
            : a7r3_tr(MSG_T7_217);
    case STR_SYN_LAEA5_T:     return A7R3_TR("LAEA5增强", "LAEA5 AF+");
    case STR_SYN_LAEA5_G:
        return a7r3_laea5_is_ready()
            ? A7R3_TR("LA-EA5螺丝刀A口镜头AF增强（开启后重装转接环生效）", "LA-EA5 screw-drive A-mount AF boost (re-mount adapter)")
            : A7R3_TR("LAEA5 模块未初始化，当前不可用", "LAEA5 module unavailable");
    case STR_SYN_PBIN_T:      return A7R3_TR("像素合并10MP", "Pixel Bin 10MP");
    case STR_SYN_PBIN_G:
        return a7r3_pixel_bin_is_ready()
            ? A7R3_TR("2x2相位居中像素合并RAW（42MP→10.5MP，默认关）", "2x2 phase-centered pixel-binned RAW (42->10.5MP)")
            : A7R3_TR("未匹配 MakeRawInfoArea 签名，当前不可用", "MakeRawInfoArea sig not matched");
    case STR_SYN_VER_T:        return A7R3_TR("版本 " A7R3_EXT_VERSION, "Version " A7R3_EXT_VERSION);
    case STR_SYN_VER_G:        return A7R3_TR("目标机身: " A7R3_EXT_TARGET " · 纯内存运行", "Target: " A7R3_EXT_TARGET " · Pure RAM");
    case STR_SYN_VER_VER_T:    return A7R3_TR("版本：" A7R3_EXT_VERSION, "Version: " A7R3_EXT_VERSION);
    case STR_SYN_VER_DATE_T:   return A7R3_TR("编译：" __DATE__ " " __TIME__, "Build: " __DATE__ " " __TIME__);
    case STR_SYN_VER_AUTHOR_T: return A7R3_TR("作者：" A7R3_EXT_AUTHOR, "Author: " A7R3_EXT_AUTHOR);
    case STR_SYN_VER_NOTE_T:   return A7R3_TR("说明：纯内存加载 · 断电即还原", "Pure RAM only · Lost on reboot");
    case STR_SYN_AFLIM_T:       return A7R3_TR("对焦区域限制", "Focus Area Limit");
    case STR_SYN_AFLIM_G:       return A7R3_TR("两列勾选页面（纯内存）", "Two-column checkbox page (RAM)");
    case STR_SYN_VER_LOADER_T: {
        static int s_state = -1; /* -1=uninit, 0=not installed, 1=tag in s_ver, 2=unknown */
        static char s_ver[20];
        static char s_out[64];
        if (s_state < 0) {
            int fd = a7r3_open("/etc/A7R3PRE.SO", A7R3_O_RDONLY, 0);
            if (fd < 0) {
                s_state = 0;
            } else {
                static const char key[] = "SDK_LDR_VER=";
                unsigned char win[512];
                unsigned carry = 0u;
                unsigned long total = 0ul;
                int found = 0;
                for (;;) {
                    long n = a7r3_read(fd, win + carry, sizeof(win) - carry);
                    if (n <= 0)
                        break;
                    total += (unsigned long)n;
                    unsigned len = carry + (unsigned)n;
                    if (!found && len >= 12u) {
                        for (unsigned i = 0u; i + 12u < len; i++) {
                            int match = 1;
                            for (unsigned k = 0u; k < 12u; k++) {
                                if (win[i + k] != (unsigned char)key[k]) { match = 0; break; }
                            }
                            if (match) {
                                unsigned o = 0u;
                                unsigned j = i + 12u;
                                while (j < len && o + 1u < sizeof(s_ver)) {
                                    unsigned char c = win[j++];
                                    if (c == '\n' || c == '\r' || c == '\0' || c < 0x20u || c > 0x7eu)
                                        break;
                                    s_ver[o++] = (char)c;
                                }
                                if (o > 0u) {
                                    s_ver[o] = '\0';
                                    found = 1;
                                    break;
                                }
                            }
                        }
                    }
                    carry = (len > 32u) ? 32u : len;
                    for (unsigned i = 0u; i < carry; i++)
                        win[i] = win[len - carry + i];
                }
                a7r3_close(fd);
                if (found) {
                    s_state = 1;
                } else if (total == 13776ul) {
                    s_ver[0] = 'v'; s_ver[1] = '1'; s_ver[2] = '.'; s_ver[3] = '0'; s_ver[4] = '\0';
                    s_state = 1;
                } else if (total == 13956ul) {
                    s_ver[0] = 'v'; s_ver[1] = '1'; s_ver[2] = '.'; s_ver[3] = '1'; s_ver[4] = '\0';
                    s_state = 1;
                } else {
                    s_state = 2;
                }
            }
        }
        if (s_state == 0)
            return A7R3_TR("固化注入器：未安装", "Loader: Not installed");
        if (s_state == 2)
            return A7R3_TR("固化注入器：未知版本", "Loader: Unknown");
        {
            const char *p = A7R3_TR("固化注入器：", "Loader: ");
            unsigned o = 0u;
            while (*p && o + 1u < sizeof(s_out)) s_out[o++] = *p++;
            for (unsigned i = 0u; s_ver[i] && o + 1u < sizeof(s_out); i++) s_out[o++] = s_ver[i];
            s_out[o] = '\0';
            return s_out;
        }
    }
    case STR_SYN_FTP_MENU_T:   return A7R3_TR("后台FTP与Wi-Fi", "BG FTP & Wi-Fi");
    case STR_SYN_FTP_MENU_G:   return A7R3_TR("查看Wi-Fi/IP/FTP状态并控制上传队列", "Wi-Fi/IP/FTP status, format filter & queue");
    case STR_SYN_FTP_SYNC_T:   return A7R3_TR("后台FTP上传", "BG FTP Upload");
    case STR_SYN_FTP_SYNC_G:
        return a7r3_ftp_sync_is_ready()
            ? A7R3_TR("2x128KB双缓冲边拍边传（开机水位线归零，仅传新拍）", "2x128KB double-buffer sync (new shots only on boot)")
            : A7R3_TR("未找到 libInfraFsys，当前不可用", "libInfraFsys not found; unavailable");
    case STR_SYN_FTP_SCAN_T:   return A7R3_TR("立即扫描FTP上传", "Scan & Upload Now");
    case STR_SYN_FTP_SCAN_G:   return A7R3_TR("忽略水位线并重新扫描上传未传文件", "Rescan and upload files not in FTP.DON");
    case STR_SYN_FTP_CLEAR_T:  return A7R3_TR("清空待传队列", "Clear Queue");
    case STR_SYN_FTP_CLEAR_G:  return A7R3_TR("跳过当前待上传队列中的文件，仅上传后续新拍照片", "Skip currently queued files; upload new shots only");
    case STR_SYN_FTP_SWIFI_T: {
        static char buf[64];
        const char *p = A7R3_TR("Wi-Fi: ", "Wi-Fi: ");
        const char *s = a7r3_ftp_sync_wifi_status_str();
        unsigned o = 0u;
        while (*p && o + 1u < sizeof(buf)) buf[o++] = *p++;
        while (*s && o + 1u < sizeof(buf)) buf[o++] = *s++;
        buf[o] = '\0';
        return buf;
    }
    case STR_SYN_FTP_SIP_T:    return a7r3_ftp_sync_local_ip_str();
    case STR_SYN_FTP_SFTP_T: {
        static char buf[80];
        const char *p = A7R3_TR("FTP: ", "FTP: ");
        const char *s = a7r3_ftp_sync_ftp_status_str();
        unsigned o = 0u;
        while (*p && o + 1u < sizeof(buf)) buf[o++] = *p++;
        while (*s && o + 1u < sizeof(buf)) buf[o++] = *s++;
        buf[o] = '\0';
        return buf;
    }
    case STR_SYN_FTP_SCFG_T:   return a7r3_ftp_sync_cfg_summary_str();
    case STR_SYN_FTP_MODE_T:   return A7R3_TR("上传格式", "Upload Format");
    case STR_SYN_FTP_MODE_G:   return A7R3_TR("支持双卡分存RAW+JPEG自动扫描上传", "Supports dual-card split RAW+JPEG sync");
    case STR_SYN_FTP_MODE_RAW: return A7R3_TR("仅RAW", "RAW Only");
    case STR_SYN_FTP_MODE_RJ:  return "RAW+JPEG";
    case STR_SYN_FTP_MODE_JPG: return A7R3_TR("仅JPEG", "JPEG Only");
    case STR_SYN_AED_MODEL_T:  return A7R3_TR("AED模型(RAM)", "AED Model(RAM)");
    case STR_SYN_AED_MODEL_G:  return A7R3_TR("纯RAM切换sa_aed.bin，重启恢复原厂", "Pure-RAM sa_aed.bin swap; reboot resets");
    case STR_SYN_AED_M_SCAN:   return A7R3_TR("扫描 SD 卡模型", "Scan SD Models");
    case STR_SYN_AED_M_FAC:    return A7R3_TR("原厂(人/猫狗)", "Factory(Human/Pet)");
    case STR_SYN_AED_M_DYN_BASE + 0u:
    case STR_SYN_AED_M_DYN_BASE + 1u:
    case STR_SYN_AED_M_DYN_BASE + 2u:
    case STR_SYN_AED_M_DYN_BASE + 3u:
    case STR_SYN_AED_M_DYN_BASE + 4u:
    case STR_SYN_AED_M_DYN_BASE + 5u:
    case STR_SYN_AED_M_DYN_BASE + 6u:
    case STR_SYN_AED_M_DYN_BASE + 7u:
    case STR_SYN_AED_M_DYN_BASE + 8u:
    case STR_SYN_AED_M_DYN_BASE + 9u:
    case STR_SYN_AED_M_DYN_BASE + 10u:
    case STR_SYN_AED_M_DYN_BASE + 11u:
        return a7r3_aed_switcher_get_label((int)(res_id - STR_SYN_AED_M_DYN_BASE) + 1);
    case STR_SYN_AED_BST_T:    return A7R3_TR("动物眼连拍增强", "Animal Eye Boost");
    case STR_SYN_AED_BST_G:
        return a7r3_aed_boost_is_ready()
            ? A7R3_TR("60Hz双尺度+滞回+2帧亮框，连拍不掉框", "60Hz 2-ROI + hysteresis + 2-frame lock (Pure RAM)")
            : A7R3_TR("动物眼连拍增强模块未初始化", "Animal Eye Boost module unavailable");
    case STR_SYN_DOF_SUB_T:   return A7R3_TR("光学景深 HUD", "Optical DoF HUD");
    case STR_SYN_DOF_SUB_G:
        return a7r3_dof_hud_is_ready()
            ? A7R3_TR("进入二级菜单自定义焦距/物距/景深/超焦距/标尺显示", "Customize live focal/dist/DoF/H/mag/bar HUD")
            : A7R3_TR("光学景深 HUD 模块未就绪", "Optical DoF HUD module unavailable");
    case STR_SYN_DOF_EN_T:    return A7R3_TR("显示开关", "Enable DoF HUD");
    case STR_SYN_DOF_EN_G:
        return a7r3_dof_hud_is_ready()
            ? A7R3_TR("纯只读实时显示实时光学与景深参数(零写入/零Hook)", "Read-only live optical & DoF HUD (zero-write)")
            : A7R3_TR("光学景深 HUD 模块未就绪", "Optical DoF HUD module unavailable");
    case STR_SYN_DOF_POS_T:   return A7R3_TR("景深 HUD 位置", "DoF HUD Position");
    case STR_SYN_DOF_POS_G:   return A7R3_TR("顶部避开视频音频表；底部避开PP OFF与CISO", "Top avoids audio/wave; bottom clears PP OFF & CISO");
    case STR_SYN_DOF_POS_TOP: return A7R3_TR("顶部安全带", "Top Safe Band");
    case STR_SYN_DOF_POS_BOT: return A7R3_TR("底部走廊", "Bottom Corridor");
    case STR_SYN_DOF_STY_T:   return A7R3_TR("景深 HUD 风格", "DoF HUD Style");
    case STR_SYN_DOF_STY_G:   return A7R3_TR("极简无底描边贴合原厂；半透胶囊适合强逆光", "Outline matches Sony OSD; pill boosts contrast");
    case STR_SYN_DOF_STY_OUT: return A7R3_TR("无底描边", "Outline Only");
    case STR_SYN_DOF_STY_PILL:return A7R3_TR("半透胶囊", "Dark Pill");
    case STR_SYN_DOF_FOC_T:   return A7R3_TR("景深项: 焦距", "DoF Item: Focal");
    case STR_SYN_DOF_FOC_G:   return A7R3_TR("显示当前变焦镜头精确焦距(如 50mm / S35)", "Show live lens focal length (e.g. 50mm / S35)");
    case STR_SYN_DOF_DST_T:   return A7R3_TR("景深项: 对焦距离", "DoF Item: Distance");
    case STR_SYN_DOF_DST_G:   return A7R3_TR("显示实时对焦距离 D (米 / 无穷远)", "Show real-time focus distance D (meters / INF)");
    case STR_SYN_DOF_RNG_T:   return A7R3_TR("景深项: 景深范围", "DoF Item: Sharp Range");
    case STR_SYN_DOF_RNG_G:   return A7R3_TR("显示近远清晰范围，达超焦距无穷远时亮绿", "Show near-far DoF; emerald highlight at INF");
    case STR_SYN_DOF_HYP_T:   return A7R3_TR("景深项: 超焦距 H", "DoF Item: Hyperfocal");
    case STR_SYN_DOF_HYP_G:   return A7R3_TR("显示当前光圈焦距的超焦距 H (风光估焦)", "Show hyperfocal distance H for current f & F");
    case STR_SYN_DOF_MAG_T:   return A7R3_TR("景深项: 放大倍率", "DoF Item: Magnification");
    case STR_SYN_DOF_MAG_G:   return A7R3_TR("显示微距/静物实时光学放大倍率 (如 1:3.2)", "Show live optical magnification (e.g. 1:3.2)");
    case STR_SYN_DOF_BAR_T:   return A7R3_TR("景深项: 景深标尺条", "DoF Item: Scale Bar");
    case STR_SYN_DOF_BAR_G:   return A7R3_TR("附加对数景深绿条、焦点白针与超焦距金标", "Attach logarithmic DoF bar + focus needle + H");
    case STR_SYN_RAWOV_SUB_T: return A7R3_TR("RAW 处理旁路", "RAW correction bypass");
    case STR_SYN_RAWOV_SUB_G:
        return rawov_guide(A7R3_TR("进入二级菜单逐项跳过机内 RAW 处理（天文摄影用，纯内存，默认关，关机恢复）",
                                   "On = the correction is skipped. Until power-off, never saved"));
    case STR_SYN_RAWOV_ALL_T: return A7R3_TR("全部 RAW 旁路 (天文)", "Bypass all RAW (astro)");
    case STR_SYN_RAWOV_ALL_G:
        return rawov_guide(A7R3_TR("一次旁路或恢复下列五项；切换后先让实时取景运行片刻再拍摄",
                                   "All five below. Let live view run for a moment, then shoot"));
    case STR_SYN_RAWOV_PGA_T: return A7R3_TR("133/128 增益旁路 (PGA)", "133/128 gain bypass (PGA)");
    case STR_SYN_RAWOV_PGA_G:
        return rawov_guide(A7R3_TR("跳过 RAW 的 133/128 数字增益；平场须在相同设置下拍摄",
                                   "On = no 133/128 gain. Flats need the same setting"));
    case STR_SYN_RAWOV_LIM28_T: return A7R3_TR("吃星滤镜旁路 (Lim28)", "Star eater bypass (Lim28)");
    case STR_SYN_RAWOV_LIM28_G:
        return rawov_guide(A7R3_TR("跳过抹除星点的空间钳位滤镜（热像素同样会保留）",
                                   "On = small stars are kept, and so are hot pixels"));
    case STR_SYN_RAWOV_SHD_T: return A7R3_TR("镜头阴影旁路 (SHD)", "Lens shading bypass (SHD)");
    case STR_SYN_RAWOV_SHD_G:
        return rawov_guide(A7R3_TR("跳过 RAW 镜头阴影校正；平场须在相同设置下拍摄",
                                   "On = no shading correction. Flats need the same setting"));
    case STR_SYN_RAWOV_LGA_T: return A7R3_TR("左右半幅增益旁路 (LGA)", "L/R half gain bypass (LGA)");
    case STR_SYN_RAWOV_LGA_G:
        return rawov_guide(A7R3_TR("跳过左右半幅增益校正；平场须在相同设置下拍摄",
                                   "On = no left/right correction. Flats need the same setting"));
    case STR_SYN_RAWOV_MXCM_T: return A7R3_TR("PDAF 串扰旁路 (MXCM)", "PDAF pixel bypass (MXCM)");
    case STR_SYN_RAWOV_MXCM_G:
        return rawov_guide(A7R3_TR("跳过相位对焦点旁绿色像素的串扰校正；平场须在相同设置下拍摄",
                                   "On = no correction next to PDAF pixels. Flats need the same"));
    case STR_SYN_VID_EN_T:     return a7r3_tr(MSG_T7_218);
    case STR_SYN_VID_EN_G:
        return a7r3_video_mod_is_ready()
            ? a7r3_tr(MSG_T7_219)
            : a7r3_tr(MSG_T7_136);
    case STR_SYN_VID_OS_T:    return a7r3_tr(MSG_T7_220);
    case STR_SYN_VID_OS_G:    return a7r3_tr(MSG_T7_221);
    case STR_SYN_VID_GOP_T:   return a7r3_tr(MSG_T7_222);
    case STR_SYN_VID_GOP_G:   return a7r3_tr(MSG_T7_223);
    case STR_SYN_VID_TIER_T:  return a7r3_tr(MSG_T7_224);
    case STR_SYN_VID_CODEC_T: return a7r3_tr(MSG_T7_225);
    case STR_SYN_VID_CODEC_G: return a7r3_tr(MSG_T7_226);
    case STR_SYN_VID_TIER_G:  return a7r3_tr(MSG_T7_227);
    case STR_SYN_DCAL_SUB_T:  return a7r3_tr(MSG_T7_228);
    case STR_SYN_DCAL_SUB_G:
        return a7r3_display_cal_is_ready()
            ? a7r3_tr(MSG_T7_229)
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_T:      return a7r3_tr(MSG_T7_231);
    case STR_SYN_DCAL_G:
        return a7r3_display_cal_is_ready()
            ? a7r3_tr(MSG_T7_232)
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_LIVE_T: return a7r3_tr(MSG_T7_233);
    case STR_SYN_DCAL_LIVE_G:
        return a7r3_display_cal_is_ready()
            ? a7r3_tr(MSG_T7_234)
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_TEMP_T:  return a7r3_tr(MSG_T7_235);
    case STR_SYN_DCAL_TEMP_G:  return a7r3_tr(MSG_T7_236);
    case STR_SYN_DCAL_TINT_T:  return a7r3_tr(MSG_T7_237);
    case STR_SYN_DCAL_TINT_G:  return a7r3_tr(MSG_T7_238);
    case STR_SYN_DCAL_SAT_T:   return a7r3_tr(MSG_T7_239);
    case STR_SYN_DCAL_SAT_G:   return a7r3_tr(MSG_T7_240);
    case STR_SYN_DCAL_HUE_T:   return a7r3_tr(MSG_T7_241);
    case STR_SYN_DCAL_HUE_G:   return a7r3_tr(MSG_T7_242);
    case STR_SYN_DCAL_RGAIN_T: return a7r3_tr(MSG_T7_243);
    case STR_SYN_DCAL_RGAIN_G: return a7r3_tr(MSG_T7_244);
    case STR_SYN_DCAL_GGAIN_T: return a7r3_tr(MSG_T7_245);
    case STR_SYN_DCAL_GGAIN_G: return a7r3_tr(MSG_T7_246);
    case STR_SYN_DCAL_BGAIN_T: return a7r3_tr(MSG_T7_247);
    case STR_SYN_DCAL_BGAIN_G: return a7r3_tr(MSG_T7_248);
    case STR_SYN_DCAL_SAVE_T:  return a7r3_tr(MSG_T7_249);
    case STR_SYN_DCAL_SAVE_G:  return a7r3_tr(MSG_T7_250);
    case STR_SYN_DCAL_RESET_T: return a7r3_tr(MSG_T7_251);
    case STR_SYN_DCAL_RESET_G: return a7r3_tr(MSG_T7_252);
    case STR_SYN_DCAL_KEY_T:   return a7r3_tr(MSG_T7_253);
    case STR_SYN_DCAL_OPEN_TONE_T: return A7R3_TR("打开浮窗: 伽马/层次", "Live: Gamma/Tone");
    case STR_SYN_DCAL_OPEN_TONE_G:
        return a7r3_display_cal_is_ready()
            ? A7R3_TR("打开浮窗第2页：伽马/对比度/亮度/黑位/白位/RGB分通道伽马 (VPH 3x33 LUT)", "Open live sidebar page 2: Gamma/Contrast/Luma/Black/White/RGB Gamma")
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_OPEN_BASIC_T: return A7R3_TR("打开浮窗: 基础校色页", "Live: Basic Cal");
    case STR_SYN_DCAL_OPEN_BASIC_G:
        return a7r3_display_cal_is_ready()
            ? A7R3_TR("打开浮窗第1页：色温/色调/饱和度/色相/RGB增益", "Open live sidebar page 1: Temp/Tint/Sat/Hue/RGB Gains")
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_KEY_G:
        return a7r3_display_cal_is_ready()
            ? a7r3_tr(MSG_T7_254)
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_SIDE_T:  return a7r3_tr(MSG_T7_255);
    case STR_SYN_DCAL_SIDE_G:
        return a7r3_display_cal_is_ready()
            ? a7r3_tr(MSG_T7_256)
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_DCAL_S1_T:    return a7r3_tr(MSG_T7_257);
    case STR_SYN_DCAL_S1_G:
        return a7r3_display_cal_is_ready()
            ? a7r3_tr(MSG_T7_258)
            : a7r3_tr(MSG_T7_230);
    case STR_SYN_PERF_T:      return a7r3_tr(MSG_T7_259);
    case STR_SYN_PERF_G:
        return a7r3_perf_fix_is_ready()
            ? a7r3_tr(MSG_T7_260)
            : a7r3_tr(MSG_T7_261);
    case STR_SYN_LUTVIEW_OPEN_T: return a7r3_tr(MSG_T7_262);
    case STR_SYN_LUTVIEW_OPEN_G:
        return (a7r3_lut_is_ready() && a7r3_lut_view_is_ready())
            ? a7r3_tr(MSG_T7_263)
            : a7r3_tr(MSG_T7_264);
    case STR_SYN_LUTVIEW_KEY_T: return a7r3_tr(MSG_T7_253);
    case STR_SYN_LUTVIEW_KEY_G:
        return (a7r3_lut_is_ready() && a7r3_lut_view_is_ready())
            ? a7r3_tr(MSG_T7_265)
            : a7r3_tr(MSG_T7_264);
    case STR_SYN_LUTVIEW_SIDE_T: return a7r3_tr(MSG_T7_255);
    case STR_SYN_LUTVIEW_SIDE_G:
        return (a7r3_lut_is_ready() && a7r3_lut_view_is_ready())
            ? a7r3_tr(MSG_T7_266)
            : a7r3_tr(MSG_T7_264);
    case STR_SYN_LUTVIEW_S1_T: return a7r3_tr(MSG_T7_257);
    case STR_SYN_LUTVIEW_S1_G:
        return (a7r3_lut_is_ready() && a7r3_lut_view_is_ready())
            ? a7r3_tr(MSG_T7_258)
            : a7r3_tr(MSG_T7_264);
    case STR_SYN_STAPLE_T:     return a7r3_tr(MSG_T7_267);
    case STR_SYN_STAPLE_G:
        return a7r3_staple_track_is_ready()
            ? a7r3_tr(MSG_T7_268)
            : a7r3_tr(MSG_T7_269);
    case STR_SYN_CFG_AUTO_T:   return a7r3_tr(MSG_T7_270);
    case STR_SYN_CFG_AUTO_G:   return a7r3_tr(MSG_T7_271);
    case STR_SYN_CFG_SAVE_T:   return a7r3_tr(MSG_T7_272);
    case STR_SYN_CFG_SAVE_G:   return a7r3_tr(MSG_T7_273);
    case STR_SYN_PBE_SUB_T:    return a7r3_tr(MSG_T7_274);
    case STR_SYN_PBE_SUB_G:    return a7r3_tr(MSG_T7_275);
    case STR_SYN_PBWAVE_T:          return a7r3_tr(MSG_T7_276);
    case STR_SYN_PBWAVE_G:          return a7r3_tr(MSG_T7_277);
    case STR_SYN_PBWAVE_LUMA:       return a7r3_tr(MSG_T7_278);
    case STR_SYN_PBWAVE_PARADE:     return a7r3_tr(MSG_T7_279);
    case STR_SYN_PBWAVE_WAVEVEC:    return a7r3_tr(MSG_T7_280);
    case STR_SYN_PBWAVE_FALSECOLOR: return a7r3_tr(MSG_T7_281);
    case STR_SYN_LVWAVE_T:          return a7r3_tr(MSG_T7_282);
    case STR_SYN_LVWAVE_G:          return a7r3_tr(MSG_T7_283);
    case STR_SYN_LVWAVE_LUMA:       return a7r3_tr(MSG_T7_284);
    case STR_SYN_LVWAVE_PARADE:     return a7r3_tr(MSG_T7_285);
    case STR_SYN_LVWAVE_WAVEVEC:    return a7r3_tr(MSG_T7_286);
    case STR_SYN_LVWAVE_FALSECOLOR: return a7r3_tr(MSG_T7_287);
    case STR_SYN_DEXP_SUB_T:        return a7r3_tr(MSG_T7_288);
    case STR_SYN_DEXP_SUB_G:        return a7r3_tr(MSG_T7_289);
    case STR_SYN_DEXP_EN_T:         return a7r3_tr(MSG_T7_290);
    case STR_SYN_DEXP_EN_G: {
        int reason = 0;
        if (a7r3_dexp_get_state() == A7R3_DEXP_ST_WAIT_SHOT2) return a7r3_tr(MSG_T7_291);
        if (a7r3_dexp_get_state() == A7R3_DEXP_ST_BUSY)       return a7r3_tr(MSG_T7_292);
        if (!a7r3_dexp_can_enable(&reason)) {
            if (reason == A7R3_DEXP_GATE_DRIVE)   return a7r3_tr(MSG_T7_293);
            if (reason == A7R3_DEXP_GATE_NO_JPEG) return a7r3_tr(MSG_T7_294);
            return a7r3_tr(MSG_T7_295);
        }
        return a7r3_tr(MSG_T7_296);
    }
    case STR_SYN_DEXP_BLEND_T:      return a7r3_tr(MSG_T7_297);
    case STR_SYN_DEXP_BLEND_G:      return a7r3_tr(MSG_T7_298);
    case STR_SYN_DEXP_GHOST_T:      return a7r3_tr(MSG_T7_299);
    case STR_SYN_DEXP_GHOST_G:      return a7r3_tr(MSG_T7_300);
    case STR_SYN_DEXP_QUAL_T:       return a7r3_tr(MSG_T7_301);
    case STR_SYN_DEXP_QUAL_G:       return a7r3_tr(MSG_T7_302);
    case STR_SYN_DEXP_CLR_T:        return a7r3_tr(MSG_T7_303);
    case STR_SYN_DEXP_CLR_G:        return a7r3_tr(MSG_T7_304);
    case STR_SYN_DEXP_BR_T:         return a7r3_tr(MSG_T7_305);
    case STR_SYN_DEXP_BR_G:         return a7r3_tr(MSG_T7_306);
    case STR_SYN_DEXP_HK_T:         return a7r3_tr(MSG_T7_307);
    case STR_SYN_DEXP_HK_G:         return a7r3_tr(MSG_T7_308);
    case STR_SYN_GRP_DISP_T:        return a7r3_tr(MSG_T7_309);
    case STR_SYN_GRP_DISP_G:        return a7r3_tr(MSG_T7_310);
    case STR_SYN_GRP_SHOOT_T:       return a7r3_tr(MSG_T7_311);
    case STR_SYN_GRP_SHOOT_G:       return a7r3_tr(MSG_T7_312);
    case STR_SYN_GRP_LCD_T:         return a7r3_tr(MSG_T7_313);
    case STR_SYN_GRP_LCD_G:         return a7r3_tr(MSG_T7_314);
    case STR_SYN_GRP_BODY_T:        return a7r3_tr(MSG_T7_315);
    case STR_SYN_GRP_BODY_G:        return a7r3_tr(MSG_T7_316);
    case STR_SYN_GRP_CFG_T:         return a7r3_tr(MSG_T7_317);
    case STR_SYN_GRP_CFG_G:         return a7r3_tr(MSG_T7_318);
    case STR_SYN_LIRO_MENU_T:       return a7r3_tr(MSG_T7_319);
    case STR_SYN_LIRO_MENU_G:
        return a7r3_tr(MSG_T7_320);
    case STR_SYN_GYRO_LOG_T:    return a7r3_tr(MSG_GYRO_LOG_T);
    case STR_SYN_GYRO_LOG_G:    return a7r3_tr(MSG_GYRO_LOG_G);
    case STR_SYN_WB_SUB_T:          return a7r3_tr(MSG_T7_321);
    case STR_SYN_WB_SUB_G:          return a7r3_tr(MSG_T7_322);
    case STR_SYN_WB_OPEN_T:         return a7r3_tr(MSG_T7_323);
    case STR_SYN_WB_OPEN_G:         return a7r3_tr(MSG_T7_324);
    case STR_SYN_WB_KEY_T:          return a7r3_tr(MSG_T7_195);
    case STR_SYN_WB_KEY_G:          return a7r3_tr(MSG_T7_325);
    case STR_SYN_WB_TAKE_T:         return a7r3_tr(MSG_T7_326);
    case STR_SYN_WB_TAKE_G:         return a7r3_tr(MSG_T7_327);
    case STR_SYN_WB_WP_T:           return a7r3_tr(MSG_T7_328);
    case STR_SYN_WB_WP_G:           return a7r3_tr(MSG_T7_329);
    case STR_SYN_WB_CLM_T:          return a7r3_tr(MSG_T7_330);
    case STR_SYN_WB_CLM_G:          return a7r3_tr(MSG_T7_331);
    case STR_SYN_WB_ZW_T:           return a7r3_tr(MSG_T7_332);
    case STR_SYN_WB_ZW_G:           return a7r3_tr(MSG_T7_333);
    case STR_SYN_WB_ZM_T:           return a7r3_tr(MSG_T7_334);
    case STR_SYN_WB_ZM_G:           return a7r3_tr(MSG_T7_335);
    case STR_SYN_WB_ZC_T:           return a7r3_tr(MSG_T7_336);
    case STR_SYN_WB_ZC_G:           return a7r3_tr(MSG_T7_337);
    case STR_SYN_WB_MODE_T:         return a7r3_tr(MSG_T7_338);
    case STR_SYN_WB_MODE_G:         return a7r3_tr(MSG_T7_339);
    case STR_SYN_WB_LOCK_T:         return a7r3_tr(MSG_T7_340);
    case STR_SYN_WB_LOCK_G:         return a7r3_tr(MSG_T7_341);
    case STR_SYN_WB_DAMP_T:         return a7r3_tr(MSG_T7_342);
    case STR_SYN_WB_DAMP_G:         return a7r3_tr(MSG_T7_343);
    case STR_SYN_WB_SAMPLE_T:       return a7r3_tr(MSG_T7_344);
    case STR_SYN_WB_SAMPLE_G:       return a7r3_tr(MSG_T7_345);
    case STR_SYN_WB_BOX_T:          return a7r3_tr(MSG_T7_346);
    case STR_SYN_WB_BOX_G:          return a7r3_tr(MSG_T7_347);
    case STR_SYN_WB_REF_T:          return a7r3_tr(MSG_T7_348);
    case STR_SYN_WB_REF_G:          return a7r3_tr(MSG_T7_349);
    case STR_SYN_WB_K_T:            return a7r3_tr(MSG_T7_070);
    case STR_SYN_WB_K_G:            return a7r3_tr(MSG_T7_350);
    case STR_SYN_WB_TINT_T:         return a7r3_tr(MSG_T7_351);
    case STR_SYN_WB_TINT_G:         return a7r3_tr(MSG_T7_352);
    case STR_SYN_WB_SR_T:           return a7r3_tr(MSG_T7_353);
    case STR_SYN_WB_SR_G:           return a7r3_tr(MSG_T7_354);
    case STR_SYN_WB_SB_T:           return a7r3_tr(MSG_T7_355);
    case STR_SYN_WB_SB_G:           return a7r3_tr(MSG_T7_356);
    case STR_SYN_WB_SAVE_T:         return a7r3_tr(MSG_T7_357);
    case STR_SYN_WB_SAVE_G:         return a7r3_tr(MSG_T7_358);
    case STR_SYN_WB_LOAD_T:         return a7r3_tr(MSG_T7_359);
    case STR_SYN_WB_LOAD_G:         return a7r3_tr(MSG_T7_360);
    case STR_SYN_RADIAL_SHORTCUT_T: return a7r3_tr(MSG_T7_361);
    case STR_SYN_RADIAL_SHORTCUT_G: return a7r3_tr(MSG_T7_362);
    case STR_SYN_RAD_SUB_T:         return a7r3_tr(MSG_T7_363);
    case STR_SYN_RAD_SUB_G:         return a7r3_tr(MSG_T7_364);
    case STR_SYN_RAD_TRIG_T:        return a7r3_tr(MSG_T7_365);
    case STR_SYN_RAD_TRIG_G:        return a7r3_tr(MSG_T7_366);
    case STR_SYN_RAD_CFG_T:         return a7r3_tr(MSG_T7_367);
    case STR_SYN_RAD_CFG_G:         return a7r3_tr(MSG_T7_368);
    case STR_SYN_VTRIG_SUB_T:   return A7R3_TR("视觉自动抓拍", "Visual Auto-Trigger");
    case STR_SYN_VTRIG_SUB_G:   return A7R3_TR("雷电/烟花或运动物体(beta)自动抓拍", "Lightning/fireworks or motion(beta) auto shutter");
    case STR_SYN_VTRIG_MODE_T:  return A7R3_TR("抓拍模式", "Trigger Mode");
    case STR_SYN_VTRIG_MODE_G:  return A7R3_TR("雷电/烟花(MF零延迟)或运动物体(beta,支持AF-C/MF)", "Lightning(MF) or motion(beta, AF-C/MF)");
    case STR_SYN_VTRIG_SENS_T:  return A7R3_TR("抓拍灵敏度", "Sensitivity");
    case STR_SYN_VTRIG_SENS_G:  return A7R3_TR("调节触发阈值:低敏/中敏(推荐)/高敏", "Trigger threshold: Low / Mid / High");
    case STR_SYN_VTRIG_ZONE_T:  return A7R3_TR("检测区域", "Detection Zone");
    case STR_SYN_VTRIG_ZONE_G:  return A7R3_TR("全屏检测或中心50%忽略边缘干扰", "Full frame or center 50%");
    case STR_SYN_ASTRO_SUB_T:   return A7R3_TR("星野防抖追星", "IBIS Astrotracer");
    case STR_SYN_ASTRO_SUB_G:
        return a7r3_astrotracer_is_ready()
            ? A7R3_TR("五轴IBIS模拟赤道仪追星(纯RAM, 开机默认关, 请关闭机身防抖)",
                      "5-axis IBIS star tracker (Pure RAM, boots OFF; set SteadyShot OFF)")
            : A7R3_TR("星野防抖追星模块未初始化", "IBIS Astrotracer unavailable");
    case STR_SYN_ASTRO_EN_T:    return A7R3_TR("防抖追星开关", "Astrotracer Enable");
    case STR_SYN_ASTRO_EN_G: {
        static char astro_en_guide[96];
        unsigned pos = 0u;
        int alt = a7r3_astrotracer_get_alt_deg();
        int foc = a7r3_astrotracer_get_eff_focal_mm();
        int mxs = a7r3_astrotracer_get_max_sec();
        if (!a7r3_astrotracer_is_ready())
            return A7R3_TR("星野防抖追星模块未初始化", "IBIS Astrotracer unavailable");
        if (a7r3_i18n_get_lang() == A7R3_LANG_EN) {
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), "IBIS OFF! Alt");
            pos = append_i32_tab7(astro_en_guide, pos, sizeof(astro_en_guide), alt, 1);
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), " ");
            pos = append_i32_tab7(astro_en_guide, pos, sizeof(astro_en_guide), foc, 0);
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), "mm Max ");
            pos = append_i32_tab7(astro_en_guide, pos, sizeof(astro_en_guide), mxs, 0);
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), "s");
        } else {
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), "请关防抖! 仰角");
            pos = append_i32_tab7(astro_en_guide, pos, sizeof(astro_en_guide), alt, 1);
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), " ");
            pos = append_i32_tab7(astro_en_guide, pos, sizeof(astro_en_guide), foc, 0);
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), "mm 最长");
            pos = append_i32_tab7(astro_en_guide, pos, sizeof(astro_en_guide), mxs, 0);
            pos = append_cstr(astro_en_guide, pos, sizeof(astro_en_guide), "s");
        }
        return astro_en_guide;
    }
    case STR_SYN_ASTRO_LAT_T:    return A7R3_TR("观测纬度", "Site Latitude");
    case STR_SYN_ASTRO_LAT_G:    return A7R3_TR("选择拍摄地纬度(北纬N/南纬S, 步进5度)", "Observer latitude in 5-deg steps (N/S)");
    case STR_SYN_ASTRO_AZ_T:     return A7R3_TR("镜头朝向方位", "Pointing Azimuth");
    case STR_SYN_ASTRO_AZ_G:     return A7R3_TR("镜头所指罗盘方位(16方位); 仰角与横滚由机身加速度计自动读取", "Compass direction (16 pts); pitch & roll auto-read from IMU");
    case STR_SYN_ASTRO_ROLL_T:   return A7R3_TR("场旋补偿 (Roll)", "Roll Derotation");
    case STR_SYN_ASTRO_ROLL_G:   return A7R3_TR("同步驱动X1/X2差动旋转传感器抵消星野场旋(约±1.7度)", "Differential X1/X2 coil rotation to counter field rotation (~+-1.7 deg)");
    case STR_SYN_ASTRO_FOCAL_T:  return A7R3_TR("焦距来源", "Focal Length");
    case STR_SYN_ASTRO_FOCAL_G:  return A7R3_TR("默认自动读取E卡口镜头实时焦距; 手动镜头可指定焦段", "Auto reads live E-Mount focal length; override for manual lenses");
    case STR_SYN_ASTRO_STROKE_T: return A7R3_TR("行程模式", "Stroke Mode");
    case STR_SYN_ASTRO_STROKE_G: return A7R3_TR("居中起步直接拍; 全行程配合2s自拍预偏置可翻倍最长追星秒数", "Center starts at 0; Full pre-shifts during 2s self-timer for 2x max duration");
    case STR_SYN_ASTRO_POL_T:    return A7R3_TR("轴向极性校准", "Axis Polarity");
    case STR_SYN_ASTRO_POL_G:    return A7R3_TR("若实拍星点拉线加倍, 可快速切换反向/互换极性", "Flip or swap tracking axes if trails double during field test");
    case STR_SYN_ASTRO_TEST_T:   return A7R3_TR("IBIS 闭环自检", "IBIS Self-Test");
    case STR_SYN_ASTRO_TEST_G:   return A7R3_TR("安全触发±100cnt(±17.8um)微位移校验霍尔闭环与归零", "Safe +-100cnt (+-17.8um) closed-loop Hall verification & auto-zero");
    case STR_SYN_ASTRO_STAT_T: {
        static char astro_stat_row[64];
        unsigned pos = 0u;
        int alt = a7r3_astrotracer_get_alt_deg();
        int foc = a7r3_astrotracer_get_eff_focal_mm();
        int mxs = a7r3_astrotracer_get_max_sec();
        if (a7r3_i18n_get_lang() == A7R3_LANG_EN) {
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), "Alt");
            pos = append_i32_tab7(astro_stat_row, pos, sizeof(astro_stat_row), alt, 1);
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), " ");
            pos = append_i32_tab7(astro_stat_row, pos, sizeof(astro_stat_row), foc, 0);
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), "mm Max ");
            pos = append_i32_tab7(astro_stat_row, pos, sizeof(astro_stat_row), mxs, 0);
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), "s");
        } else {
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), "仰角");
            pos = append_i32_tab7(astro_stat_row, pos, sizeof(astro_stat_row), alt, 1);
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), " ");
            pos = append_i32_tab7(astro_stat_row, pos, sizeof(astro_stat_row), foc, 0);
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), "mm 最长");
            pos = append_i32_tab7(astro_stat_row, pos, sizeof(astro_stat_row), mxs, 0);
            pos = append_cstr(astro_stat_row, pos, sizeof(astro_stat_row), "s");
        }
        return astro_stat_row;
    }
    case STR_SYN_ASTRO_STAT_G:   return A7R3_TR("当前加速度计仰角、有效焦距与最大不饱和追星秒数", "Live IMU pitch altitude, effective focal length & max tracking seconds");
    case STR_SYN_LEXP_T:       return a7r3_tr(MSG_T7_369);
    case STR_SYN_LEXP_G:
        return a7r3_long_exp_is_ready()
            ? a7r3_tr(MSG_T7_370)
            : a7r3_tr(MSG_T7_371);
    case STR_SYN_LUT_MODE_T:   return a7r3_tr(MSG_T7_372);
    case STR_SYN_LUT_MODE_G:
        return (a7r3_lut_get_caps() & 4)
            ? a7r3_tr(MSG_T7_373)
            : ((a7r3_lut_get_caps() & 1)
                ? a7r3_tr(MSG_T7_374)
                : a7r3_tr(MSG_T7_375));
    case STR_SYN_PAGE_SHOOT1_T: return A7R3_TR("拍摄功能增强1", "Shooting Enh. 1");
    case STR_SYN_PAGE_SHOOT2_T: return A7R3_TR("拍摄功能增强2", "Shooting Enh. 2");
    case STR_SYN_PAGE_DISP_T:   return A7R3_TR("显示功能增强", "Display Enh.");
    case STR_SYN_PAGE_EXT_T:    return A7R3_TR("功能拓展", "Feature Ext.");
    case STR_SYN_PAGE_CFG_T:    return A7R3_TR("拓展菜单设置", "Extension Settings");
    default:                  return NULL;
    }
}

__attribute__((noinline))
static int tab7_popup_open_hook(void *popup, void *open_info, void *node)
{
    if (popup)
        g_last_popup = popup;
    a7r3_log_hex("SDK_TAB7_POPUP_HIT=",
                 (unsigned long)(node == NODE_SFX_SCAN ? 2u : (node == NODE_SFX_SEL ? 1u : 0u)));
    if (node == NODE_SFX_SCAN || node == NODE_LUT_SCAN) {
        int rc;
        if (node == NODE_SFX_SCAN) {
            int cnt = a7r3_shutter_sfx_rescan_sd_sync();
            format_scan_strings(cnt);
        } else {
            int cnt = a7r3_lut_rescan_sd_sync();
            format_lut_scan_strings(cnt);
        }
        g_scan_popup_opening = 1;
        a7r3_dsb();
        rc = g_real_popup_open(popup, open_info, node);
        g_scan_popup_opening = 0;
        a7r3_dsb();
        return rc;
    }
    if (node == NODE_SFX_SEL && a7r3_shutter_sfx_sd_count() == 0) {
        int cnt = a7r3_shutter_sfx_rescan_sd_sync();
        format_scan_strings(cnt);
    }
    if (node == NODE_LUT_SEL && a7r3_lut_count() <= 1) {
        int cnt = a7r3_lut_rescan_sd_sync();
        format_lut_scan_strings(cnt);
    }
    a7r3_aspect43_on_popup_open(node);
    a7r3_video_mod_on_popup_open(node);
    return g_real_popup_open(popup, open_info, node);
}

__attribute__((noinline))
static void tab7_text_setstr_hook(void *sprite, unsigned res_id)
{
    if (res_id >= STR_SYN_BASE && res_id <= 0x7f0108ffu && g_real_text_setstr_cstr) {
        const char *utf8 = lookup_synthetic_utf8(res_id);
        if (utf8) {
            g_text_hits++;
            g_real_text_setstr_cstr(sprite, utf8);
            return;
        }
    }
    g_real_text_setstr_id(sprite, res_id);
}

/* =========================================================================
 * Hook 2: PAS_MenuListTab layout update -> place reserved 7th tab widget
 * ========================================================================= */

__attribute__((noinline))
static int tab7_mlt_update_hook(void *self)
{
    int rc = g_real_mlt_update(self);
    if (self)
        g_last_mlt = self;
    if (self && g_mlt_place_wgt) {
        int tab_cnt = *(const int *)((const uint8_t *)self + VU2_MLT_TAB_COUNT_OFF);
        if (g_mlt_get_row_cnt) {
            int cur_cat = *(const int *)((const uint8_t *)self + 0x1d4u);
            int cur_page = *(const int *)((const uint8_t *)self + 0x1d8u);
            int row_cnt = g_mlt_get_row_cnt(self, cur_cat, cur_page);
            a7r3_menu_touch_notify_mlt(self, cur_cat, cur_page, row_cnt);
        }
        if (tab_cnt >= 7) {
            static const int16_t rect_tab6[4] = { 533, 0, 91, 66 };
            int16_t rect_bar6[4] = { 533, 0, 91, 66 };
            void *w_icon = (void *)((uint8_t *)self + VU2_MLT_TAB6_ICON_OFF);
            void *w_bar  = (void *)((uint8_t *)self + VU2_MLT_TAB6_BAR_OFF);
            void *w_bg   = (void *)((uint8_t *)self + VU2_MLT_TAB_BG_OFF);

            if (g_icon_set_scaling)
                g_icon_set_scaling(w_icon, 1);
            if (g_icon_set_filter)
                g_icon_set_filter(w_icon, 1);
            g_mlt_place_wgt(self, w_icon, rect_tab6, 1);

            if (g_tab7_fg_w > 0u && g_tab7_fg_w <= 160u &&
                g_tab7_fg_h > 0u && g_tab7_fg_h <= 100u) {
                rect_bar6[0] = (int16_t)(533 + ((91 - (int)g_tab7_fg_w) / 2));
                rect_bar6[1] = (int16_t)((66 - (int)g_tab7_fg_h) / 2);
                rect_bar6[2] = (int16_t)g_tab7_fg_w;
                rect_bar6[3] = (int16_t)g_tab7_fg_h;
            }
            if (g_icon_set_scaling)
                g_icon_set_scaling(w_bar, 0);
            g_mlt_place_wgt(self, w_bar, rect_bar6, 1);

            if (a7r3_pm_readable(w_bg, 4u)) {
                const unsigned long *vt = (const unsigned long *)(uintptr_t)(*(const unsigned long *)w_bg);
                if (vt && a7r3_pm_readable(vt, (GEN_ICON_SET_IMG_VT_IDX + 1u) * 4u)) {
                    gen_icon_set_img_fn set_img = (gen_icon_set_img_fn)vt[GEN_ICON_SET_IMG_VT_IDX];
                    if (set_img)
                        set_img(w_bg, SONY_TAB_BG_6TAB, 0);
                }
            }
            g_mlt_hits++;
        }
    }
    return rc;
}

/* =========================================================================
 * Hook 3: CmnViewProcessDataMgr vtable -> pure-RAM get/set/disable/exec
 * ========================================================================= */

static int is_ext_proc(int proc_id)
{
    return proc_id >= PROC_ID_EXT_BASE && proc_id <= PROC_ID_EXT_MAX;
}

/* Bits behind a menu row, 0 for any other proc_id. */
static unsigned rawov_bits(int proc_id)
{
    switch (proc_id) {
    case PROC_ID_EXT_RAWOV_ALL: return A7R3_RAW_OV_MASK_ALL;
    case PROC_ID_EXT_RAWOV_PGA: return A7R3_RAW_OV_BIT_PGA;
    case PROC_ID_EXT_RAWOV_LIM28: return A7R3_RAW_OV_BIT_LIM28;
    case PROC_ID_EXT_RAWOV_SHD: return A7R3_RAW_OV_BIT_SHD;
    case PROC_ID_EXT_RAWOV_LGA: return A7R3_RAW_OV_BIT_LGA;
    case PROC_ID_EXT_RAWOV_MXCM: return A7R3_RAW_OV_BIT_MXCM;
    default: return 0u;
    }
}

static int is_rawov_proc(int proc_id)
{
    return proc_id >= PROC_ID_EXT_RAWOV_SUBMENU && proc_id <= PROC_ID_EXT_RAWOV_MXCM;
}

/* "All" and the five single rows change each other, but after a change Sony
 * re-reads only the row that was edited (viewUnified2 0x215e04 -> 0x212c18)
 * and then redraws the page from the nodes. So select the right option in all
 * six rows here, with the method Sony uses when it opens the page (0x215162). */
static void rawov_sync_rows(void)
{
    static const int procs[6] = {
        PROC_ID_EXT_RAWOV_ALL, PROC_ID_EXT_RAWOV_PGA, PROC_ID_EXT_RAWOV_LIM28,
        PROC_ID_EXT_RAWOV_SHD, PROC_ID_EXT_RAWOV_LGA, PROC_ID_EXT_RAWOV_MXCM
    };
    unsigned i;

    for (i = 0u; i < 6u; i++) {
        struct cmn_setting_node *n = &g_sub_rawov_nodes[i];
        const unsigned long *vt = (const unsigned long *)(uintptr_t)n->vptr;

        if (!n->parent || n->selected < 1) /* not yet set up by Sony's init() */
            continue;
        ((node_select_fn)(uintptr_t)vt[NODE_VT_SELECT_BY_SRNUM])(
            n, a7r3_raw_overrides_get(rawov_bits(procs[i])) ? 1 : 2); /* On, Off */
    }
}

static int is_lut_proc(int proc_id)
{
    return (proc_id >= PROC_ID_EXT_LUT_SELECT && proc_id <= PROC_ID_EXT_LUT_RESCAN) ||
           (proc_id >= PROC_ID_EXT_LUT_HIGHLIGHTS && proc_id <= PROC_ID_EXT_LUT_PACK) ||
           proc_id == PROC_ID_EXT_LUT_SUBMENU ||
           proc_id == PROC_ID_EXT_LUT_MODE;
}

static int is_fb_proc(int proc_id)
{
    return (proc_id >= PROC_ID_EXT_FB_SUBMENU && proc_id <= PROC_ID_EXT_FB_GROUP) ||
           (proc_id >= PROC_ID_EXT_FB_HUD && proc_id <= PROC_ID_EXT_FB_VIEW_OPEN);
}

static int is_astro_proc(int proc_id)
{
    return proc_id >= PROC_ID_EXT_ASTRO_SUBMENU && proc_id <= PROC_ID_EXT_ASTRO_STAT;
}

static int is_vid_proc_grayout(int proc_id)
{
    if (proc_id == PROC_ID_EXT_VID_SUBMENU) {
        return (!a7r3_video_mod_is_ready() &&
                !a7r3_video_mod_nr_is_ready() &&
                !a7r3_video_mod_dcv_is_ready() &&
                !a7r3_frame_mask_rec_frame_is_ready()) ? 1 : 0;
    }
    if (proc_id == PROC_ID_EXT_VID_NR_MODE)
        return a7r3_video_mod_nr_is_ready() ? 0 : 1;
    if (proc_id == PROC_ID_EXT_VID_DCV)
        return a7r3_video_mod_dcv_is_ready() ? 0 : 1;
    if (proc_id == PROC_ID_EXT_REC_FRAME)
        return a7r3_frame_mask_rec_frame_is_ready() ? 0 : 1;
    if ((proc_id >= PROC_ID_EXT_VID_ENABLE && proc_id <= PROC_ID_EXT_VID_CODEC) ||
        proc_id == PROC_ID_EXT_VID_CHROMA)
        return a7r3_video_mod_is_ready() ? 0 : 1;
    return 0;
}

__attribute__((noinline))
static int mgr_get_value_hook(void *mgr, int proc_id, int *out_val)
{
    g_last_native_mgr = mgr;
    if (proc_id == PROC_ID_MOVIE_RECORDING_SETTING && a7r3_video_mod_get_enabled())
        return a7r3_video_mod_mgr_get_value(mgr, g_real_get_value, g_real_is_disable_val, out_val);
    if (is_ext_proc(proc_id)) {
        g_mgr_hits++;
        if (!out_val)
            return 0;
        switch (proc_id) {
        case PROC_ID_EXT_EV_SHIELD:
            *out_val = a7r3_input_get_ev_dial_shield() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DUAL_HUD:
            *out_val = a7r3_dual_hud_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_PB_FOCUS:
            *out_val = a7r3_pb_focus_get_mode();
            return 1;
        case PROC_ID_EXT_PB_WAVE:
            *out_val = a7r3_pb_wave_get_mode();
            return 1;
        case PROC_ID_EXT_LV_WAVE:
            *out_val = a7r3_lv_wave_get_mode();
            return 1;
        case PROC_ID_EXT_DEXP_ENABLE:
            *out_val = a7r3_dexp_get_enabled() ? 1 : 0;
            return 1;
        case PROC_ID_EXT_DEXP_BLEND:
            *out_val = a7r3_dexp_get_blend_mode();
            return 1;
        case PROC_ID_EXT_DEXP_GHOST:
            *out_val = a7r3_dexp_get_ghost_idx();
            return 1;
        case PROC_ID_EXT_DEXP_QUALITY:
            *out_val = a7r3_dexp_get_quality_idx();
            return 1;
        case PROC_ID_EXT_DEXP_HIDEKEY:
            *out_val = a7r3_dexp_get_hide_key();
            return 1;
        case PROC_ID_EXT_WB_MODE:
            *out_val = a7r3_wb_ext_get_mode();
            return 1;
        case PROC_ID_EXT_WB_LOCK:
            *out_val = a7r3_wb_ext_get_lock_mode();
            return 1;
        case PROC_ID_EXT_WB_DAMP:
            *out_val = a7r3_wb_ext_get_damping();
            return 1;
        case PROC_ID_EXT_WB_SAMPLE:
            *out_val = a7r3_wb_ext_get_box_overlay() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_WB_SHORTCUT:
            *out_val = a7r3_wb_ext_get_shortcut();
            return 1;
        case PROC_ID_EXT_WB_TAKEOVER:
            *out_val = a7r3_wb_ext_get_takeover_wb() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_WB_WP_ASSIST:
            *out_val = a7r3_wb_ext_get_wp_assist();
            return 1;
        case PROC_ID_EXT_WB_CLAMP:
            *out_val = a7r3_wb_ext_get_awb_clamp();
            return 1;
        case PROC_ID_EXT_WB_ZWARM:
            *out_val = (a7r3_wb_ext_get_zone_warm() + 20) / 10;
            return 1;
        case PROC_ID_EXT_WB_ZMID:
            *out_val = (a7r3_wb_ext_get_zone_mid_gm() + 8) / 4;
            return 1;
        case PROC_ID_EXT_WB_ZCOOL:
            *out_val = (a7r3_wb_ext_get_zone_cool() + 20) / 10;
            return 1;
        case PROC_ID_EXT_WB_BOX_POS:
            *out_val = g_wb_box_idx;
            return 1;
        case PROC_ID_EXT_WB_KELVIN: {
            static const int ks[A7R3_WB_UI_K_CNT] = {
                1500, 2000, 2500, 3200, 4000, 5500, 6500, 8000, 10000, 12500, 15000
            };
            int cur = a7r3_wb_ext_get_kelvin(), best = 5, i, bd = 100000;
            for (i = 0; i < A7R3_WB_UI_K_CNT; i++) {
                int d = cur > ks[i] ? (cur - ks[i]) : (ks[i] - cur);
                if (d < bd) { bd = d; best = i; }
            }
            *out_val = best;
            return 1;
        }
        case PROC_ID_EXT_WB_TINT: {
            static const int ts[A7R3_WB_UI_TINT_CNT] = { -10, -6, -3, 0, 3, 6, 10 };
            int cur = a7r3_wb_ext_get_tint(), best = 3, i, bd = 100;
            for (i = 0; i < A7R3_WB_UI_TINT_CNT; i++) {
                int d = cur > ts[i] ? (cur - ts[i]) : (ts[i] - cur);
                if (d < bd) { bd = d; best = i; }
            }
            *out_val = best;
            return 1;
        }
        case PROC_ID_EXT_WB_STRB_R: {
            int r = 0, b = 0, a = 0, best = 3, i, bd = 1000;
            static const int ps[A7R3_WB_UI_STRB_CNT] = { -30, -20, -10, 0, 10, 20, 30 };
            a7r3_wb_ext_get_flash_bias(&r, &b, &a);
            for (i = 0; i < A7R3_WB_UI_STRB_CNT; i++) {
                int d = r > ps[i] ? (r - ps[i]) : (ps[i] - r);
                if (d < bd) { bd = d; best = i; }
            }
            *out_val = best;
            return 1;
        }
        case PROC_ID_EXT_WB_STRB_B: {
            int r = 0, b = 0, a = 0, best = 3, i, bd = 1000;
            static const int ps[A7R3_WB_UI_STRB_CNT] = { -30, -20, -10, 0, 10, 20, 30 };
            a7r3_wb_ext_get_flash_bias(&r, &b, &a);
            for (i = 0; i < A7R3_WB_UI_STRB_CNT; i++) {
                int d = b > ps[i] ? (b - ps[i]) : (ps[i] - b);
                if (d < bd) { bd = d; best = i; }
            }
            *out_val = best;
            return 1;
        }
        case PROC_ID_EXT_RADIAL_SHORTCUT:
            *out_val = a7r3_radial_menu_get_shortcut();
            return 1;
        case PROC_ID_EXT_RADIAL_TRIG:
            *out_val = a7r3_radial_menu_get_trigger();
            return 1;
        case PROC_ID_EXT_MENU_TOUCH:
            *out_val = a7r3_menu_touch_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_SFX_ENABLE:
            *out_val = a7r3_shutter_sfx_get_mode();
            return 1;
        case PROC_ID_EXT_SFX_VOL:
            *out_val = a7r3_shutter_sfx_get_volume();
            return 1;
        case PROC_ID_EXT_SFX_SELECT:
            *out_val = a7r3_shutter_sfx_get_selected();
            return 1;
        case PROC_ID_EXT_SFX_RESCAN:
            *out_val = 0;
            return 1;
        case PROC_ID_EXT_FRAME_MASK:
            *out_val = a7r3_frame_mask_get_ratio();
            return 1;
        case PROC_ID_EXT_FRAME_MASK_STYLE:
            *out_val = a7r3_frame_mask_get_style();
            return 1;
        case PROC_ID_EXT_LUT_SELECT:
            *out_val = a7r3_lut_get_selected();
            return 1;
        case PROC_ID_EXT_LUT_STRENGTH:
            *out_val = a7r3_lut_get_strength();
            return 1;
        case PROC_ID_EXT_LUT_CONTRAST:
            *out_val = a7r3_lut_get_contrast();
            return 1;
        case PROC_ID_EXT_LUT_SAT:
            *out_val = a7r3_lut_get_sat();
            return 1;
        case PROC_ID_EXT_LUT_FADE:
            *out_val = a7r3_lut_get_fade();
            return 1;
        case PROC_ID_EXT_LUT_RESCAN:
            *out_val = 0;
            return 1;
        case PROC_ID_EXT_BULB14:
            *out_val = a7r3_bulb14_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_ASPECT43:
            *out_val = a7r3_aspect43_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_WIFI5G:
            *out_val = a7r3_wifi5g_get_mode();
            return 1;
        case PROC_ID_EXT_LUT_HIGHLIGHTS:
            *out_val = a7r3_lut_get_highlights();
            return 1;
        case PROC_ID_EXT_LUT_SHADOWS:
            *out_val = a7r3_lut_get_shadows();
            return 1;
        case PROC_ID_EXT_LUT_PACK:
            *out_val = a7r3_lut_pack_selected();
            return 1;
        case PROC_ID_EXT_FB_SHOTS:
            *out_val = a7r3_focus_bracket_get_shots_idx();
            return 1;
        case PROC_ID_EXT_FB_STEP:
            *out_val = a7r3_focus_bracket_get_step_idx();
            return 1;
        case PROC_ID_EXT_FB_DIR:
            *out_val = a7r3_focus_bracket_get_dir();
            return 1;
        case PROC_ID_EXT_FB_RETURN:
            *out_val = a7r3_focus_bracket_get_auto_return() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_FB_GROUP:
            *out_val = a7r3_focus_bracket_get_group_photos() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_FB_HUD:
            *out_val = a7r3_focus_bracket_get_hud_sticky() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_FB_SHORTCUT:
            *out_val = a7r3_focus_bracket_view_get_shortcut();
            return 1;
        case PROC_ID_EXT_VID_ENABLE:
            *out_val = a7r3_video_mod_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_VID_OS_MODE:
            *out_val = a7r3_video_mod_get_os_mode();
            return 1;
        case PROC_ID_EXT_VID_GOP_MODE:
            *out_val = a7r3_video_mod_get_gop_mode();
            return 1;
        case PROC_ID_EXT_VID_MAX_TIER:
            *out_val = a7r3_video_mod_get_max_tier();
            return 1;
        case PROC_ID_EXT_VID_CODEC:
            *out_val = a7r3_video_mod_get_codec();
            return 1;
        case PROC_ID_EXT_VID_CHROMA:
            *out_val = a7r3_video_mod_get_chroma();
            return 1;
        case PROC_ID_EXT_VID_NR_MODE:
            *out_val = a7r3_video_mod_get_nr_mode();
            return 1;
        case PROC_ID_EXT_VID_DCV:
            *out_val = a7r3_video_mod_get_dcv_mode();
            return 1;
        case PROC_ID_EXT_REAR_LCD60:
            *out_val = a7r3_rear_lcd60_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_PTP_RAW:
            *out_val = a7r3_ptp_raw_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_LAEA5:
            *out_val = a7r3_laea5_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_PIXEL_BIN:
            *out_val = a7r3_pixel_bin_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_FTP_SYNC:
            *out_val = a7r3_ftp_sync_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_FTP_MODE:
            *out_val = a7r3_ftp_sync_get_mode();
            return 1;
        case PROC_ID_EXT_AED_MODEL:
            *out_val = a7r3_aed_switcher_get_slot() + 1; /* 0 = Scan SD, 1 = Factory, 2.. = models */
            return 1;
        case PROC_ID_EXT_AED_BOOST:
            *out_val = a7r3_aed_boost_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_ENABLE:
            *out_val = a7r3_dof_hud_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_POS:
            *out_val = a7r3_dof_hud_get_pos();
            return 1;
        case PROC_ID_EXT_DOF_STYLE:
            *out_val = a7r3_dof_hud_get_style();
            return 1;
        case PROC_ID_EXT_DOF_FOCAL:
            *out_val = a7r3_dof_hud_get_item(A7R3_DOFHUD_BIT_FOCAL) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_DIST:
            *out_val = a7r3_dof_hud_get_item(A7R3_DOFHUD_BIT_DIST) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_RANGE:
            *out_val = a7r3_dof_hud_get_item(A7R3_DOFHUD_BIT_DOF) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_HYPER:
            *out_val = a7r3_dof_hud_get_item(A7R3_DOFHUD_BIT_HYPER) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_MAG:
            *out_val = a7r3_dof_hud_get_item(A7R3_DOFHUD_BIT_MAG) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DOF_BAR:
            *out_val = a7r3_dof_hud_get_item(A7R3_DOFHUD_BIT_BAR) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_RAWOV_ALL:
        case PROC_ID_EXT_RAWOV_PGA:
        case PROC_ID_EXT_RAWOV_LIM28:
        case PROC_ID_EXT_RAWOV_SHD:
        case PROC_ID_EXT_RAWOV_LGA:
        case PROC_ID_EXT_RAWOV_MXCM:
            *out_val = a7r3_raw_overrides_get(rawov_bits(proc_id)) ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DISPLAY_CAL:
            *out_val = a7r3_display_cal_get_preset();
            return 1;
        case PROC_ID_EXT_PERF_FIX:
            *out_val = a7r3_perf_fix_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_LUT_SHORTCUT:
            *out_val = a7r3_lut_view_get_shortcut();
            return 1;
        case PROC_ID_EXT_LUT_SIDE:
            *out_val = a7r3_lut_view_get_side();
            return 1;
        case PROC_ID_EXT_LUT_S1_EXIT:
            *out_val = a7r3_lut_view_get_s1_exit() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_DCAL_SHORTCUT:
            *out_val = a7r3_display_cal_get_shortcut();
            return 1;
        case PROC_ID_EXT_DCAL_SIDE:
            *out_val = a7r3_display_cal_get_side();
            return 1;
        case PROC_ID_EXT_DCAL_S1_EXIT:
            *out_val = a7r3_display_cal_get_s1_exit() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_STAPLE:
            *out_val = a7r3_staple_track_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_CFG_AUTOSAVE:
            *out_val = a7r3_config_get_auto_save() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_UI_LANG:
            *out_val = (int)a7r3_i18n_get_lang();
            return 1;
        case PROC_ID_EXT_LONG_EXP:
            *out_val = a7r3_long_exp_get_preset();
            return 1;
        case PROC_ID_EXT_LUT_MODE:
            *out_val = a7r3_lut_get_mode();
            return 1;
        case PROC_ID_EXT_EV_HOLD_KEY:
            *out_val = a7r3_ev_dial_get_hold_key();
            return 1;
        case PROC_ID_EXT_REC_FRAME:
            *out_val = a7r3_frame_mask_get_rec_frame() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_LIRO_MENU:
            *out_val = a7r3_liro_menu_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_GYRO_LOG:
            *out_val = a7r3_gyro_log_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_VIS_TRIG_MODE:
            *out_val = a7r3_vis_trig_get_mode();
            return 1;
        case PROC_ID_EXT_VIS_TRIG_SENS:
            *out_val = a7r3_vis_trig_get_sens();
            return 1;
        case PROC_ID_EXT_VIS_TRIG_ZONE:
            *out_val = a7r3_vis_trig_get_zone();
            return 1;
        case PROC_ID_EXT_ASTRO_ENABLE:
            *out_val = a7r3_astrotracer_get_enabled() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_ASTRO_LAT:
            *out_val = a7r3_astrotracer_get_lat_idx();
            return 1;
        case PROC_ID_EXT_ASTRO_AZ:
            *out_val = a7r3_astrotracer_get_az_idx();
            return 1;
        case PROC_ID_EXT_ASTRO_ROLL:
            *out_val = a7r3_astrotracer_get_roll_en() ? 0 : 1;
            return 1;
        case PROC_ID_EXT_ASTRO_FOCAL:
            *out_val = a7r3_astrotracer_get_focal_ovr();
            return 1;
        case PROC_ID_EXT_ASTRO_STROKE:
            *out_val = a7r3_astrotracer_get_stroke_mode();
            return 1;
        case PROC_ID_EXT_ASTRO_POL:
            *out_val = a7r3_astrotracer_get_axis_pol();
            return 1;
        default:
            if (proc_id >= PROC_ID_EXT_DCAL_TEMP && proc_id <= PROC_ID_EXT_DCAL_BGAIN) {
                int v = a7r3_display_cal_get_param(proc_id - PROC_ID_EXT_DCAL_TEMP);
                int idx = (v >= 0) ? ((v + 1) / 3) : ((v - 1) / 3);
                idx += 10;
                if (idx < 0) idx = 0;
                if (idx >= A7R3_DCAL_SLIDER_STEPS) idx = A7R3_DCAL_SLIDER_STEPS - 1;
                *out_val = idx;
                return 1;
            }
            *out_val = 0;
            return 1;
        }
    }
    return g_real_get_value(mgr, proc_id, out_val);
}

__attribute__((noinline))
static int mgr_set_value_hook(void *mgr, int proc_id, int val)
{
    g_last_native_mgr = mgr;
    if (proc_id == PROC_ID_MOVIE_RECORDING_SETTING && a7r3_video_mod_get_enabled())
        return a7r3_video_mod_mgr_set_value(mgr, g_real_set_value, val);
    if (is_ext_proc(proc_id)) {
        g_mgr_hits++;
        a7r3_log_hex("SDK_TAB7_SET=", ((unsigned long)(unsigned)proc_id << 16) | ((unsigned)val & 0xffffu));
        switch (proc_id) {
        case PROC_ID_EXT_EV_SHIELD:
            a7r3_input_set_ev_dial_shield(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DUAL_HUD:
            a7r3_dual_hud_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_PB_FOCUS:
            a7r3_pb_focus_set_mode(val);
            break;
        case PROC_ID_EXT_PB_WAVE:
            a7r3_pb_wave_set_mode(val);
            break;
        case PROC_ID_EXT_RADIAL_TRIG:
            a7r3_radial_menu_set_trigger(val);
            break;
        case PROC_ID_EXT_RADIAL_SHORTCUT:
            if (val != 0 && a7r3_lut_view_get_shortcut() == val)
                a7r3_lut_view_set_shortcut(A7R3_LUTVIEW_SHORTCUT_OFF);
            if (val != 0 && a7r3_display_cal_get_shortcut() == val)
                a7r3_display_cal_set_shortcut(A7R3_DCAL_SHORTCUT_OFF);
            if (val != 0 && a7r3_ev_dial_get_hold_key() == val)
                a7r3_ev_dial_set_hold_key(A7R3_EV_HOLD_OFF);
            if (val != 0 && a7r3_focus_bracket_view_get_shortcut() == val)
                a7r3_focus_bracket_view_set_shortcut(A7R3_FBVIEW_SHORTCUT_OFF);
            a7r3_radial_menu_set_shortcut(val);
            break;
        case PROC_ID_EXT_LV_WAVE:
            a7r3_lv_wave_set_mode(val);
            break;
        case PROC_ID_EXT_LIRO_MENU:
            a7r3_liro_menu_set_enabled(val == 0 ? 1 : 0);
            a7r3_config_mark_dirty_force();
            break;
        case PROC_ID_EXT_GYRO_LOG:
            a7r3_gyro_log_set_enabled(val == 0 ? 1 : 0);
            a7r3_config_mark_dirty();
            break;
        case PROC_ID_EXT_VIS_TRIG_MODE:
            a7r3_vis_trig_set_mode(val);
            a7r3_config_mark_dirty();
            break;
        case PROC_ID_EXT_VIS_TRIG_SENS:
            a7r3_vis_trig_set_sens(val);
            a7r3_config_mark_dirty();
            break;
        case PROC_ID_EXT_VIS_TRIG_ZONE:
            a7r3_vis_trig_set_zone(val);
            a7r3_config_mark_dirty();
            break;
        case PROC_ID_EXT_ASTRO_ENABLE:
            a7r3_astrotracer_set_enabled(val == 0 ? 1 : 0);
            return 1; /* intentionally never auto-saved: always boot OFF for safety */
        case PROC_ID_EXT_ASTRO_LAT:
            a7r3_astrotracer_set_lat_idx(val);
            break;
        case PROC_ID_EXT_ASTRO_AZ:
            a7r3_astrotracer_set_az_idx(val);
            break;
        case PROC_ID_EXT_ASTRO_ROLL:
            a7r3_astrotracer_set_roll_en(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_ASTRO_FOCAL:
            a7r3_astrotracer_set_focal_ovr(val);
            break;
        case PROC_ID_EXT_ASTRO_STROKE:
            a7r3_astrotracer_set_stroke_mode(val);
            break;
        case PROC_ID_EXT_ASTRO_POL:
            a7r3_astrotracer_set_axis_pol(val);
            break;
        case PROC_ID_EXT_DEXP_ENABLE:
            a7r3_dexp_set_enabled(val == 1 ? 1 : 0);
            break;
        case PROC_ID_EXT_DEXP_BLEND:
            a7r3_dexp_set_blend_mode(val);
            break;
        case PROC_ID_EXT_DEXP_GHOST:
            a7r3_dexp_set_ghost_idx(val);
            break;
        case PROC_ID_EXT_DEXP_QUALITY:
            a7r3_dexp_set_quality_idx(val);
            break;
        case PROC_ID_EXT_DEXP_HIDEKEY:
            a7r3_dexp_set_hide_key(val);
            break;
        case PROC_ID_EXT_WB_MODE:
            a7r3_wb_ext_set_mode(val);
            break;
        case PROC_ID_EXT_WB_LOCK:
            a7r3_wb_ext_set_lock_mode(val);
            break;
        case PROC_ID_EXT_WB_DAMP:
            a7r3_wb_ext_set_damping(val);
            break;
        case PROC_ID_EXT_WB_SAMPLE:
            a7r3_wb_ext_set_box_overlay(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_WB_SHORTCUT:
            a7r3_wb_ext_set_shortcut(val);
            break;
        case PROC_ID_EXT_WB_TAKEOVER:
            a7r3_wb_ext_set_takeover_wb(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_WB_WP_ASSIST:
            a7r3_wb_ext_set_wp_assist(val);
            break;
        case PROC_ID_EXT_WB_CLAMP:
            a7r3_wb_ext_set_awb_clamp(val);
            break;
        case PROC_ID_EXT_WB_ZWARM:
            a7r3_wb_ext_set_zone_warm((val - 2) * 10);
            break;
        case PROC_ID_EXT_WB_ZMID:
            a7r3_wb_ext_set_zone_mid_gm((val - 2) * 4);
            break;
        case PROC_ID_EXT_WB_ZCOOL:
            a7r3_wb_ext_set_zone_cool((val - 2) * 10);
            break;
        case PROC_ID_EXT_WB_BOX_POS: {
            static const uint16_t bx[A7R3_WB_UI_BOX_CNT] = { 256u, 96u, 416u, 256u, 256u };
            static const uint16_t by[A7R3_WB_UI_BOX_CNT] = { 149u, 149u, 149u, 54u, 244u };
            if (val < 0 || val >= A7R3_WB_UI_BOX_CNT) val = 0;
            g_wb_box_idx = val;
            a7r3_wb_ext_set_box(bx[val], by[val], 80u, 80u);
            break;
        }
        case PROC_ID_EXT_WB_KELVIN: {
            static const int ks[A7R3_WB_UI_K_CNT] = {
                1500, 2000, 2500, 3200, 4000, 5500, 6500, 8000, 10000, 12500, 15000
            };
            if (val < 0 || val >= A7R3_WB_UI_K_CNT) val = 5;
            a7r3_wb_ext_set_kelvin(ks[val], a7r3_wb_ext_get_tint());
            break;
        }
        case PROC_ID_EXT_WB_TINT: {
            static const int ts[A7R3_WB_UI_TINT_CNT] = { -10, -6, -3, 0, 3, 6, 10 };
            if (val < 0 || val >= A7R3_WB_UI_TINT_CNT) val = 3;
            a7r3_wb_ext_set_kelvin(a7r3_wb_ext_get_kelvin(), ts[val]);
            break;
        }
        case PROC_ID_EXT_WB_STRB_R: {
            static const int ps[A7R3_WB_UI_STRB_CNT] = { -30, -20, -10, 0, 10, 20, 30 };
            int r = 0, b = 0, a = 0;
            if (val < 0 || val >= A7R3_WB_UI_STRB_CNT) val = 3;
            a7r3_wb_ext_get_flash_bias(&r, &b, &a);
            a7r3_wb_ext_set_flash_bias(ps[val], b, a);
            break;
        }
        case PROC_ID_EXT_WB_STRB_B: {
            static const int ps[A7R3_WB_UI_STRB_CNT] = { -30, -20, -10, 0, 10, 20, 30 };
            int r = 0, b = 0, a = 0;
            if (val < 0 || val >= A7R3_WB_UI_STRB_CNT) val = 3;
            a7r3_wb_ext_get_flash_bias(&r, &b, &a);
            a7r3_wb_ext_set_flash_bias(r, ps[val], a);
            break;
        }
        case PROC_ID_EXT_MENU_TOUCH:
            a7r3_menu_touch_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_SFX_ENABLE:
            a7r3_shutter_sfx_set_mode(val);
            break;
        case PROC_ID_EXT_SFX_VOL:
            a7r3_shutter_sfx_set_volume(val);
            break;
        case PROC_ID_EXT_SFX_SELECT:
            if (val >= a7r3_shutter_sfx_count()) {
                int cnt = a7r3_shutter_sfx_rescan_sd_sync();
                format_scan_strings(cnt);
                a7r3_shutter_sfx_select(0);
            } else {
                a7r3_shutter_sfx_select(val);
            }
            break;
        case PROC_ID_EXT_SFX_RESCAN:
            return 1;
        case PROC_ID_EXT_FRAME_MASK:
            a7r3_frame_mask_set_ratio(val);
            break;
        case PROC_ID_EXT_FRAME_MASK_STYLE:
            a7r3_frame_mask_set_style(val);
            break;
        case PROC_ID_EXT_LUT_SELECT:
            if (val >= a7r3_lut_count()) {
                int cnt = a7r3_lut_rescan_sd_sync();
                format_lut_scan_strings(cnt);
                a7r3_lut_select(0);
            } else {
                a7r3_lut_select(val);
            }
            break;
        case PROC_ID_EXT_LUT_STRENGTH:
            a7r3_lut_set_strength(val);
            break;
        case PROC_ID_EXT_LUT_CONTRAST:
            a7r3_lut_set_contrast(val);
            break;
        case PROC_ID_EXT_LUT_SAT:
            a7r3_lut_set_sat(val);
            break;
        case PROC_ID_EXT_LUT_FADE:
            a7r3_lut_set_fade(val);
            break;
        case PROC_ID_EXT_LUT_RESCAN:
            return 1;
        case PROC_ID_EXT_BULB14:
            a7r3_bulb14_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_ASPECT43:
            a7r3_aspect43_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_WIFI5G:
            a7r3_wifi5g_set_mode(val);
            break;
        case PROC_ID_EXT_LUT_HIGHLIGHTS:
            a7r3_lut_set_highlights(val);
            break;
        case PROC_ID_EXT_LUT_SHADOWS:
            a7r3_lut_set_shadows(val);
            break;
        case PROC_ID_EXT_LUT_PACK:
            a7r3_lut_pack_select(val);
            break;
        case PROC_ID_EXT_FB_SHOTS:
            a7r3_focus_bracket_set_shots_idx(val);
            break;
        case PROC_ID_EXT_FB_STEP:
            a7r3_focus_bracket_set_step_idx(val);
            break;
        case PROC_ID_EXT_FB_DIR:
            a7r3_focus_bracket_set_dir(val);
            break;
        case PROC_ID_EXT_FB_RETURN:
            a7r3_focus_bracket_set_auto_return(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_FB_GROUP:
            a7r3_focus_bracket_set_group_photos(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_FB_HUD:
            a7r3_focus_bracket_set_hud_sticky(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_FB_SHORTCUT:
            if (val != 0 && a7r3_lut_view_get_shortcut() == val)
                a7r3_lut_view_set_shortcut(A7R3_LUTVIEW_SHORTCUT_OFF);
            if (val != 0 && a7r3_display_cal_get_shortcut() == val)
                a7r3_display_cal_set_shortcut(A7R3_DCAL_SHORTCUT_OFF);
            if (val != 0 && a7r3_ev_dial_get_hold_key() == val)
                a7r3_ev_dial_set_hold_key(A7R3_EV_HOLD_OFF);
            if (val != 0 && a7r3_radial_menu_get_shortcut() == val)
                a7r3_radial_menu_set_shortcut(A7R3_RADIAL_SHORTCUT_OFF);
            a7r3_focus_bracket_view_set_shortcut(val);
            break;
        case PROC_ID_EXT_VID_ENABLE:
            a7r3_video_mod_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_VID_OS_MODE:
            a7r3_video_mod_set_os_mode(val);
            break;
        case PROC_ID_EXT_VID_GOP_MODE:
            a7r3_video_mod_set_gop_mode(val);
            break;
        case PROC_ID_EXT_VID_MAX_TIER:
            a7r3_video_mod_set_max_tier(val);
            break;
        case PROC_ID_EXT_VID_CODEC:
            a7r3_video_mod_set_codec(val);
            break;
        case PROC_ID_EXT_VID_CHROMA:
            a7r3_video_mod_set_chroma(val);
            break;
        case PROC_ID_EXT_VID_NR_MODE:
            a7r3_video_mod_set_nr_mode(val);
            break;
        case PROC_ID_EXT_VID_DCV:
            a7r3_video_mod_set_dcv_mode(val);
            break;
        case PROC_ID_EXT_REC_FRAME:
            a7r3_frame_mask_set_rec_frame(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_REAR_LCD60:
            a7r3_rear_lcd60_set_enabled(val == 0 ? 1 : 0, 1);
            break;
        case PROC_ID_EXT_PTP_RAW:
            a7r3_ptp_raw_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_LAEA5:
            a7r3_laea5_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_PIXEL_BIN:
            a7r3_pixel_bin_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_FTP_SYNC:
            a7r3_ftp_sync_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_FTP_MODE:
            a7r3_ftp_sync_set_mode(val);
            break;
        case PROC_ID_EXT_AED_MODEL:
            if (val == 0) {
                int n = a7r3_aed_switcher_scan();
                char t[28] = "AED SCAN: ";
                unsigned p = 10u;
                if (n < 0) n = 0;
                if (n > A7R3_AED_MAX_MODELS) n = A7R3_AED_MAX_MODELS;
                g_grp_shoot_nodes[8].count = 2 + n;
                if (n >= 10) t[p++] = (char)('0' + (n / 10));
                t[p++] = (char)('0' + (n % 10));
                t[p++] = ' '; t[p++] = 'O'; t[p++] = 'K'; t[p] = '\0';
                a7r3_fb_toast_show(t, 2000u);
            } else {
                (void)a7r3_aed_switcher_set_slot(val - 1);
            }
            return 1; /* pure-RAM runtime switch, do not auto-save to flash/cfg */
        case PROC_ID_EXT_AED_BOOST:
            a7r3_aed_boost_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_ENABLE:
            a7r3_dof_hud_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_POS:
            a7r3_dof_hud_set_pos(val);
            break;
        case PROC_ID_EXT_DOF_STYLE:
            a7r3_dof_hud_set_style(val);
            break;
        case PROC_ID_EXT_DOF_FOCAL:
            a7r3_dof_hud_set_item(A7R3_DOFHUD_BIT_FOCAL, val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_DIST:
            a7r3_dof_hud_set_item(A7R3_DOFHUD_BIT_DIST, val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_RANGE:
            a7r3_dof_hud_set_item(A7R3_DOFHUD_BIT_DOF, val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_HYPER:
            a7r3_dof_hud_set_item(A7R3_DOFHUD_BIT_HYPER, val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_MAG:
            a7r3_dof_hud_set_item(A7R3_DOFHUD_BIT_MAG, val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DOF_BAR:
            a7r3_dof_hud_set_item(A7R3_DOFHUD_BIT_BAR, val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_RAWOV_ALL:
        case PROC_ID_EXT_RAWOV_PGA:
        case PROC_ID_EXT_RAWOV_LIM28:
        case PROC_ID_EXT_RAWOV_SHD:
        case PROC_ID_EXT_RAWOV_LGA:
        case PROC_ID_EXT_RAWOV_MXCM:
            a7r3_raw_overrides_set(rawov_bits(proc_id), val == 0 ? 1 : 0);
            rawov_sync_rows();
            return 1; /* not a saved setting: no config write */
        case PROC_ID_EXT_DISPLAY_CAL:
            a7r3_display_cal_set_preset(val);
            break;
        case PROC_ID_EXT_PERF_FIX:
            a7r3_perf_fix_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_LUT_SHORTCUT:
            if (val != 0 && a7r3_display_cal_get_shortcut() == val)
                a7r3_display_cal_set_shortcut(A7R3_DCAL_SHORTCUT_OFF);
            if (val != 0 && a7r3_ev_dial_get_hold_key() == val)
                a7r3_ev_dial_set_hold_key(A7R3_EV_HOLD_OFF);
            if (val != 0 && a7r3_focus_bracket_view_get_shortcut() == val)
                a7r3_focus_bracket_view_set_shortcut(A7R3_FBVIEW_SHORTCUT_OFF);
            if (val != 0 && a7r3_radial_menu_get_shortcut() == val)
                a7r3_radial_menu_set_shortcut(A7R3_RADIAL_SHORTCUT_OFF);
            a7r3_lut_view_set_shortcut(val);
            break;
        case PROC_ID_EXT_LUT_SIDE:
            a7r3_lut_view_set_side(val);
            break;
        case PROC_ID_EXT_LUT_S1_EXIT:
            a7r3_lut_view_set_s1_exit(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_DCAL_SHORTCUT:
            if (val != 0 && a7r3_lut_view_get_shortcut() == val)
                a7r3_lut_view_set_shortcut(A7R3_LUTVIEW_SHORTCUT_OFF);
            if (val != 0 && a7r3_ev_dial_get_hold_key() == val)
                a7r3_ev_dial_set_hold_key(A7R3_EV_HOLD_OFF);
            if (val != 0 && a7r3_focus_bracket_view_get_shortcut() == val)
                a7r3_focus_bracket_view_set_shortcut(A7R3_FBVIEW_SHORTCUT_OFF);
            if (val != 0 && a7r3_radial_menu_get_shortcut() == val)
                a7r3_radial_menu_set_shortcut(A7R3_RADIAL_SHORTCUT_OFF);
            a7r3_display_cal_set_shortcut(val);
            break;
        case PROC_ID_EXT_EV_HOLD_KEY:
            if (val >= 1 && val <= 6) {
                if (a7r3_lut_view_get_shortcut() == val)
                    a7r3_lut_view_set_shortcut(A7R3_LUTVIEW_SHORTCUT_OFF);
                if (a7r3_display_cal_get_shortcut() == val)
                    a7r3_display_cal_set_shortcut(A7R3_DCAL_SHORTCUT_OFF);
                if (a7r3_focus_bracket_view_get_shortcut() == val)
                    a7r3_focus_bracket_view_set_shortcut(A7R3_FBVIEW_SHORTCUT_OFF);
                if (a7r3_radial_menu_get_shortcut() == val)
                    a7r3_radial_menu_set_shortcut(A7R3_RADIAL_SHORTCUT_OFF);
            }
            a7r3_ev_dial_set_hold_key(val);
            break;
        case PROC_ID_EXT_DCAL_SIDE:
            a7r3_display_cal_set_side(val);
            break;
        case PROC_ID_EXT_DCAL_S1_EXIT:
            a7r3_display_cal_set_s1_exit(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_STAPLE:
            a7r3_staple_track_set_enabled(val == 0 ? 1 : 0);
            break;
        case PROC_ID_EXT_CFG_AUTOSAVE:
            a7r3_config_set_auto_save(val == 0 ? 1 : 0);
            a7r3_config_mark_dirty_force();
            return 1;
        case PROC_ID_EXT_UI_LANG:
            if (val < 0 || val >= (int)A7R3_LANG_COUNT)
                return 1;
            a7r3_i18n_set_lang((unsigned)val);
            a7r3_config_mark_dirty_force();
            return 1;
        case PROC_ID_EXT_LONG_EXP:
            a7r3_long_exp_set_preset(val);
            break;
        case PROC_ID_EXT_LUT_MODE:
            a7r3_lut_set_mode(val);
            break;
        default:
            if (proc_id >= PROC_ID_EXT_DCAL_TEMP && proc_id <= PROC_ID_EXT_DCAL_BGAIN) {
                a7r3_display_cal_set_param(proc_id - PROC_ID_EXT_DCAL_TEMP,
                                           (val - 10) * A7R3_DCAL_NATIVE_STEP);
                break;
            }
            return 1;
        }
        a7r3_config_mark_dirty();
        return 1;
    }
    a7r3_log_hex("SDK_NATIVE_SET=",
                 ((unsigned long)((unsigned)proc_id & 0xffffu) << 16) |
                 ((unsigned)val & 0xffffu));
    return g_real_set_value(mgr, proc_id, val);
}

static int is_dcal_proc(int proc_id)
{
    return (proc_id == PROC_ID_EXT_DISPLAY_CAL ||
            (proc_id >= PROC_ID_EXT_DCAL_SUBMENU && proc_id <= PROC_ID_EXT_DCAL_S1_EXIT) ||
            proc_id == PROC_ID_EXT_DCAL_OPEN_TONE ||
            proc_id == PROC_ID_EXT_DCAL_OPEN_BASIC);
}

static int is_lutview_proc(int proc_id)
{
    return (proc_id == PROC_ID_EXT_LUT_LIVE_PICK ||
            proc_id == PROC_ID_EXT_LUT_SHORTCUT ||
            proc_id == PROC_ID_EXT_LUT_SIDE ||
            proc_id == PROC_ID_EXT_LUT_S1_EXIT);
}

__attribute__((noinline))
static int mgr_is_grayout_hook(void *mgr, int proc_id)
{
    if (proc_id == PROC_ID_EXT_DUAL_HUD && !a7r3_dual_hud_has_payload())
        return 1;
    if (is_lut_proc(proc_id) && !a7r3_lut_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_BULB14 && !a7r3_bulb14_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_ASPECT43 && !a7r3_aspect43_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_STAPLE && !a7r3_staple_track_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_WIFI5G && !a7r3_wifi5g_is_ready())
        return 1;
    if (is_fb_proc(proc_id) && !a7r3_focus_bracket_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_RADIAL_SHORTCUT && !a7r3_radial_menu_is_ready())
        return 1;
    if (is_vid_proc_grayout(proc_id))
        return 1;
    if (proc_id == PROC_ID_EXT_REAR_LCD60 && !a7r3_rear_lcd60_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_PTP_RAW && !a7r3_ptp_raw_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_LAEA5 && !a7r3_laea5_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_PIXEL_BIN && !a7r3_pixel_bin_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_AED_BOOST && !a7r3_aed_boost_is_ready())
        return 1;
    if (proc_id >= PROC_ID_EXT_DOF_ENABLE && proc_id <= PROC_ID_EXT_DOF_SUBMENU &&
        !a7r3_dof_hud_is_ready())
        return 1;
    if (is_rawov_proc(proc_id) && !a7r3_raw_overrides_is_ready())
        return 1;
    if (is_dcal_proc(proc_id) && !a7r3_display_cal_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_PERF_FIX && !a7r3_perf_fix_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_LONG_EXP && !a7r3_long_exp_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_LIRO_MENU && !a7r3_liro_menu_ready())
        return 1;
    if (proc_id >= PROC_ID_EXT_WB_SUBMENU && proc_id <= PROC_ID_EXT_WB_ZCOOL &&
        !a7r3_wb_ext_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_GYRO_LOG && !a7r3_gyro_log_is_ready())
        return 1;
    if ((proc_id == PROC_ID_EXT_VIS_TRIG_SUBMENU ||
         proc_id == PROC_ID_EXT_VIS_TRIG_MODE ||
         proc_id == PROC_ID_EXT_VIS_TRIG_SENS ||
         proc_id == PROC_ID_EXT_VIS_TRIG_ZONE) &&
        !a7r3_vis_trig_is_ready())
        return 1;
    if (is_astro_proc(proc_id) && !a7r3_astrotracer_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_EV_HOLD_KEY &&
        (!a7r3_ev_dial_is_ready() || !a7r3_input_get_ev_dial_shield()))
        return 1;
    if (is_lutview_proc(proc_id) &&
        (!a7r3_lut_is_ready() || !a7r3_lut_view_is_ready()))
        return 1;
    if (is_ext_proc(proc_id))
        return 0;
    return g_real_is_grayout(mgr, proc_id);
}

__attribute__((noinline))
static int mgr_is_grayout_val_hook(void *mgr, int proc_id, int val)
{
    if (proc_id == PROC_ID_MOVIE_RECORDING_SETTING && a7r3_video_mod_get_enabled())
        return a7r3_video_mod_mgr_is_grayout_val(mgr, g_real_is_grayout_val, val);
    if (proc_id == PROC_ID_EXT_DUAL_HUD && !a7r3_dual_hud_has_payload())
        return 1;
    if (is_lut_proc(proc_id) && !a7r3_lut_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_BULB14 && !a7r3_bulb14_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_ASPECT43 && !a7r3_aspect43_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_STAPLE && !a7r3_staple_track_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_WIFI5G && !a7r3_wifi5g_is_ready())
        return 1;
    if (is_fb_proc(proc_id) && !a7r3_focus_bracket_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_RADIAL_SHORTCUT && !a7r3_radial_menu_is_ready())
        return 1;
    if (is_vid_proc_grayout(proc_id))
        return 1;
    if (proc_id == PROC_ID_EXT_REAR_LCD60 && !a7r3_rear_lcd60_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_PTP_RAW && !a7r3_ptp_raw_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_LAEA5 && !a7r3_laea5_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_PIXEL_BIN && !a7r3_pixel_bin_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_AED_BOOST && !a7r3_aed_boost_is_ready())
        return 1;
    if (proc_id >= PROC_ID_EXT_DOF_ENABLE && proc_id <= PROC_ID_EXT_DOF_SUBMENU &&
        !a7r3_dof_hud_is_ready())
        return 1;
    if (is_rawov_proc(proc_id) && !a7r3_raw_overrides_is_ready())
        return 1;
    if (is_dcal_proc(proc_id) && !a7r3_display_cal_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_PERF_FIX && !a7r3_perf_fix_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_LONG_EXP && !a7r3_long_exp_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_LIRO_MENU && !a7r3_liro_menu_ready())
        return 1;
    if (proc_id >= PROC_ID_EXT_WB_SUBMENU && proc_id <= PROC_ID_EXT_WB_ZCOOL &&
        !a7r3_wb_ext_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_GYRO_LOG && !a7r3_gyro_log_is_ready())
        return 1;
    if ((proc_id == PROC_ID_EXT_VIS_TRIG_SUBMENU ||
         proc_id == PROC_ID_EXT_VIS_TRIG_MODE ||
         proc_id == PROC_ID_EXT_VIS_TRIG_SENS ||
         proc_id == PROC_ID_EXT_VIS_TRIG_ZONE) &&
        !a7r3_vis_trig_is_ready())
        return 1;
    if (is_astro_proc(proc_id) && !a7r3_astrotracer_is_ready())
        return 1;
    if (proc_id == PROC_ID_EXT_EV_HOLD_KEY &&
        (!a7r3_ev_dial_is_ready() || !a7r3_input_get_ev_dial_shield()))
        return 1;
    if (is_lutview_proc(proc_id) &&
        (!a7r3_lut_is_ready() || !a7r3_lut_view_is_ready()))
        return 1;
    if (is_ext_proc(proc_id))
        return 0;
    return g_real_is_grayout_val(mgr, proc_id, val);
}

__attribute__((noinline))
static int mgr_is_disable_hook(void *mgr, int proc_id)
{
    if (is_ext_proc(proc_id))
        return 0;
    return g_real_is_disable(mgr, proc_id);
}

__attribute__((noinline))
static int mgr_is_disable_val_hook(void *mgr, int proc_id, int val)
{
    if (proc_id == PROC_ID_MOVIE_RECORDING_SETTING && a7r3_video_mod_get_enabled())
        return a7r3_video_mod_mgr_is_disable_val(mgr, g_real_is_disable_val, val);
    if (proc_id == PROC_ID_EXT_SFX_SELECT) {
        int cnt = a7r3_shutter_sfx_count();
        int vis = (cnt < 2) ? 2 : cnt;
        return (val >= 0 && val < vis) ? 0 : 1;
    }
    if (proc_id == PROC_ID_EXT_LUT_SELECT) {
        int cnt = a7r3_lut_count();
        int vis = (cnt < 2) ? 2 : cnt;
        return (val >= 0 && val < vis) ? 0 : 1;
    }
    if (proc_id == PROC_ID_EXT_LUT_STRENGTH) {
        int max_cnt = (a7r3_lut_get_abi() == 1) ? 10 : 20;
        return (val >= 0 && val < max_cnt) ? 0 : 1;
    }
    if (proc_id == PROC_ID_EXT_LUT_PACK) {
        int cnt = a7r3_lut_pack_count();
        int vis = cnt + 1; /* extra trailing slot = 刷新LUT包 */
        if (vis > A7R3_LUT_MAX_PACKS)
            vis = A7R3_LUT_MAX_PACKS;
        return (val >= 0 && val < vis) ? 0 : 1;
    }
    if (proc_id == PROC_ID_EXT_LUT_MODE) {
        int caps = a7r3_lut_get_caps();
        if (val > 0 && !(caps & 1))
            return 1;
        if (val == A7R3_LUT_MODE_PP_LOG && !(caps & 4))
            return 1;
        return (val >= 0 && val < A7R3_LUT_MODE_COUNT) ? 0 : 1;
    }
    if (is_ext_proc(proc_id))
        return 0;
    return g_real_is_disable_val(mgr, proc_id, val);
}

__attribute__((noinline))
static int mgr_exec_hook(void *mgr, int proc_id)
{
    if (is_ext_proc(proc_id)) {
        g_mgr_hits++;
        a7r3_log_hex("SDK_TAB7_EXEC=", (unsigned long)(unsigned)proc_id);
        switch (proc_id) {
        case PROC_ID_EXT_SFX_PREVIEW:
            a7r3_shutter_sfx_preview();
            return 1;
        case PROC_ID_EXT_SFX_RESCAN:
            a7r3_shutter_sfx_rescan_sd();
            return 1;
        case PROC_ID_EXT_FB_START:
            a7r3_focus_bracket_start_or_stop();
            return 1;
        case PROC_ID_EXT_FB_VIEW_OPEN:
            a7r3_focus_bracket_view_request_open_from_menu();
            return 1;
        case PROC_ID_EXT_LUT_LIVE_PICK:
            a7r3_lut_view_request_open_from_menu();
            return 1;
        case PROC_ID_EXT_DCAL_LIVE:
            a7r3_display_cal_request_open_from_menu();
            return 1;
        case PROC_ID_EXT_DCAL_OPEN_TONE:
            a7r3_display_cal_request_open_from_menu_page(A7R3_DCAL_PAGE_TONE);
            return 1;
        case PROC_ID_EXT_DCAL_OPEN_BASIC:
            a7r3_display_cal_request_open_from_menu_page(A7R3_DCAL_PAGE_BASIC);
            return 1;
        case PROC_ID_EXT_DEXP_CLEAR:
            a7r3_dexp_cancel_shot1();
            return 1;
        case PROC_ID_EXT_DEXP_BROWSE:
            a7r3_dexp_request_open_browser();
            return 1;
        case PROC_ID_EXT_RADIAL_CFG:
            a7r3_radial_menu_request_cfg_open();
            return 1;
        case PROC_ID_EXT_WB_OPEN_VIEW:
            a7r3_wb_ext_request_open_from_menu();
            return 1;
        case PROC_ID_EXT_WB_CAP_REF:
            a7r3_wb_ext_capture_ref_gain();
            return 1;
        case PROC_ID_EXT_WB_SAVE_SD:
            (void)a7r3_wb_ext_save_preset(1);
            return 1;
        case PROC_ID_EXT_WB_LOAD_SD:
            (void)a7r3_wb_ext_load_preset(1);
            return 1;
        case PROC_ID_EXT_CFG_SAVE:
            a7r3_config_request_save_now();
            return 1;
        case PROC_ID_EXT_AF_LIMIT:
            a7r3_af_limit_open();
            return 1;
        case PROC_ID_EXT_FTP_SCAN:
            a7r3_ftp_sync_trigger_scan();
            return 1;
        case PROC_ID_EXT_FTP_CLEAR:
            a7r3_ftp_sync_clear_queue();
            return 1;
        case PROC_ID_EXT_DCAL_SAVE_SD:
            a7r3_config_request_save_now();
            return 1;
        case PROC_ID_EXT_DCAL_RESET:
            a7r3_display_cal_reset();
            a7r3_config_mark_dirty();
            return 1;
        case PROC_ID_EXT_ASTRO_TEST:
            a7r3_astrotracer_run_self_test();
            return 1;
        case PROC_ID_EXT_RESET_ALL:
            a7r3_input_set_ev_dial_shield(0);
            a7r3_ev_dial_reset();
            a7r3_dual_hud_set_enabled(0);
            a7r3_pb_focus_set_mode(0);
            a7r3_pb_wave_set_mode(0);
            a7r3_lv_wave_set_mode(0);
            a7r3_dexp_set_enabled(0);
            a7r3_menu_touch_set_enabled(0);
            a7r3_frame_mask_set_ratio(0);
            a7r3_frame_mask_set_style(0);
            a7r3_frame_mask_set_rec_frame(0);
            a7r3_wifi5g_reset();
            a7r3_aspect43_reset();
            a7r3_bulb14_reset();
            a7r3_lut_reset();
            a7r3_lut_view_reset();
            a7r3_shutter_sfx_reset();
            a7r3_focus_bracket_reset();
            a7r3_focus_bracket_view_reset();
            a7r3_radial_menu_reset();
            a7r3_video_mod_reset();
            a7r3_display_cal_reset();
            a7r3_display_cal_set_shortcut(A7R3_DCAL_SHORTCUT_OFF);
            a7r3_display_cal_set_side(A7R3_DCAL_SIDE_LEFT);
            a7r3_display_cal_set_s1_exit(1);
            a7r3_perf_fix_reset();
            a7r3_rear_lcd60_reset();
            a7r3_staple_track_reset();
            a7r3_long_exp_reset();
            a7r3_wb_ext_reset();
            a7r3_ptp_raw_reset();
            a7r3_gyro_log_set_enabled(0);
            a7r3_vis_trig_reset();
            a7r3_raw_overrides_reset();
            a7r3_aed_boost_reset();
            a7r3_dof_hud_reset();
            a7r3_astrotracer_reset();
            a7r3_config_mark_dirty();
            return 1;
        default:
            return 1;
        }
    }
    return g_real_exec(mgr, proc_id);
}

/* =========================================================================
 * Public Install / Remove / Diagnostics
 * ========================================================================= */

int a7r3_native_tab7_install(void)
{
    unsigned long vu2_base, obj_base;
    struct cmn_setting_node *root;
    volatile unsigned char *mgr_guard;
    volatile unsigned long *mgr_inst;
    volatile unsigned long *mlt_slot;
    volatile unsigned long *text_slot;
    const unsigned long *orig_mgr_vt;
    unsigned i;

    if (g_tab7_installed)
        return 0;

    vu2_base = a7r3_mod_base("/viewUnified2.so");
    obj_base = a7r3_mod_base("/libObj.so");
    if (!vu2_base || !obj_base) {
        a7r3_log_str("SDK_TAB7_NO_MOD\n");
        return -1;
    }
    g_vu2_base = vu2_base;
    g_obj_base = obj_base;
    g_icon_set_scaling = (gen_icon_set_bool_fn)(obj_base + LIBOBJ_ICON_SET_SCALING);
    g_icon_set_filter  = (gen_icon_set_bool_fn)(obj_base + LIBOBJ_ICON_SET_FILTER);

    {
        res_get_img_size_fn get_sz = (res_get_img_size_fn)(obj_base + LIBOBJ_RES_GET_IMG_SIZE);
        uint16_t bg_w = 0u, bg_h = 0u, ref_w = 0u, ref_h = 0u;
        g_tab7_fg_w = 0u;
        g_tab7_fg_h = 0u;
        get_sz(SONY_TAB7_BG_NORM, &bg_w, &bg_h);
        get_sz(SONY_TAB7_FG_ICON, &g_tab7_fg_w, &g_tab7_fg_h);
        get_sz(0x020cc117u, &ref_w, &ref_h);
        a7r3_log_hex("SDK_TAB7_BG_SZ=", ((unsigned long)bg_w << 16) | bg_h);
        a7r3_log_hex("SDK_TAB7_FG_SZ=", ((unsigned long)g_tab7_fg_w << 16) | g_tab7_fg_h);
        a7r3_log_hex("SDK_TAB7_REF_SZ=", ((unsigned long)ref_w << 16) | ref_h);
    }

    /* 1. Verify CmnViewSettingNode menu root */
    root = (struct cmn_setting_node *)(vu2_base + VU2_MENU_ROOT_OFF);
    if (!a7r3_pm_writable(root, sizeof(*root)) ||
        root->count != 6 || !root->children ||
        !a7r3_pm_readable(root->children, 6u * sizeof(void *))) {
        a7r3_log_str("SDK_TAB7_BAD_ROOT\n");
        return -2;
    }

    /* 2. Hook TextSprite::SetString(res_id) GOT in libObj.so */
    text_slot = (volatile unsigned long *)(obj_base + LIBOBJ_TEXT_SETSTR_ID_GOT);
    if (!a7r3_pm_writable((const void *)text_slot, 4u)) {
        a7r3_log_str("SDK_TAB7_BAD_TEXT_GOT\n");
        return -3;
    }
    g_orig_text_setstr_got = *text_slot;
    /* Chain prior TextSprite::SetString hook (e.g. A7R3PRE.SO renaming CertificationLogo). */
    if (g_orig_text_setstr_got != 0UL &&
        g_orig_text_setstr_got != (unsigned long)(uintptr_t)&tab7_text_setstr_hook)
        g_real_text_setstr_id = (text_setstr_id_fn)g_orig_text_setstr_got;
    else
        g_real_text_setstr_id = (text_setstr_id_fn)(obj_base + LIBOBJ_TEXT_SETSTR_ID_REAL);
    g_real_text_setstr_cstr = (text_setstr_cstr_fn)(obj_base + LIBOBJ_TEXT_SETSTR_CSTR_REAL);
    a7r3_dsb();
    *text_slot = (unsigned long)(uintptr_t)&tab7_text_setstr_hook;
    a7r3_dsb();
    g_text_setstr_got = text_slot;
    a7r3_log_hex("SDK_TAB7_TEXT_HOOK=", 1UL);

    /* 3. Hook CmnViewProcessDataMgr singleton vptr in viewUnified2.so */
    mgr_guard = (volatile unsigned char *)(vu2_base + VU2_PROC_MGR_GUARD);
    mgr_inst  = (volatile unsigned long *)(vu2_base + VU2_PROC_MGR_INST);
    if (!a7r3_pm_readable((const void *)mgr_guard, 8u) ||
        (*mgr_guard & 1u) == 0u ||
        !a7r3_pm_writable((const void *)mgr_inst, 4u) ||
        *mgr_inst != (vu2_base + VU2_PROC_MGR_VPTR)) {
        a7r3_log_hex("SDK_TAB7_MGR_ERR=", a7r3_pm_readable((const void *)mgr_inst, 4u) ? *mgr_inst : 0UL);
        a7r3_native_tab7_remove();
        return -4;
    }
    orig_mgr_vt = (const unsigned long *)(vu2_base + VU2_PROC_MGR_VPTR - 8UL);
    if (!a7r3_pm_readable(orig_mgr_vt, PROC_MGR_VT_COPY_WORDS * 4u)) {
        a7r3_native_tab7_remove();
        return -4;
    }
    for (i = 0u; i < PROC_MGR_VT_COPY_WORDS; i++)
        g_mgr_vt_raw[i] = orig_mgr_vt[i];

    g_real_get_value      = (mgr_get_value_fn)orig_mgr_vt[2u + 3u];
    g_real_is_grayout     = (mgr_query_fn)    orig_mgr_vt[2u + 9u];
    g_real_is_grayout_val = (mgr_query_val_fn)orig_mgr_vt[2u + 11u];
    g_real_is_disable     = (mgr_query_fn)    orig_mgr_vt[2u + 13u];
    g_real_is_disable_val = (mgr_query_val_fn)orig_mgr_vt[2u + 14u];
    g_real_set_value      = (mgr_set_value_fn)orig_mgr_vt[2u + 17u];
    g_real_exec           = (mgr_exec_fn)     orig_mgr_vt[2u + 21u];

    g_mgr_vt_raw[2u + 3u]  = (unsigned long)(uintptr_t)&mgr_get_value_hook;
    g_mgr_vt_raw[2u + 9u]  = (unsigned long)(uintptr_t)&mgr_is_grayout_hook;
    g_mgr_vt_raw[2u + 11u] = (unsigned long)(uintptr_t)&mgr_is_grayout_val_hook;
    g_mgr_vt_raw[2u + 13u] = (unsigned long)(uintptr_t)&mgr_is_disable_hook;
    g_mgr_vt_raw[2u + 14u] = (unsigned long)(uintptr_t)&mgr_is_disable_val_hook;
    g_mgr_vt_raw[2u + 17u] = (unsigned long)(uintptr_t)&mgr_set_value_hook;
    g_mgr_vt_raw[2u + 21u] = (unsigned long)(uintptr_t)&mgr_exec_hook;

    g_orig_mgr_vptr = *mgr_inst;
    g_mgr_vptr_slot = mgr_inst;
    a7r3_dsb();
    *mgr_inst = (unsigned long)(uintptr_t)&g_mgr_vt_raw[2];
    a7r3_dsb();
    a7r3_log_hex("SDK_TAB7_MGR_HOOK=", 1UL);

    /* 4. Hook PAS_MenuListTab layout updater vtable slot */
    mlt_slot = (volatile unsigned long *)(vu2_base + VU2_MLT_UPDATE_SLOT);
    if (!a7r3_pm_writable((const void *)mlt_slot, 4u) ||
        *mlt_slot != (vu2_base + VU2_MLT_UPDATE_REAL)) {
        a7r3_log_hex("SDK_TAB7_MLT_MISMATCH=", a7r3_pm_readable((const void *)mlt_slot, 4u) ? *mlt_slot : 0UL);
        a7r3_native_tab7_remove();
        return -5;
    }
    g_orig_mlt_update = *mlt_slot;
    g_real_mlt_update = (mlt_update_fn)(vu2_base + VU2_MLT_UPDATE_REAL);
    g_mlt_place_wgt = (mlt_place_wgt_fn)(vu2_base + VU2_MLT_PLACE_WGT_REAL);
    g_mlt_get_row_cnt = (mlt_get_row_cnt_fn)(vu2_base + VU2_MLT_GET_ROW_CNT_REAL);
    a7r3_dsb();
    *mlt_slot = (unsigned long)(uintptr_t)&tab7_mlt_update_hook;
    a7r3_dsb();
    g_mlt_update_slot = mlt_slot;
    a7r3_log_hex("SDK_TAB7_MLT_HOOK=", 1UL);

    /* 4b. Hook PAS_MenuListPopup::openMenuPopup GOT in viewUnified2.so */
    {
        volatile unsigned long *pop_slot =
            (volatile unsigned long *)(vu2_base + VU2_POPUP_OPEN_GOT);
        unsigned long cur_pop = 0UL;
        if (!a7r3_pm_writable((const void *)pop_slot, 4u)) {
            a7r3_log_hex("SDK_TAB7_POPUP_MISMATCH=", 0UL);
            a7r3_native_tab7_remove();
            return -6;
        }
        cur_pop = *pop_slot;
        /* R_ARM_JUMP_SLOT may still point to .plt[0] before first popup open on cold boot. */
        if (cur_pop != (vu2_base + VU2_POPUP_OPEN_REAL) &&
            cur_pop != (vu2_base + VU2_POPUP_OPEN_PLT0)) {
            a7r3_log_hex("SDK_TAB7_POPUP_MISMATCH=", cur_pop);
            a7r3_native_tab7_remove();
            return -6;
        }
        g_orig_popup_open_got = cur_pop;
        g_real_popup_open = (popup_open_fn)(uintptr_t)(vu2_base + VU2_POPUP_OPEN_REAL);
        a7r3_dsb();
        *pop_slot = (unsigned long)(uintptr_t)&tab7_popup_open_hook;
        a7r3_dsb();
        g_popup_open_got = pop_slot;
        a7r3_log_hex("SDK_TAB7_POPUP_HOOK=", 1UL);
    }

    /* 5. Build native sub-tree & extend menu root from 6 to 7 tabs */
    build_native_tree_nodes(root->vptr);
    for (i = 0u; i < 6u; i++)
        g_root_children7[i] = root->children[i];
    g_root_children7[6] = &g_tab7_node;

    g_orig_root_children = root->children;
    g_orig_root_count = root->count;
    g_root_node = root;

    a7r3_dsb();
    root->children = g_root_children7;
    a7r3_dsb();
    root->count = 7;
    a7r3_dsb();

    g_tab7_installed = 1;
    a7r3_aspect43_on_menu_root(root);
    a7r3_video_mod_on_menu_root(root);
    a7r3_log_hex("SDK_TAB7_INSTALLED=", 1UL);
    return 0;
}

void a7r3_native_tab7_remove(void)
{
    if (g_root_node && g_orig_root_children) {
        if (g_root_node->selected >= 6)
            g_root_node->selected = 0;
        g_root_node->count = g_orig_root_count;
        a7r3_dsb();
        g_root_node->children = g_orig_root_children;
        a7r3_dsb();
        g_root_node = NULL;
        g_orig_root_children = NULL;
    }

    if (g_popup_open_got) {
        *g_popup_open_got = g_orig_popup_open_got;
        g_popup_open_got = NULL;
    }
    g_last_mlt = NULL;
    g_last_popup = NULL;
    g_scan_popup_opening = 0;

    if (g_mlt_update_slot) {
        *g_mlt_update_slot = g_orig_mlt_update;
        g_mlt_update_slot = NULL;
    }
    if (g_mgr_vptr_slot) {
        *g_mgr_vptr_slot = g_orig_mgr_vptr;
        g_mgr_vptr_slot = NULL;
    }
    if (g_text_setstr_got) {
        *g_text_setstr_got = g_orig_text_setstr_got;
        g_text_setstr_got = NULL;
    }

    a7r3_dsb();
    a7r3_nanosleep_ms(30u);

    if (g_tab7_installed) {
        a7r3_log_hex("SDK_TAB7_RESTORED=", 1UL);
        g_tab7_installed = 0;
    }
}

int a7r3_native_tab7_take_stats(unsigned *out_mlt_hits, unsigned *out_mgr_hits,
                                unsigned *out_text_hits)
{
    unsigned m = g_mlt_hits;
    unsigned g = g_mgr_hits;
    unsigned t = g_text_hits;
    if (m == g_last_mlt_hits && g == g_last_mgr_hits && t == g_last_text_hits)
        return 0;
    g_last_mlt_hits = m;
    g_last_mgr_hits = g;
    g_last_text_hits = t;
    if (out_mlt_hits)
        *out_mlt_hits = m;
    if (out_mgr_hits)
        *out_mgr_hits = g;
    if (out_text_hits)
        *out_text_hits = t;
    return 1;
}

/* Directly read/write a native camera setting value through the hooked
 * CmnViewProcessDataMgr (same path the native settings menu uses).
 * Returns the original manager function's result (non-zero on success). */
int a7r3_native_tab7_get_native_value(int proc_id, int *out_val)
{
    if (!g_real_get_value || !g_last_native_mgr || !out_val)
        return 0;
    return g_real_get_value(g_last_native_mgr, proc_id, out_val);
}

int a7r3_native_tab7_set_native_value(int proc_id, int val)
{
    if (!g_real_set_value || !g_last_native_mgr)
        return 0;
    return g_real_set_value(g_last_native_mgr, proc_id, val);
}
