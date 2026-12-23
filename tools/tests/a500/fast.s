| boot block: the Zorro II fast RAM at $200000 (Kickstart 1.3 has given it its place). Words at $7F000:
| 0 MB found, 1 errors (a long in every 64 bytes, then bytes and words), 2-5 raster lines for 4000 rounds:
| 8 nop in chip RAM, the same in fast RAM, 4 chip RAM reads and 4 fast RAM reads by code in fast RAM. 6 = $600D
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
	lea	0x200000,%a0
	moveq	#0,%d2
	move.l	#0x5a5a1234,%d1
1:	move.l	%d1,(%a0)
	cmp.l	(%a0),%d1
	bne.s	2f
	add.l	#0x100000,%a0
	addq.l	#1,%d1
	addq.w	#1,%d2
	cmp.w	#8,%d2
	bne.s	1b
2:	move.w	%d2,(%a5)+
	moveq	#0,%d3
	tst.w	%d2
	beq	done
	move.l	%a0,%a1
	lea	0x200000,%a0
3:	move.l	%a0,(%a0)
	lea	64(%a0),%a0
	cmp.l	%a1,%a0
	bne.s	3b
	lea	0x200000,%a0
4:	cmp.l	(%a0),%a0
	beq.s	5f
	addq.w	#1,%d3
5:	lea	64(%a0),%a0
	cmp.l	%a1,%a0
	bne.s	4b
	lea	-4(%a1),%a0
	move.l	#0x11223344,(%a0)
	move.b	#0xaa,1(%a0)
	move.b	#0xbb,2(%a0)
	cmp.l	#0x11aabb44,(%a0)
	beq.s	6f
	addq.w	#1,%d3
6:	move.w	#0x9876,2(%a0)
	cmp.b	#0x76,3(%a0)
	bne.s	7f
	cmp.w	#0x11aa,(%a0)
	beq.s	8f
7:	addq.w	#1,%d3
8:	move.w	%d3,(%a5)+
	bsr	tod
	lea	f1(%pc),%a0
	bsr	time
	lea	f1(%pc),%a0
	lea	0x200100,%a1
	moveq	#63,%d0
9:	move.w	(%a0)+,(%a1)+
	dbra	%d0,9b
	lea	0x200100,%a0
	bsr	time
	lea	0x7e000,%a2
	lea	0x200100+f3-f1,%a0
	bsr	time
	lea	0x210000,%a2
	lea	0x200100+f3-f1,%a0
	bsr	time
done:	move.w	#0x600d,(%a5)
	move.w	#0x0f0,0x180(%a6)
	tst.w	%d2
	beq.s	0f
	jmp	0x200100+f4-f1
0:	bra.s	0b
time:	bsr	tod
	move.l	%d0,%d7
	move.w	#3999,%d6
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
f3:	move.w	(%a2),%d1
	move.w	(%a2),%d1
	move.w	(%a2),%d1
	move.w	(%a2),%d1
	dbra	%d6,f3
	rts
| for ever: usual work in fast RAM (how much a fast 68000 costs the Pi)
f4:	lea	0x210000,%a2
	move.w	#255,%d6
f5:	move.w	(%a2)+,%d1
	add.w	%d1,%d3
	lsr.w	#1,%d1
	move.w	%d3,64(%a2)
	dbra	%d6,f5
	bra.s	f4
