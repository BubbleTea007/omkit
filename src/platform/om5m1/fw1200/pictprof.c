/* Film Look core driver (pictprof.c) for OM-5 Mark I (E144) fw 1.2.
 *
 * Shared UI_VT virtualization layer (0x60bb761c) for both Live ND32 (nddrv.c, id 1682) and FILMLOOK.OMM:
 *   - Stored setting 111 (MODE_COLORTONE) always stays Natural (UI 1 / raw 2) while a film look is active so flash
 *     never holds a foreign value; the UI sees the chosen slot mode (default: i-Enhance = 7).
 *   - Because OM-5 Mk1 has no left editor column on the Picture Mode strip (0x0407) and no items 5373..5377,
 *     FILMLOOK reuses the camera's own Color Creator full-screen editor (SS_REC/ID_ST_SETVAL, 0x0202):
 *       * UI_READ(111) answers 21 (Color Creator) to the four verified INFO/entry callers so pressing INFO on any
 *         supported slot opens 0x0202.
 *       * UI_WRITE(111, 0, 21) from Color Creator entry/exit callers is swallowed while the look is active so
 *         stored 111 stays Natural and sh->look stays 1.
 *       * In 0x0202, reads of 615 (hue 0..29, rear/sub dial) and 616 (vivid -4..+3, front/main dial) return shadow
 *         values; writes are swallowed and step the active FILMLOOK entry round the list.
 *   - Slot name is written into the loaded UTF-16LE language table (STR_RECORD 0xa407f540), preserving any @xxxx@
 *     icon prefix on the SCP string.
 *   - Slot icons (strip, large, menu label) are nearest-neighbor scaled from FILMLOOK's 4-bpp icons to E144's native
 *     IMG_TABLE object sizes and palettes.
 *   - EXIF UserComment (S + 0xf7c) is stamped in drv_take_filter from TAKE_SITE (0x602c91e3). */
#include "omk_drv.h"
#include "omk_core.h"
#include "omk_log.h"
#include "omk_mem.h"

#define UNCACHED DRV_UNCACHED

#define ID_COLORTONE 111u
#define ID_CC_HUE 615u                      /* rear (sub) dial: ring 0..29 */
#define ID_CC_VIVID 616u                    /* front (main) dial: signed byte -4..+3 (252..255,0..3) */
#define ID_ND 1682u                         /* delegated to nddrv.c */
#define ID_CAMERA 26u                       /* MODE_CAMERA */
#define ID_SCENE_NAV 109u                   /* MODE_SCENE_NAVIGATION */

#define NATURAL 1u                          /* UI value of Natural */
#define NATURAL_RAW 2u                      /* raw drv_setting_read(111) value of Natural */
#define MODE_CC 21u                         /* Color Creator */

/* UI settings object vtable (section 6, inside DbgSup protected range) */
#define UI_VT 0x60bb761cu
#define UI_WRITE 0x608efbf8u                /* +0: d0 id, d1 kind, a0 obj, a1 value */
#define UI_WRITE4 0x608eff23u               /* +4: d0 id, a0 obj, a1 value */
#define UI_READ 0x608ef1fau                 /* +8: d0 id, a0 obj, a1 where -> d0 0 ok */

/* GUI state (GUICALLER pointer -> object whose first two bytes are group, state) */
#define GUICALLER 0x61e4a654u
#define GUI_SHOOT 0x0108u                   /* SS_COMMON/ID_ST_CA_REQ_DISP */
#define GUI_SCP 0x0403u                     /* SS_MENU_LV/ID_ST_MENU_DTL_SCP */
#define GUI_STRIP 0x0407u                   /* SS_MENU_LV/ID_ST_MENU_FUNC_DIRECT */
#define GUI_CC_EDITOR 0x0202u               /* SS_REC/ID_ST_SETVAL */

/* Verified E144 v1.2 INFO -> Color Creator return addresses (ra of calls (a2)) */
#define RA_INFO_READ_1 0x60edac24u          /* INFO key handler on 0x0407 (checks 111 == 21 -> opens 0x0202) */
#define RA_INFO_READ_2 0x60edb546u          /* sibling INFO check on 0x0407 */
#define RA_INFO_HINT_READ 0x60e8138au       /* 0x0407 strip [INFO] hint flag (checks 111 == 21) */
#define RA_CC_ENTER_READ 0x60efb3f5u        /* SS_REC/ID_ST_SETVAL entry check */
#define RA_CC_ACT_READ 0x60e5c9b5u          /* Color Creator actuator entry check */

#define RA_CC_ENTER_WRITE 0x60efb426u       /* entry write 111 = 21 */
#define RA_CC_ACT_WRITE 0x60e5c9d2u         /* actuator init write 111 = 21 */
#define RA_CC_EXIT_WRITE 0x60ea35f6u        /* OK exit from 0x0202 write 111 = 21 */

/* Shooting parameter reader S (EXIF UserComment) */
#define TAKE_SITE 0x602c91e3u               /* mov (20,sp),a0; clr d2; mov d0,(28840,a0) */
#define S_USERCOMMENT 0xf7cu
#define EXIF_TEXT 117u

/* Loaded UI language string table (UTF-16LE pointers) */
#define STR_RECORD 0xa407f540u
#define STR_COUNT 4013u
#define STR_SPAN 0x80000u
#define STR_HINT_COLOR 1213u                /* "Select Color@A01A@" on 0x0407 strip */
#define LOOK_TEXT 24u
#define LOOK_PREFIX_MAX 16u
#define LOOK_NAME_BYTES 32u

/* Allocator large-layout hook (grain texture needs mode 1: 40.5 MB texture + 2.36 MB tile buffer) */
#define ALLOC_SITE 0x60421e81u              /* extbu d3; mov d3,a3; mov d3,d1; mov d1,d0; extbu d0 (d3 = raw 111) */
#define ALLOC_MODE 0xa25f169cu              /* uncached u16 set by 0x6040e8a4 */
#define ALLOC_RAW_LARGE 12u                 /* raw mode 12 (monochrome profile) selects large layout (mode 1) */

