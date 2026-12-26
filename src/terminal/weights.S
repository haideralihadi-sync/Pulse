/* Read-only data in the terminal binary. No run-time files to locate. */
#ifdef __APPLE__
.section __TEXT,__const
.globl _pulse_bpe, _pulse_weights
.p2align 4
_pulse_bpe:
.incbin "models/Pulse4.bpe"
.p2align 4
_pulse_weights:
.incbin "models/Pulse4.bin"
#else
.section .rodata
.globl pulse_bpe, pulse_weights
.p2align 4
pulse_bpe:
.incbin "models/Pulse4.bpe"
.p2align 4
pulse_weights:
.incbin "models/Pulse4.bin"
.section .note.GNU-stack,"",@progbits
#endif
