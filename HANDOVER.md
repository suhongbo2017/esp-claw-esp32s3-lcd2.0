# ESP-Claw 显示终端定制：开发与交接文档

本文档记录本仓库在 **esp-claw + ESP32-S3 (N16R8)** 上完成的一整套定制：
翻页钟 System UI、农历、AHT25 温湿度、多主题与按钮切换，以及在 Windows 上的完整编译烧录流程。

> 上游仓库：<https://github.com/espressif/esp-claw>
> 上游基线：`master` @ `50072775`；本机定制：`b5635e58` + 后续 UI/网络提示修复（见 `git log`）
> 完整开发时间线与历史 BUG 根因见 [`DEVLOG.md`](DEVLOG.md)
> 仓库已按单设备精简：只保留 `esp32_S3_DevKitC_1_N32R16V_breadboard` 一块板卡，docs 仅保留 `docs/public/flasher/`，固件关闭 BLE/音频/摄像头/外部 IM/MQTT；app 固件约 2.78 MB。

---

## 1. 硬件接线

开发板：ESP32-S3-DevKitC-1（实际芯片 **N16R8**：16 MB Flash + 8 MB Octal PSRAM，串口 `COM25`）

| 外设 | 型号 | 接线 | 状态 |
|---|---|---|---|
| LCD | ST7789 SPI 320×240 | SCL=GPIO4, SDA(MOSI)=GPIO5, RESET=GPIO6, DC/A0=GPIO7, CS=GPIO15 | ✅ 正常 |
| 背光 | LED 背光 | BL → GPIO16（PWM 可调光，开机 70%） | ✅ 正常 |
| 温湿度 | AHT25（I2C, 0x38） | SDA=GPIO10, SCL=GPIO11（I2C port 1） | ✅ 正常 |
| 人体感应 | HC-SR501 PIR | OUT=GPIO8（曾接入，UI 已移除，见 §8） | ⏸ 暂停使用 |
| RGB 灯带 | WS2812 ×9 | DIN=GPIO9（3×3 排列） | ❌ 灯珠被过压烧毁，待更换 |
| 板载 RGB | WS2812 | GPIO48（DevKitC-1 板载） | ✅ 可用 |
| 主题按钮 | 轻触按键 | GPIO ↔ 按键 ↔ GND（内部上拉，按下低电平） | ⏳ 待接线，代码已就绪 |

**供电注意（本项目踩过的坑）**

1. 外接设备与 ESP32 **必须共地**（GND ↔ GND），否则数据线电平无参考。
2. 3.7 V 电池 + 升压模块给 WS2812 供电会因带载不足崩溃（9 颗全白约 540 mA），PIR 也会被纹波干扰产生周期性假触发 → 换充电宝/充电头输出，或在传感器 VCC-GND 并 100 µF 电容。
3. **接任何外设前先用万用表实测电压与极性**。WS2812 灯带即因未知电压电源整条损坏。
4. 若必须用 PWM 背光：确认 BL 为高电平点亮，配置里不要开 `output_invert`。

---

## 2. 编译与烧录（Windows + ESP-IDF v6.0.2）

环境：`C:\esp-idf-6.0.2`，Python env `idf6.0_py3.11_env`。

> 本机依赖：需设置 `IDF_TOOLS_PATH=C:\Users\Administrator\.espressif`；venv 的 `Scripts` 目录缺少 `python3.dll` 时 psutil 加载失败（补齐该 DLL 即可）。系统级 `IDF_COMPONENT_STORAGE_URL=file:///G:/Espressif/registry;default` 已失效，命令行构建时需覆盖为 `https://components-file.espressif.com/`。
>
> 2026-12-03 备注：若 `dependencies.lock` 与 `lua_module_camera` 的可选依赖 `espressif/esp_video` 不一致，`idf.py reconfigure` 会重新求解并在 Kconfig 重试阶段失败；先执行 `idf.py update-dependencies`（配合公共 registry/storage）再构建。`patch_rules_ninja.py` 已兼容 `ccache ${LAUNCHER}${CODE_CHECK}` 形式。

### 2.1 首次准备

```bat
:: 1) 板级配置生成所需的辅助包（只需一次）
pip install esp-bmgr-assist

:: 2) 生成板级代码
call C:\esp-idf-6.0.2\export.bat
cd /d D:\PI\esp-claw\application\edge_agent
idf.py bmgr -c ./boards -b esp32_S3_DevKitC_1_N32R16V_breadboard
```