/* SS_REC/ID_ST_SETVAL (0x0202) key handler (INFO toggles Preset <-> Grain page on item 5029) */
#define CC_KEY_SITE 0x60efaa82u             /* movm [d2,d3,a2,a3],(sp); add -28,sp */
#define CC_CUR_ITEM 0x61e5edf4u
#define CC_ITEM_ID  5029u
#define KEY_MSG_OK_ON    0x900cu
#define KEY_MSG_INFO_ON  0x9014u
#define KEY_MSG_INFO_OFF 0x9015u
#define KEY_MSG_MENU_ON  0x900eu
#define KEY_MSG_OK_OFF   0x900du
#define KEY_MSG_OK_LONG  0x903eu

#define ED_RING 32u
#define G_LEVEL_MAX 3u
#define G_HOLD_US 1500000u

/* UI picture table (BITMAP 0x0B) */
#define IMG_RECORD0 0xa3091010u
#define IMG_TABLE 0xa3638590u
#define IMG_TYPE 14u
#define BITMAP_0B 0x0bu
#define LOOK_ICONS 3u                       /* OMK_LOOK_PIC_MODE, OMK_LOOK_PIC_LARGE, OMK_LOOK_PIC_LABEL */
#define IMG_LOOK_PREV 4234u                 /* Color Creator dial label stubs (t=1, 0x0) */
#define IMG_LOOK_NEXT 4235u
#define IMG_LOOK_TYPE 4240u                 /* Grain dial labels: "Type" (front), "Strength" (rear) */
#define IMG_LOOK_STRENGTH 4241u
#define LOOK_LBL_MAX_W 56u
#define LOOK_LBL_H 24u

extern void drv_ui_read(void);
extern void drv_ui_write(void);
extern void drv_ui_write4(void);
extern void drv_tramp_take(void);
extern void drv_tramp_alloc(void);
extern void drv_tramp_cc_key(void);
extern int drv_gui_blk_read(u32 id, u32 size, void *buf);
extern int drv_gui_blk_write(u32 id, u32 size, const void *buf, u32 notify);
extern void drv_fw_mode_changed(void);

int drv_edp_install(void);
void drv_edp_look(u32 names, u32 index, u32 count);
void drv_edp_look_arts(u32 table);
void drv_edp_look_enter(u32 index, u32 count);
void drv_edp_grain_names(u32 names);
void drv_edp_grain_enter(u32 tile, u32 count, u32 level);
void drv_edp_look_leave(void);

typedef struct {
    const char *name;
    u16 mode;
    u16 text;                               /* strip / menu string ID */
    u16 scp_text;                           /* SCP string ID (0 if none) */
    u16 pic[LOOK_ICONS];                    /* {strip, large, menu_label} in IMG_TABLE (0 if none) */
    u16 pic_top;                            /* top-right strip preview icon (0x61335b9c, 50x38 pal=0) */
} look_slot_t;

static const look_slot_t look_slots[] = {
    {"ienhance",     7,  145, 3241, {6408, 6678, 6596}, 6683},
    {"vivid",        0, 1657, 3262, {6409, 6679, 6595}, 6684},
    {"muted",        2,  183, 3247, {6411, 6681, 6592}, 6686},
    {"portrait",     5, 1661, 3264, {6412, 6682, 6591}, 6687},
    {"monotone",     3,  176,  954, { 566,  548, 1505},  804},
    {"underwater",  28, 2869, 3259, {6413, 6570, 6569}, 6571},
    {"colorcreator",21, 1270,    0, {   0,    0,    0},    0},
};
#define LOOK_SLOTS (sizeof(look_slots) / sizeof(look_slots[0]))

/* Dimensions expected by official FILMLOOK.OMM (resources/modules/filmlook/icons/1_{0,1,2}.bin) */
static const u8 look_in_w[LOOK_ICONS] = {66, 80, 124};
static const u8 look_in_h[LOOK_ICONS] = {50, 60,  39};

/* E144 palette maps verified from IMG[6408] (pal=0) and IMG[6596] (pal=7) */
static const u8 icon_palette[7] = {0, 4, 16, 5, 6, 17, 18};
static const u8 label_palette[7] = {0, 22, 0, 23, 24, 0, 0};

/* Shared uncached state pointer in dedicated cache line (.data.cpu_shared). */
u32 drv_prof_shared[16] __attribute__((aligned(64), section(".data.cpu_shared")));

typedef struct {
    u32 look_slot;                          /* look_at->mode + 1 (0 if not installed) */
    u32 look;                               /* 1 if active */
    u32 look_ui;                            /* last UI choice (0/1) */
    u32 look_seq;                           /* increments on look on/off */
    u32 look_pick;                          /* increments on dial step */
    u32 look_index;                         /* selected preset index */
    u32 look_count;                         /* total presets */
    u32 swallowed;                          /* dial writes swallowed */
    u32 swallow_kind;
    u32 dial_last;
    u32 cc_last[2];                         /* shadow values for 615 (hue) and 616 (vivid) */
    u32 takes;
    u32 exif_seq;
    u32 exif_len;
    u32 exif_put;
    u8 exif[EXIF_TEXT];
    /* Allocator large-layout control (grain texture) */
    u32 alloc_large;
    u32 alloc_large_n;
    u32 recalc;
    u32 in_recalc;
    u32 recalcs;
    /* Grain UI page inside 0x0202 (0 = Preset page, 1 = Grain page) */
    u32 cc_page;
    u32 grain_count;
    u32 grain_tile;
    u32 grain_level;
    u32 grain_entry;
    u32 grain_known;
    u32 grain_hold;
    /* Edit event ring drained by core task (drv_look_edit_take) */
    u32 ed_ring[ED_RING];
    u32 ed_head;
    u32 ed_tail;
    u32 ed_lost;
} shared_t;

static volatile shared_t *shared(void)
{
    return (volatile shared_t *)(*(volatile u32 *)((u32)&drv_prof_shared[0] + UNCACHED));
}

static int install_shared(void)
{
    volatile shared_t *sh = shared();
    u32 i;

    if (sh)
        return 0;
    sh = mem_alloc(sizeof(shared_t));
    if (!sh)
        return -2;
    for (i = 0; i < sizeof(shared_t) / 4; i++)
        ((volatile u32 *)sh)[i] = 0;
    *(volatile u32 *)((u32)&drv_prof_shared[0] + UNCACHED) = (u32)sh;
    return 0;
}

