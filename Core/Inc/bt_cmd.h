#ifndef __BT_CMD_H
#define __BT_CMD_H

/*
 * Command protocol (single ASCII char via UART):
 *   'F' = Forward    'B' = Backward
 *   'L' = Left       'R' = Right
 *   'S' = Stop       '?' = Query status
 *
 * 獨立成檔是為了讓 car_state.h 不用連帶拉進 bluetooth.h 的 stm32f4xx_hal.h，
 * 這樣狀態機邏輯才能在 PC 上編譯、單元測試。
 */
typedef enum {
    BT_CMD_NONE,
    BT_CMD_FORWARD,
    BT_CMD_BACKWARD,
    BT_CMD_LEFT,
    BT_CMD_RIGHT,
    BT_CMD_STOP,
    BT_CMD_QUERY
} BtCmd_t;

#endif /* __BT_CMD_H */