> 从 git-bash 调用时 export.bat 会拒绝执行，需先清掉 MSYS 变量：
> `cmd //c "set MSYSTEM=&& cd /d C:\esp-idf-6.0.2 && call export.bat && idf.py build"`
> 另外控制台的 GBK 编码会让 `idf.py bmgr` 崩溃，需 `set PYTHONIOENCODING=utf-8`。

### 2.2 关键改动：Flash 容量 16 MB

板模板默认 32 MB，必须在 `application/edge_agent/components/gen_bmgr_codes/board_manager.defaults` 中覆盖
（**每次重跑 `idf.py bmgr` 都会重新生成，之后必须再次追加**）：

```
CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions_16MB.csv"
```

`tools/cmake/flash_partition_defaults.cmake` 只读取该文件里**第一条** FLASHSIZE 行，所以原有的 `CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y` 必须删除。

**16 MB 分区表（`partitions_16MB.csv`，已回收 OTA 备份槽）：**

| 分区 | 大小 | 说明 |
|---|---|---|
| ota_0（应用） | **6 M** | 固件约 2.65 MiB（2.78 MB），剩余 ~3.2 MiB 代码空间 |
| system（只读） | 2600 K | skills / apps / 系统字体，已用 2.33 MB |
| storage（可写） | **7500 K** | 运行时数据，已用约 1.3 MB |
| ~~ota_1~~ | —— | **已移除**：单 app 槽，`esp_ota_*` 不可用（本地 USB 烧录，无需 A/B 回滚）|

> 调整分区表时注意：`gen_esp32part.py` 会把 0x9000 的分区表偏移计入总量，
> 所以各分区之和 + 0xA000 必须 ≤ 16 MB，且实际可用上限约比 16 MB 少 90 KB。
> 报错信息形如 `Partitions tables occupies 16.1MB ... does not fit`。

### 2.3 关键改动：Windows 命令行过长

本工程单条编译命令（数百个 `-I`）超过 Windows 32767 字符上限，ccache 包装后必然失败：
`ninja: fatal: CreateProcess: The parameter is incorrect.`

`ninja` 不会自动使用响应文件，因此每次 `idf.py reconfigure` 之后都要修补 `build/CMakeFiles/rules.ninja`：

1. 删除 `ccache ` 前缀（`command = ccache ${LAUNCHER}${CODE_CHECK}...` → `command = ${LAUNCHER}${CODE_CHECK}...`）
2. 把超长的 `$DEFINES $INCLUDES $FLAGS` 移入响应文件：

```python
# 见下方脚本；对所有含 $DEFINES $INCLUDES $FLAGS 的 command 行
ln = ln.replace("$DEFINES $INCLUDES $FLAGS", "@$out.rsp")
out += [ln, "  rspfile = $out.rsp", "  rspfile_content = $DEFINES $INCLUDES $FLAGS"]
```

3. `touch build/CMakeFiles/rules.ninja build/build.ninja` 后直接 `ninja`（**不要**再跑 `idf.py build`，否则重新配置会覆盖补丁）

完整流程：

```bat
:: 配置（只在改了 CMakeLists / 新增源文件 / 改 sdkconfig 时需要）
idf.py reconfigure
:: 打补丁（脚本见 tools/device_scripts/README 或本文附录）
python tools\device_scripts\patch_rules_ninja.py
cd build && ninja
```

### 2.4 关键改动：内存与任务栈配置

在 `application/edge_agent/sdkconfig.defaults` 末尾追加了以下配置（重新生成 sdkconfig 后依然生效）：

```
# 不把代码/常量映射到 PSRAM：PSRAM 变成纯堆池，可用堆从 4.6 MB 提升到 7.0 MB
# CONFIG_SPIRAM_XIP_FROM_PSRAM is not set

# 任务栈只允许放在内部 RAM：任何写 Flash 的任务若栈在 PSRAM，
# Flash 操作期间会触发 assert(esp_task_stack_is_sane_cache_disabled) 并重启
# CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM is not set

# 管理页二维码控件（qr_view.c 依赖）
CONFIG_LV_USE_QRCODE=y
```

**为什么必须禁用 PSRAM 任务栈**：Flash 写/擦除期间 Cache 关闭，PSRAM 不可访问。
凡是会读写 FATFS/NVS 的任务（httpd、Lua 守护、配置保存）一旦使用 PSRAM 栈就会：
- HTTP 文件接口**请求挂死**（连接超时被重置）
- 或直接 `assert failed: spi_flash_disable_interrupts_caches_and_other_cpu` → **重启**

