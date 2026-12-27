# GPS 扩展阶段 0 只读源码审计报告

- 审计日期：2026-12-27
- 工程路径：`E:\yuwans QT\SmartPetSystem`
- BearPi SDK 路径（VM，Ubuntu `192.168.88.132`）：`/home/bearpi/bearpi-hm_nano_2`
- 依据：《SmartPetSystem_GPS功能扩展工程任务书.md》《GPS 宠物实时定位功能说明.md》
- 阶段边界：**只读源码审计**。未修改源码/配置/数据库，未执行构建、烧录、设备控制、数据库迁移或写入，未执行 Git add/commit/push/分支切换。
- 说明：本文结论基于当前工作区源码（包含已有未提交修改）与 VM 上真实 SDK 文件；不将任务书中的示例字段或旧型号 API 当作事实。

---

## 1. 仓库路径、分支和工作区状态

### 1.1 Git 信息

- 仓库根目录：`E:/yuwans QT/SmartPetSystem`
- 当前分支：`main`
- HEAD：`c958186d90b5974eeca4a78cee9937d06c7a78ba`
- 工作区已有未提交修改（审计前即存在，本次未覆盖）：

```text
 M .gitignore
 D README.md
 M device_simulator/config/simulator.example.json
 M device_simulator/src/main.cpp
 M qt_client/src/app/app_context.h
 M qt_client/src/main.cpp
 M qt_client/src/services/device_service.cpp
 M qt_client/src/services/feeding_service.cpp
 M qt_client/src/services/feeding_service.h
 M qt_client/src/ui/feeding_page.cpp
 M qt_client/src/ui/main_window.cpp
 M scripts/run_client.ps1
 M scripts/run_simulator.ps1
?? docs/protocol.md
?? docs/reports/
?? firmware/
?? scripts/sync_bearpi_firmware.ps1
?? scripts/test_smartpet_business.ps1
?? scripts/test_smartpet_protocol.ps1
```

### 1.2 README 与已有报告

- 项目根目录 `E:\yuwans QT\SmartPetSystem\README.md` **不存在**。
- 按用户说明，根目录 `README.md` 是用户主动删除的；**不恢复、不重建、不将其列为待修复问题**。
- 已有阶段二报告位于 `docs/reports/stage2-*.md`；本报告为新增的 GPS 阶段 0 审计报告，未改动其他报告。

---

## 2. 实际检查的文件路径

### 2.1 本地工程（只读读取）

Qt / 公共协议 / 构建：

- `CMakeLists.txt`
- `qt_client/CMakeLists.txt`
- `device_simulator/CMakeLists.txt`
- `common/protocol.h`、`common/protocol.cpp`
- `common/protocol_codec.h`、`common/protocol_codec.cpp`
- `common/message_framer.h`、`common/message_framer.cpp`
- `common/time_utils.h`、`common/time_utils.cpp`
- `qt_client/src/main.cpp`
- `qt_client/src/app/app_context.h`、`qt_client/src/app/app_context.cpp`
- `qt_client/src/network/device_server.h`、`qt_client/src/network/device_server.cpp`
- `qt_client/src/network/command_manager.h`、`qt_client/src/network/command_manager.cpp`
- `qt_client/src/services/device_service.h`、`qt_client/src/services/device_service.cpp`
- `qt_client/src/services/environment_service.h`、`qt_client/src/services/environment_service.cpp`
- `qt_client/src/services/feeding_service.h`、`qt_client/src/services/feeding_service.cpp`
- `qt_client/src/domain/domain.h`、`qt_client/src/domain/domain.cpp`
- `qt_client/src/database/database.h`、`qt_client/src/database/database.cpp`
- `qt_client/src/database/environment_repository.h`、`qt_client/src/database/environment_repository.cpp`
- `qt_client/src/database/device_repository.h`、`qt_client/src/database/device_repository.cpp`
- `qt_client/src/ui/main_window.cpp`
- `qt_client/src/ui/environment_page.h`、`qt_client/src/ui/environment_page.cpp`
- `qt_client/src/ui/feeding_page.h`、`qt_client/src/ui/feeding_page.cpp`
- `qt_client/src/ui/device_page.cpp`
- `qt_client/src/widgets/trend_chart_widget.h`
- `qt_client/resources/resources.qrc`
- `tests/tst_database.cpp`、`tests/tst_integration.cpp`（相关引用）
- `docs/protocol.md`

固件（本地工程）：

- `firmware/SmartPet/BUILD.gn`
- `firmware/SmartPet/src/smartpet_hw_check.c`
- `firmware/SmartPet/services/device_service.c`
- `firmware/SmartPet/services/business_service.c`
- `firmware/SmartPet/services/network_service.c`
- `firmware/SmartPet/network/smartpet_protocol.h`、`firmware/SmartPet/network/smartpet_protocol.c`
- `firmware/SmartPet/network/smartpet_tcp.c`
- `firmware/SmartPet/network/smartpet_wifi.c`
- `firmware/SmartPet/drivers/i2c_bus.c`
- `firmware/SmartPet/drivers/sht30_driver.c`
- `firmware/SmartPet/drivers/bh1750_driver.c`
- `firmware/SmartPet/drivers/light_driver.c`
- `firmware/SmartPet/drivers/motor_driver.c`
- `firmware/SmartPet/drivers/button_driver.c`
- `firmware/SmartPet/include/smartpet_types.h`
- `firmware/SmartPet/include/smartpet_config.example.h`
- 对本地 `firmware/SmartPet/include/smartpet_config.h` 只读取了宏名（未在报告中记录凭据值）。

### 2.2 VM / SDK（只读 `ssh` 读取、查找、`diff`）

- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/include/E53_ST1.h`
- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/src/E53_ST1.c`
- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/e53_st1_example.c`
- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/BUILD.gn`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/include/E53_ST1.h`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/src/E53_ST1.c`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/iot_cloud_oc_sample.c`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/README.md`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/BUILD.gn`
- `device/board/bearpi/bearpi_hm_nano_2/app/BUILD.gn`
- `device/board/bearpi/bearpi_hm_nano_2/app/C2_e53_ia1_temp_humi_pls/src/E53_IA1.c`
- `device/board/bearpi/bearpi_hm_nano_2/iot_hardware_hals/include/iot_gpio_ex.h`
- `device/board/bearpi/bearpi_hm_nano_2/iot_hardware_hals/src/hal_iot_gpio_ex.c`
- `base/iothardware/peripheral/interfaces/inner_api/iot_uart.h`
- `device/soc/hisilicon/ws63v100/adapter/hals/iot_hardware/wifiiot_lite/hal_iot_uart.c`
- `device/soc/hisilicon/ws63v100/sdk/include/driver/uart.h`
- `device/soc/hisilicon/ws63v100/sdk/drivers/drivers/driver/uart/uart.c`
- `device/soc/hisilicon/ws63v100/sdk/drivers/chips/ws63/porting/uart/uart_porting.c`
- `device/soc/hisilicon/ws63v100/sdk/drivers/drivers/hal/uart/v151/hal_uart_v151.c`
- `device/soc/hisilicon/ws63v100/sdk/drivers/chips/ws63/include/platform_core.h`
- `device/soc/hisilicon/ws63v100/sdk/output/ws63/acore/ws63-liteos-app/mconfig.h`
- `device/soc/hisilicon/ws63v100/sdk/output/ws63/acore/ws63-liteos-app/cmake_command.txt` 及多个 `flags.make`（用于确认构建定义 `-DBOARD_ASIC`）
- `device/board/bearpi/bearpi_hm_nano_2/app/SmartPet/BUILD.gn`（确认当前 SDK 应用只启用 SmartPet；未构建）
- `device/board/bearpi/bearpi_hm_nano_2/app/B6_basic_uart/uart_example.c`（对照 UART API 使用方式）

---

## 3. Qt TCP 消息接收与分发链路

### 3.1 监听与连接管理

- `qt_client/src/network/device_server.h/.cpp`：`DeviceServer` 持有 `QTcpServer` 与 `QHash<quint64, Session *> m_sessions`；每个连接是一个 `Session`（含 `QTcpSocket *`、`MessageFramer framer`、`peer`）。
- `DeviceServer::listen`（`device_server.cpp:21-44`）解析监听地址并调用 `QTcpServer::listen`，成功后发出 `listeningChanged(true, endpoint)`。
- 启动监听的实际调用点是 `AppContext::initialize`（`qt_client/src/app/app_context.cpp:70-76`），通过 `m_deviceService->startListening(m_options.listenHost, m_options.listenPort, ...)` 触发。当前工作区默认值为 `AppOptions::listenHost = "192.168.43.4"`、`listenPort = 45678`（`qt_client/src/app/app_context.h:18-20`，属于既有未提交修改）。
- `DeviceServer::onNewConnection`（`device_server.cpp:79-92`）为新客户端分配自增 `connId`，连接 `readyRead` 到 `onReadyRead`、`disconnected` 到 `onDisconnected`，并发出 `connectionOpened`。
- `DeviceServer::onDisconnected`（`device_server.cpp:117-128`）与 `closeConnection`（`:130-142`）清理会话并发出 `connectionClosed`；`DeviceService::handleHello` 对同一 `device_id` 新建连接时会关闭旧会话（`device_service.cpp:333-340`）。

### 3.2 LF 分帧与 JSON 解码

- `common/message_framer.h/.cpp`：`MessageFramer::append`（`message_framer.cpp:6-34`）按 `\n` 切帧，裁剪每行首尾空白，忽略空行，支持粘包/拆包；单帧上限 `MaxFrameBytes = 64 * 1024`（`message_framer.h:18`；`common/protocol.h:10` 同值），未结束缓冲区超过上限会丢弃并产生 `FRAME_ERROR`。
- `DeviceServer::onReadyRead`（`device_server.cpp:94-115`）：对每个完整帧调用 `decodeFrame(frame, true)`；失败发 `frameRejected`（`FRAME_ERROR` 或解码错误），成功发 `messageReceived(connId, peer, decoded.root, frame)`。
- `common/protocol_codec.cpp`：
  - `decodeFrame`（`:32-49`）使用 `QJsonDocument::fromJson`，要求顶层为对象。
  - `decodeObject`（`:55-127`）校验 `protocol == "smartpet/1.0"`、`device_id` 非空且 ≤128、`msg_type` 非空、`timestamp` 为可解析的带时区 ISO-8601 字符串、`payload` 为对象。
  - 对设备→Qt 消息，`allowedTypes` 目前严格限定为：`hello`、`heartbeat`、`telemetry`、`ack`、`status`、`event`（`protocol_codec.cpp:74-79`）。
  - `seq` 必须是正整数（`:80-83`），`source` 必须是 `simulation` 或 `hardware`（`:85-87`）。
  - 各类型 payload 在 `decodeObject` 中先行做语义校验（`hello`、`telemetry`、`ack`、`status`、`event` 均在 `:89-126` 分支）。
  - `encodeJsonLine`（`:129-133`）使用紧凑 JSON 并在末尾追加 `\n`。
- 协议时间说明：现有固件无 RTC/NTP，`timestamp` 由开机 uptime 生成（`docs/protocol.md:29-31`；固件 `sp_protocol_format_timestamp` 位于 `firmware/SmartPet/network/smartpet_protocol.c:127-186`）。任务书中 GPS 逻辑示例的整数 `timestamp` 不符合现有信封要求；实现时应沿用现有 ISO-8601 `timestamp`，并由 Qt 使用接收时间 `received_at` 作为历史/轨迹时间依据。

### 3.3 消息分发与在线状态

`qt_client/src/services/device_service.cpp`：

- `DeviceService::onMessageReceived`（`:186-319`）先记录 RX 日志，再根据 `m_connToDevice` 取得 `deviceId`：
  - 未握手连接：只有 `hello` 走 `handleHello`，其他类型记录“连接尚未完成 hello 握手，忽略”。
  - 已握手连接：校验 `rootDeviceId == deviceId`；校验 `seq > m_lastSeq[connId]`，否则记录重复/乱序并忽略（`:229-243`）；重复 `hello` 被忽略。
  - `heartbeat`（`:246-267`）：更新 `m_lastHeartbeatReceived`、`s.lastHeartbeatAt`、清除错误，并恢复/保持 `online=true`。
  - `telemetry`（`:269-288`）：调用 `validateTelemetryPayload`，有效后记录 `lastTelemetryAt` 并发出 `telemetryAccepted(deviceId, data, deviceTimestamp, source, receivedAt)`；无效记录错误并发出 `telemetryRejected`。
  - `status`（`:290-301`）：`validateStatusPayload` 后调用 `applySnapshot`。
  - `ack`（`:303-306`）：发出 `ackReceived(deviceId, requestId, payload, source)`。
  - `event`（`:308-317`）：`sensor_anomaly` 发 `sensorAnomalyReported`，其他事件写日志。
- `DeviceService::handleHello`（`:320-393`）：校验 `validateHelloPayload`、`DeviceSnapshot::fromJson`、设备 ID 长度，登记 `m_connToDevice`/`m_deviceToConn`、设置 `source`/在线状态并持久化；当前主设备选择逻辑位于 `:381-390`（见第 4 节风险）。
- `DeviceService::checkHeartbeats`（`:395-416`）：超过心跳超时（默认 `DefaultHeartbeatTimeoutMs = 6000`，`common/protocol.h:12`）标记 `online=false`、`lastError="心跳超时..."`，TCP 会话暂保留。
- `DeviceService::onConnectionClosed`（`:143-169`）：清理连接映射，`transportConnected=false`、`online=false`，发出 `deviceTransportLost`、`deviceWentOffline`、`deviceStateChanged`。
- `DeviceService::onConnectionOpened` / `onFrameRejected`（`:136-141`、`:171-184`）：记录连接与拒绝帧日志。

### 3.4 GPS 消息应接入的位置（结论）

建议且需要的最小接入点如下（本阶段不实施）：

1. `common/protocol_codec.cpp` 的 `decodeObject`：
   - 在设备侧 `allowedTypes` 增加独立设备→Qt 类型（建议 `msg_type="gps"`，而不是另造 `type` 字段，以保持现有信封和 `decodeObject` 路径）；
   - 增加 `gps` 的 payload 校验分支，或调用新的 `validateGpsPayload`；
   - 保留现有 `hello/heartbeat/telemetry/ack/status/event` 校验逻辑不变。
2. `common/protocol.h/.cpp`：新增独立 `GpsData` 结构与 `validateGpsPayload`（有效坐标范围、有效标志、数值有限性、可选字段类型校验）；不要把坐标塞进 `TelemetryData`。
3. `qt_client/src/services/device_service.cpp` 的 `DeviceService::onMessageReceived`：在 `telemetry` 分支之前或旁边增加 `msgType == "gps"` 分支，发出独立信号（如 `gpsDataReceived` / `gpsStatusReported`）或交给新的 `GpsService` 处理；异常只记录 GPS 协议日志，不关闭整个连接、不影响其他设备。
4. 复用已有 `device_id`、`source`（`hardware`/`simulation`）、`seq`、`timestamp`、`device_id` 会话一致性检查和日志机制；GPS 消息不需要新增业务 ACK（当前协议仅对 `command` 要求 `ack`）。
5. **不要**把 GPS 报文按 `telemetry` 发送：现有 `validateTelemetryPayload` 只接受温度/湿度/光照，GPS 报文会被拒绝并触发 `telemetryRejected`/遥测异常告警（`protocol.cpp:223-251`、`device_service.cpp:269-288`）。

---

## 4. Qt 设备管理与状态模型

### 4.1 现有模型

- `qt_client/src/services/device_service.h:19-40` 的 `DeviceService::DeviceState` 包含：`deviceId`、`deviceName`、`role`、`transportConnected`、`online`、`mode`、`lightOn`、`motorOn`、`thresholds`、`hasFeeder`/`feederCapacityG`/`feederStockG`、`source`、`lastHeartbeatAt`、`lastTelemetryAt`、`lastError`、`updatedAt`、`clientAddress` 等。该结构以环境/控制设备为中心。
- `DeviceService` 使用 `QHash<QString, DeviceState> m_states` 管理多设备；设备连接映射按 `connId ↔ deviceId` 维护（`device_service.h:109-120`）。
- 设备角色校验在 `common/protocol.cpp:196-201` 的 `validateHelloPayload`：目前只接受 `all_in_one`、`environment_hub`、`feeder` 三种；未知角色直接拒绝握手。
- 角色显示映射在 `qt_client/src/domain/domain.cpp:14-23` 的 `deviceRoleDisplayName`。
- `hello` 状态解析在 `common/protocol.cpp:127-181` 的 `DeviceSnapshot::fromJson`，要求 `mode`、`light_on`、`motor_on`、完整 8 项 `thresholds`、`feeder{present,capacity_g,stock_g}`；GPS-only `hello` 必须发送兼容快照，或在阶段 1 明确扩展角色专属握手校验。
- 设备状态持久化在 `qt_client/src/database/device_repository.cpp:57-95`（`loadDeviceStates`），`device_repository.cpp:86` 计算：
  `hasFeeder = feederCapacityG > 0 || role != "environment_hub"`。

### 4.2 双硬件设备下的风险（重要）

当前工作区 `DeviceService::loadPersistedDevices`（`device_service.cpp:56-65`）选择“首个 `source == "hardware"` 的持久化设备”作为主设备；`handleHello`（`:381-390`）在 `s.role` 被保存后，若当前主设备非 hardware 则提升为 hardware。该逻辑此前用于“真实环境板 vs 模拟器”，但加入第二块真实 GPS 板后存在风险：

1. 若 GPS 板先于环境板建立会话或先成为唯一 hardware 持久化记录，GPS 设备可能被选为 `primaryDeviceId`，导致环境监测、环境调节、设备管理页面切换到 GPS 设备；
2. 新 GPS 角色若加入角色白名单，`device_repository.cpp:86` 的 `role != "environment_hub"` 会把 GPS 设备误判为有喂食器并影响顶部储粮/喂养页；
3. `DeviceSnapshot` 的严格字段要求可能导致 GPS 设备无法用最小 `hello` 握手。

**阶段 0 结论**：需要新增独立 GPS 设备角色/能力识别，修正设备能力判断（不要用 `role != environment_hub` 推断 `hasFeeder`），并将“环境主设备选择”和“GPS 设备选择”解耦；GPS 页面应按 GPS 设备 ID 或 GPS 服务状态取数，不能依赖 `primaryDeviceId` 作为 GPS 数据源。

---

## 5. SQLite 数据库扩展方式

### 5.1 当前数据库实现

- `qt_client/src/database/database.cpp:22-65` 的 `DatabaseManager::open`：使用 `QSQLITE`，设置 `PRAGMA foreign_keys = ON`、`busy_timeout = 5000`、`journal_mode = WAL`、`synchronous = NORMAL`。
- `DatabaseManager::initializeSchema`（`database.cpp:112-297`）在单一事务内执行一组 `CREATE TABLE IF NOT EXISTS` / `CREATE INDEX IF NOT EXISTS`，包含：
  - `pet_info`、`feeding_plan`、`feeding_record`、`feeder_state`、`environment_data`、`device_state`、`control_log`、`device_log`、`alarm_record`、`app_setting`、`schema_version`；
  - 现有索引如 `ix_env_received`、`ix_control_created`、`ix_device_log_created`、`ix_alarm_occurred`、`ux_feed_schedule`、`ux_feed_request`、`ux_alarm_active`。
- `schema_version` 仅做：
  - `CREATE TABLE IF NOT EXISTS schema_version (version INTEGER PRIMARY KEY)`（`database.cpp:277`）
  - `INSERT OR IGNORE INTO schema_version(version) VALUES (1)`（`:278`）
- **当前没有读取 `schema_version`、没有版本比较分支、没有 `ALTER TABLE`/迁移执行器**。现有测试 `tests/tst_database.cpp` 会重复调用 `initializeSchema`，依赖 `IF NOT EXISTS` 幂等性；本次未执行测试。
- 应用启动在 `AppContext::initialize`（`app_context.cpp:49-75`）先 `open` 再 `initializeSchema`，失败则启动失败；当前没有独立数据库迁移步骤。

### 5.2 环境数据/设备数据访问方式

- 环境表 `environment_data`（`database.cpp:185-197`）：字段 `id, device_id, temperature_c, humidity_pct, light_lux, device_timestamp, received_at, data_source`，带 `data_source CHECK(simulation/hardware)` 与 `ix_env_received`。
- `EnvironmentRepository::addSample`（`environment_repository.cpp:13-31`）：参数化插入环境样本。
- `EnvironmentRepository::queryRange`（`:33-72`）：按可选 `fromUtc/toUtc` 过滤，`ORDER BY received_at DESC, id DESC LIMIT ?`；当前 SQL **没有 `device_id` 过滤参数**，查询可能混合多个设备（由现有 UI 数据来源列区分）。
- 设备状态访问：`DeviceRepository::saveDeviceState`/`loadDeviceStates`（`device_repository.cpp:18-95`），状态按 `device_id` 主键 `INSERT OR REPLACE`，加载时强制 `transportConnected=0/online=0`，不把持久化状态当作在线证据。

### 5.3 GPS 历史位置表与向前兼容方案（仅设计，不执行）

建议新增独立表（例如 `gps_location`），不复用 `environment_data`，也不修改现有表列：

- `id INTEGER PRIMARY KEY AUTOINCREMENT`
- `device_id TEXT NOT NULL`
- `latitude REAL NOT NULL`（范围 `[-90, 90]`，可在应用层/数据库 CHECK 双重校验）
- `longitude REAL NOT NULL`（范围 `[-180, 180]`）
- `altitude_m REAL`（可空；仅硬件真实提供时写入）
- `satellites INTEGER`（可空；仅硬件真实提供时写入，非负）
- `source TEXT NOT NULL CHECK(source IN ('simulation','hardware'))`
- `device_timestamp TEXT`（可空；设备 uptime 时间或未来可信时间戳，保留但不作为历史排序依据）
- `received_at TEXT NOT NULL`（Qt 接收时间，历史排序与轨迹使用）
- 索引：`ix_gps_received ON gps_location(received_at)`，可选 `ix_gps_device_received ON gps_location(device_id, received_at)`。

迁移要求：

1. 保留现有 10 张业务表、数据和索引，**不执行 DROP/重建/覆盖**；
2. 在 `initializeSchema` 的事务中做“版本读取 → 条件迁移 → 更新版本”的向前兼容迁移，而不是只依赖 `CREATE TABLE IF NOT EXISTS`；
3. 建议把 schema 版本从 `1` 推进到 `2`：先读取 `schema_version` 当前最大版本；若 `< 2`，执行 `CREATE TABLE IF NOT EXISTS gps_location ...` 与索引，再记录版本 2；旧库升级后必须验证原 `environment_data`、`feeding_record`、`device_state` 等数据行数/内容不变；
4. 仅在 GPS payload 通过有效性与范围校验后写入有效轨迹；无效定位只写设备日志/GPS 状态，不生成有效位置表行；若需要保存无效状态历史，应使用独立状态日志/表，不能混入有效轨迹；
5. 轨迹查询按 `received_at ASC`（或 `DESC` + 前端反转）并限制条数；列表/轨迹查询按设备 ID 过滤，避免多处 GPS 设备混在同一轨迹；
6. 当前 `schema_version` 已有行值 `1`；实现阶段 1 应先明确其语义（历史版本行还是当前版本行），并补充旧库升级测试；不得在阶段 0 实际迁移或写入数据库。

---

## 6. Qt 页面扩展位置

### 6.1 主窗口/导航/页面组织

- `qt_client/src/ui/main_window.cpp:54-62` 创建侧边导航 `m_nav`，当前 6 项顺序：
  1. 宠物档案
  2. 环境监测
  3. 环境调节
  4. 智能喂养
  5. 设备管理
  6. 报警记录
- `main_window.cpp:95-106` 按相同顺序向 `QStackedWidget m_stack` 添加页面；`m_nav->currentRowChanged` 连接 `m_stack->setCurrentIndex`（`:115`）。
- `qt_client/src/main.cpp:34,37` 的 `--page` 说明和 `qBound(0, startPage, 5)` 也硬编码了当前 0~5 共 6 页。
- **建议位置**：在“环境监测”之后、“环境调节”之前或“设备管理”之前新增独立“宠物定位”页；至少同步修改 `m_nav` 项、`m_stack` 添加顺序、`m_nav->setCurrentRow` 的 `qBound` 上限、`main.cpp` 的 `--page` 说明/边界以及任何 `startPage` 映射；不要把 GPS 坐标塞入 `EnvironmentPage` 的环境数据模型。
- 页面风格可复用：`EnvironmentPage`（`environment_page.cpp`）的实时卡片 + 状态行 + 时间范围查询 + `RecordTableModel` 历史表，以及 `TrendChartWidget` 的 `QWidget + QPainter` 自绘风格（`widgets/trend_chart_widget.h`）。

### 6.2 现有页面可复用能力

- `EnvironmentPage` 使用 `ValueCard` 显示温度/湿度/光照，`Refresh` 定时器 500ms，历史 query 通过 `EnvironmentService::queryHistory`（`environment_page.cpp:240-293`），并显示“设备在线/数据过期/来源/最近更新”状态（`:170-218`）。GPS 页可复用同样的状态标签和表格式布局，但数据源改为 GPS 服务。
- `RecordTableModel` 支持表格列定义；`TrendChartWidget` 仅支持 `(timestampMs, value)` 时间序列，不是经纬度地图。
- `main_window.cpp:118-123` 的顶栏更新依赖 `deviceStateChanged`/`primaryDeviceChanged`/`EnvironmentService`/`FeedingService` 信号；新增 GPS 页应连接自己的 `GpsService` 信号及 `DeviceService::deviceStateChanged` 来更新在线/离线状态。

### 6.3 地图能力检查

- `CMakeLists.txt` 只查找 `Qt5 Core Gui Widgets Network Sql Test`；`qt_client/CMakeLists.txt` 仅链接 `Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Network Qt5::Sql`，**没有 Qt WebEngine、QtLocation、QtPositioning、QtCharts 或第三方地图库**。
- `qt_client/resources/resources.qrc` 仅包含 `style.qss`，无地图瓦片/JS 地图资源。
- 对本地源码的全文检索未发现 `QWebEngine`、`QGeo`、`QMap`、`Leaflet`、`OpenStreetMap`、地图组件或 GPS 相关实现（仅旧文档中偶然出现无关字样）。
- **结论：没有可复用地图组件/在线地图依赖。**
- **轻量实现建议（不引入新依赖）**：
  - 第一版采用 `QWidget + QPainter` 自绘“轨迹/当前位置示意图”：按经纬度范围归一化绘制最近有效点与折线轨迹（对单点/相同坐标退化情况做居中处理），配合坐标数值、状态、来源、时间和历史表格；
  - 提供“在外部地图中打开”按钮，用 `QDesktopServices::openUrl` 打开 OpenStreetMap 坐标链接（经纬度拼入 URL）；在线地图底图不可用时仍可查看坐标和本地历史；
  - 不在 Qt 内嵌 Qt WebEngine 或付费地图 SDK；如后续确需嵌入式在线地图，必须单独提出依赖/体积/联网/构建影响并等待用户批准。

---

## 7. SDK 中 E53-ST1/L80-R 驱动情况

### 7.1 SDK 中确实存在的文件

在 VM `/home/bearpi/bearpi-hm_nano_2` 上找到并读取：

- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/include/E53_ST1.h`（55 行）
- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/src/E53_ST1.c`（246 行）
- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/e53_st1_example.c`（61 行）
- `device/board/bearpi/bearpi_hm_nano_2/app/C6_e53_st1_gps/BUILD.gn`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/include/E53_ST1.h`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/src/E53_ST1.c`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/iot_cloud_oc_sample.c`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/BUILD.gn`
- `device/board/bearpi/bearpi_hm_nano_2/app/D11_iot_cloud_oc_gps/README.md`

