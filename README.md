<div align="center">

  <a href="https://esp-claw.com/en/">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/src/assets/logos/logo-f.svg" />
      <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/src/assets/logos/logo.svg" />
      <img alt="ESP-Claw logo" src="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/src/assets/logos/logo.svg" width="50%" />
    </picture>
  </a>

  <h1>ESP-Claw 🦞 AI Agent Framework for IoT Devices</h1>

  <h3>💬 Chat as Creation · 🚀 Millisecond Response · 🧩 Smart and Extensible · 😋 Grows with You</h3>

  <p>
    <a href="https://www.espressif.com">
      <img src="https://img.shields.io/badge/runs_on-ESP32_Series-red?style=flat-square" alt="Runs on ESP32 Series" />
    </a>
    <a href="./LICENSE">
      <img src="https://img.shields.io/github/license/espressif/esp-claw?style=flat-square" alt="License" />
    </a>
  </p>

  <a href="https://esp-claw.com/en/">Home</a>
  |
  <a href="https://esp-claw.com/en/tutorial/">Docs</a>
  |
  <a href="https://esp-claw.com/en/flash/">Online Flashing</a>
  |
  <a href="https://esp-claw.com/en/reference-project/build-from-source/">Build from Source</a>
  |
  <a href="./README_CN.md">简体中文</a>

</div>

**ESP-Claw** is Espressif's **Chat Coding** AI agent framework for IoT devices. It defines device behavior through conversation and completes the full loop of sensing, decision-making, and execution locally on Espressif chips. Inspired by the OpenClaw concept and reimplemented in C, ESP-Claw is lightweight, intelligent, and continuously evolving. With just an ESP32-series chip that costs only a few dollars, you can experience what makes ESP-Claw so nimble.

<div align="center">
  <img alt="From traditional IoT to Edge Agent" src="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/static/from-traditional-iot-to-edge-agent.webp" width="90%" />
</div>

## 🌟 Key Features

Traditional IoT usually stops at connectivity: devices can connect to the network, but they cannot think; they can execute commands, but they cannot make decisions. ESP-Claw brings the Agent Runtime down onto Espressif chips, turning them from passive executors into active decision-making centers.

<table align="center">
  <tr>
    <th><div align="center"> 💬 Chat as Creation </div></th>
    <th><div align="center"> ⚙️ Event Driven </div></th>
  </tr>
  <tr>
    <th>
      <div align="center">
        IM chat + dynamic Lua loading
        <br />
        Ordinary users can define device behavior without programming
      </div>
    </th>
    <th>
      <div align="center">
        Any event can trigger the Agent Loop and more
        <br />
        Response can be as fast as milliseconds
      </div>
    </th>
  </tr>
  <tr>
    <th width="45%">
      <video src="https://github.com/user-attachments/assets/717a4dae-fbd3-4364-afca-2d45432f156e" />
    </th>
    <th width="45%">
      <video src="https://github.com/user-attachments/assets/5a274a4a-e1dc-4c13-81aa-fb1c22d470bf" />
    </th>
  </tr>

  <tr>
    <td colspan="2"><!-- spacer row --></td>
  </tr>

  <tr>
    <th><div align="center"> 🧬 Structured Memory </div></th>
    <th><div align="center"> 📤 MCP Communication </div></th>
  </tr>
  <tr>
    <th>
      <div align="center">
        Organize memories in a structured way
        <br />
        Privacy stays off the cloud
      </div>
    </th>
    <th>
      <div align="center">
        Supports standard MCP devices
        <br />
        Works as both Server and Client
      </div>
    </th>
  </tr>
  <tr>
    <th width="45%">
      <video src="https://github.com/user-attachments/assets/2c8bcaa4-3606-49d3-9b70-86ad3234d48f" />
    </th>
    <th width="45%">
      <video src="https://github.com/user-attachments/assets/b1f71cee-e428-4b92-ad7e-d7816839f866" />
    </th>
  </tr>

  <tr>
    <td colspan="2"><!-- spacer row --></td>
  </tr>

  <tr>
    <th><div align="center"> 🧰 Ready Out of the Box </div></th>
    <th><div align="center"> 🧩 Component Extensibility </div></th>
  </tr>
  <tr>
    <th>
      <div align="center">
        Quick setup with Board Manager
        <br />
        Supports one-click flashing
      </div>
    </th>
    <th>
      <div align="center">
        Every module can be trimmed as needed
        <br />
        You can also add your own component integrations
      </div>
    </th>
  </tr>
