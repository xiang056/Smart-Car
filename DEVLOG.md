# Smart Car V1 — 開發紀錄

---

## 2026-08-23 stm32_linux_bridge Phase 0 完成 + A-2 跳過（`feature/bridge-protocol`）

### 硬體現實檢查：A-2 輪速量測做不了

`RTOS_Practice_Plan.md` 的 A-2 假設馬達有編碼器回授，但這台車的馬達單純只是
驅動輪子，沒有裝任何感測器。TIM2 Input Capture 中斷要有實體電位變化才會
觸發，沒有感測器的話程式邏輯再完整也不會動。**決定跳過 A-2**，等之後買了
編碼器模組再補。

連帶影響 A-3：原本的「速度 PID」需要輪速當回授，現在也沒了。改用
**Discovery 板內建的三軸加速度計**（SPI1，PA5/PA6/PA7 + PE3）做姿態/平衡
PID 取代，阻塞式讀取 + 10ms 週期 + jitter 量測這幾個 RTOS 練習的核心要素
不變，只是控制的物理量換掉。另外也想到一個完全不依賴新硬體的 RTOS 練習
路線：把現有兩條 UART 的「ISR 設 flag + 主迴圈輪詢」改寫成「ISR
`xQueueSendFromISR` + 獨立 task」，兩條路線待評估採用。

### Phase 0：framing 協議實作

延續 A-1 的 UART 硬體鏈路，實作 `linux-driver-learning/stm32_linux_bridge/
DESIGN.md` 第 3 節定義的協議：

```
| STX(1B) | LEN(1B) | CMD(1B) | PAYLOAD(0~LEN-1 B) | CRC8(1B) | ETX(1B) |
```

- 新增 `Core/Inc/protocol.h` / `Core/Src/protocol.c`：狀態機解析，
  `proto_rx_byte()` 給 ISR 呼叫（純狀態更新不做 I/O），`proto_take_frame()`
  給主迴圈呼叫取完整 frame，`__disable_irq`/`__enable_irq` 保護共享資料。
  CRC8 先用簡單 XOR 版本。
- `pi5_link.c` 從 A-1 的 raw byte echo 改成走這套 framing：`CMD_PING` 回
  pong，`CMD_SET_ACTUATOR` 控制 **PD13 板載橘色 LED**（沒有外接致動器，
  DESIGN.md 第 6 節本來就規劃了這個 fallback）
- `CMD_SENSOR_REPORT` 待補：需要 CubeMX 加 ADC1 讀 STM32 內建溫度感測器

### 踩坑：CRC buffer 大小 off-by-one

算 CRC8 用的暫存 buffer 一開始宣告成 `1 + PROTO_MAX_PAYLOAD`，但實際上要塞
`LEN` 這個 byte 本身加上 `_len`（最大等於 `1+PROTO_MAX_PAYLOAD`）的資料，
正確大小要 `2 + PROTO_MAX_PAYLOAD`，少算一個 byte。payload 剛好塞滿上限
時會寫出界。組 buffer 大小時要把所有要塞的欄位都算進去，不能只算主要資料
的長度，寫之前手動驗算一次比臨時抓 bug 快。

### 除錯：LED「沒反應」其實是測試腳本的時間窗太短

協議層第一次測試就全對（PING、SET_ACTUATOR 都收到正確回應），但肉眼看
LED 沒反應。依序排除：開機初始狀態是暗的（排除極性猜反）、GPIO 設定
（`GPIO_MODE_OUTPUT_PP`）正常；最後改成單獨送一個開燈指令、不自動關掉，
才發現**LED 其實真的有亮**，原本的測試腳本只亮 1 秒就自動關掉，時間抓不
準才誤判成沒反應。遠端排查視覺確認的問題時，先給「持續狀態」而不是
「一閃即逝」的測試，比較不會有觀察時間差造成的假陰性。

### 完成標準

✅ `CMD_PING` 心跳 + `CMD_SET_ACTUATOR`（開燈/關燈）all pass，LED 肉眼確認
正確反應，3/3 測試通過（`stm32_linux_bridge/tools/pi5_protocol_test.py`）。

---

## 2026-08-22 A-1 完成：USART3 接通 Pi 5（`feature/pi5`）

### 目標

