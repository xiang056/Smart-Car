#include "unity.h"
#include "car_state.h"

void setUp(void) {}
void tearDown(void) {}

/* ---- 基本指令：無需緩衝的直接轉換 ---- */

void test_stop_from_any_state_goes_to_stop(void)
{
    CarState_t state = CAR_FORWARD_RIGHT;
    CarState_t pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_STOP, 1000);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
}

void test_forward_from_stop_is_immediate(void)
{
    CarState_t state = CAR_STOP, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_FORWARD, 1000);

    TEST_ASSERT_EQUAL(CAR_FORWARD, state);
    TEST_ASSERT_EQUAL(CAR_STOP, pending);
}

void test_none_command_does_not_change_state(void)
{
    CarState_t state = CAR_FORWARD, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_NONE, 1000);

    TEST_ASSERT_EQUAL(CAR_FORWARD, state);
}

/* ---- 直線換向緩衝（既有機制）---- */

void test_backward_while_forward_buffers_through_stop(void)
{
    CarState_t state = CAR_FORWARD, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_BACKWARD, 1000);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
    TEST_ASSERT_EQUAL(CAR_BACKWARD, pending);
    TEST_ASSERT_EQUAL(1100u, stop_until);
}

void test_pending_applies_once_stop_until_elapsed(void)
{
    CarState_t state = CAR_STOP, pending = CAR_BACKWARD;
    uint32_t stop_until = 1100;

    /* 還沒到時間：不套用 */
    car_state_update(&state, &pending, &stop_until, BT_CMD_NONE, 1099);
    TEST_ASSERT_EQUAL(CAR_STOP, state);

    /* 時間到：套用 pending */
    car_state_update(&state, &pending, &stop_until, BT_CMD_NONE, 1100);
    TEST_ASSERT_EQUAL(CAR_BACKWARD, state);
    TEST_ASSERT_EQUAL(CAR_STOP, pending);
}

void test_forward_while_backward_buffers_through_stop(void)
{
    CarState_t state = CAR_BACKWARD, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_FORWARD, 500);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
    TEST_ASSERT_EQUAL(CAR_FORWARD, pending);
    TEST_ASSERT_EQUAL(600u, stop_until);
}

/* ---- Pivot 對打（既有保護）---- */

void test_left_while_right_stops_instead_of_snapping(void)
{
    CarState_t state = CAR_RIGHT, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_LEFT, 1000);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
}

void test_right_while_left_stops_instead_of_snapping(void)
{
    CarState_t state = CAR_LEFT, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_RIGHT, 1000);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
}

/* ---- Regression：pivot -> 直線反向也要走緩衝（先前抓到的 bug）---- */

void test_backward_while_pivot_left_buffers_through_stop(void)
{
    /* CAR_LEFT 時右輪正全速前轉；若直接切 BACKWARD 會讓該輪瞬間反轉 */
    CarState_t state = CAR_LEFT, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_BACKWARD, 2000);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
    TEST_ASSERT_EQUAL(CAR_BACKWARD, pending);
    TEST_ASSERT_EQUAL(2100u, stop_until);
}

void test_backward_while_pivot_right_buffers_through_stop(void)
{
    CarState_t state = CAR_RIGHT, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_BACKWARD, 2000);

    TEST_ASSERT_EQUAL(CAR_STOP, state);
    TEST_ASSERT_EQUAL(CAR_BACKWARD, pending);
    TEST_ASSERT_EQUAL(2100u, stop_until);
}

void test_forward_while_pivot_left_is_immediate(void)
{
    /* CAR_LEFT 時右輪已經是前轉，切 FORWARD 只是讓左輪從停止變前轉，沒有反轉風險 */
    CarState_t state = CAR_LEFT, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_FORWARD, 2000);

    TEST_ASSERT_EQUAL(CAR_FORWARD, state);
    TEST_ASSERT_EQUAL(CAR_STOP, pending);
}

/* ---- 曲線轉向組合 ---- */

void test_left_while_moving_forward_curves(void)
{
    CarState_t state = CAR_FORWARD, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_LEFT, 1000);

    TEST_ASSERT_EQUAL(CAR_FORWARD_LEFT, state);
}

void test_right_while_moving_backward_curves(void)
{
    CarState_t state = CAR_BACKWARD, pending = CAR_STOP;
    uint32_t stop_until = 0;

    car_state_update(&state, &pending, &stop_until, BT_CMD_RIGHT, 1000);

    TEST_ASSERT_EQUAL(CAR_BACKWARD_RIGHT, state);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_stop_from_any_state_goes_to_stop);
    RUN_TEST(test_forward_from_stop_is_immediate);
    RUN_TEST(test_none_command_does_not_change_state);

    RUN_TEST(test_backward_while_forward_buffers_through_stop);
    RUN_TEST(test_pending_applies_once_stop_until_elapsed);
    RUN_TEST(test_forward_while_backward_buffers_through_stop);

    RUN_TEST(test_left_while_right_stops_instead_of_snapping);
    RUN_TEST(test_right_while_left_stops_instead_of_snapping);

    RUN_TEST(test_backward_while_pivot_left_buffers_through_stop);
    RUN_TEST(test_backward_while_pivot_right_buffers_through_stop);
    RUN_TEST(test_forward_while_pivot_left_is_immediate);

    RUN_TEST(test_left_while_moving_forward_curves);
    RUN_TEST(test_right_while_moving_backward_curves);

    return UNITY_END();
}
