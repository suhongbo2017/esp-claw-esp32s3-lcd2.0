# 开发流程记录（DEVLOG）

按时间顺序记录本次定制开发的全部改动，用于后期 BUG 回溯。
每条包含：**动机 → 改动 → 文件 → 验证 → 遗留/根因**。
架构与接线说明见 [`HANDOVER.md`](HANDOVER.md)。

- 开发日期：2026-11-19 ~ 2026-12-03
- 基线：`master` @ `50072775`
- 提交：`e16250ca`（初版）→ `210573e7` → `ff29570a` → `2e905efa` → `b5635e58`（+ 2026-12-03 修复）
- 目标板：ESP32-S3 DevKitC-1（实际 **N16R8**：16 MB Flash + 8 MB Octal PSRAM），串口 COM25
- 环境：ESP-IDF v6.0.2 (`C:\esp-idf-6.0.2`)，Windows

---

## 阶段 0 · 仓库与环境

### L1 仓库工作区为空（只有 .git）
- **现象**：`git log` 正常，但工作目录无文件，`git status` 显示 1412 个删除。
- **根因**：仓库含 `components/lua_modules/lua_module_ir/protocols/aux.electra.md`，`aux` 是 Windows 保留设备名，checkout 时 `invalid path` 中止，clone 的 checkout 阶段失败（对象库完整）。
- **处理**：`git config core.protectNTFS false` + 重新 clone（GitHub 直连失败 → 走 `ghfast.top` 镜像），`git read-tree`/`checkout-index` 修复索引。
- **影响**：仅本机文件系统，无代码影响。**注意**：该文件在 Windows 上始终无法落盘。

### L2 编译环境打通
- **改动**：`pip install esp-bmgr-assist`（`idf.py bmgr` 依赖）。
- **坑 1**：git-bash 调用 `export.bat` 被拒绝 → 先清空 MSYS 变量：
  `cmd //c "set MSYSTEM=&& cd /d C:\esp-idf-6.0.2 && call export.bat && ..."`
- **坑 2**：`idf.py bmgr` 在 GBK 控制台崩溃（`UnicodeEncodeError: gbk`）→ `set PYTHONIOENCODING=utf-8`。
- **验证**：`idf.py bmgr -c ./boards -b esp32_S3_DevKitC_1_N32R16V_breadboard` 成功生成板级代码。

### L3 ccache + 超长命令行导致编译失败（重要）
- **现象**：`ninja: fatal: CreateProcess: The parameter is incorrect.` 编译到 `main/app_fs.c` 失败。
- **根因**：本工程单条编译命令包含数百个 `-I`，超过 Windows 32767 字符上限；ccache 包装后无法启动子进程，且 ninja 不会自动使用响应文件。
- **处理**：`build/CMakeFiles/rules.ninja` 打补丁 —— 去掉 `ccache ` 前缀 + 把 `$DEFINES $INCLUDES $FLAGS` 移入 `@$out.rsp`。
- **脚本**：`tools/device_scripts/patch_rules_ninja.py`
- **注意**：**每次 `idf.py reconfigure` / `bmgr` 后补丁会丢失**，必须重新执行，然后 `cd build && ninja`（不要再用 `idf.py build`）。

### L4 Flash 容量改为 16 MB（实机是 N16R8，非 N32R16V）
- **动机**：板模板按 32 MB 生成，8 MB 分区表放不下固件；实机自检为 16 MB flash。
- **改动**：`components/gen_bmgr_codes/board_manager.defaults`（生成文件，未入库）追加：
  ```
  CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y
  CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions_16MB.csv"
  ```
  并**删除**原 `CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y`（`flash_partition_defaults.cmake` 只取第一条 FLASHSIZE 行）。
- **验证**：`sdkconfig` → `FLASHSIZE_16MB` + `partitions_16MB.csv`；启动日志 `SPI Flash Size : 16MB`，分区 `ota_0 5M / ota_1 5M / system 2600K / storage 3M`。
- **影响范围**：CJK 分区/OTA 行为；改板配置后必须重新确认。

### L5 首次烧录的一个坑：分区偏移写错
- **现象**：手动指定偏移烧 `system.bin`/`storage.bin` 时用了 `0x520000 / 0x7e0000`，而实际是双 OTA 表。
- **根因**：`ota_0` + `ota_1` 各 5 MB，`system` 在 `0xa20000`，`storage` 在 `0xcaa000`。
- **处理**：以 `build/flash_args` 为准重烧；数据写进了 ota_1 区域（无破坏性影响）。
- **教训**：**始终读 `build/flash_args`**，不要凭记忆写偏移。

---

## 阶段 1 · 屏幕（ST7789 320×240 SPI）

### L6 屏幕接线确认（无需改代码）
- 用户接线：SCL=GPIO4、SDA=GPIO5、RESET=GPIO6、DC/A0=GPIO7、CS=GPIO15、BL=3.3V。
- 复核板模板 `esp32_S3_DevKitC_1_N32R16V_breadboard` 完全一致（SPI3_HOST，`data0_io_num=5`、`sclk_io_num=4`、`cs=15`、`dc=7`、`reset=6`）。
- 验证：启动日志 `DEV_DISPLAY_LCD: Successfully initialized LCD display ... sub_type: spi`。

### L7 颜色反色错误（invert_color）
- **现象**：色条测试显示 ①青/蓝 ②紫 ③黄 —— 期望 ①红 ②绿 ③蓝。
- **根因**：ST7789 需要反色，但用户这块屏不需要；模板 `invert_color: true`。
- **改动**：`boards/.../board_devices.yaml` → `invert_color: false`；重跑 bmgr 重编重烧。
- **验证**：`display_color_bars.lua` 显示红/绿/蓝正确。

### L8 显示会话悬挂导致"画面卡死"
- **现象**：跑 60 s 长驻黑屏脚本后画面冻结，System UI 不恢复。
- **根因**：CLI `lua --run` 默认 `timeout_ms=60000`，脚本在 `delay` 中被强杀，未执行 `screen:close()`，display session 悬挂。
- **处理**：用「open→立即 close」脚本强制释放；长期方案是所有脚本用**短周期 + 明确 close**，或用 `--run-async`。
- **影响范围**：`display_service` 会话管理；后续所有 Lua 显示脚本都遵守该约束。

