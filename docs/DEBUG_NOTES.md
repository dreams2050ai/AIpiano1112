# 调试经验记录（1.0.0 → 1.0.3）

本文件记录开发过程中真实踩过的坑与处理方式，用于在重新构建或继续开发时少走弯路。

## 1. 确认工程位置

- 本工程必须位于 TuyaOpen SDK 的 `apps/tuya_t5_pixel/AIpiano1112` 目录下构建，
  使用该 SDK 根目录下的 `tos.py`。
- TuyaOpenIDE 生成的默认工程目录与 SDK 内的 `apps/` 工程不是同一份代码，
  在错误的工程里构建不会产出本项目的固件。动手前先确认当前工作目录。
- 工程目录不一定是 git 工作区，改动前先自行留档，避免覆盖原始 BLE MIDI 实现。

## 2. 构建环境

- 直接用 SDK 自带虚拟环境里的 Python 跑 `tos.py`，避免 PATH 中的 Python 版本不一致：

  ```bash
  python <TuyaOpen 根目录>/.venv/Scripts/python.exe <TuyaOpen 根目录>/tos.py build
  ```

- T5AI 首次构建会重编整个平台（数百个目标），耗时数分钟；
  中途看到大量平台层编译输出属于正常现象，不要误判为卡死。
- 构建成功标志：`BUILD SUCCESS` 且打印 `Target / Output / Platform / Chip / Board`。
- 版本号是否生效，检查构建缓存中生成的 `tuya_kconfig.h` 里的 `PROJECT_VERSION`。

## 3. 新增源文件必须能被 CMake 采集

- 原 `CMakeLists.txt` 使用 `aux_source_directory`，新增 `piano_song.c` 不会自动进入构建。
- 改为 `file(GLOB APP_SRCS CONFIGURE_DEPENDS ${APP_PATH}/src/*.c)` 后，
  新增文件会被重新配置并参与编译。
- 改动后没有生效时，先确认构建目录是否重新执行了 CMake 配置。

## 4. 常见编译错误

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `unknown type name 'size_t'` | 使用 `size_t` 未包含 `<stddef.h>` | 在新文件补 `#include <stddef.h>` |
| 新增文件里的符号链接不到 | CMake 未收集源文件 | 使用 `GLOB` 或显式加入 `target_sources` |
| 产物仍是旧版本号 | `CONFIG_PROJECT_VERSION` 未同步到 `config/*.config` | 两处一起改 |
| 改了版本号，构建命令仍打印旧的 `APP_VERSION` | 构建缓存中的 `using.config` 已存在，`init_using_config(force=False)` 不会刷新 | 删除缓存目录中的 `using.config`、`using.cmake` 与 `build_param.*` 后重编 |
| 文件名是新版本，串口却打印旧版本 | 缓存中的 `tuya_kconfig.h` 只在缺失时生成，内容仍是旧宏 | 删除该头文件后重新构建，确认 `PROJECT_VERSION` 已是新值 |

## 5. 模式切换必须处理挂音

- 自动演奏发送 Note On 后，若中途被手动按键打断而不发 Note Off，
  电子琴会一直响。`__set_mode()` 中先补发 `ble_midi_send_note(..., 0, false)`，
  再清空按键状态。
- 同理，断开连接前也要停演示并释放当前音符。

## 6. 时间比较要用无符号差值

- `tal_system_get_millisecond()` 是 32 位毫秒计数，会回绕。
- 统一写成 `(uint32_t)(now - last_ms) >= TIMEOUT_MS`，
  不要直接比较 `now >= deadline`。
- 20 秒空闲恢复即基于 `s_last_manual_ms` 的差值判断。

## 7. 20 秒空闲恢复的实现要点

- 进入 `PRACTICE` 时**不能**销毁 `s_auto_song` / `s_auto_note_index`，
  否则恢复只能从头播放。当前做法是暂停时保留播放进度。
- 恢复使用 `__set_mode_internal(APP_MODE_AUTO, false)`：
  `restart_auto=false` 表示从暂停处继续；B 键与重新连接仍走 `restart_auto=true` 从头播放。
- 只有 BLE 仍连接时才允许恢复，避免向空连接发送音符。
- 手动按键、A 键（主动停止）语义要区分：
  只有"按键触发的练习"才刷新空闲计时；A 键停止后保持停止，直到 B 键或重新连接。

## 8. 灯效映射

- 有效音域 C3(48)~C6(84)，超出范围吸附到首/末列，避免数组越界。
- 白键坐标表 `s_white_x[]` 共 22 个位置；黑键取相邻白键中点。
- 拖尾按毫秒进度计算下落行号，渲染在 16 ms 周期内完成，
  不要在其中做阻塞等待，否则 BLE 事件会延迟。

## 9. BLE MIDI 侧注意事项

- 保持原有 `ble_midi_in.c` / `components/libble_midi` 不动，
  仅通过 `ble_midi_send_note()`、`ble_midi_is_connected()` 等接口接入功能，
  避免破坏已验证的扫描/连接流程。
- 自动演奏只允许在 `ble_midi_is_connected() == TRUE` 时推进。
- 日志用 `PR_NOTICE` 打模式切换与曲目切换，方便串口定位问题。

## 10. 构建产物与版本区分

- 构建输出目录是累积的：新版本的产物目录里可能同时残留历史版本的文件。
- 交付或发布时按文件名中的版本号取文件，不要按"看起来最新"取；
  需要干净产物时，先清理旧的构建输出（`tos.py clean` 或手工删除输出目录）再重新构建。
- 发布用的版本号以两处 `CONFIG_PROJECT_VERSION` 为准，串口日志中的 `App version` 用于交叉验证。

## 11. 尚未验证的部分

- 编译通过不等于功能通过：BLE 连接成功率、电子琴实际发声、
  灯效观感、20 秒恢复时序都需要上机确认。
- 长时间运行（数小时循环播放）与多台设备切换场景仍需实测。

## 12. 曲库与随机播放（1.0.3）

- 曲目表从"顺序播放"改为随机：`__random_song_index(avoid)` 用
  `tal_system_get_random(total)` 取下标，并与上一首比较，总数大于 1 时顺延一位，
  保证不会连续重复同一首。
- 连接后、按 B 键、断开重连都会重新随机选曲；20 秒空闲恢复仍从暂停处继续，
  不重新随机，避免"刚恢复就换歌"。
- 新增《小毛驴》《数鸭子》《丢手绢》，删除《生日快乐》。
  音符按公开简谱整理为单声部旋律，时长按 2/4、4/4 拍做了近似量化，
  只保留主旋律，不含伴奏与装饰音。
- 灯效颜色：每条拖尾在创建时取一次随机色相（0–359），渲染时再按行做
  色相偏移形成彩虹渐变；不再按音高/力度推导颜色。
- 随机数接口是 `tal_system_get_random(uint32_t range)`，返回 `0..range-1`；
  使用前仍需检查返回值边界，避免异常值直接做数组下标。
