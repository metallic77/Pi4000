| boot block: writes 2 tracks of a pattern to block 220 on (trackdisk.device), empties the
| buffer, reads them back; COLOR00 0F0 = the same, F00 = not, 00F + error code = no write
	.org 0
	.long 0x444f5300,0,880
	move.l	%a1,%a2
	lea	0x60000,%a0
	move.w	#0x2c00-1,%d0
	move.l	#0x12345678,%d1
1:	move.w	%d1,(%a0)+
	mulu	#0x6d2b,%d1
	add.w	#0x3619,%d1
	dbf	%d0,1b
	move.w	#3,28(%a2)
	move.l	#0x5800,36(%a2)
	move.l	#0x60000,40(%a2)
	move.l	#220*512,44(%a2)
	bsr.s	io
	move.w	#4,28(%a2)
	bsr.s	io
	move.w	#5,28(%a2)
	bsr.s	io
	move.w	#2,28(%a2)
	move.l	#0x5800,36(%a2)
	move.l	#0x68000,40(%a2)
	bsr.s	io
	lea	0x60000,%a0
	lea	0x68000,%a1
	move.w	#0x2c00-1,%d0
	move.w	#0x0f0,%d1
2:	cmpm.w	(%a0)+,(%a1)+
	bne.s	3f
	dbf	%d0,2b
	bra.s	show
3:	move.w	#0xf00,%d1
show:	move.w	#0x0100,0xdff096
	move.w	%d1,0xdff180
	bra.s	show
io:	move.l	%a2,%a1
	jsr	-456(%a6)
	move.w	#0x00f,%d1
	tst.b	%d0
	bne.s	show
	rts