### L9 背光改 PWM 调光（GPIO16）
- **动机**：BL 直连 3.3V 满亮导致黑场发灰（LCD 漏光，硬件特性）。
- **改动**：
  - `board_peripherals.yaml`：`ledc_backlight` 去掉 `output_invert: true`（BL 高电平点亮），GPIO16、5 kHz、10 bit。
  - `board_devices.yaml`：新增 `lcd_brightness`（`type: ledc_ctrl`，`default_percent: 70`）。
- **验证**：`hwmap` 显示 `gpio:16 → ledc_backlight`（ref_count=2）；黑场明显变黑。
- **风险**：`dev_ledc_ctrl` 把 `default_percent` 直接映射为占空比，若换成低电平点亮的屏需恢复 invert。

---

## 阶段 2 · 人体感应（HC-SR501，GPIO8）

### L10 感应"不灵敏"与"恒 MOTION"
- **排查过程**：
  1. `pir_diag.lua` 60 s 恒 1 → `pir_diag3.lua` 逐秒打印 → 曾出现 8 s 高电平（说明硬件可用）。
  2. 恒 MOTION 的真因之一：**上一次被杀死的 Lua 任务仍占用 GPIO8**，重启才释放。
  3. 灵敏度电位器拧到头 + 延时电位器过长会造成"无反应/响应慢"；跳线需在 **H（可重复触发）**。
- **结论**：接线与电位器配置问题，非固件 bug。

### L11 共地问题（通用教训）
- **现象**：万用表测「传感器 VCC ↔ ESP32 GND」为 0 V，但「VCC ↔ 外接电源 GND」正常。
- **根因**：外接电源与 ESP32 **未共地**，GPIO 读到的是无参考电平。
- **规则**：任何外接供电的外设，**GND ↔ ESP32 GND 必须连通**（灯带、传感器、舵机…）。

### L12 5 V 供电选择
- 板载 5V/VIN 实测仅 2.6 V（不适合作电源输出）；SR501 板载 LDO 压降大，接 ESP32 3V3 会异常 → 保持外接 5 V。

### L13 周期性假触发（升压模块纹波）
- **现象**：60 s 静默测试出现 6 次 MOTION/CLEAR，间隔约 10 s，脉冲宽 >1.5 s。
- **根因**：3.7 V→5 V 升压模块轻载纹波，BISS0001 前端放大后误触发。
- **缓解**：`pir_daemon.lua` 1.5 s 持续确认去抖（`CONFIRM_SAMPLES = 6 × 250 ms`）。
- **根治（未执行）**：换干净 5 V 或传感器 VCC-GND 并 100 µF 电容。

### L14 PIR 常驻守护 + 开机自启
- **改动**：
  - `pir_daemon.lua`：250 ms 轮询 + 去抖；有人亮状态页、无人 12 s 后显示 CLEAR 4 s 再还屏；板载 RGB（GPIO48）指示；写 `static/pir_state.txt`。
  - 路由规则 `startup_pir_presence_daemon`：`boot_completed` → `run_script`（`async: true`）。
- **验证**：开机日志 `matched rule=startup_pir_presence_daemon` + `Queued Lua async job ... timeout_ms=0`。
- **后续**：该功能已从 UI 移除（见 L31），规则改为只启动气候守护。
- **部署状态（2026-12-03 核查）**：设备 `/fatfs/static` 未部署 `pir_daemon.lua` / `pir_scope.lua`，也无 `pir_state.txt`；脚本仅保留在 `tools/device_scripts/`。

### L15 逻辑分析仪式波形显示（调试工具）
- `pir_scope.lua`：整屏滚动波形（200 ms/列，约 64 s 窗口），绿=高、蓝=低、黄=边沿，底部显示高电平占比。
- **用途**：一眼区分"周期窄脉冲（噪声）"与"宽绿带（真人）"；也用于观察 PIR 电位器调整效果。
- **注意**：该脚本长期占用显示会话，属调试工具，不常驻。

---

## 阶段 3 · WS2812 灯带（GPIO9，3×3）

### L16 不亮 → 共地 + 供电带载
- **现象**：9 颗全灭。
- **排查**：`led_strip` 模块可用（`CONFIG_APP_CLAW_LUA_MODULE_LED_STRIP=y`）；补共地后单颗暗红可亮。
- **根因**：3.7 V→5 V 升压模块带载不足（9 颗全白 ≈ 540 mA），阶梯测试在"中红 → 全白"时崩溃。
- **处理**：换充电宝 5 V 后 4 段阶梯（0.5 mA → 540 mA）全部通过。

### L17 3×3 列映射标定
- **方法**：三组分别点亮红/绿/蓝，让用户回报实际颜色，反推索引映射。
- **结论**：物理第 n 颗 = 索引 n-1；列映射为 col1={0,5,6}、col2={1,4,7}、col3={2,3,8}（1 起编号 1,6,7 / 2,5,8 / 3,4,9）。

### L18 灯珠损坏（未修复）
- **现象**：只有第 2 颗定格绿色，改接 DIN 到第 2/3 颗均无响应。
- **根因**：曾使用**电压未知的电源**，过压击穿 LED1（链路断开）与 LED2（数据接收半残、永久锁存绿色）。
- **状态**：等更换新灯珠；接线时务必先实测 5.0 V，并在 DATA 串 330~470 Ω。

---

## 阶段 4 · System UI 改造（核心）

### L19 设计阶段：先出效果图再动手
- **产出**：`tools/ui_design/`（PIL 1:1 渲染 320×240）
  - `ui_mockup.py`：三套布局（霓虹/渐变/卡片）
  - `ui_mockup_flip.py`：翻页钟 D/E 两版
  - `ui_palettes.py`：G/H/I/J 四套配色
- **收益**：配色迭代不再需要反复编译烧录。

### L20 翻页钟初版（flip1 / flip2）
- **新增** `components/common/system_ui/src/flip_clock.c`：
  - 布局由 `/fatfs/static/ui_style.txt` 决定：`flip1`（单行六卡）、`flip2`（大时分 + 小秒卡），其它值回落经典时钟
  - 卡片 = 白底 + 铰链线 + 大号数字（tiny_ttf `clock_font`）
  - 信息区：年份/日期/星期/农历/温度/湿度/WiFi
