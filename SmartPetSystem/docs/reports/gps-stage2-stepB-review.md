# GPS 阶段二步骤 B 验收报告：GPS 独立固件集成与网络上报

- 日期：2026-12-27
- 工程路径：`E:\yuwans QT\SmartPetSystem`
- 执行范围：GPS 阶段二步骤 B 独立固件、网络上报及两项评审问题修复（时间戳语义、连续会话重连退避）；完成后停止，未进入步骤 C。
- 依据资料：
  1. `docs/reports/gps-stage1-implementation-plan.md`（第 5、6、12 节步骤 B 与 GPS 协议草案）
  2. `docs/reports/gps-stage2-stepA-review.md`（步骤 A 已验收模块与边界）
  3. `firmware/SmartPet/network/`、`firmware/SmartPet/include/` 原环境 Wi-Fi/TCP 实现（仅复制为独立文件，不修改原环境固件）
  4. WS63 SDK `/home/bearpi/bearpi-hm_nano_2` 的 Wi-Fi/lwIP/cJSON/GPIO/UART 接口与构建配置
- 执行边界：未修改 `firmware/SmartPet/`、Qt 工程、公共协议、数据库、地图；未实现步骤 C 的 Qt 协议扩展、命令处理、GPS 模拟器或地图页面；未烧录、未操作 COM6、未连接真实硬件；未执行 Git commit/push；未恢复根目录 `README.md`。

> 按用户“本轮不执行 Git commit/push”的限制，本报告仅保存在本地工作区，未上传 GitHub。

---

## 1. 本步骤完成情况

- [x] GPS 独立固件入口、GPS 服务任务和互斥快照：`SpGpsTask` 独立执行 UART2 读取、NMEA 解析、定位状态机及 `gps_service_get_snapshot()` 快照发布。
- [x] 独立 `SpNetworkTask`：Wi-Fi Station、TCP Client、hello/heartbeat/gps 出站、周期快照、断线检测与自动重连；仅读取 GPS 快照，不直接访问 UART/NMEA/GPIO。
- [x] 独立 Wi-Fi/TCP 源码副本（`firmware/SmartPetGps/network/smartpet_wifi.c/.h`、`smartpet_tcp.c/.h`，与原文件 SHA256 一致），原 `firmware/SmartPet/` 未改。
- [x] 修复时间戳语义（本轮评审问题 1）：`gps_protocol.c` 不再把 `uptime_ms` 当 Unix UTC；只接受真实 UTC 毫秒值并格式化为 ISO-8601 UTC。`gps_network_service.c` 使用合法 RMC A 的 UTC 日期/时间（`ddmmyy`/`hhmmss[.sss]`）作为可靠时间源，结合单调时钟推进；无可靠 UTC 时推迟 TCP 上报并打印等待日志，不发送伪造的 1970 日期。
- [x] 修复重连退避（本轮评审问题 2）：连续连接失败或未达到稳定时长的短会话会按配置逐步指数增加退避并封顶；只有 TCP 会话持续时间达到 `SMARTPET_GPS_STABLE_CONNECTION_MS`（默认 30s）后才重置为最小退避。
- [x] 独立 Wi-Fi/Qt 配置模板 `smartpet_gps_config.example.h` 与本地配置忽略规则；未硬编码真实密码，日志不输出密码/SSID。
- [x] 使用现有 WS63 SDK 完整构建 GPS 固件（含 9 个源文件）成功并生成 fwpkg。
- [x] 重新运行步骤 A 全部 19 组测试，全部 PASS（1304 项检查）；临时宿主机协议检查 35 项 PASS。
- [ ] 真实 Wi-Fi/DHCP、TCP/JSON 实网收发、重连时序、UART2/L80-R/GPIO 实物验证未执行（无硬件/禁止烧录/禁止操作 COM6，见第 6 节状态表）。

## 2. 实际新增和修改的文件清单

### 2.1 本轮评审修复修改的文件

