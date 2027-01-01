/* Shared A7R3 v3.10 Pure-RAM Native Aspect Ratio data:
 *  - Native 4:3 (aspect=1, verified on real shutter)
 *  - 1:1 multiplexed onto 4:3 (aspect=1 + a11=1, avoids unimplemented RTOS aspect==3 path)
 *  - 2.35:1 multiplexed onto 16:9 (aspect=0 + a235=1, verified on real shutter)
 */
#ifndef A7R3_ASPECT43_DATA_H
#define A7R3_ASPECT43_DATA_H

#include <stdint.h>

/* Verified A7R3 v3.10 av-cam.bin (base 0x635c6000) addresses */
#define A7R3_SA_ASPECT_VA          0x635dcb22u /* SA_PARAM_ASPECT_RATIO_SET_FIELD */
#define A7R3_SA_ASPECT_LEN         8u
#define A7R3_SA_ASPECT_HW_VA       0x635dcb26u /* bne +0x54 (0xd128) -> bhi +0x54 (0xd828) */
#define A7R3_SA_ASPECT_HW_ORIG     0xd128u
#define A7R3_SA_ASPECT_HW_PATCH    0xd828u

/* BaseCrop table rows @ 0x646db2c0 (5 rows x 24B = 3 x { id, dims }) */
#define A7R3_BASECROP_169_VA       0x646db2d8u /* row 1: 16:9 (multiplexed with 2.35:1) */
#define A7R3_BASECROP_43_VA        0x646db320u /* row 4: 4:3  (multiplexed with 1:1) */
#define A7R3_BASECROP_43_LEN       24u

#define A7R3_BACKUP_READ_VA        0x635e470cu /* RTOS BackupRead wrapper */
#define A7R3_BACKUP_READ_LEN       20u
#define A7R3_BACKUP_READ_GOT_PTR   0x6472de14u

/* Verified A7R3 v3.10 LiveView EE SyncRCCalc BaseCrop wrapper (sole caller: 0x635d72c8).
 * Hooking this keeps LiveView sensor readout at unstretched stock 16:9 / 4:3 while
 * CaptureUtilityRC (0x63911876 -> 0x6390c514) still captures native 2.35:1 / 1:1 JPEGs. */
#define A7R3_LV_BASECROP_VA        0x63d2d958u
#define A7R3_LV_BASECROP_LEN       24u
#define A7R3_BASECROP_READ_FN      0x6390c515u /* Thumb: int(uint16_t *out_wh, u32 aspect, u32 size) */

/* Verified A7R3 v3.10 AutoReview & AfterView hardware RC resize hooks:
 *  - A7R3_RESIZE_FILL_VA (0x63903a1c): Resize+Fill helper (r2==8, fill_yuv==NULL)
 *  - A7R3_RC_RESIZE_VA   (0x63910ea4): AfterViewContRcStart_DstRc (LR 0x6390f3d9) & _Dst (0x6390f589)
 *  - A7R3_AR_STAGE_VA    (0x63904210): Stage_RchRcv_Resize_AutoReview (LCD/EVF+HDMI pure-black fill) */
#define A7R3_RESIZE_FILL_VA        0x63903a1cu
#define A7R3_RESIZE_FILL_LEN       12u
#define A7R3_RC_RESIZE_VA          0x63910ea4u
#define A7R3_RC_RESIZE_LEN         12u
#define A7R3_AR_STAGE_VA           0x63904210u
#define A7R3_AR_STAGE_LEN          12u

#define A7R3_STILL_FMT_DIM_VA      0x645f8048u /* u16 w, u16 h */
#define A7R3_STILL_FMT_ASPECT_VA   0x645f8058u /* u32 aspect (0=16:9,1=4:3,2=3:2) */

#define A7R3_ASPECT43_BACKUP_COUNT  47u /* 4:3: 6 Canvas + 3 BaseCrop + 2 BufKB + 36 Est */
#define A7R3_ASPECT11_BACKUP_COUNT  45u /* 1:1 overlay on 4:3 row: 6 Canvas + 3 BaseCrop + 36 Est */
#define A7R3_ASPECT235_BACKUP_COUNT 45u /* 2.35:1 overlay on 16:9 row: 6 Canvas + 3 BaseCrop + 36 Est */

static const unsigned char A7R3_SA_ASPECT_ORIG[A7R3_SA_ASPECT_LEN] = {
    0x12, 0xb1, 0x02, 0x2a, 0x28, 0xd1, 0x10, 0xe0
};

