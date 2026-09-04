# RTOS 練習計畫 — Pi 5 + FreeRTOS

> 本文件是「下一步要做什麼」的施工圖。任何時候拉下 repo 不知道進度，先看這裡。
> 每完成一項就把 `[ ]` 改成 `[x]` 並 commit，進度自然留在 git 歷史裡。

最後更新：2026-09-01

---

## 0. 這個練習的目標

不是「把專案改成 RTOS」，而是**用實測數據證明 RTOS 在什麼情況下有價值**。

最終產出兩個可燒錄的版本，比較同一項指標：

| 版本 | 位置 | 架構 | 預期 PID 週期 jitter |
| ---- | ---- | ---- | ---- |
| A（對照組） | tag `baseline-superloop` | superloop | 大 |
| B（實驗組） | branch `rtos-practice` | FreeRTOS | 小 |

**關鍵原則：A 和 B 的唯一差異必須是「排程架構」。**
所以輪速量測、IMU、Pi5 通訊這些兩邊都要用的東西，一律先做進 `master`，
之後 `rtos-practice` 再從 `master` 分出去。

---

## 1. 目前狀態

| 項目 | 狀態 |
| ---- | ---- |
| 開發板 | STM32F407G-DISC1（Discovery，非自製板） |
| CubeMX 版本 | MxCube 6.15.0 / FW_F4 V1.28.3 |
| `master` | 已推上 GitHub，superloop 版本，功能正常 |
| `rtos-practice` | 空分支，內容與 master 相同，尚未開始 |
| `feature/pi5` | **目前工作分支**，正在加 USART3 |

### 已佔用的周邊

| 周邊 | 腳位 | 用途 | NVIC 優先權 |
| ---- | ---- | ---- | ---- |
| TIM1 CH1 / CH4 | PE9 / PE14 | 馬達 PWM（5 kHz） | 4 |
| TIM3 CH1 | PB4 | PWM | — |
| TIM2 CH3 | PA2 | Input Capture（both-edge）**已配置但程式未實作** | 3 |
| USART6 | PC6 / PC7 | HM-10 藍牙，9600 bps | 2 |
| I2C1 | PB6 / PB7 | **已初始化但應用層完全沒用** | — |
| GPIO | PE5 / PE6 / PE11 / PE13 | 馬達方向 | — |
| GPIO | PD13 | 板載橘色 LED | — |

TIM2 的 input capture 和 I2C1 是這次練習的兩塊主要原料。

---

## 2. Discovery 板的腳位地雷（重要）

> ✅ **已核對 UM1472 Rev 7「Table 7. STM32 pin description versus board functions」逐格確認。**
> 該表的欄位為：LQFP100 / Audio DAC / Audio sensor / Motion sensor / Push button / LED / SWD / USB /
> **Free I/O** / OSC / Power / CN2 / P1 / P2。下表的「板載用途」即取自對應欄位。

### 不可用（有板載周邊佔用）

| 腳位 | LQFP100 | 手冊欄位 | 板載用途 |
| ---- | ---- | ---- | ---- |
| PA0 | 23 | Push button = `USER` | User 按鈕 B1 |
| PA5 / PA6 / PA7 | 30/31/32 | Motion sensor = `SPC` / `SDO` / `SDI` | 加速度計 SPI |
| PE3 | 2 | Motion sensor = `CS_I2C/SPI` | 加速度計片選 |
| PE0 / PE1 | 97/98 | Motion sensor = `INT1` / `INT2` | 加速度計中斷 |
| **PB10** | 47 | Audio sensor = `CLK` | **MEMS 麥克風時脈** |
| PC3 | 18 | Audio sensor = `DOUT/A` | MEMS 麥克風資料 |
| PD4 | 85 | Audio DAC = `RESET` | codec 重置 |
| PB9 | 96 | Audio DAC = `SDA` | codec I2C 資料 |
| PD13 | 60 | LED = `ORANGE` | 板載橘色 LED（已用） |
| PA13 / PA14 | — | SWD | **絕對不能動**（動了就無法燒錄） |

### 確認為 Free I/O（可安心使用）

