#ifndef A7R3_REMOTE_TRANSFER_H
#define A7R3_REMOTE_TRANSFER_H

/* Pure-RAM USB Remote Transfer extension (0x923A-0x923E) for ILCE-7RM3 v3.10.
 * Extends MtpRemotePcWorker::s_opTbl_ver2_00 with read-only Sony Remote
 * Transfer operations without modifying USB VID/PID, flash, or stock Remote
 * Control commands. */

int  a7r3_rt_install(void);
void a7r3_rt_remove(void);
void a7r3_rt_tick(void);
int  a7r3_rt_is_active(void);

#endif /* A7R3_REMOTE_TRANSFER_H */
