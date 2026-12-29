/* Film look C3D OpenVG cassette renderer and Color Creator widget polish for OM-5 Mark I (E144) fw 1.2.
 *
 * OM-5 Mk1 has no left editor column on the Picture Mode strip (0x0407) and no items 5373..5377, so FILMLOOK reuses
 * the camera's own Color Creator full-screen editor (SS_REC/ID_ST_SETVAL, 0x0202).
 *
 * When entering 0x0202 with Film Look active, pictprof.c calls drv_edp_look_enter() to publish EDP_LOOK and swap the
 * panel 129 side widgets ("Color" / colour sample / "Vivid ±0" -> "Prev" / "Next", sample/sign/digit blanked).
 * On CPU 1 inside C3D_MAIN, _drv_tramp_c3d (hooked at C3D_SITE = 0x60ccf624) calls drv_edp_draw(), which draws the
 * preset's CANI cassette (or fallback grey card with name in font5) and the "n / N" counter (capfont.h) using the
 * firmware's OpenVG 1.1 library, then calls eglSwapBuffers (0x60ccf239).
 *
 * drv_edp_draw runs on CPU 1, whose data cache is not coherent with CPU 0. It touches NO cached core variables:
 * drv_edp_shared is accessed strictly via the uncached alias (+ UNCACHED), .rodata tables (font5, no_presets,
 * cap_glyphs, cap_heart) strictly via the uncached alias, and work/names/arts/CANI buffers live in the uncached arena.
 * No log calls, no memory allocation, and no floating-point instructions inside drv_edp_draw. */
#include "omk_drv.h"
#include "omk_core.h"
#include "omk_log.h"
#include "omk_mem.h"
#include "capfont.h"

#define UNCACHED DRV_UNCACHED

/* drv_edp_shared, words; thunks.s _drv_tramp_c3d uses EDP_RENDERS (+4) and EDP_CPU (+8) by offset */
#define EDP_ITEMS   0                       /* enter / dial step calls (GUI task) */
#define EDP_RENDERS 1                       /* Color Creator renderer calls (CPU 1) */
#define EDP_CPU     2                       /* CPU of the last renderer call */
#define EDP_SEQ     3                       /* odd while CPU 0 updates the block */
#define EDP_MODE    4                       /* EDP_OFF (0), EDP_LOOK (4) */
#define EDP_DRAWN   5                       /* frames drawn by us */
#define EDP_FAILED  6                       /* frames left to the native renderer */
#define EDP_WORK    7                       /* arena work buffer for OpenVG path data */
#define EDP_NAMES   8                       /* film look: entries' names, LOOK_NAME bytes each (arena) */
#define EDP_INDEX   9                       /* film look: chosen entry | (count << 16) */
#define EDP_ARTS    10                      /* film look: arena u32[] of CANI pointers (0 - none) */
#define EDP_DROPPED 11                      /* points dropped when a path filled up */
#define EDP_SURF    12                      /* renderer: surface size w | (h << 16) */
#define EDP_GNAMES  13                      /* grain: tile names, LOOK_NAME bytes each (arena) */
#define EDP_GVALUE  14                      /* grain: tile | (count << 8) | (level << 16) */
#define EDP_WORDS   16                      /* one 64-byte cache line */
#define SEQ_TRIES   100000

#define EDP_OFF        0
#define EDP_LOOK       4
#define EDP_LOOK_GRAIN 8

#define LABELS_STOCK   0
#define LABELS_LOOK    1
#define LABELS_GRAIN   2
#define LOOK_NAME   32
#define MAX_PTS     320
#define MAX_SEG     352
#define EDP_SEG_SIZE MAX_SEG
#define EDP_WORK_SIZE (EDP_SEG_SIZE + 4 * MAX_PTS)

typedef char edp_layout_ok[4 * EDP_RENDERS == 4 && 4 * EDP_CPU == 8 && sizeof(u32) * EDP_WORDS == 64 ? 1 : -1];
u32 drv_edp_shared[EDP_WORDS] __attribute__((aligned(64), section(".data.cpu_shared")));

static volatile u32 *edp(void)
{
    return (volatile u32 *)((u32)drv_edp_shared + UNCACHED);
}

/* E144 C3D_MAIN Color Creator renderer hook (single 16-byte icache line 0x60ccf620..0x60ccf62f) */
#define C3D_SITE    0x60ccf624u
#define C3D_SWAP    0x60ccf239u
#define SURFACE_W   0x62565c38u
#define SURFACE_H   0x62565c3cu

extern void drv_tramp_c3d(void);
u32 drv_gui_state(void);                    /* pictprof.c */
int drv_look_labels(void);                  /* pictprof.c: 1 when Prev/Next icons are installed */
int drv_look_grain_labels(void);            /* pictprof.c: 1 when Type/Strength icons are installed */

/* Panel 129 (Color Creator 0x0202) widget state words in Section 7 data (writable CPU 0 cached memory,
 * outside DbgSup 0x60000200..0x60cbe800). Access cached on CPU 0 to match the firmware's own view. */
#define GUI_CC_EDITOR   0x0202u
#define LABEL_REAR_DIAL 0x61020c2cu         /* upper-right "Color" (56x26) */
#define LABEL_FRONT_DIAL 0x61020ce4u        /* lower-right "Vivid" (52x26) */
#define PIC_COLOR       4221u
#define PIC_VIVID       4222u
#define PIC_PREV        4234u
#define PIC_NEXT        4235u
#define PIC_TYPE        4240u
#define PIC_STRENGTH    4241u
#define PIC_BLANK       4226u               /* native t=1 blank stub */

