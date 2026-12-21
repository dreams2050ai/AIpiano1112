# 实现原理（ARCHITECTURE）

本文描述 AIpiano1112 的真实实现，内容全部对应仓库源码，不包含设计稿或未落地的设想。

阅读顺序建议：先看第 2 节的模块划分，再看第 3～4 节了解"谁在跑"，之后按需跳到 BLE（第 6 节）或渲染（第 9 节）。

---

## 1. 定位与技术选型

AIpiano1112 是一个 **BLE MIDI Central**（主动方）应用：它不等待别人来连自己，而是自己扫描并连接电子琴，然后双向用一条 BLE 链路：

- **上行（电子琴 → 屏幕）**：接收 Note On/Off，换算成屏幕列坐标，渲染下落光柱。
- **下行（屏幕 → 电子琴）**：自动演奏时自己构造 Note On/Off 发回电子琴，由琴发声。

选型要点：

| 决策 | 取值 | 原因 |
| --- | --- | --- |
| 蓝牙角色 | Central（GAP 中心）+ 同时保留 Peripheral | MIDI 外设（电子琴）普遍是可被连接的 Peripheral |
| 协议栈 | NimBLE，SERVER + CLIENT 一次性启动 | Tuya BLE 栈本身已占用 NimBLE；重新 deinit/reinit 会与配网路径冲突 |
| 运行模式 | `BLE_ONLY_MODE`，无 Wi-Fi | 只做 BLE，省掉 Wi-Fi/云端初始化，缩短启动时间 |
| BLE-MIDI 实现 | 自带 `libble_midi`（纯 C，无平台依赖） | 便于单测与复用；平台无关层与 Tuya TKL 解耦 |

---

## 2. 模块划分

```
┌─────────────────────────────────────────────────────────────┐
│ 应用层  app_piano.c / piano_song.c / tuya_main.c             │
│  · 应用状态机（BOOT/SCANNING/CONNECTED）                      │
│  · 渲染管线（帧缓冲、坐标映射、拖尾、文字）                     │
│  · 自动演奏调度、按键语义                                     │
├─────────────────────────────────────────────────────────────┤
│ 桥梁层  ble_midi_common.c                                     │
│  · 单例 parser，把 GATT 通知的 PDU 喂给解析器                  │
│  · 解析出 Note 事件 → app_piano_note_event()                  │
├─────────────────────────────────────────────────────────────┤
│ 链路层  ble_midi_in.c（Central 语义）                          │
│  · 扫描/连接/地址字节序重试/服务与特征发现/CCCD/发送队列         │
├─────────────────────────────────────────────────────────────┤
│ 协议层  components/libble_midi/（BLE-MIDI 1.0 + 标准 MIDI 解析）│
├─────────────────────────────────────────────────────────────┤
│ 栈适配  ble_midi_stack.c（NimBLE 一次性启动 + 本地 MIDI GATT）  │
├─────────────────────────────────────────────────────────────┤
│ 平台    tkl_ble_* / tdl_button_* / tdl_pixel_* / board_pixel_* │
└─────────────────────────────────────────────────────────────┘
```

职责边界（避免"往哪里加代码"的困惑）：

- `app_piano.c` 不认识任何 BLE API 细节，只看 `ble_midi_status_t` 与 `ble_midi_is_connected()`。
- `ble_midi_in.c` 不认识像素屏，只回调应用、维护发送队列。
- `libble_midi` 不认识 Tuya，只处理字节流与 PDU。
- `ble_midi_stack.c` 只做两件事：把 NimBLE 拉起来；把本地 MIDI 服务注册进去。

---

## 3. 启动流程

