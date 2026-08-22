#include "protocol.h"
#include "stm32f4xx_hal.h"
#include <string.h>

typedef enum {
    ST_WAIT_STX,
    ST_WAIT_LEN,
    ST_WAIT_DATA, /* 收 CMD + PAYLOAD，共 _len bytes */
    ST_WAIT_CRC,
    ST_WAIT_ETX,
} ProtoState_t;

static ProtoState_t _state = ST_WAIT_STX;
static uint8_t _len;                          /* CMD+PAYLOAD 總長度 */
static uint8_t _data[1 + PROTO_MAX_PAYLOAD];  /* [0]=CMD，[1..]=PAYLOAD */
static uint8_t _data_idx;

static volatile ProtoFrame_t _pending_frame;
static volatile uint8_t _frame_ready = 0;

static uint8_t crc8_xor(const uint8_t *buf, uint8_t len)
{
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; i++)
        crc ^= buf[i];
    return crc;
}

static void reset_state(void)
{
    _state = ST_WAIT_STX;
    _data_idx = 0;
}

void proto_rx_byte(uint8_t byte)
{
    switch (_state) {
    case ST_WAIT_STX:
        if (byte == PROTO_STX)
            _state = ST_WAIT_LEN;
        break;

    case ST_WAIT_LEN:
        /* LEN 至少要有 CMD(1 byte)，且不能超過緩衝區；不合理就重新找 STX */
        if (byte == 0 || byte > (1 + PROTO_MAX_PAYLOAD)) {
            reset_state();
            break;
        }
        _len = byte;
        _data_idx = 0;
        _state = ST_WAIT_DATA;
        break;

    case ST_WAIT_DATA:
        _data[_data_idx++] = byte;
        if (_data_idx >= _len)
            _state = ST_WAIT_CRC;
        break;

    case ST_WAIT_CRC: {
        uint8_t crc_buf[2 + PROTO_MAX_PAYLOAD]; /* _len 最大是 1+PROTO_MAX_PAYLOAD，前面再加 1 byte 存 LEN 本身 */
        crc_buf[0] = _len;
        memcpy(&crc_buf[1], _data, _len);

        if (byte != crc8_xor(crc_buf, 1 + _len)) {
            reset_state();
            break;
        }
        _state = ST_WAIT_ETX;
        break;
    }

    case ST_WAIT_ETX:
        if (byte == PROTO_ETX && !_frame_ready) {
            _pending_frame.cmd = _data[0];
            _pending_frame.payload_len = _len - 1;
            memcpy((void *)_pending_frame.payload, &_data[1], _len - 1);
            _frame_ready = 1;
        }
        reset_state();
        break;
    }
}

uint8_t proto_take_frame(ProtoFrame_t *out)
{
    if (!_frame_ready)
        return 0;

    __disable_irq();
    *out = *(ProtoFrame_t *)&_pending_frame;
    _frame_ready = 0;
    __enable_irq();

    return 1;
}

uint8_t proto_build_frame(uint8_t cmd, const uint8_t *payload, uint8_t payload_len,
                           uint8_t *out_buf, uint8_t out_buf_size)
{
    uint8_t len = 1u + payload_len; /* CMD + PAYLOAD */
    uint8_t total = 1u + 1u + len + 1u + 1u; /* STX+LEN+(CMD+PAYLOAD)+CRC+ETX */

    if (payload_len > PROTO_MAX_PAYLOAD || total > out_buf_size)
        return 0;

    uint8_t crc_buf[2 + PROTO_MAX_PAYLOAD];
    crc_buf[0] = len;
    crc_buf[1] = cmd;
    if (payload_len)
        memcpy(&crc_buf[2], payload, payload_len);
    uint8_t crc = crc8_xor(crc_buf, 1u + len);

    uint8_t idx = 0;
    out_buf[idx++] = PROTO_STX;
    out_buf[idx++] = len;
    out_buf[idx++] = cmd;
    if (payload_len)
        memcpy(&out_buf[idx], payload, payload_len);
    idx = (uint8_t)(idx + payload_len);
    out_buf[idx++] = crc;
    out_buf[idx++] = PROTO_ETX;

    return idx;
}