| 腳位 | LQFP100 | 排針 | 備註 |
| ---- | ---- | ---- | ---- |
| **PD8 / PD9** | 55 / 56 | P1-40 / P1-41 | 手冊 Alternate 欄直接列出 `USART3_TX` / `USART3_RX`（AF7） |
| **PA1** | 24 | P1-11 | Alternate 含 `TIM2_CH2`、`TIM5_CH2` |
| PA2 | 25 | P1-14 | 已用於 TIM2_CH3 輪速量測 |
| **PE2** | 1 | 15 | 空腳，適合當量測探針 |
| PB7 | 93 | 24 | 已用於 I2C1_SDA |
| PB11 | 48 | 35 | 空腳（原先誤判為麥克風腳，實際是 PB10） |
| PB14 | 53 | 38 | 空腳 |
| PC6 | 63 | 47 | 已用於 USART6_TX |
| PE5 / PE6 / PE9 / PE11 / PE13 / PE14 | — | — | 已用於馬達方向與 PWM |

### ⚠️ 既有設計中的兩處隱藏共線（手冊已確認，非猜測）

| 你的用途 | 手冊記載 | 影響 |
| ---- | ---- | ---- |
| PC7 = USART6_RX（藍牙） | `PC7 \| 64 \| Audio DAC = MCLK` | 與 CS43L22 主時脈共線。codec 被 PD4 拉在 reset 不動作，實測無干擾，維持現狀。 |
| PB6 = I2C1_SCL | `PB6 \| 92 \| Audio DAC = SCL` | 與 codec 的 I2C 時脈共線（SDA 用 PB7 則沒撞到，codec 的 SDA 在 PB9）。codec 位址 `0x94`、MPU6050 `0xD0`，不衝突；且 codec 在 reset 狀態不回應。**可以用，但 I2C 若出現詭異行為，這是第一個要查的地方。** |

---

## 3. 硬體接線：Pi 5 ↔ STM32

```text
Pi5 GPIO14 (TXD, 實體 pin 8)  ──────→  STM32 PD9  (USART3_RX)
Pi5 GPIO15 (RXD, 實體 pin 10) ←──────  STM32 PD8  (USART3_TX)
Pi5 GND    (實體 pin 6)       ────────  STM32 GND
```

已核對 **CM5 datasheet（RP-008180-DS）§2.9.1 GPIO alternate function 表**
（Pi 5 使用同一顆 RP1 southbridge，此表適用）：

```text
GPIO  a0        a1         a2          a3        a4
14    PWM0[2]   DPI_D[10]  UART4_CTS   I2C3_SDA  UART0_TX
15    PWM0[3]   DPI_D[11]  UART4_RTS   I2C3_SCL  UART0_RX
```

**GPIO14 = UART0_TX、GPIO15 = UART0_RX，位於 ALT4。** ✅
同份 datasheet 記載 GPIO 為「typically a 3.3 V signal」（`GPIO_VREF` 接 3.3V），
**與 STM32 直連無需準位轉換**。✅

- **TX 接 RX、RX 接 TX**（交叉）。這是最常見的錯誤。
- 兩邊都是 3.3V logic，可直連。**絕對不要接 Pi5 的 5V。**
- 電源分開：Discovery 走 ST-LINK USB 供電，Pi5 走自己的電源，**只共接地線**。
- 馬達電源獨立，不要和 Pi5 共用電源軌（反電動勢會打壞 Pi5）。

### Pi 5 側系統設定

Pi5 的 UART 設定和 Pi4 不同，注意別搞混。以下指令建議實機驗證：

```bash
# /boot/firmware/config.txt 加入
dtparam=uart0=on
```

```bash
# 關掉 serial console，否則核心會佔用該埠並亂噴 log
sudo raspi-config
#   → Interface Options → Serial Port
#   → login shell over serial?      選 No
#   → serial port hardware enabled? 選 Yes
sudo reboot
```

### ⚠️ Pi 5 最大的坑：`/dev/serial0` 不是 GPIO14/15