`RTOS_Practice_Plan.md` 階段 A-1：USART3 (PD8/PD9) 接 Raspberry Pi 5，做最基礎的
echo 測試（Pi 送什麼，STM32 原樣送回），為之後的輪速/PID/RTOS 改造打地基。

### 實作

- 新增 `Core/Inc/pi5_link.h` / `Core/Src/pi5_link.c`，仿照 `bluetooth.c` 的
  中斷驅動架構：`HAL_UART_RxCpltCallback` 裡收 1 byte 存進 pending flag，
  真正的 `HAL_UART_Transmit` 放到主迴圈的 `pi5_link_process()`，**不在 ISR
  裡做阻塞式傳輸**
- CubeMX 設定 USART3：PD8=TX/PD9=RX、115200 8N1、NVIC priority 2（跟現有
  USART6 藍牙同級，這階段還是 superloop，優先級差異要到 RTOS 改造才有意義）
- Pi 5 端：`config.txt` 加 `dtparam=uart0=on` 開啟 RP1 的 UART0（GPIO14/15
  預設關閉）；寫 `stm32_linux_bridge/tools/pi5_echo_test.py`（放在
  `linux-driver-learning` repo，因為是 host 端腳本）

### 踩坑：接線後完全無回應，用「自我迴路」隔離兩端

第一次接好線測試，`pi5_echo_test.py` 回報 0/20 成功、**完全無回應**（不是
內容錯，是連 1 byte 都沒收到）。排查方法：暫時拔掉 STM32 那兩條線，改用一條
杜邦線**直接把 Pi 的 TXD(Pin8) 接回自己的 RXD(Pin10)**，讓 Pi 自己送自己收，
完全繞過 STM32：

- 自我迴路測試 20/20 全過 → 證明 Pi 端（UART0 設定、pyserial、
  `/dev/ttyAMA0` 權限）完全沒問題
- 代表問題 100% 在 STM32 端或兩板之間的線 → 重新拔插三條線（不換線材、
  不改設定，純粹重插一次）後就正常了，1000/1000 全過

**教訓**：跨裝置 UART 除錯時，「自我迴路」是比看 debugger 斷點更快的隔離
手法——不需要對方裝置配合、不需要程式碼有問題，純粹靠硬體迴路把兩端分開
驗證，一次就能定位問題在哪一側。之後接其他 UART 裝置（下一步的 STM32 韌體
protocol、或任何新硬體）卡住時直接複用這招。

### 完成標準

✅ Pi5 送任意 byte，STM32 原樣送回，連續 1000 次無掉字。

---

## 2026-07-31 Code Review 修正 + 低功耗 + 單元測試

### 問題與修復

| 檔案 | 問題 | 修復 |
| ---- | ---- | ---- |
| `main.c` | `IS_FWD`/`IS_BWD` 巨集沒涵蓋 `CAR_LEFT`/`CAR_RIGHT` pivot 狀態，這兩個狀態其實有一輪正全速朝 `MOTOR_FORWARD` 轉。車子在 pivot 時收到反向直線指令（如 `CAR_LEFT` 收到 `B`）會直接切到 `CAR_BACKWARD`，跳過 100ms 換向緩衝，該輪瞬間從全速正轉反轉，是先前設計要避免的 H-bridge 瞬間換向情境 | 把 `CAR_LEFT`/`CAR_RIGHT` 併入 `IS_FWD`（這兩個狀態沒有對應的「反向 pivot」狀態，故歸類為 forward-ish），使 `BT_CMD_BACKWARD` 正確套用換向緩衝 |

### 低功耗：Sleep mode 取代忙等

主迴圈原本用 `HAL_Delay(20)` 忙等（CPU 全速空轉檢查 tick），改為：

```c
uint32_t loop_start = HAL_GetTick();
while (HAL_GetTick() - loop_start < 20) {
    HAL_PWR_EnterSLEEPMode(PWR_MAINREGULATOR_ON, PWR_SLEEPENTRY_WFI);
}
```

進的是 Sleep mode（非 Stop/Standby），SysTick、UART、TIM 等周邊維持正常運作，不需額外設定喚醒來源。CPU 於 SysTick（1ms）或 UART RX 中斷時醒來檢查一次，其餘時間睡眠。依 STM32F407 datasheet 典型值（168MHz，VDD=3.3V）：Run mode ~136mA、Sleep mode ~54mA，估算 MCU 側平均電流可降約 57%（整車實際續航仍受馬達與 HM-10 主導，此優化效果有限但屬正確工程實踐）。

