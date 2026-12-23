| boot block: which chips are there and how fast the 68000 is. Words at $7F000:
| 0 VPOSR & $7F00, 1 DENISEID, 2 $7E000 after a write to $FE000 ($5678 = 512 KB, $1234 = 1 MB),
| 3 BLTSIZV/BLTSIZH blit (ECS $FFFF, OCS $AAAA), 4 BLTCON0L (ECS 0, OCS $FFFF),
| 5-9 raster lines for 4000 rounds: 8 nop in chip RAM, the same in slow RAM, muls, 4 chip RAM reads,
| 4 ROM reads. All DMA off. 10 = $600D when done; COLOR00 green
	.org 0
	.long 0x444f5300,0,880
	lea	0xdff000,%a6
	move.w	#0x7fff,0x9a(%a6)
	move.w	#0x7fff,0x96(%a6)
	lea	sup(%pc),%a0
	move.l	%a0,0x80
	trap	#0
sup:	move.w	#0x2700,%sr
	lea	0x7f000,%a5
	move.w	4(%a6),%d0
	and.w	#0x7f00,%d0
	move.w	%d0,(%a5)+
	move.w	0x7c(%a6),(%a5)+
	move.w	#0x1234,0x7e000
	move.w	#0x5678,0xfe000
	move.w	0x7e000,(%a5)+
	lea	0x7d000,%a4
	move.w	#0x8240,0x96(%a6)
	move.w	#0xaaaa,(%a4)
	bsr	bset
	move.w	#1,0x5c(%a6)
	move.w	#1,0x5e(%a6)
	bsr	bwait
	move.w	(%a4),(%a5)+
	move.w	#0xaaaa,(%a4)
	bsr	bset
	move.w	#0,0x5a(%a6)
	move.w	#0x41,0x58(%a6)
	bsr	bwait
	move.w	(%a4),(%a5)+
	move.w	#0x7fff,0x96(%a6)
	bsr	tod
	lea	f1(%pc),%a0
	bsr	time
	lea	f1(%pc),%a0
	lea	0xc40000,%a1
	moveq	#31,%d0
1:	move.w	(%a0)+,(%a1)+
	dbra	%d0,1b
	lea	0xc40000,%a0
	bsr	time
	lea	f2(%pc),%a0
	bsr	time
	lea	0x7e000,%a2
	lea	f3(%pc),%a0
	bsr	time
	lea	0xf80000,%a2
	lea	f3(%pc),%a0
	bsr	time
	move.w	#0x600d,(%a5)
	move.w	#0x0f0,0x180(%a6)
2:	bra.s	2b
bset:	move.l	#0x01ff0000,0x40(%a6)
	move.l	#-1,0x44(%a6)
	move.l	%a4,0x54(%a6)
	move.w	#0,0x66(%a6)
	rts
bwait:	tst.w	2(%a6)
3:	btst	#6,2(%a6)
	bne.s	3b
	rts
| a0 = the loop; the lines it takes by CIA-B's TOD
time:	bsr	tod
	move.l	%d0,%d7
	move.w	#3999,%d6
	move.w	#0x5555,%d5
	jsr	(%a0)
	bsr	tod
	sub.l	%d7,%d0
	move.w	%d0,(%a5)+
	rts
tod:	moveq	#0,%d0
	move.b	0xbfda00,%d0
	lsl.l	#8,%d0
	move.b	0xbfd900,%d0
	lsl.l	#8,%d0
	move.b	0xbfd800,%d0
	rts
f1:	nop
	nop
	nop
	nop
	nop
	nop
	nop
	nop
	dbra	%d6,f1
	rts
f2:	move.w	%d5,%d4
	muls	%d5,%d4
	dbra	%d6,f2
	rts
f3:	move.w	(%a2),%d1
	move.w	(%a2),%d1
	move.w	(%a2),%d1
	move.w	(%a2),%d1
	dbra	%d6,f3
	rts
