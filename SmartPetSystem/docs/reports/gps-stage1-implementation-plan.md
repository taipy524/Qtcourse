# SmartPetSystem GPS 功能扩展阶段 1 实施方案

- 日期：2026-12-27
- 工程路径：`E:\yuwans QT\SmartPetSystem`
- BearPi SDK（VM）：`/home/bearpi/bearpi-hm_nano_2`（Ubuntu `192.168.88.132`）
- 依据：
  1. `SmartPetSystem_GPS功能扩展工程任务书.md`
  2. `GPS 宠物实时定位功能说明.md`
  3. `docs/reports/gps-stage0-source-audit.md`
- 任务书阶段 1 原始边界：只完成只读审计与实施方案设计，未修改 SmartPetSystem 源码、配置、数据库或依赖，未烧录或操作硬件；未恢复根目录 `README.md`（用户主动删除）。
- **阶段 1 报告补充更新（2026-12-27）**：根据用户批准，已在独立目录 `E:\yuwans QT\WebView2QtPoC` 完成 WebView2 地图宿主 PoC 实测（仅 PoC，不涉及 SmartPetSystem 集成），并已将最终地图宿主确定、实测证据、MinGW 兼容 shim、剩余 Leaflet 资源准备与地图页面集成工作更新入本报告；详见第 9.3 节、第 10 节及第 13~15 节。

---

## 1. 阶段 1 目标和范围

### 1.1 目标

在保持原有智能宠物喂养与环境监测系统全部已验收功能不变的前提下，完成 GPS 宠物定位扩展的详细实施设计，并为后续阶段提供可直接执行的文件清单、协议、数据库迁移、页面结构、测试和实物验收步骤。

目标架构为双 BearPi：

- **环境 BearPi（BearPi A + E53_IA1）**：继续运行现有 SmartPet 环境固件，不修改 E53_IA1、SHT30、BH1750、GPIO9 补光灯、GPIO11 电机、GPIO3 按键、AUTO/MANUAL、Wi-Fi/TCP 和原协议。
- **GPS BearPi（BearPi B + E53-ST1 + L80-R）**：运行独立 GPS 固件，只采集并上报定位状态与有效经纬度。
- **Qt SmartPetSystem**：继续作为 TCP Server，多设备接收环境设备与 GPS 设备，分别展示环境与位置，并增加 GPS 历史记录和 Leaflet/OpenStreetMap 地图。

### 1.2 第一版必须实现

- GPS 设备在线/离线状态；
- 定位有效/无效状态（搜索卫星、已定位、暂无有效定位、设备离线）；
- 当前经度、纬度；
- 最近一次有效定位时间；
- 实时位置 Marker；
- SQLite 历史位置记录；
- 历史轨迹 Polyline；
- 地图缩放和拖动；
- 当前定位点与历史轨迹显示。

### 1.3 明确不实现

- 卫星数量；
- 海拔；
- 导航、路径规划；
- 语音播报；
- 云端定位服务；
- 手机 App；
- 与 GPS 无关的原有功能改造；
- 不引入 MQTT、云平台、付费地图 API；
- 不修改已验收的环境板固件或环境业务逻辑。

### 1.4 用户已确定的地图方案、最终宿主与阶段 1 核查结论

**最终地图宿主方案（2026-12-27 确认）：Qt Widgets + WebView2 + Leaflet + OpenStreetMap。**

- 用户已明确选择 Qt 页面嵌入 Leaflet + OpenStreetMap；地图宿主优先并最终验证为 **Windows WebView2**，不再将“Edge 独立窗口”作为正式方案。
- 当前 Qt 5.15.2 + MinGW 8.1.0 安装没有 `Qt5WebEngineWidgets`，Qt 官方 Windows 5.15.2 WebEngine 预编译包仅支持 MSVC2019；`QWebEngineView` 路线仍不可用，但**不采用 WebEngine，不更换 Qt 或编译器**。
- 独立 PoC `E:\yuwans QT\WebView2QtPoC` 已使用固定 Qt 5.15.2 + MinGW 8.1.0 + CMake 实际编译运行并通过（`PASS`）：WebView2 SDK `1.0.4443.33`、Evergreen Runtime `159.0.4402.78`、Qt Widgets 成功嵌入 WebView2、本地 HTML 加载、Qt↔JS 双向通信、3 组窗口缩放、关闭与资源释放正常。详见第 9.3 节与 PoC `REPORT.md`。
- MinGW 8.1.0 缺少 Windows SDK 的 `EventToken.h`，PoC 使用最小兼容 shim `third_party/webview2/include/EventToken.h` 定义标准 `EventRegistrationToken`；该 shim 是当前工具链实际编译所必需，后续 SmartPet 集成必须保留并记录来源/许可。
- **尚未完成、仍需后续阶段完成的工作**：SmartPet 工程内引入/固定 WebView2 SDK 文件与许可、本地 Leaflet JS/CSS/图片资源准备与许可、完整 GPS 页面及埋点/轨迹交互集成、OSM 瓦片加载与网络/署名验证、历史范围查询与 WebView2 桥接、双 BearPi 室外 GPS 实物联调。**PoC 通过只证明当前环境地图宿主可行，不代表 GPS 固件或实物联调通过。**
- 本报告相应章节已按最终宿主 WebView2 更新；PoC 源码/日志/截图位于独立 PoC 目录，SmartPetSystem 未引入 SDK 或代码。

---

## 2. 阶段 0 审计结论复核

### 2.1 工作区与报告

- 仓库：`E:/yuwans QT/SmartPetSystem`，分支 `main`，HEAD `c958186d90b5974eeca4a78cee9937d06c7a78ba`。
- `git status --short --branch` 与阶段 0 时一致，已有 13 个未提交修改、若干未跟踪目录；本次未覆盖或清理。
- 阶段 0 报告存在：`docs/reports/gps-stage0-source-audit.md`，大小 `53,130` 字节，SHA256 `E6B75B3C16742DED8C19D347A4D007C9E2FAEF6A0D2FEA5CDBDE411A36DBE439`（与上传 GitHub 的版本一致）。
- 根目录 `README.md` 不存在；按用户说明为用户主动删除，不恢复、不列为缺陷。

### 2.2 关键结论与当前源码逐项核对

| 阶段 0 结论 | 本次复核依据 | 结果 |
|---|---|---|
| Qt TCP Server → LF 分帧 → JSON 校验 → `DeviceService` 分发 | `qt_client/src/network/device_server.cpp`、`common/message_framer.cpp`、`common/protocol_codec.cpp`、`qt_client/src/services/device_service.cpp` | 一致 |
| 设备侧允许类型当前仅 `hello/heartbeat/telemetry/ack/status/event` | `common/protocol_codec.cpp:74-79` 的 `allowedTypes` | 一致 |
| `validateHelloPayload` 只接受 `all_in_one/environment_hub/feeder` | `common/protocol.cpp:183-221`，角色判断在 `:196-201` | 一致；GPS 必须扩展角色 |
| `DeviceSnapshot` 要求完整 mode/light/motor/thresholds/feeder | `common/protocol.cpp:127-181` 的 `DeviceSnapshot::fromJson` | 一致；GPS hello 需要兼容快照或专门扩展 |
| `hasFeeder` 使用 `capacity>0 || role != environment_hub` | `qt_client/src/database/device_repository.cpp:86` | 一致；新增 GPS 角色会被误判，必须修正 |
| 主设备按 `source=="hardware"` 选择/提升 | `qt_client/src/services/device_service.cpp:56-65`、`:381-390` | 一致；GPS 硬件可能抢占环境主设备，必须解耦 |
| 数据库只有 `CREATE TABLE IF NOT EXISTS`，`schema_version` 仅写入 1 | `qt_client/src/database/database.cpp:112-297`、`:277-278` | 一致；没有可执行的版本迁移分支 |
| 环境数据查询无 `device_id` 过滤 | `qt_client/src/database/environment_repository.cpp:33-72` | 一致；GPS 历史需要独立 repository 和按设备过滤 |
| 现有 E53_IA1 引脚：I2C1 GPIO15/16、灯 GPIO9、电机 GPIO11、按键 GPIO3 | `firmware/SmartPet/drivers/i2c_bus.c:16-19`、`light_driver.c:13`、`motor_driver.c:14`、`button_driver.c:13` | 一致 |
| SDK 有 E53-ST1/L80-R 驱动和示例；`E53ST1Data` 只有 `Longitude/Latitude` 两个 float | `C6_e53_st1_gps/include/E53_ST1.h:44-47`、`src/E53_ST1.c:219-227` | 一致；无 valid/altitude/satellites |
| `E53ST1ReadData` 调用 500 字节阻塞 `IoTUartRead`；SDK `uapi_uart_read` 忽略 timeout 并持锁忙等 | `hal_iot_uart.c:129-153`、`uart.c:659-684` | 一致；不能直接作为正式采集接口 |
| SDK ASIC 路径 UART2 pinmux 配置 GPIO6/7/8（GPIO7 RXD、GPIO8 TXD） | `uart_porting.c:126-163`、`iot_gpio_ex.h:251-278`；构建 flags 有 `-DBOARD_ASIC` | 一致 |
| E53-ST1 蜂鸣器 GPIO11 与环境板电机 GPIO11 冲突 | `C6_e53_st1_gps/src/E53_ST1.c:31, 92-95` 对 `motor_driver.c:14` | 一致；GPS 板必须独立或隔离 |
| 项目当前无地图组件/Qt WebEngine | `CMakeLists.txt:22`、`qt_client/CMakeLists.txt:46`、`resources.qrc`、源码检索 | 一致；本阶段进一步确认 Qt 安装本身也没有 WebEngine |
| 阶段 0 文件/源码结论与当前不一致项 | 本次复核未发现源码结论差异；只新增环境检查信息（见第 9 节） | **无矛盾，不修改阶段 0 报告** |

### 2.3 本次新增环境检查发现（不改变阶段 0 源码结论）

- Qt 安装：`D:/Qt/5.15.2/mingw81_64`，`QT_VERSION:5.15.2`，`QMAKE_SPEC:win32-g++`；编译器 `g++ 8.1.0`（x86_64-posix-seh）。
- `D:\Qt\5.15.2` 下仅 `mingw81_64`；`D:\Qt\Tools` 下仅 `mingw810_64`；无 MSVC Qt Kit。
- 已安装 `Qt5WebChannel`、`Qt5Location`、`Qt5Positioning`（DLL/头文件/CMake 配置均在），但**没有** `Qt5WebEngineWidgets`、`Qt5WebEngineCore`、`QtWebEngineProcess.exe` 或相应 CMake/头文件。
- 系统已安装 Edge：`C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe`（`159.0.4402.78`）；存在 `C:\Program Files (x86)\Microsoft\EdgeWebView\Application\159.0.4402.78` 运行时（`msedgewebview2.exe` 版本 `159.0.4402.78`，注册表 `pv=159.0.4402.78`）。
- 初次阶段 1 核查时，SmartPet 仓库和常见目录尚无 WebView2 SDK 文件；经用户批准后，已在独立 PoC 下载并固定 SDK `Microsoft.Web.WebView2 1.0.4443.33`，仅保存于 `E:\yuwans QT\WebView2QtPoC\third_party\webview2`（SmartPet 仓库仍未引入）。
- 独立 PoC 验证结果：**PASS**（Qt 5.15.2 + MinGW 8.1.0 + CMake 编译运行；嵌入、本地 HTML、Qt↔JS 双向通信、缩放、关闭释放均通过）；具体证据见 9.3 节。
- SmartPet 项目仓库中仍没有 Leaflet JS/CSS/图片资源；`resources.qrc` 当前只有 `style.qss`；完整 GPS 页面与 Leaflet 资源集成仍属阶段 2/4 待办，不能标记已完成。

---

## 3. 双 BearPi 总体架构图

```mermaid
flowchart LR
    subgraph ENV["环境 BearPi A（现有固件，不修改）"]
        IA1["E53_IA1: SHT30/BH1750<br/>GPIO9 灯 / GPIO11 电机 / GPIO3 按键"]
        ENVFW["SmartPet 环境固件<br/>role=environment_hub<br/>device_id=bearpi-hm-nano2-001"]
        IA1 --> ENVFW
    end

    subgraph GPS["GPS BearPi B（新增独立固件）"]
        ST1["E53-ST1 + L80-R<br/>UART2: GPIO7/8<br/>RST GPIO10 / EN GPIO13<br/>不初始化蜂鸣器 GPIO11"]
        UART["非阻塞 UART RX 回调<br/>环形缓冲 + NMEA 行解析"]
        GPSFW["GPS 固件<br/>role=gps_tracker<br/>device_id=bearpi-gps-001<br/>msg_type=gps"]
        ST1 --> UART --> GPSFW
    end

    AP(("手机热点 / 局域网"))
    subgraph QT["Qt SmartPetSystem（Qt 5.15.2 / MinGW 8.1.0 / Windows）"]
        SERVER["DeviceServer TCP Server<br/>192.168.43.4:45678"]
        FRAMER["MessageFramer<br/>protocol_codec 校验"]
        DS["DeviceService<br/>设备注册 / 在线状态 / seq"]
        GS["新增 GpsService<br/>状态与最新有效位置"]
        DB["SQLite<br/>environment_data / device_state<br/>新增 gps_location"]
        PAGE["新增 GPS 页面<br/>状态 / 坐标 / 历史表"]
        MAP["WebView2 嵌入 Leaflet + OpenStreetMap 页面<br/>（最终地图宿主，PoC PASS）"]
        ENVPAGE["原环境监测 / 控制 / 喂养页面<br/>目标仍为环境设备"]
        SERVER --> FRAMER --> DS
        DS -->|环境 telemetry/status/event| ENVPAGE
        DS -->|gps 消息| GS --> DB
        GS --> PAGE
        PAGE --> MAP
        GS --> MAP
    end

    ENVFW -->|"Wi-Fi TCP Client<br/>hello/heartbeat/telemetry/ack/status/event"| AP
    GPSFW -->|"Wi-Fi TCP Client<br/>hello/heartbeat/gps"| AP
    AP <-->|"Wi-Fi / TCP"| SERVER
    DB --> ENVPAGE
```

