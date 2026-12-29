/* Minimal stubs for unported imaging/UI/DSP/ND/grain/fx/profile/look functions on E144 v1.2. */
#include "omk_drv.h"

int drv_alloc_large(int on) { (void)on; return -1; }
u32 drv_alloc_mode(void) { return 0; }

void drv_draw_drop(struct omk_mod *m) { (void)m; }
void drv_draw_service(u32 now) { (void)now; }

int drv_dsp_init(void) { return -2; }
int drv_dsp_restore(void) { return -2; }

void drv_edp_service(void) {}
int drv_exif_text(const char *t) { (void)t; return -1; }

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

int drv_isp_camera_gamma(u32 still, u16 *out, u32 *id) { (void)still; (void)out; (void)id; return -3; }
int drv_isp_camera_tone(u32 still, u16 *out, u32 *id) { (void)still; (void)out; (void)id; return -3; }
void drv_isp_census(int on) { (void)on; }
int drv_isp_grain_mask(u32 key, const u16 *w) { (void)key; (void)w; return -3; }
int drv_isp_install(void) { return -1; }
int drv_isp_mode_base(u32 still, u32 mode, u16 *tone, u16 *gains, u32 *code) {
    (void)still; (void)mode; (void)tone; (void)gains; (void)code;
    return -3;
}
void drv_isp_scope(u32 scope) { (void)scope; }
void drv_isp_service(u32 now) { (void)now; }
int drv_isp_set(const u8 *block, u32 size) { (void)block; (void)size; return -3; }
u32 drv_isp_tone_seq(void) { return 0; }

int drv_look_active(void) { return 0; }
int drv_look_art(u32 index, const void *data, u32 size) { (void)index; (void)data; (void)size; return -1; }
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
int drv_look_install(int cache_inv, const char *slot) { (void)cache_inv; (void)slot; return -1; }
int drv_look_lens(u32 entry, u32 type, u32 variant) { (void)entry; (void)type; (void)variant; return -1; }
int drv_look_lens_types(const char *const *names, u32 count) { (void)names; (void)count; return -1; }
int drv_look_list(const char *const *names, u32 count, u32 current) { (void)names; (void)count; (void)current; return -1; }
u32 drv_look_mode(void) { return 0; }
int drv_look_name(const char *text) { (void)text; return -1; }
int drv_look_optics(u32 entry, const u8 *strength) { (void)entry; (void)strength; return -1; }
int drv_look_picture(u32 pic, u32 w, u32 h, const u8 *pixels) { (void)pic; (void)w; (void)h; (void)pixels; return -1; }
int drv_look_picture_size(u32 pic, u32 *w, u32 *h) { (void)pic; (void)w; (void)h; return -1; }
void drv_look_rows(int on) { (void)on; }
void drv_look_set(int on) { (void)on; }
void drv_look_settle(void) {}
int drv_look_slot(const char *slot) { (void)slot; return -1; }
const char *drv_look_slots(void) { return ""; }
void drv_look_stats(drv_look_info *st) { (void)st; }

int drv_nd_supported(void) { return 0; }
int drv_nd_install(u32 max, u32 choice) { (void)max; (void)choice; return -1; }
u32 drv_nd_choice(void) { return 0; }
u32 drv_nd_adopt(void) { return 0; }
int drv_nd_service(void) { return 0; }
int drv_nd_merge(u32 log) { (void)log; return -1; }
void drv_nd_merge_service(void) {}
#ifdef OMK_DEBUG
void drv_nd_state(u32 *max, u32 *number, u32 *put) {
    if (max) *max = 0;
    if (number) *number = 0;
    if (put) *put = 0;
}
#endif

int drv_prof_base(void) { return 0; }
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
int drv_prof_service(void) { return 0; }
void drv_prof_set(u32 prof) { (void)prof; }
void drv_prof_stats(drv_prof_info *st) { (void)st; }
u32 drv_prof_stored_mode(void) { return 0; }
int drv_prof_take_recent(void) { return 0; }
void drv_prof_ui_hide(int on) { (void)on; }

void drv_still_drop(struct omk_mod *m) { (void)m; }
int drv_task_current(u32 cpu) { (void)cpu; return -1; }
