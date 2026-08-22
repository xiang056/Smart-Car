#ifndef __PI5_LINK_H
#define __PI5_LINK_H

#include "stm32f4xx_hal.h"

/* A-1 echo test：Pi5 送什麼，原樣送回。之後 A 階段收尾會擴充成真的協議。 */
void pi5_link_init(UART_HandleTypeDef *huart);
void pi5_link_rx_callback(UART_HandleTypeDef *huart);
void pi5_link_process(void);

#endif /* __PI5_LINK_H */
