#ifndef __CAR_STATE_H
#define __CAR_STATE_H

#include <stdint.h>
#include "bt_cmd.h"

typedef enum {
    CAR_STOP,
    CAR_FORWARD,
    CAR_BACKWARD,
    CAR_LEFT,
    CAR_RIGHT,
    CAR_FORWARD_LEFT,
    CAR_FORWARD_RIGHT,
    CAR_BACKWARD_LEFT,
    CAR_BACKWARD_RIGHT,
} CarState_t;

/* CAR_LEFT/CAR_RIGHT 沒有反向 pivot 對應狀態，該輪一律朝 MOTOR_FORWARD 轉，故歸在 IS_FWD */
#define IS_FWD(s) ((s)==CAR_FORWARD||(s)==CAR_FORWARD_LEFT||(s)==CAR_FORWARD_RIGHT||(s)==CAR_LEFT||(s)==CAR_RIGHT)
#define IS_BWD(s) ((s)==CAR_BACKWARD||(s)==CAR_BACKWARD_LEFT||(s)==CAR_BACKWARD_RIGHT)

/*
 * 純狀態轉換邏輯，不含任何 HAL 呼叫，可在 PC 上以 Unity 單元測試。
 * now_ms：呼叫當下的系統 tick（韌體端傳入 HAL_GetTick()，測試端可傳任意值）
 */
void car_state_update(CarState_t *state, CarState_t *pending,
                       uint32_t *stop_until, BtCmd_t cmd, uint32_t now_ms);

#endif /* __CAR_STATE_H */
