/* Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
 * Not covered by the licence of the files outside this folder. */
/*
 * The Pro version's part of the core (pro/pc/src/core) as plain C, for the Linux
 * and macOS app: frame generation's timing and Raven Suite Pro's check. As in
 * desktop/native/ppj_c.h, nothing is worked out here.
 */
#ifndef PPJ_PRO_C_H
#define PPJ_PRO_C_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- frame generation's timing ------------------------------------------------- */

typedef struct ppj_c_pacer ppj_c_pacer;
ppj_c_pacer* ppj_c_pacer_new(void);
void ppj_c_pacer_free(ppj_c_pacer* p);
void ppj_c_pacer_reset(ppj_c_pacer* p);
void ppj_c_pacer_on_frame(ppj_c_pacer* p, uint32_t psp_us, int between);
int ppj_c_pacer_tick(ppj_c_pacer* p);
float ppj_c_pacer_t(const ppj_c_pacer* p);
int ppj_c_pacer_steps(const ppj_c_pacer* p);
uint64_t ppj_c_pacer_made(const ppj_c_pacer* p);
uint64_t ppj_c_pacer_skipped(const ppj_c_pacer* p);
/* One refresh of the PSP's screen, in microseconds. */
int64_t ppj_c_psp_vblank_us(void);

/* What a frame looks like (FrameLook): ppj_c_look_size() bytes. */
size_t ppj_c_look_size(void);
void ppj_c_frame_look(const uint32_t* bgra, int width, int height, void* look);
int ppj_c_frames_follow(const void* look_a, const void* look_b);
int ppj_c_frames_apart(const void* look_a, const void* look_b);

/* ---- Raven Suite Pro ----------------------------------------------------------- */

/*
 * Checks the text of entitlement.json for the computer with `machine_id`.
 * Returns Entitlement::Why as a number (0: good), and sets has[i] to 1 for
 * each of the `count` features it unlocks.
 */
int ppj_c_entitlement_check(const char* text, size_t len, const char* machine_id, int64_t now,
                            const uint8_t public_key[32], const char* const* features, int count,
                            uint8_t* has);
int ppj_c_entitlement_expired(void);    /* the number that means "expired"   */
/* The device ID for a machine ID: 32 hex characters and a 0. */
void ppj_c_device_id(const char* machine_id, char out[33]);

#ifdef __cplusplus
}
#endif

#endif