| 文件 | 修改内容 |
|---|---|
| `firmware/SmartPetGps/network/gps_protocol.c` | 移除 `1970 + uptime` 时间戳格式化；新增真实 Unix UTC 毫秒格式化 `gps_protocol_format_utc_timestamp()` 和 RMC UTC 日期/时间解析校验 `gps_protocol_parse_rmc_utc()`；非法/缺失日期时间返回失败，不提供伪造日期回退 |
| `firmware/SmartPetGps/include/gps_protocol.h` | 更新时间戳接口声明与注释，明确参数为真实 Unix UTC 毫秒、不是 uptime |
| `firmware/SmartPetGps/network/gps_network_service.c` | 从合法 RMC A 的 UTC 日期/时间同步 UTC 基准并用单调时钟推进；UTC 不可用时推迟 TCP/发送且不伪造；重构重连退避为稳定会话阈值后才重置、连续失败/短会话指数增加并封顶 |
| `firmware/SmartPetGps/include/smartpet_gps_config.example.h` | 新增 `SMARTPET_GPS_STABLE_CONNECTION_MS`（默认 30000ms）配置项 |
| `docs/reports/gps-stage2-stepB-review.md` | 更新本验收报告 |

### 2.2 步骤 B 已新增的固件文件（含上一轮网络补齐）

| 文件 | 用途 |
|---|---|
| `firmware/SmartPetGps/BUILD.gn` | GPS 固件静态库 `smartpet_gps` 构建配置：9 个源文件，UART/Wi-Fi/lwIP/cJSON include 与 defines；不含环境驱动 |
| `firmware/SmartPetGps/src/smartpet_gps_main.c` | 独立固件入口：创建 `SpGpsTask`（优先级 22、栈 8KB）和 `SpNetworkTask`（优先级 23、栈 10KB） |
| `firmware/SmartPetGps/services/gps_service.c`、`include/gps_service.h` | GPIO10/13 初始化、GPS 任务循环、状态日志和互斥快照 |
| `firmware/SmartPetGps/drivers/gps_uart.c/.h` | 步骤 A UART2 有界接收与 RX 回调 |
| `firmware/SmartPetGps/drivers/gps_nmea.c/.h` | 步骤 A NMEA 行重组与 RMC 解析 |
| `firmware/SmartPetGps/drivers/gps_fix_state.c/.h` | 步骤 A 定位状态机，保留 RMC UTC 原始日期/时间 |
| `firmware/SmartPetGps/network/gps_network_service.c`、`include/gps_network_service.h` | 独立网络任务与快照消费 |
| `firmware/SmartPetGps/network/gps_protocol.c`、`include/gps_protocol.h` | 独立 GPS 出站 JSON 协议构帧与 UTC 时间处理 |
| `firmware/SmartPetGps/network/smartpet_wifi.c/.h`、`smartpet_tcp.c/.h` | 原环境 Wi-Fi/TCP 实现的独立副本，内容一致 |
| `firmware/SmartPetGps/include/gps_config.example.h` | UART/NMEA/定位超时配置模板 |
| `firmware/SmartPetGps/include/smartpet_gps_config.example.h` | 独立 Wi-Fi/服务器/设备身份/重连/稳定阈值配置模板（SSID/密码默认空） |
| `firmware/SmartPetGps/.gitignore` | 忽略本地真实配置 `include/smartpet_gps_config.h` |
| `firmware/SmartPetGps/tests/...`、`scripts/test_gps_stepA.ps1` | 步骤 A 19 组宿主机测试及其假 SDK/脚本（未修改） |

### 2.3 修改的原有项目文件

**无。** 未修改 `firmware/SmartPet/`、Qt 工程、公共协议、数据库、地图、同步脚本、根 `.gitignore` 或 `README.md`。

### 2.4 构建/测试产物（位于 `.gitignore` 忽略的 `build/`）

| 路径 | 说明 |
|---|---|
| `build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg` | 本轮修复后的完整 GPS 固件产物，1,524,268 字节 |
| `build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg.sha256` | 本轮产物 SHA256 记录 |
| `build/firmware/gps_stepB_fix_build.log` | 本轮成功构建日志，18,793 字节 / 140 行 |
| `build/firmware/smartpet_gps_stepB_network_all.fwpkg` | 上一版网络固件历史产物（保留） |
| `build/firmware/gps_stepB_network_build.log` | 上一版网络构建日志（保留） |
| `build/firmware/smartpet_gps_stepB_all.fwpkg` | 更早无网络版步骤 B 历史产物（保留） |
| `build/gps_stepA/gps_stepA_test.log` | 步骤 A 回归测试日志（重新运行） |
| `build/gps_stepA/test_gps_stepA.exe` | 步骤 A 回归测试可执行文件 |

