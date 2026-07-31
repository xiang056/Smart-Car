#include "car_state.h"

void car_state_update(CarState_t *state, CarState_t *pending,
                       uint32_t *stop_until, BtCmd_t cmd, uint32_t now_ms)
{
    /* 換向緩衝：停止 100ms 後才切換到 pending 狀態 */
    if (*pending != CAR_STOP && now_ms >= *stop_until) {
        *state   = *pending;
        *pending = CAR_STOP;
    }

    if (cmd == BT_CMD_NONE) return;

    switch (cmd) {
        case BT_CMD_FORWARD:
            if (IS_BWD(*state)) {          /* 後退→前進：插入 100ms 停止 */
                *state      = CAR_STOP;
                *pending    = CAR_FORWARD;
                *stop_until = now_ms + 100;
            } else {
                *state = CAR_FORWARD;
            }
            break;
        case BT_CMD_BACKWARD:
            if (IS_FWD(*state)) {          /* 前進→後退：插入 100ms 停止 */
                *state      = CAR_STOP;
                *pending    = CAR_BACKWARD;
                *stop_until = now_ms + 100;
            } else {
                *state = CAR_BACKWARD;
            }
            break;
        case BT_CMD_LEFT:
            if (*state == CAR_FORWARD  || *state == CAR_FORWARD_LEFT  || *state == CAR_FORWARD_RIGHT)
                *state = CAR_FORWARD_LEFT;
            else if (*state == CAR_BACKWARD || *state == CAR_BACKWARD_LEFT || *state == CAR_BACKWARD_RIGHT)
                *state = CAR_BACKWARD_LEFT;
            else if (*state == CAR_RIGHT)
                *state = CAR_STOP;  /* 反向 pivot 先停，避免方向瞬切 */
            else
                *state = CAR_LEFT;
            break;
        case BT_CMD_RIGHT:
            if (*state == CAR_FORWARD  || *state == CAR_FORWARD_LEFT  || *state == CAR_FORWARD_RIGHT)
                *state = CAR_FORWARD_RIGHT;
            else if (*state == CAR_BACKWARD || *state == CAR_BACKWARD_LEFT || *state == CAR_BACKWARD_RIGHT)
                *state = CAR_BACKWARD_RIGHT;
            else if (*state == CAR_LEFT)
                *state = CAR_STOP;  /* 反向 pivot 先停，避免方向瞬切 */
            else
                *state = CAR_RIGHT;
            break;
        case BT_CMD_STOP:
            *state = CAR_STOP;
            break;
        default:
            break;
    }
}