#define SAMPLE_BASE     0x61020c40u
#define SAMPLE_COUNT    8u
static const u16 sample_stock[SAMPLE_COUNT] = {4228, 4229, 4230, 4231, 4232, 4233, 4226, 4227};

#define VIVID_SIGN_BASE 0x61020cf8u
#define VIVID_SIGN_COUNT 3u
static const u16 vivid_sign_stock[VIVID_SIGN_COUNT] = {4107, 1132, 1120};

#define VIVID_DIGIT_BASE 0x61020d30u
#define VIVID_DIGIT_COUNT 6u
static const u16 vivid_digit_stock[VIVID_DIGIT_COUNT] = {1130, 1121, 1122, 1123, 1124, 1125};

static void word_swap(u32 addr, u32 stock, u32 repl, int on)
{
    volatile u32 *w = (volatile u32 *)addr;
    u32 v = *w;
    u32 want = on ? repl : stock;

    if (v != want) {
        if (v == stock || v == repl || v == PIC_PREV || v == PIC_NEXT || v == PIC_TYPE || v == PIC_STRENGTH)
            *w = want;
    }
}

static void labels(int state)
{
    u32 i, rear = PIC_COLOR, front = PIC_VIVID;
    int look_on = state != LABELS_STOCK;

    if (state == LABELS_LOOK && drv_look_labels()) {
        rear = PIC_PREV;
        front = PIC_NEXT;
    } else if (state == LABELS_GRAIN && drv_look_grain_labels()) {
        rear = PIC_STRENGTH;                /* rear (sub) dial steps strength Off..High */
        front = PIC_TYPE;                   /* front (main) dial steps grain tile */
    }
    word_swap(LABEL_REAR_DIAL, PIC_COLOR, rear, look_on);
    word_swap(LABEL_FRONT_DIAL, PIC_VIVID, front, look_on);
    for (i = 0; i < SAMPLE_COUNT; i++)
        word_swap(SAMPLE_BASE + 16 * i, sample_stock[i], PIC_BLANK, look_on);
    for (i = 0; i < VIVID_SIGN_COUNT; i++)
        word_swap(VIVID_SIGN_BASE + 16 * i, vivid_sign_stock[i], PIC_BLANK, look_on);
    for (i = 0; i < VIVID_DIGIT_COUNT; i++)
        word_swap(VIVID_DIGIT_BASE + 16 * i, vivid_digit_stock[i], PIC_BLANK, look_on);
}

/* OpenVG 1.1 direct entries (identical to om5m2 fw 1.1) and E144 eglSwapBuffers wrapper */
static const struct {
    u32 addr;
    u8 bytes[8];
} fingerprint[] = {
    {0x613dab09, {0x93, 0x87, 0x82, 0x96, 0xcd, 0x55, 0xf6, 0x00}},   /* vgCreatePath */
    {0x613dab37, {0x87, 0x82, 0xcd, 0x29, 0xf6, 0x00, 0x04, 0xb0}},   /* vgClearPath */
    {0x613dabd5, {0x93, 0x87, 0x82, 0x96, 0xcd, 0x89, 0xf5, 0x00}},   /* vgAppendPathData */
    {0x613dacf8, {0x46, 0x0c, 0x83, 0xcd, 0x67, 0xf4, 0x00, 0x04}},   /* vgDrawPath */
    {0x613dab53, {0x82, 0xcd, 0x0e, 0xf6, 0x00, 0x04, 0xb0, 0x00}},   /* vgDestroyPath */
    {0x613dad41, {0xcd, 0x21, 0xf4, 0x00, 0x04, 0x00, 0xb0, 0x00}},   /* vgCreatePaint */
    {0x613dadc0, {0x87, 0x82, 0xcd, 0xa0, 0xf3, 0x00, 0x04, 0xb0}},   /* vgSetColor */
    {0x613dad89, {0x87, 0x82, 0xcd, 0xd7, 0xf3, 0x00, 0x04, 0xb0}},   /* vgSetPaint */
    {0x613dad5a, {0x82, 0xcd, 0x07, 0xf4, 0x00, 0x04, 0xb0, 0x00}},   /* vgDestroyPaint */
    {0x613da315, {0x87, 0x82, 0xcd, 0x4b, 0xfe, 0x00, 0x04, 0xb0}},   /* vgSeti */
    {0x613da331, {0x92, 0x87, 0x82, 0xcd, 0x2e, 0xfe, 0x00, 0x04}},   /* vgSetfv */
    {0x613da235, {0xcd, 0x2d, 0xff, 0x00, 0x04, 0xb0, 0x00, 0xc8}},   /* vgLoadIdentity */
    {0x613daad8, {0x93, 0x46, 0x08, 0x83, 0xf1, 0xd6, 0xcd, 0x84}},   /* vgClear */
    {0x613da2f9, {0x87, 0x82, 0xcd, 0x67, 0xfe, 0x00, 0x04, 0xb0}},   /* vgSetf */
    {C3D_SWAP,   {0xfc, 0xa0, 0x20, 0x5c, 0x56, 0x62, 0xfc, 0xa1}},   /* E144 eglSwapBuffers wrapper */
};

static u8 edp_installed;

