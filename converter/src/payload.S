/* ScummVM-AGA package embedded in the converter (PAYLOAD_ZIP: path given by build.sh) */
	.section .rodata
	.global scummvm_aga_payload
	.global scummvm_aga_payload_end
	.balign 16
scummvm_aga_payload:
	.incbin PAYLOAD_ZIP
scummvm_aga_payload_end:
	.byte 0
#if defined(__ELF__)
	.section .note.GNU-stack,"",@progbits
#endif
