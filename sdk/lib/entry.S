/* x0 is numeric argument, x1 is runner scratch. Reserve x28 in every SDK TU. */
.section .text.entry,"ax",%progbits
.global program
.type program,%function
program:
    stp x28, x30, [sp, #-16]!
    mov x28, x1
    bl mos_sdk_start
#if MOS_SDK_ABI_VERSION == 2
    bl mos_sdk_main
#else
    bl main
#endif
    ldp x28, x30, [sp], #16
    ret
.size program, .-program
