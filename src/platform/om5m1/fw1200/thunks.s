# Thunks to OM-5 Mk1 (E144) firmware 1.2 functions.
# Calling convention matches om5m2 fw1100 (verified in Steps 1–3A).
	.text
	.global	_start
	.global	_drv_fopen, _drv_fopen_long, _drv_fread, _drv_fwrite, _drv_fclose, _drv_fflush
	.global	_drv_fseek, _drv_ftell, _drv_remove, _drv_mkdir, _drv_exists
	.global	_drv_findfirst, _drv_findnext, _drv_findclose
	.global	_drv_sleep, _drv_ticks, _drv_cpu, _drv_lock, _drv_unlock
	.global	_drv_ev_create, _drv_ev_wait, _drv_ev_set, _drv_ev_clear
	.global	_drv_fwheap_alloc, _drv_fwheap_free, _drv_setting_read, _drv_date, _drv_key_up
	.global	_drv_dcache_wbinv_fw
	.global	_drv_tramp_s1
	.global	_drv_tramp_off, _drv_tramp_card, _drv_tramp_sleep, _drv_tramp_gate, _drv_tramp_wake
	.global	_drv_fw_mode_tone, _drv_fw_mode_k, _drv_tramp_isp_w, _drv_tramp_isp_b

	.section .text.start,"ax"
_start:
	mov	sp,a0
	mov	___stack_top,a1			# switch to core's 16 KB stack in RAM
	mov	a1,sp
	add	-8,sp
	mov	a0,(4,sp)
	call	_core_main,[],0
	mov	(4,sp),a0
	mov	a0,sp
	rets

	.text
_drv_fopen:
	mov	d0,a0
	mov	d1,a1
	add	-4,sp
	call	f_fopen,[],4
	add	4,sp
	mov	a0,d0
	rets

_drv_fopen_long:
	mov	d0,a0
	mov	d1,a1
	add	-4,sp
	call	fopen_long,[],4
	add	4,sp
	mov	a0,d0
	rets

fopen_long:
	mov	16,d0
	call	f_fopen_flags,[d2,d3,a2,a3],44
	ret	[],4

_drv_fread:
	mov	d0,a0
	mov	d1,d0
	mov	(12,sp),d1
	mov	(16,sp),a1
	add	-4,sp
	call	f_fread,[d2,d3,a2,a3],24
	add	4,sp
	rets

_drv_fwrite:
	mov	d0,a0
	mov	d1,d0
	mov	(12,sp),d1
	mov	(16,sp),a1
	add	-4,sp
	call	f_fwrite,[d2,d3,a2,a3],24
	add	4,sp
	rets

_drv_fclose:
	mov	d0,a0
	add	-4,sp
	call	f_fclose,[d2,a2,a3],16
	add	4,sp
	rets

_drv_fflush:
	mov	d0,a0
	add	-4,sp
	call	f_fflush,[d2,a2,a3],16
	add	4,sp
	rets

_drv_fseek:
	mov	d0,a0
	mov	d1,d0
	mov	2,d1				# origin 2 = SEEK_SET
	add	-4,sp
	call	f_fseek,[d2,d3,a2,a3],20
	add	4,sp
	rets

_drv_ftell:
	mov	d0,a0
	add	-4,sp
	call	f_ftell,[d2,a2,a3],16
	add	4,sp
	rets

_drv_remove:
	mov	d0,a0
	add	-4,sp
	call	f_remove,[d2,a2,a3],24
	add	4,sp
	rets

_drv_mkdir:
	mov	d0,a0
	clr	d0
	add	-4,sp
	call	f_mkdir,[d2,a2,a3],28
	add	4,sp
	rets

_drv_exists:
	mov	d0,a0
	add	-4,sp
	call	f_exists,[],8
	add	4,sp
	rets

_drv_findfirst:
	mov	d0,a0
	mov	d1,a1
	add	-4,sp
	call	f_findfirst,[d2,a2,a3],32
	add	4,sp
	rets

_drv_findnext:
	mov	d1,a0
	add	-4,sp
	call	f_findnext,[d2,a2,a3],16
	add	4,sp
	rets

_drv_findclose:
	add	-4,sp
	call	f_findclose,[d2,a2],12
	add	4,sp
	rets

_drv_sleep:
	add	-4,sp
	call	f_sleep,[d2],8
	add	4,sp
	rets

_drv_ev_create:
	mov	d0,a0
	mov	4,d0
	clr	d1
	add	-4,sp
	call	f_ev_create,[d2,d3,a2,a3],36
	add	4,sp
	exth	d0
	rets

_drv_ev_wait:
	add	-12,sp
	mov	d1,(4,sp)
	exth	d0
	mov	1,d1
	mov	sp,a0
	add	8,a0
	mov	1,a1
	call	f_ev_wait,[d2,d3,a2,a3],52
	add	12,sp
	rets

_drv_ev_set:
	exth	d0
	mov	1,d1
	add	-4,sp
	call	f_ev_set,[d2,d3,a2],40
	add	4,sp
	rets

_drv_ev_clear:
	exth	d0
	mov	-2,d1
	add	-4,sp
	call	f_ev_clear,[d2,d3,a2],28
	add	4,sp
	rets

_drv_fwheap_alloc:
	add	-4,sp
	call	f_phyalloc,[],4
	add	4,sp
	mov	a0,d0
	rets

_drv_fwheap_free:
	mov	d0,a0
	add	-4,sp
	call	f_phyfree,[],4
	add	4,sp
	rets

_drv_setting_read:
	add	-4,sp
	call	f_setting_read,[],4
	add	4,sp
	rets

