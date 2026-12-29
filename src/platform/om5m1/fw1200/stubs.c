/* Minimal stubs for unported imaging/UI/DSP/ND/grain/fx/profile/look functions on E144 v1.2. */
#include "omk_drv.h"

int drv_alloc_large(int on) { (void)on; return -1; }
u32 drv_alloc_mode(void) { return 0; }

void drv_draw_drop(struct omk_mod *m) { (void)m; }
void drv_draw_service(u32 now) { (void)now; }

int drv_dsp_init(void) { return -2; }
int drv_dsp_restore(void) { return -2; }

void drv_fxr_lens(u32 set) { (void)set; }
void drv_fxr_look(u32 bloom, u32 halation, u32 mono) { (void)bloom; (void)halation; (void)mono; }
void drv_fxr_service(u32 now, int busy) { (void)now; (void)busy; }
int drv_fxr_setup(const drv_fxr_cfg *c, void *mem, u32 bytes) { (void)c; (void)mem; (void)bytes; return -2; }
u32 drv_fxr_size(void) { return 0; }

int drv_grain_install(const drv_grain_cfg *cfg) { (void)cfg; return -1; }
void drv_grain_look_gain(u32 gain) { (void)gain; }
void drv_grain_route(u32 route, u32 chroma, u32 tag) { (void)route; (void)chroma; (void)tag; }
void drv_grain_service(u32 now) { (void)now; }
int drv_grain_slot_begin(u32 *gen) { (void)gen; return -1; }
void drv_grain_slot_ready(u32 gen, const u8 *src, u32 side, u32 mean, const char *name) {
    (void)gen; (void)src; (void)side; (void)mean; (void)name;
}

void drv_imp_stats(u32 *lines, u32 *selects, u32 *skipped, u32 *last_prof, u32 *bad) {
    if (lines) *lines = 0;
    if (selects) *selects = 0;
    if (skipped) *skipped = 0;
    if (last_prof) *last_prof = 0;
    if (bad) *bad = 0;
}

u32 drv_look_due_ms(void) { return 0; }
u32 drv_look_edit_take(u32 *ev, u32 max, u32 *lost) {
    (void)ev; (void)max;
    if (lost) *lost = 0;
    return 0;
}
int drv_look_edits(const struct omk_look_edits *e) { (void)e; return -1; }
int drv_look_favs(const struct omk_look_favs *f) { (void)f; return -1; }
int drv_look_flags(const u8 *flags, u32 count) { (void)flags; (void)count; return -1; }
int drv_look_grain(u32 entry, s32 tile, u32 level) { (void)entry; (void)tile; (void)level; return -1; }
int drv_look_grain_tiles(const char *const *names, u32 count) { (void)names; (void)count; return -1; }
int drv_look_lens(u32 entry, u32 type, u32 variant) { (void)entry; (void)type; (void)variant; return -1; }
int drv_look_lens_types(const char *const *names, u32 count) { (void)names; (void)count; return -1; }
int drv_look_optics(u32 entry, const u8 *strength) { (void)entry; (void)strength; return -1; }
void drv_look_rows(int on) { (void)on; }
void drv_look_settle(void) {}

int drv_prof_count(u32 *colors, u32 *monos) {
    if (colors) *colors = 0;
    if (monos) *monos = 0;
    return 0;
}
void drv_prof_flush(void) {}
u32 drv_prof_get(void) { return 0; }
int drv_prof_install(int cache_inv) { (void)cache_inv; return -1; }
int drv_prof_mono_matrix(u32 filter, u32 level, const s16 *matrix) { (void)filter; (void)level; (void)matrix; return -1; }
int drv_prof_mono_matrix_get(u32 filter, u32 level, s16 *matrix) { (void)filter; (void)level; (void)matrix; return -1; }
int drv_prof_picture(u32 pic, u32 w, u32 h, const u8 *pixels) { (void)pic; (void)w; (void)h; (void)pixels; return -1; }
int drv_prof_picture_fresh(u32 pic) { (void)pic; return 0; }
int drv_prof_picture_size(u32 pic, u32 *w, u32 *h) { (void)pic; (void)w; (void)h; return -1; }
void drv_prof_prepare(void) {}
void drv_prof_set(u32 prof) { (void)prof; }
int drv_prof_take_recent(void) { return 0; }
void drv_prof_ui_hide(int on) { (void)on; }