static volatile u32 *mem32(u32 a)
{
    return (volatile u32 *)(a + UNCACHED);
}

static int vt_stock(void)
{
    return *mem32(UI_VT) == UI_WRITE && *mem32(UI_VT + 4) == UI_WRITE4 && *mem32(UI_VT + 8) == UI_READ;
}

static int vt_ours(void)
{
    return *mem32(UI_VT) == (u32)drv_ui_write &&
           *mem32(UI_VT + 4) == (u32)drv_ui_write4 &&
           *mem32(UI_VT + 8) == (u32)drv_ui_read;
}

static int vt_put(void)
{
    if (drv_code_word(UI_VT, UI_WRITE, (u32)drv_ui_write))
        return 1;
    if (drv_code_word(UI_VT + 4, UI_WRITE4, (u32)drv_ui_write4))
        return 2;
    if (drv_code_word(UI_VT + 8, UI_READ, (u32)drv_ui_read))
        return 3;
    drv_dcache_evict();
    return 0;
}

int drv_ui_share(void)
{
    if (vt_ours())
        return 0;
    if (!vt_stock())
        return 1;
    return vt_put();
}

int drv_ui_share_service(void)
{
    if (!vt_ours() && vt_stock() && !vt_put())
        return 1;
    return 0;
}

/* GUI task (CPU 0) reads the GUI caller's cached state bytes directly (the firmware writes them through CPU 0's cache). */
u32 drv_gui_state(void)
{
    u32 gc = *(volatile const u32 *)GUICALLER;
    volatile const u8 *b;

    if (gc < 0x60000000u || gc >= 0x64100000u)
        return 0;
    b = (volatile const u8 *)gc;
    return (u32)b[0] << 8 | b[1];
}

static int still_variant_now(void)
{
    static const u8 cams[] = {3, 4, 5, 6, 34, 59, 76, 77, 89, 90, 99, 100};
    u32 cam = drv_setting_read(ID_CAMERA), i;

    if (drv_setting_read(ID_SCENE_NAV))
        return 0;
    for (i = 0; i < sizeof(cams); i++)
        if (cam == cams[i])
            return 1;
    return 0;
}

static int look_installed;
static const look_slot_t *look_at;
static u16 *look_text;                      /* UTF-16LE in arena */
static u16 *look_scp_text;                  /* optional "@xxxx@" prefix + look_text, UTF-16LE in arena */
static u16 *look_hint_text;                 /* "Select Film@A01A@" (UTF-16LE in arena) for STR_RECORD[1213] */
static u32 look_hint_native;                /* saved native STR_RECORD[1213] pointer */
static u8 *look_names;                      /* arena: OMK_LOOK_MAX * LOOK_NAME_BYTES */
static u32 *look_arts;                      /* arena: OMK_LOOK_MAX CANI pointers (0 - none) */
static u32 look_obj[LOOK_ICONS], look_native[LOOK_ICONS];
static u32 look_nat_w[LOOK_ICONS], look_nat_h[LOOK_ICONS], look_nat_pal[LOOK_ICONS];
static u32 look_native_top;                 /* saved native IMG_TABLE[look_at->pic_top] */
static u32 look_lbl_obj[4], look_lbl_native[4]; /* Prev(4234), Next(4235), Type(4240), Strength(4241) */
static u8 *grain_names;                     /* arena: OMK_GRAIN_TILES * LOOK_NAME_BYTES */
static u32 take_installed;
static u32 alloc_hooked;
static u32 cc_key_installed;

static int look_hint_put(void);

static void ed_push(volatile shared_t *sh, u32 ev)
{
    if (sh->ed_head - sh->ed_tail >= ED_RING) {
        sh->ed_lost++;
        return;
    }
    sh->ed_ring[sh->ed_head++ % ED_RING] = ev;
}

static void recalc_if_needed(volatile shared_t *sh)
{
    u32 st;

    if (!sh->recalc || sh->in_recalc || drv_cpu())
        return;
    st = drv_lock();
    if (!sh->recalc || sh->in_recalc) {
        drv_unlock(st);
        return;
    }
    sh->recalc = 0;
    sh->in_recalc = 1;
    drv_unlock(st);
    drv_fw_mode_changed();
    sh->recalcs++;
    sh->in_recalc = 0;
}

void drv_alloc_filter(u32 *v)
{
    volatile shared_t *sh = shared();

    if (!sh || !v)
        return;
    if (sh->alloc_large && *v < 100u && *v != 8u && *v != ALLOC_RAW_LARGE) {
        *v = ALLOC_RAW_LARGE;
        sh->alloc_large_n++;
    }
}

u32 drv_alloc_mode(void)
{
    return *(volatile u16 *)ALLOC_MODE;
}

static int install_alloc(void)
{
    static const u8 alloc_site[5] = {0x17, 0xf1, 0xef, 0x8d, 0x84};   /* extbu d3; mov d3,a3; mov d3,d1; mov d1,d0 */
    int rc;

    if (alloc_hooked)
        return 0;
    rc = drv_code_jump(ALLOC_SITE, alloc_site, (void *)drv_tramp_alloc);
    alloc_hooked = !rc;
    return rc;
}

int drv_alloc_large(int on)
{
    volatile shared_t *sh;
    int rc;

    rc = install_shared();
    if (rc)
        return rc;
    sh = shared();
    rc = install_alloc();
    if (rc)
        return 30 + rc;
    on = on != 0;
    if (sh->alloc_large != (u32)on) {
        sh->alloc_large = (u32)on;
        sh->recalc = 1;
    }
    return 0;
}