int drv_edp_install(void)
{
    static const u8 c3d_stock[5] = {0x3c, 0x20, 0x18, 0x85, 0xf0};
    void *work;
    u32 i, k;
    int rc;

    if (edp_installed)
        return 0;
    for (i = 0; i < sizeof(fingerprint) / sizeof(fingerprint[0]); i++)
        for (k = 0; k < sizeof(fingerprint[0].bytes); k++)
            if (((const volatile u8 *)fingerprint[i].addr)[k] != fingerprint[i].bytes[k]) {
                log_printf(OMK_LOG_WARN, "look: editor: firmware code at %08x differs", fingerprint[i].addr);
                return 1;
            }
    work = mem_alloc(EDP_WORK_SIZE);
    if (!work)
        return 2;
    edp()[EDP_WORK] = (u32)work;
    rc = drv_code_jump(C3D_SITE, c3d_stock, (void *)drv_tramp_c3d);
    if (rc) {
        log_printf(OMK_LOG_WARN, "look: editor: C3D_SITE jump failed (%d)", rc);
        edp()[EDP_WORK] = 0;
        mem_free(work);
        return 3;
    }
    edp_installed = 1;
    return 0;
}

void drv_edp_look(u32 names, u32 index, u32 count)
{
    volatile u32 *e = edp();
    u32 st = drv_lock();

    e[EDP_SEQ]++;
    e[EDP_NAMES] = names;
    e[EDP_INDEX] = (index & 0xffffu) | (count << 16);
    e[EDP_SEQ]++;
    drv_unlock(st);
}

void drv_edp_look_arts(u32 table)
{
    volatile u32 *e = edp();
    u32 st = drv_lock();

    e[EDP_SEQ]++;
    e[EDP_ARTS] = table;
    e[EDP_SEQ]++;
    drv_unlock(st);
}

/* GUI task: entering 0x0202 or stepping a preset while inside 0x0202 */
void drv_edp_look_enter(u32 index, u32 count)
{
    volatile u32 *e = edp();
    u32 st = drv_lock();

    e[EDP_ITEMS]++;
    e[EDP_SEQ]++;
    e[EDP_INDEX] = (index & 0xffffu) | (count << 16);
    e[EDP_MODE] = EDP_LOOK;
    e[EDP_SEQ]++;
    drv_unlock(st);
    labels(LABELS_LOOK);
}

void drv_edp_grain_names(u32 names)
{
    volatile u32 *e = edp();
    u32 st = drv_lock();

    e[EDP_SEQ]++;
    e[EDP_GNAMES] = names;
    e[EDP_SEQ]++;
    drv_unlock(st);
}

void drv_edp_grain_enter(u32 tile, u32 count, u32 level)
{
    volatile u32 *e = edp();
    u32 st = drv_lock();

    e[EDP_ITEMS]++;
    e[EDP_SEQ]++;
    e[EDP_GVALUE] = (tile & 0xffu) | ((count & 0xffu) << 8) | ((level & 0xffu) << 16);
    e[EDP_MODE] = EDP_LOOK_GRAIN;
    e[EDP_SEQ]++;
    drv_unlock(st);
    labels(LABELS_GRAIN);
}

/* GUI task: leaving 0x0202 via OK (RA_CC_EXIT_WRITE) */
void drv_edp_look_leave(void)
{
    volatile u32 *e = edp();
    u32 st = drv_lock();

    if (e[EDP_MODE] != EDP_OFF) {
        e[EDP_SEQ]++;
        e[EDP_MODE] = EDP_OFF;
        e[EDP_SEQ]++;
    }
    drv_unlock(st);
    labels(LABELS_STOCK);
}

#define DROP_TOLD_MS 5000u

void drv_edp_service(void)
{
    static u32 drop_seen, drop_ms, out_ticks;
    volatile u32 *e = edp();
    u32 mode = e[EDP_MODE], dropped = e[EDP_DROPPED], now;

    if (dropped != drop_seen) {
        now = omk_ms();
        if (!drop_ms || now - drop_ms >= DROP_TOLD_MS) {
            log_printf(OMK_LOG_WARN, "editor: %u points did not fit their paths since the last report (mode %u): "
                       "the drawing is incomplete", dropped - drop_seen, mode);
            drop_seen = dropped;
            drop_ms = now | 1;
        }
    }
    if (mode != EDP_OFF) {
        if (drv_gui_state() == GUI_CC_EDITOR) {
            out_ticks = 0;
        } else if (++out_ticks >= 3) {
            u32 st = drv_lock();

            if (e[EDP_MODE] != EDP_OFF) {
                e[EDP_SEQ]++;
                e[EDP_MODE] = EDP_OFF;
                e[EDP_SEQ]++;
            }
            drv_unlock(st);
            mode = EDP_OFF;
            out_ticks = 0;
        }
    } else {
        out_ticks = 0;
    }
    if (mode == EDP_OFF)
        labels(LABELS_STOCK);
}

void drv_edp_stats(u32 *items, u32 *renders, u32 *cpu, u32 *drawn, u32 *failed)
{
    volatile u32 *e = edp();

    if (items) *items = e[EDP_ITEMS];
    if (renders) *renders = e[EDP_RENDERS];
    if (cpu) *cpu = e[EDP_CPU];
    if (drawn) *drawn = e[EDP_DRAWN];
    if (failed) *failed = e[EDP_FAILED];
}

#ifdef OMK_DEBUG
void drv_edp_gaps(u32 *min, u32 *last, u32 *count)
{
    if (min) *min = 0;
    if (last) *last = 0;
    if (count) *count = 0;
}
#endif