void drv_still_drop(struct omk_mod *m) { (void)m; }
int drv_task_current(u32 cpu) { (void)cpu; return -1; }

#ifdef OMK_DEBUG
/* Clean stubs for unported debug-only platform hooks on E144 v1.2. */
u32 drv_power_probe(u32 *w, u32 max) { (void)w; (void)max; return 0; }
int drv_rtc(u32 *sec, u32 *frac1024) { (void)sec; (void)frac1024; return -1; }
int drv_crash_read(int cpu, omk_crash *out) { (void)cpu; (void)out; return 0; }
int drv_task_read(u32 cpu, u32 slot, drv_task *t) { (void)cpu; (void)slot; (void)t; return -1; }
int drv_obj_read(u32 kind, u32 id, drv_obj *o) { (void)kind; (void)id; (void)o; return -1; }
int drv_mutex_read(u32 cpu, u32 i, drv_obj *o) { (void)cpu; (void)i; (void)o; return -1; }

int drv_keep_area(void **base, u32 *size) { (void)base; (void)size; return 0; }
int drv_ptp_add(u32 code, u32 phase, drv_ptp_fn fn) { (void)code; (void)phase; (void)fn; return -1; }
int drv_ptp_install(void) { return -1; }
int drv_ptp_buffer_ok(const void *buf) { (void)buf; return 0; }
int drv_ptp_send(const void *buf, u32 len, u32 total) { (void)buf; (void)len; (void)total; return 0; }
u32 drv_ptp_recv_len(void) { return 0; }
int drv_ptp_recv(void *buf, u32 len) { (void)buf; (void)len; return 0; }
u32 drv_ptp_history(void *out, u32 max) { (void)out; (void)max; return 0; }

int drv_shutter(u32 key, int down, u32 path) { (void)key; (void)down; (void)path; return -1; }
int drv_look_choose(int on, u32 index) { (void)on; (void)index; return -1; }
int drv_look_find(const char *name) { (void)name; return -1; }
u32 drv_look_trace(u32 *from, u32 *lost, u32 *t, u32 *w, u32 max) {
    (void)from; (void)t; (void)w; (void)max;
    if (lost) *lost = 0;
    return 0;
}
u32 drv_look_item_now(void) { return 0; }

int drv_restart_request(void) { return -1; }
int drv_restart_hfw(void) { return -1; }
int drv_usb_hold_install(void) { return -1; }
void drv_usb_hold(u32 mode) { (void)mode; }
u32 drv_usb_hold_get(void) { return 0; }
u32 drv_usb_hold_hits(void) { return 0; }
void drv_usb_probe(drv_usb_info *u) {
    if (u) {
        u->choice = 0;
        u->factor = 0;
        u->link = 0;
        u->app = 0xffffffffu;
    }
}

int drv_ok_key(int down) { (void)down; return -1; }
int drv_key(u32 code, int down) { (void)code; (void)down; return -1; }
int drv_dial(int rear, int detents) { (void)rear; (void)detents; return -1; }

void drv_prof_choose(u32 prof) { (void)prof; }
int drv_prof_lv_read(drv_lv_view *v) { (void)v; return -1; }

int drv_grain_route_state(u32 *freed, u32 *live) {
    if (freed) *freed = 0;
    if (live) *live = 0;
    return 0;
}
u32 drv_fx_size(void) { return 0; }
int drv_fx_setup(u32 before, u32 max, u32 idle_ms, void *mem, u32 bytes) {
    (void)before; (void)max; (void)idle_ms; (void)mem; (void)bytes;
    return -2;
}
int drv_fx_lease(u32 bytes) { (void)bytes; return -2; }
void drv_fx_service(u32 now) { (void)now; }

int drv_probe_window(u32 i, u8 **lo, u8 **hi) { (void)i; (void)lo; (void)hi; return 0; }
volatile u32 *drv_probe_crumb(void) { return 0; }

int drv_dsp_install(void) { return -2; }
int drv_dsp_run(const drv_dsp_req *q, drv_dsp_res *o) { (void)q; (void)o; return -2; }
int drv_dsp_pending(void) { return 0; }
#endif
