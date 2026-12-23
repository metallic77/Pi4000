| boot block: an interlaced hires picture whose line n shows the number n in binary (8 pixels a bit)
	.org 0
	.long 0x444f5300,0,880
	lea	0xdff000,%a6
	move.w	#0x7fff,0x9a(%a6)
	move.w	#0x7fff,0x96(%a6)
	lea	0x60000,%a0
	moveq	#0,%d0
1:	moveq	#79,%d3
	move.l	%a0,%a1
2:	clr.b	(%a1)+
	dbf	%d3,2b
	move.b	#0xff,(%a0)
	moveq	#8,%d3
3:	btst	%d3,%d0
	beq.s	4f
	moveq	#9,%d2
	sub.w	%d3,%d2
	move.b	#0xff,0(%a0,%d2.w)
4:	dbf	%d3,3b
	lea	80(%a0),%a0
	
	addq.w	#1,%d0
	cmp.w	#512,%d0
	bne.s	1b
	move.w	#0x9204,0x100(%a6)
	clr.w	0x102(%a6)
	clr.w	0x104(%a6)
	move.w	#80,0x108(%a6)
	move.w	#80,0x10a(%a6)
	move.w	#0x2c81,0x8e(%a6)
	move.w	#0x2cc1,0x90(%a6)
	move.w	#0x3c,0x92(%a6)
	move.w	#0xd4,0x94(%a6)
	clr.w	0x180(%a6)
	move.w	#0xfff,0x182(%a6)
	move.w	#0x8300,0x96(%a6)
loop:	move.l	4(%a6),%d0
	and.l	#0x1ff00,%d0
	cmp.l	#0x01000,%d0
	bne.s	loop
	move.l	#0x60000,%d1
	tst.w	4(%a6)
	bmi.s	5f
	add.l	#80,%d1
5:	move.l	%d1,0xe0(%a6)
6:	move.l	4(%a6),%d0
	and.l	#0x1ff00,%d0
	cmp.l	#0x01000,%d0
	beq.s	6b
	bra.s	loop
