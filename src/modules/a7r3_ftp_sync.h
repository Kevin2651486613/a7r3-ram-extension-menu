#ifndef A7R3_FTP_SYNC_H
#define A7R3_FTP_SYNC_H

/* Background automatic FTP (PASV) uploader for newly captured .ARW files.
 * Reads configuration from SD card: A7R3EXT\FTP.CFG
 *   host=192.168.1.100
 *   port=21
 *   user=camera
 *   pass=secret
 *   dir=/a7r3_uploads
 *   poll_ms=2000
 * Tracks completed uploads in A7R3EXT\FTP.DON (survives sleep/disconnect/reboot).
 * Original .ARW files on the SD card are NEVER modified or deleted.
 * Default OFF. */
int  a7r3_ftp_sync_install(void);
void a7r3_ftp_sync_remove(void);
void a7r3_ftp_sync_reset(void);

int  a7r3_ftp_sync_is_ready(void);
int  a7r3_ftp_sync_get_enabled(void);
void a7r3_ftp_sync_set_enabled(int on);
int  a7r3_ftp_sync_get_mode(void);
void a7r3_ftp_sync_set_mode(int mode); /* 0=RAW, 1=RAW+JPEG, 2=JPEG */
void a7r3_ftp_sync_trigger_scan(void);
void a7r3_ftp_sync_clear_queue(void);

const char *a7r3_ftp_sync_wifi_status_str(void);
const char *a7r3_ftp_sync_ftp_status_str(void);
const char *a7r3_ftp_sync_local_ip_str(void);
const char *a7r3_ftp_sync_cfg_summary_str(void);

#endif /* A7R3_FTP_SYNC_H */