## 3. 网络任务、Wi-Fi/TCP、消息发送与重连实现

### 3.1 任务创建与隔离

- `SmartPetGpsEntry()`：调用 `gps_service_init()`，创建 `SpGpsTask`（优先级 22、栈 8KB、周期 50ms）和 `SpNetworkTask`（优先级 23、栈 10KB）；GPS 服务初始化报错或任一任务创建失败只打印对应日志，不取消另一任务。
- `gps_network_service.c` 不调用 UART、NMEA、GPIO 或 GPS 内部静态状态，只通过 `gps_service_get_snapshot()` 读取互斥保护快照副本；`SpGpsTask` 与 `SpNetworkTask` 不共享 socket、动态内存或 UART 缓冲。
- Wi-Fi 连接/DHCP、TCP 连接、发送/接收失败均只在 `SpNetworkTask` 内处理，按退避重连；不阻塞 `SpGpsTask`。无真实凭据时网络任务记录配置错误并保持离线/退出网络任务，GPS 任务继续运行。

### 3.2 Wi-Fi 与 TCP Client

- `smartpet_wifi.c/.h`、`smartpet_tcp.c/.h` 为原环境固件对应文件的独立副本；提供 STA 注册/使能、AP 配置、关联与 DHCP 等待（默认 15000ms 超时）、IPv4 TCP Client 连接、`MSG_DONTWAIT` 有界发送（1500ms 轮询超时）和非阻塞接收。
- `gps_network_service_task` 外层流程：
  1. 校验 SSID、server host、端口（1~65535）；不满足则打印 `[GPS-NET][ERROR]` 保持离线，GPS 任务不受影响；
  2. Wi-Fi 未就绪时调用 `sp_wifi_connect(SSID, PASSWORD, timeout)`，失败按退避重试；
  3. **时间戳前置条件**：读取快照并尝试同步可靠 UTC；若尚无可靠 UTC，打印一次等待日志并推迟 TCP 连接/上报（不构造伪时间）；
  4. UTC 可用后调用 `sp_tcp_connect(host, port)`，失败按退避重试；
  5. TCP 建连成功后进入会话；会话结束关闭 socket，按稳定/不稳定策略决定下次退避并重连；
  6. 每次 TCP 重连建立新会话，`seq` 从 0 重置，`hello` 为 `seq=1`，随后立即发送当前 `gps` 快照，不重放旧会话队列。

### 3.3 消息格式、时间戳语义与发送策略

`gps_protocol.c` 使用 cJSON 生成单行 JSON（结尾 `\n`），公共信封符合 `smartpet/1.0`：

```json
{
  "protocol": "smartpet/1.0",
  "device_id": "bearpi-gps-001",
  "msg_type": "hello|heartbeat|gps",
  "seq": 1,
  "timestamp": "2026-12-27T12:35:19.500Z",
  "source": "hardware",
  "payload": {}
}
```

- **时间戳语义（本轮修复重点）**：
  - **不再将 uptime 当作 Unix UTC，也不再生成 `1970-01-01T...` 占位日期**；旧 `gps_protocol_format_timestamp(uptimeMs)` 已移除，接口改为 `gps_protocol_format_utc_timestamp(uint64_t unixUtcMs, ...)`，参数必须是真实 Unix UTC 毫秒。
  - 已核对板载 SDK：`rtc.h` 是定时/计数接口而非墙钟；当前 SDK lwIP 配置未启用 SNTP，不能依赖设备本地 RTC/NTP 产生墙钟。
  - 可靠 UTC 来源采用步骤 A 已保存的**合法 RMC A 的 UTC 日期/时间字段**（RMC `ddmmyy` + `hhmmss[.sss]`）。`gps_protocol_parse_rmc_utc()` 严格校验 6 位日期、日历范围、2 位时/分/秒范围及可选 1~3 位毫秒；非法或缺失字段返回失败，不回退到伪造时间。
  - `gps_network_service.c` 在合法 RMC A 到达时记录 `RMC UTC 毫秒` 为 UTC 基准及对应单调 uptime；后续消息用 `UTC基准 + (当前单调 uptime - 基准 uptime)` 生成真实 UTC 时间戳；GPS UTC 后续更新时刷新基准。
  - **尚无可靠 UTC 时**：在满足协议要求的时间戳格式前提下安全处理——不建立/不发送 TCP 消息（hello/gps/heartbeat 全部推迟），打印等待日志，不发送伪日期；待首个合法 RMC A 提供可靠 UTC 后再连接并发送。`heartbeat.payload.uptime_ms` 仍是明确的开机毫秒字段，不充当协议 `timestamp`。