### 3.1 架构约束

1. 两台 BearPi 都连接同一个手机热点/局域网，Qt 作为唯一 TCP Server；两台设备各自建立独立 TCP 会话。
2. 环境 BearPi 的 `device_id`、`role=environment_hub`、现有消息类型、环境业务和引脚完全不变。
3. GPS BearPi 使用独立设备 ID（建议 `bearpi-gps-001`）和独立角色 `gps_tracker`，只发送 `hello`、`heartbeat`、`gps`。
4. GPS 设备不能被当作 `environment_hub`，不能进入环境 `telemetry` 解析/报警链路；不能成为环境主设备，也不能被判定为带喂食器。
5. GPS 数据链路：`L80-R → UART2 → GPS RX 回调/环形缓冲 → NMEA 逐行解析 → GPS 固件快照 → Wi-Fi/TCP → Qt DeviceServer/MessageFramer/protocol_codec → DeviceService 的 gps 分支 → GpsService → SQLite gps_location + GPS 页面 → WebView2 内嵌 Leaflet/OSM 地图`。
6. 环境数据链路与 GPS 数据链路只在 Qt 的 `DeviceService`/SQLite 连接层共享基础设施，不共享数据模型语义。
7. Qt 当前默认监听地址为 `192.168.43.4:45678`（工作区已有配置），演示时需确保电脑 WLAN 当前 IPv4 与 Qt 监听地址一致；热点变化后通过启动参数 `--host` 或配置更新，不把热点地址写死到固件默认报告中。

---

## 4. GPS UART/NMEA 采集方案

### 4.1 真实 SDK API 约束（阶段 0 已确认）

- `E53_ST1.c:51-98` 的 `GPSInit`/`E53ST1Init` 初始化 UART2（`WIFI_IOT_UART_IDX=2`，9600 8N1）、GPIO10/13，并把 **GPIO11 配置为 PWM3 蜂鸣器**。
- `E53_ST1.c:219-227` 的 `E53ST1ReadData` 调用 `IoTUartRead(2, gps_uart, 500)`；`hal_iot_uart.c:129-153` 调用 `uapi_uart_read`；`uart.c:659-684` 的 `uapi_uart_read` 忽略 `timeout`，在持锁状态下循环等待直到读取 500 字节。
- `uart.h:180-223` 提供 RX 条件回调 API：`uapi_uart_register_rx_callback(uart_bus_t bus, uart_rx_condition_t condition, uint32_t size, uart_rx_callback_t callback)`，回调类型 `void (*)(const void *buffer, uint16_t length, bool error)`，文档注明在中断上下文执行；条件包括 `UART_RX_CONDITION_FULL_OR_IDLE`、`UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA`、`UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE`。SDK 示例 `E1_sle_uart_client/sle_uart.c:87-93` 使用 `uapi_uart_init` + `uapi_uart_register_rx_callback(..., UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE, 1, handler)`。
- `uart.c:894-912` 的 `uart_init_check_params` 要求 `pins != NULL`、`rx_pin < PIN_NONE`、`tx_pin < PIN_NONE`；实际 UART2 引脚复用由 `uart_port_config_pinmux(UART_BUS_2)`（`uart_porting.c:139-163`，ASIC 分支）配置为 GPIO6/7/8，`uapi_uart_init` 的 pins 在底层用于参数校验，但 `uart_claim_pins` 忽略 pins 值并调用 pinmux。

### 4.2 GPS 板硬件初始化设计（独立 GPS 固件）

GPS BearPi 只初始化以下资源，**只初始化实际需要的硬件**：

| 资源 | 用途 | 初始化设计 |
|---|---|---|
| UART2 / GPIO7 RXD / GPIO8 TXD | L80-R NMEA 9600 8N1 | 独立 `gps_uart_init()` 调用 `uapi_uart_init(UART_BUS_2, ...)`；配置静态 RX buffer；注册 RX 回调；不使用 `E53ST1ReadData`/`IoTUartRead`；不调用环境板 I2C/灯/电机/按键初始化 |
| GPIO10 | E53-ST1 GPS_RST | GPIO 输出、初始低电平；保留初始化时序，不直接调用完整 `E53ST1Init` |
| GPIO13 | E53-ST1 GPS_EN | GPIO 输出、初始低电平；同上 |
| GPIO11 | E53-ST1 蜂鸣器 PWM3 | **GPS 固件不初始化 GPIO11、不调用 `E53ST1Init`**；第一版不需要蜂鸣器；避免与环境板电机引脚概念冲突，也避免 GPS 板无谓占用 PWM |
| E53-ST1 其他电源/接口 | 扩展板供电/天线 | 阶段 6 实物确认；源码审计无法确认物理连接（`BLOCKED-GPS-01`） |

> 关键约束：重新实现独立的 `gps_board_init()` / `gps_uart_init()` / `gps_uart_rx_isr()`，不修改 SDK 原文件，不调用会初始化 GPIO11 PWM 的 `E53ST1Init()`。GPS 固件不链接 `motor_driver.c`、`light_driver.c`、`i2c_bus.c`、`sht30_driver.c`、`bh1750_driver.c`、`button_driver.c`，从构建层面避免误初始化环境外设。

### 4.3 UART 非阻塞/有界读取方案

**正式方案：SDK RX 回调 + 固定环形缓冲 + 独立解析任务（不使用阻塞 `IoTUartRead`）**

1. `gps_uart_init()`：
   - `uart_attr_t attr = { .baud_rate = 9600, .data_bits = UART_DATA_BIT_8, .stop_bits = UART_STOP_BIT_1, .parity = UART_PARITY_NONE }`；
   - `uart_pin_config_t` 使用合法 TX/RX pin 值（对应 GPIO8 TXD / GPIO7 RXD；`cts_pin/rts_pin = PIN_NONE`）；
   - 静态 `uart_buffer_config_t` 提供 RX buffer（建议至少 256 字节，例如 512 字节）；
   - 调用 `uapi_uart_init(UART_BUS_2, &pin_config, &attr, NULL, &buffer_config)` 并检查返回值；失败时记录 `[GPS][ERROR] uart2 init failed`，设置状态 `unavailable`，不继续使用无效 UART；
   - `uapi_uart_unregister_rx_callback(UART_BUS_2)`（清残留）后调用 `uapi_uart_register_rx_callback(UART_BUS_2, UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE, 128, gps_uart_rx_isr)`，检查返回值；失败按初始化失败处理；条件/长度在实物调试时可调整（遵循有界回调原则，不能每次单字节过度中断）。
2. `gps_uart_rx_isr(const void *buffer, uint16_t length, bool error)`（中断上下文）：
   - 只做固定长度环形缓冲写入和计数：禁止 `printf`、`malloc`、`cJSON`、TCP/互斥量长操作；
   - `error == true` 时记录线路错误计数，仍可写入或丢弃当前块（建议丢弃并设置错误标志）；
   - 环形缓冲建议 1024~2048 字节，单次回调长度有界；若剩余空间不足，丢弃/覆盖策略必须明确并计数，不能无限增长；回调期间 SDK 文档提示后续数据可能丢弃，因此回调应尽量短；
   - 设置 `gps_rx_pending` 标志/轻量事件，唤醒 GPS 解析任务。
3. `gps_task` 每 20~50ms 非阻塞地取出环形缓冲，按 `\n` 切行；单次循环处理字节数/时间设上限，避免饿死其他任务；无数据时休眠 `osDelay`，不忙等。

**备用/禁止事项**：

- 不使用 `E53ST1ReadData`、`IoTUartRead` 或 `uapi_uart_read` 做 500 字节读取；SDK `uapi_uart_read` 的 timeout 被忽略，读取 1 字节在没有数据时同样会阻塞，不能当作有界读取；
- 不通过降低任务优先级来“掩盖”阻塞读取；任何无限阻塞都会影响 GPS 上报和看门狗/系统稳定性；
- 如实物发现 RX 回调条件不稳定，允许在独立任务内研究带硬件超时的 DMA/回调方案，但必须重新评审，不直接退回原 `IoTUartRead`。

### 4.4 NMEA 逐帧解析设计

使用独立纯 C 模块（建议 `gps_nmea.c/h`，不依赖 SDK/RTOS，便于宿主机单元测试）：

1. **缓冲区与分帧**：
   - GPS 任务维护行缓冲，最大长度建议 160 字节（NMEA 标准句远小于此，最大允许可设 256）；逐字节从环形缓冲取出；
   - 丢弃 `\r`，以 `\n` 作为帧结束；忽略空行/仅空白行；
   - 行超长时置 `overlong` 标志并丢弃到下一个 `\n`，自动恢复，不能阻塞环缓冲；
   - 只接受以 `$` 开头、`*HH` 结尾且校验和合法的句子；计算 `$` 与 `*` 之间所有字节 XOR，与两位十六进制校验和比较；校验失败丢弃并计数。
2. **支持的句子**：
   - 至少支持 `$GPRMC` 与 `$GNRMC`（将 talker ID `GP`/`GN` + `RMC` 识别为 RMC；实测 L80-R 默认 talker 后再决定是否需要其他 sentence；当前实测输出为 `BLOCKED-GPS-02`）；
   - 仅 RMC 第一版足够提供状态、经纬度；不要求卫星数/海拔；
   - RMC 字段数按 NMEA 0183 校验，至少检查字段 1~7 存在；字段 2 为定位状态 `A`（有效）/`V`（无效）；字段 3/4 为纬度 `ddmm.mmmm`/N/S；字段 5/6 为经度 `dddmm.mmmm`/E/W；
   - 字段解析使用受控十进制字符串转数值（检查数字、最多 4 位整数度+小数分、非有限/空字段拒绝），不依赖 locale 的 `atof` 或不受控 `strtod`。
3. **坐标转换和校验（必须遵守）**：
   - 纬度 `ddmm.mmmm`：`deg = floor(raw/100)`，`minutes = raw - deg*100`，`lat = deg + minutes/60`；若半球 `S` 取负；合法范围 `[-90, 90]`；
   - 经度 `dddmm.mmmm`：`deg = floor(raw/100)`，`minutes = raw - deg*100`，`lon = deg + minutes/60`；若半球 `W` 取负；合法范围 `[-180, 180]`；
   - 北纬/东经为正，南纬/西经为负（修复官方驱动忽略半球标志的问题）；
   - 使用 `double` 计算和保存，协议/数据库使用 double；显示层按 6~7 位小数格式化；
   - 明显无效值（纬度绝对值为 0 且经度绝对值为 0、非有限、超范围、非 `A` 状态）不得作为有效位置上报；
   - 例如 `3113.1234,N` 转换为约 `31.218723°`，`11403.1234,E` 转换为约 `114.052057°`；不得把 `ddmm.mmmm` 原始数值当作十进制度。
4. **不完整/异常报文**：
   - 收到一半句子、校验失败、字段缺失/非法、`V` 状态、未知 talker、超长行均不更新 `valid=true` 位置；
   - 保留最后有效位置作为历史状态，不将它当作新有效位置；仅输出 `valid=false` + 状态（及必要错误计数日志）；
   - 解析器计数器包括 `rx_bytes`、`sentence_ok`、`checksum_fail`、`overlong_drop`、`no_fix`、`bad_field`，仅用于串口诊断和调试，避免高频打印阻塞任务。

### 4.5 定位状态机

GPS 固件状态建议（枚举 `GpsFixState`）：

```text
UNAVAILABLE --(UART/初始化失败/恢复失败)--> 不可用
SEARCHING   --(RMC status=A 且坐标合法)--> FIXED
SEARCHING   --(RMC status=V 或一直无有效句子)--> 保持 SEARCHING / NO_FIX
FIXED       --(status=V / 校验失败 / 超过无新有效数据超时)--> NO_FIX / SEARCHING
NO_FIX      --(下一条合法 RMC status=A)--> FIXED
```

- 首次上电 UART 初始化成功后进入 `SEARCHING`（搜索卫星）；室内长时间无 `A` 句子是正常冷启动状态，不判定为硬件故障；
- `FIXED` 后以最近一条合法 `A` RMC 更新当前有效坐标；对连续有效句子可每 1 秒上报（参数可配）；
- 失去定位（`V` 或超过一个合理超时，例如 3~5 秒没有新的有效 RMC，具体值阶段 6 按 L80-R 输出频率调参）进入 `NO_FIX`；**不把最后有效坐标继续作为当前坐标发送为 `valid=true`**；最后有效坐标保留在 RAM/数据库用于历史展示；
- 恢复有效 RMC 后回到 `FIXED`，恢复正常上报；状态变化时可立即发一次 GPS 状态消息；
- `UNAVAILABLE` 只表示初始化/驱动不可用，与 `NO_FIX` 区分；两者都发送 `valid=false` + 对应 `status` 字段，Qt 映射到“暂无有效定位/搜索卫星”。

---

## 5. GPS 设备任务调度方案

### 5.1 任务划分

