#include "bms_hal.h"
#include "n32g45x.h"

#ifdef HOST_TEST
SCB_Type     g_host_scb     = {0};
GPIO_Module  g_host_gpiob   = {0};
USART_Module g_host_usart1  = {0};
CAN_Module   g_host_can1    = {0};
I2C_Module   g_host_i2c1    = {0};

static bool     s_reset_triggered = false;
static bool     s_afe_shutdown    = false;
static uint32_t s_delay_calls     = 0U;

void bms_hal_test_reset_hooks(void) {
    g_host_scb.AIRCR    = 0U;
    g_host_gpiob.PID    = 0U;
    s_reset_triggered   = false;
    s_afe_shutdown      = false;
    s_delay_calls       = 0U;
}

bool bms_hal_test_was_reset_triggered(void) {
    return s_reset_triggered;
}

bool bms_hal_test_was_afe_shutdown_called(void) {
    return s_afe_shutdown;
}

void bms_hal_test_set_afe_shutdown_called(void) {
    s_afe_shutdown = true;
}

uint32_t bms_hal_test_get_delay_calls(void) {
    return s_delay_calls;
}
#endif

void bms_hal_init(void) {
#ifdef HOST_TEST
    bms_hal_test_reset_hooks();
#endif
}

/* V3.0 @ 0x0800DDDC (FUN_0800db18_v30) */
void bms_hal_delay_ticks(uint32_t ticks) {
    (void)ticks;
#ifdef HOST_TEST
    s_delay_calls++;
#endif
}

/* V3.0 @ 0x08017FE4..0x08017FFC */
void bms_hal_trigger_sys_reset(void) {
    __DSB();
    SCB->AIRCR = (SCB->AIRCR & SCB_AIRCR_PRIGROUP_MASK) | SCB_AIRCR_RESET_CMD;
    __DSB();
    __NOP();
#ifdef HOST_TEST
    s_reset_triggered = true;
#else
    while (1) {
    }
#endif
}

/* V3.0 @ 0x08017AE2 (GPIOB->PID @ 0x40010C08) */
uint32_t bms_hal_read_gpiob_pid(void) {
    return GPIOB->PID;
}

void bms_hal_watchdog_kick(void) {
}