此外 `http_server_core.c` 中 httpd 任务的 `config.task_caps` 已强制为 `MALLOC_CAP_INTERNAL`（双保险）。

### 2.5 烧录

```bat
cd application\edge_agent\build
python C:\esp-idf-6.0.2\components\esptool_py\esptool\esptool.py -p COM25 -b 921600 ^
  --before default_reset --after hard-reset --chip esp32s3 write_flash ^
  --flash_mode dio --flash_freq 80m --flash_size 16MB ^
  0x0 bootloader/bootloader.bin 0x9000 partition_table/partition-table.bin ^
  0x10000 ota_data_initial.bin 0x20000 edge_agent.bin ^
  0x620000 system.bin 0x8aa000 storage.bin
```

- **分区偏移以 `application/edge_agent/build/flash_args` 为准**（上述偏移与 `partitions_16MB.csv` 一致：ota_0 0x20000/6M、system 0x620000/2600K、storage 0x8aa000/7500K）
- 只改应用层时可只烧 `0x20000 edge_agent.bin`，速度快很多
- **烧 `storage.bin` 会清空 DATA 分区**（`/fatfs`），之后必须重新上传 §3 的运行时文件与字体
- 硬复位（不重新烧录）：`esptool.py --chip esp32s3 -p COM25 run`

> COM25 实测（2026-12-03）：由 `31fdfcd1` 的干净构建烧录，含 `face4`、二维码、WiFi 图标状态、底部网络提示与字体 fallback；版本戳见启动日志 `ESP-Claw git version`。

### 2.6 网页烧录（USB / HTTPS）

设备管理页是 HTTP，浏览器不允许 Web Serial，因此烧录页由 GitHub Pages 单独以 HTTPS 提供：

- 地址：`https://suhongbo2017.github.io/esp-claw-esp32s3-lcd2.0/`
- 首次启用需在 GitHub 仓库 **Settings → Pages → Build and deployment → Source** 选择 **GitHub Actions**。
- `.github/workflows/build.yml` 在 `master` 推送或手动触发时：
  1. 构建 ESP32-S3 固件并上传 artifact；
  2. 下载 artifact 到 `application/edge_agent/build`；
  3. 执行 `python3 tools/web_flasher/package.py --build-dir application/edge_agent/build`；
  4. 上传 `docs/public/flasher` 并通过 `actions/deploy-pages` 发布。
- 本地手动打包仍可执行 `python tools/web_flasher/package.py`；镜像写入 `docs/public/flasher/firmware/`。
- **升级固件**：bootloader + 分区表 + ota_data + app + system，保留 DATA。
- **完整安装**：额外写 `storage.bin`，清空 DATA（适合新芯片/恢复出厂）。
- 管理页入口：`系统状态 → 固件烧录 → 打开网页烧录`，地址常量在 `frontend_source/src/constants/externalLinks.ts` 的 `FLASHER_PAGE_URL`（已指向上述 Pages 地址）。
- 网页烧录仍是 USB 线刷，只是通过浏览器 Web Serial 执行；需要桌面 Chrome/Edge 和 USB 数据线。

---

## 3. 设备运行时文件（DATA 分区 `/fatfs`）

| 路径 | 作用 | 写入方 |
|---|---|---|
| `static/ui_style.txt` | 主界面布局：`style1`..`style10`（经典翻页 / 极简大字 / 左大右栏 / 整块玻璃 / 模拟表盘 / 堆叠排版 / 复古 LCD / 点阵 LED / 磁贴仪表盘 / 橙黑分栏）；旧值 `flip1`/`flip2`/`face4` 仍兼容，其它值 = 经典大时钟 | 手动 / HTTP / 按钮 / 拨轮 |
| `static/ui_orientation.txt` | 屏幕方向：`180` = 旋转 180°（屏幕装反时使用）；文件不存在或 `0` = 正常方向 | 管理页 / 手动 |
| `static/ui_theme.txt` | 旧 flip 样式的主题序号 `0..4`（`style1` 固定使用琥珀主题 0） | 手写 |
| `static/ui_button.txt` | 时钟样式按钮 GPIO 号（本机为 `21`）；文件不存在 = 禁用按钮 | 手动 |
| `static/climate.txt` | `25.3,38.4`（温度, 湿度）由温湿度守护写入 | `climate_daemon.lua` |
| `static/pir_state.txt` | `0`/`1` 人体感应状态（UI 当前不再显示；**当前设备未部署**，见 §8） | `pir_daemon.lua` |
| `fonts/NotoSansSC-Regular-sub.ttf` | **粗体 UI 字体**（DATA 优先于 /system 同名文件） | 手动上传 |
| `router_rules/router_rules.json` | 路由规则，含开机自启脚本规则 | 手动 / `router --reload` |

