| boot block: address errors of several kinds; the handler sums the stack frames and An
	.org 0
	.long 0x444f5300,0,880
start:	lea	0xdff000,%a6
	move.w	#0x7fff,0x9a(%a6)
	lea	0x60000,%a5
	lea	handler(%pc),%a0
	move.l	%a0,0xc
	moveq	#0,%d7
loop:	cmp.w	#40000,%d7		| in the end: a stack at an odd address, the 68000 halts
	bhs	t10
	lea	tests(%pc),%a4
next:	move.w	(%a4)+,%d0
	beq.s	loop
	lea	start(%pc),%a3
	add.w	%d0,%a3
	lea	0x50001,%a0
	lea	0x50100,%a1
	move.l	%sp,%d6
	move.l	%a0,%d1
	jmp	(%a3)
handler: movem.w (%sp)+,%d2-%d5
	add.w	%d2,(%a5)+
	add.w	%d3,(%a5)+
	add.w	%d4,(%a5)+
	add.w	%d5,(%a5)+
	move.w	(%sp)+,%d2		| sr
	move.l	(%sp)+,%d3
	sub.l	%a3,%d3
	add.w	%d2,(%a5)+
	add.w	%d3,(%a5)+
	move.l	%a0,%d2
	add.l	%d2,(%a5)+
	move.l	%a1,%d2
	add.l	%d2,(%a5)+
	move.l	%d6,%sp
	cmp.l	#0x68000,%a5
	blo.s	1f
	lea	0x60000,%a5
1:	addq.w	#1,%d7
	move.w	%d7,0x180(%a6)
	bra.s	next
t1:	move.w	(%a0)+,%d0
t2:	move.l	-(%a0),%d0
t3:	move.l	%d0,(%a0)+
t4:	move.w	%d0,-(%a0)
t5:	movem.l	%d0-%d3,-(%a0)
t6:	jmp	(%a0)
t7:	add.l	%d0,(%a0)
t8:	move.l	(%a0)+,(%a1)+
t9:	cmpm.w	(%a0)+,(%a1)+
t10:	pea	2(%a0)
	lea	1(%sp),%sp
	rts
tests:	.word	t1-start,t2-start,t3-start,t4-start,t5-start,t6-start,t7-start,t8-start,t9-start,0
