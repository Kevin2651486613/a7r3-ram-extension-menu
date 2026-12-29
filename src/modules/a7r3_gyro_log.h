#ifndef A7R3_GYRO_LOG_H
#define A7R3_GYRO_LOG_H

/*
 * Sony ILCE-7RM3 (A7R3 v3.10) — Pure-RAM 60 Hz Bonobo Gyroflow v2.0 Logger
 *
 * Strictly zero Flash writes and zero code/GOT/vtable hooks:
 *   - Reads the 16-slot 60.00 Hz Bonobo DSP1 3-axis gyro ring (PA 0x0460C780),
 *     3-axis accelerometer (BNB1 +0x5A/5C/5E), IBIS Hall sensors (BNB3 +0x18/1A),
 *     fine gyro (BNB3 +0x0C/0E), live 0.1 mm focal length (PA 0x046117AE), and
 *     live EXIF lens model (PA 0x04655C81) via cache-coherent O_RDONLY pread64.
 *   - Monitors Sony native movie recording state (viewUnified2.so) and writes
 *     calibrated Gyroflow v1.3 \GYRO\Cxxxx.GCSV, lossless binary v2 \GYRO\Cxxxx.AGYR
 *     (40 B/sample, dynamic zoom + Hall IBIS telemetry), and \GYRO\Cxxxx.gyroflow
 *     companion preset under strict /dev/mmc guard.
 */

int  a7r3_gyro_log_install(void);
void a7r3_gyro_log_remove(void);

int  a7r3_gyro_log_is_ready(void);
int  a7r3_gyro_log_get_enabled(void);
void a7r3_gyro_log_set_enabled(int on);

#endif /* A7R3_GYRO_LOG_H */