- **修改** `home_screen.c`：`system_ui_create_home_tile_locked()` 内按 style 分流，经典时钟代码抽成 `system_ui_home_create_classic_clock_locked()`。
- **修改** `font_assets.c`：新增 `s_ui.small_font`（短边 8.5%，约 20 px）。
- **编译坑**：新源文件需 `idf.py reconfigure` 才能被 `SRC_DIRS` 收录（否则链接期 `undefined reference`）。
- **编译坑**：`char year[8]` + `%d` 触发 `-Werror=format-truncation`，扩到 16 字节。

### L21 翻页动画
- **实现**：每张卡拆成「卡身 label（新数字）+ 上半翻盖（旧数字）」，翻盖高度 `h/2 → 0`，`lv_anim` + `ease_in` + 220 ms。
- **细节**：翻盖内 label 高度设为**整卡高**，使裁切恰好是字形上半部分。
- **教训**：最初写成 28 px 字号 + 中文标签 → `measure_text failed: ESP_ERR_NOT_FOUND`，因为内置字体无中文字形、字号也必须落在 8..64。

### L22 配色迭代（3 轮）
1. **黑底霓虹**（绿/青）→ 用户觉得 OK 但要求"黑黄红白"
2. **黑黄红白**：白卡+黄秒卡+红边 + 红/黄信息块 → 用户评价"太丑"
3. **黑金极简**（I 方案）：纯黑 + 全白卡 + 琥珀点缀 → 接受
4. **最终重构**：用户提出规则「背景定死黑/白 + 文字反色；每组内容独立彩色背景」
   - 实现 `flip_ink_for(bg)`：`luma = 0.299R+0.587G+0.114B ≥ 140 → 黑字`，否则白字
   - 每组一张彩色块：时钟黄、秒白、年份蓝、日期红、星期青、农历紫、温度橙、湿度天蓝、WiFi 深灰

### L23 主题系统（5 套）+ 按钮切换
- **改动**：`flip_clock.c` 内 `s_themes[FLIP_THEME_COUNT]`；`/fatfs/static/ui_theme.txt` 选择；`flip_ink_for()` 自动决定文字色。
- **新增** `theme_button.c`：GPIO 轮询（20 ms × 3 次去抖），按下 → `system_ui_flip_next_theme()`（写 theme 文件 + `system_ui_reload_home()`）。
- **启用条件**：`/fatfs/static/ui_button.txt` 存在且含 GPIO 编号；否则任务不创建。
- **对外 API**：`system_ui.h` 增 `system_ui_theme_button_start()`、`system_ui_flip_next_theme()`；`app_claw.c` 在 UI 启动后调用。
- **坑**：`app_claw.c` 只 include 公开头，私有声明不够 → 必须在 `include/system_ui.h` 暴露。

### L24 农历接入与两次算法修复
- **新增** `lunar_calc.c`：1900–2100 `lunarInfo` 数据表（来自 solarlunar）+ 转换 + 中文格式化（正/二/…/腊 + 初一/廿一/三十）。
- **Bug 1**：初始偏移量把**农历年长**当公历年累计，导致偏移偏差 3~10 天（2024 春节算成正月初十）。
  → 改为纯**公历**天数累计（基准 1900-01-31）。
- **Bug 2**：闰月槽位被重复插入（2025 闰六月），闰月后所有月份全错（2025-10-06 算成闰六月十六）。
  → 引入 `leap_used` 标志，闰月槽位只消费一次。
- **验证集**：2024/2025/2026 春节、2026-11-20=十月十二、2025-10-06=八月十五、2025 闰六月初八。

### L25 字体加粗（DATA 分区替换）
- **做法**：DATA 分区字体优先于 `/system`，因此上传同名文件到 `/fatfs/fonts/NotoSansSC-Regular-sub.ttf` 即可全 UI 变粗。
- **生成**：`http(s)://cdn.jsdelivr.net/npm/@fontsource/noto-sans-sc@5.0.18/files/...-700-normal.woff2` → fontTools 转 TTF → 项目自带 `tools/font_subset/subset_font.py` 裁剪（含 `--symbol-font` FontAwesome5 woff 合并 60 个 LVGL 符号）。
- **坑**：首次子集只用了 `--text`，导致 `LV_SYMBOL_WIFI` 缺失 → 必须带 `--symbol-text tools/font_subset/lvgl_symbols.txt`。
- **坑**：字体缺 `°`（U+00B0）时温度符号显示空白 → 字符集必须补全界面用到的所有字符（含 `廿`）。

### L26 温湿度接入（AHT25）
- **新增** `tools/device_scripts/climate_daemon.lua`：I2C port 1（SDA=10/SCL=11，先扫 0x38，失败自动交换 SDA/SCL）；15 s 采样写 `static/climate.txt`。
- **UI**：`flip_clock.c` 每秒读该文件刷新两个色块。
- **Bug**：湿度解码错（`b2*65536` 应为 `b2*4096`），湿度算成 600%+ 被范围判断丢弃，表现为"读失败"。
- **坑**：板载 I2C 总线占用 port 0（GPIO2/3），必须用 port 1。

### L27 信息区排版（两轮）
1. 用户反馈"下方字体要加大三倍" → `small_font` 6% → 8.5%（≈20 px），信息块高度 24 → 30/32，重排两行。
2. 用户反馈"温湿度内容太挤 + `°` 不显示" → 温度块 66 → 86 px，湿度 64 → 66 px，农历 158 → 136 px；温度后缀 `25.0°C` → `25.0°`。

### L28 WiFi 改用图标
- `LV_SYMBOL_WIFI` 替换文本 `WIFI`（依赖 L25 的符号合并）。

### L29 修正时钟行对齐
- **现象**：分钟与秒之间没有冒号，整行偏右。
- **根因**：总宽公式漏算冒号槽位。
- **修复**：`HH : MM : SS` 两组冒号点；总宽 `6×42 + 4×间隙 + 2×冒号 = 296`，居中后左右边距各 12。

### L30 flip2（大卡版）与 flip1 统一
- **重构**：抽出 `flip_info_rows()` 共用信息区；两版仅卡片尺寸/秒卡位置不同（flip2：`52×76` + 秒卡 `30×44` 垂直居中）。
- **教训**：多次 `patch` 脚本叠加导致 `flip_clock.c` 出现重复定义，最终**整文件重写**才干净 —— 后续大改优先重写而非连续 patch。