static const unsigned char A7R3_SA_ASPECT_PATCH[A7R3_SA_ASPECT_LEN] = {
    0x12, 0xb1, 0x02, 0x2a, 0x28, 0xd8, 0x10, 0xe0
};

static const unsigned char A7R3_BACKUP_READ_ORIG[A7R3_BACKUP_READ_LEN] = {
    0x08, 0xb5, 0x04, 0x4b, 0x04, 0x4a, 0x7b, 0x44, 0x9b, 0x58,
    0x5b, 0x69, 0xd3, 0xf8, 0x98, 0x32, 0x98, 0x47, 0x08, 0xbd
};

static const unsigned char A7R3_LV_BASECROP_ORIG[A7R3_LV_BASECROP_LEN] = {
    0x13, 0xb5, 0x04, 0x46, 0x01, 0xa8, 0xde, 0xf7, 0xd9, 0xf5, 0xbd, 0xf8,
    0x04, 0x30, 0x23, 0x80, 0xbd, 0xf8, 0x06, 0x30, 0x63, 0x80, 0x1c, 0xbd
};

static const unsigned char A7R3_RESIZE_FILL_ORIG[A7R3_RESIZE_FILL_LEN] = {
    0x2d, 0xe9, 0xf0, 0x47, 0x0c, 0x46, 0x8d, 0x4b, 0xad, 0xf5, 0x5a, 0x7d
};

static const unsigned char A7R3_RC_RESIZE_ORIG[A7R3_RC_RESIZE_LEN] = {
    0x2d, 0xe9, 0xf0, 0x4f, 0x07, 0x46, 0xb3, 0xb0, 0x0c, 0x46, 0x16, 0x46
};

static const unsigned char A7R3_AR_STAGE_ORIG[A7R3_AR_STAGE_LEN] = {
    0x30, 0xb5, 0xe9, 0xb0, 0x11, 0xf0, 0x23, 0xf4, 0x3b, 0x4d, 0x3c, 0x4b
};

static const uint32_t A7R3_BASECROP_43_IDS[3] = {
    0x000502dcu, 0x000502d2u, 0x000502d7u
};

static const uint32_t A7R3_BASECROP_43_DIMS[3] = {
    0x14b81ba0u, /* 7072x5304 */
    0x0d7811f0u, /* 4592x3448 */
    0x0a600dd0u  /* 3536x2656 */
};

static const uint32_t A7R3_BASECROP_11_DIMS[3] = {
    0x14b014b0u, /* 5296x5296 (16-px width aligned) */
    0x0d700d70u, /* 3440x3440 (16-px width aligned) */
    0x0a600a60u  /* 2656x2656 */
};

static const uint32_t A7R3_BASECROP_169_IDS[3] = {
    0x000502d9u, 0x000502cfu, 0x000502d4u
};

static const uint32_t A7R3_BASECROP_235_DIMS[3] = {
    0x0d381f10u, /* 7952x3384 (2.3499:1) */
    0x08981430u, /* 5168x2200 (2.3491:1) */
    0x06a00f90u  /* 3984x1696 (2.3491:1) */
};

typedef struct {
    uint32_t id;
    uint32_t len;
    uint32_t lo;
    uint32_t hi;
} A7r3Aspect43BackupEntry;

