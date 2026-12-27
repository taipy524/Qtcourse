# GPS 阶段二步骤 B 验收报告：GPS 独立固件集成与网络上报

- 日期：2026-12-27
- 工程路径：`E:\yuwans QT\SmartPetSystem`
- 执行范围：仅补齐 GPS 阶段二步骤 B 的独立固件网络上报部分；完成后停止，未进入步骤 C。
- 依据资料（执行前已阅读核对）：
  1. `docs/reports/gps-stage1-implementation-plan.md`（第 5、6、12 节步骤 B 及 GPS 协议草案）
  2. `docs/reports/gps-stage2-stepA-review.md`（步骤 A 已验收 UART/NMEA/状态机及接口约束）
  3. `firmware/SmartPet/network/`、`firmware/SmartPet/include/` 原环境固件 Wi-Fi/TCP/协议实现（仅参考，不修改）
  4. WS63 SDK `/home/bearpi/bearpi-hm_nano_2` 的 Wi-Fi/lwIP/cJSON/GPIO/UART 接口与真实构建配置
- 执行边界：未修改 `firmware/SmartPet/`、Qt、公共协议代码、数据库或地图；未实现步骤 C 的 Qt 协议扩展、命令处理、GPS 模拟器或地图页面；未烧录、未操作 COM6、未连接真实硬件；未执行 Git commit/push；未恢复根目录 `README.md`。

> 按用户“本轮不执行 Git commit/push”的限制，本报告仅保存在本地工作区，未上传 GitHub。

---

## 1. 本步骤完成情况

- [x] GPS 独立固件入口、GPS 服务任务和状态快照（步骤 B 首版）已完成：`SpGpsTask` 独立执行 UART2 读取、NMEA 解析、定位状态机和互斥快照发布。
- [x] 新增独立网络服务 `SpNetworkTask`：仅读取 `gps_service_get_snapshot()`，不直接访问 UART/NMEA/GPIO，网络阻塞或失败不影响 `SpGpsTask` 运行。
- [x] 在 `firmware/SmartPetGps/network/` 中新增独立 Wi-Fi/TCP 实现副本（与 `firmware/SmartPet/network/` 对应文件内容一致，原环境文件未修改），由 GPS 固件独立编译链接。
- [x] 实现 Wi-Fi Station 关联、DHCP 等待、TCP Client 连接 Qt Server、连接失败重试与超时退避重连。
- [x] 实现 `hello`、`heartbeat`、`gps` 三类 `smartpet/1.0` 单行 JSON 消息；`hello` 使用 `role="gps_tracker"`、`capabilities=["heartbeat","gps"]`；`gps` 有效/无效状态严格按协议草案输出，无效时不发送经纬度字段。
- [x] 实现 TCP 断线检测、自动重连、重连后重置会话序号并重新发送 `hello`，随后立即发送当前 GPS 快照；周期发送 GPS 状态快照（默认 1000ms）并在状态/坐标变化时尽快发送。
- [x] 新增独立 Wi-Fi/Qt 配置模板 `smartpet_gps_config.example.h` 与本地配置忽略规则（`firmware/SmartPetGps/.gitignore`）；未硬编码真实密码，日志不输出密码/SSID。
- [x] 使用现有 WS63 SDK 构建完整 GPS 固件（含网络任务与协议构帧），构建成功并生成 fwpkg。
- [x] 重新运行步骤 A 全部 19 组测试，全部 PASS（1304 项检查）。
- [ ] 真实 Wi-Fi 关联/DHCP、TCP 连接 Qt、消息收包/重连/任务隔离实机运行、UART2/NMEA/L80-R/GPIO 实物验证未执行（受无硬件/禁止烧录/禁止操作 COM6 限制；见第 6 节状态表）。

## 2. 实际新增和修改的文件清单

### 2.1 本轮新增文件