### L31 移除人体感应显示，底部留空
- 删除 `flip_pir_strip()` 及其 tick 更新、`pir_state.txt` 读取；删除 `pir_daemon.lua` 的开机自启动作（规则改名 `startup_climate_daemon`，只留气候守护）。
- 底部 `y≈170..240` 约 70 px 空白保留给后续模块；主题表里 `pir_on_bg/pir_off_bg` 两色保留备用。

---

## 阶段 5 · 对话视图（与 ESP-Claw 对话时接管屏幕）

### L34 路由层新增事件观察者钩子
- **动机**：需要在不改各 IM 通道的前提下，拿到"用户消息"和"最终回答"两类事件。
- **改动**：`claw_event_router_config_t` 增加可选 `event_hook` / `event_hook_user_ctx`；在 `claw_event_router_publish()` 入队前调用（非阻塞）。
- **文件**：`components/claw_modules/claw_event_router/{include/claw_event_router.h,src/claw_event_router.c}`
- **验证**：开机日志 `hook: cap=app_claw type=startup started=1`。
- **注意**：配置结构体是 `s_runtime->config = *config` 整体拷贝，新增字段自动生效。

### L35 对话视图初版（单标签 + 30 s 归位）
- **改动**：新增 `system_ui/src/chat_view.c`（白底黑字，`lv_layer_top` 浮层），新增 UI 工作事件 `CHAT_BEGIN` / `CHAT_REPLY`，公开 `system_ui_chat_*` API。
- **app_claw**：注册 `app_claw_router_event_hook()` 分流两类事件。
- **踩坑**：第一版把钩子误插到 `cap_scheduler` 配置里（两处都有 `.publish_event`），需改为写入 `router_config`。
- **踩坑**：调试日志用 `ESP_LOGD` 默认不输出，误判"钩子未触发"，改用 `ESP_LOGI` 才定位到真正问题。

### L36 BUG：回答永远不显示
- **现象**：用户消息能触发「思考中」，但回答永远不来。
- **根因**：最终回答事件的 `source_cap` 是 **`claw_core`**，而匹配条件写的是 `agent`。
- **修复**：`source_cap ∈ {claw_core, agent}` 且 `event_type == out_message`；同时把 `claw_core` 加入"非用户消息"排除列表。
- **验证**：`hook: cap=claw_core type=out_message` → `chat view: reply 9 bytes`。

### L37 长文本溢出 → 自动滚动（提词器）
- **现象**：回答超过约 6 行时无法完整显示。
- **改动**：正文改为固定高度**视口容器 + 内部标签**；`lv_obj_update_layout()` 实测文本高度，溢出则以 22 px/s 线性上滚，归位计时按滚动时长动态延长（滚动时长 + 5 s）。
- **验证**：`chat view: scroll 288 px over 13090 ms`。

### L38 气泡消息流 + 时间戳 + 按钮翻页（最终形态）
- **改动**（重写 `chat_view.c`）：
  - 消息列表（flex 列布局），每条 = 角色行（`你` / `ESP-Claw` + `HH:MM`）+ 气泡
  - 用户气泡浅灰右对齐；回答气泡白底黑描边左对齐；最多保留 6 条，超出删最旧
  - 新消息自动滚到最新；30 s 无操作自动归位
- **按钮双语义**（`theme_button.c`）：对话可见 → `system_ui_chat_page_down()`（翻一页，到底则关闭）；否则 → `system_ui_flip_next_theme()`。
- **验证**：
  ```
  chat: user message queued
  chat: reply 154 bytes
  chat: closed by button        (按键到底关闭时)
  ```
- **遗留**：CLI `ask` 不发布 `out_message`，串口对话不弹视图（IM / 网页端正常）。

---

## 阶段 6 · 内存优化与稳定性（Flash/PSRAM 相关）

### L39 字库扩容踩坑：3 MB 的 storage 被写爆
- **动机**：LLM 回答里出现生僻字显示空白 → 把字体子集从 3663 字扩到 GB2312 全字集（6763 字，1.80 MB）。
- **现象**：上传后重启，`/api/files?path=/static` 返回的目录项全是乱码，`ui_style.txt` 读不到 → UI 回落到原版 System UI。
- **根因**：storage 分区只有 3 MB，1.8 MB 字体 + 既有文件触顶，FAT 目录区被写坏。
- **处理**：重烧 `storage.bin` 格式化，字体改用 **GB2312 一级字库（3755 字，1.15 MB）**，留出余量。
- **教训**：storage 小分区放大文件后必须回读校验；根本解法是扩容分区（见 L42）。

### L40 BUG：HTTP 文件接口全部挂死
- **现象**：`/api/files`、`/files/*` 请求 10 s 超时无响应；`/api/status` 正常；串口 `ls` 读同一分区正常。
- **排查**：handler 已注册、FAT 正常、httpd 任务存活 → 怀疑任务栈位置。
- **根因**：`http_server_core.c` 里 `config.task_caps` 会根据 PSRAM 可用性把 **httpd 任务栈放到 PSRAM**；
  FAT 访问触发 Flash 操作 → Cache 关闭 → PSRAM 栈不可访问 → 任务卡死，连接被重置。
- **修复**：强制 `config.task_caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT`（8 KB 内部 RAM 开销）。
- **验证**：`/api/files` 响应时间 0.13 s。

### L41 BUG：设备每 15 秒重启一次
- **现象**：用户反馈"时钟页面一直在重启"。
- **日志**：`assert failed: spi_flash_disable_interrupts_caches_and_other_cpu (esp_task_stack_is_sane_cache_disabled())` → `rst:0xc (RTC_SW_CPU_RST)`。
- **根因**：与 L40 同类 —— `CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM=y` 让任务栈可落 PSRAM；
  温湿度守护每 15 s 写 `climate.txt` → Flash 操作 → 断言失败。
- **修复（全局根治）**：`sdkconfig.defaults` 加 `# CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM is not set`，
  所有任务栈固定内部 RAM。
- **验证**：uptime 连续增长（117.9 s → 164.8 s 无中断），温湿度持续更新。

### L42 分区扩容（两轮）
- **第 1 轮**：`ota_0 5M / ota_1 4M / system 2600K / storage 4.95M` → storage +2 MB。
  - 坑：`gen_esp32part.py` 把 0x9000 的表偏移也算进总量，16.1 MB 报 `does not fit`，需留 ~90 KB。
