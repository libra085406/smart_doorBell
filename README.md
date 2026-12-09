# ESP32-S3 智能可视门铃 (Smart Doorbell)

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-v6.1.1-blue?logo=espressif)
![Chip](https://img.shields.io/badge/MCU-ESP32--S3-red)
![Gateway](https://img.shields.io/badge/Gateway-NanoPi%20R76S-green)
![Backend](https://img.shields.io/badge/Backend-FastAPI%20%2B%20Mosquitto-009688)

基于 **ESP32-S3 (ESP-IDF v6.1.1)** 与 **NanoPi R76S 边缘网关**开发的双模智能可视门铃系统。支持**人在家离线猫眼屏幕预览**与**人在外远程实时音视频双向对讲、访客按铃主动推送**，兼顾低延迟流媒体传输与按需连接的低功耗资源管理。

---

## 目录

- [一、 核心应用场景](#一-核心应用场景)
- [二、 系统架构与并发设计](#二-系统架构与并发设计)
- [三、 仓库目录结构](#三-仓库目录结构)
- [四、 硬件清单与 GPIO 引脚映射](#四-硬件清单与-gpio-引脚映射)
- [五、 `menuconfig` 关键配置与原理说明](#五-menuconfig-关键配置与原理说明)
- [六、 软硬件协同调优要点](#六-软硬件协同调优要点)
- [七、 固件编译烧录与 BLE 蓝牙配网](#七-固件编译烧录与-ble-蓝牙配网)
- [八、 NanoPi R76S 边缘服务端部署](#八-nanopi-r76s-边缘服务端部署)
- [九、 通信协议与接口规范](#九-通信协议与接口规范)
- [十、 常见问题排查 (FAQ)](#十-常见问题排查-faq)

---

## 一、 核心应用场景

1. **人在家（离线本地猫眼模式）**：短按门铃背面功能键（SW3），即时点亮门内 2.4 寸 ST7789 屏幕查看门外实时画面；此模式完全在本地闭环运行，不触发网络建连，零网络依赖。
2. **访客按铃（本地提示 + 远程告警）**：门外访客短按前面门铃键（SW2），门铃本地闪烁 WS2812 指示灯并播放内置 `menling.pcm` 提示音，同时通过 MQTT 主动向控制端推送按铃事件，网页端自动弹出提醒并拉起门外监控画面。
3. **人在外（全双工远程音视频对讲）**：手机或电脑打开 Web 控制台，可按需独立或同时开启**门外实时画面（MJPEG）**、**接听访客声音（16kHz 拾音）**与**向门外喊话（16kHz 播放）**，实现远程视频沟通。

---

## 二、 系统架构与并发设计

### 1. 端-边-端三层通信拓扑
系统采用**控制信令与实时媒体流物理分离**的架构设计，避免高频音视频帧阻塞控制指令：

```text
┌─────────────────────────────────┐                    ┌──────────────────────────────────────────┐
│         ESP32-S3 门铃终端        │                    │       NanoPi R76S 边缘网关 (有线接入)      │
│                                 │  MQTT (TCP 1883)   │         静态局域网 IP: 192.168.10.168     │
│  [Core 1] 多媒体采集与本地渲染   │◄──────────────────►│  Mosquitto Broker                        │
│   ├─ OV2640 (DVP, QVGA JPEG)    │  teacher/cmd       │   ├─ TCP 1883  (对接 ESP32-S3 设备端)     │
│   └─ ST7789 (SPI2 40MHz, RGB565)│  teacher/event     │   └─ WS  8083  (对接浏览器 MQTT.js)      │
│                                 │                    │                                          │
│  [Core 0] 网络协议栈与实时流收发 │  WebSocket (8000)  │  FastAPI + Uvicorn (Port 8000)           │
│   ├─ ES8311 (I2S 全双工 16kHz)  │◄──────────────────►│   ├─ /ws/esp_image <-> /ws/browser_image │
│   └─ Wi-Fi / LwIP / WS Client   │  按需建连/内存转发  │   ├─ /ws/esp_audio <-> /ws/browser_audio │
└─────────────────────────────────┘                    │   └─ /static/home.html (响应式控制台)    │
                                                       └────────────────────┬─────────────────────┘
                                                                            │ 5GHz Wi-Fi / 局域网
                                                       ┌────────────────────▼─────────────────────┐
                                                       │          手机 / PC 浏览器控制端           │
                                                       │  Canvas 双缓冲渲染 + PCMPlayer + 降采样  │
                                                       └──────────────────────────────────────────┘
```

### 2. 固件核心并发调度机制
- **双核异构任务隔离（FreeRTOS SMP）**：
  - **Core 1（应用与多媒体核心）**：独占运行 `media_capture_task`（优先级 5），负责 OV2640 摄像头 DMA 采图、JPEG 帧尾校验、PSRAM 拷贝入队以及本地 ST7789 软解码刷屏。即使无线网络出现严重抖动，门内猫眼预览依然流畅不卡顿。
  - **Core 0（网络协议栈核心）**：运行 Wi-Fi 驱动、LwIP 协议栈、MQTT 及 WebSocket 收发任务；音频上传任务（`net_audio_tx_task`，优先级 6）高于视频推流任务（`net_video_tx_task`，优先级 5），并发时优先保障双向语音连续无断续。
- **PSRAM 零拷贝跨核队列**：
  - 采集到的 JPEG 帧拷贝至外部 8MB PSRAM，跨核 FreeRTOS 队列 `s_video_tx_queue`（深度为 1）仅传递 `8 字节` 的 `{uint8_t *buf, size_t len}` 结构体，发送完毕后由 Core 0 释放内存，避免内部 SRAM 溢出与旧帧积压延迟。
- **EventGroup 状态机与 WebSocket 按需建连**：
  - 使用事件标志组低 4 位统一管理 `BIT_LOCAL_LCD`、`BIT_REMOTE_VIDEO`、`BIT_REMOTE_MIC`、`BIT_REMOTE_SPK` 状态。开机仅维持低功耗 MQTT 待命；仅当任意远程业务开启时才发起双通道 WebSocket 握手，业务全关后立即断开释放套接字与内存。

---

## 三、 仓库目录结构

```text
smart_doorBell/
├── main/                       # ESP32-S3 固件核心源码
│   ├── main.c                  # 应用程序入口，按依赖顺序初始化各外设与服务模块
│   ├── doorbell_wifi.c/.h      # Wi-Fi STA 连接、NVS 凭据持久化与 BLE Security 1 安全配网
│   ├── doorbell_mqtt.c/.h      # ESP-MQTT 客户端、JSON 指令解析与事件上报
│   ├── doorbell_websocket.c/.h # 音视频双通道 WebSocket 客户端、断线重连与 PCM 字节对齐
│   ├── doorbell_service.c/.h   # 双核任务调度、EventGroup 状态机与 WebSocket 生命周期管理
│   ├── doorbell_camera.c/.h    # OV2640 摄像头驱动初始化与 PSRAM 双帧缓冲配置
│   ├── doorbell_lcd.c/.h       # ST7789 屏幕 SPI2 驱动与 40 行乒乓 DMA 刷屏
│   ├── doorbell_codec.c/.h     # ES8311 编解码器 I2C/I2S 全双工初始化与音频收发
│   ├── doorbell_common.c/.h    # ESP-JPEG 硬件/软件加速解码（JPEG -> RGB565）
│   ├── doorbell_led.c/.h       # 板载双颗 WS2812 RGB 灯带 RMT 驱动
│   ├── doorbell_button.c/.h    # ADC 分压多按键驱动（曲线拟合校准，支持短按/长按）
│   ├── Kconfig.projbuild       # menuconfig 自定义服务器地址与 MQTT 主题菜单
│   ├── idf_component.yml       # ESP-IDF 组件依赖清单（esp_camera, esp_codec_dev, esp_jpeg 等）
│   ├── image.jpg               # LCD 屏幕自检测试图
│   └── menling.pcm             # 嵌入 Flash 的门铃提示音（16kHz 16-bit 单声道）
├── web_server/                 # Python 边缘服务端与网页控制台
│   ├── main.py                 # FastAPI WebSocket 音视频内存流路由与静态文件托管
│   └── static/                 # 前端页面与静态资源
│       ├── home.html           # 响应式控制面板（支持 PWA 添加到手机主屏幕全屏运行）
│       ├── pcm-player.js       # 浏览器端 16kHz 16-bit 原始 PCM 音频流实时播放器
│       ├── mqtt.js             # 浏览器端 MQTT over WebSocket 客户端库
│       └── image.jpeg          # 摄像头待机（STANDBY）默认封面图（320×240 / 4:3）
├── partitions.csv              # 自定义分区表（含 NVS、OTA Data 与双 2MB App 分区）
├── sdkconfig                   # 已调优的完整 ESP-IDF 编译配置
├── dependencies.lock           # 组件依赖版本锁定文件
└── CMakeLists.txt              # 顶层工程构建脚本
```

---

## 四、 硬件清单与 GPIO 引脚映射

- **主控芯片**：ESP32-S3（240MHz 双核 Xtensa LX7，8MB QIO Flash，8MB Quad PSRAM）

| 外设模块 | 芯片/型号 | 通信接口 | ESP32-S3 引脚定义 | 关键驱动参数 |
| :--- | :--- | :--- | :--- | :--- |
| **摄像头** | OV2640 | DVP 8-bit | `XCLK: GPIO37`, `PCLK: GPIO34`<br>`VSYNC: GPIO41`, `HREF: GPIO39`<br>`D7~D0: 38, 36, 35, 33, 10, 12, 11, 9` | `20MHz` XCLK, QVGA (`320×240`)<br>JPEG (`quality=14`), 2 帧 PSRAM 缓冲 |
| **LCD 屏幕** | ST7789 | SPI2 | `MOSI: GPIO48`, `SCLK: GPIO47`<br>`CS: GPIO21`, `DC: GPIO45`<br>`RST: GPIO16`, `BLK: GPIO40` | `320×240` 横屏, `40MHz` SPI 时钟<br>40 行双缓冲乒乓 DMA 传输 |
| **音频编解码** | ES8311 | I2C0 + I2S0 | `SDA: GPIO0`, `SCL: GPIO1` (8位地址 `0x30`)<br>`MCLK: GPIO3`, `BCLK: GPIO2`, `WS: GPIO5`<br>`DOUT: GPIO6`, `DIN: GPIO4`, `PA: GPIO7` | `16kHz` 采样率, `16-bit` 单声道<br>全双工收发, 输出音量 20, 输入增益 20dB |
| **RGB 灯带** | WS2812 × 2 | RMT | `DATA: GPIO46` | `10MHz` RMT 分辨率, GRB 色彩序列 |
| **物理按键** | SW2 / SW3 | ADC1 | `ADC1_CH7` (`GPIO8`) | 曲线拟合校准分压识别<br>SW2: 门铃呼叫 / SW3: 短按猫眼、长按重置 |

---

## 五、 `menuconfig` 关键配置与原理说明

仓库已提供配置完备的 `sdkconfig` 文件。执行 `idf.py menuconfig` 时，本项目针对**多媒体大内存吞吐、高帧率 TCP 推流及低内存蓝牙配网**调整了以下核心配置：

### 1. 存储与分区配置
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Serial flasher config → Flash SPI mode` | **`QIO`** (`CONFIG_ESPTOOLPY_FLASHMODE_QIO=y`) | 4 线高速并行读取，配合 80MHz 时钟加快开机加载与 XIP 代码执行速度。 |
| `Serial flasher config → Flash size` | **`8 MB`** (`CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y`) | 匹配板载 8MB Flash 硬件容量，为双 OTA 分区预留空间。 |
| `Partition Table → Partition Table` | **`Custom partition table CSV`** (`partitions.csv`) | 固件集成协议栈与多媒体驱动后体积约 1.6MB，自定义分区表划分双 2MB OTA 分区（`ota_0` / `ota_1`）。 |

### 2. 处理器性能与系统调度
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Component config → ESP System Settings → CPU frequency` | **`240 MHz`** (`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`) | 保障本地 JPEG 软解码刷屏、音频处理与网络收发并发时的帧率稳定。 |
| `Component config → FreeRTOS → Kernel → configTICK_RATE_HZ` | **`1000`** (`CONFIG_FREERTOS_HZ=1000`) | 将系统节拍精度从 10ms 提升至 **1ms**，使精细采图周期控制准确生效。 |

### 3. 外部 PSRAM 扩展内存
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Component config → ESP PSRAM` | 勾选 **`Support for external, SPI-connected RAM`** (`CONFIG_SPIRAM=y`) | 将视频帧缓冲与 RGB565 解码缓冲转移至外部 PSRAM，保留内部 SRAM 给 Wi-Fi/BLE 与 DMA 使用。 |
| `ESP PSRAM → SPI RAM config → Type of SPI RAM chip in use` | **`ESP-PSRAM64 or LY68L6400`** (`CONFIG_SPIRAM_TYPE_ESPPSRAM64=y`) | 显式指定板载 64Mbit（**8MB**）Quad PSRAM 芯片，完整挂载 8192KB 堆内存池。 |
| `ESP PSRAM → SPI RAM config → Set RAM clock speed` | **`80MHz clock speed`** (`CONFIG_SPIRAM_SPEED_80M=y`) | 提高外部 SPI RAM 读写带宽，降低摄像头双缓冲（`32768 Byte × 2`）与跨核拷贝的总线等待。 |

### 4. LwIP TCP 网络吞吐调优（核心防卡顿项）
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Component config → LWIP → TCP → Default send buffer size` | **`65535`** (`CONFIG_LWIP_TCP_SND_BUF_DEFAULT=65535`) | **解决视频推流断连的关键配置**。默认 `5760` 字节装不下一帧 JPEG（约 8~13KB），高帧率推流易触发写超时断连；调至未开启窗口缩放时的最大值 `65535`，可缓存 5~7 帧以吸收无线抖动。 |
| `Component config → LWIP → TCP → Default receive window size` | **`16384`** (`CONFIG_LWIP_TCP_WND_DEFAULT=16384`) | 增大下行接收窗口，保障双向喊话 16kHz 音频流与 MQTT 指令接收的稳定性。 |

### 5. 蓝牙配网与门铃服务器配置
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Component config → Bluetooth` | 勾选 **`Bluetooth`**，Host 选 **`NimBLE - BLE only`** (`CONFIG_BT_NIMBLE_ENABLED=y`) | 支持首次上电 BLE 蓝牙配网；纯低功耗协议栈内存占用极小，配网完成后自动释放 BLE 内存。 |
| `Smart Doorbell Server Configuration → Broker URL` | **`mqtt://192.168.10.168:1883`** (`CONFIG_BROKER_URL`) | 指向 NanoPi R76S 网关的 Mosquitto MQTT 服务端口。 |
| `Smart Doorbell Server Configuration → MQTT Command Topic` | **`teacher/cmd`** (`CONFIG_MQTT_CMD_TOPIC`) | 远程控制信令订阅主题（接收视频、拾音、喊话开关指令）。 |
| `Smart Doorbell Server Configuration → WebSocket Audio URL` | **`ws://192.168.10.168:8000/ws/esp_audio`** (`CONFIG_WS_AUDIO_URL`) | 指向 R76S FastAPI 服务的双向 PCM 音频流端点。 |
| `Smart Doorbell Server Configuration → WebSocket Video URL` | **`ws://192.168.10.168:8000/ws/esp_image`** (`CONFIG_WS_VIDEO_URL`) | 指向 R76S FastAPI 服务的实时 JPEG 视频流端点。 |

---

## 六、 软硬件协同调优要点

- **摄像头与屏幕参数匹配**：OV2640 输出分辨率设为 `FRAMESIZE_QVGA`（`320×240`），与本地 ST7789 屏幕 1:1 对齐；`jpeg_quality` 设为 `14`、`jpeg_buffer_size` 设为 `32768`，并在采图任务中校验 JPEG 帧尾标记（`0xFF 0xD9`），自动过滤总线竞争时偶发的残缺帧。
- **关闭 Wi-Fi 省电模式**：调用 `esp_wifi_set_ps(WIFI_PS_NONE)` 禁用 Modem-sleep 休眠，消除周期性唤醒导致的音频抖动与控制指令延迟。
- **音频分块与 16-bit 偶数字节对齐**：
  - 上行音频单次采集发送 `3200 字节`（对应 16kHz 16-bit 单声道 `100ms` 音频），发送缓冲区设为 `4096 字节`，大幅减少高频小包造成的 TCP 阻塞。
  - 下行接收音频兼容完整二进制帧（`0x2`）与 TCP 拆包续传帧（`0x0`），并通过 `valid_len = data->data_len & ~1` 按偶数长度截断写入 I2S，防止视频高负载拆包时高低字节错位引发尖锐电流啸叫。
- **局域网无线频段隔离**：主路由 2.4GHz 信道固定为 **Channel 1 或 6**（频宽 `20MHz`），避开默认拥堵的 11 信道；观看网页的手机或电脑连接 **5GHz Wi-Fi**，R76S 通过**有线网口**接入，避免同频半双工空口抢占。

---

## 七、 固件编译烧录与 BLE 蓝牙配网

### 1. 编译与烧录（ESP-IDF v6.1.1）
```bash
# 1. 设置目标芯片为 ESP32-S3
idf.py set-target esp32s3

# 2. 按需修改服务端 IP（默认已配置为 192.168.10.168）
idf.py menuconfig

# 3. 编译并烧录固件，随后打开串口监视器
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

### 2. BLE 蓝牙安全配网流程
1. **进入配网模式**：设备首次上电（或**长按背面功能键 SW3** 清除历史配网后重启），自动开启 BLE 蓝牙广播，名称格式为 `PROV_XXXXXX`（基于 STA MAC 地址后三字节生成，如 `PROV_9EA928`），同时串口终端会打印配网二维码与备用链接。
2. **安全会话连接**：打开手机端 **ESP BLE Provisioning** App，扫描二维码或手动选择 `PROV_XXXXXX` 设备，输入持有证明校验码（PoP）：**`abcd1234`**。底层通过 **Curve25519** 密钥交换建立 **Security 1** 加密会话，并使用 **AES-CTR** 加密传输 2.4GHz Wi-Fi 账号与密码。
3. **自动释放蓝牙内存**：连接路由器并获取 IP 后，Wi-Fi 凭据自动保存至 Flash 的 `nvs` 分区，同时系统自动注销配网管理器并释放 NimBLE 协议栈占用的内存，后续开机无需再次配网。

---

## 八、 NanoPi R76S 边缘服务端部署

### 1. 配置 Mosquitto MQTT 服务
在 R76S（静态 IP `192.168.10.168`）上安装 Mosquitto，并创建配置文件 `/etc/mosquitto/conf.d/doorbell.conf`，同时开启 TCP `1883`（供 ESP32 连接）与 WebSockets `8083`（供网页端 `MQTT.js` 连接）：

```conf
listener 1883 0.0.0.0
protocol mqtt

listener 8083 0.0.0.0
protocol websockets

allow_anonymous true
```

### 2. 安装 Python 依赖并创建一键启动脚本
```bash
# 进入服务端目录并创建虚拟环境
cd ~/Desktop/web_server
python3 -m venv .venv
.venv/bin/pip install fastapi uvicorn websockets

# 创建一键启动脚本 start.sh
cat << 'EOF' > ~/Desktop/web_server/start.sh
#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"

# 若 Mosquitto 尚未运行则后台拉起
if ! pgrep -x "mosquitto" > /dev/null; then
    /usr/sbin/mosquitto -c /etc/mosquitto/conf.d/doorbell.conf -d
fi

# 启动 FastAPI 音视频中转与网页控制台
exec .venv/bin/uvicorn main:app --host 0.0.0.0 --port 8000
EOF

chmod +x ~/Desktop/web_server/start.sh
./start.sh
```

### 3. 访问网页控制台与放行麦克风权限
- 在同一局域网下的手机或电脑浏览器中访问：`http://192.168.10.168:8000/static/home.html`
- **HTTP 局域网麦克风权限放行**：现代浏览器默认仅允许 HTTPS 页面调用麦克风。使用“向门外喊话”前，请在 Chrome / Edge 地址栏输入 `chrome://flags`，搜索 `insecure-origin`，找到 **Insecure origins treated as secure**，填入 `http://192.168.10.168:8000` 并设为 `Enabled`，重启浏览器即可正常采集语音。

---

## 九、 通信协议与接口规范

### 1. MQTT 控制信令与事件报文
| 主题 (Topic) | 方向 | JSON 载荷示例 | 功能说明 |
| :--- | :--- | :--- | :--- |
| `teacher/cmd` | 网页 → ESP32 | `{"cmd":"on","type":"video","dir":"esp2client"}` | 开启/关闭门外实时视频推流（`cmd`: `"on"` / `"off"`） |
| `teacher/cmd` | 网页 → ESP32 | `{"cmd":"on","type":"audio","dir":"esp2client"}` | 开启/关闭门铃麦克风拾音上传 |
| `teacher/cmd` | 网页 → ESP32 | `{"cmd":"on","type":"audio","dir":"client2esp"}` | 开启/关闭远程对讲喇叭播放 |
| `teacher/event` | ESP32 → 网页 | `{"event":"ring"}` | 门外访客按下门铃键，触发网页弹窗与自动拉流 |

### 2. WebSocket 媒体流端点（端口 `8000`）
- **`/ws/esp_image`**：接收 ESP32-S3 上传的二进制 JPEG 图像帧，实时转发至 `/ws/browser_image`。
- **`/ws/esp_audio`**：双向透传 `16kHz / 16-bit / Mono` 原始 PCM 字节流，与 `/ws/browser_audio` 实时互通。

---

## 十、 常见问题排查 (FAQ)

- **Q1：网页端视频帧率偏低或偶发 `Error transport_poll_write(0)` 断线？**
  - 检查路由器 2.4GHz 频段是否处于默认的拥挤信道（如 11 信道），建议固定为 **1 或 6 信道（20MHz 频宽）**；同时确认手机/电脑连接的是 **5GHz Wi-Fi**，避免与 ESP32-S3 争抢 2.4GHz 空口带宽。
- **Q2：点击“向门外喊话”时浏览器无反应或提示权限受限？**
  - 检查是否按第八章第 3 节在 `chrome://flags` 中将 `http://192.168.10.168:8000` 加入安全白名单；若测试时将开发板放在电脑旁边且同时开启了“接听”与“喊话”，需拉开距离或戴耳机测试以防声学回声啸叫。
- **Q3：如何更换网页待机（`STANDBY`）时的默认封面图？**
  - 直接替换 `web_server/static/image.jpeg` 即可（建议尺寸为 **`640×480`** 或 **`320×240`** 的 4:3 深色系图片，与画布比例一致），替换后在浏览器按 `Ctrl + Shift + R` 强制刷新清除缓存。