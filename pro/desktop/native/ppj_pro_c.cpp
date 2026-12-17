/* Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
 * Not covered by the licence of the files outside this folder. */
/* The Pro version's part of the core as plain C (ppj_pro_c.h). */
#include "ppj_pro_c.h"

#include <cstring>
#include <string>

#include "core/entitlement.h"
#include "core/pacing.h"

using namespace ppj;

struct ppj_c_pacer { FramePacer v; };

extern "C" {

/* ---- frame generation's timing ---- */

ppj_c_pacer* ppj_c_pacer_new(void) { return new ppj_c_pacer; }
void ppj_c_pacer_free(ppj_c_pacer* p) { delete p; }
void ppj_c_pacer_reset(ppj_c_pacer* p) { p->v.reset(); }
void ppj_c_pacer_on_frame(ppj_c_pacer* p, uint32_t psp_us, int between) { p->v.on_frame(psp_us, between != 0); }
int ppj_c_pacer_tick(ppj_c_pacer* p) { return p->v.tick() ? 1 : 0; }
float ppj_c_pacer_t(const ppj_c_pacer* p) { return p->v.t(); }
int ppj_c_pacer_steps(const ppj_c_pacer* p) { return p->v.steps(); }
uint64_t ppj_c_pacer_made(const ppj_c_pacer* p) { return p->v.made(); }
uint64_t ppj_c_pacer_skipped(const ppj_c_pacer* p) { return p->v.skipped(); }
int64_t ppj_c_psp_vblank_us(void) { return kPspVblankUs; }

size_t ppj_c_look_size(void) { return sizeof(FrameLook); }
void ppj_c_frame_look(const uint32_t* bgra, int width, int height, void* look)
{
    FrameLook l = frame_look(bgra, width, height);
    std::memcpy(look, &l, sizeof(l));
}
int ppj_c_frames_follow(const void* look_a, const void* look_b)
{
    FrameLook a, b;
    std::memcpy(&a, look_a, sizeof(a));
    std::memcpy(&b, look_b, sizeof(b));
    return frames_follow(a, b) ? 1 : 0;
}
int ppj_c_frames_apart(const void* look_a, const void* look_b)
{
    FrameLook a, b;
    std::memcpy(&a, look_a, sizeof(a));
    std::memcpy(&b, look_b, sizeof(b));
    return frames_apart(a, b);
}

/* ---- Raven Suite Pro ---- */

int ppj_c_entitlement_check(const char* text, size_t len, const char* machine_id, int64_t now,
                            const uint8_t public_key[32], const char* const* features, int count,
                            uint8_t* has)
{
    Entitlement e = check_entitlement(std::string(text, len), device_id(machine_id), now, public_key);
    for (int i = 0; i < count; i++)
        has[i] = e.has(features[i]) ? 1 : 0;
    return (int)e.why;
}
int ppj_c_entitlement_expired(void) { return (int)Entitlement::Why::Expired; }
void ppj_c_device_id(const char* machine_id, char out[33])
{
    std::string id = device_id(machine_id);
    std::memset(out, 0, 33);
    std::memcpy(out, id.data(), id.size() < 32 ? id.size() : 32);
}

}  // extern "C"
