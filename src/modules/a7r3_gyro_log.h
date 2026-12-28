#ifndef A7R3_GYRO_LOG_H
#define A7R3_GYRO_LOG_H

/*
 * Sony ILCE-7RM3 (A7R3 v3.10) — Pure-RAM 60 Hz Bonobo Gyroflow .GCSV Logger
 *
 * Strictly zero Flash writes and zero code/GOT/vtable hooks:
 *   - Reads the 16-slot 60.00 Hz Bonobo DSP1 3-axis gyro ring (PA 0x0460C780)
 *     and 3-axis accelerometer (BNB1 +0x5A/5C/5E) via O_RDONLY /dev/mem.
 *   - Monitors Sony native movie recording state (viewUnified2.so) and writes
 *     calibrated Gyroflow v1.3 sidecar files to SD card \GYRO\Cxxxx.GCSV
 *     (matching PRIVATE\M4ROOT\CLIP\Cxxxx.MP4) under strict /dev/mmc guard.
 */

int  a7r3_gyro_log_install(void);
void a7r3_gyro_log_remove(void);

int  a7r3_gyro_log_is_ready(void);
int  a7r3_gyro_log_get_enabled(void);
void a7r3_gyro_log_set_enabled(int on);

#endif /* A7R3_GYRO_LOG_H */