/* All 47 verified 4:3 Backup entries. */
static const A7r3Aspect43BackupEntry A7R3_ASPECT43_BACKUP_TABLE[A7R3_ASPECT43_BACKUP_COUNT] = {
    { 0x000502bdu, 8u, 0x14b81ba0u, 0x023c5b00u }, /* FF L 4:3 (7072x5304) */
    { 0x000502c2u, 8u, 0x0d7811f0u, 0x00f19880u }, /* FF M 4:3 (4592x3448) */
    { 0x000502c7u, 8u, 0x0a600dd0u, 0x008f4e00u }, /* FF S 4:3 (3536x2656) */
    { 0x00050290u, 8u, 0x0d7811f0u, 0x00f19880u }, /* APSC L 4:3 (4592x3448) */
    { 0x00050295u, 8u, 0x0a600dd0u, 0x008f4e00u }, /* APSC M 4:3 (3536x2656) */
    { 0x0005029au, 8u, 0x06c00900u, 0x003cc000u }, /* APSC S 4:3 (2304x1728) */
    { 0x000502dcu, 4u, 0x14b81ba0u, 0x00000000u }, /* Base L 4:3 (7072x5304) */
    { 0x000502d2u, 4u, 0x0d7811f0u, 0x00000000u }, /* Base M 4:3 (4592x3448) */
    { 0x000502d7u, 4u, 0x0a600dd0u, 0x00000000u }, /* Base S 4:3 (3536x2656) */
    { 0x000500a6u, 4u, 0x0000053fu, 0x00000000u }, /* BufKB FF 4:3 (1343) */
    { 0x000500a7u, 4u, 0x000003f4u, 0x00000000u }, /* BufKB APSC 4:3 (1012) */
    { 0x00050018u, 4u, 0x0000938bu, 0x00000000u }, /* Est L FF q0 4:3 */
    { 0x0005011au, 4u, 0x00003e5eu, 0x00000000u }, /* Est L APSC q0 4:3 */
    { 0x00050019u, 4u, 0x00005c44u, 0x00000000u }, /* Est L FF q1 4:3 */
    { 0x0005011bu, 4u, 0x000026fbu, 0x00000000u }, /* Est L APSC q1 4:3 */
    { 0x0005001au, 4u, 0x000048e0u, 0x00000000u }, /* Est L FF q2 4:3 */
    { 0x0005011cu, 4u, 0x00001f2fu, 0x00000000u }, /* Est L APSC q2 4:3 */
    { 0x0005001bu, 4u, 0x00002e22u, 0x00000000u }, /* Est L FF q3 4:3 */
    { 0x0005011du, 4u, 0x0000137du, 0x00000000u }, /* Est L APSC q3 4:3 */
    { 0x0005001cu, 4u, 0x0000302cu, 0x00000000u }, /* Est L FF q4 4:3 */
    { 0x0005011eu, 4u, 0x0000145au, 0x00000000u }, /* Est L APSC q4 4:3 */
    { 0x0005001du, 4u, 0x00001e1cu, 0x00000000u }, /* Est L FF q5 4:3 */
    { 0x0005011fu, 4u, 0x00000cb8u, 0x00000000u }, /* Est L APSC q5 4:3 */
    { 0x0005002au, 4u, 0x0000450du, 0x00000000u }, /* Est M FF q0 4:3 */
    { 0x00050138u, 4u, 0x00002901u, 0x00000000u }, /* Est M APSC q0 4:3 */
    { 0x0005002bu, 4u, 0x00002b28u, 0x00000000u }, /* Est M FF q1 4:3 */
    { 0x00050139u, 4u, 0x000019a1u, 0x00000000u }, /* Est M APSC q1 4:3 */
    { 0x0005002cu, 4u, 0x000023ceu, 0x00000000u }, /* Est M FF q2 4:3 */
    { 0x0005013au, 4u, 0x00001543u, 0x00000000u }, /* Est M APSC q2 4:3 */
    { 0x0005002du, 4u, 0x00001661u, 0x00000000u }, /* Est M FF q3 4:3 */
    { 0x0005013bu, 4u, 0x00000d4au, 0x00000000u }, /* Est M APSC q3 4:3 */
    { 0x0005002eu, 4u, 0x0000174cu, 0x00000000u }, /* Est M FF q4 4:3 */
    { 0x0005013cu, 4u, 0x00000dd5u, 0x00000000u }, /* Est M APSC q4 4:3 */
    { 0x0005002fu, 4u, 0x00000e8fu, 0x00000000u }, /* Est M FF q5 4:3 */
    { 0x0005013du, 4u, 0x000008a5u, 0x00000000u }, /* Est M APSC q5 4:3 */
    { 0x0005003cu, 4u, 0x00002decu, 0x00000000u }, /* Est S FF q0 4:3 */
    { 0x00050156u, 4u, 0x00001370u, 0x00000000u }, /* Est S APSC q0 4:3 */
    { 0x0005003du, 4u, 0x00001cb4u, 0x00000000u }, /* Est S FF q1 4:3 */
    { 0x00050157u, 4u, 0x00000c26u, 0x00000000u }, /* Est S APSC q1 4:3 */
    { 0x0005003eu, 4u, 0x0000186du, 0x00000000u }, /* Est S FF q2 4:3 */
    { 0x00050158u, 4u, 0x00000a57u, 0x00000000u }, /* Est S APSC q2 4:3 */
    { 0x0005003fu, 4u, 0x00000f44u, 0x00000000u }, /* Est S FF q3 4:3 */
    { 0x00050159u, 4u, 0x00000676u, 0x00000000u }, /* Est S APSC q3 4:3 */
    { 0x00050040u, 4u, 0x0000102cu, 0x00000000u }, /* Est S FF q4 4:3 */
    { 0x0005015au, 4u, 0x000006d8u, 0x00000000u }, /* Est S APSC q4 4:3 */
    { 0x00050041u, 4u, 0x00000a1bu, 0x00000000u }, /* Est S FF q5 4:3 */
    { 0x0005015bu, 4u, 0x00000447u, 0x00000000u }  /* Est S APSC q5 4:3 */
};