```
上电
 └─ tuya_app_main()
     ├─ 创建线程 "tuya_app_main"（stack 4096B, THREAD_PRIO_1）
     └─ tuya_app_thread() → user_main()
         ├─ tal_log_init(TAL_LOG_LEVEL_DEBUG, 1024, tkl_log_output)
         ├─ 打印 PROJECT_NAME / PROJECT_VERSION / PLATFORM_BOARD
         ├─ board_register_hardware()            // 板级外设注册
         ├─ app_piano_init()
         │   ├─ board_pixel_get_handle(&s_pixel) // 取像素屏句柄
         │   ├─ ble_midi_pipe_init()             // 初始化 MIDI parser 单例
         │   └─ ble_midi_init()                  // 创建互斥锁等运行期资源
         ├─ init_buttons()                        // OK / A / B 三键注册
         └─ app_piano_run()                       // 永不返回
             ├─ __run_self_test(boot_ms)          // 4 s 彩虹光点逐列扫屏
             ├─ 等到开机满 5000 ms                // SCAN_START_DELAY_MS
             ├─ ble_midi_start()                  // 起 BLE 线程并开始扫描
             └─ while (1) { 每 16 ms 一轮 }
```

`app_piano_run()` 的主循环每轮固定做这些事：

1. `ble_midi_get_status()` 取链路状态快照；
2. `__expire_practice_notes(now)`——把超过 900 ms 的拖尾标记为失效；
3. 依据 `ble_midi_is_connected()` 决定 `s_state`：
   - 刚变为已连接 → `__set_mode(APP_MODE_AUTO)`（自动演奏）；
   - 刚从已连接变为断开 → `__set_mode(APP_MODE_PRACTICE)`；
   - 链路报错 → 记一个 500 ms 后的重扫时间点并触发重扫；
4. `__resume_auto_playback(now)`——练习模式下空闲 20 s 则恢复自动演奏；
5. `__run_auto_notes(now)`——自动演奏的音符下发；
6. 按状态渲染：已连接走 `__render_connected()`，否则走 `__render_scan()`；
7. `s_scroll_pos++`（驱动文字/色板的滚动相位）；
8. `tal_system_sleep(RENDER_INTERVAL_MS)`。

Linux 构建（`OPERATING_SYSTEM == SYSTEM_LINUX`）时改为 `main()` 直接调用 `user_main()`，方便在主机上跑逻辑分支。

---

## 4. 线程与并发模型

| 执行体 | 位置 | 栈 | 优先级 | 职责 |
| --- | --- | --- | --- | --- |
| `tuya_app_main` | `tuya_main.c` | 4 KB | `THREAD_PRIO_1` | 渲染主循环、按键语义、自动演奏调度 |
| BLE 线程 | `ble_midi_in.c` | 独立线程循环 | 默认 | 扫描/连接/发送排空、状态推进 |
| 协议栈回调 | GAP / GATT 回调 | 栈上下文 | — | 解析广播、喂 PDU、推进发现流程 |

跨线程共享的数据只有两类，都用 `s_ble_mutex` 保护：

1. **状态快照** `ble_midi_status_t`（state、设备名、RSSI、候选数）——写方是 BLE 线程与回调，读方是主循环；
2. **扫描列表** `s_scan_list[]`（最多 12 项）与**发送环形队列** `s_tx_queue[]`（最多 48 条）。

设计约束：

- 回调里**不直接**调用 `ble_midi_send_note()`，只做解析与状态更新；
- 主循环从不直接碰 BLE API，避免在渲染节奏里阻塞协议栈；
- 发送队列由 BLE 线程按批排空（每批 ≤ 8 条），队列满时 `ble_midi_send_note()` 返回失败而不是阻塞——因为它在按键回调链上，阻塞会导致掉帧。

---

## 5. 应用状态机

两个正交维度：**链路状态**与**演奏模式**。

```
链路状态 app_state_t          演奏模式 app_mode_t
BOOT  ──(5s 后 ble_midi_start)──► SCANNING      PRACTICE：手动/跟弹，收到按键才产生光柱
SCANNING ──(连接成功)──────────► CONNECTED     AUTO：随机选曲、自动下发音符
CONNECTED ──(断开/主动断开)─────► SCANNING
```