- **第 2 轮（最终）**：按用户要求**回收 ota_1**（本地 USB 烧录用不上 OTA 回滚）：
  `ota_0 6M / system 2600K / storage 7500K`。
  - 代码余量 398 KB → **2.5 MB**
  - 数据余量 3.5 MB → **5.9 MB**
  - 代价：`esp_ota_*` 不可用（当前无代码依赖）

### L43 关闭 PSRAM XIP，释放 2.4 MB 堆
- **改动**：`sdkconfig.defaults` 加 `# CONFIG_SPIRAM_XIP_FROM_PSRAM is not set`。
- **效果**：PSRAM 可见总量 4.59 MB → **7.97 MB**，可用堆 4.6 MB → **7.0 MB**。
- **代价**：代码从 Flash 执行，性能略降（UI 无感知）。

### L44 内存监控模块
- **新增** `components/common/system_ui/src/mem_monitor.c`：每 60 s 打印
  `mem: internal free=.. largest=.. min=.. psram=.. total=..`，内部 RAM <50 KB 或最大连续块 <40 KB 时降级为告警。
- **实测**：禁用 PSRAM 任务栈后内部 RAM 剩 89 KB，但**最大连续块只有 31 KB**（碎片化），
  低于 40 KB 阈值 → 持续告警。经实测 LLM HTTPS 请求仍正常（mbedTLS 收发缓冲走 PSRAM）。

### L45 容量规划结论
- 内部 RAM 是唯一硬约束：≈可再加 15–20 个轻量功能，或 2–3 个中型外设功能，或 1 个音频功能。
- 语音唤醒（AFE 需 150–300 KB 内部 RAM）不可行。
- Flash 代码 2.5 MB 余量已不再是瓶颈。

---

## 阶段 7 · 管理页二维码与 face4（2026-11-28 ~ 11-30）

### L46 管理页二维码 + 按钮长按（`qr_view.c`）
- **动机**：设备没有输入设备，手机扫码即可打开内置 HTTP 管理页，无需先查 IP。
- **改动**：
  - 新增 `components/common/system_ui/src/qr_view.c`：`lv_layer_top` 全屏浮层，120×120 二维码，内容 `http://<STA IP>/`；未连 STA 回退 `192.168.4.1`；30 s 自动隐藏。
  - `theme_button.c`：按住 1 s 呼出二维码；二维码可见时短按关闭。
  - `system_ui.c`：新增 `QR_SHOW`/`QR_HIDE` 工作事件；网络状态事件携带 STA IP。
  - `sdkconfig.defaults`：新增 `CONFIG_LV_USE_QRCODE=y`。
- **验证**：串口日志 `button long press -> qr view`、`qr view: http://<ip>/`；30 s 后 `qr view: hidden (idle)`。
- **遗留**：物理按键未焊接，长按路径尚未实机验证。

### L47 face4 大数字表盘
- **动机**：在经典钟布局上突出 HH:MM，右侧补秒，不新增布局档位。
- **改动**：`home_screen.c` 新增 `system_ui_home_create_big_time_locked()`，沿用经典钟时间/日期与 1 s 定时器，只加小号秒 label；`flip_clock.c` 的 `ui_style.txt` 解析支持 `face4`。
- **验证**：`ui_style.txt=face4` 重启后显示大数字 HH:MM + 右侧小秒；RTC 无效时秒显示 `--`。
- **遗留**：设备需重烧 app 才会包含该表盘。

---

## 阶段 8 · 网络状态可视化（2026-12-03）

### L48 WiFi 图标状态 + 底部网络提示
- **动机**：原 WiFi 图标不管连接状态都一样；底部 y≈172–234 空白未利用，用户看不出设备是否联网、该怎么配网。
- **改动**：
  - `flip_clock.c`：WiFi 图标随 STA 状态切换——已连接为主题深色底 + 绿色图标；未连接为深灰底 + 灰色图标并叠加斜杠。
  - `flip_clock.c`：底部新增小字提示。已连接显示 `IP <sta_ip>`；未连接且 AP 活跃显示 `配网：连接 <ap_ssid>` + `浏览器打开 192.168.4.1`；AP 也未开时提示串口配置。
  - `system_ui_private.h`：抽出共享常量 `SYSTEM_UI_AP_FALLBACK_IP`，`qr_view.c` 复用。
  - `home_screen.c`：网络状态事件到达时立即刷新底部提示，不必等 1 s 定时器。
- **验证**：编译通过并烧录 COM25；串口日志出现 `flip net hint: Wi-Fi 未连接`、`配网：连接 esp-claw-AEBBB5 / 浏览器打开 192.168.4.1`，STA 连上后出现 `IP  192.168.102.30`。
- **遗留**：提示文字依赖 DATA 字体子集；`浏` 缺字已由 L49 的 fallback 解决。

### L49 农历 `廿` / 配网 `浏` 缺字
- **现象**：农历二十至廿九显示为空白；新配网提示中的“浏览器”同样缺字。
- **根因**：设备 DATA 字体实际是 `NotoSansSC-Bold-l1.ttf`（1,146,328 字节），该子集不含 `廿`、`浏`；`tools/font_subset/character.txt` 也没有这两个字。
- **处理**：
  - 从完整 `NotoSansSC-Bold` 生成 1.9 KB 的 `fonts/NotoSansSC-fallback.ttf`（仅 `廿浏卅`），放入 SYSTEM 分区。
  - `font_assets.c` 为正文/时钟/小字三套字体设置 LVGL `fallback` 链；DATA 字体缺字时自动回退。
  - `character.txt` 补入 `廿浏卅`，避免后续系统字体再次缺字。
- **验证**：启动日志出现 `ui fallback font loaded: fonts/NotoSansSC-fallback.ttf, size=1872`；fallback cmap 含 `廿/浏/卅`，LVGL 对三套字体均启用回退。面板像素未目视确认。

### L50 管理页表盘选择
- **动机**：切换表盘需要在串口/文件管理里手写 `ui_style.txt`，对普通用户不可见。
- **改动**：
  - `frontend_source/src/pages/StatusPage.tsx`：新增“显示/Display”区块，读取 `/files/static/ui_style.txt` 并映射为 `flip1/flip2/face4/classic`；选择后点“应用”写入 `/api/files/upload`，随后弹出重启确认。
  - `i18n/en.ts`、`i18n/zh-cn.ts`：新增表盘相关文案。
  - 重新构建并提交 `dist/index.html.gz`，固件重新嵌入前端资源。