HTTP 管理（设备在 STA 网络时）：

```bash
curl http://<IP>/api/files?path=/static            # 列目录
curl -X POST --data-binary @file "http://<IP>/api/files/upload?path=/static/file.txt"
curl -X POST -H "Content-Type: application/json" -d '{"path":"/fonts"}' http://<IP>/api/files/mkdir
```

管理页切换表盘：`系统状态 → 显示 → 表盘`，可选择 `style1`..`style10`（以及旧值）后点“应用”；写入 `static/ui_style.txt`，设备按钮/拨轮也会循环切换这 10 个样式。
管理页调整屏幕方向：`系统状态 → 显示 → 屏幕方向`，选择“旋转 180°（屏幕装反）”后点“应用”，设备重启生效（写入 `static/ui_orientation.txt`）。

串口 CLI（115200，8N1）：

```
lua --run --path /fatfs/static/climate_daemon.lua     # 前台运行（60s 超时上限）
lua --run-async --path /fatfs/static/pir_daemon.lua   # 后台常驻（timeout_ms=0）
lua --jobs                                            # 列出 Lua 后台任务
router --reload                                       # 重载路由规则
wifi --status                                         # 查看 IP / 连接状态
```

---

## 4. System UI 翻页钟架构

### 4.1 代码位置

| 文件 | 职责 |
|---|---|
| `components/common/system_ui/src/flip_clock.c` | 旧 `flip1`/`flip2` 布局、主题表、翻页动画、信息区刷新 |
| `components/common/system_ui/src/clock_styles.c` | `style1`..`style10` 10 个时钟样式：样式 1 复用翻页钟，其余为 LVGL 轻量布局（含七段 LCD、点阵 Canvas、模拟指针、橙黑分栏） |
| `components/common/system_ui/src/lunar_calc.c` | 公历→农历换算（1900–2100 数据表）+ 中文格式化（新增） |
| `components/common/system_ui/src/chat_view.c` | 对话视图：白底黑字气泡消息流 + 时间戳 + 按钮翻页（新增） |
| `components/common/system_ui/src/qr_view.c` | LAN 管理页二维码浮层：长按呼出、30 s 自动隐藏、STA IP/AP 回退（新增） |
| `components/common/system_ui/src/theme_button.c` | 硬件按钮：短按切 10 个时钟样式/对话翻页，长按 1 s 呼出二维码 |
| `components/claw_modules/claw_event_router/*` | 新增可选事件观察者钩子 `event_hook`（修改） |
| `components/common/system_ui/src/home_screen.c` | 主页创建；按 `ui_style.txt` 分流 `style1`..`style10`、旧 `flip1`/`flip2`/`face4` 与经典时钟 |
| `components/common/system_ui/src/system_ui.c` | UI 事件任务新增 `QR_SHOW`/`QR_HIDE`，网络状态携带 STA IP（修改） |
| `components/common/system_ui/src/font_assets.c` | 字体实例：默认 / 小号 / 中号 / 标题 / 70 px 时钟，以及对应 fallback |
| `components/common/system_ui/src/mem_monitor.c` | 每 60 s 打印内部 RAM/PSRAM 水位（新增） |
| `components/common/system_ui/include/system_ui.h` | 对外新增 `system_ui_theme_button_start()` / `system_ui_flip_next_theme()` / `system_ui_qr_show()`（修改） |
| `components/common/app_claw/app_claw.c` | UI 启动后拉起按钮与内存监控；注册路由钩子镜像对话；网络状态带 STA IP（修改） |

### 4.2 布局（320×240）