| 文件 | 用途 |
|---|---|
| `firmware/SmartPetGps/include/smartpet_gps_config.example.h` | 独立 Wi-Fi SSID/密码、Qt Server host/port、GPS 设备身份、心跳/上报周期、Wi-Fi 超时和重连退避配置模板；默认 SSID 为空，仅用于占位 |
| `firmware/SmartPetGps/.gitignore` | 忽略本地真实配置 `include/smartpet_gps_config.h`，避免凭据进入版本库（不修改根 `.gitignore`） |
| `firmware/SmartPetGps/include/gps_protocol.h` | GPS 设备出站 `hello/heartbeat/gps` 协议构帧接口及时间戳格式化函数声明 |
| `firmware/SmartPetGps/network/gps_protocol.c` | 基于 cJSON 的独立出站协议构帧：信封字段、角色 `gps_tracker`、默认占位 state、有效/无效 gps payload |
| `firmware/SmartPetGps/include/gps_network_service.h` | `gps_network_service_task` 接口声明 |
| `firmware/SmartPetGps/network/gps_network_service.c` | 独立 `SpNetworkTask`：Wi-Fi、TCP、hello/heartbeat/gps 发送、断线检测、重连退避、快照差异检测、日志（不输出密码） |
| `firmware/SmartPetGps/network/smartpet_wifi.c`、`.h` | 从原环境固件 `network/smartpet_wifi.c`、`include/smartpet_wifi.h` 独立复制的 Wi-Fi STA/DHCP 实现（内容未改，原文件未改） |
| `firmware/SmartPetGps/network/smartpet_tcp.c`、`.h` | 从原环境固件 `network/smartpet_tcp.c`、`include/smartpet_tcp.h` 独立复制的 lwIP TCP 客户端实现（内容未改，原文件未改） |

### 2.2 本轮修改文件

| 文件 | 修改内容 |
|---|---|
| `firmware/SmartPetGps/BUILD.gn` | 增加网络/协议源文件、Wi-Fi/lwIP/cJSON include 路径及 `LWIP_CONFIG_FILE` define；保留步骤 A 的 UART/MIDDLEWARE include 与 `CONFIG_UART_SUPPORT_TX/RX` |
| `firmware/SmartPetGps/src/smartpet_gps_main.c` | 入口在创建 `SpGpsTask` 后创建 `SpNetworkTask`（栈 10KB、优先级 23）；即使 GPS 服务初始化日志报错或 GPS 任务创建失败，仍继续创建网络任务 |
| `docs/reports/gps-stage2-stepB-review.md` | 本验收报告（更新网络任务、Wi-Fi/TCP、消息、重连、隔离、构建与回归结果） |

### 2.3 复用的既有 GPS 文件（本轮未修改）

- `firmware/SmartPetGps/drivers/gps_uart.c/.h`
- `firmware/SmartPetGps/drivers/gps_nmea.c/.h`
- `firmware/SmartPetGps/drivers/gps_fix_state.c/.h`
- `firmware/SmartPetGps/include/gps_config.example.h`
- `firmware/SmartPetGps/include/gps_service.h`
- `firmware/SmartPetGps/services/gps_service.c`
- `firmware/SmartPetGps/tests/` 与 `scripts/test_gps_stepA.ps1`

### 2.4 修改的原有项目文件

**无。** 未修改 `firmware/SmartPet/`、Qt 客户端、公共协议、数据库、地图、测试脚本、根 `.gitignore` 或 `README.md`。

### 2.5 构建/测试产物（均位于 `.gitignore` 忽略的 `build/`）

| 路径 | 说明 |
|---|---|
| `build/firmware/smartpet_gps_stepB_network_all.fwpkg` | 本轮含网络上报的完整 GPS 固件产物，1,522,540 字节 |
| `build/firmware/smartpet_gps_stepB_network_all.fwpkg.sha256` | 本轮产物 SHA256 记录 |
| `build/firmware/gps_stepB_network_build.log` | 本轮成功构建日志，19,789 字节 / 147 行 |
| `build/firmware/smartpet_gps_stepB_all.fwpkg` | 上一轮无网络版步骤 B 历史产物（保留，不覆盖） |
| `build/firmware/gps_stepB_build.log` | 上一轮无网络版步骤 B 历史构建日志 |
| `build/gps_stepA/gps_stepA_test.log` | 步骤 A 回归测试日志（重新运行生成） |
| `build/gps_stepA/test_gps_stepA.exe` | 步骤 A 回归测试可执行文件 |

## 3. 网络任务、Wi-Fi/TCP、消息发送与重连实现

### 3.1 任务创建与隔离

- `SmartPetGpsEntry()`（`src/smartpet_gps_main.c`）：
  - 调用 `gps_service_init()` 初始化 GPS 快照互斥锁及内部状态；失败时打印 `[GPS][ERROR] service init failed...`，但不提前返回；
  - 创建 `SpGpsTask`：优先级 22、栈 `1024*8`、周期 50ms、负责 GPS UART/NMEA/状态机；
  - 创建 `SpNetworkTask`：优先级 23、栈 `1024*10`、入口 `gps_network_service_task`；
  - 任一任务创建失败只打印对应错误，不取消另一任务。
