/* Reserved native code slot; patched by MCC at compile time. */
.section .text.mcc_slot,"ax",%progbits
.balign 16
.global mcc_linked_program
.type mcc_linked_program,%function
mcc_linked_program:
    .ascii "MOS195-MCC-SLOT!"
    .space 1920 - (. - mcc_linked_program), 0
.size mcc_linked_program, .-mcc_linked_program