- **hello**（新会话第一帧，`seq=1`）：`role="gps_tracker"`、`device_name/model/firmware_version/heartbeat_interval_ms/capabilities=["heartbeat","gps"]`，`state` 为兼容占位快照（`mode:"manual"`、`light_on:false`、`motor_on:false`、8 项默认 thresholds、`feeder:{present:false,capacity_g:0,stock_g:0}`）。
- **heartbeat**：`payload.uptime_ms` 为开机毫秒。
- **gps**：
  - 仅当 `fix.state == FIXED`、`fix.valid == true` 且经纬度在 `[-90,90]/[-180,180]` 内时发送 `valid:true,status:"fixed",latitude,longitude`；
  - 否则发送 `valid:false` 及对应状态 `"searching"`/`"no_fix"`/`"unavailable"`，**payload 不包含 latitude/longitude**；若内部 `FIXED` 与 `valid=false` 不一致，防御性按 `"no_fix"` 且不带坐标发送；
  - 建连后 hello 后立即发送当前快照；之后按 `SMARTPET_GPS_REPORT_INTERVAL_MS`（默认 1000ms）周期发送，并在初始化状态/可用性/定位状态/有效坐标变化时尽快发送；
  - 不发送 `altitude_m`/`satellites`，不携带 `request_id`。
- 网络任务对服务端意外 RX 仅做有界读取丢弃以检测关闭/错误（每轮最多 512 字节）；不实现命令解析/ACK；未修改 Qt/公共协议，步骤 C 前当前 Qt 不会识别 `gps_tracker`/`gps`。

### 3.4 断线检测、自动重连与退避（本轮修复重点）

- 断线检测条件：`sp_tcp_recv` 返回 -1（对端关闭/接收错误）、hello/heartbeat/gps 发送失败、`sp_wifi_is_ready()` 为假（Wi-Fi 关联或 DHCP 丢失）。
- 退避配置：`SMARTPET_GPS_RECONNECT_MIN_MS`（默认 500ms）、`SMARTPET_GPS_RECONNECT_MAX_MS`（默认 5000ms）、`SMARTPET_GPS_STABLE_CONNECTION_MS`（默认 30000ms，配置值 <1000 时回退 30000ms）。
- 新退避规则：
  - Wi-Fi 连接失败、TCP 连接失败：等待当前 `backoff` 后通过 `gps_net_next_backoff()` 翻倍并封顶 `reconnect_max_ms`；
  - TCP 会话结束：计算本次会话持续时间 `sessionDurationMs`；
    - 若 `sessionDurationMs >= stableMs`（稳定连接）：重置 `backoff = minBackoff`，按最小退避延迟后重连；
    - 若 `< stableMs`（连续短会话/刚连即断开）：按当前 `backoff` 延迟后翻倍并封顶，连续失败持续增大，不再因 TCP 短暂连上就重置；
  - 最高退避始终不超过配置上限；`gps_net_next_backoff()` 对 `current > max/2` 直接返回 `maxBackoff`，避免溢出越界。
- 每次重连建立新会话：重置 `seq=0`，首帧重新发送带真实 UTC `timestamp` 的 `hello`（`seq=1`），第二帧发送当前最新 `gps` 快照；不保存无限离线队列。
- 无额外 TCP keepalive；完全静默半开连接依赖后续 heartbeat 发送失败或网络栈检测，需阶段 6 实测。

### 3.5 配置与凭据保护

- `include/smartpet_gps_config.example.h` 独立于环境 `smartpet_config.h`；通过 `__has_include("smartpet_gps_config.h")` 优先加载本地配置，否则回退示例默认值（SSID/密码空串，实际运行保持离线并打印提示，不影响 GPS 任务）。
- 配置项包括：SSID/密码、Qt Server host/port、设备 ID/名称/型号/版本、心跳/上报周期、Wi-Fi 超时、重连 min/max、稳定会话阈值。
- 真实本地配置 `include/smartpet_gps_config.h` 由 `firmware/SmartPetGps/.gitignore` 忽略；仓库/VM 未创建真实配置，未硬编码真实密码；日志不输出密码或 SSID（仅判断 SSID 是否已配置）。