- `gps_network_service.c` 不调用 UART、NMEA、GPIO 或 `gps_service.c` 内部静态状态；只通过 `gps_service_get_snapshot()` 获取互斥保护的快照副本。`SpGpsTask` 与 `SpNetworkTask` 不共享 socket、动态内存或 UART 缓冲。
- 网络侧 `sp_wifi_connect()`、`sp_tcp_connect()`、`send/recv` 全部在 `SpNetworkTask` 中运行；Wi-Fi 连接/DHCP 等待和发送失败只使网络会话结束并按退避重连，不阻塞或终止 `SpGpsTask`。
- 默认无真实凭据时，配置校验失败只让网络任务打印 `[GPS-NET][ERROR]` 并保持离线/退出网络任务；GPS 任务继续运行。这是构建产物使用示例空 SSID 时的预期行为，不是网络运行时验证通过。

### 3.2 Wi-Fi 与 TCP Client

- `firmware/SmartPetGps/network/smartpet_wifi.c/.h`、`smartpet_tcp.c/.h` 为原 `firmware/SmartPet/network/` 实现的独立副本（SHA256 对应文件一致），提供：
  - `sp_wifi_init`：注册连接状态回调、使能 STA；
  - `sp_wifi_connect`：添加一次 AP 配置、等待关联超时（默认 15000ms）、等待 `wlan0` DHCP 绑定；
  - `sp_wifi_is_ready`：关联 + DHCP 就绪检查；
  - `sp_tcp_connect`：IPv4 TCP Client 连接；
  - `sp_tcp_send`：`MSG_DONTWAIT` + 1500ms 有界发送轮询，失败返回 -1；
  - `sp_tcp_recv`：非阻塞接收，返回 0 表示暂无数据，-1 表示对端关闭/错误；
  - `sp_tcp_close`：关闭 socket。
- `gps_network_service_task` 主循环：
  1. 校验 SSID 非空、server host 非空、端口 `1..65535`；不满足则打印 `[GPS-NET][ERROR]` 后保持离线（GPS 任务不受影响）；
  2. 若 Wi-Fi 未就绪，调用 `sp_wifi_connect(SSID, PASSWORD, timeout)`；失败按 `reconnect_min_ms`（默认 500ms）到 `reconnect_max_ms`（默认 5000ms）指数退避；
  3. 调用 `sp_tcp_connect(host, port)`；失败同样退避重试；
  4. 建连成功重置退避，运行 `gps_net_run_session(fd)`；会话结束调用 `sp_tcp_close(fd)`，等待初始退避后重新进入 Wi-Fi/TCP 连接流程；
  5. 每次 TCP 重连都会建立新会话（`seq` 从 0 重置，`hello` 为 `seq=1`，随后发送当前 `gps` 快照），不重放旧会话队列。

### 3.3 消息格式与发送策略

`firmware/SmartPetGps/network/gps_protocol.c` 使用 cJSON 生成单行 JSON（结尾 `\n`），统一信封字段符合阶段一草案和现有 `smartpet/1.0` 规范：

```json
{
  "protocol": "smartpet/1.0",
  "device_id": "bearpi-gps-001",
  "msg_type": "hello|heartbeat|gps",
  "seq": 1,
  "timestamp": "1970-01-01T00:00:12.000Z",
  "source": "hardware",
  "payload": {}
}
```

- **hello**（每次新 TCP 会话第一帧，`seq=1`）：
  - `payload.device_name` = 配置的 `SMARTPET_GPS_DEVICE_NAME`（默认 `SmartPet GPS BearPi`）；
  - `payload.role` = `"gps_tracker"`；
  - `payload.model` = 配置的 `SMARTPET_GPS_MODEL`（默认 `BearPi-HM Nano 2 + E53-ST1 (L80-R)`）；
  - `payload.firmware_version` = 配置的 `SMARTPET_GPS_FIRMWARE_VERSION`（默认 `0.1.0-gps`）；
  - `payload.heartbeat_interval_ms` = 配置心跳间隔（默认 2000，合法范围 50~3600000，否则回退 2000）；
  - `payload.capabilities` = `["heartbeat","gps"]`；
  - `payload.state` 为兼容现有设备状态结构发送默认占位快照：`mode:"manual"`、`light_on:false`、`motor_on:false`、8 项默认 thresholds、`feeder:{present:false,capacity_g:0,stock_g:0}`。
- **heartbeat**（默认每 2000ms，`seq` 递增）：
  - `payload.uptime_ms` = 开机毫秒时间。