- **验证**：`pnpm typecheck` / `pnpm build` 通过；浏览器实测：选择 `flip1` → 应用后 `/files/static/ui_style.txt` 变为 `flip1` 且出现重启确认框；取消后恢复 `face4`，文件同步恢复。

### L51 网页烧录（HTTPS + Web Serial）
- **动机**：希望在页面上完成 USB 烧录，交互参考 NWatch 的 `esp-web-install-button` 安装页。
- **约束**：Web Serial 只在安全上下文可用；设备管理页是 `http://<IP>`，Chrome/Edge 不提供 `navigator.serial`。
- **实现**：
  - `docs/public/flasher/`：ESP Web Tools 10.4.0 安装页，两个 manifest——升级（保留 DATA）与完整安装（写 storage）。
  - `tools/web_flasher/package.py`：从 `application/edge_agent/build/` 复制 6 个镜像到 `docs/public/flasher/firmware/`，写入 `git describe` 版本。
  - 管理页 `系统状态 → 固件烧录` 增加入口，打开 `FLASHER_PAGE_URL`（默认 `https://esp-claw.com/flasher/`）。
- **验证**：localhost 页面（secure context）实测 Web Serial 可用、两个按钮与 manifest 均 200、自定义元素已注册；未接设备，未执行真实写入。

### L52 拨轮编码器（GPIO12/13 + 合并按压）
- **动机**：用增量拨轮替代“只能向下翻页”的单键交互，提供双向导航。
- **接线**：A=GPIO12、B=GPIO13、C=GND；SW 与旧轻触按键并联到 GPIO21。
- **实现**：
  - 新增 `system_ui_encoder.c`：1 ms 采样 A/B 正交状态机，4 边沿累计为 1 档；内部上拉；默认 12/13，可用 `/fatfs/static/ui_encoder.txt`（`A B [1]`）覆盖或反向。
  - `system_ui_flip_prev_theme()`：写 `ui_theme.txt` 并重载主页。
  - 新增 `SYSTEM_UI_WORK_EVENT_CHAT_PAGE_UP` 与 `system_ui_chat_page_up_locked()`，对话支持双向翻页。
  - `app_claw_ui_start()` 启动编码器任务；按压仍由原 `theme_button` 任务处理。
- **语义**：flip1/flip2 上拨上一主题、下拨下一主题；对话上拨上翻、下拨下翻；二维码忽略；face4/经典时钟忽略。
- **验证**：编译通过；实机旋转/按压需接上设备后确认方向，必要时写 `12 13 1` 反向。

### L53 管理页屏幕方向切换
- **动机**：屏幕安装反了时不用改板级配置或重新编译，直接在管理页旋转 180°。
- **改动**：
  - `components/common/display_service/src/display_service.c`：启动显示服务时读取 `CLAW_PATH_DATA/static/ui_orientation.txt`，含 `180` 时调用 `esp_lcd_panel_mirror(panel, !mirror_x, !mirror_y)` 叠加 180°（同时影响 LVGL 与 RAW 输出）。
  - `frontend_source/src/pages/StatusPage.tsx`：`系统状态 → 显示` 新增“屏幕方向”下拉框，读取/写入 `/static/ui_orientation.txt`，应用后弹出重启确认。
  - `i18n/zh-cn.ts`、`i18n/en.ts`：新增屏幕方向文案。
- **验证**：`npm run typecheck`、`npm run build`、`idf.py build` 通过；COM5 实机验证：写入 `180` 后启动日志出现 `screen orientation: 180 (mirror_x=1 mirror_y=0)`，删除文件后恢复默认方向；表盘/方向页面交互待浏览器确认。

### L54 网页烧录入口 404（未修复）
- **现象**：管理页“固件烧录 → 打开网页烧录”打开 `https://esp-claw.com/flasher/` 返回 404。
- **根因**：`/flasher/` 只存在于部署了本 fork `docs/public/flasher/` 的站点；上游 `esp-claw.com` 没有该目录。设备管理页是 HTTP，Web Serial 又要求 HTTPS，不能直接在设备上烧录。
- **处理**：部署 `docs/public/flasher/`（先用 `python tools/web_flasher/package.py` 打包镜像）到 HTTPS 站点后，把 `FLASHER_PAGE_URL` 指向实际地址；当前仍使用 COM5 USB 线刷。

### L55 温度单位 `°` 缺字
- **现象**：AHT25 读数正常后，温度标签只显示数字，`°` 符号为空白/方框。
- **根因**：`flip_clock.c` 输出 Unicode `°`（U+00B0），但 `NotoSansSC-Regular-sub.ttf` 与 `NotoSansSC-fallback.ttf` 都不含该字形，`tools/font_subset/character.txt` 也未收录。
- **处理**：`character.txt` 补入 `°`；用完整 `NotoSansSC-Regular.ttf` 重新生成 `fonts/NotoSansSC-fallback.ttf`（保留 `廿浏卅` 并新增 `°`），由现有 LVGL fallback 链渲染；重新构建并烧录 system 分区。
- **验证**：fallback cmap 含 `U+00B0`；COM5 启动日志出现 `ui fallback font loaded`，温度显示 `°` 正常。

### L56 温度单位补充为 `°C`
- **需求**：温度标签应显示 `28.1°C`，而不是只有 `28.1°`。
- **处理**：`flip_clock.c` 缺省占位与格式化改为 `--°C` / `%s°C`；温度块宽度 86 px，按 20 px 字号计算 `-10.0°C` 约 66 px，可容纳；`C` 已在主字体子集，`°` 由 fallback 提供。
- **验证**：重新构建并烧录 app 分区，启动日志显示 AHT25 读数与 fallback 字体加载正常。

---

## 阶段 9 · 文档与提交

### L32 文档
- 新增 `HANDOVER.md`（接线、编译烧录、运行时文件、UI 架构、脚本、已知问题、复现步骤）。
- `.agents/design.md` 追加指针。
- 新增本文档 `DEVLOG.md`。