切换规则（`__set_mode_internal()` 是所有模式切换的唯一入口）：

- 切换前若自动演奏有正在发声的音符（`s_auto_active_note != 0xFF`），**先补发 Note Off**，避免对端挂音；
- 清空 `s_note_active[]` / `s_note_until[]` / `s_practice_trails[]`；
- 进入 `AUTO`：
  - `restart_auto == true`（B 键、刚连接成功）→ 重新随机选曲、从头播；
  - `restart_auto == false`（20 s 空闲恢复）→ 保持 `s_auto_song` / `s_auto_note_index`，从断点继续；
  - 设置 `s_auto_note_at = now + 300 ms` 作为首音延迟；
- 进入 `PRACTICE`：`s_auto_note_at = 0`，停止下发；
- 两种模式都会点亮 1.2 s 的屏上模式文字（`AUTO` / `PRACTICE`）。

按键如何作用于状态机：

| 按键 | 判据 | 结果 |
| --- | --- | --- |
| OK 短按 | 已连接 | `__set_mode(PRACTICE)` → `ble_midi_disconnect()` → 回 `SCANNING` |
| OK 短按 | 未连接且有候选 | `ble_midi_connect_index(s_selected)` |
| OK 短按 | 未连接且无候选 | `ble_midi_rescan()` |
| OK 长按 2 s | 已连接 | `app_piano_disconnect()` |
| A | 未连接且候选 > 1 | 选中项 `(sel + count - 1) % count`，并刷新 `s_last_select_at` |
| A | 其他 | `__set_mode(PRACTICE)`——手动接管，停自动演奏 |
| B | 未连接且候选 > 1 | 选中项 `(sel + 1) % count` |
| B | 其他 | `__set_mode(AUTO)`——强制从头开始 |

---

## 6. BLE Central 实现（`ble_midi_in.c`）

### 6.1 运行时状态与关键常量

| 常量 | 值 | 含义 |
| --- | --- | --- |
| `BLE_MIDI_SCAN_LIST_MAX` | 12 | 候选设备列表容量（屏上最多展示 4 行，可翻页选择） |
| `BLE_MIDI_PEER_CACHE_MAX` | 32 | 对端广播分片缓存（ADV_IND 与 SCAN_RSP 需拼接） |
| `BLE_MIDI_TX_QUEUE_MAX` | 48 | 发送环形队列容量 |
| `BLE_MIDI_TX_BATCH_MAX` | 8 | 单次排空批量 |
| `BLE_MIDI_RECONNECT_MS` | 3000 | 连接失败后的重连间隔 |
| `BLE_MIDI_CONN_TIMEOUT_MS` | 30000 | 建链超时 |
| `BLE_MIDI_NAME_MAX` | — | 设备名缓冲长度（与屏上文字共用） |

内部相位 `s_phase`：`IDLE → SCAN → CONNECTING → DISC_SVC → DISC_CHAR → DISC_DESC → READY`，是理解本文件的主线。

### 6.2 扫描策略

`__ble_midi_scan_start()` 的要点：

1. 先等主机就绪（host ready）；
2. **停掉 Tuya 自己的可连接广播**：`netcfg_stop(NETCFG_TUYA_BLE)` + `tal_ble_advertising_stop()`，否则 Central 扫描与配网广播会互相干扰；
3. 用 `__ble_midi_scan_stop_wait()` 等旧扫描真正停下（带超时，避免状态卡死），并留一段 settle 时间；
4. 发起 **active scan**（`scan.active = 1`、`extended = 0`、1M PHY、`timeout = 0` 表示不自动停）：

为什么必须 active scan：不少电子琴只在 SCAN_RSP 里给出完整名称与 128-bit UUID，被动扫描看不到。

候选判定（`TKL_BLE_GAP_EVT_ADV_REPORT`）：