核对结果：

- C6 与 D11 的 `E53_ST1.h` **完全相同**；
- 两个 `E53_ST1.c` 仅有 1 行注释差异（`IoTPwmInit(PWM_PORT_PWM3)` 注释写 `PWM3`/`PWM2`），代码逻辑一致；
- C6 `BUILD.gn` 的 `e53_st1_example` 包含 `e53_st1_example.c` + `src/E53_ST1.c`，include 路径包含 BearPi Nano 2 的 `iot_hardware_hals/include`（`C6.../BUILD.gn:15-25`）；
- SDK 的 `device/board/bearpi/bearpi_hm_nano_2/app/BUILD.gn` 当前应用 `features` 只启用 `SmartPet:smartpet_hw_check`，C6/D11 示例处于注释状态；本次未构建；
- SDK 中存在 C6/D11 示例，说明当前 SDK **包含适用于当前 BearPi-HM Nano 2 板级应用的 E53-ST1/L80-R 参考源码**，但其是否可直接用于 SmartPet 还需看下面的限制。

### 7.2 头文件与真实 API

`.../C6_e53_st1_gps/include/E53_ST1.h`（D11 同）：

```c
#define L80R_DATA_LEN 500

typedef struct {
    uint32_t latitude_bd;
    uint8_t nshemi_bd;
    uint32_t longitude_bd;
    uint8_t ewhemi_bd;
} gps_msg;

typedef struct {
    float Longitude;
    float Latitude;
} E53ST1Data;

void E53ST1Init(void);
void E53ST1ReadData(E53ST1Data *ReadData);
void BeepStatusSet(E53ST1Status status);
```

