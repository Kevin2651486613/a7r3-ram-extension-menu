#ifndef A7R3_DOF_HUD_H
#define A7R3_DOF_HUD_H

/* Pure-RAM, strictly read-only live-view Optical Telemetry & DoF HUD.
 * Reads ILCE-7RM3 FW 3.10 lens/iris/distance state via O_RDONLY pread64("/dev/mem")
 * (zero RTOS writes, zero hooks, zero libgcc helpers) and renders a user-customizable
 * modular OSD into the dedicated non-destructive framebuffer overlay slot. */

#define A7R3_DOFHUD_POS_TOP        0   /* Safe top band y=90 (clears top 2 rows & video CH1/CH2) */
#define A7R3_DOFHUD_POS_BOTTOM     1   /* Safe bottom corridor x=106..442 (clears PP OFF & CISO) */
#define A7R3_DOFHUD_POS_COUNT      2

#define A7R3_DOFHUD_STYLE_OUTLINE  0   /* Native-matched transparent background + crisp dark halo */
#define A7R3_DOFHUD_STYLE_PILL     1   /* Translucent dark rounded pill for bright/complex scenes */
#define A7R3_DOFHUD_STYLE_COUNT    2

/* Independent display item bitmask */
#define A7R3_DOFHUD_BIT_FOCAL      0   /* Focal length (e.g. 50mm / 50mm S35) */
#define A7R3_DOFHUD_BIT_DIST       1   /* Focus distance D (e.g. D 2.00m / INF) */
#define A7R3_DOFHUD_BIT_DOF        2   /* Sharp DoF range (e.g. 1.94-2.06m / 1.7m-INF) */
#define A7R3_DOFHUD_BIT_HYPER      3   /* Hyperfocal distance H */
#define A7R3_DOFHUD_BIT_MAG        4   /* Optical magnification (e.g. 1:3.2) */
#define A7R3_DOFHUD_BIT_BAR        5   /* Logarithmic visual DoF green scale bar */
#define A7R3_DOFHUD_MASK_ALL       0x3Fu
#define A7R3_DOFHUD_MASK_DEFAULT   0x07u /* Focal + Dist + DoF */

int  a7r3_dof_hud_install(void);
void a7r3_dof_hud_remove(void);
void a7r3_dof_hud_tick(void);
void a7r3_dof_hud_reset(void);

int  a7r3_dof_hud_is_ready(void);

int  a7r3_dof_hud_get_enabled(void);
void a7r3_dof_hud_set_enabled(int on);

int  a7r3_dof_hud_get_pos(void);
void a7r3_dof_hud_set_pos(int pos);

int  a7r3_dof_hud_get_style(void);
void a7r3_dof_hud_set_style(int style);

int  a7r3_dof_hud_get_mask(void);
void a7r3_dof_hud_set_mask(int mask);

int  a7r3_dof_hud_get_item(int bit);
void a7r3_dof_hud_set_item(int bit, int on);

#endif /* A7R3_DOF_HUD_H */
