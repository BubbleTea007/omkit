/* Firmware 1.2 (E144, OM-5 Mk1) symbols used by thunks.s. Verified in Steps 1–3A. */
f_fopen        = 0x606ab541;
f_fopen_flags  = 0x606ac8f3;
f_fread        = 0x606ab6d0;
f_fwrite       = 0x606ab5c6;
f_fclose       = 0x606ab54a;
f_fflush       = 0x606ab654;
f_fseek        = 0x606ab7c8;
f_ftell        = 0x606ab75e;
f_remove       = 0x606ab906;
f_mkdir        = 0x606ab9a1;
f_exists       = 0x606ac7db;
f_findfirst    = 0x606aca99;
f_findnext     = 0x606acb38;
f_findclose    = 0x606acb9e;

f_sleep        = 0x60051a2b;
f_ev_create    = 0x60051ace;
f_ev_wait      = 0x60051143;
f_ev_set       = 0x60051078;
f_ev_clear     = 0x6005123a;
f_lock         = 0x6006d884;
f_unlock       = 0x6006d8cd;
f_phyalloc     = 0x60023818;
f_phyfree      = 0x6002384a;
f_setting_read = 0x602f17a0;
f_date         = 0x6011126e;
f_key_up       = 0x60130882;
f_dcache_wbinv = 0x608441c0;

/* Event hook return address (strictly inside single 16-byte icache line 0x6031f7c0..0x6031f7cf) */
s1_back        = 0x6031f7c7;   /* API 0x80001 @ 0x6031f7c1 + 6 */

/* Power hook return addresses (all 5 strictly inside a single 16-byte icache line) */
off_back       = 0x6089dfb7;   /* CameraCommon::shutDown +5 (0x6089dfb2 + 5) */
card_back      = 0x601b1bad;   /* card-off unmount entry (0x601b1ba7 + 6) */
sleep_back     = 0x6089e0a8;   /* CameraCommon::startSleep +6 (0x6089e0a2 + 6) */
gate_back      = 0x60321d6e;   /* sleep gate API 0xC0001 (0x60321d67 + 7) */
wake_back      = 0x60897e80;   /* wake in sleepForSystem (0x60897e7b + 5) */

/* ISP colour table hooks and helpers (ispdrv.c) */
fw_mode_tone   = 0x603e324f;
fw_mode_k      = 0x603e226a;
isp_w_back     = 0x60377ac9;   /* H2 register writer (0x60377ac3 + 6) */
isp_b_back     = 0x603e4165;   /* H1 colour builder (0x603e4160 + 5) */