官方文件的 Pi 5 更新（[documentation PR #3294](https://github.com/raspberrypi/documentation/pull/3294)）明確記載：

> *"On the Raspberry Pi 5, the primary UART appears on the Debug header"*
> *"/dev/serial0 is a symbolic link that points to /dev/ttyAMA10"*（Pi 5 Debug UART）

也就是說 **Pi 5 的 `/dev/serial0` 指向那個三針 debug 接頭，不是 GPIO14/15**。
沿用 Pi 4 的習慣去檢查 `serial0` 會誤判成設定失敗。

- **一律直接用 `/dev/ttyAMA0`**，不要碰 `serial0`
- RP1 提供 5 個 PL011（UART0~4），**Pi 5 上預設全部關閉**，所以 `dtparam=uart0=on` 是必要步驟

驗證（用 `pinctrl` 直接看腳位功能，比看裝置節點可靠）：

```bash
pinctrl get 14,15     # 要看到 a4 / UART 功能，不是 GPIO
python3 -c "import serial; s=serial.Serial('/dev/ttyAMA0',115200); s.write(b'?')"
```

> 社群資料對「GPIO14/15 預設是否被 serial console 佔用」說法不一致。
> **以 `pinctrl get 14,15` 的實機結果為準**，不要相信任何論壇結論（包含本文件）。

---

## 4. 階段 A — 進 master 的共用基礎

> 這三步做完，`master` 就是實驗的「對照組」。
> 全部都還是 superloop，**不要碰 FreeRTOS**。

### A-1. USART3 接通 Pi 5 　`分支 feature/pi5`

CubeMX 設定（開 `Smart_Car_v1.ioc`）：

1. Connectivity → **USART3** → Mode 選 **Asynchronous**
2. 確認腳位是 **PD8 = USART3_TX、PD9 = USART3_RX**
   （若 CubeMX 預設給 PB10/PB11，在晶片圖上點該腳釋放，再手動指定 PD8/PD9）
3. Parameter Settings：**Baud Rate 115200**，8N1，No Flow Control
4. NVIC Settings → 勾選 **USART3 global interrupt**，preemption priority 設 **2**
5. 存檔 → Generate Code

程式碼：

- [x] 新增 `Core/Inc/pi5_link.h` / `Core/Src/pi5_link.c`
      （仿照現有 `bluetooth.c` 結構，RX 中斷驅動，先不用 DMA）
- [x] **HM-10 藍牙保持不動**，USART6 那條路徑完全不改
- [x] 先做最簡單的 echo 測試：Pi5 送什麼，STM32 原樣送回
- [x] Pi5 端寫 `tools/pi5_echo_test.py` 驗證雙向通訊（放在 `linux-driver-learning/stm32_linux_bridge/tools/`，因為這支是 Pi/host 端腳本）

**完成標準**：✅ 2026-08-22 達成。連續 1000 次無掉字（`--count 1000` 全過）。

**除錯記錄**：第一次接線後完全無回應（不是內容錯，是 0 回應）。用「Pi 自我迴路測試」（暫時把 Pin8 TXD 直接接 Pin10 RXD，繞過 STM32）隔離問題——迴路測試 20/20 全過，證明 Pi 端（UART0 設定、pyserial、`/dev/ttyAMA0` 權限）完全正常，問題確定在 STM32 端或接線。重新拔插三條線（PD9→Pin8、PD8→Pin10、GND→GND）後就正常了，判斷是杜邦線接觸不良。**這個「自我迴路隔離兩端」的技巧之後接其他 UART 裝置卡住時可以直接複用。**

### A-2. 輪速量測 　`分支 feature/wheel-speed` — ⛔ 2026-08-23 跳過

> **現實檢查**：這節原本假設馬達有編碼器回授，但 `Smart-Car` 的馬達單純只是
> 驅動輪子，**沒有任何感測器**。TIM2 Input Capture 中斷靠的是硬體偵測腳位
> 電位邊緣變化，沒有實體訊號源，程式邏輯再完整也不會有中斷觸發。要做這節
> 得先買編碼器模組裝上（TT 馬達+編碼器整組替換，或加裝獨立光耦/霍爾模組），
> 目前先跳過，之後有硬體再補。

- [ ] ~~實作 TIM2 CH3 (PA2) input capture 中斷，量測編碼器脈衝間隔~~
- [ ] ~~換算成輪速（mm/s），需要先量出**輪徑**與**每轉脈衝數**並記錄在 DEVLOG~~
- [ ] ~~處理零速情況（沒有脈衝進來時要 timeout 歸零，不能停留在最後一個值）~~
- [ ] ~~第二顆輪的編碼器接 **PA1（TIM2_CH2）**~~

**完成標準**：手轉輪子，telemetry 能回報合理的速度值；停止時歸零。（跳過，待補硬體）

### A-3. 固定週期取樣 + jitter 探針 　`分支 feature/jitter-baseline`

> **2026-09-01 改寫：PID 整段拿掉。**
> 原因不是做不到，是**它不是這個實驗需要的東西**。jitter 實驗要的只是
> 「一個有截止期限的週期性工作」，PID 只是原計畫剛好挑中的那個工作。
> 把控制迴路設計拉進來，等於同時引入第二個變因——PID 參數沒調好造成的
> 誤差，會跟排程抖動混在一起分不開。**控制迴路值得另外當一個獨立主題做，
> 但不該塞進一個要證明排程差異的實驗裡。**
>
> **截止期限換成「固定週期取樣加速度計」**，這個期限一樣站得住腳：
> 取樣週期抖動會直接汙染任何從加速度推導出來的量（積分算速度、算姿態），
> 這是真實且好解釋的即時性需求，不需要任何控制迴路。

- [ ] 板載三軸加速度計接上 **SPI1**（PA5/PA6/PA7 + PE3 片選，本來就在板子上），
      實作**阻塞式**讀取 —— 故意用阻塞式，這是製造「superloop 撐不住」的關鍵
- [ ] 主迴圈裡加一個 **10ms 固定週期**的取樣工作
- [ ] 加一支 GPIO 探針：每次取樣時 toggle，用 **PE2**
      （已核對手冊為 Free I/O，LQFP100 pin 1）
- [ ] **用邏輯分析儀量測週期 jitter，數據記進 DEVLOG.md**

**完成標準**：拿到對照組的 jitter 數據。這是整個練習最重要的一筆數字。

> ⚠️ **如果量出來 jitter 很小，實驗就不成立**——那代表 superloop 還撐得住，
> RTOS 沒有可證明的價值。這種情況**不要假裝有差**，正確做法是誠實記錄
> 「在目前負載下 superloop 已足夠」，然後把真實負載加上去再量一次：
> 藍牙指令解析（USART6）、Pi5 protocol frame 處理（USART3）、馬達狀態機
> 本來就都在同一個迴圈裡，把它們同時操起來才是這台車的真實工況。
> **實驗設計本身誠實，比數字漂亮更值得寫進 DEVLOG。**

### A-4. 收尾：建立對照組基準點

```bash
git checkout master
# 確認 A-1、A-3 已 merge 回 master（A-2 因無編碼器跳過）
git tag -a baseline-superloop -m "superloop 架構下的週期取樣 jitter 基準點"
git push origin master --tags
```

---

## 5. 階段 B — RTOS 改造（`rtos-practice`）

開始前先讓分支對齊基準點：

```bash
git checkout rtos-practice
git rebase baseline-superloop
```

### B-1. FreeRTOS 切 task ← **最重要的一步**

CubeMX → Middleware → FREERTOS → Interface 選 **CMSIS_V2**

> **2026-09-01 修訂**：原表格引用了不存在的東西——`g_wheel_speed`（A-2 跳過，
> 沒有編碼器）、`imu_task` 走 I2C DMA（板載加速度計在 **SPI1** 不是 I2C）。
> 下表已對齊實際硬體，並從五個 task 收斂成四個：原本的 `ctrl_task` 和
> `imu_task` 合併——沒有控制迴路之後，「週期取樣」本身就是那個被量測的任務，
> 拆成兩個只是徒增複雜度，練不到額外的東西。

| Task | 優先權 | 週期 / 觸發 | 練到的 RTOS 原語 |
| ---- | ---- | ---- | ---- |
| `sample_task` | 4（最高） | 10ms | `vTaskDelayUntil`（無漂移週期）← **探針掛這裡** |
| `cmd_task` | 3 | 阻塞於 queue（USART6 藍牙 + USART3 Pi5） | `xQueueSendFromISR`、`portYIELD_FROM_ISR` |
| `failsafe_task` | 2 | 50ms | task notification、timeout 判斷 |
| `telemetry_task` | 1（最低） | 100ms | **UART TX mutex 競爭** |

共享資源與對應保護：

| 資源 | 誰在搶 | 保護方式 |
| ---- | ---- | ---- |
| `g_accel`（最新一筆加速度值） | sample 寫、telemetry 讀 | 最小臨界區 |
| **USART3 TX** | telemetry 定期回報 vs sample 緊急回報 vs cmd ACK | **mutex** ← B-3 的舞台 |
| SPI1 | 目前只有 sample_task 用 | 暫不需保護（但要在註解裡寫明「目前唯一使用者」） |
| `g_target_speed` | cmd 寫、馬達狀態機讀 | 最小臨界區 |

- [ ] 切好上表四個 task
- [ ] **重點練習：把 `bluetooth.c` / `pi5_link.c` 現有的「ISR 設旗標 +
      主迴圈輪詢 + `__disable_irq` 臨界區」改寫成「ISR `xQueueSendFromISR`
      + `cmd_task` 阻塞於 `xQueueReceive`」**。這是整個 B 階段最能講的一段——
      你手刻的那套模式就是「沒有 RTOS 時的窮人版 task + queue」，
      **能同時講出兩種寫法和取捨的人不多**，多數只會用 RTOS 的人講不出前半段
- [ ] 燒錄，用同一支探針（PE2）量 jitter，和 `baseline-superloop` 對照
- [ ] 數據寫進 DEVLOG.md

> ⚠️ **量完 B-1 的數據再做 B-2。**
> DMA 改造本身也會改善 jitter，混在一起做就分不清是誰的功勞。

### B-2. UART 改 DMA + IDLE line interrupt

現在的逐 byte 中斷在 115200 baud 下每 87µs 就打斷 CPU 一次，速率拉高會崩。

```text
UART RX → DMA 環形緩衝 → IDLE 中斷
                            ↓
              xSemaphoreGiveFromISR / xQueueSendFromISR
                            ↓
                  cmd_task 醒來，解析整包
```

- [ ] USART3 RX 改成 DMA circular + IDLE line interrupt
- [ ] Baud 從 115200 拉到 921600，驗證不掉包
- [ ] （可選）回頭把逐 byte 中斷版本在 921600 下跑一次，記錄它怎麼崩的

### B-3. Priority inversion 實驗 ← **技術密度最高的一段**

三個角色，缺一不可（**高優先權那個必須真的需要低優先權持有的那把鎖**，
否則卡不住，這是最容易設計錯的地方）：

| 角色 | Task | 做什麼 |
| ---- | ---- | ---- |
| 低優先權，持鎖 | `telemetry_task`（prio 1） | 拿著 USART3 TX mutex 送一包長 telemetry |
| 中優先權，佔 CPU | `cmd_task`（prio 3） | 持續忙碌，把低優先權的 telemetry 卡在就緒佇列 |
| 高優先權，要同一把鎖 | `sample_task`（prio 4） | 偵測到異常姿態，要立刻用 USART3 回報 → **卡住** |

結果：最高優先權的 `sample_task` 被一個**中**優先權的 task 間接延遲，
明明它們之間沒有任何直接關係。這就是優先權反轉。

- [ ] 關閉 mutex 優先權繼承（`configUSE_MUTEXES` 相關設定），
      用探針拍下 `sample_task` 被延遲的波形
- [ ] 開啟優先權繼承，再拍一次，延遲應該消失
- [ ] 兩張波形和說明寫進 DEVLOG.md

> **背景**：火星探路者號 1997 年登陸後反覆重開機，就是這個問題——
> 氣象資料收集 task（低優先）持有匯流排 mutex，被通訊 task（中優先）
> 卡住，導致匯流排管理 task（高優先）錯過截止期限觸發看門狗重啟。
> NASA 最後是遠端開啟 priority inheritance 修好的。
> 這個實驗的價值在於：優先權反轉不是教科書上的假想情境，
> 而是一個讓 NASA 任務差點失敗的真實故障模式。

### B-4. 健康度檢查

- [ ] `uxTaskGetStackHighWaterMark` 調整每個 task 的 stack 大小
- [ ] 開啟 `configASSERT` 與 stack overflow hook
- [ ] （可選）接 SEGGER SystemView 觀察實際排程時序

---

## 6. UART 通訊協定

先用可讀的文字行協定，除錯容易，之後有需要再換 binary。

```
Pi5 → STM32:  "V,<left>,<right>\n"              目標輪速 mm/s，例 "V,120,-80\n"
              "M,<mode>\n"                       模式切換
              "?\n"                              查詢狀態

STM32 → Pi5:  "T,<t_ms>,<vl>,<vr>,<yaw>,<flags>\n"   telemetry
```

**Failsafe**：Pi5 超過 200ms 沒送任何指令 → 立即停車。
這條規則不管在 superloop 還是 RTOS 版都必須成立。

---

## 7. 已知的坑

| 坑 | 說明 |
| ---- | ---- |
| **HAL timebase** | 開 FreeRTOS 後 SysTick 被 RTOS 佔用，CubeMX 會要求把 HAL timebase 改到別的 timer（通常 TIM6/TIM7）。現有程式碼大量使用 `HAL_GetTick()`（`main.c` 的狀態機與 telemetry 計時），這是階段 B 的第一個坑。 |
| **ISR 優先權限制** | FreeRTOS 下，任何呼叫 `...FromISR()` API 的中斷，其 preemption priority 數字必須 **≥ `configMAX_SYSCALL_INTERRUPT_PRIORITY`**。目前 USART6=2、TIM2=3、TIM1=4，開 RTOS 後要重新檢查。 |
| **CubeMX 覆寫** | 手寫的程式碼一定要放在 `/* USER CODE BEGIN */` 與 `/* USER CODE END */` 之間，否則重新 generate 會被清掉。 |
| **CubeMX 版本必須對齊** | 本專案由 `MxCube 6.15.0` + `STM32Cube FW_F4 V1.28.3` 生成。在別台電腦上若用不同版本按 Generate Code，`Drivers/` 會被整包換版，產生無法 review 的巨大 diff。換機器時先看 Help → About 確認版本；不同的話在 Project Manager 分頁把 Firmware Package 指定回 `V1.28.3`，或乾脆只做設定不生成。 |
| **只有 CubeMX 的機器** | 可以改 `.ioc`、Generate Code、用文字編輯器寫程式碼；**不能編譯、燒錄、測試**。適合先把設定做完，換到有 toolchain 的機器再驗證。 |
| **專案檔沒進版控** | `.cproject` / `.project` 被 `.gitignore` 排除，clone 下來不會有 CubeIDE 專案檔。CubeMX 生成時會自動重建（`.ioc` 已設 `TargetToolchain=STM32CubeIDE`），實務上無影響。 |
| **git 版本** | 本機 git 較舊，**沒有 `git switch`**，一律用 `git checkout`。 |
| **低功耗程式碼** | `main.c` 現有的 `HAL_PWR_EnterSLEEPMode` 忙等迴圈，在階段 B 會被 FreeRTOS tickless idle 取代。 |

---

## 8. 待決事項

- [x] ~~核對 UM1472 手冊，驗證第 2 節的腳位地雷表~~ → 已核對 Rev 7 Table 7，見第 2 節
- [x] ~~第二顆輪編碼器的腳位~~ → **PA1（TIM2_CH2）**
- [x] ~~jitter 探針 GPIO 腳位~~ → **PE2**
- [ ] 輪徑與每轉脈衝數（要實測）
- [ ] 用 `pinctrl get 14,15` 確認 Pi 5 實機的 GPIO14/15 功能與 console 佔用狀況
- [ ] 最後 `rtos-practice` 要不要 merge 回 `master`？
      （保留兩個版本當作刻意的對照展示也是合理選擇，README 說明清楚即可）

---

## 9. 資料來源

腳位相關的結論都出自下列一手文件，非憑記憶：

| 文件 | 用途 |
| ---- | ---- |
| [UM1472 Rev 7 — Discovery kit with STM32F407VG MCU](https://www.st.com/resource/en/user_manual/um1472-discovery-kit-with-stm32f407vg-mcu-stmicroelectronics.pdf) | Table 7 板載腳位佔用（第 2 節全部依據） |
| [CM5 Datasheet RP-008180-DS](https://pip-assets.raspberrypi.com/categories/944-raspberry-pi-compute-module-5/documents/RP-008180-DS-7-cm5-datasheet.pdf) | §2.9.1 RP1 GPIO alternate function 表、GPIO 電壓 |
| [raspberrypi/documentation PR #3294](https://github.com/raspberrypi/documentation/pull/3294) | Pi 5 UART 官方文件更新（`serial0` → `ttyAMA10`） |
| [raspberrypi/documentation Issue #3239](https://github.com/raspberrypi/documentation/issues/3239) | Pi 5 UART 文件過時問題的討論脈絡 |

**Pi 5 產品簡介（RP-008348-DS product brief）不含任何 UART/GPIO 資訊**，是行銷文件，查腳位不要用它。