```
flip1（单行六卡）
  y  14.. 96   6 张卡片 42×80：HH : MM : SS（两组冒号点，水平居中）
  y 100..130   [ 年份 86 ][ 日期 80 ][ 星期 78 ][ WiFi图标 38 ]
  y 134..164   [ 农历 136 ][ 温度 86 ][ 湿度 66 ]
  y 172..234   网络提示区（小字）：已连 STA 显示 IP；未连接显示 AP 配网方式

flip2（大时分 + 小秒）
  HH:MM 卡片 50×76，秒卡 30×44 垂直居中，信息区相同

face4（大数字 HH:MM + 小秒）
  完全沿用经典钟的时间/日期布局与刷新定时器，仅在时钟行右侧补一个小号秒
  （`small_font`，右对齐，RTC 无效时显示 `--`），不新增布局档位
```

WiFi 图标：STA 已连接时为主题深色底 + 绿色图标；未连接时为深灰底 + 灰色图标并叠加斜杠。

### 4.3 翻页动画

每张卡片由「卡身 + 上半翻盖」组成：

1. 卡身 label 立刻更新为新数字
2. 翻盖显示**旧**数字的上半字形（label 高度=整卡高，被翻盖裁掉下半），高度从 `h/2` 用 `lv_anim` + `ease_in` 在 220 ms 内收缩到 0
3. 数字未变化则不触发动画

### 4.4 主题系统

`flip_clock.c` 内 `s_themes[]` 共 5 套：

| # | 名称 | 时钟卡 | 秒卡 |
|---|---|---|---|
| 0 | 琥珀（默认） | 黄 `#f7b32b` | 白 `#f2f2f0` |
| 1 | 冷霓虹 | 青绿 `#00d1b2` | 白 |
| 2 | 落日 | 橙 `#ff8c42` | 米白 |
| 3 | 单色红 | 红 `#ef4444` | 白 |
| 4 | 夜绿 | 深绿 `#0f7d4a` | 浅绿 |

设计规则（按需求确定）：
- 画布固定**纯黑**
- 每一组内容（年/月/日/星期/农历/温度/湿度/WiFi）都有**独立彩色背景块**
- 文字颜色**自动**按背景亮度取黑或白：`luma = 0.299R+0.587G+0.114B ≥ 140 → 黑字`（`flip_ink_for()`）

新增主题时只需在 `s_themes[]` 追加一项并增大 `FLIP_THEME_COUNT`。

### 4.5 对话视图（与 ESP-Claw 对话时接管屏幕）

**触发链路**

```
IM / 本地 WebChat 消息
   → claw_event_router_publish()
        → event_hook（app_claw_router_event_hook）
             ├─ 用户文本事件（event_type=message）→ system_ui_chat_add_user()
             └─ 最终回答（event_type=out_message）→ system_ui_chat_add_reply()
   → ... 既有路由/Agent 流程不变
```

- 钩子在 `claw_event_router_publish()` 入队前调用（非阻塞），一处即可覆盖 IM 入站与 Agent 出站。
- **只显示最终回答**；`stage / agent_stage`（思考过程）、`agent_accepted` 等事件被过滤。
- 回答事件的 `source_cap` 实际是 **`claw_core`**（老版本为 `agent`），两者都接受。

**界面**（`chat_view.c`，`lv_layer_top` 浮层，不破坏时钟状态）

| 元素 | 样式 |
|---|---|
| 画布 | 纯白 `#ffffff`，黑字 `#101014` |
| 标题栏 | `ESP-Claw`，底部 1px 分隔线，高 28 |
| 用户消息 | 浅灰气泡 `#f1f1f3`，右对齐，角色行 `你  HH:MM` |
| 回答 | 白底气泡 + 1px 黑色描边，左对齐，角色行 `ESP-Claw  HH:MM` |
| 底部状态 | 等待回答时显示蓝色「思考中…」 |
| 保留条数 | 最多 6 条，超出丢弃最旧的（内存有界） |
| 归位 | 新消息重置计时；30 s 无操作自动隐藏回到时钟 |

**按钮语义（同一个按钮，按上下文区分）**

| 当前界面 | 按下后 |
|---|---|
| 任意界面（长按 1 s） | 呼出 LAN 管理页二维码，30 s 无操作自动隐藏 |
| 时钟 | 切换到下一个时钟样式（`system_ui_clock_style_cycle(1)`） |
| 对话（未到底） | 向下翻一页（视口高 − 40 px，动画滚动），并重置 30 s 计时 |
| 对话（到底） | 关闭对话，回到时钟 |
| 二维码 | 关闭二维码，回到原界面 |

**已知限制**：串口 CLI 的 `ask` 命令直接调用 core，不发布 `out_message` 事件，因此 CLI 对话不会弹出该视图；IM 与网页端聊天正常。

