# 更新日志（CHANGELOG）

格式参考 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/)，版本号遵循语义化版本。

说明：本项目在 1.0.3 之前的迭代以内部功能推进为主，未逐版本打标签，因此不在下方虚构历史条目；1.0.x 之前的关键修复统一归入 1.0.3 的"修复"小节（这些修改确实存在于当前源码中）。

---

## [1.0.3]

### 变更

- **内置曲目改为随机播放**：每次切曲用 `__random_song_index(avoid)` 从曲库中随机挑一首，并避开当前正在播放的那首，避免连续重复。
- **曲库调整**：移除《生日快乐》，保留 Twinkle Twinkle Little Star、Jingle Bells、Xiao Mao Lü、Shu Ya Zi、Diu Shou Juan 共 5 首。
- **自动演奏亮度**：引入分档亮度——练习 0.05、自动演奏 0.10、自动演奏且 32 列全亮时降为 0.03，防止整屏刺眼。
- **拖尾配色**：每条拖尾在创建时取一次随机色相（0–359），渲染时按拖尾内像素距离做 `hue + dist*9` 偏移，形成彩虹渐变而非整条同色。
- **屏上文字**：新增按字符宽度测量（Picopixel 3×5）与超宽自适应省略（首 4 + 尾 4 + `*`），修复长设备名被硬截断的问题。
- **扫描列表 UI**：候选多于 4 个时按选中项滚动窗口并保持居中/贴边，选中行加红色框。
- **状态机**：新增 `PRACTICE` 与 `AUTO` 两种演奏模式与 20 秒空闲自动恢复机制；恢复时保留播放进度（`restart_auto=false`），仅 B 键与重连才从头开始。
- **启动节奏**：上电先跑 4 秒彩虹光点逐列扫屏自检，再等开机满 5 秒才启动 BLE 扫描。

### 修复

- **模式切换挂音**：在 `__set_mode_internal()` 切换前对正在发声的自动演奏音符补发 Note Off，修复"切换模式后琴长鸣"的问题。
- **时间回绕误判**：全部超时判断改为无符号差值 `(uint32_t)(now - last) >= TIMEOUT_ms`，避免毫秒计数器回绕导致定时器永不触发或立刻触发。
- **新增源文件不参与编译**：`CMakeLists.txt` 由 `aux_source_directory` 改为 `file(GLOB APP_SRCS CONFIGURE_DEPENDS ${APP_PATH}/src/*.c)`，修复新增 `.c` 后仍需手工清缓存才能编进来的问题。
- **`size_t` 未定义**：显式 `#include <stddef.h>`，修复部分工具链下编译报错。
- **版本号不一致**：明确版本号需同时修改 `app_default.config` 与 `config/TUYA_T5AI_PIXEL_AI_PIANO.config`；改版本后若 Kconfig 缓存残留，需清理后重编。
- **连接地址字节序**：新增三段式重试（`reverse` → 手工交换 6 字节 → 放弃），修复部分键盘因 BLE 地址字节序不一致而连接失败。
- **GATT 特征匹配过严**：当 MIDI 服务下只发现 1 个特征时直接采用，兼容 UUID 布局差异的琴。
- **CCCD 订阅失败**：改用 ATT Write Request 写 `{0x01,0x00}` 打开 Notify（部分琴不认 Write Without Response）。
- **扫描与配网广播冲突**：扫描前先 `netcfg_stop(NETCFG_TUYA_BLE)` 并停止 Tuya 广播，扫描启动/停止加超时与 settle 等待，修复扫描卡死在中间态的问题。

### 文档

- `docs/DEBUG_NOTES.md`：补充构建、挂音、时间回绕、灯效、曲库等调试记录。

---

## 开源整理（本次提交）

### 新增

- `README.md`：重写为面向使用者的项目说明（特性、硬件、结构、快速开始、按键表、音高映射、配置项、文档索引、已知限制）。
- `docs/ARCHITECTURE.md`：实现原理，覆盖模块划分、启动流程、线程模型、状态机、BLE Central 扫描/连接/发现/收发、`libble_midi` 协议层、渲染管线、曲库调度、健壮性清单与扩展点。
- `docs/BUILD_AND_FLASH.md`：环境准备、配置确认、构建、版本号变更、烧录参数、串口日志、现场排查与发布自检清单。
- `CHANGELOG.md`：本文件。
- `LICENSE`：Apache License 2.0 全文。
- `.gitignore`：忽略构建缓存、产物目录、编辑器与系统临时文件。

### 说明

- 文档中的技术描述均取自当前源码实现；对"尚未实机验证"的部分（连接成功率、发声延迟、长时间稳定性）已在 README 与调试记录中明确标注为待确认，不做功能承诺。