- `ble_midi_profile_ad_has_service()` 判断广播/扫描响应里是否含 MIDI 服务 UUID；
- `ble_midi_profile_ad_parse_name()` 取设备名，再用 `__ble_midi_name_is_piano_candidate()` 做名称关键词匹配；
- 广播分片按地址聚合进 `s_peer_cache[]`（`ble_midi_profile_ad_store()`），保证 ADV_IND 与 SCAN_RSP 的内容能合并判断；
- 只有"有 MIDI 服务"或"名字像键盘"的对端才进 `s_scan_list[]`，其余仅计数丢弃；
- 日志做了节流：每 50 个广播包打一次统计；长期一个 MIDI 设备都没命中时，周期性 dump 附近的广播设备，便于现场排查"设备到底在不在广播"。

### 6.3 连接与地址字节序重试

`__ble_midi_connect_target()` 的流程：

1. 若已有连接在进或正在连接，直接返回（幂等）；
2. 停扫描 → `s_phase = CONNECTING`；
3. 连接参数：`conn_interval_min = 0x0018`(30 ms)、`max = 0x0028`(50 ms)、`latency = 0`、`sup_timeout = 0x0258`(6 s)、`connection_timeout = 30000 ms`；
4. `tkl_ble_gap_connect()`。

BLE 地址的字节序在不同厂商的键盘/协议栈上并不统一，因此实现了**三段式重试**（`s_connect_retry_stage`）：

```
NONE ──首次失败──► REVERSE（tkl_ble_gap_connect_set_addr_reverse(true)）
                  └─再失败─► NOREV（手工 __ble_midi_addr_swap() 交换 6 字节，reverse 置 false）
                            └─再失败─► 报错，3000 ms 后再来
```

连接成功后立刻并行做两件事：读对端 Device Name（GAP `0x2A00`，回调里更新 `s_status.device_name`）与全服务发现。

### 6.4 GATT 发现与订阅

逐级推进，任何一级失败都置 `BLE_MIDI_ST_ERROR` 并由主循环触发重扫：

| 阶段 | 调用 | 处理 |
| --- | --- | --- |
| 服务发现 | `tkl_ble_gattc_all_service_discovery()` | 遍历返回的服务，用 `__ble_midi_uuid_is_midi_svc()` 匹配 `0x03B8`，记录 `start_handle` / `end_handle` |
| 特征发现 | `tkl_ble_gattc_all_char_discovery(start, end)` | 匹配 MIDI I/O 特征；**兜底**：若该服务下只有 1 个特征，就直接采用（兼容 UUID 布局差异的琴） |
| 描述符发现 | `tkl_ble_gattc_char_desc_discovery(char, 0xFFFF)` | 取 `cccd_handle`；为 0 直接判失败 |
| 订阅 | `tkl_ble_gattc_write(cccd_handle, {0x01,0x00})` | 用 ATT Write Request 打开 Notify（部分琴不认 Write Without Response） |
| 就绪 | — | `s_phase = READY`，状态改 `BLE_MIDI_ST_CONNECTED`，打印 CCCD 与特征句柄 |

断开事件（`TKL_BLE_GAP_EVT_DISCONNECT`）里做清理：句柄置无效、`s_notify_seen = false`、清空发送队列、500 ms 后重扫。

### 6.5 接收路径

`TKL_BLE_GATT_EVT_NOTIFY_INDICATE_RX` → `ble_midi_pipe_feed_pdu(data, len)`。

首个通知会额外 dump 前 8 字节（一次性），用于确认对端是否按 BLE-MIDI 头（`0x80 | ...`）发数据——这是排查"连上了但屏幕没反应"最快的手段。

### 6.6 发送路径

`ble_midi_send_note(channel, note, velocity, active)`：

1. 参数归一化：`channel ≤ 15`、`note ≤ 127`、`velocity` 上限 127；`active` 且 `velocity == 0` 时抬到 1（因为 MIDI 里 velocity 0 等价于 Note Off）；
2. 组包（BLE-MIDI 1.0 单 PDU，5 字节）：

