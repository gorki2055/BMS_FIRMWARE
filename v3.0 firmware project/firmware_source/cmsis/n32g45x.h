#ifndef N32G45X_H
#define N32G45X_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    volatile uint32_t CPUID;
    volatile uint32_t ICSR;
    volatile uint32_t VTOR;
    volatile uint32_t AIRCR;
    volatile uint32_t SCR;
    volatile uint32_t CCR;
} SCB_Type;

typedef struct {
    volatile uint32_t PL_CFG;
    volatile uint32_t PH_CFG;
    volatile uint32_t PID;
    volatile uint32_t POD;
    volatile uint32_t PBSC;
    volatile uint32_t PBC;
} GPIO_Module;

typedef struct {
    volatile uint32_t STS;
    volatile uint32_t DAT;
    volatile uint32_t BRR;
    volatile uint32_t CTRL1;
    volatile uint32_t CTRL2;
    volatile uint32_t CTRL3;
} USART_Module;

typedef struct {
    volatile uint32_t MCTRL;
    volatile uint32_t MSTS;
    volatile uint32_t TSTS;
    volatile uint32_t RFF0;
    volatile uint32_t RFF1;
    volatile uint32_t INTE;
} CAN_Module;

typedef struct {
    volatile uint32_t CTRL1;
    volatile uint32_t CTRL2;
    volatile uint32_t OADDR1;
    volatile uint32_t OADDR2;
    volatile uint32_t DAT;
    volatile uint32_t STS1;
    volatile uint32_t STS2;
    volatile uint32_t CLKCTRL;
} I2C_Module;

/* SCB AIRCR Constants (V3.0 @ 0x08017FEA..0x0801804C) */
#define SCB_AIRCR_VECTKEY_MASK   0xFFFF0000U
#define SCB_AIRCR_PRIGROUP_MASK  0x00000700U
#define SCB_AIRCR_SYSRESETREQ    0x00000004U
#define SCB_AIRCR_RESET_CMD      0x05FA0004U

/* GPIOB PB12 / PB13 Fault Pin Masks (V3.0 SUB_0x08017AD8 @ 0x08017AF4..0x08017B4E) */
#define GPIOB_PIN_PB12_MASK      (1U << 12) /* 0x1000 -> fault 0xFA */
#define GPIOB_PIN_PB13_MASK      (1U << 13) /* 0x2000 -> fault 0xFB */

#ifdef HOST_TEST
extern SCB_Type     g_host_scb;
extern GPIO_Module  g_host_gpiob;
extern USART_Module g_host_usart1;
extern CAN_Module   g_host_can1;
extern I2C_Module   g_host_i2c1;

#define SCB     (&g_host_scb)
#define GPIOB   (&g_host_gpiob)
#define USART1  (&g_host_usart1)
#define CAN1    (&g_host_can1)
#define I2C1    (&g_host_i2c1)

static inline void __DSB(void) {}
static inline void __NOP(void) {}
#else
#define SCB     ((SCB_Type *)0xE000ED00UL)
#define GPIOB   ((GPIO_Module *)0x40010C00UL) /* GPIOB->PID @ 0x40010C08 */
#define USART1  ((USART_Module *)0x40013800UL)
#define CAN1    ((CAN_Module *)0x40006400UL)
#define I2C1    ((I2C_Module *)0x40005400UL)

static inline void __DSB(void) { __asm volatile ("dsb 0xF":::"memory"); }
static inline void __NOP(void) { __asm volatile ("nop"); }
#endif

#ifdef __cplusplus
}
#endif

#endif /* N32G45X_H */