- `E53ST1Data` **实际只有 `Longitude`、`Latitude` 两个 `float`**；没有 `valid`、`altitude_m`、`satellites`、`timestamp` 字段。
- 头文件未包含 `<stdint.h>`，仅依赖包含顺序提供 `uint32_t/uint8_t`（C 头文件自包含性不足；阶段 2 若复用应显式补齐包含）。
- `E53ST1Init`/`E53ST1ReadData`/`BeepStatusSet` 返回类型均为 `void`，**没有成功/失败返回值**。

### 7.3 初始化和读取实现

`.../C6_e53_st1_gps/src/E53_ST1.c`：

- 宏定义（`:31-40`）：
  - `E53_ST1_BEEP_GPIO 11`
  - `E53_ST1_GPS_RST_GPIO 10`
  - `E53_ST1_GPS_EN_GPIO 13`
  - `PWM_PORT_PWM3 3`、`PWM_DUTY 50`、`PWM_FREQ 4000`
  - `WIFI_IOT_UART_IDX 2`
- `GPSInit()`（`:51-82`）：
  - 构造 `IotUartAttribute`：`baudRate=9600`、`dataBits=8`、`stopBits=1`、`parity=0`；
  - 调用 `IoTUartInit(WIFI_IOT_UART_IDX, &uart_attr)`，仅在不等于 `IOT_SUCCESS` 时 `printf` 后 `return`，失败不会反馈给调用者；
  - `IoTGpioInit(10)`、`IoTGpioSetFunc(10, IOT_GPIO_FUNC_GPIO_10_GPIO)`、输出方向、输出 0；
  - `IoTGpioInit(13)`、`IoTGpioSetFunc(13, IOT_GPIO_FUNC_GPIO_13_GPIO)`、输出方向、输出 0；
  - 没有 GPS 复位/使能时序延时、重试、错误返回。
- `E53ST1Init()`（`:90-98`）：
  - 初始化 GPIO11 并设为 `IOT_GPIO_FUNC_GPIO_11_PWM3_OUT`，`IoTPwmInit(3)`；
  - 然后调用 `GPSInit()`；**GPIO11 同时是该驱动蜂鸣器 PWM 引脚**；
  - 无返回值、无重复初始化保护。