```
byte0 = 0x80 | (timestamp >> 7)     // 时间戳高 7 位
byte1 = 0x80 | (timestamp & 0x7F)   // 时间戳低 7 位
byte2 = (active ? 0x90 : 0x80) | channel
byte3 = note
byte4 = velocity
```

   时间戳取 `(tal_system_get_millisecond() / 3) & 0x1FFF`——13 bit、1 ms ≈ 3 个 tick 的 BLE-MIDI 时间基准，超范围自然回绕。

3. 只有 `s_phase == READY` 且句柄有效才入队；队列满返回失败（不阻塞）；
4. BLE 线程每轮 `__ble_midi_tx_drain()` 取出 ≤ 8 条，用 `tkl_ble_gattc_write_without_rsp()` 发出；
5. 写失败时的策略是**丢弃该包并结束本轮**（读指针已推进，不回滚），只打一条 `PR_WARN`，下一轮继续发后面的音符——宁可丢一个音，也不让队列卡住把整段演奏拖死。

> 用 Write Without Response 是刻意的：自动演奏是连续小包，等 ATT 确认会引入抖动，而 MIDI 本身对丢包不敏感。

---

## 7. 协议层：`components/libble_midi`

四个源文件，各自职责单一：

| 文件 | 职责 |
| --- | --- |
| `ble_midi_codec.c` | BLE-MIDI 1.0 PDU 的封装/拆解：剥掉每个 PDU 头字节里的时间戳，输出纯 MIDI 字节流 |
| `ble_midi_message.c` | 标准 MIDI 消息状态机：Running Status、Note On/Off、velocity 0 归一化为 Note Off |
| `ble_midi_parser.c` | 把 PDU 解复用成字节，再喂给消息状态机，回调 `ble_midi_note_event_t{note, velocity, active}` |
| `ble_midi_profile.c` | 广播/扫描响应解析：提取本地名、判断是否含目标 128-bit UUID |
| `ble_midi_uuid.c` | `0x03B8` 服务与其 I/O 特征、CCCD 描述符的 128-bit UUID 表 |

约束：该目录**不引用**任何 `tkl_*` / `tal_*` / `piano_*` / NimBLE 符号，因此可以原样拿到其他平台或 PC 上做单测。库自带的 README 也明确声明它是独立实现，不是任何外部工程的 fork 或 vendored copy。

数据流：

```
GATT 通知字节流
  └─ ble_midi_parser_feed_pdu()
      └─ ble_midi_codec：按 0x80 头字节切 PDU，取 13-bit 时间戳并剥离
          └─ ble_midi_message_feed()：逐字节推进 MIDI 状态机
              └─ 命中 Note On/Off → ble_midi_note_event_t
                  └─ ble_midi_common.c: __ble_midi_pipe_on_event()
                      └─ app_piano_note_event(note, velocity, active)
```

---

## 8. 端到端时序（一次按键）

```
电子琴(Peripheral)                 T5AI(Central)                      像素屏
      │ 弹下 C4                        │                                │
      │── ADV/Notify: 80 80 90 3C 5A ─►│ GATT 通知回调                    │
      │                                │─ ble_midi_pipe_feed_pdu()       │
      │                                │─ codec 剥时间戳 → 90 3C 5A      │
      │                                │─ message 解析 → NoteOn 60 vel90 │
      │                                │─ app_piano_note_event(60,90,1)  │
      │                                │   · s_last_manual_ms = now      │
      │                                │   · 若非 PRACTICE → 切 PRACTICE  │
      │                                │   · __practice_trail_add()      │
      │                                │      hue = random(360)          │
      │                                │◄── 16ms 后主循环渲染 ───────────►│ 第 60 音符列光柱下落
```

自动演奏方向（`AUTO` 模式）时序：