### 3.6 原 GPS 服务/GPIO/UART 行为（保持不变）

- `gps_service.c` 仅初始化 GPIO10（RST）、GPIO13（EN）输出低电平，调用步骤 A `gps_uart_init()` 注册 UART2 RX 回调；`SpGpsTask` 50ms 周期最多处理 256 字节/轮，发布互斥快照。
- 未初始化 GPIO11，未调用 `E53ST1Init()`/`BeepStatusSet()`/`IoTPwm*`，未链接环境驱动；`SpNetworkTask` 不修改 GPS 状态机或 UART 缓冲。

## 4. GPIO 引脚冲突检查

| 资源 | 用途 | 行为 | 冲突检查 |
|---|---|---|---|
| GPIO10 | E53-ST1 GPS_RST | `IoTGpioInit/SetFunc(GPIO_10_GPIO)/SetDir(OUT)/SetOutputVal(低)` | 独立 GPS 固件仅此用途；不链接环境驱动 |
| GPIO13 | E53-ST1 GPS_EN | 同上（GPIO_13_GPIO，输出低） | 独立 GPS 固件仅此用途 |
| GPIO7 / GPIO8 | UART2 RXD / TXD | 步骤 A `gps_uart_init()` 使用 `S_MGPIO7/S_MGPIO8`；SDK pinmux 同时触及 GPIO6（UART2 RTS 复用） | 独立 GPS 固件，不与环境板共用 |
| GPIO11 | E53-ST1 蜂鸣器 PWM3 / 环境板电机 | 未初始化、未设置功能、未输出 PWM；仅注释/启动日志说明 untouched | **无冲突**：无 `E53ST1Init`/`BeepStatusSet`/`IoTPwmInit/Start` 调用 |
| I2C1 GPIO15/16、灯 GPIO9、按键 GPIO3、环境业务/网络 | 环境监测功能 | GPS `BUILD.gn` 不编入环境驱动/业务/网络；`firmware/SmartPet/` 未修改 | 无冲突，双固件隔离 |

产物字符串静态检查（非硬件测试）：

| 检查字符串 | 出现次数 | 结论 |
|---|---:|---|
| `[GPS] init OK` / `SpGpsTask` / `SpNetworkTask` | 各 1 | 包含 GPS 与网络任务 |
| `[GPS-NET] TX hello` / `TX heartbeat` / `TX gps` | 各 1 | 包含三类出站消息路径 |
| `[GPS-NET] waiting for reliable GPS UTC` | 1 | 包含无可靠 UTC 时推迟上报路径 |
| `[GPS-NET] reliable GPS UTC available` | 1 | 包含 UTC 可用后继续上报路径 |
| `[GPS-NET] stable session ended` / `(unstable)` | 各 1 | 包含稳定/不稳定会话退避分支 |
| `gps_tracker` / `smartpet/1.0` | 各 1 | 包含 GPS 角色/协议版本 |
| `1970-01-01T00:00:00.000Z` | 0 | 已移除 uptime 伪 UTC 回退字符串 |
| `SmartPetHwCheckEntry` / `[SENSOR] hardware init OK` / `E53ST1Init` / `BeepStatusSet` | 各 0 | 未混入环境固件或原 E53-ST1 驱动 |

## 5. 构建结果与产物

### 5.1 构建环境与过程

- SDK：VM `192.168.88.132` 上 `/home/bearpi/bearpi-hm_nano_2`；产品 `bearpi_hm_nano_2`；编译器 `riscv32-linux-musl-gcc 7.3.0`。
- 将 `firmware/SmartPetGps/` 的 `BUILD.gn`、`include/`、`src/`、`services/`、`drivers/`、`network/` 复制到 SDK 应用目录 `.../app/SmartPetGps/`；未复制测试目录和真实配置（real config absent）。
- 构建前备份 SDK `app/BUILD.gn` 与旧环境产物/静态库；临时将激活特征由 `SmartPet:smartpet_hw_check` 切换为 `SmartPetGps:smartpet_gps`，将旧 `libsmartpet_hw_check.a`（`out/.../libs` 与 SDK `interim_binary` 2 份）临时移出链接目录防止混链。
- 执行命令：`hb build --product-name bearpi_hm_nano_2`。
- 构建成功后：拷贝产物和日志到本地；恢复 SDK `app/BUILD.gn` 原内容（仍激活 `SmartPet:smartpet_hw_check`）、恢复旧环境静态库及原 `out` 旧 fwpkg/load_only；移除本次新生成的 `libsmartpet_gps.a` 链接目录副本；未修改 SDK 原环境源码。