GPS 板固件建议使用以下任务/执行上下文（数字优先级语义与现有 SmartPet/LiteOS 保持一致：数字越大优先级越高；若阶段 2 核对 CMSIS 配置不同再调整，不直接假设）：

| 上下文 | 建议优先级/栈 | 职责 | 阻塞边界 |
|---|---|---|---|
| UART RX 回调（ISR） | 中断上下文 | 把 SDK 回调块写入固定环形缓冲，更新计数/标志 | 极短；不打印、不分配内存、不解析 NMEA |
| `SpGpsTask` | 优先级建议 22（低于网络任务 23；栈 8~10KB，阶段 2 实测调整） | 周期性取出环形缓冲，NMEA 逐行解析，更新 `GpsSnapshot`（互斥保护） | 每次处理有最大字节/时间预算，无数据 `osDelay(20~50ms)`；绝不调用阻塞 UART 读 |
| `SpNetworkTask` | 优先级 23（沿用现有网络任务风格；栈 10KB） | Wi-Fi STA/DHCP、TCP Client、hello/heartbeat/gps 发送、重连退避 | 仅网络任务允许进行现有 `sp_tcp_connect`/Wi-Fi 操作；发送使用现有有界 `sp_tcp_send`；不读取 UART |
| 启动入口 | 系统初始化阶段 | 初始化 GPIO10/13、UART2；创建任务；GPS 初始化失败不能终止网络任务 | 初始化失败记录状态，允许后续仅网络+invalid 上报或重试 |

### 5.2 避免相互阻塞的机制

1. **UART 中断 → 解析任务**：回调只写静态环形缓冲；即使长时间无 NMEA 数据，回调不触发也不会阻塞任何任务；解析任务按周期醒来检查缓冲，无数据即让出 CPU。
2. **解析任务 → 网络任务**：共享一个互斥量保护的 `GpsSnapshot`（`fix_state`、`valid`、`lat/lon`、`last_valid_uptime_ms`、`last_valid_timestamp`、`error counters`）；解析任务只写快照，网络任务只读快照（短临界区），不共享动态内存/TCP socket。
3. **网络任务发送策略**：
   - 建连后先发 `hello`（`seq=1`），随后按 `heartbeat_interval_ms` 发心跳，按约 1 秒周期发送最新 GPS 快照；
   - 仅在 `valid`/状态/坐标变化或周期到达时发送 GPS 消息；无定位时周期发送 `valid=false` 状态，以便 Qt 显示“搜索卫星/暂无有效定位”；
   - TCP 发送失败/断开时只丢弃当前待发网络帧，不阻塞 GPS 解析任务；沿用现有 Wi-Fi/TCP 重连和退避策略；重连成功后先 hello 再发送最新快照，不建立无限离线队列；
   - 网络任务 `sp_tcp_connect` 的阻塞连接目前存在于现有 SmartPet 网络任务（`smartpet_tcp.c:42-71`），不会影响 GPS 解析任务；GPS 报文积压时保留最新快照策略，防止 RAM 增长。
4. **故障隔离**：GPS 初始化失败/无定位/解析异常均只影响 GPS 状态；不修改环境板任务，也不让 GPS 任务优先级高于环境按键/采样/网络关键任务。若阶段 1 之后有人提出单板集成，必须重新评审 GPIO11 冲突和任务栈/优先级，不直接套用本方案。

---

## 6. GPS 通信协议草案

### 6.1 协议原则与兼容性

- 沿用 `smartpet/1.0`、TCP JSON 单行 LF 分帧、信封字段 `protocol/device_id/msg_type/seq/timestamp/source/payload`（与 `common/protocol.h/.cpp`、`protocol_codec.cpp` 和 `docs/protocol.md` 一致）。
- 现有环境消息 `hello/heartbeat/telemetry/ack/status/event` **字段、校验和语义全部不变**；只对设备侧 `msg_type` 白名单增加 `gps`，对 `hello` 角色白名单增加 `gps_tracker`。
- GPS 不使用环境 `telemetry`，不复用其温度/湿度/光照字段；GPS 消息不要求 ACK（现有协议仅命令需要 ACK；无需为周期上报增加额外 ACK 往返）。
- GPS `source` 固定为 `hardware`；模拟器 GPS 测试发送时固定 `simulation`，二者不混淆。
- GPS 消息 `timestamp` 使用现有 ISO-8601 格式；GPS 板无 RTC/NTP，沿用现有 uptime 生成方式（`1970-01-01T00:00:00.000Z + uptime`，见 `docs/protocol.md:29-31`、固件 `sp_protocol_format_timestamp`）。Qt 历史/轨迹以接收时刻 `received_at` 排序和显示，不伪造墙钟时间。

### 6.2 设备身份与 hello

建议新增 GPS 设备：

- `device_id`: `bearpi-gps-001`（可配置，独立于环境 `bearpi-hm-nano2-001`）
- `role`: `gps_tracker`（新增角色；需同步 `validateHelloPayload` 白名单与 `deviceRoleDisplayName`）
- `device_name`: `SmartPet GPS BearPi`
- `model`: `BearPi-HM Nano 2 + E53-ST1 (L80-R)`
- `firmware_version`: `0.1.0-gps`
- `capabilities`: `["heartbeat","gps"]`
- `state`: 为兼容现有 `DeviceSnapshot::fromJson`，发送一份合法默认快照（`mode:"manual"`、`light_on:false`、`motor_on:false`、默认 8 项 thresholds、`feeder:{present:false,capacity_g:0,stock_g:0}`）。Qt 侧必须根据 `role=gps_tracker`/capabilities 将 GPS 设备排除出环境/控制主设备选择；不能把这份占位快照当作 GPS 设备可控制环境执行器。

hello 示例（有效 JSON，无 request_id）：

```json
{
  "protocol": "smartpet/1.0",
  "device_id": "bearpi-gps-001",
  "msg_type": "hello",
  "seq": 1,
  "timestamp": "1970-01-01T00:00:12.000Z",
  "source": "hardware",
  "payload": {
    "device_name": "SmartPet GPS BearPi",
    "role": "gps_tracker",
    "model": "BearPi-HM Nano 2 + E53-ST1 (L80-R)",
    "firmware_version": "0.1.0-gps",
    "heartbeat_interval_ms": 2000,
    "capabilities": ["heartbeat", "gps"],
    "state": {
      "mode": "manual",
      "light_on": false,
      "motor_on": false,
      "thresholds": {
        "temp_low_c": 10, "temp_high_c": 30, "temp_hysteresis_c": 1,
        "humidity_low_pct": 25, "humidity_high_pct": 70, "humidity_hysteresis_pct": 5,
        "light_on_below_lux": 150, "light_off_above_lux": 300
      },
      "feeder": {"present": false, "capacity_g": 0, "stock_g": 0}
    }
  }
}
```

### 6.3 新增 `gps` 消息

信封沿用现有字段，`msg_type="gps"`，`payload` 定义为：

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `valid` | boolean | 是 | 是否为真实有效定位；由 NMEA RMC `A` 状态、校验和、范围校验共同决定，不能仅凭数值非零 |
| `status` | string | 是 | `"fixed"`、`"searching"`、`"no_fix"`、`"unavailable"`；`valid=true` 时必须为 `"fixed"` |
| `latitude` | number | `valid=true` 时必填 | 十进制度，范围 `[-90, 90]`；`valid=false` 时省略或为 null |
| `longitude` | number | `valid=true` 时必填 | 十进制度，范围 `[-180, 180]`；`valid=false` 时省略或为 null |

不发送 `altitude_m`/`satellites`（第一版明确不实现）；如未来新增，必须先在协议文档定义并按可选字段兼容。消息不含 `request_id`。

**有效定位示例：**

```json
{
  "protocol": "smartpet/1.0",
  "device_id": "bearpi-gps-001",
  "msg_type": "gps",
  "seq": 25,
  "timestamp": "1970-01-01T00:00:30.000Z",
  "source": "hardware",
  "payload": {
    "valid": true,
    "status": "fixed",
    "latitude": 22.543096,
    "longitude": 114.057865
  }
}
```

**无效定位（搜索卫星/未定位）示例：**

```json
{
  "protocol": "smartpet/1.0",
  "device_id": "bearpi-gps-001",
  "msg_type": "gps",
  "seq": 26,
  "timestamp": "1970-01-01T00:00:31.000Z",
  "source": "hardware",
  "payload": {
    "valid": false,
    "status": "searching"
  }
}
```

**失去定位/恢复示例：**

```json
{
  "protocol": "smartpet/1.0",
  "device_id": "bearpi-gps-001",
  "msg_type": "gps",
  "seq": 27,
  "timestamp": "1970-01-01T00:00:32.000Z",
  "source": "hardware",
  "payload": {"valid": false, "status": "no_fix"}
}
```

### 6.4 校验、序号与断线/重复处理

- `protocol_codec.cpp` 的 `decodeObject`：`allowedTypes` 增加 `"gps"`；`gps` 分支调用 `validateGpsPayload(payload, &error)`。空/未知 `status`、缺少布尔 `valid`、`valid=true` 但坐标缺失/非有限/越界、`valid=false` 却携带看似有效坐标（建议拒绝或忽略坐标）等均按 `INVALID_PAYLOAD` 拒绝该帧并记录协议日志；不关闭 TCP 连接。
- `seq` 继续由现有 `DeviceService::onMessageReceived` 按连接检查：正整数且严格大于该连接上次 `seq`；重复/乱序 `gps` 直接忽略；新 TCP 会话 `seq` 从 1 重新开始，`m_lastSeq` 按连接重置（现有 `device_service.cpp:229-243` 规则）。
- 断线/重连：GPS 固件沿用现有指数退避；重连后先 `hello`，再尽快发送当前 `GpsSnapshot`（首次有效前发送 `valid=false/status=searching`）；不重放旧会话队列；Qt 标记 GPS 设备离线时保留最后有效位置为历史/离线，不将旧位置显示为实时。
- 旧环境设备兼容：环境设备不发送 `gps`、不识别 `gps_tracker` 也不受影响；旧 `hello/heartbeat/telemetry/ack/status/event` 校验保持不变。
- 设备角色/能力识别：GPS 设备以 `role="gps_tracker"`（并在 hello capabilities 带 `"gps"`）识别；旧角色仍可连接；未知新角色只有在更新白名单后才接受。

---

## 7. Qt 设备管理扩展方案

### 7.1 预计修改的类、函数和文件

> 本阶段不修改，仅列出实施阶段 1/阶段 4 预计改动；均按最小改动原则，不重构原网络/环境服务。

| 文件/类 | 预计修改 | 目的 |
|---|---|---|
| `common/protocol.h` / `protocol.cpp` | 新增 `GpsData`（bool valid/status/lat/lon）、`validateGpsPayload`；`validateHelloPayload` 角色白名单加 `gps_tracker`（`:196-201`）；保留旧校验 | GPS 数据结构与协议校验 |
| `common/protocol_codec.cpp` | `decodeObject` 设备侧 `allowedTypes` 加 `gps`（`:74-79`）；新增 `msgType=="gps"` 校验分支 | 让 GPS 帧通过统一帧校验，同时不影响旧消息 |
| `qt_client/src/services/device_service.h/.cpp` | `onMessageReceived`（`:186-319`）增加 `gps` 分支，发 `gpsMessageReceived(deviceId, GpsData, source, receivedAt, rawTimestamp)`；`DeviceState` 可增加角色/能力辅助判断；`loadPersistedDevices`（`:32-68`）和 `handleHello`（`:320-393`）的主设备选择排除 `gps_tracker`，只有 `environment_hub`/`all_in_one` 等环境能力角色参与环境主设备 | 设备注册、角色分离、不抢占环境主设备、不进入遥测分支 |
| `qt_client/src/services/gps_service.h/.cpp`（新增） | 监听 `DeviceService::gpsMessageReceived`、`deviceStateChanged`、`deviceWentOffline`；维护每设备 `GpsDeviceState`（online、fix_status、valid、latest valid lat/lon、last valid received_at、last message time、error/log）；有效样本调用 `GpsRepository::addValidSample`；无效消息只更新状态/日志；启动时从历史表加载最近有效位置 | GPS 独立业务服务，不污染 `EnvironmentService` |
| `qt_client/src/database/gps_repository.h/.cpp`（新增） | `addValidSample`、`latestValid`、`queryTrack(deviceId, fromUtc, toUtc, limit)` | GPS 历史读取/轨迹查询 |
| `qt_client/src/database/database.cpp/.h` | 新增向前兼容迁移（见第 8 节）；不在旧表上 DROP/ALTER | 安全新增 `gps_location` |
| `qt_client/src/database/device_repository.cpp` | 修正 `:86` 的 `hasFeeder` 判断：仅显式喂食器角色/容量判定，GPS 恒为 false；旧角色行为保持 | 防止 GPS 被当作喂食器 |
| `qt_client/src/domain/domain.h/.cpp` | 增加 GPS 设备显示名称/状态枚举辅助（如 `gpsStatusDisplayName`），`deviceRoleDisplayName` 增加 `gps_tracker` | UI 中文显示 |
| `qt_client/src/app/app_context.h/.cpp` | 创建 `GpsRepository`、`GpsService`；在 `initialize` 中初始化并传给页面；保持环境服务/控制/喂养构造不变 | 依赖装配 |
| `qt_client/src/ui/main_window.cpp/.h` | 导航增加“宠物定位”入口，`m_stack` 增加 GPS 页面；保持原 6 页索引兼容（建议新页放在环境监测后，原功能页索引需统一更新或明确兼容策略）；连接 GPS 更新信号 | 页面入口与信号接线 |
| `qt_client/src/main.cpp` | `--page` 说明、`qBound(0, startPage, 6)`（若新页位于索引末尾）或统一页面枚举；保持默认启动页/旧参数兼容 | 启动页边界 |
| `qt_client/src/ui/gps_page.h/.cpp`（新增） | 独立 GPS 页面：在线状态、定位状态、经纬度、最近有效时间、WebView2 内嵌 Leaflet 地图、历史查询/轨迹表 | 用户功能页面 |
| `qt_client/src/ui/webview2_map_widget.h/.cpp`（新增） | 参考 PoC 实现 Qt Widgets 承载 WebView2 原生窗口：动态加载 x64 `WebView2Loader.dll`、手写 COM 回调、虚拟主机映射本地资源、Qt↔JS JSON 消息、缩放/关闭释放、WebView2 Runtime 缺失/页面失败提示 | 最终地图宿主封装 |
| `qt_client/resources/gps/...`、`resources.qrc`、`third_party/webview2/...` | 引入本地 `map.html/map.js/map.css` 与 Leaflet JS/CSS/图片/许可；固定 WebView2 SDK `1.0.4443.33` 的 `WebView2.h`、`EventToken.h` 兼容 shim、x64 `WebView2Loader.dll` 及 `LICENSE.txt`/`NOTICE.txt`；`qt_client/CMakeLists.txt` 添加 include 路径、运行期复制 loader/resources，不添加 Qt WebEngine/External Edge 依赖 | 构建与资源（阶段 2 待实施） |