/* Shadow 1:1 Backup overlay on 4:3 (Row 4) IDs when a7r3_aspect11_active == 1. */
static const A7r3Aspect43BackupEntry A7R3_ASPECT11_BACKUP_TABLE[A7R3_ASPECT11_BACKUP_COUNT] = {
    { 0x000502bdu, 8u, 0x14b014b0u, 0x01abf900u }, /* FF L 1:1 (5296x5296 = 28047616) */
    { 0x000502c2u, 8u, 0x0d700d70u, 0x00b49100u }, /* FF M 1:1 (3440x3440 = 11833600) */
    { 0x000502c7u, 8u, 0x0a600a60u, 0x006ba400u }, /* FF S 1:1 (2656x2656 = 7054336) */
    { 0x00050290u, 8u, 0x0d700d70u, 0x00b49100u }, /* APSC L 1:1 (3440x3440) */
    { 0x00050295u, 8u, 0x0a600a60u, 0x006ba400u }, /* APSC M 1:1 (2656x2656) */
    { 0x0005029au, 8u, 0x06c006c0u, 0x002d9000u }, /* APSC S 1:1 (1728x1728 = 2985984) */
    { 0x000502dcu, 4u, 0x14b014b0u, 0x00000000u }, /* Base L 1:1 (5296x5296) */
    { 0x000502d2u, 4u, 0x0d700d70u, 0x00000000u }, /* Base M 1:1 (3440x3440) */
    { 0x000502d7u, 4u, 0x0a600a60u, 0x00000000u }, /* Base S 1:1 (2656x2656) */
    { 0x00050018u, 4u, 0x00006eb6u, 0x00000000u }, /* Est L FF q0 1:1 */
    { 0x0005011au, 4u, 0x00002ecdu, 0x00000000u }, /* Est L APSC q0 1:1 */
    { 0x00050019u, 4u, 0x0000453cu, 0x00000000u }, /* Est L FF q1 1:1 */
    { 0x0005011bu, 4u, 0x00001d40u, 0x00000000u }, /* Est L APSC q1 1:1 */
    { 0x0005001au, 4u, 0x000036afu, 0x00000000u }, /* Est L FF q2 1:1 */
    { 0x0005011cu, 4u, 0x00001766u, 0x00000000u }, /* Est L APSC q2 1:1 */
    { 0x0005001bu, 4u, 0x0000229eu, 0x00000000u }, /* Est L FF q3 1:1 */
    { 0x0005011du, 4u, 0x00000ea0u, 0x00000000u }, /* Est L APSC q3 1:1 */
    { 0x0005001cu, 4u, 0x00002426u, 0x00000000u }, /* Est L FF q4 1:1 */
    { 0x0005011eu, 4u, 0x00000f45u, 0x00000000u }, /* Est L APSC q4 1:1 */
    { 0x0005001du, 4u, 0x00001698u, 0x00000000u }, /* Est L FF q5 1:1 */
    { 0x0005011fu, 4u, 0x0000098bu, 0x00000000u }, /* Est L APSC q5 1:1 */
    { 0x0005002au, 4u, 0x000033d1u, 0x00000000u }, /* Est M FF q0 1:1 */
    { 0x00050138u, 4u, 0x00001ec5u, 0x00000000u }, /* Est M APSC q0 1:1 */
    { 0x0005002bu, 4u, 0x00002062u, 0x00000000u }, /* Est M FF q1 1:1 */
    { 0x00050139u, 4u, 0x0000133bu, 0x00000000u }, /* Est M APSC q1 1:1 */
    { 0x0005002cu, 4u, 0x00001adeu, 0x00000000u }, /* Est M FF q2 1:1 */
    { 0x0005013au, 4u, 0x00000ff4u, 0x00000000u }, /* Est M APSC q2 1:1 */
    { 0x0005002du, 4u, 0x000010cbu, 0x00000000u }, /* Est M FF q3 1:1 */
    { 0x0005013bu, 4u, 0x000009f9u, 0x00000000u }, /* Est M APSC q3 1:1 */
    { 0x0005002eu, 4u, 0x0000117bu, 0x00000000u }, /* Est M FF q4 1:1 */
    { 0x0005013cu, 4u, 0x00000a61u, 0x00000000u }, /* Est M APSC q4 1:1 */
    { 0x0005002fu, 4u, 0x00000aedu, 0x00000000u }, /* Est M FF q5 1:1 */
    { 0x0005013du, 4u, 0x0000067du, 0x00000000u }, /* Est M APSC q5 1:1 */
    { 0x0005003cu, 4u, 0x00002276u, 0x00000000u }, /* Est S FF q0 1:1 */
    { 0x00050156u, 4u, 0x00000e96u, 0x00000000u }, /* Est S APSC q0 1:1 */
    { 0x0005003du, 4u, 0x00001589u, 0x00000000u }, /* Est S FF q1 1:1 */
    { 0x00050157u, 4u, 0x0000091eu, 0x00000000u }, /* Est S APSC q1 1:1 */
    { 0x0005003eu, 4u, 0x00001254u, 0x00000000u }, /* Est S FF q2 1:1 */
    { 0x00050158u, 4u, 0x000007c2u, 0x00000000u }, /* Est S APSC q2 1:1 */
    { 0x0005003fu, 4u, 0x00000b75u, 0x00000000u }, /* Est S FF q3 1:1 */
    { 0x00050159u, 4u, 0x000004d9u, 0x00000000u }, /* Est S APSC q3 1:1 */
    { 0x00050040u, 4u, 0x00000c22u, 0x00000000u }, /* Est S FF q4 1:1 */
    { 0x0005015au, 4u, 0x00000523u, 0x00000000u }, /* Est S APSC q4 1:1 */
    { 0x00050041u, 4u, 0x00000795u, 0x00000000u }, /* Est S FF q5 1:1 */
    { 0x0005015bu, 4u, 0x00000336u, 0x00000000u }  /* Est S APSC q5 1:1 */
};