### 狀態機邏輯抽離 + Unity 單元測試

為了讓 `main.c` 裡的狀態轉換邏輯可以脫離 HAL 在 PC 上測試：

- 新增 `Core/Inc/bt_cmd.h`：把 `BtCmd_t` enum 從 `bluetooth.h` 獨立出來，避免連帶依賴 `stm32f4xx_hal.h`
- 新增 `Core/Inc/car_state.h` / `Core/Src/car_state.c`：純邏輯的 `car_state_update()`，取代原本寫在 `main.c` while-loop 裡的 switch-case，`main.c` 現在只呼叫這個函式
- `test/vendor/unity/`：vendor 官方 [ThrowTheSwitch/Unity](https://github.com/ThrowTheSwitch/Unity)（MIT license）
- `test/test_car_state.c`：13 個測試案例，涵蓋直線換向緩衝、pivot 對打保護、以及這次修的 pivot 反向 bug 的 regression test
- `test/run_tests.bat`：host 端建置腳本（需自行指定可用的 gcc/clang 路徑）

**狀態**：測試碼已人工核對邏輯，尚未在此機器上實際編譯執行過（本機找不到可用的 host C compiler），待後續驗證。

---

## 2026-06-05 Code Review 修正

### 問題與修復

| 檔案 | 問題 | 修復 |
| ---- | ---- | ---- |
| `bluetooth.h` | 注釋只列 5 個狀態（0–4），實際 enum 有 9 個（0–8） | 補全所有 9 個狀態說明 |
| `bluetooth.c` | `snprintf` 返回值直接 cast `uint16_t`，未檢查負值 | 加 `if (len > 0)` 防護 |
| `main.c` | Pivot 反向瞬切：CAR_LEFT 收到 R（或反之）直接切換方向，馬達未停 | 反向 pivot 指令先轉 `CAR_STOP`，下一圈再接受新方向 |
| `main.c` | `last_print` 在阻塞傳輸後才記錄，300ms 週期抖動 ~10ms | 先記 `last_print`，再呼叫 transmit |
| `md/SmartCar_ProjectPlan.md` | 檔案樹與模塊表仍列已刪除的 servo_driver.h/c | 移除相關條目 |

---

## 2026-06-04 重構：硬體精簡 + 差速轉向 + App 對齊

### 硬體決策

| 決策 | 原因 |
|------|------|
| HC-SR04 超聲波取消 | 車體空間不足；避障邏輯已實作並驗證，作為設計取捨移除 |
| IR 感測器取消 | 車體空間不足 |
| SG90 伺服馬達取消 | 差速輪驅本身已能轉向，伺服無實質作用 |
| HC-05 → HM-10 BLE | 3.3V 直接相容，不需電阻分壓；BLE 而非 Classic BT |

---

### STM32 韌體變更

#### 刪除模組
| 檔案 | 原因 |
|------|------|
| `Core/Src/ultrasonic_driver.c` | 硬體取消 |
| `Core/Inc/ultrasonic_driver.h` | 硬體取消 |
| `Core/Src/ir_sensor_driver.c` | 硬體取消 |
| `Core/Inc/ir_sensor_driver.h` | 硬體取消 |
| `Core/Src/servo_driver.c` | 硬體取消 |
| `Core/Inc/servo_driver.h` | 硬體取消 |

#### 狀態機重構（`main.c`）

原本 9 個狀態（含避障）全部移除，改為以下 9 個狀態：

```c
typedef enum {
    CAR_STOP,            // 0 靜止
    CAR_FORWARD,         // 1 直線前進
    CAR_BACKWARD,        // 2 直線後退
    CAR_LEFT,            // 3 原地左轉（pivot）
    CAR_RIGHT,           // 4 原地右轉（pivot）
    CAR_FORWARD_LEFT,    // 5 前進左彎（差速）
    CAR_FORWARD_RIGHT,   // 6 前進右彎（差速）
    CAR_BACKWARD_LEFT,   // 7 後退左彎（差速）
    CAR_BACKWARD_RIGHT,  // 8 後退右彎（差速）
} CarState_t;
```

**差速轉向邏輯**：L/R 指令根據當前狀態決定行為

| 當前狀態 | 收到 L | 收到 R |
|---------|--------|--------|
| STOP | pivot 左轉 | pivot 右轉 |
| FORWARD / FORWARD_* | 前進左彎（內輪 40%） | 前進右彎（內輪 40%） |
| BACKWARD / BACKWARD_* | 後退左彎（內輪 40%） | 後退右彎（內輪 40%） |

```c
// 指令解析邏輯
case BT_CMD_LEFT:
    if (state == CAR_FORWARD || state == CAR_FORWARD_LEFT || state == CAR_FORWARD_RIGHT)
        state = CAR_FORWARD_LEFT;
    else if (state == CAR_BACKWARD || state == CAR_BACKWARD_LEFT || state == CAR_BACKWARD_RIGHT)
        state = CAR_BACKWARD_LEFT;
    else
        state = CAR_LEFT;
    break;
```

#### `motor_driver.h` 更新
- 移除未使用的 `MOTOR_TURN_RATIO`
- 新增 `MOTOR_PWM_INNER (MOTOR_PWM_MAX * 4 / 10)` 作為差速內輪速度常數
- 修正：原 `#define PWM_INNER` 錯誤放在 `while(1)` 迴圈內，移至 header 並正確命名

#### Telemetry 簡化
感測器移除後，telemetry 格式從 4 欄縮減為 2 欄：

| 版本 | 格式 | 最大長度 |
|------|------|---------|
| 舊 | `S,speed,angle,dist,obs\n` | 15 bytes |
| 新 | `S,speed,state\n` | 10 bytes |

`state` 值即 `CarState_t` 枚舉值（0–8），App 端直接對應顯示。

#### `stm32f4xx_it.c` 清理
- 移除 `#include "ultrasonic_driver.h"`
- 移除 `HAL_TIM_IC_CaptureCallback`（超聲波已移除）

---

### Flutter App 變更（`lib/main.dart`）

#### Telemetry 解析更新
```dart
// 舊
RegExp(r'S,(\d+),(\d+),(\d+),(\d+)')  // 解析 dist
// 新
RegExp(r'S,(\d+),(\d+)')               // 解析 state
```

#### `_DistanceCard` → `_StateCard`
超聲波距離卡片移除，改為即時顯示車輛行駛狀態。支援全部 9 個狀態（0–8）：

| state | 標籤 | 顏色 |
|-------|------|------|
| 0 | STOP | white38 |
| 1 | FORWARD | cyan |
| 2 | BACKWARD | orange |
| 3 | LEFT | cyanAccent |
| 4 | RIGHT | cyanAccent |
| 5 | FWD LEFT | cyan |
| 6 | FWD RIGHT | cyan |
| 7 | BWD LEFT | orange |
| 8 | BWD RIGHT | orange |

原先 `clamp(0, 4)` 導致複合狀態（5–8）全部顯示為 RIGHT，已修正為 `clamp(0, 8)`。

#### BLE 寫入延遲修正
```dart
// 舊：等待 GATT ACK，增加控制延遲
_txChar!.write(cmd, withoutResponse: false)
// 新：無回應寫入，符合 HM-10 UART 特性
_txChar!.write(cmd, withoutResponse: true)
```

#### 移除 debug 訊息
`_send()` 中的 `DBG: not connected`、`DBG: txChar null`、`DBG: dup` 等開發期 debug 字串全部移除。

---

## 功能完成狀態

### ✅ 已完成

| 功能 | 說明 |
|------|------|
| BLE 遙控 | HM-10（USART6）中斷驅動，雙向通訊 |
| 前進 / 後退 | 雙輪同步，全速 |
| 差速轉向 | 行進中 L/R：內輪 40%，外輪 100% |
| 原地轉向 | 靜止時 L/R：一輪停，一輪全速（pivot） |
| 停止 | S 指令隨時生效 |
| Telemetry | 每 300ms 傳送 `S,speed,state\n`，≤ 10 bytes |
| Flutter App | BLE 掃描、連線、方向控制、狀態顯示（9 態） |
| 避障邏輯 | 已實作並驗證（BRAKE→BACKUP→TURN→CHECK），因空間取捨移除 |

### ⚠️ 已知限制

| 項目 | 說明 |
|------|------|
| 複合指令 UX | 按住 F 再按 L，放開 L 時車停（送 S）而非回到前進；需 App 端追蹤多鍵狀態才能修，暫不處理 |
| iOS 測試 | 尚未在 iOS 驗證，需要 Mac |

---

## 硬體接線（最終版）

### L298N ↔ STM32
| L298N | STM32 | 功能 |
|-------|-------|------|
| IN1 | PE5 | 左輪方向 A |
| IN2 | PE6 | 左輪方向 B |
| ENA | PE9（拔跳帽）| 左輪 PWM（TIM1_CH1） |
| IN3 | PE11 | 右輪方向 A |
| IN4 | PE13 | 右輪方向 B |
| ENB | PE14（拔跳帽）| 右輪 PWM（TIM1_CH4） |

### HM-10 ↔ STM32
| HM-10 | STM32 | 功能 |
|-------|-------|------|
| TX | PC7 | BLE RX → STM32（USART6_RX） |
| RX | PC6 | STM32 TX → BLE（USART6_TX） |
| VCC | 3.3V | |
| GND | GND | |

---

## 2026-06-03 更新

### STM32 韌體修改

| 問題 | 根本原因 | 修復方式 |
|------|----------|----------|
| 避障邏輯誤觸發（F 按久停） | 超聲波未接，PA2 浮空亂讀 → obs_cnt 到 8 進入避障 | 加 `avoidance_off` 旗標測試後移除，恢復正常邏輯 |
| IR 感測器浮空假觸發 | PC13 浮空讀 LOW，立即 obs_cnt=8 | 暫時 comment out IR 檢查 |
| L/R 停止輪仍在轉 | MOTOR_STOP 用 coast 模式（IN1=IN2=LOW, ENA=LOW），輪子靠慣性滑行 | 嘗試主動剎車（IN1=IN2=HIGH）但引發新 bug，最終還原 coast |
| Telemetry BLE 封包超過 20 bytes | `$STATUS,100,90,300,1#\r\n` = 24 bytes > HM-10 MTU | 改短格式 `S,%u,%u,%u,%u\n`（最長 15 bytes）|
| 超聲波距離一直為 0 | TIM2 counter 可能未正確計時，t2-t1=0 | 改用 DWT（CPU cycle counter）計時，不依賴 TIM2 |
| 超聲波 Trig 脈衝不穩定 | 使用 TIM2 counter 計 10µs，TIM2 若未啟動則死鎖 | 改用 `HAL_Delay(1)` + 前置 LOW 2ms 確保乾淨觸發 |
| Echo PIN 衝突 | PA2 同時是 TIM2_CH3 / USART2_TX（ST-Link）| 改用 PC2（無衝突） |
| 避障距離門檻太窄 | 僅偵測 < 20cm，容易漏觸發 | 放寬至 < 40cm |

### Flutter App 修改

- **Telemetry regex 更新**：`\$STATUS,...#` → `S,(\d+),(\d+),(\d+),(\d+)` 配合新格式

### 驗證確認

- ✅ F / B 雙輪方向正確，長按持續動
- ✅ L / R pivot turn（一輪全速，一輪停）
- ✅ 避障邏輯正確（dist=10 強制測試通過）：F 觸發 → 停 → 後退 → 轉向 → 確認
- ✅ B 後退不觸發避障（正確設計）
- ✅ Telemetry 格式在 BLE MTU 內

---

## 2026-06-02 修改

### STM32 韌體（Smart_Car_V1）

| 問題 | 根本原因 | 修復方式 |
|------|----------|----------|
| BLE 指令收不到 | `HAL_UART_RxCpltCallback` 已在 `stm32f4xx_it.c` 定義，誤重複加到 `main.c` | 移除重複定義 |
| 馬達完全不動 | L298N 電源誤接 GND | 接正確電源 |
| F/B 方向相反 | 馬達實體接線導致 IN1/IN2 邏輯反向 | 交換 FORWARD/BACKWARD GPIO |
| L/R 無法轉向 | 轉速比 30% 低於馬達起步力矩 | 改為 pivot turn |