### 7.2 主设备与环境设备隔离规则

1. **设备识别**：`DeviceService::DeviceState.role == "gps_tracker"` 且 hello capabilities 包含 `"gps"` 视为 GPS 设备；环境设备角色不变。
2. **主设备选择**：
   - 加载持久化设备：优先 `role=="environment_hub"`（硬件环境板），其次 `role=="all_in_one"`（模拟一体机）；**排除 `gps_tracker`**；没有环境/一体机时 `primaryDeviceId` 保持为空或按旧规则选择非 GPS 设备，GPS 页面不依赖 primary。
   - `handleHello`：仅环境能力角色（`environment_hub`/`all_in_one`）在硬件上线时参与原“hardware 提升”逻辑；`gps_tracker` 永远不触发主设备切换。
3. **能力判断**：`device_repository.cpp:86` 的 `hasFeeder` 改为显式 role/容量判断（`role=="all_in_one" || role=="feeder" || capacity>0` 且 GPS 为 false），避免影响顶栏/喂养页。
4. **消息路由**：
   - `telemetry` 仍只进入 `EnvironmentService`；
   - `gps` 只发 GPS 信号，日志类别 `gps`；GPS 的 `hello/heartbeat` 只用于设备注册/在线状态；
   - GPS 报文格式错误由 `protocol_codec` 拒绝或 `DeviceService` 记 GPS 协议错误，不触发 `telemetryRejected`/环境传感器异常告警；
   - 原有 `ControlService`/`FeedingService`/`CommandManager` 目标逻辑不变；不为 GPS 发送控制命令。
5. **重连/离线**：`DeviceService` 继续维护每连接 seq 和心跳超时；`GpsService` 收到 `deviceWentOffline` 只标记 GPS 在线状态 false，保留最后一次有效坐标和时间作为历史；新连接收到新 `gps` 后更新，不把离线前坐标当作实时新坐标。

---

## 8. SQLite 表结构和迁移方案

### 8.1 新表 DDL 草案

```sql
CREATE TABLE IF NOT EXISTS gps_location (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    device_id TEXT NOT NULL,
    valid INTEGER NOT NULL DEFAULT 1 CHECK(valid IN (0, 1)),
    latitude REAL NOT NULL CHECK(latitude >= -90.0 AND latitude <= 90.0),
    longitude REAL NOT NULL CHECK(longitude >= -180.0 AND longitude <= 180.0),
    device_timestamp TEXT,
    received_at TEXT NOT NULL,
    source TEXT NOT NULL CHECK(source IN ('simulation', 'hardware'))
);

CREATE INDEX IF NOT EXISTS ix_gps_location_device_time
    ON gps_location(device_id, received_at, id);

CREATE INDEX IF NOT EXISTS ix_gps_location_time
    ON gps_location(received_at, id);
```

设计说明：

- 第一版不包含 `altitude_m`/`satellites`（按本阶段要求不实现）；未来如需增加，使用下一版本事务迁移 `ALTER TABLE ... ADD COLUMN`，不修改现有表。
- `valid` 字段按任务书要求显式保留；业务规则：**仅 `valid=1` 的有效位置写入 `gps_location`**；无效定位只更新 `GpsService` 内存状态、设备日志和页面状态，不写入有效轨迹表；因此表中默认均为 1，后续如需保存无效状态历史应新建独立状态日志表，不混入有效轨迹。
- `device_timestamp` 可空（设备 uptime 时间格式），`received_at` 必填（Qt 接收时间）；历史排序/轨迹以 `received_at`、`id` 为准。
- 第一版 `source` 允许 simulation/hardware；GPS 硬件固定 `hardware`，模拟器测试固定 `simulation`。
- 同一设备短时间重复坐标（静止）可保留原始有效记录；地图显示层可做连续相同点合并/去重，但不删除数据库原始有效记录。

### 8.2 索引与查询方式

- 最新有效位置：`SELECT ... FROM gps_location WHERE device_id=? AND valid=1 ORDER BY received_at DESC, id DESC LIMIT 1`；使用 `ix_gps_location_device_time`。
- 历史轨迹：`WHERE device_id=? AND valid=1 AND received_at >= ? AND received_at <= ? ORDER BY received_at ASC, id ASC LIMIT ?`；建议最大返回 5000 条（可配置），按时间范围/设备过滤，查询结果按时间升序供 Leaflet Polyline。
- 历史表格可按时间倒序/筛选；避免每秒全量刷新：写入只做单行 INSERT；UI 仅在 GPS 周期消息/历史范围变化时增量更新或按 1s 节流查询，不查询全表，不在每个 GPS 采样点重建全量轨迹。
- 重复序号/重复消息：`DeviceService` 的 `seq <= m_lastSeq[connId]` 规则在入口丢弃；`gps_location` 不存 `seq`，不建跨会话唯一约束（新会话 seq 会重置）；相同坐标不同接收时间允许保存。

### 8.3 安全、可重复的迁移方案

当前局限：`DatabaseManager::initializeSchema`（`database.cpp:112-297`）只在单事务中执行 `CREATE TABLE IF NOT EXISTS` 和 `INSERT OR IGNORE schema_version(version) VALUES(1)`；没有读取版本、条件升级或失败回滚后的版本管理。

建议迁移方案（阶段 2 实现，不在本阶段执行）：

1. **保持现有基础建表幂等**：`initializeSchema` 继续负责创建原有 10 张业务表和 `schema_version`（不修改旧表结构），确保新库和旧库都有基础 schema。
2. 新增 `DatabaseManager::migrateSchema`（或 `ensureGpsSchema`）在 `AppContext::initialize` 打开数据库并完成基础 schema 后调用：
   - 读取 `SELECT COALESCE(MAX(version),0) FROM schema_version` 得到当前版本；
   - 目标版本 `2`；
   - 若当前版本 `< 2`：在单独事务中执行 `CREATE TABLE IF NOT EXISTS gps_location ...` + 两个 `CREATE INDEX IF NOT EXISTS ...`，成功后 `INSERT OR IGNORE INTO schema_version(version) VALUES (2)` 并提交；任意语句失败则 ROLLBACK 并返回错误，不继续启动（或明确提示迁移失败，不静默使用半迁移库）；
   - 若当前版本 `>= 2`：不做任何 DDL 写入，直接返回；
   - 未来版本采用同样“读取版本 → 仅执行新增迁移步骤 → 事务提交 → 记录版本”的链式方式。
3. **旧库数据保护**：
   - 不 `DROP`、不重建、不 `DELETE`、不对旧表做破坏性 `ALTER`；迁移只新增 GPS 表和索引；
   - 旧库中已有的 `environment_data`、`feeding_record`、`feeding_plan`、`device_state`、`control_log`、`device_log`、`alarm_record`、`pet_info` 等保持不变；
   - 迁移前阶段 2 集成测试用临时数据库复制 v1 旧库，插入代表性环境/喂食/设备数据，迁移后断言所有旧表行数/关键字段不变，`gps_location` 表存在且新样本可写入；重复执行迁移断言幂等；
   - `PRAGMA foreign_keys`、`busy_timeout` 已在 `DatabaseManager::open` 设置（`database.cpp:43-56`），迁移保持事务和参数化查询；不实际在阶段 1 创建或修改任何 `smartpet.db`。

---

## 9. Qt WebEngine / WebView2 兼容性核查结果

### 9.1 实际环境检查（只读）

| 检查项 | 实际结果 |
|---|---|
| Qt 版本/前缀 | `D:/Qt/5.15.2/mingw81_64`；`qmake -query`：`QT_VERSION:5.15.2`、`QMAKE_SPEC:win32-g++`、`QT_INSTALL_PREFIX:D:/Qt/5.15.2/mingw81_64` |
| Qt 5.15.2 安装目录 | `D:\Qt\5.15.2` 下只有 `mingw81_64`；无其他 Qt 版本或 MSVC Qt 安装 |
| 编译器 | `D:\Qt\Tools\mingw810_64\bin\g++.exe`：`g++ (x86_64-posix-seh-rev0, Built by MinGW-W64 project) 8.1.0` |
| CMake | `3.31.6-msvc6`（可用 `MinGW Makefiles` 生成器，编译器仍为上述 MinGW 8.1.0） |
| 项目 CMake | `CMakeLists.txt:22`：`find_package(Qt5 5.15 REQUIRED COMPONENTS Core Gui Widgets Network Sql Test)`；`qt_client/CMakeLists.txt:46` 仅链接 `Core Gui Widgets Network Sql` |
| `Qt5WebEngineWidgets` CMake 配置 | `D:\Qt\5.15.2\mingw81_64\lib\cmake\Qt5WebEngineWidgets\Qt5WebEngineWidgetsConfig.cmake` **不存在** |
| WebEngine DLL/库/头文件 | `bin` 下无 `Qt5WebEngine*.dll`、无 `QtWebEngineProcess.exe`；`include` 下无 `QtWebEngineWidgets`/`QtWebEngineCore`；`lib/cmake` 下无 `Qt5WebEngine*`；仅看到 `translations/qtwebengine_*.qm` 和 doc 配置残留 |
| 已存在的相关模块 | `Qt5WebChannel`（DLL/lib/headers/CMake）、`Qt5Location`、`Qt5Positioning` 存在，但项目当前未使用；`QtWebEngine` QML 模块未安装 |
| WebView2 Runtime | 已安装 Evergreen Runtime `159.0.4402.78`：`C:\Program Files (x86)\Microsoft\EdgeWebView\Application\159.0.4402.78\msedgewebview2.exe`（版本 `159.0.4402.78`）；注册表 `HKLM\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-...}` 的 `pv=159.0.4402.78` |
| WebView2 SDK | 阶段 1 初次核查时本机未安装；经用户批准后，独立 PoC 已下载并固定 `Microsoft.Web.WebView2 1.0.4443.33`，仅存放于 `E:\yuwans QT\WebView2QtPoC\third_party\webview2` |
| MinGW WebView2 相关头文件 | 有 `windows.h`、`objbase.h`、`ole2.h`、`oaidl.h`、`ocidl.h`、`unknwn.h`、`rpc.h`、`wrl.h`、`wrl/client.h`、`sal.h`；缺 `wrl/event.h`、`wrl/implements.h`、WIL `wil/com.h`、Windows SDK `EventToken.h`；`_mingw.h` 提供 `__CRT_UUID_DECL`/`__uuidof` 模板模拟 |

### 9.2 Qt WebEngine 结论

1. **当前 Qt 5.15.2 + MinGW 8.1.0 不能使用 `Qt5WebEngineWidgets`/`QWebEngineView`**：本地安装没有该模块，项目 CMake 也没有该组件。
2. 官方 Qt 5.15.2 在线仓库目录中 `qtwebengine` 的 Windows 预编译包只提供 `win64_msvc2019_64` 和 `win32_msvc2019`；Qt WebEngine 平台说明要求 Windows 使用 Visual Studio 2017+（MSVC）等工具链，MinGW 不是官方支持的 WebEngine 编译器。
3. 任务约束禁止为了 WebEngine 更换 Qt 版本或编译器；`QWebEngineView` 路线仍标记为 `BLOCKED-QT-WEBENGINE`，但**用户已确定不采用该路线，最终地图宿主为 WebView2**。
4. `Qt5WebChannel` 虽已安装，但最终方案不依赖 `QWebChannel` 与 `QWebEngineView`；WebView2 使用原生 `PostWebMessageAsJson`/`WebMessageReceived` 消息通道。

### 9.3 WebView2 PoC 实测结果（2026-12-27，独立目录）

PoC 路径：`E:\yuwans QT\WebView2QtPoC`；验证报告：`E:\yuwans QT\WebView2QtPoC\REPORT.md`。**PoC 结论：`PASS`。** 本 PoC 仅在独立目录运行，未修改 `SmartPetSystem`、未安装系统软件、未修改系统环境变量。

#### 9.3.1 固定环境与实际版本

