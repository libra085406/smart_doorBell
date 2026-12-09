# ESP32-S3 智能可视门铃 (Smart Doorbell)

基于 **ESP32-S3 (ESP-IDF v6.1.1)** 与 **NanoPi R76S 边缘网关**开发的双模智能可视门铃系统，支持**人在家本地猫眼屏幕预览**与**人在外远程实时音视频双向对讲、访客按铃主动推送**。

---

## 一、 系统架构与核心亮点

### 1. 端-边-端三层通信拓扑
- **门铃终端（ESP32-S3）**：负责摄像头采图、本地屏幕显示、全双工音频采集/播放、物理按键事件上报，通过 2.4GHz Wi-Fi 接入局域网。
- **边缘网关（NanoPi R76S，静态 IP `192.168.10.168`）**：有线接入主路由，运行 **Mosquitto**（MQTT Broker，端口 `1883` / WebSocket `8083`）与 **FastAPI + Uvicorn**（音视频流中转与控制网页托管，端口 `8000`）。
- **控制终端（手机/PC 浏览器）**：连接 5GHz Wi-Fi 访问控制主页，通过 MQTT 收发控制指令与按铃事件，通过双通道 WebSocket 实时观看画面与双向对讲。

### 2. 固件核心并发设计
- **双核异构并发调度**：
  - **Core 1（多媒体核心）**：独占 OV2640 摄像头 DMA 采图与 JPEG 转 RGB565 软解码刷屏，本地猫眼预览流畅度不受网络抖动影响。
  - **Core 0（网络协议核心）**：运行 Wi-Fi、MQTT 信令及 WebSocket 音视频收发，音频任务优先级高于视频推流，保障双向语音通话低延迟、不卡顿。
- **PSRAM 零拷贝跨核队列**：采集到的 JPEG 帧拷贝至外部 8MB PSRAM，跨核 FreeRTOS 队列仅传递指针与长度（最新帧覆盖机制），避免旧帧积压产生画面延迟。
- **EventGroup 状态机与 WebSocket 按需连接**：通过事件标志组统一管理本地预览、远程视频、远程拾音、远程喊话 4 路独立业务位；开机仅维持低功耗 MQTT 待命，仅当任意远程业务开启时按需建立 WebSocket 长连接，业务全关后自动断开释放内存与套接字。

---

## 二、 硬件与技术栈

- **主控芯片**：ESP32-S3（8MB QIO Flash / 8MB Quad PSRAM，240MHz 双核）
- **外设清单**：
  - 摄像头：OV2640（DVP 接口，QVGA `320×240` JPEG 输出）
  - 音频编解码：ES8311（I2S 接口，16kHz / 16bit / 单声道全双工）
  - 显示屏：ST7789 SPI LCD（`320×240` RGB565 本地猫眼预览）
  - 交互外设：WS2812 状态指示灯（RMT 驱动）、ADC 采样按键（前侧门铃键 + 背面预览切换键）
- **协议与软件栈**：
  - 固件端：ESP-IDF v6.1.1、FreeRTOS、LwIP、NimBLE、ESP-MQTT、ESP WebSocket Client
  - 服务端：Ubuntu/Debian (R76S)、Mosquitto、Python FastAPI + Uvicorn
  - 前端页面：原生 HTML5 / CSS3 / JS、`canvas` + `createImageBitmap` 双缓冲渲染、`PCMPlayer`、`MQTT.js`

---

## 三、 `menuconfig` 关键配置与原理说明

执行 `idf.py menuconfig` 时，除默认项外，本项目针对**多媒体大内存吞吐、高帧率 TCP 推流及低内存蓝牙配网**调整了以下配置（对应 `sdkconfig`）：

### 1. 存储与分区配置
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Serial flasher config → Flash SPI mode` | **`QIO`** (`CONFIG_ESPTOOLPY_FLASHMODE_QIO=y`) | 4 线高速并行读取，配合 80MHz 时钟加快开机加载与 XIP 代码执行速度。 |
| `Serial flasher config → Flash size` | **`8 MB`** (`CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y`) | 匹配板载 8MB Flash 硬件容量，为双 OTA 分区预留空间。 |
| `Partition Table → Partition Table` | **`Custom partition table CSV`** (`partitions.csv`) | 固件集成协议栈与多媒体驱动后体积约 1.6MB，自定义分区表划分双 2MB OTA 分区（`ota_0` / `ota_1`）。 |

### 2. 处理器性能与系统调度
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Component config → ESP System Settings → CPU frequency` | **`240 MHz`** (`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`) | 保障本地 JPEG 软解码刷屏、音频重采样与网络加密并发时的帧率稳定。 |
| `Component config → FreeRTOS → Kernel → configTICK_RATE_HZ` | **`1000`** (`CONFIG_FREERTOS_HZ=1000`) | 将系统节拍精度从 10ms 提升至 **1ms**，使精细采图与音频延时控制准确生效。 |

### 3. 外部 PSRAM 扩展内存
| 菜单路径 | 设置项与对应宏 | 设置原因 |
| :--- | :--- | :--- |
| `Component config → ESP PSRAM` | 勾选 **`Support for external, SPI-connected RAM`** (`CONFIG_SPIRAM=y`) | 将视频帧缓冲与动态大内存分配转移至外部 PSRAM，保留内部 SRAM 给 Wi-Fi/BLE 与 DMA 使用。 |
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

## 四、 软硬件协同调优要点

- **摄像头与屏幕参数匹配**：OV2640 输出分辨率设为 `FRAMESIZE_QVGA`（`320×240`），与本地 ST7789 屏幕 1:1 对齐；`jpeg_quality` 设为 `14`、`jpeg_buffer_size` 设为 `32768`，并在采图任务中校验 JPEG 帧尾标记（`0xFF 0xD9`），自动过滤总线竞争时偶发的残缺帧。
- **局域网无线频段隔离**：主路由 2.4GHz 信道固定为 **Channel 1 或 6**（频宽 `20MHz`），避开默认拥堵的 11 信道；观看网页的手机或电脑连接 **5GHz Wi-Fi**，R76S 通过**有线网口**接入，避免同频半双工空口抢占导致帧率波动。
- **浏览器 HTTP 麦克风权限**：局域网非 HTTPS 环境下使用“向门外喊话”时，需在 Chrome/Edge 地址栏打开 `chrome://flags`，搜索 `insecure-origin`，将 `http://192.168.10.168:8000` 加入白名单并启用，以放行浏览器麦克风采集权限。

---

## 五、 快速构建与部署

### 1. 启动 R76S 边缘服务端
```bash
cd ~/Desktop/web_server
# 后台启动 Mosquitto MQTT 服务（开启 1883 TCP 与 8083 WebSocket 监听）
mosquitto -c doorbell.conf -d
# 启动 FastAPI 音视频中转与网页服务
uvicorn main:app --host 0.0.0.0 --port 8000