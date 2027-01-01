#ifndef A7R3_AGYR_FMT_H
#define A7R3_AGYR_FMT_H

#include <stdint.h>

/*
 * Sony A7R3 (FW 3.10) Gyroflow v2.0 Raw Telemetry Binary Format (.AGYR v2)
 *
 * Layout:
 *   [0 .. 127]       agyr_header_t (128 bytes, little-endian)
 *   [128 .. EOF]     N x agyr_sample_t (40 bytes each, little-endian)
 *
 * Truncation safety:
 *   Valid sample count = (file_size >= header_size)
 *                        ? (file_size - header_size) / record_size : 0.
 *   Trailing partial bytes (< record_size) are silently discarded on PC.
 */

#define AGYR_MAGIC_STR          "AGYR0002"
#define AGYR_VERSION            2u
#define AGYR_HEADER_SIZE        128u
#define AGYR_RECORD_SIZE        40u

/* Header flags */
#define AGYR_HDR_FLAG_HALL_LE   (1u << 0)  /* hall_p/hall_y converted from BE u16 to LE s16 centered at 0x8000 */
#define AGYR_HDR_FLAG_PREROLL   (1u << 1)  /* includes ~0.50 s pre-roll and post-roll */
#define AGYR_HDR_FLAG_PREAD64   (1u << 2)  /* sampled via /dev/mem pread64 (no O_SYNC mmap2) */

/* Per-sample flags */
#define AGYR_SMP_FLAG_IBIS_ON   (1u << 0)  /* cam_ctx +0x820 movie SteadyShot ON or physical Hall excursion */
#define AGYR_SMP_FLAG_DROPPED   (1u << 1)  /* gap/overrun detected via widx or monotonic_us */
#define AGYR_SMP_FLAG_EVENT     (1u << 2)  /* manual or visual highlight event marker */
#define AGYR_SMP_FLAG_ROLL_SAT  (1u << 3)  /* gz near +/-32767 saturation rail */

typedef struct {
    char     magic[8];          /* "AGYR0002" */
    uint16_t version;           /* 2 */
    uint16_t header_size;       /* 128 */
    uint16_t record_size;       /* 40 */
    uint16_t sample_rate_x100;  /* 6000 (60.00 Hz) */
    uint64_t start_mono_us;     /* CLOCK_MONOTONIC us at capture start */
    char     lens_model[48];    /* PA 0x04655C81 NUL-terminated ASCII EXIF LensModel */
    uint16_t mov_size_req;      /* cam_ctx +0x20 (4 = 4K, else 1080p) */
    uint16_t frate_req;         /* cam_ctx +0x24 */
    uint16_t eff_apsc;          /* cam_ctx +0x1E4 (0 = FF, non-zero = Super35) */
    uint16_t ibis_movie;        /* cam_ctx +0x820 / physical Hall IBIS active flag */
    uint16_t manual_flen_mm;    /* cam_ctx +0x828/+0x810 manual SteadyShot focal length */
    uint16_t flags;             /* AGYR_HDR_FLAG_* */
    uint8_t  reserved[44];      /* zero-padded to 128 bytes */
} agyr_header_t;

typedef struct {
    uint64_t monotonic_us;      /* CLOCK_MONOTONIC us timestamp */
    uint16_t widx;              /* PA 0x0460C780 ring slot index (0..15) */
    uint16_t flags;             /* AGYR_SMP_FLAG_* */
    int16_t  gx_c;              /* Main Pitch raw (PA 0x0460C780 slot +0x00) */
    int16_t  gy_c;              /* Main Yaw raw   (PA 0x0460C780 slot +0x02) */
    int16_t  gz;                /* Main Roll raw  (PA 0x0460C780 slot +0x04, ~3.05x) */
    int16_t  gx_f;              /* BNB3 +0x0C fine Pitch raw (BE->LE) */
    int16_t  gy_f;              /* BNB3 +0x0E fine Yaw raw   (BE->LE) */
    int16_t  ax;                /* BNB1 +0x5A 3-axis accel X (BE->LE) */
    int16_t  ay;                /* BNB1 +0x5C 3-axis accel Y (BE->LE) */
    int16_t  az;                /* BNB1 +0x5E 3-axis accel Z (BE->LE) */
    int16_t  hall_p;            /* PA 0x040C3708 IBIS Hall Pitch (BE u16 - 0x8000) */
    int16_t  hall_y;            /* PA 0x040C370A IBIS Hall Yaw   (BE u16 - 0x8000) */
    uint16_t flen_01mm;         /* PA 0x046117AE live focal length in 0.1 mm */
    uint16_t hall_r;            /* future: Roll Hall sensor (0 if unavailable) */
    uint16_t temp_raw;          /* future: body/EVF/DSP thermistor raw ADC */
    uint16_t reserved;          /* explicit alignment padding -> 40 bytes exact */
} agyr_sample_t;

typedef char agyr_hdr_size_check[(sizeof(agyr_header_t) == AGYR_HEADER_SIZE) ? 1 : -1];
typedef char agyr_smp_size_check[(sizeof(agyr_sample_t) == AGYR_RECORD_SIZE) ? 1 : -1];

#endif /* A7R3_AGYR_FMT_H */