### 5.2 最终构建结果（实际 PASS）

- **BUILD_EXIT=0**
- 9 个 GPS 源文件全部编译/归档：`src/smartpet_gps_main.c`、`services/gps_service.c`、`network/gps_network_service.c`、`network/gps_protocol.c`、`network/smartpet_wifi.c`、`network/smartpet_tcp.c`、`drivers/gps_uart.c`、`drivers/gps_nmea.c`、`drivers/gps_fix_state.c`。
- 日志关键行：`bearpi_hm_nano_2 build success`，`Cost Time: 0:00:52`；`gps_network_service.o` 与 `gps_protocol.o` 重新编译并链接入 `libsmartpet_gps.a`。
- 构建日志：`build/firmware/gps_stepB_fix_build.log`（18,793 字节，140 行）；编译错误 0、编译警告 0；仅 OHOS 环境提示（`ccache disabled` 等）。
- **本轮修复后完整固件产物**：`build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg`
  - 大小：**1,524,268 字节**
  - SHA256：**`02C6C3876944B37559A666D94433E9FFA00DF1C04D70C053AA45921A7452323D`**
  - 校验文件：`build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg.sha256`
  - 未烧录、未在硬件上启动。
- 历史产物保留：`smartpet_gps_stepB_network_all.fwpkg`（1,522,540 字节，上一版网络固件）、`smartpet_gps_stepB_all.fwpkg`（1,493,612 字节，更早无网络版）。

## 6. 测试与 PASS/FAIL/BLOCKED/NOT RUN 状态

### 6.1 步骤 A 回归测试（实际 PASS）

