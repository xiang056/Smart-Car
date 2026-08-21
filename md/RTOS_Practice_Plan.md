# RTOS 練習計畫 — Pi 5 + FreeRTOS

> 本文件是「下一步要做什麼」的施工圖。任何時候拉下 repo 不知道進度，先看這裡。
> 每完成一項就把 `[ ]` 改成 `[x]` 並 commit，進度自然留在 git 歷史裡。

最後更新：2026-08-21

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

> ⚠️ **這張表是憑記憶整理的，尚未逐項核對 ST 官方手冊。**
> 接線前請務必自己對一次 **UM1472（STM32F407G-DISC1 User Manual）**。
> 接錯線可能燒板子，這個風險不該建立在別人的記憶上。

| 腳位 | 板載用途 | 能不能用 |
| ---- | ---- | ---- |
| PA0 | User 按鈕 B1 | 避免 |
| PA13 / PA14 | ST-LINK SWD | **絕對不能動**（動了就無法燒錄） |
| PB10 | MEMS 麥克風 CLK | 避免 |
| PC3 | MEMS 麥克風 DATA | 避免 |
| PA5 / PA6 / PA7 / PE3 | 板載加速度計 SPI1 | 避免 |
| PE0 / PE1 | 加速度計中斷 | 避免 |
| PD12 ~ PD15 | 四顆板載 LED | 可用，但會連帶亮燈 |
| PD4 | 音訊 codec RESET | 避免 |
| PA9 / PA10 / PA11 / PA12 | USB OTG FS | 避免 |

> 註：`master` 現有設計中 USART6_RX 用了 PC7，而 PC7 在 Discovery 上也接到音訊 codec 的 I2S3_MCK。
> 因為 codec 預設被 PD4 拉在 reset 狀態，實測沒有干擾，維持現狀不動。

---

## 3. 硬體接線：Pi 5 ↔ STM32

```
Pi5 GPIO14 (TXD, 實體 pin 8)  ──────→  STM32 PD9  (USART3_RX)
Pi5 GPIO15 (RXD, 實體 pin 10) ←──────  STM32 PD8  (USART3_TX)
Pi5 GND    (實體 pin 6)       ────────  STM32 GND
```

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

GPIO14/15 對應 **`/dev/ttyAMA0`**（Pi5 另有獨立的 3-pin debug 接頭，不是那個）。

驗證：

```bash
ls -l /dev/serial0        # 應該指向 ttyAMA0
python3 -c "import serial; s=serial.Serial('/dev/ttyAMA0',115200); s.write(b'?')"
```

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

- [ ] 新增 `Core/Inc/pi5_link.h` / `Core/Src/pi5_link.c`
      （仿照現有 `bluetooth.c` 結構，RX 中斷驅動，先不用 DMA）
- [ ] **HM-10 藍牙保持不動**，USART6 那條路徑完全不改
- [ ] 先做最簡單的 echo 測試：Pi5 送什麼，STM32 原樣送回
- [ ] Pi5 端寫 `tools/pi5_echo_test.py` 驗證雙向通訊

**完成標準**：Pi5 送 `hello`，收到 `hello`。連續 1000 次無掉字。

### A-2. 輪速量測 　`分支 feature/wheel-speed`

- [ ] 實作 TIM2 CH3 (PA2) input capture 中斷，量測編碼器脈衝間隔
- [ ] 換算成輪速（mm/s），需要先量出**輪徑**與**每轉脈衝數**並記錄在 DEVLOG
- [ ] 處理零速情況（沒有脈衝進來時要 timeout 歸零，不能停留在最後一個值）
- [ ] 第二顆輪的編碼器腳位 **TBD** — 需避開第 2 節的地雷表，選定後補上

**完成標準**：手轉輪子，telemetry 能回報合理的速度值；停止時歸零。

### A-3. PID + IMU + jitter 探針 　`分支 feature/pid-imu`