- `E53ST1ReadData()`（`:219-227`）：
  - 调用 `IoTUartRead(WIFI_IOT_UART_IDX, gps_uart, L80R_DATA_LEN)`（实参 UART2、500 字节；**忽略返回值**）；
  - 直接 `printf("%s", gps_uart)`（未保证空字符结尾/长度边界）；
  - 调用 `NMEA_BDS_GPRMC_Analysis(&gpsmsg, (uint8_t *)gps_uart)`；
  - `ReadData->Longitude=(float)((float)gpsmsg.longitude_bd/100000);`
  - `ReadData->Latitude=(float)((float)gpsmsg.latitude_bd/100000);`
  - 未重置 `gpsmsg`，无有效定位标志/错误码/新数据标志。
- `BeepStatusSet()`（`:237-246`）：按 `CTL_ON`/`CTL_OFF` 启停 `IoTPwmStart/Stop(PWM_PORT_PWM3, ...)`。

C6 官方示例 `e53_st1_example.c`：

- 任务栈 `1024*8`，优先级 25，`E53ST1Init()` 后循环 `E53ST1ReadData(&data)`，打印 `(int)data.Longitude`/`(int)data.Latitude`（`e53_st1_example.c:23-41`）；用整数打印会丢失小数部分，仅作串口示例，不能直接作为正式解析/上报实现。
- D11 示例 `iot_cloud_oc_sample.c:268-291`：`E53ST1Init(); sleep(20);` 后循环 `E53ST1ReadData(&data)`，并用 `(data.Longitude != 0) & (data.Latitude != 0)` 判断是否上报；这是非零值判断且使用按位 `&`，**不满足任务书“不可仅凭非零判断有效定位”的要求**。

### 7.4 GPS 驱动可复用性结论

**可参考，但不可原样直接复用到现有 SmartPet 集成固件**：

可复用的部分：

- SDK 中确有 BearPi Nano 2 的 E53-ST1 参考源码；
- 9600 8N1 UART2、`E53ST1Init`/`E53ST1ReadData`/`E53ST1Data` 的命名与官方路径可用于阶段 1/2 设计参考；
- UART2/GPIO 复用由 SDK UART 驱动完成（见第 8 节），初始化路径提供了引脚/波特率参考。

必须修改/重新设计的部分：

1. 原始 `E53ST1ReadData` 调用 500 字节阻塞读取且忽略返回值，会阻塞任务（见第 10 节）；
2. 没有有效定位状态、校验和、定位质量、海拔、卫星数、时间戳；当前 `E53ST1Data` 不满足阶段 1/2 的数据需求；
3. 不处理南纬/西经符号（`nshemi_bd`/`ewhemi_bd` 被解析但未用于取负）；
4. 只匹配 `$GPRMC`，不匹配 `$GNRMC` 等可能的 talker ID，不校验 NMEA `A/V` 状态字段和校验和；
5. `printf("%s", gps_uart)`/无 NUL 保证、固定 500 字节读可能拆断多条 NMEA 语句并保留旧缓冲区尾部；
6. `E53ST1Init` 初始化 GPIO11 PWM3（蜂鸣器），与现有 E53_IA1 SmartPet 的 GPIO11 电机驱动直接冲突（见第 8 节）；
7. 无错误返回值，初始化失败无法被业务层可靠感知，不满足“独立报告不可用状态”的要求。

---

## 8. UART2、GPIO7/GPIO8 冲突检查结果

### 8.1 当前 SmartPet 环境固件的真实引脚/外设

根据本地 `firmware/SmartPet`：

| 功能 | 引脚/资源 | 源码依据 |
|---|---|---|
| I2C1 SDA/SCL | GPIO16 / GPIO15，I2C1，400kHz，功能值 2 | `drivers/i2c_bus.c:16-19, 24-50`，宏 `SP_I2C1_SDA=16`、`SP_I2C1_SCL=15`、`SP_I2C1_FUNC=2` |
| 补光灯 | GPIO9，输出，高有效 | `drivers/light_driver.c:13, 20-33`，宏 `SP_LIGHT_GPIO 9` |
| 电机 | GPIO11，输出，高有效 | `drivers/motor_driver.c:14, 22-34`，宏 `SP_MOTOR_GPIO 11` |
| 板载按键 | GPIO3，输入，上拉，低有效 | `drivers/button_driver.c:13, 39-54`，宏 `SP_BUTTON_GPIO 3` |
| UART | 未发现当前 SmartPet 固件初始化任何 UART | `firmware/SmartPet` 源码检索无 `IoTUartInit/IoTUartRead/IoTUartWrite/uapi_uart` 调用 |
| 任务入口 | `SensorTask`、`ButtonTask`、`sp_network_service_task` | `src/smartpet_hw_check.c:17-26, 60-160` |

SDK 原版 E53_IA1 示例（`C2_e53_ia1_temp_humi_pls/src/E53_IA1.c:29-37`）也使用 GPIO9 灯、GPIO11 电机、GPIO15/16 I2C1，与当前 SmartPet 一致。

### 8.2 SDK UART2/GPIO7/GPIO8 的真实实现

- `device/board/bearpi/bearpi_hm_nano_2/iot_hardware_hals/include/iot_gpio_ex.h:251-278`（`CHIP_WS63` 分支）：
  - `IOT_GPIO_FUNC_GPIO_7_UART2_RXD`（GPIO7 功能枚举值 2）
  - `IOT_GPIO_FUNC_GPIO_8_UART2_TXD = 2`（GPIO8 功能 2）
  - 同文件 `:231, 208` 另有 GPIO6 `UART2_RTS`、GPIO5 `UART2_CTS` 等复用枚举。
- `device/soc/hisilicon/ws63v100/adapter/hals/iot_hardware/wifiiot_lite/hal_iot_uart.c`：
  - `IoTUartInit`（`:42-94`）构造 `uart_pin_config_t` 时硬编码 `.tx_pin = S_MGPIO0`、`.rx_pin = S_MGPIO1`（`:50-55`），再调用 `uapi_uart_init((uart_bus_t)id, &pin_config, &attr, ...)`（`:89`）。
  - **但该 SDK 的 `uapi_uart_init` 并不使用传入 pins 选择端口物理引脚**：`uart.c:202-251` 的 `uart_claim_pins`（`:914-918`）忽略 pins 并调用 `uart_port_config_pinmux(bus)`；`hal_uart_v151.c:111-115` 的 `hal_uart_v151_init` 中 `unused(pins)`。
  - `uart_port_config_pinmux`（`uart_porting.c:139-163`）在 `BOARD_ASIC` 分支，对 `UART_BUS_2` 写 `GPIO_06_SEL`、`GPIO_07_SEL`、`GPIO_08_SEL` 为 `UART_2_MODE (2)`（`:126-130, 148-153`）。VM 现有 SDK 构建输出的 `cmake_command.txt`/`flags.make` 含 `-DBOARD_ASIC -DPRE_ASIC`，因此实际构建走该 ASIC 分支。
  - 结论：**SDK 源码实际将 UART2 映射到 GPIO7（RXD）/GPIO8（TXD），同时配置/触及 GPIO6（UART2 RTS 复用）；`hal_iot_uart.c` 中的 `S_MGPIO0/S_MGPIO1` 是被上层忽略的遗留/误导性赋值，不能据此认为使用 GPIO0/1，也不能据此省略 UART2 pinmux 核实。**
- SDK `mconfig.h`（`output/ws63/acore/ws63-liteos-app/mconfig.h:14-28`）：
  - `CONFIG_DEBUG_UART 0`、`CONFIG_LOG_UART 1`（日志 UART1，921600）、`CONFIG_AT_UART 0`、`CONFIG_WVT_UART 2`、`CONFIG_UART2_SUPPORT_WRITE_MUTEX 1`、`CONFIG_UART_SUPPORT_PORTING_IRQ 1`。
  - 当前 SmartPet 未使用 UART2；日志配置使用 UART1，不占用 UART2。
- C6 示例 `BUILD.gn` 和 `E53_ST1.c` 直接使用 `WIFI_IOT_UART_IDX=2` 与 `IoTUartRead`；官方示例和上述 pinmux 共同说明 UART2 是 GPS 通道。