### L33 提交
- `e16250ca`：翻页钟/农历/对话视图初版 + 板级配置 + `tools/device_scripts/`、`tools/ui_design/`。
- `210573e7`：新增 `DEVLOG.md`。
- `ff29570a`：对话视图气泡消息流 + 时间戳 + 按钮翻页。
- `2e905efa`：回收 ota_1、关闭 PSRAM XIP/任务栈、新增内存监控。
- `b5635e58`：face4 表盘、管理页二维码与按钮长按、STA IP 事件、启动内存监控。

### L57 单设备仓库精简
- **目标**：项目只维护当前 ESP32-S3-DevKitC-1（N16R8）设备，去掉其他板卡和无关开发资源。
- **改动**：
  - `application/edge_agent/boards/`：39 套 board 精简为仅保留 `espressif/esp32_S3_DevKitC_1_N32R16V_breadboard`；板级 YAML/`setup_device.c` 移除未使用的音频、摄像头、板级 I2C 设备与 `uac_codec`，保留 LCD/背光/RMT；板级默认值改为实际 16 MB flash。
  - 删除 docs 站点源码，仅保留 `docs/public/flasher/` 供 GitHub Pages 发布；README 外部图片改指上游仓库，工具说明更新为独立发布 flasher。
  - 删除 `tools/lua_lvgl_web_sim`、`tools/ui_design`、`pages/`、`.gitlab*`、`.github/workflows/pr_approved.yml`、`.agents/docs.md` 及非 S3 的 `sdkconfig.defaults.esp32p4` / `sdkconfig.console.jtag`。
  - 固件关闭其余未用功能：`CONFIG_BT_ENABLED`、`APP_CLAW_CAP_IM_QQ/FEISHU/TG/WECHAT`、`APP_CLAW_LUA_MODULE_AUDIO/BLE/BLE_HID/CAMERA/ENVIRONMENTAL_SENSOR/MQTT/VISION`；`app_claw` 的 `audio_hub` 依赖改为仅音频板级支持时引入，`app_claw.c` 中音频启动加条件编译。
  - 跟踪文件从约 20 MB 降到约 7.6 MiB（1465 → 981 个文件）；`docs/public/flasher` 的生成镜像仍由 `tools/web_flasher/package.py` 在发布前生成。
- **验证**：`idf.py bmgr` + `idf.py build` 通过；`edge_agent.bin` 从 `0x39e2f0`（3.79 MB）降至 `0x2a58e0`（2.78 MB，节省约 1.02 MB）；COM5 烧录 app/system 后启动无摄像头/UAC 报错，AHT25 与 `climate.txt`、管理页 HTTP、UI 字体与编码器均正常。
- **提交**：Git 历史已重建为仅含精简树的单个根提交并强推到 `suhongbo/master`（本地旧历史备份：`D:/PI/esp-claw-full-history.bundle`）；Pages 部署工作流尚未添加（在仓库 Settings → Pages 启用后添加）。

### L58 10 个时钟样式与按钮/拨轮切换
- **需求**：把设计稿中的 10 个时钟样式全部做进固件，短按 GPIO21 按钮循环切换，拨轮同步切换，长按仍呼出二维码。
- **实现**：
  - 新增 `components/common/system_ui/src/clock_styles.c`：`style1` 复用翻页钟（固定琥珀主题）；`style2`..`style10` 分别为极简大字、左大右栏、整块玻璃、模拟表盘、堆叠排版、复古七段 LCD、点阵 LED（PSRAM Canvas）、磁贴仪表盘、霓虹描边。
  - `font_assets.c` 增加中号 45 px、标题 14 px 字体及对应 fallback；`system_ui_private.h` 增加样式常量与内部接口。
  - `ui_style.txt` 支持 `style1`..`style10`，旧 `flip1`/`flip2`/`face4`/`classic` 兼容；按钮/拨轮通过 `system_ui_clock_style_cycle()` 写入并立即重绘主页。
  - 管理页 `系统状态 → 显示 → 表盘` 增加 10 个样式选项及中英文文案。
- **玻璃效果**：LVGL 无实时背景模糊，采用渐变背景 + 半透明圆角面板 + 1 px 高光边框模拟；点阵样式 Canvas 缓冲约 18 KB 放 PSRAM。
- **验证**：`npm run typecheck`、`npm run build` 通过；`idf.py reconfigure && idf.py build` 通过，`edge_agent.bin` 约 2.79 MB（app 剩余 56%）。当前设备未在 COM5 枚举，未实机烧录/目视验证。

### L59 2.4 寸 320×240 时钟样式排版重排
- **现象**：部分样式日期文字重叠/被遮挡，标题与次级信息字号偏小，固定行高不足导致文字裁切。
- **根因**：标题字体仅 11 px；多个标签高度小于实际行高（20 px 字体行高约 30 px，33 px 字体约 49 px）；部分样式（style6、style9）日期列和秒/年标签纵向堆叠过密，style7 长农历文本宽度不足。
- **处理**：
  - 标题字体从 11 px 提升到 14 px（按短边 `60/1000` 计算，12–18 px 钳制）。
  - 各样式按 320×240 重新排版：日期、星期、农历信息使用足够宽度；标签高度按字体行高统一（标题 24 px、小号 32 px、中号 52 px、时钟 82 px）。
  - style5 表盘缩小到 132×132，消除右侧信息与底部 IP 标签重叠；style6 日期改为 `YYYY-MM-DD`，温湿度移到左下，底部 IP 独占整行；style9 顶部磁贴加高到 104 px，日期/星期/年份/状态四行不再重叠；style7 加宽农历区域并放大底部 IP 宽度。
- **验证**：`idf.py build` 通过；烧录 COM5 后依次切换 style1 到 style10 均打印 `clock style N active`，无崩溃，内部 RAM 与 PSRAM 余量稳定。

### L60 时钟数字偏小、偏细
- **原因**：设计稿主时间使用 68–94 px、字重 700–800；固件此前只有 52 px 时钟字体和 33 px 中号字体，且内置 `NotoSansSC-Regular-sub.ttf` 只有 Regular 字重，没有 Bold 字形。
- **处理**：
  - 新增 `s_ui.big_clock_font`（320×240 下 68 px，钳制 56–72 px）用于 style2/3/4/6/10 的主时间；`s_ui.clock_font` 保持 52 px 供 style1 翻页钟和经典钟使用。
  - 中号字体 33 px 提升到 42 px，用于 style5/style9 时间和各样式秒数。
  - 因仓库无 Bold 字体文件，对时钟/中号数字叠加 2 px 同色文字描边模拟粗体；style10 仍使用自身霓虹描边。
  - style4/style10 秒数与主时间底边重新对齐；style9 秒数宽度加宽以容纳 42 px 字体。