**线程模型**：按钮/拨轮任务与路由钩子都不直接操作 LVGL，统一通过 `system_ui_post_work_event()`（`CHAT_USER` / `CHAT_REPLY` / `CHAT_PAGE` / `CHAT_PAGE_UP`）投递到 UI 事件任务；文本用堆内存传参，由 UI 任务释放。

### 4.6 按钮与拨轮

- 在 `/fatfs/static/ui_button.txt` 写入 GPIO 编号（本机为 `21`）后重启生效
- 接线：GPIO ↔ 按键 ↔ GND，内部上拉，20 ms 轮询 + 3 次采样去抖
- 短按 → `system_ui_clock_style_cycle(1)`：写 `ui_style.txt`（`style1`..`style10`）→ `system_ui_reload_home()` 立即重绘（无需重启）；对话界面则翻页/关闭
- 长按 1 s → `system_ui_qr_show()`：呼出管理页二维码；二维码可见时短按关闭
- 拨轮（增量编码器）：默认 A=`GPIO12`、B=`GPIO13`，公共端 GND；`/fatfs/static/ui_encoder.txt` 可写成 `A B [1]` 覆盖引脚，第三位 `1` 反向
  - 1 ms 采样正交状态机，4 个边沿 = 1 个机械档位
  - 时钟：上拨上一时钟样式、下拨下一时钟样式（10 个样式循环）
  - 对话：上拨向上翻页、下拨向下翻页；二维码界面忽略
  - 拨轮按压键与轻触按键并联到 `GPIO21`，沿用短按/长按语义

### 4.7 农历

- 数据表 `s_lunar_info[]`（1900–2100，来自 solarlunar 的 lunarInfo 编码）
- 编码：bit0-3 闰月，bit16 闰月大/小，bit15-4 各月大小
- 基准点：公历 1900-01-31 = 农历 1900-01-01；偏移量用**公历**天数累计
- 闰月处理使用 `leap_used` 标志，避免闰月槽位被重复消费
- 已用 2024/2025/2026 春节、2026-11-20（十月十二）、2025-10-06（八月十五）、2025 闰六月 验证

### 4.8 字体

- UI 字体路径 `fonts/NotoSansSC-Regular-sub.ttf`，解析时 **DATA 优先于 /system**
- 当前 DATA 里放的是 **Noto Sans SC Bold (700) 子集 + 60 个 LVGL 符号**（约 1.07 MB）
- 生成方式（需要 `pip install fonttools brotli`）：

```bash
python tools/font_subset/subset_font.py \
  --font <NotoSansSC-Bold.ttf> \
  --text <字符集.txt> \
  --symbol-font application/edge_agent/managed_components/lvgl__lvgl/scripts/built_in_font/FontAwesome5-Solid+Brands+Regular.woff \
  --symbol-text tools/font_subset/lvgl_symbols.txt \
  --output NotoSansSC-Bold-sym.ttf --drop-missing --verbose
```

- **字符集必须包含界面用到的所有字符**，例如 `°`、`廿`、`农历`、`星期`…，否则该字符会渲染成空白（本项目曾因缺 `°` 导致温度不显示、缺 `廿`/`浏` 导致农历与配网提示缺字）
- `tools/font_subset/character.txt` 已补入 `廿浏卅`
- 系统分区内新增 `fonts/NotoSansSC-fallback.ttf`（仅含 `廿浏卅°`，约 3.2 KB）：DATA 字体缺字时由 LVGL fallback 链补齐，无需重传整个 DATA 字体
- 字号实例：`font`（24 px 正文）、`clock_font`（短边 22%，翻页数字）、`small_font`（短边 8.5%，信息区 ≈20 px）

### 4.9 管理页二维码（`qr_view.c`）

- 入口：长按按钮 1 s；全屏浮层画在 `lv_layer_top`（320×240 放不下内嵌二维码）
- 内容：`http://<STA IP>/`；未连 STA 时回退 `192.168.4.1`，底部提示“先连热点再扫码”
- 二维码 120×120，标题“扫码打开管理页”，下方显示当前 IP
- 30 s 无操作自动隐藏；二维码可见时短按立即关闭；不改变时钟/对话状态

---

## 5. 设备端 Lua 脚本（`tools/device_scripts/`）