/* SS_REC/ID_ST_SETVAL (0x0202) key handler (0x60efaa82): toggle Preset <-> Grain page on INFO and repaint. */
u32 drv_cc_key(u32 msg, u32 arg)
{
    volatile shared_t *sh = shared();
    u8 b179[96], b209[5];
    u32 st, i;

    (void)arg;
    if (!sh || !sh->look || !look_at || drv_gui_state() != GUI_CC_EDITOR ||
        *(volatile const u16 *)CC_CUR_ITEM != CC_ITEM_ID)
        return 0;
    if (msg == KEY_MSG_INFO_ON && sh->grain_count) {
        st = drv_lock();
        sh->cc_page ^= 1u;
        drv_unlock(st);
        if (sh->cc_page)
            drv_edp_grain_enter(sh->grain_tile, sh->grain_count, sh->grain_level);
        else
            drv_edp_look_enter(sh->look_index, sh->look_count);
        for (i = 0; i < sizeof(b179); i++)
            b179[i] = 0;
        for (i = 0; i < sizeof(b209); i++)
            b209[i] = 0;
        drv_gui_blk_read(179, 96, b179);
        drv_gui_blk_write(179, 96, b179, 1);
        drv_gui_blk_read(209, 5, b209);
        drv_gui_blk_write(209, 5, b209, 1);
        return 1;
    }
    if (msg == KEY_MSG_INFO_OFF && sh->grain_count)
        return 1;
    if (msg == KEY_MSG_MENU_ON || msg == KEY_MSG_OK_ON || msg == KEY_MSG_OK_OFF) {
        sh->cc_page = 0;
        return 0;
    }
    return 0;
}

static int is_info_read_ra(u32 ra)
{
    return ra == RA_INFO_READ_1 || ra == RA_INFO_READ_2 ||
           ra == RA_INFO_HINT_READ ||
           ra == RA_CC_ENTER_READ || ra == RA_CC_ACT_READ;
}

/* Called by thunks.s after orig_ui_read succeeds (d0 == 0) */
void drv_ui_read_fix(u32 id, u32 *where, u32 ra)
{
    volatile shared_t *sh = shared();

    if (id == ID_ND) {
        *where = drv_nd_ui_read(id, *where);
        return;
    }
    if (!sh)
        return;
    if (id == ID_COLORTONE)
        recalc_if_needed(sh);
    if (!sh->look || !look_at)
        return;
    if (id == ID_COLORTONE && *where == NATURAL) {
        if (ra == RA_CC_ENTER_READ || ra == RA_CC_ACT_READ) {
            if (drv_gui_state() != GUI_CC_EDITOR)
                sh->cc_page = 0;
            if (sh->cc_page && sh->grain_count)
                drv_edp_grain_enter(sh->grain_tile, sh->grain_count, sh->grain_level);
            else
                drv_edp_look_enter(sh->look_index, sh->look_count);
        }
        if (is_info_read_ra(ra))
            *where = MODE_CC;
        else
            *where = look_at->mode;
        return;
    }
    if ((id == ID_CC_HUE || id == ID_CC_VIVID) && drv_gui_state() == GUI_CC_EDITOR)
        *where = sh->cc_last[id - ID_CC_HUE];
}

/* Called by thunks.s before orig_ui_write / orig_ui_write4. Returns 1 to swallow. */
u32 drv_ui_swallow(u32 id, u32 kind, u32 value, u32 ra)
{
    volatile shared_t *sh = shared();
    u32 gui;
    int step = 0, d, cur, prev;

    if (!sh || !sh->look || !look_at)
        return 0;
    id &= 0xffffu;
    gui = drv_gui_state();
    if (id == ID_COLORTONE && kind == 0 && value == MODE_CC) {
        if (ra == RA_CC_EXIT_WRITE) {
            sh->cc_page = 0;
            drv_edp_look_leave();
            return 1;
        }
        if (ra == RA_CC_ENTER_WRITE || ra == RA_CC_ACT_WRITE || gui == GUI_CC_EDITOR) {
            if (gui != GUI_CC_EDITOR)
                sh->cc_page = 0;
            if (sh->cc_page && sh->grain_count)
                drv_edp_grain_enter(sh->grain_tile, sh->grain_count, sh->grain_level);
            else
                drv_edp_look_enter(sh->look_index, sh->look_count);
            return 1;
        }
        return 0;
    }
    if ((id == ID_CC_HUE || id == ID_CC_VIVID) && gui == GUI_CC_EDITOR) {
        if (kind == 0) {
            if (id == ID_CC_HUE) {
                /* On E144 sub_dial:+1 steps 0 -> 29 -> 28 (d = -1), so negate delta so +1 advances */
                u32 v = value % 30u;

                d = (int)v - (int)sh->cc_last[0];
                if (d > 15)
                    d -= 30;
                else if (d < -15)
                    d += 30;
                step = d < 0 ? 1 : d > 0 ? -1 : 0;
                sh->cc_last[0] = v;
            } else {
                cur = (int)(signed char)(u8)value;
                prev = (int)(signed char)(u8)sh->cc_last[1];
                d = cur - prev;
                if (d == 0 && cur != 0)
                    step = cur > 0 ? 1 : -1;
                else
                    step = d > 0 ? 1 : d < 0 ? -1 : 0;
                sh->cc_last[1] = value & 0xffu;
            }
            if (sh->cc_page && sh->grain_count) {
                u32 st;

                if (step != 0) {
                    st = drv_lock();
                    if (id == ID_CC_VIVID) {
                        /* Front dial: step grain tile round the list */
                        sh->grain_tile = (sh->grain_tile + sh->grain_count + (u32)step) % sh->grain_count;
                        ed_push(sh, OMK_EDIT_EVENT(OMK_EDIT_GRAIN, 0, sh->grain_tile));
                    } else {
                        /* Rear dial: step grain strength clamped 0..3 (Off..High) */
                        int lv = (int)sh->grain_level + step;

                        if (lv < 0)
                            lv = 0;
                        else if (lv > (int)G_LEVEL_MAX)
                            lv = (int)G_LEVEL_MAX;
                        sh->grain_level = (u32)lv;
                        ed_push(sh, OMK_EDIT_EVENT(OMK_EDIT_GRAIN, 1, sh->grain_level));
                    }
                    sh->grain_hold = drv_ticks() | 1u;
                    drv_unlock(st);
                }
                drv_edp_grain_enter(sh->grain_tile, sh->grain_count, sh->grain_level);
            } else {
                if (step != 0 && sh->look_count > 1) {
                    sh->look_index = (sh->look_index + sh->look_count + (u32)step) % sh->look_count;
                    sh->look_pick++;
                }
                drv_edp_look_enter(sh->look_index, sh->look_count);
            }
        }
        sh->swallowed++;
        sh->swallow_kind = kind;
        sh->dial_last = (value & 0xffffu) | ((id == ID_CC_VIVID) << 16) | (kind << 24);
        return 1;
    }
    return 0;
}