- **gps**：
  - `payload.valid` 为布尔值、`payload.status` 为状态字符串；
  - 仅当 `fix.state == FIXED` 且 `fix.valid == true` 且坐标在 `[-90,90]/[-180,180]` 内时发送 `valid:true, status:"fixed", latitude:<double>, longitude:<double>`；
  - 否则发送 `valid:false` 及对应状态 `"searching"`/`"no_fix"`/`"unavailable"`，**payload 不包含 latitude/longitude 字段**；若快照内部出现 `FIXED` 与 `valid=false` 不一致的防御场景，按 `"no_fix"` 发送且不带坐标，绝不把旧坐标伪装为当前有效位置；
  - 首次建连发送 hello 后立即发送当前 GPS 快照（即使为 searching/unavailable）；之后按 `SMARTPET_GPS_REPORT_INTERVAL_MS`（默认 1000ms）周期发送；每次循环同时比较 `init_status/uart_ready/fix.state/fix.valid/有效坐标`，发生变化则立即发送并重置周期；
  - 不发送 `altitude_m`/`satellites`（第一版明确不实现、不伪造）；不携带 `request_id`。
- 时间戳使用与现有固件一致的 uptime 派生 ISO-8601 格式（`1970-01-01T00:00:00.000Z + uptime`，见 `docs/protocol.md`）；不伪造真实墙钟时间，Qt 侧历史上报仍以接收时间排序。
- 网络任务对服务端发来的意外数据只做有界读取丢弃以检测关闭/错误（每轮最多 512 字节），本步骤不实现命令解析、ACK 或遥测；未修改 Qt/公共协议，步骤 C 之前当前 Qt 端不会识别 `gps_tracker`/`gps`，端到端联调未执行。

### 3.4 断线检测、自动重连与重连注册

- 断线检测条件：
  - `sp_tcp_recv` 返回 -1（对端关闭/接收错误）；
  - `sp_tcp_send`（hello/heartbeat/gps）返回失败；
  - `sp_wifi_is_ready()` 为假（Wi-Fi 断开关联或 DHCP 丢失）。
- 触发后立即结束会话并 `sp_tcp_close`；外层任务重新执行 Wi-Fi（如未就绪）/TCP 连接，连接失败按 500ms→1000ms→…→5000ms 封顶退避；建连成功后重置退避。
- 新会话重置 `seq=0`，首帧重新发送 `hello`（`seq=1`），第二帧发送当前最新 `gps` 快照；重新注册流程不依赖旧会话状态，不保存无限离线队列。
- 采用现有 TCP 应答/关闭检测机制，没有额外 TCP keepalive 设置；长期静默半开连接依赖后续 heartbeat 发送失败或硬件网络栈检测，需阶段 6 实测验证。

### 3.5 配置与凭据保护

- 新增 `include/smartpet_gps_config.example.h`，通过 `__has_include("smartpet_gps_config.h")` 优先加载本地独立配置，否则回退示例默认值（与现有 SmartPet 配置方式一致，但完全独立于 `smartpet_config.h`）。
- 配置项包括：`SMARTPET_GPS_WIFI_SSID`、`SMARTPET_GPS_WIFI_PASSWORD`、`SMARTPET_GPS_SERVER_HOST`、`SMARTPET_GPS_SERVER_PORT`、设备身份/名称/型号/固件版本、心跳/上报周期、Wi-Fi 超时、重连最小/最大退避。
- 本地真实配置 `include/smartpet_gps_config.h` 被新增的 `firmware/SmartPetGps/.gitignore` 忽略；仓库/VM 中未创建真实配置，未写入真实密码。
- 日志只包含设备 ID、服务器地址/端口、周期、Wi-Fi 结果名称、消息类型/seq/valid/status；不打印 `SMARTPET_GPS_WIFI_PASSWORD`，也不打印 SSID 明文（仅判断是否已配置并输出错误提示）。
- 构建使用的示例默认 SSID 为空，运行时网络任务会打印配置错误并保持离线；这保证无凭据也能完成构建验证，但不代表 Wi-Fi/TCP 硬件联调通过。

### 3.6 原 GPS 服务/GPIO/UART 行为（保持不变）

- `services/gps_service.c` 仍只初始化 GPIO10（GPS_RST）和 GPIO13（GPS_EN）为输出低电平，调用步骤 A `gps_uart_init()` 注册 UART2 RX 回调，`SpGpsTask` 周期 50ms 最多处理 256 字节/轮，发布互斥快照。
- 未初始化 GPIO11，未调用 `E53ST1Init()`/`BeepStatusSet()`，未链接环境驱动；`SpNetworkTask` 不修改 GPS 状态机或 UART 环形缓冲。

## 4. GPIO 引脚冲突检查