| 项目 | 实测值 |
|---|---|
| Qt | `5.15.2`，`D:\Qt\5.15.2\mingw81_64` |
| 编译器 | MinGW `g++ 8.1.0`（`x86_64-w64-mingw32`，`D:\Qt\Tools\mingw810_64`） |
| CMake | `3.31.6-msvc6`，`MinGW Makefiles` |
| WebView2 SDK | `Microsoft.Web.WebView2` `1.0.4443.33`（NuGet 原始 `.nupkg` 与 `LICENSE.txt`/`NOTICE.txt` 已保留在 PoC `third_party/webview2/`） |
| WebView2 Runtime | Evergreen `159.0.4402.78`（实际返回 `version=159.0.4402.78`） |
| 系统架构 | Windows NT `10.0.26300.0`，`AMD64` |

#### 9.3.2 编译与兼容实现

- 使用固定 Qt 5.15.2 + MinGW 8.1.0 + CMake 完成实际编译：`CONFIGURE_EXIT=0`、`BUILD_EXIT=0`，生成 `build\WebView2QtPoC.exe`（325,359 字节）并复制 x64 `WebView2Loader.dll`（195,440 字节）和本地 HTML 资源。
- `WebView2.h`（SDK 原文件，未修改）在当前 MinGW 8.1.0 下可编译；PoC 通过 `LoadLibraryW` + `GetProcAddress` 动态加载 x64 `WebView2Loader.dll` 的 `CreateCoreWebView2EnvironmentWithOptions` 与 `GetAvailableCoreWebView2BrowserVersionString`，未依赖 MSVC `.lib`/WRL event/WIL。
- 手写 COM 事件处理器实现 `QueryInterface/AddRef/Release` 与 `ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler`、`ICoreWebView2CreateCoreWebView2ControllerCompletedHandler`、`ICoreWebView2WebMessageReceivedEventHandler`、`ICoreWebView2NavigationCompletedEventHandler`，使用 SDK 头文件中的 `IID_*` 常量；不依赖 `wrl/event.h`、`wrl/implements.h`、WIL。
- **`EventToken.h` 兼容 shim 的必要性**：WebView2 SDK 的 `WebView2.h` 包含 Windows SDK 头文件 `"EventToken.h"`，但当前 MinGW 8.1.0 的 `x86_64-w64-mingw32\include` 中没有该文件，首次实际编译报错 `fatal error: EventToken.h: No such file or directory`。PoC 在 `third_party/webview2/include/EventToken.h` 提供最小兼容 shim，仅定义标准 `typedef struct EventRegistrationToken { __int64 value; } EventRegistrationToken;`；未修改 SDK 原始 `WebView2.h`、未安装 Windows SDK。后续 SmartPetSystem 若采用 WebView2，**必须保留该兼容 shim 或等价的标准类型定义，并在第三方许可/来源说明中记录**，否则当前 MinGW 8.1.0 无法编译。

#### 9.3.3 运行验证

自动测试 (`--auto`) 实际结果（`poc_result.txt` / `poc_run.log`）：

- `RUN_EXIT=0`，`result=PASS`，`exitCode=0`；
- `controllerReady=true`、`localHtmlJsReady=true`、`hostToJsMessageSent=true`、`jsToHostPongReceived=true`、`jsPongEchoMatch=true`；
- `distinctBoundsSizes=3`、`jsResizeEvents=3`；`failure=` 为空。

关键证据：

1. **Qt Widgets 嵌入 WebView2**：`CreateCoreWebView2EnvironmentWithOptions`、`CreateCoreWebView2Controller` 均返回 `0x00000000`；控制器成功创建，`CONTROLLER_READY`；原生子窗口放入 `QWidget` 容器（容器设置 `Qt::WA_NativeWindow`，以 `winId()` 的 HWND 作为父窗口）。
2. **本地 HTML 加载**：通过 `ICoreWebView2_3::SetVirtualHostNameToFolderMapping(L"smartpet.local", resources, ALLOW)` 映射本地目录，`Navigate` 到 `https://smartpet.local/index.html`；`NAVIGATION_COMPLETED success=true web_error_status=0`；JS 成功执行并发送 `jsReady`，标题/URL 为 `WebView2 Qt PoC` / `https://smartpet.local/index.html`。
3. **Qt↔JS 双向通信**：
   - Qt→JS：`PostWebMessageAsJson` 发送 `{"type":"hostPing","value":"ping-from-qt-12345","seq":1}`（返回 `0x00000000`）；
   - JS→Qt：`window.chrome.webview.postMessage` 返回 `{"type":"jsPong","echo":"ping-from-qt-12345",...}`；Qt `add_WebMessageReceived` + `get_WebMessageAsJson` 接收并校验 `echoOk=true`。
4. **窗口缩放**：`resizeEvent` 调用 `put_Bounds`，测试三次有效尺寸并收到 JS `resize`：
   - `960×669` → JS `inner 640×446`
   - `1120×749` → JS `inner 747×500`
   - `820×569` → JS `inner 547×380`
5. **关闭与资源释放**：自动测试关闭窗口后日志依次出现 `CLOSED_AND_RELEASED`、`DESTRUCTOR completed`、`POC_WINDOW_DESTROYED`；`ICoreWebView2Controller::Close()`、settings/webview/controller 释放、`FreeLibrary` 和 COM `CoUninitialize` 路径均执行，退出码 `0`，无 `WebView2QtPoC.exe` 残留进程。
6. **手动可视化验证**：不带 `--auto` 启动后窗口内可见 WebView2 本地 HTML 页面、状态“收到 Qt 消息，正在回传响应”和 JS 通信日志，截图 `E:\yuwans QT\WebView2QtPoC\poc_screenshot.png`；手动关闭窗口退出码 `0`。

#### 9.3.4 PoC 边界与未覆盖项

- PoC 仅验证地图宿主在当前机器固定工具链下的嵌入、本地 HTML、基础 JSON 消息、缩放和关闭释放；**未验证**高 DPI 极端场景、网络代理/OSM 瓦片访问、Leaflet 地图 Marker/Polyline/缩放拖动的完整页面、长时间稳定性、另一台电脑缺少 WebView2 Runtime 时的安装/引导。
- PoC 未接入 SmartPetSystem；未修改环境板/GPS 固件、数据库或协议；**不能据此将 GPS 实物功能标记为通过**。

### 9.4 最终地图宿主结论

**采用 Qt Widgets + WebView2 + Leaflet + OpenStreetMap。** `QWebEngineView` 不可用且不采用；Edge 独立窗口不再作为正式方案；纯 Qt `QPainter` 仅保留为极端无 WebView2 运行时的降级讨论，不作为当前交付路线。后续阶段在 SmartPetSystem 内引入固定版本 WebView2 SDK 文件/许可、`EventToken.h` shim、x64 `WebView2Loader.dll` 和本地 Leaflet 资源，并完成完整 GPS 页面及历史/轨迹交互后再做最终验收。

---

## 10. Leaflet + OpenStreetMap 页面方案

### 10.1 总体设计：WebView2 承载本地 Leaflet 页面

地图渲染页面统一为本地静态 HTML/JS/CSS，后续放入 SmartPetSystem 的 `qt_client/resources/gps/`：

- `map.html`：地图容器、状态浮层、版权署名；
- `leaflet/`：本地打包的 Leaflet JS/CSS/图片（MIT/BSD 类许可，保留 LICENSE；**当前 SmartPet 仓库没有这些文件，阶段 2 需用户批准后引入，本轮 PoC 未安装**）；
- `map.js`：初始化 Leaflet 地图、Marker、Polyline、状态更新接口；
- `map.css`：地图及状态样式。

Qt 侧由 `WebView2MapWidget` 封装 WebView2 宿主，并通过消息桥向地图页面提供：

- 当前设备在线状态；
- 定位状态（搜索卫星/已定位/暂无有效定位/设备离线）；
- 当前有效经纬度（仅当 valid=true）；
- 最近一次有效定位接收时间；
- 历史轨迹点数组（`received_at, latitude, longitude`）；
- 地图操作 `setCurrentPosition`、`setTrack`、`setStatus`、`fitTrack`。

### 10.2 最终地图宿主：Qt Widgets + WebView2 + Leaflet + OSM

该路线已通过独立 PoC `E:\yuwans QT\WebView2QtPoC` 实测（`PASS`，详见 9.3 节）；PoC 的关键实现将作为 SmartPet 集成参考：

1. **窗口承载**：`QWidget` 容器设置 `Qt::WA_NativeWindow`，通过 `winId()` 得到原生 HWND；动态加载 x64 `WebView2Loader.dll`，调用 `CreateCoreWebView2EnvironmentWithOptions` → `ICoreWebView2Environment::CreateCoreWebView2Controller(hwnd, ...)`；WebView2 原生子窗口覆盖容器区域，Qt 不再在该区域绘制。
2. **COM 兼容层**：使用 WebView2 SDK `WebView2.h` 的 C++ COM 接口；手写 `ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler`、`ICoreWebView2CreateCoreWebView2ControllerCompletedHandler`、`ICoreWebView2WebMessageReceivedEventHandler`、`ICoreWebView2NavigationCompletedEventHandler` 的 `QueryInterface/AddRef/Release/Invoke`，避免依赖 MinGW 8.1.0 缺失的 `wrl/event.h`/WIL。
3. **SDK 版本与 shim**：固定 `Microsoft.Web.WebView2` `1.0.4443.33`；x64 `WebView2Loader.dll` 随 exe 目录部署；保留 `LICENSE.txt`、`NOTICE.txt`、`.nuspec`；必须保留 `EventToken.h` 兼容 shim（定义标准 `EventRegistrationToken`），否则当前 MinGW 8.1.0 编译 `WebView2.h` 会因缺 Windows SDK `EventToken.h` 失败。
4. **本地页面映射**：使用 `ICoreWebView2_3::SetVirtualHostNameToFolderMapping(L"smartpet.local", resourcesDir, COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW)`，加载 `https://smartpet.local/map.html`；Leaflet 资源全部本地化，OSM 瓦片直接由 WebView2 访问公网 `https://tile.openstreetmap.org/{z}/{x}/{y}.png`。
5. **数据通道**：JS→Qt 使用 `window.chrome.webview.postMessage(...)`，Qt 通过 `add_WebMessageReceived` + `get_WebMessageAsJson` 接收；Qt→JS 使用 `PostWebMessageAsJson(...)`，JS 通过 `window.chrome.webview.addEventListener("message", ...)` 接收。不使用字符串拼接 `ExecuteScript` 作为主更新通道。
6. **缩放**：`QWidget::resizeEvent` 中取容器客户区 `GetClientRect`，调用 `ICoreWebView2Controller::put_Bounds`；PoC 已实测 3 组尺寸变化并收到 JS `resize` 事件。高 DPI 缩放策略需在 SmartPet 完整页面集成时继续实测（PoC 未覆盖极端 DPI）。
7. **关闭与资源释放**：`shutdown()` 按顺序 `put_IsVisible(FALSE)` → `ICoreWebView2Controller::Close()` → 释放 settings/webview/controller → `FreeLibrary` → 按配对情况 `CoUninitialize()`；异步创建回调通过 `QPointer` 和 closing 标志防止访问已销毁控件。PoC 已实测退出码 0 并记录 `CLOSED_AND_RELEASED`/`DESTRUCTOR completed`。
8. **运行时前置条件**：目标机器必须安装 WebView2 Evergreen Runtime（当前测试机为 `159.0.4402.78`）；应用启动时应检测（注册表 `pv` 或 `GetAvailableCoreWebView2BrowserVersionString`），缺失时提示安装 Evergreen Bootstrapper/引导下载，不静默崩溃。官方文档明确生产应用只能依赖 WebView2 Runtime，而不是 Edge Stable 浏览器。

**优点：** Qt 主窗口内真正嵌入 Leaflet/OSM；保留缩放、拖动、Marker、Polyline；固定 Qt 5.15.2 + MinGW 8.1.0 可编译运行，无需更换工具链或引入 Qt WebEngine；PoC 已实测通过。

**注意事项：** SmartPet 后续集成仍需引入固定版本 SDK/许可/shim、Leaflet 资源准备、OSM 网络与署名、其他机器 Runtime 检测；WebView2 Runtime 自动更新或固定版本策略需后续明确；不得宣称 PoC 已覆盖完整 GPS 页面。

### 10.3 后续完整 Leaflet 页面与数据交互集成设计

以下工作在阶段 2/4 实施，本轮 PoC 未完成：

- 准备并固定本地 Leaflet 发行文件（JS/CSS/图片 + 许可文件），放入 `qt_client/resources/gps/leaflet/`；创建 `map.html/map.js/map.css`，保留 `L.control.attribution` 显示 `© OpenStreetMap contributors` 链接；不预取/离线下载瓦片。
- 页面 `map.js` 初始化 `L.map`、OSM tileLayer、markerLayer、polylineLayer；接收 Qt 的 `gpsState`/`track` 消息，仅更新 Marker/Polyline/状态 DOM，不调用 `location.reload()` 或重新导航。
- 首次加载握手：JS 初始化完成后发送 `{"type":"mapReady"}`（可由页面加载完成事件或首个脚本发送）；Qt `WebView2MapWidget` 保存 `m_mapReady` 标志和 `GpsService` 最新快照，收到 `mapReady` 后立即 `PostWebMessageAsJson` 推送当前状态 + 历史轨迹；页面 ready 之前的 GPS 更新只更新缓存，不丢失。
- 历史范围查询：用户在 GPS 页面修改时间范围/点击查询 → `GpsRepository::queryTrack` 返回有效轨迹 → Qt 发送 `{"type":"track",...}`；JS `polyline.setLatLngs` 更新，不重建页面。
- 无效定位：`valid=false` 的 GPS 消息不产生坐标 Marker 移动；可保留上次有效点/轨迹为灰色“上次有效位置（历史）”，状态区域明确显示搜索卫星/暂无有效定位；设备离线时同样以灰色历史显示并显示“设备离线”，不当作实时位置。
- 异常降级：WebView2 Runtime 缺失、`WebView2Loader.dll` 加载失败、导航失败/页面崩溃时，`WebView2MapWidget` 显示错误提示；GPS 页面原生状态/坐标/历史表仍正常工作；提供“重试地图”按钮，不拖垮 Qt 主窗口。
- 安全设置：关闭 DevTools/默认右键菜单/状态栏，开启 WebMessage；限制导航仅允许本地 `smartpet.local`（外部链接由 Qt 打开或拒绝）；拒绝不需要的定位/摄像头/下载权限；WebView2 用户数据目录放在 `QStandardPaths::AppLocalDataLocation/WebView2UserData`（PoC 已验证该路径可用）。