```
主循环 __run_auto_notes(now)
  ├─ 到达 s_auto_note_off_at → 发 NoteOff(上一音)
  ├─ 若曲目播完 → __random_song_index(avoid=当前曲) 换下一首
  ├─ 到达 s_auto_note_at → 取下一个音符
  │    ├─ note != 0: ble_midi_send_note(0, note, 90, true)
  │    │              s_auto_note_off_at = now + (duration>80 ? duration-40 : duration)
  │    │              __practice_trail_add(note, 90, now)   // 自己给自己上屏
  │    └─ s_auto_note_at = now + note->duration_ms
  └─ 休止符（note == 0）：不发声，仅推进时间轴
```

Note Off 提前 `duration - 40 ms` 发出，是为了留出"断开间隔"，避免同音高连续两次 Note On 被对端合并成一个长音。

---

## 9. 渲染管线（`app_piano.c`）

### 9.1 帧缓冲与上屏

- 应用侧维护一个与物理屏等长的颜色缓冲 `s_frame_colors[PIXEL_MATRIX_TOTAL]`；
- 所有绘制都写进这个缓冲（或 `board_pixel_frame_t` 临时帧），最后一次 `tdl_pixel_set_multi_color()` + `tdl_pixel_dev_refresh()` 上屏；
- 坐标 → 灯珠索引由板级 `board_pixel_matrix_coord_to_led_index(x, y)` 决定（不同屏的排线走向不同，屏蔽在这一层）；
- 颜色由 `board_pixel_hsv_to_pixel_color(hue, 1.0, 1.0, brightness, 1000)` 生成，`COLOR_RESOLUTION = 1000`。

### 9.2 音高 → 列坐标

```
note ─ 48（PIANO_LOW_NOTE）
  ├─ < 0            → 第 0 列（吸附）
  ├─ > 36（>84）     → 第 31 列（吸附）
  └─ rel = note-48
      octave = rel / 12      // 0..3
      pitch  = rel % 12
      white  = s_pitch_to_white[pitch]   // 12 项表：白键给正索引，黑键给负偏移
        ├─ white >= 0 → 列 = s_white_x[octave*7 + white]
        └─ white <  0 → 列 = 左右白键中点（间距 ≤ 1 时取左侧白键列）
```

`s_pitch_to_white[12] = {0,-1,1,-2,2,3,-4,4,-5,5,-6,6}` 是关键：白键在一组七键内的序号，黑键则记住"它在第几个白键的右边"。

### 9.3 拖尾动画

`practice_trail_t` 里只存 `{note, velocity, hue, start_ms, active}`，渲染时按时间算位置，不做逐帧状态累积：

```
progress = (now - start_ms) / 900ms
head_row = 31 - progress * 31          // 从底行升到顶行
for row where (row - head_row) in [0, 4):
    fade       = 1 - (row - head_row)/4
    brightness = base * fade * velocity_gain
    brightness = max(brightness, 0.004)
    hue        = (trail.hue + (row-head_row)*9) % 360
```

- 最多 24 条并发拖尾（`PRACTICE_MAX_TRAILS`），环形复用；超过 900 ms 自动失效；
- `velocity_gain = 0.45 + 0.55 * velocity / 127`——轻弹也不至于看不见，重弹更亮；
- 基准亮度 `base`：练习 `0.05`；自动演奏 `0.10`；若自动演奏时 32 列全亮则降到 `0.03`（防整屏刺眼）；
- 灯效的关键点：**色相在创建时随机一次**，渲染时只做行偏移，因此同一条拖尾是连续的彩虹条，而不是每帧乱闪。

### 9.4 文字与列表

文字使用板级帧对象 API：`board_pixel_frame_create()` → `board_pixel_draw_text(..., PIXEL_FONT_PICOPIXEL)` / `board_pixel_draw_line()` → `board_pixel_frame_render()` → `board_pixel_frame_destroy()`。

