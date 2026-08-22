#include "pi5_link.h"
#include "protocol.h"

static UART_HandleTypeDef *_huart;
static volatile uint8_t _rx_byte;

void pi5_link_init(UART_HandleTypeDef *huart)
{
    _huart = huart;
    HAL_UART_Receive_IT(huart, (uint8_t *)&_rx_byte, 1);
}

void pi5_link_rx_callback(UART_HandleTypeDef *huart)
{
    if (huart->Instance != _huart->Instance)
        return;

    proto_rx_byte(_rx_byte);

    HAL_UART_Receive_IT(huart, (uint8_t *)&_rx_byte, 1);
}

static void send_frame(uint8_t cmd, const uint8_t *payload, uint8_t payload_len)
{
    uint8_t buf[6 + PROTO_MAX_PAYLOAD];
    uint8_t len = proto_build_frame(cmd, payload, payload_len, buf, sizeof(buf));

    if (len > 0)
        HAL_UART_Transmit(_huart, buf, len, 50);
}

void pi5_link_process(void)
{
    ProtoFrame_t frame;

    if (!proto_take_frame(&frame))
        return;

    switch (frame.cmd) {
    case CMD_PING:
        send_frame(CMD_PING, NULL, 0);
        break;

    case CMD_SET_ACTUATOR:
        if (frame.payload_len >= 1) {
            HAL_GPIO_WritePin(GPIOD, GPIO_PIN_13,
                frame.payload[0] ? GPIO_PIN_SET : GPIO_PIN_RESET);
        }
        /* 原樣回覆確認已套用 */
        send_frame(CMD_SET_ACTUATOR, frame.payload, frame.payload_len);
        break;

    default:
        break;
    }
}