| 脚本 | 作用 | 部署路径 |
|---|---|---|
| `climate_daemon.lua` | AHT25 每 15 s 采样 → 写 `static/climate.txt`；I2C port 1，自动尝试 SDA/SCL 两种接线；连续失败 5 次自动重连总线 | `/fatfs/static/climate_daemon.lua` |
| `pir_daemon.lua` | PIR 常驻守护：1.5 s 去抖、板载 RGB 灯指示、写 `pir_state.txt`、有人亮状态页无人还屏（当前开机不再自启；**设备未部署**） | `/fatfs/static/pir_daemon.lua` |
| `pir_scope.lua` | 逻辑分析仪式滚动波形，用于观察 PIR 原始电平与假触发（调试工具；**设备未部署**） | `/fatfs/static/pir_scope.lua` |
| `router_rules.json` | 路由规则快照（含开机自启 `climate_daemon.lua`） | `/fatfs/router_rules/router_rules.json` |
| `serial_cmd.py` / `readserial.py` 等 | 主机侧串口辅助：发 CLI 命令、抓日志 | 主机 |

AHT25 数据解码（易错点）：

```lua
-- raw 7 字节：status + 6 数据
hum_raw  = b[2] * 4096 + b[3] * 16 + (b[4] // 16)   -- 20 bit
temp_raw = (b[4] % 16) * 65536 + b[5] * 256 + b[6]
humidity = hum_raw * 100 / 1048576
temp     = temp_raw * 200 / 1048576 - 50
```

> 曾因把湿度高位乘成 65536 导致数值恒为 600%+ 被判超范围而读失败。

开机自启规则（`router_rules.json`）：

```json
{
  "id": "startup_climate_daemon",
  "enabled": true,
  "match": { "source_cap": "app_claw", "event_type": "startup",
             "event_key": "boot_completed", "content_type": "trigger" },
  "actions": [ { "type": "run_script",
                 "input": { "path": "/fatfs/static/climate_daemon.lua", "async": true } } ]
}
```

`"async": true` 是关键：常驻脚本必须异步，否则阻塞路由动作。

---

## 6. 设计稿工具（`tools/ui_design/`）

用 Python + PIL 在 320×240 上 1:1 渲染配色/布局效果图，改配色前先出图确认，避免反复烧录：

- `ui_mockup.py`：早期三套布局方案（霓虹 / 渐变 / 卡片）
- `ui_mockup_flip.py`：翻页钟 D/E 两版布局
- `ui_palettes.py`：配色矩阵（G/H/I/J 四套）
- `ui_mockups/*.png`：输出图（放大 2 倍）

---

## 7. 内存账本与容量规划

### 7.1 实测水位（`cap call get_system_info {}` 或串口日志 `mem:`）

| 池子 | 总量 | 已用 | 剩余 | 最大连续块 |
|---|---|---|---|---|
| 内部 SRAM | 346 KB | ≈255 KB | **89 KB** | **31 KB**（碎片化，比总量更关键）|
| PSRAM | 7.97 MB | ≈1.95 MB | **6.1 MB** | 6.0 MB |
| Flash 代码（ota_0） | 6 MB | 3.79 MB | **2.5 MB** | —— |
| Flash 数据（storage） | 7.24 MB | 1.30 MB | **5.9 MB** | —— |

**内部 RAM 主要占用方**：任务栈（全部置内部后 90–120 KB）、WiFi/LWIP 缓冲 35–45 KB、
LCD DMA 暂存 32 KB、DMA 保留池 32 KB、系统静态 20–30 KB、堆碎片 ≈58 KB。

**PSRAM 主要占用方**：UI 粗体字体 1.15 MB（`font_assets.c` 显式 PSRAM）、LVGL 堆、
Lua VM、USB UVC 预分配、事件队列。

### 7.2 内存监控

`components/common/system_ui/src/mem_monitor.c`：每 60 s 打印一行

```
mem: internal free=178775 largest=106496 min=178775 psram=7004936 total=7151680
```

- `internal free` 内部 RAM 剩余；`largest` 最大连续块（TLS 握手需 ≥40 KB）；
- `min` 历史最低水位（判断是否出现过尖峰）；
- 低于 `internal < 50 KB` 或 `largest < 40 KB` 时自动降级为 `W` 级告警。

### 7.3 还能加多少功能