/* Called by thunks.s for kind 0 writes not swallowed */
u32 drv_ui_write_fix(u32 id, u32 value, u32 ra)
{
    volatile shared_t *sh = shared();

    (void)ra;
    if (id == ID_ND)
        return drv_nd_ui_write(id, value);
    if (!sh)
        return value;
    recalc_if_needed(sh);
    if (!look_installed || !look_at || id != ID_COLORTONE)
        return value;
    if (!still_variant_now())
        return value;
    if (value == look_at->mode) {
        if (!sh->look) {
            sh->look = 1;
            sh->look_ui = 1;
            sh->look_seq++;
            look_hint_put();
        }
        return NATURAL;
    }
    if (sh->look) {
        sh->look = 0;
        sh->look_ui = 0;
        sh->look_seq++;
        look_hint_put();
    }
    return value;
}

/* EXIF UserComment stamping at TAKE_SITE (may run on any CPU) */
void drv_take_filter(u32 s_addr)
{
    volatile shared_t *sh = shared();
    volatile u8 *s = (volatile u8 *)s_addr;
    u32 seq, n, i;

    if (!sh || !s_addr)
        return;
    sh->takes++;
    seq = sh->exif_seq;
    n = sh->exif_len;
    if (!n || (seq & 1) || n > EXIF_TEXT)
        return;
    for (i = 0; i < EXIF_TEXT; i++)
        s[S_USERCOMMENT + 8 + i] = i < n ? sh->exif[i] : ' ';
    if (sh->exif_seq != seq) {
        for (i = 0; i < EXIF_TEXT; i++)
            s[S_USERCOMMENT + 8 + i] = ' ';
        return;
    }
    s[S_USERCOMMENT + 0] = 'A';
    s[S_USERCOMMENT + 1] = 'S';
    s[S_USERCOMMENT + 2] = 'C';
    s[S_USERCOMMENT + 3] = 'I';
    s[S_USERCOMMENT + 4] = 'I';
    for (i = 5; i < 8; i++)
        s[S_USERCOMMENT + i] = 0;
    sh->exif_put++;
}

int drv_exif_text(const char *t)
{
    volatile shared_t *sh = shared();
    u32 n = 0;

    if (!sh)
        return -1;
    sh->exif_seq++;
    for (; t && t[n] && n < EXIF_TEXT; n++)
        sh->exif[n] = t[n] >= 32 && t[n] < 127 ? (u8)t[n] : '?';
    sh->exif_len = n;
    sh->exif_seq++;
    return 0;
}

#ifdef OMK_DEBUG
u32 drv_exif_count(void)
{
    volatile shared_t *sh = shared();

    return sh ? sh->exif_put : 0;
}
#endif

/* Slot name replacement in loaded UTF-16LE language table (STR_RECORD) */
static int look_text_put(void)
{
    volatile u32 *rec = (volatile u32 *)STR_RECORD;
    volatile u32 *e;
    u32 list = rec[0], end = rec[1], changed = 0;

    if (!look_at || !look_text)
        return 0;
    if (end - list != 4 * STR_COUNT || list < STR_RECORD || end > STR_RECORD + STR_SPAN)
        return -1;
    e = (volatile u32 *)(list + 4 * look_at->text);
    if (*e != (u32)look_text) {
        if (*e < STR_RECORD || *e >= STR_RECORD + STR_SPAN)
            return -1;
        *e = (u32)look_text;
        changed = 1;
    }
    if (look_at->scp_text) {
        e = (volatile u32 *)(list + 4 * look_at->scp_text);
        if (*e != (u32)look_scp_text && look_scp_text) {
            if (*e < STR_RECORD || *e >= STR_RECORD + STR_SPAN)
                return changed ? 1 : -1;
            {
                volatile const u16 *orig = (volatile const u16 *)(*e);
                u32 p = 0, i, ats = 0;

                if (orig[0] == '@') {
                    while (p < LOOK_PREFIX_MAX && orig[p]) {
                        look_scp_text[p] = orig[p];
                        if (orig[p] == '@')
                            ats++;
                        p++;
                        if (ats == 2)
                            break;
                    }
                    if (ats != 2)
                        p = 0;
                }
                for (i = 0; look_text[i] && i < LOOK_TEXT - 1; i++)
                    look_scp_text[p + i] = look_text[i];
                look_scp_text[p + i] = 0;
            }
            *e = (u32)look_scp_text;
            changed = 1;
        }
    }
    return changed ? 1 : 0;
}

int drv_look_name(const char *t)
{
    u32 n;

    if (!look_at || !t || !t[0])
        return -1;
    if (!look_text) {
        look_text = mem_alloc(2 * LOOK_TEXT);
        if (!look_text)
            return -2;
    }
    if (look_at->scp_text && !look_scp_text) {
        look_scp_text = mem_alloc(2 * (LOOK_PREFIX_MAX + LOOK_TEXT));
        if (!look_scp_text)
            return -2;
    }
    for (n = 0; t[n] && n < LOOK_TEXT - 1; n++)
        look_text[n] = t[n] >= 32 && t[n] < 127 ? (u8)t[n] : '?';
    look_text[n] = 0;
    return look_text_put() < 0 ? -3 : 0;
}

/* IMG_TABLE icon replacement (nearest-neighbor scaled BITMAP 0x0B) */
static u32 rd32(u32 a)
{
    volatile const u8 *p = (volatile const u8 *)a;

    return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}

static void wr32(volatile u8 *p, u32 v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static int table_ok(void)
{
    return *(volatile const u32 *)IMG_RECORD0 == IMG_TABLE;
}

static u32 pic_encode(const u8 *cv, u32 w, u32 h, volatile u8 *out)
{
    u32 x, y, n = 0, run, code, bit, lo = 0, hi = 0;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x += run) {
            for (run = 1; x + run < w && run < 16 && cv[y * w + x + run] == cv[y * w + x]; run++)
                ;
            if (out) {
                code = (u32)cv[y * w + x] << 4 | (run - 1);
                bit = 12 * (n % 5);
                if (bit < 32) {
                    lo |= code << bit;
                    if (bit > 20)
                        hi |= code >> (32 - bit);
                } else {
                    hi |= code << (bit - 32);
                }
                if (n % 5 == 4) {
                    wr32(out + 4 + n / 5 * 8, lo);
                    wr32(out + 8 + n / 5 * 8, hi);
                    lo = hi = 0;
                }
            }
            n++;
        }
    if (out && n % 5) {
        wr32(out + 4 + n / 5 * 8, lo);
        wr32(out + 8 + n / 5 * 8, hi);
    }
    return n;
}