为了让 32 像素宽的屏也能显示设备名，实现了三件事：

1. **字宽测量**：`__picopixel_advance()` 按字符返回 2～6 像素（3×5 字模 + 1 像素间距，宽字符单独处理）；
2. **自适应省略**：`__fit_display_text()` 在超宽时保留首 4 + 尾 4 字符、中间补 `*`，逐次收窄直到放得下；
3. **滚动彩虹**：每个字符的颜色从 8 色调色板按 `(i + row + s_scroll_pos/4)` 取，主循环推进 `s_scroll_pos` 就形成流动效果。

扫描列表（`__draw_scan_list()`）：最多 4 行，`y = {5,12,19,26}`；候选多于 4 个时按选中项滚动窗口（保持选中项尽量居中，靠近边界时贴边），选中行用红色矩形框标出。

### 9.5 三种屏幕形态

| 链路状态 | 有拖尾 | 画面 |
| --- | --- | --- |
| SCANNING，候选 ≤ 1 | — | 单行彩虹文字：`BLE scan` / 设备名 / `Connect` / `Retry` |
| SCANNING，候选 > 1 | — | 4 行候选列表 + 红色选中框 |
| CONNECTED | 有 | 下落光柱 |
| CONNECTED | 无，且 1.2 s 模式文字未过期 | `AUTO` / `PRACTICE` |
| CONNECTED | 无 | 全黑（`__clear_pixels()` + 刷新，主动熄屏） |

---

## 10. 曲库与自动演奏（`piano_song.c`）

```c
typedef struct { int16_t note; uint16_t duration_ms; } piano_song_note_t;   // note == 0 表示休止
typedef struct { const char *name; uint16_t gap_ms; uint16_t count;
                 const piano_song_note_t *notes; } piano_song_t;
```

- 对外只有两个接口：`piano_song_total()`、`piano_song_get(index)`；
- 当前 5 首：Twinkle Twinkle Little Star（gap 1600 ms）、Jingle Bells（1400 ms）、Xiao Mao Lü（1400 ms）、Shu Ya Zi（1400 ms）、Diu Shou Juan（1500 ms）；
- `gap_ms` 是**两首之间的间隔**，只在切曲时使用；音符间隔取自每个音符自己的 `duration_ms`；
- 音符按公开简谱整理为单声部旋律，无伴奏、无装饰音，时值做了近似量化——这是刻意的取舍：屏幕只有 32 列，多声部会导致光柱重叠、可读性下降。

新增曲目：在 `piano_song.c` 里加一个 `static const piano_song_note_t` 数组，再挂进 `s_songs[]` 表即可，应用层无需改动（随机选曲按表长度自动适配）。

---

## 11. 健壮性处理清单

| 问题 | 处理方式 | 位置 |
| --- | --- | --- |
| `millis()` 回绕导致超时误判 | 一律 `(uint32_t)(now - last) >= TIMEOUT` 无符号差值；比较未来时刻用 `(int32_t)(now - at) >= 0` | 全局 |
| 模式切换挂音 | 切换前补发 Note Off | `__set_mode_internal()` |
| 断连挂音 | 断开事件里清发送队列 + 应用侧切回 PRACTICE | `__ble_midi_gap_cb()`、主循环 |
| 连接失败（地址字节序差异） | 三段式重试（reverse → swap → 放弃） | `__ble_midi_connect_target()` |
| GATT 布局差异 | 特征只匹配到 1 个时直接采用 | `TKL_BLE_GATT_EVT_CHAR_DISCOVERY` |
| 扫描停不下来 | `__ble_midi_scan_stop_wait()` 带超时 + settle | `__ble_midi_scan_start()` |
| 广播分片（名字/UUID 分在 SCAN_RSP） | 对端缓存按地址合并 ADV_IND 与 SCAN_RSP | `ble_midi_profile_ad_store()` |
| 发送阻塞渲染 | 环形队列 + 队列满即失败 + 批量排空 | `ble_midi_send_note()` / `__ble_midi_tx_drain()` |
| 屏上文字超宽 | 首尾保留 + `*` 省略 | `__fit_display_text()` |
| 自动演奏过亮 | 满列时降基准亮度到 0.03 | `__render_notes()` |
| 长时间只靠日志 | 每 50 包统计一次，避免日志淹没 | `__ble_midi_gap_cb()` |

