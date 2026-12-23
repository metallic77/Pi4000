| boot block: tones of 554.21 Hz left and 277.10 Hz right (period 200 / 400, 32 samples), and
| COLOR00 = stick right F00, left 700, fire 0F0, mouse button 00F (all together or'ed)
	.org 0
	.long 0x444f5300,0,880
	lea	0xdff000,%a6
	move.w	#0x7fff,0x9a(%a6)
	move.w	#0x7fff,0x96(%a6)
	lea	0x60000,%a0
	moveq	#15,%d0
1:	move.b	#64,16(%a0)
	move.b	#-64,(%a0)+
	dbf	%d0,1b
	move.l	#0x60000,%d0
	move.l	%d0,0xa0(%a6)
	move.l	%d0,0xb0(%a6)
	move.w	#16,0xa4(%a6)
	move.w	#16,0xb4(%a6)
	move.w	#200,0xa6(%a6)
	move.w	#400,0xb6(%a6)
	move.w	#64,0xa8(%a6)
	move.w	#64,0xb8(%a6)
	move.w	#0x8203,0x96(%a6)
	bclr	#7,0xbfe201
loop:	moveq	#0,%d1
	move.w	0xc(%a6),%d0
	btst	#1,%d0
	beq.s	1f
	or.w	#0xf00,%d1
1:	btst	#9,%d0
	beq.s	1f
	or.w	#0x700,%d1
1:	btst	#7,0xbfe001
	bne.s	1f
	or.w	#0x0f0,%d1
1:	btst	#6,0xbfe001
	bne.s	1f
	or.w	#0x00f,%d1
1:	move.w	%d1,0x180(%a6)
	bra.s	loop
