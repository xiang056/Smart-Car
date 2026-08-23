#ifndef __PI5_LINK_H
#define __PI5_LINK_H

#include "stm32f4xx_hal.h"

/* stm32_linux_bridge Phase 0：byte-by-byte 收 UART，餵進 protocol.c 的
 * framing 狀態機；主迴圈裡處理完整 frame（CMD_PING 回 pong、
 * CMD_SET_ACTUATOR 控制 PD13 板載 LED 並回覆確認）。 */
void pi5_link_init(UART_HandleTypeDef *huart);
void pi5_link_rx_callback(UART_HandleTypeDef *huart);
void pi5_link_process(void);

#endif /* __PI5_LINK_H */