_drv_date:
	mov	d0,a0
	add	-4,sp
	call	f_date,[],4
	add	4,sp
	rets

_drv_key_up:
	add	-4,sp
	call	f_key_up,[d2,d3,a2,a3],24
	add	4,sp
	rets

_drv_dcache_wbinv_fw:
	add	-4,sp
	call	f_dcache_wbinv,[d2,d3,a2,a3],32
	add	4,sp
	rets

_drv_lock:
	clr	d0
	add	-4,sp
	call	f_lock,[d2],8
	add	4,sp
	rets

_drv_unlock:
	add	-4,sp
	call	f_unlock,[d2],8
	add	4,sp
	rets

_drv_cpu:
	movhu	(0x8050),d0
	rets

_drv_ticks:
	mov	(0x9890014c),d1
	mov	0x3fffffff,d0
	sub	d1,d0
	rets

# API 0x80001 @ 0x6031f7c1 (entry 0x6031f7ae crosses 0x6031f7b0 and is used by emu loader;
# 0x6031f7c1 is reached unconditionally and lies strictly inside 0x6031f7c0..0x6031f7cf)
_drv_tramp_s1:
	movm	[d2,d3,a2,a3,other],(sp)
	mov	psw,d0
	add	-4,sp
	mov	d0,(sp)
	add	-32,sp
	call	_drv_hook_s1,[],0
	add	32,sp
	mov	(sp),d0
	add	4,sp
	mov	d0,psw
	movm	(sp),[d2,d3,a2,a3,other]
	.byte	0xfc,0xdc,0x01,0x00,0x08,0x00	# displaced: mov 0x80001,a0
	jmp	s1_back

# Power hooks (only the two single-icache-line verified sites for minimal bring-up)
	.macro	POWER_HOOK kind, arg
	movm	[d2,d3,a2,a3,other],(sp)
	.ifnc	\arg,d1
	mov	\arg,d1
	.endif
	mov	psw,d0
	add	-4,sp
	mov	d0,(sp)
	add	-32,sp
	mov	\kind,d0
	call	_drv_hook_power,[],0
	add	32,sp
	mov	(sp),d0
	add	4,sp
	mov	d0,psw
	movm	(sp),[d2,d3,a2,a3,other]
	.endm

# CameraCommon::shutDown (entry 0x6089dfad crosses 0x6089dfb0; hooked at +5 inside 0x6089dfb0..0x6089dfbf).
# Prologue movm+add -28,sp already ran; d1 is still the untouched shutdown reason.
_drv_tramp_off:
	POWER_HOOK 1, d1
	.byte	0x97,0x43,0x18,0xf1,0xe6	# displaced: mov a1,a3; mov a0,(24,sp); mov d1,a2
	jmp	off_back

# Card unmount entry 0x601b1ba7 (mirrors om5m2 0x601b3267; leads to msg 53 -> FS queue 0x22)
_drv_tramp_card:
	POWER_HOOK 2, d0
	.byte	0xfc,0xdc,0xe1,0xdf,0x20,0x60	# displaced: mov 0x6020dfe1,a0
	jmp	card_back

# CameraCommon::startSleep (entry 0x6089e09c crosses 0x6089e0a0; hooked at +6 inside 0x6089e0a0..0x6089e0af)
_drv_tramp_sleep:
	POWER_HOOK 3, d0
	.byte	0xfc,0xcc,0x03,0x01,0x01,0x00	# displaced: mov 0x10103,d0
	jmp	sleep_back

_drv_tramp_gate:
	POWER_HOOK 4, d0
	.byte	0x82,0xfc,0xcc,0x01,0x00,0x0c,0x00	# displaced: mov d0,d2; mov 0xc0001,d0
	jmp	gate_back

_drv_tramp_wake:
	POWER_HOOK 5, d2
	.byte	0x00,0x42,0x14,0x8f,0x23	# displaced: clr d0; mov d0,(20,sp); mov 35,d3
	jmp	wake_back

# ISP colour table override (ispdrv.c, E144 v1.2).
_drv_fw_mode_tone:
	mov	d0,a0
	mov	d1,a1
	mov	d1,d0
	add	-4,sp
	call	fw_mode_tone,[d2,d3,a2,a3],24
	add	4,sp
	mov	a0,d0
	rets

_drv_fw_mode_k:
	mov	d0,a0
	mov	d1,a1
	mov	(12,sp),d0
	add	-4,sp
	call	fw_mode_k,[d2,d3,a2,a3],24
	add	4,sp
	rets

# H2, register writer entry 0x60377ac3: a0 register base, a1 = S, a3 = ctx, d3 mask.
_drv_tramp_isp_w:
	movm	[d2,d3,a2,a3,other],(sp)
	add	-20,sp
	mov	a3,(12,sp)
	mov	d3,(16,sp)
	mov	a0,d0
	mov	a1,d1
	call	_drv_isp_writer,[],0
	add	20,sp
	movm	(sp),[d2,d3,a2,a3,other]
	mov	a1,d1
	mov	a0,d3
	mov	d3,(sp)
	jmp	isp_w_back

# H1, colour builder at 0x603e4160 (mov a0,d3 already ran at 0x603e415e): a0 = d3 = ctx.
_drv_tramp_isp_b:
	movm	[d2,d3,a2,a3,other],(sp)
	add	-12,sp
	mov	a0,d0
	call	_drv_isp_builder,[],0
	add	12,sp
	movm	(sp),[d2,d3,a2,a3,other]
	.byte	0xf1,0xef,0x53,0xf0,0x07	# displaced: mov d3,a3; inc4 a3; mov (a3),a1
	jmp	isp_b_back