| 资源 | 用途 | 本步骤代码行为 | 冲突检查 |
|---|---|---|---|
| GPIO10 | E53-ST1 GPS_RST | `IoTGpioInit/SetFunc(GPIO_10_GPIO)/SetDir(OUT)/SetOutputVal(低)` | 独立 GPS 固件仅此用途；不链接环境驱动 |
| GPIO13 | E53-ST1 GPS_EN | `IoTGpioInit/SetFunc(GPIO_13_GPIO)/SetDir(OUT)/SetOutputVal(低)` | 独立 GPS 固件仅此用途；不链接环境驱动 |
| GPIO7 / GPIO8 | UART2 RXD / TXD | 步骤 A `gps_uart_init()` 以 `S_MGPIO7`/`S_MGPIO8` 参数调用 `uapi_uart_init`；SDK pinmux 同时触及 GPIO6（UART2 RTS 复用） | 独立 GPS 固件；不与环境板共用引脚 |
| GPIO11 | E53-ST1 蜂鸣器 PWM3 / 环境板电机 | **新固件源码未初始化、未设置功能、未输出 PWM**；仅注释/启动日志说明 untouched | **无冲突**：无 `E53ST1Init`/`BeepStatusSet`/`IoTPwmInit/Start` 调用 |
| I2C1 GPIO15/16、灯 GPIO9、按键 GPIO3、环境业务/网络 | 环境监测功能 | 独立 GPS 固件 `BUILD.gn` 不编入环境驱动/业务/网络源码；`firmware/SmartPet/` 未修改 | 无冲突，双固件隔离 |

产物字符串静态检查（仅验证链接内容，不是硬件测试）：

| 检查字符串 | 出现次数 | 结论 |
|---|---:|---|
| `[GPS] init OK` | 1 | 包含 GPS 初始化成功日志 |
| `SpGpsTask` | 1 | 包含 GPS 任务 |
| `SpNetworkTask` | 1 | 包含网络任务 |
| `[GPS-NET] task started` | 1 | 包含完整网络任务（本轮新增） |
| `[GPS-NET] TX hello` / `TX heartbeat` / `TX gps` | 各 1 | 包含三类出站消息路径 |
| `[GPS-NET] session ended` | 1 | 包含会话结束/重连路径 |
| `gps_tracker` / `smartpet/1.0` / `capabilities` | 各 1 | 包含 GPS 协议角色/版本/能力字段 |
| `heartbeat_interval_ms` / `uptime_ms` | 1 / 2 | 包含 hello/heartbeat/gps payload 字段 |
| `SmartPetHwCheckEntry` | 0 | 未链接环境固件入口 |
| `[SENSOR] hardware init OK` / `[ACTUATOR] self-test` | 0 / 0 | 未链接环境传感器/执行器启动路径 |
| `E53ST1Init` / `BeepStatusSet` | 0 / 0 | 未链接原 E53-ST1 驱动/蜂鸣器 |

## 5. 构建结果与产物

### 5.1 构建环境与过程

- SDK：VM `192.168.88.132` 上 `/home/bearpi/bearpi-hm_nano_2`；产品 `bearpi_hm_nano_2`；编译器 `riscv32-linux-musl-gcc 7.3.0`。
- 将 `firmware/SmartPetGps/` 的 `BUILD.gn`、`include/`、`src/`、`services/`、`drivers/`、`network/` 复制到 SDK 应用目录：
  `/home/bearpi/bearpi-hm_nano_2/device/board/bearpi/bearpi_hm_nano_2/app/SmartPetGps/`；未复制测试目录和真实配置（real config absent）。
- 构建前备份 SDK `app/BUILD.gn` 和旧环境产物/静态库；临时将激活特征由 `SmartPet:smartpet_hw_check` 切换为 `SmartPetGps:smartpet_gps`，并将旧 `libsmartpet_hw_check.a`（`out/.../libs` 及 SDK `interim_binary` 2 份）临时移出链接目录，避免旧环境代码混入。
- 执行命令：`hb build --product-name bearpi_hm_nano_2`。
- 构建成功后：拷贝产物和构建日志到本地；恢复 SDK `app/BUILD.gn` 原内容（仍激活 `SmartPet:smartpet_hw_check`）、恢复旧环境静态库和原 `out` 旧 fwpkg/load_only；移除本次新生成的 `libsmartpet_gps.a` 链接目录副本；GPS 应用源码目录及对象文件保留在 SDK 构建目录；未修改 SDK 原环境源码。

### 5.2 最终构建结果（实际 PASS）

