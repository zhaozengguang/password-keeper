/*
 * Minimal Cortex-M4F startup for both STM32F4 boards.
 * Vector order follows STM32F407xx; SPI2 (external IRQ 36) is the same slot
 * on STM32F411xE, which is the only interrupt the card firmware needs.
 */
    .syntax unified
    .cpu cortex-m4
    .thumb

    .global __isr_vector
    .global Reset_Handler
    .extern main
    .extern SystemInit

    .weak SysTick_Handler
    .weak SPI2_IRQHandler
    .weak USART2_IRQHandler
    .weak OTG_FS_IRQHandler

    .section .isr_vector,"a",%progbits
    .type __isr_vector, %object
__isr_vector:
    .word _estack
    .word Reset_Handler
    .word Default_Handler                 /* NMI */
    .word Default_Handler                 /* HardFault */
    .word Default_Handler                 /* MemManage */
    .word Default_Handler                 /* BusFault */
    .word Default_Handler                 /* UsageFault */
    .word 0
    .word 0
    .word 0
    .word 0
    .word Default_Handler                 /* SVC */
    .word Default_Handler                 /* DebugMon */
    .word 0
    .word Default_Handler                 /* PendSV */
    .word SysTick_Handler                 /* external IRQ 0..35 = 36 entries */
    .rept 36
    .word Default_Handler
    .endr
    .word SPI2_IRQHandler                 /* external IRQ 36 */
    .word Default_Handler                 /* external IRQ 37 */
    .word USART2_IRQHandler               /* external IRQ 38 */
    .rept 28                              /* external IRQ 39..66 */
    .word Default_Handler
    .endr
    .word OTG_FS_IRQHandler               /* external IRQ 67 */
    .rept 16                              /* external IRQ 68..83 */
    .word Default_Handler
    .endr
    .size __isr_vector, . - __isr_vector

    .section .text.Reset_Handler,"ax",%progbits
    .type Reset_Handler, %function
Reset_Handler:
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
    subs r2, r2, r1
    beq .Lzero_bss
.Lcopy_data:
    cmp r2, #0
    beq .Lzero_bss
    ldr r3, [r0]
    adds r0, r0, #4
    str r3, [r1]
    adds r1, r1, #4
    subs r2, r2, #4
    b .Lcopy_data
.Lzero_bss:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
.Lzero_loop:
    cmp r1, r2
    itt lt
    strlt r3, [r1]
    addlt r1, r1, #4
    blt .Lzero_loop

    bl SystemInit
    bl main
.Lhang:
    b .Lhang
    .size Reset_Handler, . - Reset_Handler

    .section .text.Default_Handler,"ax",%progbits
    .type Default_Handler, %function
Default_Handler:
.Ldefault_loop:
    b .Ldefault_loop
    .size Default_Handler, . - Default_Handler

    .weak SysTick_Handler
    .thumb_set SysTick_Handler, Default_Handler
    .weak SPI2_IRQHandler
    .thumb_set SPI2_IRQHandler, Default_Handler
    .weak USART2_IRQHandler
    .thumb_set USART2_IRQHandler, Default_Handler
    .weak OTG_FS_IRQHandler
    .thumb_set OTG_FS_IRQHandler, Default_Handler

    .end