### 10.4 Edge 独立窗口与纯 Qt 降级方案状态

- **Edge 独立窗口**：不再作为正式方案；本轮不设计/不实施本地 HTTP 地图服务或外部浏览器窗口。若某台目标机器缺少 WebView2 Runtime，第一版优先提示安装 Runtime；是否允许临时外部浏览器仅作为上线前运维问题处理，不纳入功能验收。
- **纯 Qt `QPainter` 降级**：仅作为无 WebView2 能力时的应急备选记录，不替代用户确认的 Leaflet + WebView2 方案，不作为当前交付路线。

### 10.5 Qt ↔ 地图页面数据交互详细约定

WebView2 方案下页面状态模型统一：

```json
{
  "device_id": "bearpi-gps-001",
  "online": true,
  "fix_status": "fixed",
  "valid": true,
  "latitude": 22.543096,
  "longitude": 114.057865,
  "last_valid_at": "2026-12-27T08:00:00.000Z",
  "received_at": "2026-12-27T08:00:00.100Z",
  "track": [
    {"received_at": "2026-12-27T07:59:58.000Z", "latitude": 22.543010, "longitude": 114.057800},
    {"received_at": "2026-12-27T08:00:00.100Z", "latitude": 22.543096, "longitude": 114.057865}
  ]
}
```

- `fix_status`/`valid` 由 Qt `GpsService` 按协议与设备在线状态映射；无效时 `valid=false`，`latitude/longitude` 不参与当前 Marker 定位；`track` 只包含数据库有效历史点；
- 初次加载：JS `initMap()` 创建 `L.map`、OSM tileLayer、markerLayer、polylineLayer、attribution 控件；设置默认中心（无位置时用可配置默认视图，如中国中心/缩放 4，不伪造宠物位置）；调用 `renderState(snapshot)`；
- 更新：JS `updatePosition(snapshot)` 仅 `marker.setLatLng`/`polyline.setLatLngs`；无有效定位时隐藏当前 Marker（或改灰色历史 Marker，并在图例标明“上次有效位置”）；设备离线时灰色显示最后点并显示离线状态；用户正在拖动/缩放时不自动重置视图；
- 页面就绪前数据：Qt `GpsService` 持有最新值；WebView2 页面加载完成后 JS 发送 `mapReady`，Qt 通过 `PostWebMessageAsJson` 主动推送最新快照 + 历史轨迹；`mapReady` 之前的 GPS 更新仅更新缓存，不丢失；不采用外部 Edge 轮询方案；
- 避免每次刷新整页：只用 JS API 更新 Marker/Polyline/状态 DOM；历史范围变化才重新查询数据库并更新 Polyline；不 `location.reload()`；不重建 Leaflet map 实例。

### 10.6 OpenStreetMap 使用与部署注意事项

依据 OpenStreetMap Foundation 官方 Tile Usage Policy（`https://operations.osmfoundation.org/policies/tiles/`）和 Attribution Guidelines（`https://osmfoundation.org/wiki/Licence/Attribution_Guidelines`）核查：

1. **瓦片 URL**：使用 HTTPS 的 `https://tile.openstreetmap.org/{z}/{x}/{y}.png`；不要使用 `http://` 或随意替换子域名；瓦片 URL/供应商应可配置，避免硬编码。
2. **版权署名**：地图必须显示可见的 `© OpenStreetMap contributors`（典型在右下角，不可隐藏/置于 UI 后面），并链接到 `https://www.openstreetmap.org/copyright`；Leaflet 的 attribution 控件保留，不关闭；应用“关于/数据许可”也可提供链接。
3. **公共瓦片不是无限生产 API**：`tile.openstreetmap.org` 由捐款/赞助维护、`best-effort` 无 SLA，可能限流或封禁；仅用于课程演示和普通交互式浏览；若访问量大、商业或需要稳定服务，改用自托管瓦片或明确允许的第三方/商业提供商，不得将公共瓦片描述成无限制生产级 API。
4. **网络与缓存**：底图必须联网；课程演示时手机热点需能为电脑提供互联网访问（GPS 本身只靠卫星，不依赖互联网；热点只负责两块 BearPi 与 Qt 的局域网通信）。尊重 HTTP 缓存头（或至少缓存 7 天），不要用 `Cache-Control: no-cache` 等禁用缓存；重复查看使用浏览器缓存，不绕过。
5. **禁止批量/离线下载**：不得预取/爬取/下载城市/大范围/多层级瓦片，不得构建 `.mbtiles`/瓦片压缩包，不得提供“下载离线地图”功能；如确需离线底图，需自建瓦片服务或使用允许离线/预取的服务并另行设计。
6. **请求标识**：WebView2/Chromium 宿主中应保留正常的 User-Agent/Referer 行为，按需设置明确的应用标识，不伪装浏览器/其他应用，不剥除 Referer 或设置 `no-referrer` Referrer-Policy；课程演示时确认实际请求头与署名正常。
7. **隐私**：使用 OSM 瓦片服务适用其隐私政策；不要把 Wi-Fi 密码、设备凭据、个人隐私数据发送给 OSM 服务；本地页面只请求标准瓦片 URL，不上传 GPS 坐标到 OSM（坐标只在本地 Qt/SQLite/地图渲染层使用）。
8. **Leaflet 许可**：Leaflet 为 BSD/MIT 类开源许可，本地打包其 JS/CSS/图片时必须附带 LICENSE 文件；阶段 2 添加本地 Leaflet 资源需用户确认版本和来源，目前 SmartPet 仓库尚未包含 Leaflet 文件，PoC 也尚未实现完整 Leaflet 地图页面（仅本地测试 HTML）。

---

## 11. GPS 页面布局草图或结构说明

### 11.1 页面位置与导航

- 建议在侧边导航“环境监测”后新增“宠物定位”页（原“宠物档案/环境监测/环境调节/智能喂养/设备管理/报警记录”保持；若插入到环境监测之后，后续页面索引整体后移，需在 `main_window.cpp` 的 `m_nav`/`m_stack`、`main.cpp` 的 `startPage`/`qBound`、启动参数说明中统一更新；也可暂时追加到末尾减少索引变动，推荐按功能分组插在环境监测后）。
- GPS 页面独立于 `EnvironmentPage`，不读取环境 `EnvSample`，不把 GPS 坐标写入 `environment_data` 或环境卡片；不修改旧页面布局。

### 11.2 页面结构（ASCII 草图）

```text
+------------------------------------------------------------------------------------------+
| 宠物定位                                                                                 |
| 状态：● GPS 设备在线 / ● 设备离线   |  定位：● 已定位 / ● 搜索卫星 / ● 暂无有效定位       |
| 当前经度：114.057865°E   当前纬度：22.543096°N                                           |
| 最近有效定位时间：2026-12-27 16:00:00   数据来源：hardware                               |
| [定位到当前点] [适应轨迹范围]                                                             |
+------------------------------------------------------------------------------------------+
| 内嵌地图区域（Qt Widgets + WebView2 + Leaflet + OpenStreetMap，支持缩放/拖动）              |
|  - WebView2 原生子窗口覆盖容器区域，Leaflet 本地页面经虚拟主机映射加载                       |
|  - 当前有效位置 Marker（仅 valid=true）                                                   |
|  - 历史轨迹 Polyline（有效历史点按 received_at 升序）                                     |
|  - 右下角 © OpenStreetMap contributors 链接                                               |
|  - 无定位/离线状态浮层；离线时最后有效点灰色标注为历史位置；Runtime 缺失显示错误提示          |
+------------------------------------------------------------------------------------------+
| 历史范围：[开始时间] 至 [结束时间] [近1小时] [近24小时] [查询历史] [跟随实时]               |
| 历史定位记录（时间升序/降序表）：接收时间 | 经度 | 纬度 | 状态/来源 | 设备                 |
| 轨迹统计：点数 / 时间范围 / 最后有效位置                                                   |
+------------------------------------------------------------------------------------------+
```

### 11.3 控件与状态映射

| 区域 | 显示/行为 |
|---|---|
| 设备在线状态 | `GpsService` 从 `DeviceService` 获取 `gps_tracker` 设备的 `transportConnected/online`；在线/离线中文 + 颜色；超时/断开后保留最后有效位置但标历史 |
| 定位状态 | `fixed` → 已定位；`searching` → 搜索卫星；`no_fix`/`unavailable` → 暂无有效定位（可在 tooltip 区分不可用/无信号）；设备离线优先显示设备离线 |
| 经纬度 | 仅有效定位时显示十进制度（6~7 位小数）和 N/E/S/W；无效时显示 `--`，不显示旧坐标作为当前坐标；最近有效坐标可单独标注“最近有效（历史）及时间” |
| 最近有效定位时间 | 使用 `received_at` 本地时区显示；设备时间与接收时间区分；重启后从 SQLite 最近有效记录恢复为历史展示 |
| 地图 | Leaflet（缩放/拖动、Marker/Polyline）；无效不绘制无效坐标；离线/地图加载失败提示；版权署名始终可见 |
| 历史范围 | QDateTimeEdit + 近 1 小时/近 24 小时快捷按钮 + 查询；查询走 `GpsRepository::queryTrack(deviceId, fromUtc, toUtc, limit)`，仅有效点 |
| 历史表 | `RecordTableModel`（复用现有 `qt_client/src/models/record_table_model.h`）显示接收时间/经纬度/状态/来源/设备；分页/限制避免大表卡顿 |
| 数据更新 | `GpsService` 发射 `gpsStateChanged`/`gpsSampleStored`；页面刷新状态/坐标（不阻塞 UI）；WebView2 地图通过 `PostWebMessageAsJson` / `WebMessageReceived` 增量更新 Marker/Polyline，不重载地图；全量历史只在用户查询/时间范围改变时重新载入，实时轨迹可按节流追加 |

---

## 12. 后续阶段实施拆分

> 以下为阶段 2 起的可独立验收步骤；每一步完成后再做下一步，不提前进入阶段 2。标记“需要实物”的步骤必须使用真实 BearPi/GPS 模块验证，不能用模拟结果替代。

### 步骤 A：GPS UART 有界读取与 NMEA 解析（阶段 2 第 1 步）

- **输入条件**：阶段 0 SDK 审计、阶段 1 本方案；不需要 E53-ST1 实物即可编写宿主解析测试。
- **预计新增/修改文件**：新增 `firmware/SmartPetGps/drivers/gps_uart.c/.h`、`firmware/SmartPetGps/drivers/gps_nmea.c/.h`、`firmware/SmartPetGps/include/gps_config.example.h`；新增宿主机测试（如 `firmware/SmartPetGps/tests/test_gps_nmea.c` 或现有测试脚本补充）；不修改环境 `firmware/SmartPet/`。
- **实施内容**：实现 UART2 初始化/RX 回调/环形缓冲（有界）、NMEA 行缓冲、RMC/GNRMC 校验、校验和、A/V、经纬度转换和半球符号、无效/超长/不完整处理；实现 GPS 状态机纯逻辑。
- **测试方法**：宿主测试输入有效 RMC、V 状态、错误校验和、超长行、拆包/粘包、N/S/E/W 坐标、中文/空字段；编译运行解析测试；阶段 2 可先烧录最小 GPS 测试固件观察串口回调计数（需要实物）。
- **通过标准**：解析器全测试通过；转换正确、无效不产生 valid 位置；源码中不存在 `E53ST1ReadData`/`IoTUartRead` 阻塞调用；无数据时任务不阻塞。
- **失败风险**：UART RX 回调条件/L80-R 输出不匹配；需实物串口验证并调整缓冲/超时。
- **是否需实物**：解析器否；UART/回调实机是。

### 步骤 B：GPS 设备独立固件（阶段 2 第 2 步）

- **输入条件**：步骤 A 通过；SDK Wi-Fi/TCP 可用（现有环境固件已验证同 SDK 网络路径）。
- **预计新增/修改文件**：新增 `firmware/SmartPetGps/BUILD.gn`、`src/smartpet_gps_main.c`、`services/gps_service.c`、`network/gps_network_service.c`（或复用未修改的 `firmware/SmartPet/network/smartpet_wifi.c`、`smartpet_tcp.c`，在 GPS BUILD.gn 中引用）；新增 GPS 配置模板与忽略规则（`smartpet_gps_config.h`，凭据不入库/日志）；不修改环境固件。
- **实施内容**：仅初始化 GPIO10/13 + UART2；不调用 `E53ST1Init`、不初始化 GPIO11/I2C/灯/电机/按键；实现 GPS 解析任务 + 网络任务、hello/heartbeat/gps 发送、重连、初始化失败降级。
- **测试方法**：单独构建 GPS 固件（阶段 2 获得授权后进行）；串口/网络日志确认 UART2 9600、NMEA 状态；TCP 客户端与 Qt 模拟接收端验证 hello/heartbeat/gps；检查未出现 GPIO11 PWM 初始化。
- **通过标准**：GPS 固件独立编译；室内 `valid=false/searching` 正常、无定位不阻塞 Wi-Fi/TCP 心跳；室外能输出有效经纬度；不链接/不初始化环境下外设。
- **失败风险**：UART2 pinmux/GPIO7/8 实物连通性；L80-R 输出语句/首定位时间；`sp_tcp_connect` 阻塞仅影响网络任务但不影响 GPS 解析任务。
- **是否需实物**：是（GPS 板 + E53-ST1 + 天线；串口/TCP 联合验证）。