/* Swap STR_RECORD[1213] ("Select Color@A01A@") to "Select Film@A01A@" only while sh->look == 1. */
static int look_hint_put(void)
{
    static const char prefix[] = "Select Film";
    static const char fallback_sfx[] = "@A01A@";
    volatile shared_t *sh = shared();
    volatile u32 *rec = (volatile u32 *)STR_RECORD;
    volatile u32 *e;
    u32 list = rec[0], end = rec[1], cur;

    if (!look_at || !sh)
        return 0;
    if (end - list != 4 * STR_COUNT || list < STR_RECORD || end > STR_RECORD + STR_SPAN)
        return -1;
    e = (volatile u32 *)(list + 4 * STR_HINT_COLOR);
    cur = *e;
    if (cur != (u32)look_hint_text && cur != look_hint_native) {
        if (cur < STR_RECORD || cur >= STR_RECORD + STR_SPAN)
            return -1;
        look_hint_native = cur;
        if (!look_hint_text) {
            look_hint_text = mem_alloc(2 * (sizeof(prefix) + LOOK_PREFIX_MAX));
            if (!look_hint_text)
                return -2;
        }
        {
            volatile const u16 *orig = (volatile const u16 *)cur;
            u32 n = 0, i = 0, sfx = 0;

            for (; prefix[n]; n++)
                look_hint_text[n] = (u16)(u8)prefix[n];
            while (i < 64 && orig[i] && orig[i] != '@')
                i++;
            if (orig[i] == '@') {
                while (sfx < LOOK_PREFIX_MAX - 1 && orig[i + sfx]) {
                    look_hint_text[n + sfx] = orig[i + sfx];
                    sfx++;
                }
            } else {
                while (fallback_sfx[sfx]) {
                    look_hint_text[n + sfx] = (u16)(u8)fallback_sfx[sfx];
                    sfx++;
                }
            }
            look_hint_text[n + sfx] = 0;
        }
    }
    if (!look_hint_native || !look_hint_text)
        return 0;
    if (sh->look) {
        if (*e != (u32)look_hint_text) {
            *e = (u32)look_hint_text;
            return 1;
        }
    } else if (*e != look_hint_native) {
        *e = look_hint_native;
        return 1;
    }
    return 0;
}

static int look_pics_put(void)
{
    volatile u32 *t = (volatile u32 *)IMG_TABLE;
    u32 i, n = 0;

    if (!look_at || !table_ok())
        return 0;
    for (i = 0; i < LOOK_ICONS; i++) {
        u32 num = look_at->pic[i];

        if (num && look_obj[i] && look_native[i] && t[num] == look_native[i]) {
            t[num] = look_obj[i];
            n++;
        }
    }
    if (look_at->pic_top && look_obj[0] && look_native_top && t[look_at->pic_top] == look_native_top) {
        t[look_at->pic_top] = look_obj[0];
        n++;
    }
    for (i = 0; i < 4; i++) {
        u32 num = i == 0 ? IMG_LOOK_PREV : i == 1 ? IMG_LOOK_NEXT : i == 2 ? IMG_LOOK_TYPE : IMG_LOOK_STRENGTH;

        if (look_lbl_obj[i] && look_lbl_native[i] && t[num] == look_lbl_native[i]) {
            t[num] = look_lbl_obj[i];
            n++;
        }
    }
    return (int)n;
}

int drv_look_labels(void)
{
    volatile u32 *t = (volatile u32 *)IMG_TABLE;

    return look_at && table_ok() &&
           look_lbl_obj[0] && look_lbl_obj[1] &&
           t[IMG_LOOK_PREV] == look_lbl_obj[0] &&
           t[IMG_LOOK_NEXT] == look_lbl_obj[1];
}

int drv_look_grain_labels(void)
{
    volatile u32 *t = (volatile u32 *)IMG_TABLE;

    return look_at && table_ok() &&
           look_lbl_obj[2] && look_lbl_obj[3] &&
           t[IMG_LOOK_TYPE] == look_lbl_obj[2] &&
           t[IMG_LOOK_STRENGTH] == look_lbl_obj[3];
}

int drv_look_picture_size(u32 pic, u32 *w, u32 *h)
{
    if (pic < LOOK_ICONS) {
        *w = look_in_w[pic];
        *h = look_in_h[pic];
        return 0;
    }
    if (pic == OMK_LOOK_PIC_PREV || pic == OMK_LOOK_PIC_NEXT ||
        pic == OMK_LOOK_PIC_TYPE || pic == OMK_LOOK_PIC_STRENGTH) {
        *w = LOOK_LBL_MAX_W;
        *h = LOOK_LBL_H;
        return 0;
    }
    return -1;
}

static volatile u8 *build_pic_obj(const u8 *pixels, u32 rw, u32 rh, u32 nw, u32 nh, u32 npal, const u8 *pal)
{
    u32 row_bytes = (rw + 1) / 2, x, y, size;
    u8 *cv = mem_alloc(nw * nh);
    volatile u8 *obj;

    if (!cv)
        return 0;
    for (y = 0; y < nh; y++) {
        u32 sy = (y * rh) / nh;

        for (x = 0; x < nw; x++) {
            u32 sx = (x * rw) / nw;
            u8 b = pixels[sy * row_bytes + (sx >> 1)];
            u8 m = (sx & 1) ? (b & 0x0f) : (b >> 4);

            cv[y * nw + x] = m < 7 ? pal[m] : 0;
        }
    }
    size = 4 + (pic_encode(cv, nw, nh, 0) + 4) / 5 * 8;
    obj = mem_alloc(24 + size);
    if (!obj) {
        mem_free(cv);
        return 0;
    }
    wr32(obj, IMG_TYPE | (u32)nw << 16);
    wr32(obj + 4, nh | 8u << 16);
    wr32(obj + 8, 0);
    wr32(obj + 12, size);
    wr32(obj + 16, (u32)obj + 24);
    wr32(obj + 20, npal);
    wr32(obj + 24, ((nh - 1) & 0xfff) | ((nw - 1) & 0xfff) << 12 | (u32)BITMAP_0B << 24);
    pic_encode(cv, nw, nh, obj + 24);
    mem_free(cv);
    return obj;
}