在工程根目录执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\test_gps_stepA.ps1
```

实际结果：`compile_exit=0`、`run_exit=0`、`RESULT PASS`、`SUMMARY checks=1304 failures=0`；19 组全部 PASS，日志 `build/gps_stepA/gps_stepA_test.log`。

### 6.2 临时宿主机协议检查（实际 PASS，未向仓库新增测试文件）

使用 SDK `third_party/cJSON` 的 `cJSON.c/.h` 在临时目录与 `gps_protocol.c` 联合编译（MinGW `-std=c99 -Wall -Wextra -Werror`），临时测试 35 项检查全部 PASS：

- RMC UTC 解析/格式化：`271226 123519.5` → `2026-12-27T12:35:19.500Z`；`290224 000000` → `2024-02-29T00:00:00.000Z`；
- 非法日期/时间/空字段被拒绝：`300226`、`246000`、空日期/空时间、非数字日期均返回失败；
- hello 构帧包含 `smartpet/1.0`、`role:"gps_tracker"`、`capabilities:["heartbeat","gps"]`、真实 UTC `timestamp`、默认占位 state/feeder；
- heartbeat 含 `uptime_ms:12345`（明确的开机毫秒字段）与真实 UTC `timestamp`；
- gps 有效构帧含 `valid:true,status:"fixed",latitude,longitude`；无效 `searching` 构帧不含 `latitude`/`longitude`；`valid=false,status:"fixed"` 或 `valid=true,status:"searching"` 被拒绝。

### 6.3 状态区分表

| 验证项 | 状态 | 实际依据/说明 |
|---|---|---|
| GPS 独立固件（含网络/协议/UTC 修复/退避修复）完整构建、链接、fwpkg 打包 | **PASS** | `hb build --product-name bearpi_hm_nano_2` 退出码 0、`build success`、0 编译错误/警告；产物 1,524,268 字节、SHA256 已记录 |
| 步骤 A 全部 19 组宿主机回归测试 | **PASS** | 19 组、1304 项检查，0 失败 |
| 临时宿主机 GPS 协议/UTC 检查 | **PASS** | 35 项检查，0 失败；验证真实 UTC 转换、非法时间拒绝、hello/heartbeat/gps 构帧与无效坐标省略 |
| 产物内容静态检查 | **PASS** | 含 GPS/GPS-NET 路径、三大发送消息、UTC 等待/稳定退避分支；`1970-01-01T00:00:00.000Z` 出现 0；环境固件与 E53-ST1 禁词出现 0 |
| GPIO/配置静态检查 | **PASS** | 仅 GPIO10/13 + UART2；无 GPIO11/PWM/E53-ST1；无真实配置/密码文件；日志不输出密码/SSID |
| 真实 Wi-Fi/DHCP、TCP 连接 Qt、hello/heartbeat/gps 实网收发、RMC UTC 实机解析、断线重连退避实测 | **BLOCKED** | 禁止连接真实硬件/烧录/操作 COM6；构建使用空 SSID 示例，未配置真实网络；不能把构建/临时协议检查当实网通过 |
| 真实 UART2 RX 回调、L80-R 实际 NMEA、GPIO7/8/10/13 连通性、实机定位状态转换 | **BLOCKED** | 需真实 GPS/硬件与烧录权限，本轮禁止 |
| SpGpsTask/SpNetworkTask 运行隔离、互斥快照并发压力、长期运行稳定性 | **BLOCKED** | 代码层面已隔离任务并采用有界发送/超时/短互斥快照，但无硬件运行验证 |
| 与当前 Qt 客户端的端到端协议联调 | **NOT RUN** | 步骤 C 未扩展 Qt/公共协议 `gps` 消息与 `gps_tracker` 角色；本轮只按草案实现出站构帧，未修改 Qt/协议 |
| 网络命令接收/ACK、遥测、GPS 模拟器、地图页面 | **NOT RUN** | 不属于本轮修复范围，未实现 |
| 环境监测固件回归构建/运行 | **NOT RUN** | 未修改 `firmware/SmartPet/`；与 GPS 独立固件范围无关 |
| 最终 FAIL | 无 | 本轮构建、步骤 A 回归、临时协议检查均通过 |

## 7. 遗留问题

1. **实网/硬件未验证（BLOCKED）**：真实 AP 关联/DHCP、TCP 连接 Qt、实际 JSON 收发、RMC UTC 实机输出、断线重连退避时序、UART2/L80-R/GPIO 均需烧录与硬件，本轮未执行。
2. **无可靠 UTC 前不发起 TCP 上报**：这是为满足协议 `timestamp` 必须为合法带时区 ISO-8601 且不得伪造日期的保守处理；若设备室内一直无有效 RMC A，网络任务会保持等待并打印一次提示，`searching`/`unavailable` 消息不会发送到 Qt，直到首个合法 RMC A 提供 UTC。若产品要求未定位时也上报，需要另行设计/授权可信时间来源（如启用并验证 SNTP/RTC）或修改协议支持缺失时间，不得在本步骤伪造。
3. **UTC 来源依赖 GPS RMC A**：使用 RMC 日期/时间的 2 位年份按 2000~2099 解释；解析严格拒绝空/非法日历和时间；RMC 时间精度来自 `hhmmss[.sss]`，之后以单调时钟推进，长时间无新 RMC 时可能有晶振漂移；未与真实 UTC 服务器比对。
4. **步骤 C 协议/Qt 端未扩展（NOT RUN）**：当前 Qt 客户端/公共协议尚未加入 `gps` 消息与 `gps_tracker` 角色；GPS 固件按阶段一草案发送，当前端到端可能被拒绝/无法展示。
5. **配置默认空 SSID**：本地真实配置未创建/未入库，构建使用空 SSID 示例；部署需本地创建 `smartpet_gps_config.h`（不入库、不输出凭据）。
6. **任务隔离/优先级需实测**：`SpGpsTask` 优先级 22、`SpNetworkTask` 23，网络连接阻塞仅发生在网络任务，使用有界发送/超时/短互斥快照；未在真实 RTOS/硬件上测量连接阻塞对 GPS 解析延迟的影响。
7. **断线检测边界与退避需实测**：未启用 TCP keepalive；完全静默半开连接依赖下一次 heartbeat 发送失败/网络栈超时；稳定会话阈值默认 30s 为可配置经验值，需实网确认；测试未覆盖实际网络抖动下的退避曲线。
8. **无命令 RX/ACK**：服务端意外数据只丢弃以检测连接状态，不解析命令、不回 ACK；如后续需要按步骤 C/后续设计另行实现。
9. **GPIO10/13 时序未硬件验证**：仍按 SDK 参考输出低电平，未实机确认 E53-ST1 上电/复位时序。

## 8. Git 状态（确认没有提交或推送）

- 分支：`main`
- HEAD：`c958186d90b5974eeca4a78cee9937d06c7a78ba`（与本轮开始前一致）
- 未执行 `git commit`、`git push`、`git reset`、`git checkout`、`git clean` 或暂存操作；`git diff --cached --name-only` 为空。
- 原有已跟踪修改/删除保持不变（13 项，包括用户删除的 `README.md`，未恢复）。
- 未跟踪源码仍位于 `firmware/SmartPetGps/`、`docs/reports/` 等既有未跟踪目录；本轮更新 `network/gps_network_service.c`、`network/gps_protocol.c`、`include/gps_protocol.h`、`include/smartpet_gps_config.example.h`、`docs/reports/gps-stage2-stepB-review.md`。
- 未修改 `firmware/SmartPet/`、`docs/reports/gps-stage0-source-audit.md`、`docs/reports/gps-stage1-implementation-plan.md`、`docs/reports/gps-stage2-stepA-review.md`。
- `build/firmware/`、`build/gps_stepA/` 产物和日志在 `.gitignore` 忽略的 `build/` 下。
- 按用户“不要提交或推送 Git”的限制，本报告未上传 GitHub。

## 9. 未完成项目及原因

| 未完成项目 | 原因/边界 |
|---|---|
| 烧录、COM6 串口观察、真实 Wi-Fi/TCP/Qt 服务器联调、真实 L80-R/GPIO 验证 | 用户禁止烧录、操作 COM6、连接真实硬件 |
| 配置真实 Wi-Fi 凭据并实网验证 | 无真实凭据/硬件授权；不写真实密码、不入库、不输出日志；构建使用空 SSID 示例 |
| 步骤 C Qt/公共协议 `gps` 消息与 `gps_tracker` 角色扩展 | 用户明确不修改 Qt/公共协议、不实现步骤 C |
| 未定位且无 UTC 时的上报及可信 SNTP/RTC 方案 | 当前无可靠网络时间源；协议要求合法 ISO UTC 且不得伪造，故推迟 TCP 上报；如需改变需另行设计授权 |
| 网络命令处理/ACK、GPS 模拟器、地图页面 | 不属于本轮修复范围 |
| 目标 RTOS 下任务隔离/快照并发压力、长期稳定性 | 依赖烧录/硬件运行，本轮未执行 |
| 环境监测固件回归构建/运行 | 不修改 `firmware/SmartPet/`；与 GPS 独立固件范围无关 |
| 报告上传 GitHub | 用户明确要求本轮不提交或推送 Git |

## 10. 对原 SmartPet 环境监测固件的影响说明

1. **本地源码零改动**：本轮未修改 `firmware/SmartPet/` 任何文件，未修改 Qt/公共协议/数据库/地图；原 E53_IA1、SHT30、BH1750、GPIO9 灯、GPIO11 电机、GPIO3 按键、AUTO/MANUAL、Wi-Fi/TCP 与 `smartpet/1.0` 环境路径均未触碰。
2. **独立网络代码**：`smartpet_wifi.c/.h`、`smartpet_tcp.c/.h` 为独立副本，原文件内容一致且未改；GPS 专用 `gps_network_service.c`、`gps_protocol.c` 仅属于 GPS 应用。
3. **硬件隔离**：独立 GPS 固件仅初始化 GPIO10/13 + UART2，不初始化 GPIO11/蜂鸣器 PWM，不调用 `E53ST1Init()`/`BeepStatusSet()`，不链接环境驱动。
4. **SDK 构建隔离**：构建时临时切换 `app/BUILD.gn` 激活项并临时移走旧环境静态库，构建后恢复 `app/BUILD.gn`、旧库、旧 `out` 产物并移除新 GPS 链接库副本；未修改 SDK 原环境源码。新产物字符串检查未包含环境固件符号。
5. **后续边界**：步骤 C/后续网络扩展只能通过 `gps_service_get_snapshot()` 读取快照；不得将 GPS 逻辑并入环境固件任务；修改 `firmware/SmartPet/`、GPIO11、公共协议或 Qt 须另行授权。
