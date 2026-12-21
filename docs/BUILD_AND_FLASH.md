# 构建与烧录（BUILD_AND_FLASH）

本文覆盖从零到"设备跑起来"的完整步骤：环境准备 → 配置确认 → 构建 → 烧录 → 串口日志 → 常见问题。

---

## 1. 环境准备

| 依赖 | 说明 |
| --- | --- |
| TuyaOpen SDK | 本工程位于 `apps/tuya_t5_pixel/AIpiano1112`，依赖 SDK 的 `tos.py`、板级支持 `TUYA_T5AI_PIXEL` 与 T5AI 工具链 |
| Python | 建议直接使用 SDK 自带虚拟环境里的解释器（如 SDK 根目录下 `.venv` 中的 python），避免系统里多个 Python 版本互相干扰 |
| 串口驱动 | 开发板 USB 转串口驱动，能在设备管理器里看到 COM 口 |

首次使用可先执行一次 SDK 准备命令（工具链、依赖、board 配置拉取）：

```bash
python <TuyaOpen 根目录>/tos.py prepare
```

> 说明：工程构建本身不需要联网，但首次准备工具链需要。

---

## 2. 确认配置

工程当前使用的配置是"纯蓝牙模式"：

| 配置项 | 值 | 含义 |
| --- | --- | --- |
| `CONFIG_ENABLE_PIANO_LUX_BLE_MIDI` | `y` | 启用 BLE MIDI Central，`select ENABLE_BLUETOOTH` |
| `CONFIG_ENABLE_PIANO_BLE_ONLY_MODE` | `y` | 纯蓝牙：不开 Wi-Fi / AI / 云端 UI |
| `CONFIG_ENABLE_WIFI` | **未设置** | 与上一条配套，避免 Wi-Fi 初始化抢占启动时间 |
| `CONFIG_PROJECT_VERSION` | `1.0.3` | 工程版本，构建产物与日志中都会打印 |

`config/TUYA_T5AI_PIXEL_AI_PIANO.config` 是已保存的配置快照；`app_default.config` 是工程默认值。若要通过菜单改配置：

```bash
python <TuyaOpen 根目录>/tos.py config
```

（`config` 的具体子命令以 `tos.py` 帮助为准；改完后请把关键项同步回上面两个文件，保证配置快照与代码一致。）

---

## 3. 构建

在工程目录下执行：

```bash
cd apps/tuya_t5_pixel/AIpiano1112
python <TuyaOpen 根目录>/tos.py build
```

判断成功的标准（不要只看有没有报错）：

1. 末尾打印 **`BUILD SUCCESS`**；
2. 紧跟着打印 `Target` / `Output` / `Platform` / `Chip` / `Board` 五项信息，其中 `Board` 应为 `TUYA_T5AI_PIXEL`；
3. 产物路径由 `tos.py` 打印，随 SDK 版本与 Target 不同而不同，**以命令行输出为准**，不要手工猜路径。

清理构建缓存：

```bash
python <TuyaOpen 根目录>/tos.py clean
```

---

## 4. 修改版本号（易错点）

版本号有**两处**，改一处会出现"固件版本和工程版本不一致"：

1. `app_default.config` → `CONFIG_PROJECT_VERSION="x.y.z"`
2. `config/TUYA_T5AI_PIXEL_AI_PIANO.config` → `CONFIG_PROJECT_VERSION="x.y.z"`

改完后**建议手动清缓存再编**，否则旧的 Kconfig 缓存可能让新版本号不生效：

```
删除构建缓存中的 using.config 与生成的 tuya_kconfig.h，然后重新 build
```

（实际路径位于 SDK 的构建缓存目录下，以本机 `tos.py` 的输出目录为准。）

代码里也同步更新文件头注释中的 `@version`，保持源码、配置、固件三者一致。

---

## 5. 烧录

```bash
python <TuyaOpen 根目录>/tos.py flash -p COM5
```

参数：

| 参数 | 说明 |
| --- | --- |
| `-p, --port` | 串口名，如 `COM5` / `/dev/ttyACM0` |
| `-b, --baud` | 烧录波特率；默认值由平台配置决定，连接不稳定时可显式指定更低值 |
| `-d, --debug` | 打开 `tos.py` 自身的调试输出，排查烧录流程问题时使用 |

烧录要点：

- 烧录前先停掉串口监视器（`monitor`），否则端口会被占用；
- 若一直等不到握手，按住开发板复位键再点烧录，或检查 BOOT 模式跳线；
- 同一台机器插多块板时，务必用 `-p` 明确端口，避免烧错设备。

---

## 6. 串口日志

```bash
python <TuyaOpen 根目录>/tos.py monitor -p COM5
```

参数：

| 参数 | 说明 |
| --- | --- |
| `-p, --port` | 串口名 |
| `-b, --baud` | 日志波特率（默认与固件配置一致，通常无需修改） |
| `-l, --log` | 同时把日志落盘到文件，便于事后回溯 |

正常启动应看到（节选）：

```
==========================================
AIpiano1112 Pixel Piano
Project name:  AIpiano1112
App version:   1.0.3
Platform board:TUYA_T5AI_PIXEL
==========================================
OK button initialized
A button initialized
B button initialized
[PIANO] BLE scan start (active legacy MIDI UUID filter)
[PIANO] BLE MIDI device: <设备名> rssi=-5x
```

连接成功时应看到：

```
[PIANO] BLE MIDI ready: <设备名> (CCCD=0x.... char=0x.... notify on)
[PIANO] BLE MIDI connected: auto demo started
```

---

## 7. 运行期现场排查

| 现象 | 先看什么 | 常见原因 |
| --- | --- | --- |
| 屏上停在 `BLE scan` | 日志有没有 `BLE MIDI device` | 琴没进入可被连接状态 / 距离太远 / 不是 BLE MIDI 琴 |
| 连上了但屏没反应 | 日志里 `first notify` 那行 | 对端未下发 Notify，或发的不是 BLE-MIDI 格式（首字节应为 `0x80` 系列） |
| 反复 `Retry` | 日志 `connect failed: status=0x..` 与重试顺序 | 地址字节序不匹配（程序会自动重试两次）、对端已连别的中心 |
| 自动演奏有长鸣 | — | 琴不支持 Note Off 只认 velocity 0，或链路在发 Note Off 前断开 |
| 只显示一个设备名，看不到列表 | 候选数量 | 只有一个候选时按设计走单行文字，不做列表 |
| 快捷键无反应 | 按键初始化日志 | 板级按键名与 `BUTTON_NAME*` 不一致 |

更多构建期与运行期细节见 [DEBUG_NOTES.md](DEBUG_NOTES.md)。

---

## 8. 发布前自检清单

- [ ] `tos.py build` 输出 `BUILD SUCCESS`，`Board` 正确
- [ ] 两处 `CONFIG_PROJECT_VERSION` 一致，且与源码头注释同步
- [ ] 设备名、版本号在串口日志中正确
- [ ] 冷启动 4 s 自检光效正常，5 s 后进入扫描
- [ ] 扫描能发现目标琴，OK 能连上，CCCD 订阅成功
- [ ] 手动弹奏有光柱下落，停手 20 s 后自动演奏恢复且不从头开始
- [ ] A / B / OK 长短按行为与 README 表格一致
- [ ] 主动断开后自动重扫，重连不挂音
- [ ] 连续运行 30 分钟无死机、无累积掉帧
