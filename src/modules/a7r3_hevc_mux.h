#ifndef A7R3_HEVC_MUX_H
#define A7R3_HEVC_MUX_H

/*
 * Pure-RAM libmpr.so MP4 muxer hook: records the 4K H.265 stream produced by the
 * fl4 kernel module as hvc1/hvcC. Hooks only switch the codec attribute while the
 * kernel reports that the current encoder configuration was converted to HEVC.
 */
int  a7r3_hevc_mux_install(void);   /* 1 = armed, 0 = failed/unavailable */
void a7r3_hevc_mux_remove(void);
int  a7r3_hevc_mux_is_installed(void);

#endif /* A7R3_HEVC_MUX_H */