- **BUILD_EXIT=0**
- 编译/链接的 GPS 源文件：
  - `src/smartpet_gps_main.c`
  - `services/gps_service.c`
  - `network/gps_network_service.c`
  - `network/gps_protocol.c`
  - `network/smartpet_wifi.c`
  - `network/smartpet_tcp.c`
  - `drivers/gps_uart.c`
  - `drivers/gps_nmea.c`
  - `drivers/gps_fix_state.c`
- 日志关键行：
  - `gcc cross compiler .../SmartPetGps/src/...smartpet_gps_main.o`
  - `gcc cross compiler .../SmartPetGps/services/...gps_service.o`
  - `gcc cross compiler .../SmartPetGps/network/...gps_network_service.o`
  - `gcc cross compiler .../SmartPetGps/network/...gps_protocol.o`
  - `gcc cross compiler .../SmartPetGps/network/...smartpet_wifi.o`
  - `gcc cross compiler .../SmartPetGps/network/...smartpet_tcp.o`
  - `gcc cross compiler .../SmartPetGps/drivers/...gps_uart.o`
  - `gcc cross compiler .../SmartPetGps/drivers/...gps_nmea.o`
  - `gcc cross compiler .../SmartPetGps/drivers/...gps_fix_state.o`
  - `AR libs/libsmartpet_gps.a`
  - `bearpi_hm_nano_2 build success`
  - `Cost Time: 0:00:52`
- 构建日志：`build/firmware/gps_stepB_network_build.log`（19,789 字节，147 行）；无编译错误、无编译警告；日志中仅有 OHOS 环境提示（`ccache disabled`、`target_cpu` 默认提示、GN 无影响参数提示），不属于代码错误或编译警告。
- **本轮完整网络固件产物**：`build/firmware/smartpet_gps_stepB_network_all.fwpkg`
  - 大小：**1,522,540 字节**
  - SHA256：**`B51E6E1770A6F03DE7C5FB6F016D2591CCAFCDCD0C00601681AAF1D2A3C903EA`**
  - 校验文件：`build/firmware/smartpet_gps_stepB_network_all.fwpkg.sha256`
  - 产物类型：WS63 `ws63-liteos-app_all.fwpkg`；未烧录、未在硬件上启动。
- 上一轮无网络版产物 `build/firmware/smartpet_gps_stepB_all.fwpkg`（1,493,612 字节 / SHA256 `107EFAF8...`）保留作为历史记录，不作为本轮最终产物。

## 6. 步骤 A 回归测试与 PASS/FAIL/BLOCKED/NOT RUN 状态

### 6.1 步骤 A 回归测试（实际 PASS）