int drv_look_picture(u32 pic, u32 rw, u32 rh, const u8 *pixels)
{
    volatile u32 *t = (volatile u32 *)IMG_TABLE;
    const u8 *pal;
    u32 num, now, nw, nh, npal;
    volatile u8 *obj;

    if (!look_at || !pixels || !rw)
        return -1;
    if (pic == OMK_LOOK_PIC_PREV || pic == OMK_LOOK_PIC_NEXT ||
        pic == OMK_LOOK_PIC_TYPE || pic == OMK_LOOK_PIC_STRENGTH) {
        u32 idx = pic == OMK_LOOK_PIC_PREV ? 0 : pic == OMK_LOOK_PIC_NEXT ? 1 : pic == OMK_LOOK_PIC_TYPE ? 2 : 3;

        if (rw > LOOK_LBL_MAX_W || rh != LOOK_LBL_H)
            return -1;
        if (!table_ok())
            return -3;
        num = idx == 0 ? IMG_LOOK_PREV : idx == 1 ? IMG_LOOK_NEXT : idx == 2 ? IMG_LOOK_TYPE : IMG_LOOK_STRENGTH;
        now = t[num];
        if (!look_lbl_native[idx]) {
            if (!now || (rd32(now) & 0xffff) != 1)
                return -3;
            look_lbl_native[idx] = now;
        }
        /* E144 IMG[4221]/[4222] use pal=7 with icon_palette {0,4,16,5,6,17,18} */
        obj = build_pic_obj(pixels, rw, rh, rw, rh, 7, icon_palette);
        if (!obj)
            return -2;
        look_lbl_obj[idx] = (u32)obj;
        t[num] = (u32)obj;
        return 0;
    }
    if (pic >= LOOK_ICONS || rw > look_in_w[pic] || rh != look_in_h[pic])
        return -1;
    num = look_at->pic[pic];
    if (!num)
        return 0;                           /* colorcreator slot has no replacement icons */
    if (!table_ok())
        return -3;
    now = t[num];
    if (!look_native[pic]) {
        if (!now || (rd32(now) & 0xffff) != IMG_TYPE)
            return -3;
        look_native[pic] = now;
        look_nat_w[pic] = rd32(now) >> 16;
        look_nat_h[pic] = rd32(now + 4) & 0xffff;
        look_nat_pal[pic] = rd32(now + 20);
    }
    nw = look_nat_w[pic];
    nh = look_nat_h[pic];
    npal = look_nat_pal[pic];
    if (!nw || !nh || nw > 128 || nh > 64)
        return -3;
    pal = npal == 7 ? label_palette : icon_palette;
    obj = build_pic_obj(pixels, rw, rh, nw, nh, npal, pal);
    if (!obj)
        return -2;
    look_obj[pic] = (u32)obj;
    t[num] = (u32)obj;
    if (pic == 0 && look_at->pic_top) {
        u32 tnum = look_at->pic_top, tnow = t[tnum];

        if (!look_native_top && tnow && (rd32(tnow) & 0xffff) == IMG_TYPE)
            look_native_top = tnow;
        if (look_native_top)
            t[tnum] = (u32)obj;
    }
    return 0;
}

const char *drv_look_slots(void)
{
    return "ienhance, vivid, muted, portrait, monotone, underwater, colorcreator";
}

int drv_look_slot(const char *name)
{
    u32 i;

    if (!name)
        return 0;
    for (i = 0; i < LOOK_SLOTS; i++)
        if (str_ieq(look_slots[i].name, name))
            return 1;
    return 0;
}

int drv_look_install(int cache_inv, const char *slot)
{
    static const u8 take_stock[5] = {0x5c, 0x14, 0x08, 0xfa, 0x10};
    volatile shared_t *sh;
    u32 i;
    int rc;

    (void)cache_inv;
    if (look_installed)
        return 0;
    for (i = 0; i < LOOK_SLOTS; i++)
        if (str_ieq(look_slots[i].name, slot))
            break;
    if (i == LOOK_SLOTS)
        return -1;
    rc = install_shared();
    if (rc)
        return rc;
    look_at = &look_slots[i];
    rc = drv_ui_share();
    if (rc) {
        log_printf(OMK_LOG_WARN, "look: UI_VT patch failed (%d)", rc);
        look_at = 0;
        return 20 + rc;
    }
    if (!take_installed) {
        rc = drv_code_jump(TAKE_SITE, take_stock, (void *)drv_tramp_take);
        if (rc)
            log_printf(OMK_LOG_WARN, "look: TAKE_SITE jump failed (%d), no EXIF UserComment", rc);
        else
            take_installed = 1;
    }
    if (!cc_key_installed) {
        static const u8 cc_key_stock[5] = {0xcf, 0xf0, 0xf8, 0xfe, 0xe4};

        rc = drv_code_jump(CC_KEY_SITE, cc_key_stock, (void *)drv_tramp_cc_key);
        if (rc)
            log_printf(OMK_LOG_WARN, "look: CC_KEY_SITE jump failed (%d), no INFO grain page toggle", rc);
        else
            cc_key_installed = 1;
    }
    rc = drv_edp_install();
    if (rc)
        log_printf(OMK_LOG_WARN, "look: editor not installed (%d), using stock Color Creator screen", rc);
    sh = shared();
    sh->cc_last[0] = 0;
    sh->cc_last[1] = 0;
    sh->look_slot = look_at->mode + 1;
    look_installed = 1;
    look_hint_put();
    return 0;
}

u32 drv_look_mode(void)
{
    return look_at ? look_at->mode : 0;
}

int drv_look_active(void)
{
    volatile shared_t *sh = shared();

    return sh && sh->look;
}

