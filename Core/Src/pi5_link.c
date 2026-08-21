#include "pi5_link.h"

static UART_HandleTypeDef *_huart;
static volatile uint8_t _rx_byte;
static volatile uint8_t _echo_byte;
static volatile uint8_t _echo_pending = 0;

void pi5_link_init(UART_HandleTypeDef *huart)
{
    _huart = huart;
    HAL_UART_Receive_IT(huart, (uint8_t *)&_rx_byte, 1);
}

void pi5_link_rx_callback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != _huart->Instance)
        return;

    _echo_byte = _rx_byte;
    _echo_pending = 1;

    HAL_UART_Receive_IT(huart, (uint8_t *)&_rx_byte, 1);
}

void pi5_link_process(void)
{
    if (!_echo_pending)
        return;

    __disable_irq();
    uint8_t b = _echo_byte;
    _echo_pending = 0;
    __enable_irq();

    HAL_UART_Transmit(_huart, &b, 1, 50);
}