### 步骤 C：GPS 协议扩展（阶段 3 第 3 步）

- **输入条件**：步骤 B 消息草案；现有 `common/protocol.*`、`protocol_codec.cpp`、`tests/tst_protocol.cpp` 基线。
- **预计修改文件**：`common/protocol.h/.cpp`、`common/protocol_codec.cpp`、`docs/protocol.md`（同步协议说明），新增/扩展协议宿主测试；不改已有消息字段/校验语义。
- **实施内容**：增加 `GpsData`、`validateGpsPayload`、`allowedTypes += gps`、角色 `gps_tracker` 白名单、`gps` 校验分支；保持 `hello` 默认快照兼容；增加有效/无效/越界/缺字段/未知状态测试。
- **测试方法**：运行 `scripts/test_smartpet_protocol.ps1` 或项目协议测试，新增 GPS 测试用例；回归原协议 8493 项测试不减少；检查旧 telemetry/ack/status/event 解析不变。
- **通过标准**：GPS 有效/无效消息通过/拒绝符合规则；越界/类型错误/缺字段被拒绝且不崩溃；原环境消息测试全部通过；协议文档与实现一致。
- **失败风险**：误改 `allowedTypes`/信封校验导致旧设备被拒；GPS 无效语句处理不当；需保持 `smartpet/1.0` 向后兼容。
- **是否需实物**：否（协议/单测）；后续联调用实物。

### 步骤 D：Qt 多设备识别与消息分发（阶段 4 第 4 步）

- **输入条件**：步骤 C 协议完成；现有 Qt 测试基线。
- **预计修改文件**：`qt_client/src/services/device_service.h/.cpp`、`qt_client/src/database/device_repository.cpp`、`qt_client/src/domain/domain.*`、新增 `qt_client/src/services/gps_service.h/.cpp`、`qt_client/src/app/app_context.*`；扩展 `tests/tst_integration.cpp`/协议/数据库测试。
- **实施内容**：`DeviceService` gps 分支与信号；角色白名单/显示；主设备选择仅环境角色，GPS 永不抢占；`hasFeeder` 仅显式喂食器；`GpsService` 管理在线/定位/最新有效状态并处理断线/重连/重复 seq；保持原环境服务/控制/喂养路径。
- **测试方法**：真实 TCP loopback 集成测试同时连接环境模拟器 + GPS 模拟消息；验证环境主设备不切换、GPS 不进入环境遥测/报警、GPS valid/invalid/重复 seq/断线重连、旧测试全部通过。
- **通过标准**：双设备同时在线时环境页面主设备仍为环境设备；GPS 角色/状态正确；无效不覆盖有效；旧环境/喂食/控制行为全部通过。
- **失败风险**：主设备/`hasFeeder` 回归；`DeviceSnapshot` 严格校验导致 GPS hello 被拒；信号连接时序；通过最小改动和回归测试缓解。
- **是否需实物**：否（软件集成测试）。

### 步骤 E：SQLite GPS 迁移与访问层（阶段 4 第 5 步）

- **输入条件**：步骤 D 消息/服务模型；现有 SQLite 测试基线；阶段 1 表结构设计。
- **预计新增/修改文件**：`qt_client/src/database/database.h/.cpp`（迁移）、新增 `gps_repository.h/.cpp`、`app_context.cpp` 装配、扩展 `tests/tst_database.cpp`/集成测试。
- **实施内容**：新增 `gps_location` 表及索引、版本 2 事务迁移、`GpsRepository` 写入/最新/范围轨迹查询；只写有效点；重复迁移幂等；无效状态只存内存/日志。
- **测试方法**：用临时目录新建数据库测试迁移；用 v1 旧库 fixture（含环境/喂食/设备数据）升级后断言旧表数据不变；重复初始化/迁移幂等；测试有效/无效样本、范围/时间排序/limit；不触碰真实用户数据库。
- **通过标准**：旧数据库升级无数据丢失；新表/索引/查询正确；重复执行无副作用；原数据库测试全部通过；应用重启后 GPS 历史可查询。
- **失败风险**：版本语义（`schema_version` 多行）处理错误；迁移失败未回滚；写无效点污染轨迹；需事务+旧库升级测试。
- **是否需实物**：否。

### 步骤 F：Leaflet 地图页面与 WebView2 宿主（阶段 4 第 6 步）

- **输入条件**：步骤 D/E 的 `GpsService`、历史查询；用户已确定最终宿主 Qt Widgets + WebView2 + Leaflet + OSM；独立 PoC 已 `PASS`（固定 Qt 5.15.2 + MinGW 8.1.0 + CMake + WebView2 SDK `1.0.4443.33` + Runtime `159.0.4402.78`）；后续需获准将固定版本 WebView2 SDK 文件/许可及 `EventToken.h` shim 引入 SmartPet（当前 SmartPet 仓库没有），并准备本地 Leaflet 资源（当前也没有）。
- **预计新增/修改文件**：新增 `qt_client/src/ui/gps_page.h/.cpp`、`qt_client/src/ui/webview2_map_widget.h/.cpp`（按 PoC 的 QWidget+HWND、动态 Loader、手写 COM 回调、虚拟主机映射、WebMessage 桥接、关闭释放模式）；新增 `qt_client/resources/gps/map.html/map.js/map.css`、本地 `leaflet/...` 资源及许可；新增 `third_party/webview2/` SDK 文件/许可/shim 或在 CMake 中固定引用；修改 `resources.qrc`、`qt_client/CMakeLists.txt`、`main_window.cpp`、`main.cpp`；不引入 `local_map_server`、Qt WebEngine 或外部 Edge 窗口。
- **实施内容**：GPS 页面完整布局和状态映射；历史范围查询/轨迹表；WebView2 内嵌 Leaflet 本地页面 Marker/Polyline/缩放/拖动/OSM 版权署名；`mapReady` 后推送快照+轨迹，后续仅增量消息更新 Marker/Polyline；无效/离线/加载失败/Runtime 缺失提示；页面未就绪缓存策略；WebView2 导航/权限/DevTools 安全设置；按 PoC 保留 `EventToken.h` shim 和 SDK 许可。
- **测试方法**：复用/引述 PoC 编译与嵌入验证；宿主/组件测试页面数据映射；手动/冒烟检查无有效定位、设备离线、地图加载失败、网络断开、历史范围切换、Runtime 缺失提示；检查页面索引导航不影响原页面；检查 OSM 署名/网络政策（不批量下载）；验证 WebView2 关闭后无残留进程/资源释放。
- **通过标准**：GPS 页面在 Qt 主窗口内显示 WebView2 内嵌 Leaflet/OSM 地图；状态/坐标/时间正确；有效点显示 Marker、轨迹 Polyline、可缩放拖动；无效不绘制错误坐标、离线保留最后有效为历史；原有 6 页功能不回归；WebView2/Leaflet 资源加载失败不影响 Qt 主流程；SmartPet 构建仍使用固定 Qt 5.15.2 + MinGW 8.1.0。
- **失败风险**：Leaflet 资源未准备/许可遗漏；WebView2 SDK 文件/shim 引入不完整或与其他头文件冲突；OSM 网络/瓦片访问受限/署名缺失；其他目标机器缺少 WebView2 Runtime；高 DPI/完整页面集成尚未验证；WebView2 虚拟主机映射/消息协议与 `GpsService` 集成需测试。
- **是否需实物**：GPS 页面可用模拟 GPS 数据验证，不需硬件；OSM 瓦片需网络；完整实物验收留步骤 H。

### 步骤 G：GPS 模拟器与软件测试（阶段 5 第 7 步）

- **输入条件**：步骤 C/D/E/F 协议、服务、数据库、页面；现有 `device_simulator`（`firmware` 无关的 Qt 设备模拟器）和 `tests/`。
- **预计新增/修改文件**：`device_simulator/src/simulator_engine.*`/`simulator_window.*`/`main.cpp`（增加可选的 GPS 模拟角色/消息，默认旧模式不变）、`device_simulator/config/simulator.example.json`（可选配置示例）、`tests/tst_integration.cpp`/`tst_protocol.cpp`（GPS 用例）、必要时 `scripts/test*.ps1`；测试资源/说明。
- **实施内容**：模拟器可发送 `gps` 有效/无效消息，`source=simulation`，独立 GPS `device_id/role`，不破坏原模拟器环境/喂养角色；集成测试覆盖 GPS 有效解析、无效不覆盖、越界/缺字段/类型错误、重复 seq、环境+GPS 交替、TCP 重连、数据库迁移旧数据保留、历史按时间轨迹排序；不重复运行无关长测试。
- **测试方法**：运行项目测试集（阶段 5 获授权后）+ 新增 GPS 测试；手动模拟器/页面联动检查；检查 `source` 区分 hardware/simulation。
- **通过标准**：阶段 5 最低测试 1~10 项全部通过（对应任务书阶段 5 列表）；原环境/喂食测试全部通过；模拟器默认行为兼容。
- **失败风险**：模拟器改动污染旧默认角色；测试覆盖不足；需保持模拟器旧配置默认值并新增独立 GPS 模式。
- **是否需实物**：否（软件测试）；硬件联调留步骤 H。

### 步骤 H：双 BearPi 室外实物联调与验收（阶段 6 第 8 步）

- **输入条件**：步骤 A~G 通过；两块 BearPi（A + E53_IA1 已验收固件，B + E53-ST1/L80-R GPS 固件）、手机热点、电脑、室外开阔环境；用户授权烧录/操作真实设备后执行。
- **预计新增/修改文件**：无源码大改（仅修复阶段 6 发现的问题，最小改动并回归测试）；新增 `docs/reports/` 实物联调报告、串口日志、截图/测试记录；不伪造结果。
- **实施内容**：烧录 GPS 固件；确认 UART2/GPIO7/8、GPIO10/13 接线和模块供电；观察 L80-R NMEA/首次定位/状态；Qt 观察 GPS 设备注册、在线/离线、有效/无效、Marker/Polyline、历史记录；走动验证轨迹；重新连接热点/TCP 验证恢复；同时回归环境监测、控制、按键、喂养模拟、原协议。
- **测试方法**：室外实测记录环境/时长/日志/截图；室内无定位测试；断开/恢复热点或停止/重启 Qt；核对 SQLite 历史；验收表 GPS-01~GPS-12。
- **通过标准**：任务书阶段 6 的 10 项和验收标准 GPS-01~GPS-12 全部通过；画面/地图不稳定仅记录已知限制，不伪称通过。
- **失败风险**：室内无 GPS、天线/模块/供电、热点 IP 变化（Qt 监听地址）、OSM 网络/客户端互通、GPIO/引脚物理不匹配；必要时回到 BLOCKED 并报告。
- **是否需实物**：是（必须）。

---

## 13. 风险清单