/* ------------------------------------------------------------------------------------------------------------------
 * CPU 1 OpenVG 1.1 renderer (called from _drv_tramp_c3d in C3D_MAIN) */
u32 drv_vg_create_path(u32 format, u32 type, u32 scale, u32 bias, u32 seg_hint, u32 coord_hint, u32 caps);
void drv_vg_clear_path(u32 path, u32 caps);
void drv_vg_append(u32 path, u32 nseg, const u8 *seg, const void *data);
void drv_vg_draw_path(u32 path, u32 modes);
void drv_vg_destroy_path(u32 path);
u32 drv_vg_create_paint(void);
void drv_vg_set_color(u32 paint, u32 rgba);
void drv_vg_set_paint(u32 paint, u32 modes);
void drv_vg_destroy_paint(u32 paint);
void drv_vg_seti(u32 type, u32 value);
void drv_vg_setfv(u32 type, u32 count, const u32 *values);
void drv_vg_setf(u32 type, u32 value);
void drv_vg_load_identity(void);
void drv_vg_clear(u32 x, u32 y, u32 w, u32 h);
void drv_c3d_swap(void);

#define VG_MATRIX_MODE 0x1100
#define VG_MATRIX_PATH_USER_TO_SURFACE 0x1400
#define VG_FILL_RULE 0x1101
#define VG_EVEN_ODD 0x1900
#define VG_NON_ZERO 0x1901
#define VG_BLEND_MODE 0x1104
#define VG_BLEND_SRC_OVER 0x2001
#define VG_MASKING 0x1130
#define VG_SCISSORING 0x1131
#define VG_CLEAR_COLOR 0x1121
#define VG_PATH_DATATYPE_S_16 1
#define VG_PATH_CAPABILITY_ALL 0xfff
#define VG_STROKE_PATH 1
#define VG_FILL_PATH 2
#define VG_STROKE_LINE_WIDTH 0x1110
#define VG_STROKE_CAP_STYLE 0x1111
#define VG_CAP_BUTT 0x1700
#define VG_STROKE_JOIN_STYLE 0x1112
#define VG_JOIN_ROUND 0x1801
#define F_1_5 0x3fc00000u
#define F_QUARTER 0x3e800000u
#define VG_MOVE_TO_ABS 2
#define VG_LINE_TO_ABS 4
#define VG_CLOSE_PATH 0

#define Q 4                                 /* quarter pixels */
#define C_HALF (100 * Q)
#define C_BACK (C_HALF + 10 * Q)
#define CANI_HEAD 64
#define ART_SURFACE (256 * Q)
#define ART_TOP 84
#define ART_LIFT (ART_TOP * Q - (ART_SURFACE / 2 - C_BACK))
#define LOOK_LINE_ART (-58 * Q + ART_LIFT)
#define LOOK_NONE 0x7fffffff
#define LOOK_HALF_W (112 * Q)
#define LOOK_HALF_H (46 * Q)
#define LOOK_TEXT_W 208
#define LOOK_CAP_RGBA 0xb4b4b4ffu

typedef char look_line_is_cap_top[ART_SURFACE / 2 - LOOK_LINE_ART == CAP_TOP * Q ? 1 : -1];

typedef struct {
    u32 path, paint, color;
    u8 *seg;
    s16 *xy;
    u32 ns, np, start;
    u32 dropped;
    s32 cx, cy;
} pen;

static void put(pen *p, s32 x, s32 y)
{
    if (p->np >= MAX_PTS || p->ns >= MAX_SEG - 1) {
        p->dropped++;
        return;
    }
    p->seg[p->ns++] = p->start ? VG_MOVE_TO_ABS : VG_LINE_TO_ABS;
    p->start = 0;
    p->xy[2 * p->np] = (s16)x;
    p->xy[2 * p->np + 1] = (s16)y;
    p->np++;
}

static void end_sub(pen *p)
{
    if (!p->start && p->ns < MAX_SEG)
        p->seg[p->ns++] = VG_CLOSE_PATH;
    p->start = 1;
}

static void fill(pen *p, u32 rgba)
{
    end_sub(p);
    if (p->np >= 3) {
        drv_vg_clear_path(p->path, VG_PATH_CAPABILITY_ALL);
        drv_vg_append(p->path, p->ns, p->seg, p->xy);
        if (rgba != p->color)
            drv_vg_set_color(p->paint, rgba);
        p->color = rgba;
        drv_vg_draw_path(p->path, VG_FILL_PATH);
    }
    p->ns = p->np = 0;
}

static void stroke(pen *p, u32 rgba, u32 width)
{
    end_sub(p);
    if (p->np >= 2) {
        drv_vg_clear_path(p->path, VG_PATH_CAPABILITY_ALL);
        drv_vg_append(p->path, p->ns, p->seg, p->xy);
        if (rgba != p->color)
            drv_vg_set_color(p->paint, rgba);
        p->color = rgba;
        drv_vg_setf(VG_STROKE_LINE_WIDTH, width);
        drv_vg_draw_path(p->path, VG_STROKE_PATH);
    }
    p->ns = p->np = 0;
}

static void rect(pen *p, s32 x, s32 y, s32 hw, s32 hh)
{
    put(p, x - hw, y - hh);
    put(p, x + hw, y - hh);
    put(p, x + hw, y + hh);
    put(p, x - hw, y + hh);
    end_sub(p);
}