### 8.3 冲突矩阵

| E53-ST1 资源 | 用途 | 当前 SmartPet 环境固件 | 冲突结论 |
|---|---|---|---|
| GPIO7 / GPIO8 | UART2 RXD / TXD（9600 8N1） | 未使用 GPIO7/8；当前无 UART 初始化 | **无冲突**（独立 GPS 板或环境板新增 UART2 均可用；UART2 pinmux 还会触及 GPIO6，当前亦未使用） |
| GPIO10 | E53-ST1 GPS RST | 未使用 | 无冲突 |
| GPIO13 | E53-ST1 GPS EN | 未使用 | 无冲突；注意 GPIO13 还有其他 UART2 RTS 复用枚举，但本驱动按 GPIO 输出使用 |
| GPIO11 | E53-ST1 蜂鸣器 PWM3（`E53ST1Init`） | **电机 GPIO11**（`motor_driver.c`） | **直接冲突**：同一板上同时调用 `E53ST1Init()` 与现有电机初始化会互相重配 GPIO11；若沿用 E53_IA1 固件并加 E53-ST1 驱动必须隔离（独立 GPS 板/独立固件，或禁止初始化蜂鸣器并复核 E53-ST1 电路） |
| UART2 / GPIO6/7/8 | GPS 串口 | 未使用 | 当前固件无冲突；但应在阶段 1 明确单一初始化路径，避免与已有外设/日志 UART1 混淆 |
| E53-ST1 扩展板物理接口 | 扩展板插座/排针/天线 | 由两块 BearPi 架构分别使用 E53_IA1 / E53-ST1 | **BLOCKED**：仅凭 SDK 源码可确认软件使用 UART2/GPIO7/8 和 GPIO10/11/13；E53-ST1 实物插座与板卡引脚连续性、方向、电源/电平及实际 L80-R 输出需在阶段 6 实物确认，源码审计无法替代 |

**硬件架构建议（符合《GPS 功能说明》两块板分工）**：
- 环境板（BearPi A + E53_IA1）保持现有 SmartPet 固件/引脚/任务不动；
- GPS 板（BearPi B + E53-ST1）使用独立 GPS 固件/构建变体或显式角色开关，不启动 E53_IA1 的电机/灯/I2C业务（除非明确不需要蜂鸣器并移除 GPIO11 PWM 初始化），从而避免 GPIO11 同板冲突；两板只通过同一 Wi-Fi 热点分别连接 Qt TCP Server。

---

## 9. GPS 数据字段、单位和有效性判定依据

### 9.1 实际字段与单位

- `E53_ST1.h:36-41` 的 `gps_msg` 内部字段：
  - `latitude_bd`：`uint32_t`，注释“纬度分扩大100000倍，实际要除以100000”；
  - `nshemi_bd`：`uint8_t`，N/S 半球字符；
  - `longitude_bd`：`uint32_t`，经度分扩大 100000 倍；
  - `ewhemi_bd`：`uint8_t`，E/W 半球字符。
- `E53_ST1.h:44-47` 的 `E53ST1Data` 只暴露 `float Longitude`、`float Latitude`，无海拔/卫星数/有效性/时间字段。
- `E53_ST1.c:181-211` 的 `NMEA_BDS_GPRMC_Analysis`：
  - 查找 `$GPRMC`；
  - 第 3 字段为纬度 `ddmm.mmmm`，第 4 字段 N/S，第 5 字段经度 `dddmm.mmmm`，第 6 字段 E/W；
  - `NMEA_Str2num`（`:138-174`）把带小数点的十进制字符串解析为整数，小数最多取 5 位（`flen>5` 截为 5），返回 `int`；
  - 计算：`latitude_bd = degrees*100000 + (minutes*100000/60)`，经度同理（`NMEA_Str2num` 按 `dx+2` 分离度/分）；
  - `E53ST1ReadData` 最后除以 `100000` 并转为 `float`，因此从 API 拿到的 `Longitude`/`Latitude` 名义上是**十进制度**，不是弧度、不是原始 NMEA 的 `ddmm.mmmm`；
  - **但 `nshemi_bd`/`ewhemi_bd` 只保存不使用**，南纬/西经不会取负；中国常见 N/E 区域不受符号影响，但正式实现必须补上符号；
  - C6 示例用 `(int)data.Longitude/Latitude` 打印会截断小数，不能作为上报精度依据；D11 示例以 `%.5f` 格式化但仍用非零值判断有效。
- 结论：不能直接把驱动内部整数或 `E53ST1Data` 当作“已校验的十进制度”；阶段 2 若复用公式，需要显式确认符号、范围、NMEA 句子完整性，并以有效定位状态为准。

### 9.2 海拔和卫星数

- 在 `C6_e53_st1_gps` 和 `D11_iot_cloud_oc_gps` 中检索 `altitude/Altitude/satellite/Satellite/satellites/NSAT/GPGGA/GSV/GSA/GNRMC` **没有任何匹配**；
- `E53_ST1.h` 无相应字段，`E53_ST1.c` 也不解析 `GGA/GSV/GSA`；
- 因此：**当前 SDK E53-ST1 驱动不能提供海拔和卫星数**。任务书允许硬件不能可靠提供时省略；若阶段 1 决定扩展解析 GGA/GSV，必须先确认 L80-R 实际输出哪些语句（`BLOCKED-硬件串口实测`），不得伪造。

### 9.3 定位有效性判定

- 源码事实：当前 `E53ST1Data`/`E53ST1ReadData` **没有 valid/error 字段**；`E53ST1ReadData` 忽略 UART 读取返回值，不重置全局 `gps_msg`，没有 `$GPRMC` 时返回上一次或全零坐标；
- 当前 `NMEA_BDS_GPRMC_Analysis` 不检查 RMC 第 2 字段定位状态（A/V）、不检查校验和、不检查完整句子长度；只匹配 `$GPRMC`，未匹配 `$GNRMC` 等 talker ID；
- D11 示例仅用 `(Longitude != 0) & (Latitude != 0)`，属于任务书明确禁止的“仅凭非零判断”，且 `0,0` 也不一定代表无定位；
- **结论**：现有 API 无法可靠给出有效定位状态。阶段 2 必须扩展 NMEA 解析/校验（至少检查完整句子、校验和、RMC 状态 `A`，必要时结合 GGA fix quality），合法范围校验为 `latitude ∈ [-90,90]`、`longitude ∈ [-180,180]`，无有效定位时输出 `valid:false`/状态信息，不能上报旧坐标或 `0,0` 作为新有效位置；阶段 6 必须验证 L80-R 在室内搜索、室外定位和断开/恢复时的真实输出。
- **BLOCKED**：当前照片/文档只证明官方示例与驱动实现，L80-R 实机默认 NMEA 语句集合（`GPRMC`/`GNRMC`、是否含 `GGA/GSV/GSA`）、真实定位状态位和室内无定位输出，需在阶段 6 用串口实测确认；本阶段不猜测。

---

## 10. GPS 读取阻塞风险及任务调度方案

### 10.1 源码证明的阻塞风险

- `E53_ST1.c:219-227` 的 `E53ST1ReadData` 调用：
  ```c
  IoTUartRead(WIFI_IOT_UART_IDX, gps_uart, L80R_DATA_LEN);
  ```
  参数为 500 字节（`L80R_DATA_LEN=500`，`E53_ST1.h:20`）。
- `hal_iot_uart.c:129-153` 的 `IoTUartRead`：
  - 调用 `uapi_uart_read((uart_bus_t)id, g_iot_uart_rx_buff, dataLen, IOT_UART_SET_WR_TIMEOUT)`（`:145`）；
  - `IOT_UART_SET_WR_TIMEOUT` 定义为 `0`（`hal_iot_uart.c:25`）；
  - 仅当返回值等于 `dataLen` 时才成功，否则失败；随后 `memcpy_s` 复制 `dataLen` 字节；
