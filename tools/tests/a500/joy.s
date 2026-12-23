| boot block: JOY1DAT decoded as games do, by word and by byte; COLOR00 = up 8 down 4 left 2 right 1
| in red (word) and in green (bytes); blue = 0
	.org 0
	.long 0x444f5300,0,880
	lea	0xdff000,%a6
	move.w	#0x7fff,0x9a(%a6)
	move.w	#0x7fff,0x96(%a6)
loop:	move.w	0xc(%a6),%d0
	move.w	%d0,%d1
	lsr.w	#1,%d1
	eor.w	%d0,%d1
	moveq	#0,%d2
	btst	#8,%d1
	beq.s	1f
	or.w	#0x800,%d2
1:	btst	#0,%d1
	beq.s	1f
	or.w	#0x400,%d2
1:	btst	#9,%d0
	beq.s	1f
	or.w	#0x200,%d2
1:	btst	#1,%d0
	beq.s	1f
	or.w	#0x100,%d2
1:	move.b	0xc(%a6),%d0
	move.b	%d0,%d1
	lsr.b	#1,%d1
	eor.b	%d0,%d1
	btst	#0,%d1
	beq.s	1f
	or.w	#0x080,%d2
1:	btst	#1,%d0
	beq.s	1f
	or.w	#0x020,%d2
1:	move.b	0xd(%a6),%d0
	move.b	%d0,%d1
	lsr.b	#1,%d1
	eor.b	%d0,%d1
	btst	#0,%d1
	beq.s	1f
	or.w	#0x040,%d2
1:	btst	#1,%d0
	beq.s	1f
	or.w	#0x010,%d2
1:	move.w	%d2,0x180(%a6)
	bra	loop