/* font5: Glyphs 0x20..0x7E of the classic 5x7 font of the Adafruit GFX Library (glcdfont.c),
 * BSD 2-Clause, Copyright (c) 2012 Adafruit Industries; see NOTICE (OMKit/NOTICE). */
static const u8 font5[95][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5f, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7f, 0x14, 0x7f, 0x14},
    {0x24, 0x2a, 0x7f, 0x2a, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62}, {0x36, 0x49, 0x56, 0x20, 0x50}, {0x00, 0x08, 0x07, 0x03, 0x00},
    {0x00, 0x1c, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1c, 0x00}, {0x2a, 0x1c, 0x7f, 0x1c, 0x2a}, {0x08, 0x08, 0x3e, 0x08, 0x08},
    {0x00, 0x80, 0x70, 0x30, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x00, 0x60, 0x60, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02},
    {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00}, {0x72, 0x49, 0x49, 0x49, 0x46}, {0x21, 0x41, 0x49, 0x4d, 0x33},
    {0x18, 0x14, 0x12, 0x7f, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3c, 0x4a, 0x49, 0x49, 0x31}, {0x41, 0x21, 0x11, 0x09, 0x07},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x46, 0x49, 0x49, 0x29, 0x1e}, {0x00, 0x00, 0x14, 0x00, 0x00}, {0x00, 0x40, 0x34, 0x00, 0x00},
    {0x00, 0x08, 0x14, 0x22, 0x41}, {0x14, 0x14, 0x14, 0x14, 0x14}, {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x59, 0x09, 0x06},
    {0x3e, 0x41, 0x5d, 0x59, 0x4e}, {0x7c, 0x12, 0x11, 0x12, 0x7c}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22},
    {0x7f, 0x41, 0x41, 0x41, 0x3e}, {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01}, {0x3e, 0x41, 0x41, 0x51, 0x73},
    {0x7f, 0x08, 0x08, 0x08, 0x7f}, {0x00, 0x41, 0x7f, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41},
    {0x7f, 0x40, 0x40, 0x40, 0x40}, {0x7f, 0x02, 0x1c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e},
    {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46}, {0x26, 0x49, 0x49, 0x49, 0x32},
    {0x03, 0x01, 0x7f, 0x01, 0x03}, {0x3f, 0x40, 0x40, 0x40, 0x3f}, {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x03, 0x04, 0x78, 0x04, 0x03}, {0x61, 0x59, 0x49, 0x4d, 0x43}, {0x00, 0x7f, 0x41, 0x41, 0x41},
    {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x41, 0x7f}, {0x04, 0x02, 0x01, 0x02, 0x04}, {0x40, 0x40, 0x40, 0x40, 0x40},
    {0x00, 0x03, 0x07, 0x08, 0x00}, {0x20, 0x54, 0x54, 0x78, 0x40}, {0x7f, 0x28, 0x44, 0x44, 0x38}, {0x38, 0x44, 0x44, 0x44, 0x28},
    {0x38, 0x44, 0x44, 0x28, 0x7f}, {0x38, 0x54, 0x54, 0x54, 0x18}, {0x00, 0x08, 0x7e, 0x09, 0x02}, {0x18, 0xa4, 0xa4, 0x9c, 0x78},
    {0x7f, 0x08, 0x04, 0x04, 0x78}, {0x00, 0x44, 0x7d, 0x40, 0x00}, {0x20, 0x40, 0x40, 0x3d, 0x00}, {0x7f, 0x10, 0x28, 0x44, 0x00},
    {0x00, 0x41, 0x7f, 0x40, 0x00}, {0x7c, 0x04, 0x78, 0x04, 0x78}, {0x7c, 0x08, 0x04, 0x04, 0x78}, {0x38, 0x44, 0x44, 0x44, 0x38},
    {0xfc, 0x18, 0x24, 0x24, 0x18}, {0x18, 0x24, 0x24, 0x18, 0xfc}, {0x7c, 0x08, 0x04, 0x04, 0x08}, {0x48, 0x54, 0x54, 0x54, 0x24},
    {0x04, 0x04, 0x3f, 0x44, 0x24}, {0x3c, 0x40, 0x40, 0x20, 0x7c}, {0x1c, 0x20, 0x40, 0x20, 0x1c}, {0x3c, 0x40, 0x30, 0x40, 0x3c},
    {0x44, 0x28, 0x10, 0x28, 0x44}, {0x4c, 0x90, 0x90, 0x90, 0x7c}, {0x44, 0x64, 0x54, 0x4c, 0x44}, {0x00, 0x08, 0x36, 0x41, 0x00},
    {0x00, 0x00, 0x77, 0x00, 0x00}, {0x00, 0x41, 0x36, 0x08, 0x00}, {0x02, 0x01, 0x02, 0x04, 0x02},
};
static const u8 no_presets[] = "no presets";

static u32 text_len(const volatile u8 *t, u32 max)
{
    u32 n = 0;

    while (n < max && t[n])
        n++;
    return n;
}

static void glyph(pen *p, const volatile u8 *cols, u32 n, s32 x, s32 y, s32 s, u32 rgba)
{
    s32 x0, top, bottom;
    u32 col, bits, row, r0;

    for (col = 0; col < n; col++) {
        bits = cols[col];
        x0 = x + (s32)col * s * Q;
        for (row = 0; row < 8;) {
            if (!(bits >> row & 1)) {
                row++;
                continue;
            }
            for (r0 = row; row < 8 && bits >> row & 1; row++)
                ;
            if (p->np + 4 > MAX_PTS || p->ns + 5 > MAX_SEG)
                fill(p, rgba);
            top = y - (s32)r0 * s * Q;
            bottom = y - (s32)row * s * Q;
            put(p, x0, top);
            put(p, x0 + s * Q, top);
            put(p, x0 + s * Q, bottom);
            put(p, x0, bottom);
            end_sub(p);
        }
    }
}