- `uart.c:659-684` 的 `uapi_uart_read`：
  - 明确 `unused(timeout);`（`:666`），**timeout 参数被忽略**；
  - 在持有 `uart_porting_lock(bus)` 的情况下循环 `while (len > 0)`，只有在 RX FIFO 非空时读取 1 字节并递减 `len`；没有数据时一直忙等（`:672-681`）；
  - 因此 `E53ST1ReadData` 会阻塞到串口累计收到恰好 500 字节才返回；若 GPS 无输出（室内搜索/未上电/接线错误），将**无限期阻塞并占用 UART 锁**；在 9600 8N1 下，500 字节仅传输时间下限约 `500*10/9600 ≈ 0.52 s`，实际 NMEA 1Hz 突发/间隙还可能更长；
- 其他风险：
  - `gps_uart` 固定 500 字节且没有按行同步/环形缓冲，可能截断/跨越多条 NMEA 语句；
  - `printf("%s", gps_uart)` 和 `strstr` 依赖未显式写入的 NUL 终止，缓冲区边界/旧尾部依赖初始零值；
  - `IoTUartRead` 的返回值在 `E53ST1ReadData` 中被忽略，失败后仍解析旧缓冲；
  - `E53ST1Init`/`GPSInit` 忽略 `IoTUartInit` 失败的向上返回，只打印，难以向业务层报告状态。
- SDK B6 示例注释也明确写着 `IoTUartRead` 是“阻塞读取固定长度数据”（`app/B6_basic_uart/uart_example.c:71`），与上述源码一致。

### 10.2 当前固件任务调度

`firmware/SmartPet/src/smartpet_hw_check.c`：

- 宏定义（`:17-26`）：
  - `SP_SENSOR_STACK_SIZE = 1024*10`、`SP_SENSOR_PRIO = 24`、`SP_SENSOR_PERIOD_US = 1000000`
  - `SP_BUTTON_STACK_SIZE = 1024*4`、`SP_BUTTON_PRIO = 25`、`SP_BUTTON_POLL_US = 10000`
  - `SP_NETWORK_STACK_SIZE = 1024*10`、`SP_NETWORK_PRIO = 23`
- `SensorTask`（`:60-83`）：反复 `sp_device_init()` 直到成功，做 `ActuatorSelfTest`，调用 `sp_business_service_mark_ready()`，之后每秒 `sp_business_service_sample()`；`sp_device_init` 内部初始化 I2C1/SHT30/BH1750（惰性驱动读取）、GPIO9灯、GPIO11电机、GPIO3按键（`services/device_service.c:50-130`）。
- `ButtonTask`（`:85-111`）：等待 `g_businessReady` 后每 10ms 轮询 `sp_device_button_poll()` 并调用 `sp_business_service_key()`。
- `SmartPetHwCheckEntry`（`:113-160`）：`APP_FEATURE_INIT` 入口创建上述三个任务。
- 网络任务 `sp_network_service_task`（`services/network_service.c:611-677`）先等待业务 ready，随后 Wi-Fi/TCP 循环；`sp_tcp_connect` 内部 `connect()` 为阻塞调用（`network/smartpet_tcp.c:42-71`），但当前已有独立网络任务。

### 10.3 建议的 GPS 任务/调度方案（阶段 1 设计输入）

1. **禁止把 E53-ST1 原版 500 字节阻塞读取放入现有 SensorTask、ButtonTask、NetworkTask 或 `E53ST1Init`/`E53ST1ReadData` 直接调用链**；否则任意 GPS 无数据场景都可能卡住环境采样、按键、TCP 心跳与命令处理。
2. GPS 板建议使用独立任务（例如 `SpGpsTask`，低优先级、独立栈，不能高于现有状态/网络关键任务；具体数值在阶段 1 按 LiteOS 优先级语义确认），或更优地使用 SDK UART **RX 回调 + 环形/行缓冲**（SDK 存在 `uapi_uart_register_rx_callback` 示例路径，如 E1/E4 SLE 示例；需阶段 1 用真实 E53-ST1 验证）把串口字节非阻塞收集到缓冲，再由 GPS 任务按完整 NMEA 行解析；不要在中断回调里做 JSON/TCP/printf。
3. GPS 任务应周期性（建议约 1Hz，按实测 UART 输出与首次定位时间调整）读取/解析最新状态，只把“完整有效行 + 有效定位”发布为最新快照；室内无定位时发布 `valid:false`/搜索状态，不覆盖最后一次有效坐标，不阻塞其他任务；
4. GPS 任务与网络任务通过互斥保护的轻量快照/事件队列交互；网络任务在现有 `sp_network_service_task` 会话循环里按间隔发送新 GPS 消息，发送失败沿用现有重连/退避，不将 GPS 读取嵌入 TCP 循环；GPS 初始化失败要记录为“GPS 不可用”状态，但不得阻止环境/网络任务继续运行；
5. 若继续采用两块板分工：环境板 SmartPet 固件不初始化 GPS/UART2/GPIO11 PWM；GPS 板使用独立 GPS 固件/角色，避免 GPIO11 冲突，也避免影响已验证的 E53_IA1 功能。

---

## 11. 地图能力检查结果

- 依赖检查：根目录 `CMakeLists.txt:22` 仅查找 `Qt5 Core Gui Widgets Network Sql Test`；`qt_client/CMakeLists.txt` 的 `smartpet_client_core` 链接 `Qt5::Core Qt5::Gui Qt5::Widgets Qt5::Network Qt5::Sql`，没有 `Qt5::WebEngine*`、`Qt5::Location`、`Qt5::Positioning`、`Qt5::Charts` 或第三方地图 SDK。
- 资源检查：`qt_client/resources/resources.qrc` 仅包含 `style.qss`，没有地图瓦片、JS、GeoJSON 或本地地图资源。
- 源码检索：`qt_client/src`、`common`、`device_simulator` 中未发现 `QWebEngine`、`QGeo`、`QMap`、`Leaflet`、`OpenStreetMap` 或地图显示组件。
- 现有自绘组件：`qt_client/src/widgets/trend_chart_widget.h/.cpp` 是 `QWidget + QPainter` 的时间序列折线/面积图（`TrendPoint{timestampMs,value}`），只能复用绘图风格，不能直接作为地理地图。
- **结论：当前无地图能力，无可复用地图依赖。**
- 轻量方案：新增 GPS 页面内用 `QWidget + QPainter` 自绘经纬度归一化轨迹图（当前点 + 最近 N 个有效历史点），并在页面展示坐标、定位状态、来源、最近更新时间、历史表；提供 `QDesktopServices::openUrl` 打开 OpenStreetMap 坐标链接作为外部地图入口。第一版不引入 Qt WebEngine 或付费地图 SDK；无网络时坐标/历史仍可用。

---

## 12. 对现有功能的潜在影响与保护要求

### 12.1 Qt 侧

- `protocol_codec.cpp` 当前对设备侧 `msg_type` 白名单严格（`:74-79`）；必须新增 GPS 分支而不是复用 `telemetry`，否则 GPS 数据会被 `validateTelemetryPayload` 拒绝或误触发环境遥测异常。
- `validateHelloPayload`/`deviceRoleDisplayName`/`DeviceSnapshot::fromJson` 需要兼容新 GPS 角色；不修改原有三种角色及既有消息校验，保持 `smartpet/1.0` 兼容。
- `DeviceService::DeviceState` 和 `device_repository.cpp:86` 的 `hasFeeder` 推断可能把 GPS 角色误判为有喂食器；必须改为显式能力/role 判断，避免影响喂养页、顶栏储粮和环境主设备。
- `DeviceService` 当前 primary 选择（`device_service.cpp:56-65, 381-390`）只按 `source == hardware`，两块真实硬件板时 GPS 可能抢占环境主设备；必须解耦环境主设备与 GPS 设备/服务，否则会回归已通过实物验证的环境监测/控制页面。
- 数据库：只新增 GPS 表和索引，不动 `environment_data`、`feeding_*`、`device_state` 既有列与数据；迁移必须事务化、幂等并验证旧库数据保留；`EnvironmentRepository::queryRange` 当前无 `device_id` 过滤，GPS 历史查询应单独实现并带设备条件，避免轨迹混合。
- UI：新页面注册需同步 `main_window.cpp` 的 `m_nav`/`m_stack` 顺序以及 `main.cpp` 的 `--page` 边界；不改变现有页面控件和布局；地图用轻量自绘/外部链接，不引入重型依赖。
- 现有环境/控制/喂养/报警/BLE 等逻辑不应因 GPS 异常断开或影响；GPS 异常只记录 GPS 日志/状态，不应导致整个 TCP 会话或 Qt 程序退出。