void drv_look_set(int on)
{
    volatile shared_t *sh = shared();

    if (!sh || !look_installed)
        return;
    sh->look = on ? 1 : 0;
    sh->look_ui = sh->look;
    sh->look_seq++;
    look_hint_put();
}

int drv_look_list(const char *const *names, u32 count, u32 current)
{
    volatile shared_t *sh = shared();
    u32 i, n;

    if (!sh || !look_installed || count > OMK_LOOK_MAX)
        return -1;
    if (count && names) {
        if (!look_names) {
            look_names = mem_alloc(OMK_LOOK_MAX * LOOK_NAME_BYTES);
            if (!look_names)
                return -2;
        }
        for (i = 0; i < count; i++) {
            u8 *dst = look_names + i * LOOK_NAME_BYTES;
            const char *src = names[i];

            n = 0;
            if (src) {
                for (; src[n] && n < LOOK_NAME_BYTES - 1; n++)
                    dst[n] = src[n] >= 32 && src[n] < 127 ? (u8)src[n] : '?';
            }
            dst[n] = 0;
        }
    }
    sh->look_count = count;
    sh->look_index = count ? current % count : 0;
    drv_edp_look((u32)look_names, sh->look_index, sh->look_count);
    return 0;
}

int drv_look_art(u32 index, const void *data, u32 size)
{
    void *blk;

    if (!look_installed || index >= OMK_LOOK_MAX || !data || !size)
        return -1;
    if (!look_arts) {
        look_arts = mem_alloc(4 * OMK_LOOK_MAX);
        if (!look_arts)
            return -2;
        mem_set(look_arts, 0, 4 * OMK_LOOK_MAX);
    }
    blk = mem_alloc(size);
    if (!blk)
        return -2;
    mem_copy(blk, data, size);
    ((volatile u32 *)look_arts)[index] = (u32)blk;
    drv_edp_look_arts((u32)look_arts);
    return 0;
}

void drv_look_stats(drv_look_info *st)
{
    volatile shared_t *sh = shared();

    if (!st)
        return;
    if (!sh) {
        st->seq = st->ui_on = st->active = st->pick = st->index = st->count = 0;
        st->swallowed = st->swallow_kind = st->dial_last = 0;
        return;
    }
    st->seq = sh->look_seq;
    st->ui_on = sh->look_ui;
    st->active = sh->look;
    st->pick = sh->look_pick;
    st->index = sh->look_index;
    st->count = sh->look_count;
    st->swallowed = sh->swallowed;
    st->swallow_kind = sh->swallow_kind;
    st->dial_last = sh->dial_last;
}

int drv_prof_base(void)
{
    return drv_setting_read(ID_COLORTONE) == NATURAL_RAW;
}

u32 drv_prof_stored_mode(void)
{
    return drv_setting_read(ID_COLORTONE);
}

int drv_prof_service(void)
{
    int r = 0;

    if (!look_installed)
        return 0;
    if (drv_ui_share_service())
        r = 1;
    if (look_text_put() > 0)
        r = 1;
    if (look_hint_put() > 0)
        r = 1;
    if (look_pics_put() > 0)
        r = 1;
    return r;
}

int drv_look_grain_tiles(const char *const *names, u32 count)
{
    volatile shared_t *sh = shared();
    u32 i, n;

    if (!look_installed || !sh || count > OMK_GRAIN_TILES)
        return -1;
    if (count && !names)
        return -1;
    if (count) {
        if (!grain_names) {
            grain_names = mem_alloc(OMK_GRAIN_TILES * LOOK_NAME_BYTES);
            if (!grain_names)
                return -2;
        }
        for (i = 0; i < count; i++) {
            u8 *dst = grain_names + i * LOOK_NAME_BYTES;
            const char *src = names[i];

            n = 0;
            if (src) {
                for (; src[n] && n < LOOK_NAME_BYTES - 1; n++)
                    dst[n] = src[n] >= 32 && src[n] < 127 ? (u8)src[n] : '?';
            }
            dst[n] = 0;
        }
        drv_edp_grain_names((u32)grain_names);
    }
    sh->grain_count = count;
    if (sh->grain_tile >= count)
        sh->grain_tile = 0;
    return 0;
}

int drv_look_grain(u32 entry, s32 tile, u32 level)
{
    volatile shared_t *sh = shared();
    u32 st;

    if (!sh || !look_installed || !sh->grain_count)
        return -2;
    if (level > G_LEVEL_MAX || tile < -1 || tile >= (s32)sh->grain_count)
        return -1;
    st = drv_lock();
    if (!sh->grain_known || entry != sh->grain_entry || !sh->grain_hold ||
        drv_ticks_since(sh->grain_hold) >= G_HOLD_US) {
        sh->grain_entry = entry;
        sh->grain_tile = tile >= 0 ? (u32)tile : 0;
        sh->grain_level = level;
        sh->grain_known = 1;
        sh->grain_hold = 0;
    }
    drv_unlock(st);
    if (sh->cc_page && drv_gui_state() == GUI_CC_EDITOR)
        drv_edp_grain_enter(sh->grain_tile, sh->grain_count, sh->grain_level);
    return 0;
}

u32 drv_look_edit_take(u32 *ev, u32 max, u32 *lost)
{
    volatile shared_t *sh = shared();
    u32 n = 0, st;

    if (lost)
        *lost = 0;
    if (!sh)
        return 0;
    st = drv_lock();
    if (sh->grain_hold && drv_ticks_since(sh->grain_hold) >= G_HOLD_US)
        sh->grain_hold = 0;
    while (n < max && sh->ed_tail != sh->ed_head)
        ev[n++] = sh->ed_ring[sh->ed_tail++ % ED_RING];
    if (lost)
        *lost = sh->ed_lost;
    sh->ed_lost = 0;
    drv_unlock(st);
    return n;
}

void drv_prof_stats(drv_prof_info *st)
{
    volatile shared_t *sh = shared();
    u32 i;

    if (!st)
        return;
    for (i = 0; i < sizeof(*st) / 4; i++)
        ((u32 *)st)[i] = 0;
    st->alloc_mode = drv_alloc_mode();
    if (sh) {
        st->takes = sh->takes;
        st->recalcs = sh->recalcs;
    }
}