</table>

## 📦 Quick Start

<div align="center">
  <img src="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/src/assets/images/claw-breadboard-photo.jpg" width="80%" alt="ESP-Claw on ESP32-S3 Breadboard" />
</div>

ESP-Claw now supports a wide range of development boards based on ESP32-S3, ESP32-P4, ESP32-C5, and ESP32-S31, including breadboards, M5Stack CoreS3, and many others. Supported boards in [`./application/edge_agent/boards/`](./application/edge_agent/boards/) can be flashed online directly: configuration and flashing are done entirely in the browser, with no need to compile firmware locally or install a development environment first.

<div align="center">
  <a href="https://esp-claw.com/en/flash/">
    <img src="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/static/flash-via-browser-button.svg" width="200" />
  </a>
</div>

You can also build ESP-Claw locally. Please refer to the [local build documentation](https://esp-claw.com/en/tutorial/) for board adaptation, building, and flashing. Boards not listed above, as well as chips like the ESP32-P4, can also be supported through local builds and flashing.

You can find practical examples in our [documentation](https://esp-claw.com/en/tutorial/).

### Supported Platforms

<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/static/claw-providers-white.webp" />
    <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/static/claw-providers-black.webp" />
    <img alt="Supported Platforms" src="https://raw.githubusercontent.com/espressif/esp-claw/master/docs/static/claw-providers-black.webp" width="90%" />
  </picture>
</div>

**LLM**: ESP-Claw now supports both OpenAI-style APIs and Anthropic-style APIs. It natively supports GPT models from OpenAI, Qwen models from Alibaba Cloud Bailian, Claude models from Anthropic, DeepSeek models from DeepSeek API, and also supports custom endpoints.

> [!TIP]
>
> ESP-Claw's self-programming capability depends on models with strong tool use and instruction-following ability. We recommend `gpt-5.4`, `qwen3.6-plus`, `claude4.6-sonnet`, `deepseek-v4-pro` or models with comparable capability.

**IM**: ESP-Claw supports Telegram, QQ, Feishu, and WeChat, and can be extended further.

## 硬件接线（本机配置）

本机为 **ESP32-S3-DevKitC-1（N16R8：16 MB Flash + 8 MB Octal PSRAM）**，串口 `COM5`。以下引脚以当前板级配置和运行期文件为准。

### 引脚总表

| 功能 | 模块引脚 | ESP32-S3 | 说明 |
|---|---|---|---|
| ST7789 LCD | SCL / SCLK | **GPIO4** | SPI3 时钟，40 MHz |
| | SDA / MOSI | **GPIO5** | SPI3 数据 |
| | CS | **GPIO15** | 片选，低有效 |
| | DC / A0 | **GPIO7** | 命令/数据选择 |
| | RESET | **GPIO6** | 低电平复位 |
| | BL | **GPIO16** | 背光，LEDC PWM 5 kHz，高电平点亮，默认 70% |
| | VCC / GND | 3.3 V / GND | 逻辑与供电均为 3.3 V |
| AHT25 温湿度 | SDA | **GPIO10** | I2C port 1，100 kHz，地址 `0x38` |
| | SCL | **GPIO11** | |
| | VCC / GND | 3.3 V / GND | 裸芯片需 4.7–10 kΩ 上拉到 3.3 V |
| 主题按键 | 一端 | **GPIO21** | 内部上拉，按下为低；拨轮按压键并联到此脚 |
| | 另一端 | GND | 轻触按键 / 拨轮 SW |
| 拨轮编码器 | A | **GPIO12** | 内部上拉，正交 A 相 |
| | B | **GPIO13** | 内部上拉，正交 B 相 |
| | C / GND | GND | 公共端 |
| HC-SR501 PIR | OUT | **GPIO8** | 3.3 V 逻辑，5 V 供电；当前暂停使用 |
| WS2812 ×9 | DIN | **GPIO9** | 5 V 供电、共地；灯珠已损坏待更换 |
| 板载 RGB | DIN | **GPIO48**（部分克隆为 GPIO38） | WS2812 单灯 |

> 精简后板级 YAML 仅保留 `rmt_tx`（GPIO38，单颗板载灯，`led_strip` 为 `init_skip`）、LCD SPI 和背光 LEDC；已移除未使用的音频、摄像头及板级 I2C 配置。AHT25 使用 Lua I2C port 1（GPIO10/11）。

### 接线方法

**ST7789（320×240，SPI）**

```
LCD VCC  -> 3.3V
LCD GND  -> GND
LCD SCL  -> GPIO4
LCD SDA  -> GPIO5
LCD CS   -> GPIO15
LCD DC   -> GPIO7
LCD RESET-> GPIO6
LCD BL   -> GPIO16
```

**AHT25（I2C）**

```
AHT25 VDD -> 3.3V
AHT25 GND -> GND
AHT25 SDA -> GPIO10
AHT25 SCL -> GPIO11
```

**按键**

```
GPIO21 —— 轻触按键 —— GND
GPIO21 —— 拨轮 SW  —— GND
```

**拨轮编码器（增量式）**

```
拨轮 VCC（若模块带） -> 3.3V
拨轮 GND / C         -> GND
拨轮 A               -> GPIO12
拨轮 B               -> GPIO13
拨轮 SW              -> GPIO21（与轻触按键并联）
```

**PIR（当前暂停）**

```
HC-SR501 VCC -> 5V
HC-SR501 GND -> GND（与 ESP32 共地）
HC-SR501 OUT -> GPIO8
```

**WS2812（当前未使用）**

```
灯带 5V  -> 5V（独立足量电源）
灯带 GND -> GND（与 ESP32 共地）
灯带 DIN -> GPIO9
```

### 原理说明

1. **LCD（SPI）**：ST7789 采用 4 线 SPI。`CS` 选中器件，`DC` 区分命令/数据，`RESET` 复位，`BL` 由 LEDC 输出 PWM 调光。固件按 `320×240`、RGB565、SPI mode 0、40 MHz 配置，并通过 `swap_xy` + `mirror_y` 适配横屏；显示数据由 DMA 搬运，降低 CPU 占用。
2. **AHT25（I2C）**：I2C 为开漏总线，SDA/SCL 必须上拉。AHT25 地址 `0x38`，发送 `0xAC 0x33 0x00` 触发测量，延时约 90 ms 后读 7 字节：状态 + 20 bit 湿度 + 20 bit 温度。`climate_daemon.lua` 每 15 s 采样一次，写入 `/fatfs/static/climate.txt`，System UI 读取后显示；总线连续失败会重新初始化，并尝试 `(SDA,SCL)=(10,11)` 与 `(11,10)` 两种接法。
3. **按键**：GPIO 配置为内部上拉输入，按键另一端接地，因此按下读到低电平。固件 20 ms 轮询、连续 3 次采样去抖；短按切换 10 个时钟样式/对话翻页，长按 1 s 呼出管理页二维码。GPIO 号来自 `/fatfs/static/ui_button.txt`（当前为 `21`），文件不存在则禁用。
4. **拨轮编码器**：A/B 两相相差 90°，固件 1 ms 采样正交状态机，累计 4 个边沿为一个机械档位。时钟界面（含 `style1`..`style10`）上拨切换上一时钟样式、下拨切换下一时钟样式；对话界面上拨向上翻页、下拨向下翻页；二维码界面忽略。默认引脚 `GPIO12/13`；方向相反或换脚时在 `/fatfs/static/ui_encoder.txt` 写 `A B [1]`（第三位 `1` 反向）。按压键与轻触按键并联到 GPIO21，沿用短按/长按逻辑。
5. **PIR（HC-SR501）**：OUT 为 3.3 V 数字电平，固件按数字输入读取；模块需要约 30–60 s 预热，跳线选 **H（可重复触发）**。5 V 电源纹波会造成周期性假触发，软件用 1.5 s 持续确认去抖，根治需干净 5 V 或 VCC-GND 并 100 µF 电容。
6. **WS2812**：单线归零码协议（约 800 kHz，GRB 顺序），通常由 RMT 外设发送。5 V 供电时 3.3 V 数据高电平处于临界，建议加电平转换（或串联二极管降压供电）；9 颗全白约 540 mA，必须独立 5 V 供电并共地，电源入口并 100 µF 电容。
7. **供电与共地**：所有外接模块必须与 ESP32 **共地**，否则 GPIO 电平没有参考。LCD、AHT25、拨轮用 3.3 V；PIR、WS2812 用 5 V。接任何外设前先用万用表确认电压与极性；WS2812 曾因未知电压电源整条损坏。

### 相关配置位置

| 内容 | 文件 |
|---|---|
| LCD / 背光 / SPI / RMT | `application/edge_agent/boards/espressif/esp32_S3_DevKitC_1_N32R16V_breadboard/board_devices.yaml`、`board_peripherals.yaml` |
| AHT25 引脚与采样 | `tools/device_scripts/climate_daemon.lua` |
| 按键 GPIO | `/fatfs/static/ui_button.txt`（设备端），模板见 `tools/device_scripts/ui_button.txt` |
| 拨轮 A/B GPIO、方向 | `/fatfs/static/ui_encoder.txt`（如 `12 13`，第三位 `1` 反向），模板见 `tools/device_scripts/ui_encoder.txt` |
| PIR 引脚与去抖 | `tools/device_scripts/pir_daemon.lua` |

## Development Plan

ESP-Claw is still under active development. Feel free to open an issue to report problems or request features. You can also share your ideas through our [online survey (in Chinese)](https://fcn5wbhnyubf.feishu.cn/share/base/form/shrcndYcjbGFY1ymttTSyYoGIPh).

[Click here to view our TODO List (in Chinese)](https://fcn5wbhnyubf.feishu.cn/wiki/SRlgwWUYei4WmykU8uMcUtzTnFf?table=tblWSgzWcyW7jv7B&view=vewaP9B0KX) and vote for the features or issues you care about. That helps us prioritize them sooner.

## Security

ESP-Claw is not currently included in the Espressif Bug Bounty Program. Responsible vulnerability reports remain highly valued, but no monetary reward is promised or guaranteed under this policy.

## 📷 Follow Us

If this project helps you, please consider giving it a star. ⭐⭐⭐⭐⭐

### Star History

<div align="center">
  <a href="https://www.star-history.com/?repos=espressif%2Fesp-claw&type=date&legend=top-left">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/chart?repos=espressif/esp-claw&type=date&theme=dark&legend=top-left" />
    <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/chart?repos=espressif/esp-claw&type=date&legend=top-left" />
    <img alt="Star History Chart" src="https://api.star-history.com/chart?repos=espressif/esp-claw&type=date&legend=top-left" />
  </picture>
  </a>
</div>

## Acknowledgements

Inspired by [OpenClaw](https://github.com/openclaw/openclaw).

The implementation of Agent Loop, IM communication, and related capabilities on ESP32 also draws on [MimiClaw](https://github.com/memovai/mimiclaw).