static void text(pen *p, const volatile u8 *t, u32 n, s32 cx, s32 y, s32 s, u32 rgba)
{
    const volatile u8 *f = (const volatile u8 *)((u32)font5 + UNCACHED);
    s32 x = cx - ((s32)(6 * n) - 1) * s * Q / 2;
    u32 i, c;

    for (i = 0; i < n; i++, x += 6 * s * Q) {
        c = t[i];
        if (c < 32 || c > 126)
            c = '?';
        glyph(p, f + (c - 32) * 5, 5, x, y, s, rgba);
    }
    fill(p, rgba);
}

static void draw_art(pen *p, u32 art, s32 lift)
{
    const volatile u8 *b = (const volatile u8 *)art;
    u32 count = b[8] | b[9] << 8, r, o = CANI_HEAD, op, caps, rgba, width, nseg, npts, i;
    s32 dx = p->cx - (s32)(b[4] | b[5] << 8) * Q / 2, dy = p->cy - (s32)(b[6] | b[7] << 8) * Q / 2 + lift;
    const volatile u8 *seg;
    const volatile u8 *xy;

    for (r = 0; r < count; r++, o += 16 + ((nseg + 3) & ~3u) + 4 * npts) {
        op = b[o];
        caps = b[o + 1];
        rgba = (u32)b[o + 4] | (u32)b[o + 5] << 8 | (u32)b[o + 6] << 16 | (u32)b[o + 7] << 24;
        width = (u32)b[o + 8] | (u32)b[o + 9] << 8 | (u32)b[o + 10] << 16 | (u32)b[o + 11] << 24;
        nseg = b[o + 12] | b[o + 13] << 8;
        npts = b[o + 14] | b[o + 15] << 8;
        if (nseg > MAX_SEG || npts > MAX_PTS)
            return;
        seg = b + o + 16;
        xy = seg + ((nseg + 3) & ~3u);
        for (i = 0; i < nseg; i++)
            p->seg[i] = seg[i];
        for (i = 0; i < npts; i++) {
            p->xy[2 * i] = (s16)((s32)(s16)(xy[4 * i] | xy[4 * i + 1] << 8) + dx);
            p->xy[2 * i + 1] = (s16)((s32)(s16)(xy[4 * i + 2] | xy[4 * i + 3] << 8) + dy);
        }
        p->ns = nseg;
        p->np = npts;
        p->start = 1;
        if (op == 3) {
            drv_vg_seti(VG_STROKE_CAP_STYLE, VG_CAP_BUTT + (caps < 3 ? caps : 0));
            stroke(p, rgba, width);
            drv_vg_seti(VG_STROKE_CAP_STYLE, VG_CAP_BUTT);
        } else if (op == 2) {
            drv_vg_seti(VG_FILL_RULE, VG_EVEN_ODD);
            fill(p, rgba);
            drv_vg_seti(VG_FILL_RULE, VG_NON_ZERO);
        } else {
            fill(p, rgba);
        }
    }
}

static s32 look_card(pen *p, u32 names, u32 index, u32 count, u32 arts)
{
    const volatile u8 *t;
    u32 n, art = 0;
    s32 s, cy = p->cy + C_BACK - LOOK_HALF_H;

    if (arts && names && index < count)
        art = ((const volatile u32 *)arts)[index];
    if (art) {
        draw_art(p, art, ART_LIFT);
        return p->cy + LOOK_LINE_ART;
    }
    rect(p, p->cx, cy, LOOK_HALF_W, LOOK_HALF_H);
    fill(p, 0x5a5a5ae8u);
    put(p, p->cx - LOOK_HALF_W, cy - LOOK_HALF_H);
    put(p, p->cx + LOOK_HALF_W, cy - LOOK_HALF_H);
    put(p, p->cx + LOOK_HALF_W, cy + LOOK_HALF_H);
    put(p, p->cx - LOOK_HALF_W, cy + LOOK_HALF_H);
    end_sub(p);
    stroke(p, 0x9a9a9aff, F_1_5);
    if (!names || !count || index >= count) {
        text(p, (const volatile u8 *)((u32)no_presets + UNCACHED), sizeof(no_presets) - 1, p->cx, cy + 8 * Q, 2,
             0xf0f0f0ffu);
        return LOOK_NONE;
    }
    t = (const volatile u8 *)(names + LOOK_NAME * index);
    n = text_len(t, LOOK_NAME - 1);
    s = 12 * (s32)n - 2 <= LOOK_TEXT_W ? 2 : 1;
    text(p, t, n, p->cx, cy + (s == 2 ? 7 : 4) * Q, s, 0xf8f8f8ffu);
    return p->cy + LOOK_LINE_ART;
}

static void sign10(pen *p, const volatile u16 *cols, u32 n, s32 x, s32 y, u32 rgba)
{
    u32 col, bits, row, r0;

    for (col = 0; col < n; col++) {
        bits = cols[col];
        for (row = 0; row < CAP_H;) {
            if (!(bits >> row & 1)) {
                row++;
                continue;
            }
            for (r0 = row; row < CAP_H && bits >> row & 1; row++)
                ;
            if (p->np + 4 > MAX_PTS || p->ns + 5 > MAX_SEG)
                fill(p, rgba);
            put(p, x + (s32)col * Q, y - (s32)r0 * Q);
            put(p, x + (s32)(col + 1) * Q, y - (s32)r0 * Q);
            put(p, x + (s32)(col + 1) * Q, y - (s32)row * Q);
            put(p, x + (s32)col * Q, y - (s32)row * Q);
            end_sub(p);
        }
    }
}