执行命令（工程根目录 `E:\yuwans QT\SmartPetSystem`）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\test_gps_stepA.ps1
```

实际结果：

- `compile_exit=0`（`-std=c99 -Wall -Wextra -Werror`）
- `run_exit=0`，`RESULT PASS`
- `SUMMARY checks=1304 failures=0`
- 19 组测试全部 PASS，日志：`build/gps_stepA/gps_stepA_test.log`
- 本轮未修改步骤 A 的 UART/NMEA/状态机模块；回归测试与步骤 A 验收时的 1304 项检查一致。

### 6.2 状态区分表

| 验证项 | 状态 | 实际依据/说明 |
|---|---|---|
| GPS 独立固件（含网络任务/协议）完整构建、链接、fwpkg 打包 | **PASS** | `hb build --product-name bearpi_hm_nano_2` 退出码 0，`build success`，9 个 GPS 源文件编译/归档，产物 1,522,540 字节，SHA256 已记录 |
| 步骤 A 全部 19 组宿主机回归测试 | **PASS** | 19 组、1304 项检查，0 失败 |
| 产物内容静态检查 | **PASS** | 含 GPS + GPS-NET 入口/任务/hello/heartbeat/gps 路径和 `gps_tracker`/`smartpet/1.0` 字符串；环境固件入口/传感器/执行器/原 E53-ST1 驱动字符串均为 0 |
| GPIO 冲突与配置静态检查 | **PASS** | 仅初始化 GPIO10/13 + UART2；未触碰 GPIO11/PWM/E53-ST1；配置模板独立、无真实密码、`.gitignore` 忽略本地配置；网络日志不打印密码/SSID |
| 真实 Wi-Fi 关联/DHCP、TCP 连接 Qt Server、hello/heartbeat/gps 实际收包与断线重连 | **BLOCKED** | 用户禁止连接真实硬件/烧录/操作 COM6；本轮构建使用空 SSID 示例，未配置真实网络；不能把编译/字符串检查当成实网通过 |
| 真实 UART2 RX 回调、L80-R 实际 NMEA、GPIO7/8/10/13 连通性、实机定位状态转换 | **BLOCKED** | 需要烧录和真实 GPS/网络硬件，本步骤禁止 |
| SpGpsTask 与网络阻塞隔离、互斥快照并发压力、长期运行稳定性 | **BLOCKED** | 代码已分任务并采用有界发送/超时/互斥快照，但无硬件运行验证，不能标记实机通过 |
| 与当前 Qt 客户端的端到端协议联调 | **NOT RUN** | 步骤 C 尚未扩展 Qt/公共协议的 `gps` 消息与 `gps_tracker` 角色；本步骤只按阶段一草案实现出站构帧，未修改 Qt/协议 |
| 网络命令接收/ACK、遥测、GPS 模拟器、地图页面 | **NOT RUN** | 不属于本轮网络上报范围，未实现 |
| 环境监测固件回归构建/运行 | **NOT RUN** | 未修改 `firmware/SmartPet/`；不运行环境固件构建/测试以免无关改动 |
| 最终构建 FAIL | 无 | 本轮含网络完整固件一次构建成功；无最终失败项 |

## 7. 遗留问题

1. **实网/硬件未验证（BLOCKED）**：虽然 Wi-Fi/TCP/协议代码已在真实 WS63 SDK 完整编译链接，但未烧录、未连接硬件、未配置真实 Wi-Fi 凭据，无法确认：
   - 真实 AP 关联、DHCP、Wi-Fi 断线回调、TCP 连接 Qt Server、keepalive/半开连接行为；
   - 实际 `hello`/`heartbeat`/`gps` JSON 在 Qt TCP Server 的接收、校验与重连注册时序；
   - 实际 UART2 RX 回调、L80-R NMEA、GPIO10/13/7/8 连通性与实机超时参数。
2. **步骤 C 协议/Qt 端尚未扩展（NOT RUN）**：当前 Qt 客户端/公共协议未加入 `gps` 消息和 `gps_tracker` 角色；GPS 固件按阶段一草案发送，可能在当前 Qt 被拒绝或无法正确显示。本轮未修改 Qt/公共协议，不能声称端到端链路已通。
3. **配置默认空 SSID**：本地真实配置 `include/smartpet_gps_config.h` 未创建/未入库，构建使用空 SSID 示例；运行时网络任务会打印配置错误并保持离线。实际部署需按模板创建本地配置（不入库、不写日志），本轮未提供或验证真实凭据。
4. **任务优先级与阻塞隔离需实测**：`SpGpsTask` 优先级 22、`SpNetworkTask` 优先级 23（沿用阶段一方案），网络任务中的 `sp_wifi_connect`/`sp_tcp_connect` 可能阻塞网络任务自身；代码层面通过独立任务、有界发送/接收、超时退避和短互斥快照避免共享资源阻塞，但未在真实 RTOS/硬件上测量任务优先级、连接阻塞对 GPS 解析延迟的影响，需实机验证。
5. **断线检测边界**：通过 `recv` 关闭/错误、发送失败、Wi-Fi 关联/DHCP 失联检测；未启用 TCP keepalive，完全静默半开连接可能依赖下一次 heartbeat 发送失败或网络栈超时发现；需阶段 6 实测。
6. **无命令接收/ACK**：本步骤只实现出站 hello/heartbeat/gps；对服务端意外数据仅丢弃以检测连接状态，不解析命令、不回 ACK；如后续需要服务端命令交互，按步骤 C/后续设计另行扩展。
7. **无独立网络协议单测**：本轮通过目标侧完整编译链接、产物字符串检查和步骤 A 回归；未新增 host 级 JSON builder 单测或真实 TCP 回环测试，后续阶段 5/6 需补联通验证。
8. **GPIO10/13 时序与复位脉冲未硬件验证**：仍按 SDK 参考输出低电平，未实机确认 E53-ST1 上电/复位时序。

## 8. Git 状态（确认没有提交或推送）

- 分支：`main`
- HEAD：`c958186d90b5974eeca4a78cee9937d06c7a78ba`（与本轮开始前一致）
- 未执行 `git commit`、`git push`、`git reset`、`git checkout`、`git clean` 或暂存操作；`git diff --cached --name-only` 为空。
- 原有已跟踪修改/删除保持不变（`.gitignore` 用户既有修改、用户删除的 `README.md`、`device_simulator/...`、`qt_client/...`、`scripts/run_client.ps1`、`scripts/run_simulator.ps1` 等 13 项）。
- 本步骤新增/更新的未跟踪源码文件：
  - `firmware/SmartPetGps/BUILD.gn`（本轮更新）
  - `firmware/SmartPetGps/src/smartpet_gps_main.c`（本轮更新）
  - `firmware/SmartPetGps/include/gps_service.h`、`include/gps_config.example.h`、`include/smartpet_gps_config.example.h`、`include/gps_protocol.h`、`include/gps_network_service.h`
  - `firmware/SmartPetGps/services/gps_service.c`
  - `firmware/SmartPetGps/network/gps_network_service.c`、`network/gps_protocol.c`、`network/smartpet_wifi.c/.h`、`network/smartpet_tcp.c/.h`
  - `firmware/SmartPetGps/drivers/gps_uart.c/.h`、`gps_nmea.c/.h`、`gps_fix_state.c/.h`
  - `firmware/SmartPetGps/tests/...`、`firmware/SmartPetGps/.gitignore`
  - `docs/reports/gps-stage2-stepB-review.md`
- 既有 `firmware/SmartPet/`、`docs/reports/` 等仍处于原有未跟踪状态；本步骤未修改 `firmware/SmartPet/`、`docs/reports/gps-stage0-source-audit.md`、`docs/reports/gps-stage1-implementation-plan.md`、`docs/reports/gps-stage2-stepA-review.md`。
- `build/firmware/` 和 `build/gps_stepA/` 下构建/测试产物和日志位于 `.gitignore` 忽略的 `build/`，不属于 Git 跟踪文件。
- 按用户“不执行 Git commit/push”的限制，本报告未上传 GitHub。

## 9. 未完成项目及原因

| 未完成项目 | 原因/边界 |
|---|---|
| 烧录、COM6 串口观察、真实 Wi-Fi/TCP/Qt 服务器联调、真实 L80-R/GPIO 验证 | 用户禁止烧录、操作 COM6、连接真实硬件 |
| 配置真实 Wi-Fi 凭据并实网验证 | 无真实凭据/硬件授权；按安全要求不写真实密码、不入库、不输出日志；构建使用空 SSID 示例 |
| 步骤 C Qt/公共协议 `gps` 消息与 `gps_tracker` 角色扩展 | 用户明确不修改 Qt/公共协议、不实现步骤 C |
| 网络命令处理/ACK、GPS 模拟器、地图页面 | 不属于本轮网络上报范围 |
| 目标 RTOS 下快照/任务隔离压力测试、长期稳定性 | 依赖烧录/硬件运行，本步骤未执行 |
| 环境监测固件回归构建/运行 | 不修改 `firmware/SmartPet/`；与 GPS 独立固件范围无关 |
| 报告上传 GitHub | 用户明确要求本轮不执行 Git commit/push |

## 10. 对原 SmartPet 环境监测固件的影响说明

1. **本地源码零改动**：本轮未修改 `firmware/SmartPet/` 任何文件，未将 GPS 网络/服务加入环境固件 `BUILD.gn` 或环境任务；E53_IA1、SHT30、BH1750、GPIO9 灯、GPIO11 电机、GPIO3 按键、AUTO/MANUAL、Wi-Fi/TCP 与 `smartpet/1.0` 协议原路径未触碰。
2. **独立网络代码**：`smartpet_wifi.c/.h`、`smartpet_tcp.c/.h` 为复制到 `firmware/SmartPetGps/network/` 的独立副本，原文件未被修改；GPS 专用 `gps_network_service.c`、`gps_protocol.c` 仅属于 GPS 应用。
3. **硬件隔离**：独立 GPS 固件仅初始化 GPIO10、GPIO13 和 UART2，不初始化 GPIO11/蜂鸣器 PWM，不调用 `E53ST1Init()`/`BeepStatusSet()`，不链接环境驱动。
4. **SDK 构建隔离**：构建时仅在 VM SDK 临时切换 `app/BUILD.gn` 激活项并临时移走旧 `libsmartpet_hw_check.a` 防止旧库混链；构建后已恢复 `app/BUILD.gn`、旧库及旧 `out` 产物，未修改 SDK 原环境源码。新产物字符串检查确认未包含环境固件入口/传感器/执行器/原 E53-ST1 驱动路径。
5. **后续边界**：步骤 C/后续网络扩展只能通过 `gps_service_get_snapshot()` 读取快照；不得将 GPS 逻辑直接并入环境固件的采样/按键/网络任务；任何需要修改 `firmware/SmartPet/`、GPIO11、公共协议或 Qt 的内容须另行授权。
