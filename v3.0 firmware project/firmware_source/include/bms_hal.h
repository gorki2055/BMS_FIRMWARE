#ifndef BMS_HAL_H
#define BMS_HAL_H

#include <stdint.h>
#include <stdbool.h>

void bms_hal_init(void);
void bms_hal_delay_ticks(uint32_t ticks);         /* FUN_0800db18_v30 */
void bms_hal_trigger_sys_reset(void);             /* SCB->AIRCR 0x05FA0004 */
uint32_t bms_hal_read_gpiob_pid(void);            /* GPIOB->PID (0x40010C08) */
void bms_hal_watchdog_kick(void);

#ifdef HOST_TEST
void bms_hal_test_reset_hooks(void);
bool bms_hal_test_was_reset_triggered(void);
bool bms_hal_test_was_afe_shutdown_called(void);
void bms_hal_test_set_afe_shutdown_called(void);
uint32_t bms_hal_test_get_delay_calls(void);
#endif

#endif /* BMS_HAL_H */