### 12.2 BearPi 固件侧

- 现有已通过实物验证的 E53_IA1 采集、SHT30/BH1750、GPIO9 灯、GPIO11 电机、GPIO3 按键、AUTO/MANUAL 业务逻辑、Wi-Fi/TCP 网络层和 JSON 协议必须保持不变。
- **禁止**在环境板固件中直接调用未适配的 `E53ST1Init()`：其 GPIO11 PWM 蜂鸣器初始化会与电机 GPIO11 冲突；UART2 pinmux 还会配置 GPIO6/7/8，虽然环境板当前未用，但需保持单一路径、不要在其他模块重新配置。
- 禁止在现有采样/按键/网络任务中直接调用阻塞的 `E53ST1ReadData`/`IoTUartRead`；应采用独立 GPS 任务或 UART RX 回调/行缓冲（阶段 1 方案确定），确保无 GPS 数据时环境采样、按键响应、TCP 心跳/命令循环不受阻。
- 若采用两块板：GPS 板独立固件/构建，不启动 E53_IA1 业务；若采用同板集成：必须单独处理 GPIO11 蜂鸣器/电机互斥、GPS 独立初始化失败降级、GPS 可独立启停，并在阶段 6 实物验证。任务书当前功能说明明确采用两块 BearPi 分别承担环境与 GPS，优先按此实现。
- 当前 SDK 未编译 E53-ST1 示例；阶段 2 若引入 SDK 驱动源码，需要把新驱动模块加入 `firmware/SmartPet/BUILD.gn` 并保持原有源文件不动；本阶段未构建、未验证链接。
- `E53_ST1.h` 缺少 `<stdint.h>`、驱动函数无返回值、依赖全局状态等源码质量问题，阶段 2 若改编应复制为独立驱动或修复，不直接覆盖 SDK 原文件。

---

## 13. 阶段 0 总体结论

### 13.1 已确认结论

1. **仓库状态**：项目位于 `E:/yuwans QT/SmartPetSystem`，分支 `main`，HEAD `c958186...`；工作区存在既有未提交修改；根目录 `README.md` 为用户主动删除，不恢复。
2. **Qt 通信架构**：TCP Server（`DeviceServer`）→ LF 分帧（`MessageFramer`）→ JSON/信封解码（`protocol_codec::decodeFrame/decodeObject`）→ `DeviceService::onMessageReceived` 分发，已有 `hello` 注册、多设备映射、设备 ID/seq/source 校验、心跳超时、断线重连、遥测/ACK/status/event 处理。GPS 应作为独立 `msg_type` 分支接入，需扩展 `protocol_codec.cpp`/`protocol.cpp`/`device_service.cpp`，并扩展设备角色识别；不应复用环境 `telemetry`。
3. **设备模型与数据库**：`DeviceState` 偏环境/控制，新增 GPS 角色会影响角色白名单、`hasFeeder` 推断和 `primaryDeviceId` 选择；必须先解耦。SQLite 使用单一 `initializeSchema` 事务 + 幂等建表，当前无真正版本读取/迁移执行器；新增独立 GPS 位置表/索引可通过向前兼容迁移实现，不动已有环境/喂食/设备表。
4. **Qt 页面与地图**：主窗口/导航和 `--page` 目前固定 6 页；新增“宠物定位”页需同步导航、堆栈、边界。当前没有地图组件或 Qt WebEngine；可按任务书用 `QWidget + QPainter` 自绘轨迹 + 外部 OpenStreetMap 链接实现，无需新增重型依赖。
5. **SDK 驱动**：VM SDK 确实包含 BearPi-HM Nano 2 的 `C6_e53_st1_gps`/`D11_iot_cloud_oc_gps` 示例及 `E53_ST1.c/.h`，真实 API 为 `E53ST1Init()`、`E53ST1ReadData(E53ST1Data *)`、`BeepStatusSet()`；`E53ST1Data` 只有 `Longitude`/`Latitude` 两个 `float`，驱动将 NMEA `$GPRMC` 的 ddmm.mmmm 转换为十进制度（名义值），但没有有效性、海拔、卫星数、半球符号、校验和/B 状态检查。
6. **阻塞风险**：`E53ST1ReadData` 调用 500 字节 `IoTUartRead`；`hal_iot_uart.c` → `uapi_uart_read` 忽略 timeout，在 `uart.c:659-684` 中持锁忙等直到 500 字节，9600 8N1 下限约 0.52 秒，无数据时可能无限阻塞。因此原版驱动**不能**直接用于现有任务或直接照搬到集成固件；需要独立 GPS 任务/非阻塞 RX 回调行缓冲并做好初始化失败降级。
7. **UART/GPIO 冲突**：SDK ASIC 路径 `uart_port_config_pinmux(UART_BUS_2)` 实际配置 GPIO6/7/8（GPIO7 RXD、GPIO8 TXD，GPIO6 RTS），与当前环境固件未使用的 UART2/GPIO7/8/10/13 无直接冲突；但 E53-ST1 的 `E53ST1Init()` 将 **GPIO11** 设为 PWM3 蜂鸣器，与当前 SmartPet 的 **GPIO11 电机**直接冲突，同板集成必须隔离或使用独立 GPS 板。环境板现有 E53_IA1 引脚/I2C/灯/电机/按键全部应保持不变。

### 13.2 BLOCKED 项（不得猜测，需阶段 1/2/6 处理）

- **BLOCKED-GPS-01（实物接口/引脚连续性）**：SDK 源码与官方示例确认软件使用 UART2、GPIO7/8（以及 GPIO10/11/13），但 E53-ST1 实物插座、板卡排针连续性、供电/电平、天线连接必须实物核对；源码审计不能确认。
- **BLOCKED-GPS-02（L80-R 实际 NMEA 输出）**：当前驱动只解析 `$GPRMC` 且不校验 `A/V`/校验和；实机实际输出哪些 sentence/talker ID（`$GPRMC`/`$GNRMC`、`GGA`/`GSV`/`GSA`）、室内无定位原始输出、首次定位耗时需串口实测。
- **BLOCKED-GPS-03（海拔/卫星数）**：当前 SDK/C6/D11 源码完全不提供 `altitude_m`/`satellites`；即使扩展解析，L80-R 是否稳定输出 GGA/GSV 及数据可靠性未实测，不能声称当前可提供；第一版可按任务书在硬件无法可靠提供时省略，或待实测后再扩展。
- **BLOCKED-GPS-04（真实驱动阻塞/定位行为）**：源码证明存在阻塞读和失效风险，但实机室内搜索、室外定位、断开/恢复、UART2 初始化失败等行为尚未在阶段 0 实机验证；阶段 6 必须记录串口日志、测试时长和结果。
- **BLOCKED-GPS-05（E53-ST1 蜂鸣器/GPIO11 与 E53_IA1 同板方案）**：若产品最终决定同板同时保留 E53_IA1 电机和 E53-ST1 蜂鸣器，GPIO11 硬件冲突需硬件方案/跳线/禁用蜂鸣器确认；当前两块 BearPi 分工下建议 GPS 板独立，不使用同板 GPIO11 电机。

### 13.3 阶段 0 判定

**阶段 0 只读源码审计完成；可进入阶段 1 实施方案设计，但不得在阶段 1/2 直接把 SDK 的 `E53ST1Init`/`E53ST1ReadData` 原样接入现有环境固件，也不得在未解决 BLOCKED 项前声称 GPS 实物驱动已验证。**

阶段 0 未执行任何构建、测试、数据库迁移、烧录、设备操作或 Git 写入；仅新增本报告文件。等待用户审核本报告并明确批准后，方可进入阶段 1 实施方案设计。
