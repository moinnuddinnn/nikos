/* Native linker arena, replaced by MLD before execution. */
.section .text.mld_slot,"ax",%progbits
.balign 16
.global main
.type main,%function
main:
    .space 4096, 0
.size main, .-main
.section .data.mld_slot,"aw",%progbits
.balign 16
.global mld_data_slot
mld_data_slot:
    .space 1024, 0
.size mld_data_slot, .-mld_data_slot