| 编号 | 风险/问题 | 等级 | 当前依据/状态 | 缓解措施 |
|---|---|---|---|---|
| R-01 | 当前 Qt 5.15.2 MinGW 8.1.0 无 `QtWebEngineWidgets`，官方 Windows WebEngine 仅 MSVC2019 包；不能使用 `QWebEngineView` | 中（路线已规避） | 本报告第 9 节实际文件/CMake/qmake 检查；`BLOCKED-QT-WEBENGINE`；用户已确定不采用 WebEngine，最终宿主 WebView2，PoC `PASS` | 采用 Qt Widgets + WebView2 + Leaflet + OSM；不更换 Qt/MinGW；禁止退回未验证的 WebEngine 路线 |
| R-02 | 本地仓库无 Leaflet 资源，阶段 2 需要添加本地 JS/CSS/图片及许可 | 中高 | `resources.qrc` 仅 style.qss；SmartPet 仓库无 Leaflet；独立 PoC 仅用本地测试 HTML，未引入 Leaflet | 用户批准后在阶段 2 固定 Leaflet 版本本地打包并附 LICENSE；不得只依赖 CDN；不得将 PoC 视为 Leaflet 页面已完成 |
| R-03 | OSM 公共瓦片无 SLA、可能限流/封禁；需网络与正确署名/缓存；禁止批量/离线下载 | 中 | 本报告引用的 OSM Tile Usage Policy / Attribution Guidelines | Leaflet attribution 固定可见、HTTPS URL、保留 HTTP 缓存、禁止预取；演示前确认网络；高用量/离线改自托管/商业服务 |
| R-04 | E53-ST1 驱动 `E53ST1Init` GPIO11 PWM 环境板电机 GPIO11 冲突 | 高 | `E53_ST1.c:31,92-95`、`motor_driver.c:14`；`BLOCKED-GPS-05`（同板方案） | 按双板方案：GPS 固件不链接环境驱动、不调用 `E53ST1Init`、不初始化 GPIO11；环境固件不动 |
| R-05 | SDK `E53ST1ReadData`/`IoTUartRead` 500 字节阻塞、忽略 timeout、看门狗/任务卡死 | 高 | `hal_iot_uart.c:129-153`、`uart.c:659-684` | 正式方案只用 RX 回调+环形缓冲+独立解析任务；禁止原读取接口进入业务路径 |
| R-06 | L80-R 实际 NMEA talker/输出语句、室内无定位、首定位时间未知 | 高 | `BLOCKED-GPS-02`（阶段 0 未实机确认） | 解析同时兼容 GPRMC/GNRMC；室外/室内串口实测；解析器不依赖非零坐标；首次定位不判硬件故障 |
| R-07 | 物理接口/GPIO7/8/10/13 连续性、供电/电平/天线未确认 | 高 | `BLOCKED-GPS-01`（源码无法验证） | 阶段 6 按官方引脚/扩展板检查；确认后烧录；记录日志 |
| R-08 | 无海拔/卫星数 SDK API 支持，若强行显示会伪造 | 中 | `E53_ST1.h` 无字段，C6/D11 无 altitude/satellite 解析；本阶段明确不实现 | 第一版省略字段/UI；未来阶段若需要先实测 L80-R 输出并扩展解析 |
| R-09 | GPS 输出被误送入环境遥测或被环境校验拒绝，触发环境报警 | 高 | `protocol_codec.cpp:74-79`、`validateTelemetryPayload`、`DeviceService::onMessageReceived` | 新增独立 `msg_type=gps` 和 `GpsService`；不改 telemetry 校验；协议单测覆盖 |
| R-10 | GPS 角色被 `hasFeeder`/主设备逻辑误判，抢占环境主设备或影响喂养 | 高 | `device_repository.cpp:86`、`device_service.cpp:56-65,381-390` | 显式 role/能力判断；主设备仅环境角色；GPS 永不加入喂食器/环境主设备；双设备集成测试 |
| R-11 | 旧数据库迁移失败/破坏原有环境、喂食、设备数据 | 高 | `database.cpp:112-297` 当前无迁移分支 | 新表只增不删；版本 2 事务迁移 + v1 旧库 fixture 升级测试 + 幂等测试；不在阶段 1 操作数据库 |
| R-12 | 地图页面未就绪/刷新丢数据或整页重载破坏缩放拖动 | 中 | 本报告第 10 节设计；PoC 已验证 `jsReady` 与 WebMessage 通道，但完整 `mapReady`/轨迹更新尚未实现 | `GpsService` 缓存最新快照；WebView2 收到 `mapReady` 后通过 `PostWebMessageAsJson` 推送当前值+历史；之后仅增量更新 Marker/Polyline，不 reload；异常降级原生状态/历史 |
| R-13 | 热点/局域网 IP 变化导致 Qt/GPS 连接失败 | 中 | 当前 Qt 默认 `192.168.43.4`，热点重连可能变化 | 演示前核对 PC WLAN IPv4；Qt `--host`/配置与 GPS 目标主机一致；不写死固件默认 |
| R-14 | GPS 板任务/回调内存/并发问题（ISR 中冗长操作、环形缓冲溢出、TCP 阻塞影响） | 中 | 阶段 1 设计约束；阶段 2 需代码审查/实物 | ISR 只写固定 ring；解析任务有界；快照互斥；不无限离线队列；看门狗/栈监控 |
| R-15 | WebView2 仅完成独立 PoC；SmartPet 完整集成、其他目标机器缺少 WebView2 Runtime、高 DPI 极端场景和完整 Leaflet 页面尚未验证 | 中 | 独立 PoC `PASS` 仅覆盖当前机器固定环境的嵌入、本地 HTML、双向通信、3 组缩放、关闭释放；当前机 Runtime 为 `159.0.4402.78`，其他机器未确认；SmartPet 未集成 | 沿用 PoC 的动态加载/虚拟主机/消息桥/释放设计；应用启动检测 Runtime，缺失时提示安装（引导策略需用户批准）；阶段 2 集成后补高 DPI、页面异常、Runtime 缺失、长时间稳定性测试；不得将 PoC 结果扩大为完整功能通过 |
| R-16 | 后续外部依赖仍需引入或批准：WebView2 SDK/许可/shim、Leaflet 资源、GPS 硬件资料 | 中高 | PoC 已将 SDK `1.0.4443.33` 与许可保存在独立 PoC 目录；SmartPet 仓库仍无 SDK/Leaflet；GPS 实物项见 `BLOCKED-GPS-*` | 阶段 2 获准后在 SmartPet 固定引入 SDK 文件/许可/shim 和 x64 loader，准备 Leaflet 版本/许可；GPS 实物项留阶段 6 实测；不猜测、不假称可用 |
| R-17 | 当前 MinGW 8.1.0 缺少 Windows SDK `EventToken.h`，WebView2 SDK 头文件无法直接编译；兼容 shim 若遗漏/被覆盖会导致构建失败 | 中 | PoC 实际首次编译报 `fatal error: EventToken.h: No such file or directory`；通过 PoC 内最小标准 `EventRegistrationToken` shim 解决，原 SDK `WebView2.h` 未改 | SmartPet 集成必须随固定 SDK 保留 `EventToken.h` 兼容 shim，并在第三方来源/许可说明中记录；不安装 Windows SDK、不更换编译器；SDK 升级时重新验证 shim |

### 13.1 BLOCKED 汇总

- `BLOCKED-QT-WEBENGINE`：当前 Qt 5.15.2 MinGW 8.1.0 无 `Qt5WebEngineWidgets`，官方 Windows 5.15.2 WebEngine 仅 MSVC2019；嵌入式 `QWebEngineView` 路线不可执行。**该路线已不采用，不阻塞最终 WebView2 宿主路线**；仍禁止为 WebEngine 更换 Qt/编译器。
- `BLOCKED-LEAFLET-ASSETS`：SmartPet 仓库无 Leaflet 资源（PoC 也未引入完整 Leaflet）；阶段 2 需要用户批准引入本地 Leaflet JS/CSS/图片并保留许可，当前未完成。
- `BLOCKED-GPS-01`：E53-ST1 实物接口/GPIO7/8/10/13 物理连续性、供电、天线需阶段 6 实物确认；**尚未实测，未通过**。
- `BLOCKED-GPS-02`：L80-R 实际输出 talker/NMEA 语句集合（GPRMC/GNRMC/GGA/GSV 等）、室内无定位输出和首定位耗时需串口实测；**尚未实测，未通过**。
- `BLOCKED-GPS-03`：当前 SDK 不提供海拔/卫星数；第一版不实现，不猜测/不伪造。
- `BLOCKED-GPS-04`：原版驱动真实阻塞/定位/恢复行为需实物验证；正式实现前不采用原读取 API；**仍未实物验证**。
- `BLOCKED-GPS-05`：若同板同时保留 E53-ST1 蜂鸣器与 E53_IA1 电机，GPIO11 硬件冲突需另行确认；双板独立固件方案规避。
- **已解除：`BLOCKED-MAP-EMBED-CHOICE`**：用户已确认最终地图宿主为 Qt Widgets + WebView2 + Leaflet + OpenStreetMap，且独立 PoC 已 `PASS`；Edge 独立窗口不再作为正式方案。PoC 仅验证宿主能力，SmartPet 内 SDK/Leaflet 引入与完整地图页面集成仍待阶段 2 实施，不表示完整地图功能已验收。

---

## 14. 阶段 1 验收清单

- [x] 已确认项目根目录、分支 `main`、HEAD `c958186...` 和 Git status；未覆盖已有未提交修改。
- [x] 已确认根目录 `README.md` 为用户主动删除，不恢复、不列为问题。
- [x] 已存在并复核 `docs/reports/gps-stage0-source-audit.md`（SHA256 与上传版本一致），复核关键源码结论无矛盾。
- [x] 已核对两份 GPS 资料及现有 Qt、固件、协议、数据库源码。
- [x] 已绘制双 BearPi 总体架构图，明确环境板/GPS 板/Qt/热点链路和独立设备身份。
- [x] 已设计非阻塞 UART RX 回调、环形缓冲、NMEA 逐帧解析、校验和、A/V、南北纬/东西经、坐标转换、无定位状态机和独立任务调度；明确不调用阻塞 `E53ST1ReadData`/`E53ST1Init`。
- [x] 已设计独立 `gps` 消息、`gps_tracker` 角色、hello/heartbeat、有效/无效消息示例、seq/重连/重复/旧协议兼容规则。
- [x] 已设计 Qt `DeviceService`/`GpsService` 分流、主设备隔离、`hasFeeder` 修正、预计文件/函数清单。
- [x] 已设计 `gps_location` 表、索引、查询、重复/有效策略、版本 2 安全可重复迁移与旧数据保护方案（未执行数据库操作）。
- [x] 已完成 Qt WebEngine 真实环境核查，确认 `QWebEngineView` 当前不可用并标注 `BLOCKED-QT-WEBENGINE`；已明确不采用 WebEngine、不更换 Qt/MinGW。
- [x] 已完成独立 WebView2 PoC（`E:\yuwans QT\WebView2QtPoC`）实际编译运行，结论 `PASS`：Qt 5.15.2 + MinGW 8.1.0 + CMake 3.31.6-msvc6 + WebView2 SDK `1.0.4443.33` + Runtime `159.0.4402.78`；Qt Widgets 嵌入、本地 HTML 虚拟主机加载、Qt↔JS 双向消息、3 组窗口缩放、关闭与资源释放均实测通过。
- [x] 已记录 `EventToken.h` 兼容 shim 的必要性：MinGW 8.1.0 缺 Windows SDK `EventToken.h`，PoC 以最小标准 `EventRegistrationToken` shim 解决；原 SDK `WebView2.h` 未修改，SDK 许可/来源文件已保留。
- [x] 最终地图宿主确定为 **Qt Widgets + WebView2 + Leaflet + OpenStreetMap**；Edge 独立窗口不再作为正式方案，纯 Qt 自绘仅作应急备选。
- [x] 已给出 Leaflet + OpenStreetMap 数据交互、`mapReady` 后推送与页面加载前缓存、增量更新 Marker/Polyline 不整页刷新方案，以及 OSM 瓦片政策/署名/缓存/网络要求。
- [x] 已给出 GPS 页面布局/结构、导航入口、历史范围查询和数据更新映射。
- [x] 已将后续工作拆分为 8 个可独立验收步骤，逐步说明输入、预计文件、实施内容、测试方法、通过标准、失败风险、实物需求。
- [x] 已列出风险清单、BLOCKED 项和阶段 1 最终建议；SmartPetSystem 未源码修改、未安装依赖、未构建、未烧录、未操作真实设备；独立 PoC 构建运行仅发生在 `WebView2QtPoC` 目录。
- [ ] SmartPet 工程内 WebView2 SDK/许可/shim 固定引入、本地 Leaflet 资源准备、完整 GPS 页面与地图桥接集成尚未实施。
- [ ] GPS 实物验证（`BLOCKED-GPS-01/02/04/05`）尚未完成，不得标记为通过；PoC 通过不代表 GPS 硬件功能通过。
- [ ] 等待用户审核本报告并明确授权进入阶段 2；未获授权不得修改 SmartPetSystem 或集成 WebView2/Leaflet。

---

## 15. 最终建议

1. **先保护环境固件不动**：按双 BearPi 方案新建独立 GPS 固件目录/模块，只初始化 UART2、GPIO10/13，不链接/不调用环境 E53_IA1 驱动，不调用含 GPIO11 PWM 的 `E53ST1Init`。
2. **先做纯软件可测的 UART/NMEA/协议/迁移/设备隔离**（步骤 A、C、D、E），这些不依赖地图宿主，可在当前环境完成单元/集成测试，风险最低。
3. **最终地图宿主已确定为 Qt Widgets + WebView2 + Leaflet + OpenStreetMap**：沿用独立 PoC 已通过并锁定的实现约束——Qt 5.15.2 + MinGW 8.1.0、固定 WebView2 SDK `1.0.4443.33`、x64 `WebView2Loader.dll` 动态加载、手写 COM 事件处理器、`EventToken.h` 兼容 shim、`SetVirtualHostNameToFolderMapping` 映射本地页面、`PostWebMessageAsJson`/`WebMessageReceived` 双向 JSON 消息、按容器尺寸设置 Bounds、关闭时 `Close()` 并释放/卸载，以及 WebView2 Runtime 检测。**不再采用 Edge 独立窗口或 QWebEngine，不更换 Qt/编译器。**
4. 阶段 2 获准后仍需完成：SmartPet 内固定引入 WebView2 SDK/许可/shim 与 x64 loader；准备本地 Leaflet 资源（版本/来源/许可待确认）；实现完整 GPS 页面、`WebView2MapWidget`、`mapReady`/历史轨迹增量桥接、OSM 署名与网络策略、Runtime 缺失提示、高 DPI/异常/关闭回归测试。上述工作尚未实施，不能视为已完成。
5. 阶段 6 室外实物联调必须验证：E53-ST1 物理引脚/供电/天线、L80-R 实际 NMEA/首次定位/室内无定位、GPIO7/8 UART2 实际通信、TCP 重连后 GPS 自动恢复，以及环境板/喂养模拟全部回归正常；**PoC 通过不代表 GPS 实物功能通过，`BLOCKED-GPS-*` 未实测前不得标记为通过**。
6. 地图页面必须保留 `© OpenStreetMap contributors` 可见署名、不批量下载/离线预取瓦片；演示时保证电脑有互联网访问 OSM 瓦片（GPS 设备本身仅需手机热点局域网），并验证实际 OSM 访问与署名显示。

**阶段 1 实施方案（已补充独立 WebView2 PoC 实测结果与最终地图宿主决策）完成，立即停止；等待用户审核本报告并明确批准后才能进入阶段 2。**