- [ ] MPU6050 接上 I2C1（PB6/PB7），實作**阻塞式**讀取
      —— 故意用阻塞式，這是製造「superloop 撐不住」的關鍵
- [ ] 實作速度 PID，目標 **10ms 固定週期**
- [ ] 加一支 GPIO 探針：每次 PID 執行時 toggle（腳位 **TBD**，需避開地雷表）
- [ ] **用示波器 / 邏輯分析儀量測週期 jitter，數據記進 DEVLOG.md**

**完成標準**：拿到對照組的 jitter 數據。這是整個練習最重要的一筆數字。

### A-4. 收尾：建立對照組基準點

```bash
git checkout master
# 確認 A-1 ~ A-3 都已 merge 回 master
git tag -a baseline-superloop -m "superloop 架構下的 PID jitter 基準點"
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

| Task | 優先權 | 週期 / 觸發 | 練到的 RTOS 原語 |
| ---- | ---- | ---- | ---- |
| `ctrl_task` | 4（最高） | 10ms | `vTaskDelayUntil`（無漂移週期） |
| `cmd_task` | 3 | 阻塞於 queue | `xQueueSendFromISR`、`portYIELD_FROM_ISR` |
| `failsafe_task` | 3 | 50ms | task notification、timeout 判斷 |
| `imu_task` | 2 | 20ms | I2C DMA 完成 → binary semaphore |
| `telemetry_task` | 1（最低） | 100ms | **UART TX mutex 競爭** |

共享資源與對應保護：

| 資源 | 誰在搶 | 保護方式 |
| ---- | ---- | ---- |
| `g_wheel_speed` | ISR 寫、ctrl 讀 | critical section |
| USART3 TX | telemetry 與 cmd ACK | **mutex** |
| `g_target_speed` | cmd 寫、ctrl 讀 | 最小臨界區 |

- [ ] 切好上表五個 task
- [ ] **燒錄，用同一支探針量 jitter，和 `baseline-superloop` 對照**
- [ ] 數據寫進 DEVLOG.md

> ⚠️ **量完 B-1 的數據再做 B-2。**
> DMA 改造本身也會改善 jitter，混在一起做就分不清是誰的功勞。

### B-2. UART 改 DMA + IDLE line interrupt

現在的逐 byte 中斷在 115200 baud 下每 87µs 就打斷 CPU 一次，速率拉高會崩。

```
UART RX → DMA 環形緩衝 → IDLE 中斷
                            ↓
              xSemaphoreGiveFromISR / xQueueSendFromISR
                            ↓
                  cmd_task 醒來，解析整包
```

- [ ] USART3 RX 改成 DMA circular + IDLE line interrupt
- [ ] Baud 從 115200 拉到 921600，驗證不掉包
- [ ] （可選）回頭把逐 byte 中斷版本在 921600 下跑一次，記錄它怎麼崩的

### B-3. Priority inversion 實驗 ← **履歷價值最高**

刻意製造：`telemetry_task`（最低優先）持有 UART mutex 時，
`cmd_task`（中優先）持續佔用 CPU，導致 `ctrl_task`（最高優先）被間接卡住。

- [ ] 關閉 mutex 優先權繼承，用探針拍下 `ctrl_task` 被延遲的波形
- [ ] 開啟優先權繼承，再拍一次
- [ ] 兩張波形和說明寫進 DEVLOG.md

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

- [ ] **核對 UM1472 手冊，驗證第 2 節的腳位地雷表**
- [ ] 第二顆輪編碼器的腳位（需避開第 2 節地雷表）
- [ ] jitter 探針 GPIO 腳位（需避開第 2 節地雷表）
- [ ] 輪徑與每轉脈衝數（要實測）
- [ ] 最後 `rtos-practice` 要不要 merge 回 `master`？
      （保留兩個版本當作刻意的對照展示也是合理選擇，README 說明清楚即可）