static void counter(pen *p, const u8 *t, u32 n, s32 cx, s32 y)
{
    const volatile u16 *g = (const volatile u16 *)((u32)cap_glyphs + UNCACHED);
    s32 x = (cx / Q - (s32)cap_width(t, n, 0) / 2) * Q;
    u32 i;
    int s;

    for (i = 0; i < n; i++)
        if ((s = cap_sign(t[i])) >= 0)
            sign10(p, g + s * CAP_W, CAP_W, x + (s32)cap_x(t, n, i, 0) * Q, y, LOOK_CAP_RGBA);
    fill(p, LOOK_CAP_RGBA);
}

static void draw_look(pen *p, u32 names, u32 index, u32 count, u32 arts)
{
    u8 num[24];
    s32 y = look_card(p, names, index, count, arts);

    if (y == LOOK_NONE)
        return;
    counter(p, num, cap_text(num, index + 1, count), p->cx, y);
}

/* Grain cassette (EDP_LOOK_GRAIN): same position as presets' cassette, split 2/3 : 1/3 with tile name on top and
 * 4 square pictograms Off / Low / Med / High below; "n / N" counter underneath. All .rodata tables read uncached. */
#define GR_X0 20
#define GR_Y0 84
#define GR_X1 236
#define GR_Y1 180
#define GR_SPLIT 148
#define GR_SQ 22
#define GR_SQ_Y 153
#define GR_DOTS 24
static const u8 gr_sq_x[4] = {36, 90, 143, 197};
static const u8 gr_dots[GR_DOTS][2] = {
    {8, 10}, {19, 2}, {17, 18}, {1, 2}, {5, 18}, {17, 9}, {12, 2}, {12, 14}, {6, 4}, {3, 9}, {4, 13}, {11, 6},
    {17, 14}, {2, 16}, {7, 1}, {14, 17}, {14, 5}, {18, 5}, {15, 1}, {8, 18}, {12, 11}, {8, 13}, {8, 7}, {1, 5}};
static const u8 gr_ndots[4] = {0, 6, 13, 24};
static const u8 none_name[] = "NONE";

static void box(pen *p, s32 x0, s32 y0, s32 x1, s32 y1)
{
    s32 dx = p->cx - ART_SURFACE / 2, dy = p->cy - ART_SURFACE / 2 + ART_LIFT;

    put(p, dx + x0 * Q, dy + (256 - y0) * Q);
    put(p, dx + x1 * Q, dy + (256 - y0) * Q);
    put(p, dx + x1 * Q, dy + (256 - y1) * Q);
    put(p, dx + x0 * Q, dy + (256 - y1) * Q);
    end_sub(p);
}

static void text_at(pen *p, const volatile u8 *t, u32 n, s32 x, s32 y, s32 s, u32 rgba)
{
    s32 dx = p->cx - ART_SURFACE / 2, dy = p->cy - ART_SURFACE / 2 + ART_LIFT;

    text(p, t, n, dx + x * Q + ((s32)(6 * n) - 1) * s * Q / 2, dy + (256 - y) * Q, s, rgba);
}