/* Shadow 5th-slot 2.35:1 Backup overlay on 16:9 (Row 1) IDs when a7r3_aspect235_active == 1. */
static const A7r3Aspect43BackupEntry A7R3_ASPECT235_BACKUP_TABLE[A7R3_ASPECT235_BACKUP_COUNT] = {
    { 0x000502bau, 8u, 0x0d381f10u, 0x019a9b80u }, /* FF L 2.35:1 (7952x3384 = 26909568) */
    { 0x000502bfu, 8u, 0x08981430u, 0x00ad7c80u }, /* FF M 2.35:1 (5168x2200 = 11369600) */
    { 0x000502c4u, 8u, 0x06a00f90u, 0x00671a00u }, /* FF S 2.35:1 (3984x1696 = 6756864) */
    { 0x0005028du, 8u, 0x08981430u, 0x00ad7c80u }, /* APSC L 2.35:1 (5168x2200) */
    { 0x00050292u, 8u, 0x06a00f90u, 0x00671a00u }, /* APSC M 2.35:1 (3984x1696) */
    { 0x00050297u, 8u, 0x04500a20u, 0x002baa00u }, /* APSC S 2.35:1 (2592x1104 = 2861568) */
    { 0x000502d9u, 4u, 0x0d381f10u, 0x00000000u }, /* Base L 2.35:1 (7952x3384) */
    { 0x000502cfu, 4u, 0x08981430u, 0x00000000u }, /* Base M 2.35:1 (5168x2200) */
    { 0x000502d4u, 4u, 0x06a00f90u, 0x00000000u }, /* Base S 2.35:1 (3984x1696) */
    { 0x0005000cu, 4u, 0x000069f6u, 0x00000000u }, /* Est L FF q0 2.35:1 */
    { 0x00050108u, 4u, 0x00002cd7u, 0x00000000u }, /* Est L APSC q0 2.35:1 */
    { 0x0005000du, 4u, 0x0000423au, 0x00000000u }, /* Est L FF q1 2.35:1 */
    { 0x00050109u, 4u, 0x00001c06u, 0x00000000u }, /* Est L APSC q1 2.35:1 */
    { 0x0005000eu, 4u, 0x000034fbu, 0x00000000u }, /* Est L FF q2 2.35:1 */
    { 0x0005010au, 4u, 0x0000166cu, 0x00000000u }, /* Est L APSC q2 2.35:1 */
    { 0x0005000fu, 4u, 0x0000211du, 0x00000000u }, /* Est L FF q3 2.35:1 */
    { 0x0005010bu, 4u, 0x00000e03u, 0x00000000u }, /* Est L APSC q3 2.35:1 */
    { 0x00050010u, 4u, 0x00002293u, 0x00000000u }, /* Est L FF q4 2.35:1 */
    { 0x0005010cu, 4u, 0x00000ea2u, 0x00000000u }, /* Est L APSC q4 2.35:1 */
    { 0x00050011u, 4u, 0x0000159cu, 0x00000000u }, /* Est L FF q5 2.35:1 */
    { 0x0005010du, 4u, 0x00000925u, 0x00000000u }, /* Est L APSC q5 2.35:1 */
    { 0x0005001eu, 4u, 0x000031a6u, 0x00000000u }, /* Est M FF q0 2.35:1 */
    { 0x00050126u, 4u, 0x00001d71u, 0x00000000u }, /* Est M APSC q0 2.35:1 */
    { 0x0005001fu, 4u, 0x00001f07u, 0x00000000u }, /* Est M FF q1 2.35:1 */
    { 0x00050127u, 4u, 0x00001267u, 0x00000000u }, /* Est M APSC q1 2.35:1 */
    { 0x00050020u, 4u, 0x000019beu, 0x00000000u }, /* Est M FF q2 2.35:1 */
    { 0x00050128u, 4u, 0x00000f44u, 0x00000000u }, /* Est M APSC q2 2.35:1 */
    { 0x00050021u, 4u, 0x00001017u, 0x00000000u }, /* Est M FF q3 2.35:1 */
    { 0x00050129u, 4u, 0x0000098au, 0x00000000u }, /* Est M APSC q3 2.35:1 */
    { 0x00050022u, 4u, 0x000010c0u, 0x00000000u }, /* Est M FF q4 2.35:1 */
    { 0x0005012au, 4u, 0x000009efu, 0x00000000u }, /* Est M APSC q4 2.35:1 */
    { 0x00050023u, 4u, 0x00000a78u, 0x00000000u }, /* Est M FF q5 2.35:1 */
    { 0x0005012bu, 4u, 0x00000635u, 0x00000000u }, /* Est M APSC q5 2.35:1 */
    { 0x00050030u, 4u, 0x000020f9u, 0x00000000u }, /* Est S FF q0 2.35:1 */
    { 0x00050144u, 4u, 0x00000df1u, 0x00000000u }, /* Est S APSC q0 2.35:1 */
    { 0x00050031u, 4u, 0x0000149cu, 0x00000000u }, /* Est S FF q1 2.35:1 */
    { 0x00050145u, 4u, 0x000008b7u, 0x00000000u }, /* Est S APSC q1 2.35:1 */
    { 0x00050032u, 4u, 0x0000118au, 0x00000000u }, /* Est S FF q2 2.35:1 */
    { 0x00050146u, 4u, 0x0000076bu, 0x00000000u }, /* Est S APSC q2 2.35:1 */
    { 0x00050033u, 4u, 0x00000af6u, 0x00000000u }, /* Est S FF q3 2.35:1 */
    { 0x00050147u, 4u, 0x000004a3u, 0x00000000u }, /* Est S APSC q3 2.35:1 */
    { 0x00050034u, 4u, 0x00000b9cu, 0x00000000u }, /* Est S FF q4 2.35:1 */
    { 0x00050148u, 4u, 0x000004e9u, 0x00000000u }, /* Est S APSC q4 2.35:1 */
    { 0x00050035u, 4u, 0x00000741u, 0x00000000u }, /* Est S FF q5 2.35:1 */
    { 0x00050149u, 4u, 0x00000311u, 0x00000000u }  /* Est S APSC q5 2.35:1 */
};