| 功能类型 | 内部 RAM | Flash 代码 | 结论 |
|---|---|---|---|
| UI 页面 / 主题 / 动画 | 1–3 KB | 5–20 KB | ✅ 10 个以上 |
| Lua 守护脚本 | 8–12 KB | 0 | ✅ 4–5 个 |
| 新传感器（I2C/GPIO/ADC） | 2–6 KB | 10–30 KB | ✅ 5–8 个 |
| 路由规则 / 定时任务 | <1 KB | 0 | ✅ 几十条 |
| MQTT 客户端 | 8–12 KB | 60–100 KB | ✅ 2–3 个 |
| 音频播放（I2S） | 20–35 KB（DMA 必须内部） | 120–200 KB | ⚠️ 1 个，需先腾内部 RAM |
| 摄像头 / 视频 | 10–20 KB | 150–300 KB | ⚠️ 可行（代码已够），大缓冲必须走 PSRAM |
| 语音唤醒（AFE） | 150–300 KB | 300 KB+ | ❌ 内部 RAM 不足 |

**结论**：内部 RAM 是唯一硬约束；约可再加 15–20 个轻量功能，或 2–3 个中型外设功能。

---

## 8. 已知问题与后续计划

| 项 | 状态 / 说明 |
|---|---|
| WS2812 9 颗灯带 | 被未知电压电源击穿，LED1 死、LED2 数据接收半残，待更换新灯珠后重做 3×3 彩虹流光 |
| PIR 假触发 | 5 V 由升压模块供电时存在纹波噪声（示波器可见周期脉冲）；软件 1.5 s 去抖已缓解，根治需换干净 5 V 或加 100 µF 电容。UI 已移除感应显示 |
| 音频 | 未接 I2S 器件，开机日志的 `audio_dac/audio_adc` 报错可忽略 |
| 底部空白区 | y≈172–234 已用于网络提示：已连接显示 IP，未连接显示 AP SSID 与 `192.168.4.1` 配网方式 |
| 硬件按钮（GPIO21） | 短按切时钟样式/对话翻页/关闭，长按 1 s 呼出管理页二维码；`ui_button.txt=21` 已配置；物理按键尚未焊接，仅用短接验证过样式切换，长按未实机验证 |
| 农历节气/节日 | 仅实现年月日，节气与节日未做 |
| 远程 OTA | **已放弃**：分区表移除了 ota_1，只有单 app 槽；升级请用 USB 烧录 |
| 内部 RAM 碎片化 | 89 KB 剩余但最大连续块仅 31 KB；加 DMA/TLS 密集型功能前先看 `mem:` 日志 |
| 会写 Flash 的任务 | 栈必须在内部 RAM（已全局禁用 PSRAM 任务栈），新增任务无需额外处理 |

---

## 9. 复现步骤（从零到当前状态）

1. clone 仓库，安装 ESP-IDF v6.0.2
2. `pip install esp-bmgr-assist fonttools brotli`
3. `idf.py bmgr -c ./boards -b esp32_S3_DevKitC_1_N32R16V_breadboard`
4. 在 `board_manager.defaults` 追加 16 MB flash + `partitions_16MB.csv`
   （分区表用仓库内的 `partitions_16MB.csv`：app 6M / system 2600K / storage 7500K，无 ota_1）
5. `idf.py reconfigure` → 打 `rules.ninja` 补丁（`tools/device_scripts/patch_rules_ninja.py`）
   → `cd build && ninja`
   `sdkconfig.defaults` 已包含 XIP 关闭与 PSRAM 任务栈禁用，无需额外操作
6. 烧录（§2.5）
7. 上传 §3 的运行时文件与粗体字体，`router --reload`
8. 重启，确认日志出现：
   - `system_ui: clock style 1 active`（或 `flip clock style from disk: 1`）
   - `system_ui: flip clock theme: 0`
   - `climate: found AHT at 0x38 on sda=10 scl=11`
   - `climate: 25.x C  xx.x %`

---

## 10. 附录：`rules.ninja` 补丁脚本

```python
# tools/device_scripts/patch_rules_ninja.py
p = r"D:\PI\esp-claw\application\edge_agent\build\CMakeFiles\rules.ninja"
s = open(p, encoding="utf-8").read()
s = s.replace("command = ccache ", "command = ")
out = []
for ln in s.split("\n"):
    if "$DEFINES $INCLUDES $FLAGS" in ln and "command = " in ln:
        ln = ln.replace("$DEFINES $INCLUDES $FLAGS", "@$out.rsp")
        out += [ln, "  rspfile = $out.rsp", "  rspfile_content = $DEFINES $INCLUDES $FLAGS"]
    else:
        out.append(ln)
open(p, "w", encoding="utf-8", newline="\n").write("\n".join(out))
```
