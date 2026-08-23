#ifndef __PROTOCOL_H
#define __PROTOCOL_H

#include <stdint.h>

/* Frame 格式（見 linux-driver-learning/stm32_linux_bridge/DESIGN.md 第 3 節）：
 * | STX(1B) | LEN(1B) | CMD(1B) | PAYLOAD(0~LEN-1 B) | CRC8(1B) | ETX(1B) |
 * LEN = CMD + PAYLOAD 的總長度。CRC8 涵蓋 LEN+CMD+PAYLOAD（不含 STX/ETX）。
 * CRC8 目前是簡單 XOR 版本，之後可升級成真正 CRC8-Maxim。 */

#define PROTO_STX 0xAAu
#define PROTO_ETX 0x55u

#define CMD_PING          0x01u
#define CMD_SENSOR_REPORT 0x02u
#define CMD_SET_ACTUATOR  0x03u

#define PROTO_MAX_PAYLOAD 32u

typedef struct {
    uint8_t cmd;
    uint8_t payload[PROTO_MAX_PAYLOAD];
    uint8_t payload_len;
} ProtoFrame_t;

/* 從 ISR 呼叫，餵一個 byte 進狀態機。純狀態更新，不做任何 I/O，可安全在中斷裡呼叫。 */
void proto_rx_byte(uint8_t byte);

/* 主迴圈呼叫：有完整且 CRC 正確的 frame 就填進 out、回傳 1；沒有就回傳 0。 */
uint8_t proto_take_frame(ProtoFrame_t *out);

/* 組一個 frame 寫進 out_buf，回傳總長度；payload 太長或 buffer 不夠大回傳 0。 */
uint8_t proto_build_frame(uint8_t cmd, const uint8_t *payload, uint8_t payload_len,
                           uint8_t *out_buf, uint8_t out_buf_size);

#endif /* __PROTOCOL_H */
