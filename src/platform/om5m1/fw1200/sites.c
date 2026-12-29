/* Minimal core's hook sites in E144 v1.2 firmware memory (for the hook broker). */
#include "omk_drv.h"

typedef struct {
    u32 addr, len;
} span_t;

static const span_t jumps[] = {
    {0x6031f7c1, 6},                        /* API 0x80001 (OMK_EV_S1_API) */
    {0x6089dfb2, 5},                        /* power-off (CameraCommon::shutDown +5) */
    {0x601b1ba7, 6},                        /* card off (msg 53 unmount entry) */
    {0x6089e0a2, 6},                        /* sleep (CameraCommon::startSleep +6) */
    {0x60321d67, 7},                        /* sleep gate (API 0xC0001) */
    {0x60897e7b, 5},                        /* wake (sleepForSystem) */
    {0x603e4160, 5},                        /* ISP H1 colour builder */
    {0x60377ac3, 6},                        /* ISP H2 register writer */
};

#define NJUMPS (sizeof(jumps) / sizeof(jumps[0]))

int drv_core_site(u32 i, u32 *addr, u32 *len, u32 *kind)
{
    if (i < NJUMPS) {
        *addr = jumps[i].addr;
        *len = jumps[i].len;
        *kind = DRV_OP_JUMP;
        return 0;
    }
    return 1;
}
