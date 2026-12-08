#include <stdint.h>

/* Startup & Vector Table Skeleton Matching V3.0 Binary Layout
 * V3.0 Initial_MSP = 0x20023D10
 * V3.0 Reset_Handler @ 0x080081B1
 * Non-default V3.0 IRQs: #19 (WWDG/EXTI3 @ 0x08018CD9), #22..26 (EXTI0..4 @ 0x0800F641..0x0800F689),
 * #36 (CAN1_RX0 @ 0x080213F5), #39 (EXTI9_5 @ 0x0800F68F), #44 (TIM2 @ 0x08020475),
 * #45 (TIM3 @ 0x0802048D), #53..55 (USART1..3 @ 0x08021239..0x080212C9),
 * #56 (EXTI15_10 @ 0x0800F647), #57 (RTCAlarm @ 0x08018939), #68 (UART4 @ 0x08020AF1), #80 (0x0800A955)
 */

extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

extern int main(void);

void Reset_Handler(void);
void Default_Handler(void);

void NMI_Handler(void)          __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void)    __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void)    __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void)          __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void)       __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void)      __attribute__((weak, alias("Default_Handler")));
void WWDG_IRQHandler(void)      __attribute__((weak, alias("Default_Handler")));
void EXTI0_IRQHandler(void)     __attribute__((weak, alias("Default_Handler")));
void EXTI1_IRQHandler(void)     __attribute__((weak, alias("Default_Handler")));
void EXTI2_IRQHandler(void)     __attribute__((weak, alias("Default_Handler")));
void EXTI3_IRQHandler(void)     __attribute__((weak, alias("Default_Handler")));
void EXTI4_IRQHandler(void)     __attribute__((weak, alias("Default_Handler")));
void USB_LP_CAN1_RX0_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void EXTI9_5_IRQHandler(void)   __attribute__((weak, alias("Default_Handler")));
void TIM2_IRQHandler(void)      __attribute__((weak, alias("Default_Handler")));
void TIM3_IRQHandler(void)      __attribute__((weak, alias("Default_Handler")));
void USART1_IRQHandler(void)    __attribute__((weak, alias("Default_Handler")));
void USART2_IRQHandler(void)    __attribute__((weak, alias("Default_Handler")));
void USART3_IRQHandler(void)    __attribute__((weak, alias("Default_Handler")));
void EXTI15_10_IRQHandler(void) __attribute__((weak, alias("Default_Handler")));
void RTCAlarm_IRQHandler(void)  __attribute__((weak, alias("Default_Handler")));
void UART4_IRQHandler(void)     __attribute__((weak, alias("Default_Handler")));

typedef void (* const vector_entry_t)(void);

__attribute__((section(".isr_vector")))
vector_entry_t g_pfnVectors[102] = {
    (vector_entry_t)(&_estack),   /* 0: 0x20023D10 */
    Reset_Handler,                /* 1: 0x080081B1 */
    NMI_Handler,                  /* 2 */
    HardFault_Handler,            /* 3 */
    MemManage_Handler,            /* 4 */
    BusFault_Handler,             /* 5 */
    UsageFault_Handler,           /* 6 */
    0, 0, 0, 0,                   /* 7..10 */
    SVC_Handler,                  /* 11 */
    DebugMon_Handler,             /* 12 */
    0,                            /* 13 */
    PendSV_Handler,               /* 14 */
    SysTick_Handler,              /* 15 */
    Default_Handler,              /* 16 */
    Default_Handler,              /* 17 */
    Default_Handler,              /* 18 */
    WWDG_IRQHandler,              /* 19 */
    Default_Handler,              /* 20 */
    Default_Handler,              /* 21 */
    EXTI0_IRQHandler,             /* 22 */
    EXTI1_IRQHandler,             /* 23 */
    EXTI2_IRQHandler,             /* 24 */
    EXTI3_IRQHandler,             /* 25 */
    EXTI4_IRQHandler,             /* 26 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    USB_LP_CAN1_RX0_IRQHandler,   /* 36 */
    Default_Handler, Default_Handler,
    EXTI9_5_IRQHandler,           /* 39 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    TIM2_IRQHandler,              /* 44 */
    TIM3_IRQHandler,              /* 45 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler,
    USART1_IRQHandler,            /* 53 */
    USART2_IRQHandler,            /* 54 */
    USART3_IRQHandler,            /* 55 */
    EXTI15_10_IRQHandler,         /* 56 */
    RTCAlarm_IRQHandler,          /* 57 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    UART4_IRQHandler,             /* 68 */
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler
};

void Reset_Handler(void) {
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;
    while (dst < &_edata) {
        *dst++ = *src++;
    }
    dst = &_sbss;
    while (dst < &_ebss) {
        *dst++ = 0U;
    }
    (void)main();
    while (1) {
    }
}

void Default_Handler(void) {
    while (1) {
    }
}