- **验证**：`idf.py build` 通过（`edge_agent.bin` 0x2a9070，app 剩余 56%）；烧录 COM5 后 style1–style10 全部启动打印 `clock style N active`，无新增错误。

### L61 style10 霓虹效果缺失，改为橙黑分栏
- **现象**：`style10` 设计稿是霓虹灯管，但 LVGL 只有文字描边、没有发光模糊，实机看不到荧光效果，观感失败。
- **处理**：`style10` 替换为「橙黑分栏」：上半部分深灰渐变 + 左侧琥珀竖条 + 白色大号时间 + 琥珀秒数；下半部分琥珀到橙色横向渐变带，显示温度、湿度、农历与 IP（深色文字）。
- **同步**：管理页中英文文案改为“橙黑分栏 / Amber split band”，`HANDOVER.md` 同步；重建前端 `index.html.gz`。
- **验证**：`npm run typecheck`、`npm run build`、`idf.py build` 通过；烧录 COM5 后 `style10` 启动打印 `clock style 10 active`，内部 RAM 剩余 199 KB、PSRAM 剩余 6.9 MB，无新增错误；设备当前停在 `style10` 便于目视确认。

### L62 style10 橙黑分栏间距调整
- **反馈**：元素间距偏小。
- **处理**：上半区高度 154 → 144 px，底部信息带 86 → 96 px；日期/时间左边距 20 → 22 px、顶部 8 → 10 px；去掉 `SEC` 文字标签，秒数单独右对齐；底部温度/湿度/农历改为居中列，横向间隔约 20 px；分隔线内缩到 16 px，IP 行上下留白增大。
- **验证**：`idf.py build` 通过（`edge_agent.bin` 0x2a8f60，app 剩余 56%）；烧录 COM5 后 `style10` 启动打印 `clock style 10 active`，无新增错误；设备当前停在 `style10`。

### L63 启用 GitHub Pages 网页烧录
- **改动**：
  - `externalLinks.ts` 的 `FLASHER_PAGE_URL` 从上游 `https://esp-claw.com/flasher/`（404）改为 `https://suhongbo2017.github.io/esp-claw-esp32s3-lcd2.0/`。
  - `.github/workflows/build.yml` 新增 `deploy-pages` job：下载固件 artifact、还原 build 目录结构、执行 `tools/web_flasher/package.py`，再通过 `actions/configure-pages@v5` / `actions/upload-pages-artifact@v3` / `actions/deploy-pages@v4` 发布 `docs/public/flasher/`。
  - `HANDOVER.md` 更新网页烧录说明。
- **前置条件**：GitHub 仓库 Settings → Pages → Source 需设为 **GitHub Actions**。
- **验证**：`npm run typecheck`、`npm run build`、`idf.py build` 通过（见最终提交）。

---

## 附：BUG 排查速查表

| 现象 | 优先怀疑 | 检查点 |
|---|---|---|
| 屏幕花屏/颜色反 | 面板 `invert_color` / `rgb_ele_order` | `board_devices.yaml` |
| 黑场发灰 | 背光太亮（硬件漏光） | `lcd_brightness().default_percent` |
| 画面冻结、UI 不回来 | Lua 显示会话未释放（被超时强杀） | `lua --jobs`、`display_service` 日志 |
| 中文/符号显示为空 | 字体子集缺字形 | 重新生成字体，补字符集 |
| 数字/农历错位 | 时钟行总宽、农历算法 | `flip_clock.c` 布局常量、`lunar_calc.c` |
| 温湿度不变 / 显示 `--` | 守护未运行 / 解码越界 / I2C 接反 | `lua --jobs`、`/files/static/climate.txt`、串口 `[climate]` 日志 |
| 主题切换无效 | `ui_button.txt` 缺失、GPIO 冲突、`hwmap` 被占用 | 文件内容、`hwmap`、重启日志 `flip clock theme: N` |
| 编译 `CreateProcess` 失败 | `rules.ninja` 补丁丢失（reconfigure 后） | 重跑 `patch_rules_ninja.py` |
| 链接 `undefined reference` | 新增源文件未 reconfigure | `idf.py reconfigure` |
| 烧录后配置丢 / 字体回退 | 烧了 `storage.bin` 覆盖 DATA | 重新上传 §3 文件 |
| GPIO 恒高/恒低、数据无响应 | 未共地 / 电源带载不足 / 引脚被占 | 万用表、`hwmap`、`lua --jobs` |
| 对话视图不出现 | 事件未走 `publish` / source_cap 不匹配 | 日志 `hook: cap=... type=...`、`chat:` 前缀 |
| 对话视图显示思考过程 | 过滤条件漏了 `stage`/`agent_stage` | `app_claw_event_is_user_text()` |
| 长回答显示不全 | 气泡列表滚动未触发 / 视口高度算错 | 日志 `chat: reply N bytes`、`lv_obj_update_layout` |
| 按键行为不符预期 | 对话可见时按键语义变为"翻页" | `system_ui_chat_is_visible()` |
| 设备周期性重启 | 任务栈在 PSRAM + 写 Flash | 日志 `esp_task_stack_is_sane_cache_disabled`；检查 `FREERTOS_TASK_CREATE_ALLOW_EXT_MEM` |
| `/api/files` 挂死、上传失败 | httpd 任务栈在 PSRAM | `http_server_core.c` 的 `task_caps` 必须为 INTERNAL |
| 重启后 UI 回落到原版时钟 | `ui_style.txt` 读不到（FAT 损坏/分区满） | `ls static`、`/api/files?path=/static` |
| 分区表编译报 `does not fit` | 分区总和 + 表偏移 > 16 MB | 各分区和 + 0xA000 ≤ 16 MB，留 ~90 KB 余量 |
| 内存告警 `LOW` 但不影响功能 | 最大连续块 < 40 KB（碎片） | `mem:` 日志；TLS 仍可用，加 DMA 功能前需先腾内部 RAM |