---

## 12. 配置与构建集成

- `Kconfig` 提供 `ENABLE_PIANO_LUX_BLE_MIDI` 与 `ENABLE_PIANO_BLE_ONLY_MODE`；`src/ble_midi_common.c`、`ble_midi_in.c` 等用 `#if defined(ENABLE_PIANO_LUX_BLE_MIDI) && (ENABLE_PIANO_LUX_BLE_MIDI == 1)` 做编译期开关，关掉时提供 `OPRT_NOT_SUPPORTED` 空实现，保证工程仍能构建；
- `CMakeLists.txt` 用 `file(GLOB APP_SRCS CONFIGURE_DEPENDS ${APP_PATH}/src/*.c)` 采集源文件——**新增 .c 必须让 GLOB 重新展开**，这是早期用 `aux_source_directory` 时常踩的坑（见 `docs/DEBUG_NOTES.md`）；
- `components/libble_midi` 作为独立组件被 `target_link_libraries` 引入，内部自带 `CMakeLists.txt`；
- `ble_midi_stack.c` 通过弱符号 `tuya_app_ble_gatt_extend()` 把本地 MIDI GATT 服务挂进 Tuya BLE 协议栈——该钩子只在非 `BLE_ONLY_MODE` 下才有意义，纯蓝牙模式下直接不注册，避免与 Central 流程互相干扰。

---

## 13. 扩展点

想改行为，按下面的入口找：

| 需求 | 改动位置 |
| --- | --- |
| 换音域 / 键数 | `PIANO_LOW_NOTE`、`PIANO_HIGH_NOTE`、`s_white_x[]` |
| 改拖尾长度 / 速度 | `PRACTICE_TRAIL_MS`、`TRAIL_TAIL_LEN`、`PRACTICE_MAX_TRAILS` |
| 改自动演奏节奏 | `AUTO_NOTE_INTERVAL_MS`、`AUTO_NOTE_VELOCITY`、各曲目 `duration_ms` |
| 改空闲恢复时间 | `PRACTICE_IDLE_RESUME_MS` |
| 改亮度策略 | `NOTE_BRIGHTNESS_5`、`PERFORM_BRIGHTNESS_MAX`、`NOTE_BRIGHTNESS_FULL_3`、`__velocity_gain()` |
| 加曲目 | `piano_song.c` 的 `s_songs[]` |
| 换字体 / 排版 | `FIXED_TEXT_Y`、`FIXED_TEXT_BORDER_*`、`s_rainbow_palette[]`、`__draw_*` |
| 支持多键盘 / 多连接 | `ble_midi_in.c` 的连接句柄管理（当前为单连接设计） |
| 支持 CC / 弯音 | `ble_midi_message.c` 增加消息分支并在 `ble_midi_parser.c` 暴露事件 |

---

## 14. 已知限制

- **单连接**：`s_conn_handle` / `s_midi_char_handle` 各只有一个，天然不支持同时接两台琴。
- **仅 Note 语义**：`ble_midi_message` 只把 Note On/Off 转成事件，其他消息被消费掉但不产生可视化。
- **单声部曲库**：见第 10 节。
- **播放进度不持久化**：断连后不会记住"上次播到哪首哪个音"，重连一律从头随机。
- **实测覆盖有限**：编译通过、逻辑自洽不等于功能验证完成，实际连接成功率、发声延迟、长时间稳定性需按 `docs/DEBUG_NOTES.md` 的清单实机确认。
