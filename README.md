# RotateClock

> 把立方体转到哪一面，屏幕就翻到哪一页 —— 基于 ESP32-S3 的四面桌面时钟 / 天气站。

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.5.5-blue)
![Target](https://img.shields.io/badge/target-ESP32--S3-red)
![LVGL](https://img.shields.io/badge/LVGL-8.3.11-green)
![License](https://img.shields.io/badge/license-MIT-brightgreen)

一块 2.4 英寸屏装在立方体侧面上。内部的四向滚珠开关读出当前朝向，翻面即切页：
4 个物理面（主页 / 天气 / 环境 / 日历）+ 1 个设置叠加层，切页时画面按实际旋转方向
做「转面揭示」过渡。

<p align="center">
  <img src="image/正面.jpg" width="300" alt="正面：2.4 英寸 SPI 屏装在红色主板上">
  <img src="image/背面.jpg" width="300" alt="背面：ESP32-S3 开发板与传感器模块">
</p>

<p align="center">
  <img src="image/主页面.png" width="640" alt="主页界面：时间、日期、室内温湿度气压、明日预报">
</p>

<p align="center"><sub>正面 / 背面 / 主页（屏幕左上为 LVGL 自带的内存与帧率监视器，正式版可关闭）</sub></p>

## 功能

- **翻面切页**：四向倾倒开关 20 ms 轮询、连续 3 次一致才确认（60 ms 消抖），
  同时识别顺时针 / 逆时针，过渡动画方向与手的动作一致。
- **主页**：时间/日期（12·24 小时制）、农历、下一个节假日倒数、实时天气、室内温湿度气压、明日预报、预警胶囊。
- **天气页**：城市/现象、温度与体感、2×2 指标（湿度/风/气压/降水）、明日预报（含日出日落）、预警跑马灯。
- **环境页**：室内三卡 + 近 24 小时温度/湿度双折线，并与室外做温差对比。
- **日历页**：公历/星期/农历（查表 1900–2100）、固定节日倒数；上滑进入计时子页
  —— 3 条闹钟（重复日掩码 + 贪睡）、倒计时、番茄钟（4 轮段 + 当日完成数），响铃走全屏模态提示 + 蜂鸣器。
- **设置层**：主页「转出再转回」手势进入，调亮度 / 自动亮度 / 12·24 小时制 / 静音，并显示 WiFi 与 IP。
- **自动亮度**：BH1750 光照 → 背光 PWM。
- **断网降级**：WiFi 断线自动重连；断网 6 h 清空当日天气、24 h 清空预报与预警，界面不显示陈旧数据。
- **渲染**：LVGL 双缓冲 + SPI DMA，刷新周期 16 ms（≈60 FPS），240×320 @ RGB565。
- **中文**：微软雅黑 14 px 全量 GB2312 字库（bpp=2）作兜底，16 px 子集用于大字，均由脚本生成。

## 硬件

| 项目 | 选型 |
| --- | --- |
| 主控 | ESP32-S3，16 MB Flash / Octal PSRAM 80 MHz / 240 MHz |
| 显示 | 2.4" 240×320 SPI TFT（ILI9341 兼容），RGB565 |
| 触摸 | 电阻触摸 XPT2046，与显示共用 SPI2_HOST |
| 温湿度气压 | AHT20（0x38）+ BMP280（0x77），I²C |
| 光照 | BH1750FVI（0x23 / 0x5C 自动探测），与上面同一路 I²C |
| 姿态 | 四向滚珠倾倒开关（4 脚，扫描法读取短接对） |
| 输出 | 有源蜂鸣器（GPIO 电平直驱，无需 PWM） |
| 扩展 | 蓝牙串口模块预留（IO4 / IO5，当前未接入） |

## 引脚分配

| 功能 | 信号 | GPIO |
| --- | --- | --- |
| 显示 | SCLK / MOSI / MISO | 12 / 11 / 13 |
| 显示 | CS / DC / RST / 背光 | 45 / 47 / 21 / 39 |
| 触摸 | CS / IRQ | 38 / 未接 |
| 触摸 | SCLK / MOSI / MISO | 与显示共用 12 / 11 / 13 |
| I²C | SDA / SCL | 8 / 9 |
| 蜂鸣器 | — | 40 |
| 倾倒开关 | 4 脚 | 14 / 15 / 16 / 17 |
| 蓝牙（预留） | TXD / RXD | 4 / 5 |

完整引脚清单见 [`Pin_Layout.txt`](Pin_Layout.txt)。


## 仓库内容

| 路径 | 说明 |
| --- | --- |
| `VsCode_Project/` | ESP-IDF 工程（固件源码） |
| `Gerber/` | PCB 打样文件 |
| `Pin_Layout.txt` | 引脚分配表 |
| `image/` | 实物与界面照片（README 引用） |

## 软件结构

```
VsCode_Project/
├── main/                    应用层（只在 LVGL 任务上下文里调 LVGL）
│   ├── main.c               入口、全局配置、FreeRTOS 任务
│   ├── lv_port/             LVGL 显示/输入驱动（双缓冲 + DMA）
│   ├── ui/                  设计系统、四个页面、设置层、过渡层、农历、字库
│   └── info_push/           中间层：传感器/网络 → UI 的数据搬运与事件回传
├── components/
│   ├── lvgl/                内置 LVGL 8.3.11
│   ├── SPI/  DISPLAY/  TOUCH/      总线、屏幕、触摸（含 BH1750、背光 PWM）
│   ├── TEMP_SENSOR/         AHT20 + BMP280
│   ├── TILT_SWITCH/         倾倒开关状态机与方向判定
│   ├── WEATHER/  NTP/  WIFISTA/  Buzzer/  LV_TICK/
│   └── CMakeLists.txt       统一 GLOB 汇总编译
├── tools/                   中文字库生成脚本 + 字符集清单
├── partitions.csv           16 MB Flash，app 分区扩到 4 MB（放全量中文字库）
└── sdkconfig.defaults       仅含分区表配置（sdkconfig 不入库）
```

**任务划分**（`main.c`）

| 任务 | 优先级 | 栈 | 周期 | 职责 |
| --- | --- | --- | --- | --- |
| 主循环（app_main） | — | — | 2 ms | 过渡推进 / 倾转切页（20 ms 节流）/ 数据刷 UI / `lv_task_handler` |
| Weather_GetInfo | 4 | 6144 | 30 min | 和风天气实时 + 明日 + 预警，转存并投递 |
| NTP_TimeSync | 3 | 3072 | 1 s | 联网后授时，成功后自删除 |
| TempSensor_GetData | 3 | 3072 | 500 ms | AHT20 + BMP280 采样 |
| Brightness_Ctrl | 3 | 3072 | 200 ms | 手动/自动亮度 → PWM |
| Buzzer_Alarm | 3 | 3072 | 1 s | 闹钟、倒计时、番茄钟响铃 |
| LVGL_Info_Push | 2 | 3072 | 10 ms | 时间/环境/天气/计时数据泵入 `ui_data` |

**数据流**：传感器与网络任务只写全局结构体（`Temp_Sensor_Data` / `Weather_Storage` /
`Weather_Alert_Storage` / `forecast_info`）→ `info_push` 校验有效性后投递到 `ui_data`
（锁 + 快照 + 脏标记）→ 页面 `update_*` 在 LVGL 任务里消费。用户操作反向走
`ui_data_post_action()` 回传中间层。页面从不直接读传感器，任务也从不碰 LVGL。

## 快速开始

需要 ESP-IDF **5.5.x**（`dependencies.lock` 记录 5.5.5）。

```bash
git clone <this-repo> RotateClock
cd RotateClock/VsCode_Project
idf.py set-target esp32s3
```

**1. 填两个占位符**（否则 WiFi 连不上、天气接口 401）：

| 文件 | 位置 | 填什么 |
| --- | --- | --- |
| `main/main.c` | `Weather_config.api_key` / `.api_host` | 和风天气 API Key 与其专属 API Host |
| `components/WIFISTA/wifista.c` | `STA_Cfg.sta.ssid` / `.password` | 2.4 GHz 热点名称与密码 |

**2. 补 menuconfig**（`sdkconfig` 不入库，`sdkconfig.defaults` 只带了分区表）：

- Flash size → **16 MB**
- Component config → ESP PSRAM → **Octal Mode**，**80 MHz**
- CPU frequency → **240 MHz**

**3. 编译烧写**

```bash
idf.py build
idf.py -p <PORT> flash monitor
```

> 顶层 `CMakeLists.txt` 里 `project()` 名为 `1_LED`（历史遗留），所以产物是 `1_LED.bin`，不影响构建。

## 中文字库

`main/ui/ui_font_cjk_14.c` / `_16.c` 是生成文件，不要手改：

```bash
cd tools
python gen_ui_font_cjk.py 14              # GB2312 全量 → ui_font_cjk_14
python gen_ui_font_cjk.py 16 "<字符集>"    # 子集 → ui_font_cjk_16（fallback 到 14 px）
```

依赖 Pillow 与 Windows 的 `C:/Windows/Fonts/msyh.ttc`；子集字符清单见
`tools/ui_font_cjk_16_subset.txt`。新增界面文案若出现表外字符，会回退到 14 px 字形。

## 硬件文件（Gerber）

| 文件 | 说明 |
| --- | --- |
| `Gerber/Gerber_RotateClockV1.1_2026-09-29.zip` | **最新**，建议按此版本打样 |
| `Gerber/Gerber_RotateClock_2026-09-22.zip` | 首版，正反面元件位置有误 |

含 Gerber 各层、钻孔文件、飞针测试点与下单说明。双层板、元件单面贴装（压缩包内只有底层钢网层
`Gerber_BottomPasteMaskLayer.GBP`）。

## 已知问题

- `sdkconfig` 未入库，干净 clone 后必须按上文补 menuconfig，否则 PSRAM/Flash 不匹配。
- 触摸 ADC 校准值（`TOUCH_X_MIN/MAX`、`TOUCH_Y_MIN/MAX`）是按手头这块屏调的，换屏需重测。
- 显示旋转表（`ui/ui_orientation.c`）与姿态映射（`tilt_switch.c` 的 `s_raw_map`）需上机联调，
  改一处另一处也要复核。
- 节假日数据写死 2026 年（`ui_calendar_marks.c`），每年需更新；倒数日同理未做自定义。
- 自动亮度是 `lux/300×100` 的线性映射，曲线未打磨；亮暗切换无渐变。
- 页面切换动画尚未实现，仅有转面过渡。
- 实测 USB 口供电同时开 WiFi 时压差过大易复位，建议用独立电源（充电宝/电池）调试。

## Roadmap

- [ ] 页面内动画与性能打磨、缓冲参数继续调优
- [ ] 自定义倒数日、可校准的触摸界面
- [ ] 接入 IO4/IO5 预留的蓝牙模块，做外部联动
- [ ] 转接板 + 18650 供电方案定型

## 致谢

- [NingZiXi/weather](https://github.com/NingZiXi/weather) —— 天气组件原型，本项目裁剪为仅和风天气并加了静态存储层
- [LVGL](https://lvgl.io) 8.3.11
- 和风天气（实时/预报/预警）、ip-api（IP 定位）

## License

[MIT](LICENSE) © 2026 xcdcX7124

仓库内 `components/lvgl/` 为 LVGL 源码，遵循其自身的 MIT 许可。
