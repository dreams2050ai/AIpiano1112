# AIpiano1112 · 像素屏 BLE MIDI 钢琴伴侣

[English](README.md) | **简体中文**

把一块 32×32 像素屏变成电子琴的"可视化副屏"：你弹琴，屏上落下彩虹光柱；你不弹，它就反过来驱动电子琴，把内置简谱一首首弹给你听。

- **目标平台**：TuyaOpen / T5AI（BK7258），开发板 `TUYA_T5AI_PIXEL`
- **无线角色**：BLE MIDI **Central**（主动扫描、连接电子琴）
- **运行形态**：纯蓝牙，不依赖 Wi-Fi / 云端 / App
- **当前版本**：1.0.3

---

## 目录

- [功能特性](#功能特性)
- [硬件与依赖](#硬件与依赖)
- [仓库结构](#仓库结构)
- [快速开始](#快速开始)
- [按键与交互](#按键与交互)
- [显示与音高映射](#显示与音高映射)
- [配置项](#配置项)
- [实现原理](#实现原理)
- [文档索引](#文档索引)
- [已知限制](#已知限制)
- [许可与致谢](#许可与致谢)

---

## 功能特性

1. **BLE MIDI 自动发现**
   主动扫描（active scan），同时按 128-bit MIDI 服务 UUID（`0x03B8`）与设备名关键词（Fingersonic / Keys / Piano / Keyboard / MIDI / GZUT / CASIO / YAMAHA / ROLAND / KORG）双通道筛选候选设备，最多缓存 12 个候选、32 个对端广播信息。

2. **三态应用闭环**
   `BOOT → SCANNING → CONNECTED`，连接成功后自动进入自动演奏；断开后自动回到扫描并重连。

3. **跟弹可视化**
   电子琴上报的 Note On/Off 被换算成屏幕列坐标，从第 31 行向第 0 行以 900 ms 为周期下落，带 4 像素拖尾与逐行色相偏移的彩虹渐变。

4. **兜底自动演奏**
   无人弹奏时，内置 5 首简谱曲目随机循环播放（不与上一首重复），通过 BLE MIDI 反向给电子琴发 Note On/Off。

5. **20 秒空闲自动恢复**
   手动弹奏会打断自动演奏；停手 20 秒后自动从**暂停处**继续，而不是从头重播（B 键与重连才从头开始）。

6. **挂音保护**
   模式切换、断开连接前先对正在发声的自动演奏音符补发 Note Off，避免电子琴长鸣。

7. **开机自检**
   上电后 4 秒，一个彩虹光点从屏幕底部升到顶部、再换到下一列，逐列扫过整屏（色相随列号与行号渐变），随后再等 1 秒启动 BLE 扫描。

8. **屏上文字系统**
   基于 Picopixel 3×5 字模的自绘文字：自动测量字宽、居中、超宽时按"首尾保留 + `*` 省略"收敛，配合滚动色板实现彩虹文字。

9. **独立 BLE-MIDI 协议库**
   `components/libble_midi/` 实现 BLE-MIDI 1.0 的 PDU 编解码与 MIDI 消息状态机，零依赖 `tkl_*` / `tal_*` / NimBLE，可单独复用。

---

## 硬件与依赖

| 项目 | 说明 |
| --- | --- |
| 主控 | T5AI（BK7258），TuyaOpen 平台 `TUYA_T5AI_PIXEL` |
| 显示 | 板载 32×32 像素矩阵，通过 `board_pixel_get_handle()` 获取句柄 |
| 按键 | OK / A / B 三键（`BUTTON_NAME` / `BUTTON_NAME_2` / `BUTTON_NAME_3`，由板级定义） |
| 蓝牙 | NimBLE，SERVER + CLIENT 双角色一次性启动 |
| 对端 | 支持 BLE MIDI（GATT 服务 `0x03B8`）的电子琴 / MIDI 键盘 |
| SDK | TuyaOpen（`tos.py` 构建、烧录、看日志） |

---

## 仓库结构

```
AIpiano1112/
├── src/
│   ├── tuya_main.c          # 入口：日志、板级注册、按键注册、启动主循环
│   ├── app_piano.c          # 应用状态机、像素渲染、练习/自动演奏、扫描列表 UI
│   ├── piano_song.c         # 内置简谱曲库（5 首）
│   ├── ble_midi_in.c        # BLE MIDI Central：扫描/连接/GATT 发现/收发队列
│   ├── ble_midi_stack.c     # NimBLE 一次性启动 + 本地 MIDI GATT 注册
│   └── ble_midi_common.c    # 应用层胶水：PDU 管道、事件分发、统计
├── include/                 # 上述模块头文件
├── components/
│   └── libble_midi/         # 独立 BLE-MIDI 1.0 编解码 / 解析库（零平台依赖）
├── config/                  # 已保存的工程配置快照
├── docs/
│   ├── ARCHITECTURE.md      # 实现原理（模块、状态机、渲染管线、时序）
│   ├── BUILD_AND_FLASH.md   # 构建、版本号、烧录、串口日志
│   └── DEBUG_NOTES.md       # 调试踩坑记录
├── app_default.config       # 工程默认配置（含版本号）
├── CMakeLists.txt
├── Kconfig
├── CHANGELOG.md
├── LICENSE                  # Apache-2.0
└── .gitignore
```

---

## 快速开始

前提：已安装 TuyaOpen SDK，且 `tos.py` 可用（建议使用 SDK 自带虚拟环境中的 Python 解释器，避免 PATH 中 Python 版本不一致）。

```bash
# 1. 进入工程目录（相对 SDK 根目录）
cd apps/tuya_t5_pixel/AIpiano1112

# 2. 构建
python <TuyaOpen 根目录>/tos.py build

# 3. 烧录（端口按实际串口填写）
python <TuyaOpen 根目录>/tos.py flash -p COM5

# 4. 看日志
python <TuyaOpen 根目录>/tos.py monitor -p COM5
```

构建成功标志：末尾打印 `BUILD SUCCESS`，并列出 `Target / Output / Platform / Chip / Board`。

版本号、烧录细节、缓存清理等完整说明见 [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md)。

v1.0.3 的预编译固件已放在 [Releases](../../releases) 页面，可直接下载烧录。

---

## 按键与交互

| 场景 | 操作 | 行为 |
| --- | --- | --- |
| 扫描中，候选设备 ≥ 2 个 | A | 选中项上移一个（循环） |
| 扫描中，候选设备 ≥ 2 个 | B | 选中项下移一个（循环） |
| 扫描中，候选设备 = 0 | OK 短按 | 重启扫描 |
| 扫描中，有候选设备 | OK 短按 | 连接当前选中设备 |
| 已连接 | A | 停止自动演奏，进入练习模式（`PRACTICE`） |
| 已连接 | B | 从头重新随机选曲，进入自动演奏（`AUTO`） |
| 已连接 | OK 短按 / 长按 2 秒 | 断开连接，回到扫描状态 |

按键参数：长按判定 2000 ms，长按重复周期 500 ms，消抖 50 ms，重复判定 2 次 / 500 ms。

---

## 显示与音高映射

- **音域**：MIDI `48`（C3）～ `84`（C6），共 37 个半音，正好覆盖 22 个白键 + 15 个黑键。
- **白键列坐标**：`s_white_x[22] = {0,1,3,4,6,7,9,10,12,13,15,16,17,19,20,22,23,25,26,28,29,31}`，与真实键盘的黑白键间距一致。
- **黑键列坐标**：取左右相邻白键列的中点；若两白键间距 ≤ 1 像素则退化为左侧白键列。
- **越界吸附**：低于 48 落到第 0 列，高于 84 落到第 31 列，保证不越界。
- **亮度**：
  - 练习 / 按键触发：基准 `0.05`；
  - 自动演奏：基准 `0.10`；
  - 自动演奏且当前点亮列数铺满 32 列时，降为 `0.03`（整屏降亮防刺眼）；
  - 单像素最低亮度钳位在 `0.004`。
- **配色**：每条拖尾在创建时取一次随机色相（`tal_system_get_random(360)`），渲染时按拖尾内像素距离 `dist` 做 `hue + dist*9` 的色相偏移，形成"头亮尾暗 + 逐格变色"的彩虹效果。

---

## 配置项

`Kconfig` 暴露两个开关：

| 配置项 | 默认 | 作用 |
| --- | --- | --- |
| `CONFIG_ENABLE_PIANO_LUX_BLE_MIDI` | `y` | 启用 BLE MIDI Central 能力，并 `select ENABLE_BLUETOOTH` |
| `CONFIG_ENABLE_PIANO_BLE_ONLY_MODE` | `y` | 纯蓝牙模式：不启用 Wi-Fi / AI / 云端 UI，BLE 协议栈只做 BLE |

`app_default.config` 中的关键项：

```
CONFIG_ENABLE_PIANO_LUX_BLE_MIDI=y
CONFIG_ENABLE_PIANO_BLE_ONLY_MODE=y
CONFIG_PROJECT_VERSION="1.0.3"
```

> 修改版本号时务必同时修改 `app_default.config` 与 `config/TUYA_T5AI_PIXEL_AI_PIANO.config` 两处的 `CONFIG_PROJECT_VERSION`，否则产物版本与实际固件不一致。

---

## 实现原理

整体是"一条主循环线程 + 一条 BLE 线程 + 硬件回调"的结构：

- **主线程**（`tuya_app_main`，栈 4 KB，`THREAD_PRIO_1`）跑 `user_main()`，最后进入 `app_piano_run()` 的无限循环，每 16 ms 渲染一帧。
- **BLE 线程**（`ble_midi_in.c`）负责扫描、连接、GATT 发现、发送队列排空，与主线程通过互斥锁保护的状态 + 环形发送队列交互。
- **回调侧**：GAP / GATT 回调在协议栈上下文里解析广播、把收到的 PDU 喂入 `libble_midi` 解析器，最终回调 `app_piano_note_event()` 产生一条拖尾。

模块分层、状态机、渲染管线、MIDI 收发与时间处理的完整拆解见 [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)。

---

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | 实现原理：模块职责、启动流程、状态机、渲染管线、BLE 连接时序、MIDI 编解码、扩展点 |
| [docs/BUILD_AND_FLASH.md](docs/BUILD_AND_FLASH.md) | 环境准备、构建、版本号变更、缓存清理、烧录与串口日志 |
| [docs/DEBUG_NOTES.md](docs/DEBUG_NOTES.md) | 实际调试中遇到的问题与处理方式（构建、挂音、时间回绕、灯效、曲库） |
| [CHANGELOG.md](CHANGELOG.md) | 版本变更记录 |

---

## 已知限制

- **单连接**：同一时刻只维护一条 BLE 链路，不做多键盘并发。
- **只处理 Note On/Off**：其他 MIDI 消息（CC、弯音轮、Program Change 等）不参与可视化与演奏。
- **单声部曲库**：内置曲目按公开简谱整理为单声部主旋律，不含伴奏与装饰音，时长做了近似量化。
- **自动演奏速度固定**：音符间隔取曲目自带 `duration_ms`，不受对端速度控制。
- **上机验证范围**：编译通过不等于功能通过，BLE 连接成功率、实际发声、灯效观感、长时间连续运行等仍需实机确认，详见调试记录。

---

## 许可与致谢

本项目以 **Apache License 2.0** 发布，详见 [LICENSE](LICENSE)。

- `components/libble_midi/` 为独立实现的 BLE-MIDI 1.0 编解码与解析库，遵循 MMA（MIDI Manufacturers Association）Bluetooth MIDI Specification 1.0，未包含任何第三方项目的代码。
- 产品形态（88 键映射思路、开局光效等）仅作设计参考，未引入外部工程源码。
- 内置曲目均按公开简谱自行整理为单声部旋律。