static inline int a7r3_aspect43_bytes_eq(const unsigned char *a,
                                         const unsigned char *b,
                                         unsigned int n)
{
    unsigned int i;
    for (i = 0u; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static inline void a7r3_aspect43_store_u32_le(unsigned char *dst, uint32_t v)
{
    dst[0] = (unsigned char)v;
    dst[1] = (unsigned char)(v >> 8);
    dst[2] = (unsigned char)(v >> 16);
    dst[3] = (unsigned char)(v >> 24);
}

static inline int a7r3_aspect_table_lookup(const A7r3Aspect43BackupEntry *tbl,
                                           unsigned int count,
                                           uint32_t id,
                                           void *out_buf,
                                           unsigned int *out_len)
{
    unsigned int i;
    unsigned char *dst = (unsigned char *)out_buf;

    for (i = 0u; i < count; i++) {
        const A7r3Aspect43BackupEntry *e = &tbl[i];
        if (e->id == id) {
            if (dst) {
                a7r3_aspect43_store_u32_le(dst, e->lo);
                if (e->len == 8u)
                    a7r3_aspect43_store_u32_le(dst + 4u, e->hi);
            }
            if (out_len)
                *out_len = e->len;
            return 1;
        }
    }
    return 0;
}

static inline int a7r3_aspect_table_lookup_u32(const A7r3Aspect43BackupEntry *tbl,
                                               unsigned int count,
                                               uint32_t id,
                                               uint32_t *out_val)
{
    unsigned int i;
    for (i = 0u; i < count; i++) {
        if (tbl[i].id == id) {
            if (out_val)
                *out_val = tbl[i].lo;
            return 1;
        }
    }
    return 0;
}

static inline int a7r3_aspect43_lookup(uint32_t id, void *out_buf, unsigned int *out_len)
{
    return a7r3_aspect_table_lookup(A7R3_ASPECT43_BACKUP_TABLE,
                                    A7R3_ASPECT43_BACKUP_COUNT,
                                    id, out_buf, out_len);
}

static inline int a7r3_aspect43_lookup_u32(uint32_t id, uint32_t *out_val)
{
    return a7r3_aspect_table_lookup_u32(A7R3_ASPECT43_BACKUP_TABLE,
                                        A7R3_ASPECT43_BACKUP_COUNT,
                                        id, out_val);
}

static inline int a7r3_aspect11_lookup(uint32_t id, void *out_buf, unsigned int *out_len)
{
    return a7r3_aspect_table_lookup(A7R3_ASPECT11_BACKUP_TABLE,
                                    A7R3_ASPECT11_BACKUP_COUNT,
                                    id, out_buf, out_len);
}

static inline int a7r3_aspect11_lookup_u32(uint32_t id, uint32_t *out_val)
{
    return a7r3_aspect_table_lookup_u32(A7R3_ASPECT11_BACKUP_TABLE,
                                        A7R3_ASPECT11_BACKUP_COUNT,
                                        id, out_val);
}

static inline int a7r3_aspect235_lookup(uint32_t id, void *out_buf, unsigned int *out_len)
{
    return a7r3_aspect_table_lookup(A7R3_ASPECT235_BACKUP_TABLE,
                                    A7R3_ASPECT235_BACKUP_COUNT,
                                    id, out_buf, out_len);
}

static inline int a7r3_aspect235_lookup_u32(uint32_t id, uint32_t *out_val)
{
    return a7r3_aspect_table_lookup_u32(A7R3_ASPECT235_BACKUP_TABLE,
                                        A7R3_ASPECT235_BACKUP_COUNT,
                                        id, out_val);
}

_Static_assert(sizeof(A7R3_ASPECT43_BACKUP_TABLE) / sizeof(A7R3_ASPECT43_BACKUP_TABLE[0]) == A7R3_ASPECT43_BACKUP_COUNT,
               "A7R3_ASPECT43_BACKUP_COUNT mismatch");
_Static_assert(sizeof(A7R3_ASPECT11_BACKUP_TABLE) / sizeof(A7R3_ASPECT11_BACKUP_TABLE[0]) == A7R3_ASPECT11_BACKUP_COUNT,
               "A7R3_ASPECT11_BACKUP_COUNT mismatch");
_Static_assert(sizeof(A7R3_ASPECT235_BACKUP_TABLE) / sizeof(A7R3_ASPECT235_BACKUP_TABLE[0]) == A7R3_ASPECT235_BACKUP_COUNT,
               "A7R3_ASPECT235_BACKUP_COUNT mismatch");

#endif /* A7R3_ASPECT43_DATA_H */