static void draw_look_grain(pen *p, u32 names, u32 tile, u32 count, u32 level)
{
    const volatile u8 *sx = (const volatile u8 *)((u32)gr_sq_x + UNCACHED);
    const volatile u8 *dots = (const volatile u8 *)((u32)gr_dots + UNCACHED);
    const volatile u8 *nd = (const volatile u8 *)((u32)gr_ndots + UNCACHED);
    const volatile u8 *t;
    u8 name[LOOK_NAME], num[24];
    u32 k, i, n, c;
    s32 s, x, y;

    box(p, GR_X0, GR_Y0, GR_X1, GR_Y1);
    fill(p, 0x101418ffu);
    box(p, GR_X0 + 1, GR_Y0 + 1, GR_X1 - 1, GR_SPLIT);
    fill(p, 0x3a3f46ffu);
    box(p, GR_X0 + 1, GR_Y0 + 1, GR_X1 - 1, GR_Y0 + 3);
    fill(p, 0x808287ffu);
    box(p, GR_X0 + 1, GR_SPLIT + 1, GR_X1 - 1, GR_Y1 - 1);
    fill(p, 0x24272bffu);

    if (level < 4)
        box(p, sx[level] - 3, GR_SQ_Y - 3, sx[level] + GR_SQ + 3, GR_SQ_Y + GR_SQ + 3);
    fill(p, 0xf0e020ffu);
    for (k = 0; k < 4; k++)
        box(p, sx[k] - 1, GR_SQ_Y - 1, sx[k] + GR_SQ + 1, GR_SQ_Y + GR_SQ + 1);
    fill(p, 0x6a6e74ffu);
    if (level < 4) {
        box(p, sx[level] - 1, GR_SQ_Y - 1, sx[level] + GR_SQ + 1, GR_SQ_Y + GR_SQ + 1);
        fill(p, 0x101418ffu);
    }
    for (k = 0; k < 4; k++)
        box(p, sx[k], GR_SQ_Y, sx[k] + GR_SQ, GR_SQ_Y + GR_SQ);
    fill(p, 0xd8d6d0ffu);

    for (i = 0; i < 7; i++)
        box(p, sx[0] + 4 + 2 * (s32)i, GR_SQ_Y + 16 - 2 * (s32)i, sx[0] + 6 + 2 * (s32)i, GR_SQ_Y + 18 - 2 * (s32)i);
    for (k = 1; k < 4; k++)
        for (i = 0; i < nd[k]; i++)
            box(p, sx[k] + dots[2 * i], GR_SQ_Y + dots[2 * i + 1], sx[k] + dots[2 * i] + 2, GR_SQ_Y + dots[2 * i + 1] + 2);
    fill(p, 0x2a2a2affu);

    if (names && tile < count) {
        t = (const volatile u8 *)(names + LOOK_NAME * tile);
        for (n = 0; n < LOOK_NAME - 1 && t[n]; n++) {
            c = t[n];
            name[n] = (u8)(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
        }
    } else {
        for (n = 0; n < sizeof(none_name) - 1; n++)
            name[n] = ((const volatile u8 *)((u32)none_name + UNCACHED))[n];
    }
    s = 12 * (s32)n - 2 <= GR_X1 - GR_X0 - 26 ? 2 : 1;
    x = 128 - ((s32)(6 * n) - 1) * s / 2;
    y = GR_Y0 + 1 + (GR_SPLIT - GR_Y0 - 1 - 7 * s) / 2;
    text_at(p, name, n, x, y, s, 0xf0f0f0ffu);
    if (count && tile < count)
        counter(p, num, cap_text(num, tile + 1, count), p->cx, p->cy + LOOK_LINE_ART);
}

/* From _drv_tramp_c3d on CPU 1. Returns 1 when our cassette frame was drawn and swapped, 0 to run stock Color Creator. */
int drv_edp_draw(void)
{
    volatile u32 *e = edp();
    u32 s, mode = EDP_OFF, names = 0, index = 0, arts = 0, gnames = 0, gvalue = 0, work = 0, w, h, paint, k;
    u32 zero[4];
    pen p;

    mode = e[EDP_MODE];
    if (mode != EDP_LOOK && mode != EDP_LOOK_GRAIN)
        return 0;
    for (k = 0; k < SEQ_TRIES; k++) {
        s = e[EDP_SEQ];
        if (s & 1)
            continue;
        mode = e[EDP_MODE];
        names = e[EDP_NAMES];
        index = e[EDP_INDEX];
        arts = e[EDP_ARTS];
        gnames = e[EDP_GNAMES];
        gvalue = e[EDP_GVALUE];
        work = e[EDP_WORK];
        if (e[EDP_SEQ] == s)
            break;
    }
    w = *(volatile u32 *)SURFACE_W;
    h = *(volatile u32 *)SURFACE_H;
    if (k == SEQ_TRIES || (mode != EDP_LOOK && mode != EDP_LOOK_GRAIN) || !work ||
        w < 256 || h < 256 || w > 1024 || h > 1024) {
        e[EDP_FAILED]++;
        return 0;
    }
    p.seg = (u8 *)work;
    p.xy = (s16 *)(work + EDP_SEG_SIZE);
    p.ns = p.np = 0;
    p.dropped = 0;
    p.start = 1;
    p.color = 0;
    p.cx = (s32)(w * Q / 2);
    p.cy = (s32)(h * Q / 2);
    p.path = drv_vg_create_path(0, VG_PATH_DATATYPE_S_16, F_QUARTER, 0, MAX_SEG, 2 * MAX_PTS, VG_PATH_CAPABILITY_ALL);
    if (!p.path) {
        e[EDP_FAILED]++;
        return 0;
    }
    p.paint = paint = drv_vg_create_paint();
    if (!paint) {
        drv_vg_destroy_path(p.path);
        e[EDP_FAILED]++;
        return 0;
    }
    for (k = 0; k < 4; k++)
        zero[k] = 0;
    drv_vg_setfv(VG_CLEAR_COLOR, 4, zero);
    drv_vg_clear(0, 0, w, h);
    drv_vg_seti(VG_MATRIX_MODE, VG_MATRIX_PATH_USER_TO_SURFACE);
    drv_vg_load_identity();
    drv_vg_seti(VG_FILL_RULE, VG_NON_ZERO);
    drv_vg_seti(VG_BLEND_MODE, VG_BLEND_SRC_OVER);
    drv_vg_seti(VG_MASKING, 0);
    drv_vg_seti(VG_SCISSORING, 0);
    drv_vg_seti(VG_STROKE_CAP_STYLE, VG_CAP_BUTT);
    drv_vg_seti(VG_STROKE_JOIN_STYLE, VG_JOIN_ROUND);
    drv_vg_set_paint(paint, VG_FILL_PATH | VG_STROKE_PATH);
    if (mode == EDP_LOOK_GRAIN)
        draw_look_grain(&p, gnames, gvalue & 0xffu, (gvalue >> 8) & 0xffu, (gvalue >> 16) & 0xffu);
    else
        draw_look(&p, names, index & 0xffffu, index >> 16, arts);
    drv_vg_destroy_paint(paint);
    drv_vg_destroy_path(p.path);
    drv_c3d_swap();
    e[EDP_SURF] = w | (h << 16);
    e[EDP_DRAWN]++;
    if (p.dropped)
        e[EDP_DROPPED] += p.dropped;
    return 1;
}
