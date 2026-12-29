# GPS 扩展任务书 · 阶段五验收报告

- 阶段：阶段五（GPS 模拟器与软件测试）
- 日期：2026-12-27
- 依据：`SmartPetSystem_GPS功能扩展工程任务书.md` 阶段 5 与 `docs/reports/gps-stage1-implementation-plan.md` 步骤 G
- 验收结论：**阶段五软件范围 PASS；真实 BearPi/GPS 驱动与室内外实物验证项 BLOCKED（属于阶段六，本阶段未执行）；本阶段无 FAIL 项。**

---

## 1. 本阶段完成内容

1. 核对了现有独立设备模拟器 `device_simulator`：
   - 原模拟器已支持环境遥测、心跳、控制/投喂命令应答、故障注入和 TCP 重连，但没有 GPS 角色及 `gps` 消息；
   - 本阶段复用现有 `SimulatorEngine`、`SimulatorConnection`、`SimulatorWindow` 和协议编解码，不新建第二套模拟器，不修改 Qt 通信层/协议旧语义。
2. 扩展 `SimulatorEngine` 支持可选 GPS 模式（`role == "gps_tracker"`）：
   - 发送 `hello`（`role=gps_tracker`、`capabilities=["heartbeat","gps"]`、占位状态快照 `feeder.present=false`）；
   - 发送 `heartbeat`；
   - 周期或手动发送 `gps` 消息，`source` 固定为 `simulation`；
   - 支持 `fixed/searching/no_fix/unavailable` 状态切换；`valid=true,status=fixed` 时带十进制经纬度，无效状态不带经纬度；
   - 支持固定坐标、连续自动移动（按配置步长递进，生成轨迹）、合法边界及 `(0,0)`；
   - GPS 模式下不启动环境 `telemetry` 定时器，不发送环境 `status/telemetry`；收到控制命令时返回 `rejected`/`UNSUPPORTED_ROLE`，不修改设备状态；
   - 断线后停止定时器，重连后 `seq` 从 1 重新开始，先发 `hello` 再发当前 GPS 快照；
   - GPS 模式不读写环境模拟器状态文件，避免污染原环境/喂食状态。
3. 扩展 `SimulatorWindow`：
   - GPS 模式窗口标题显示 `GPS 模拟模式，source=simulation`；
   - 增加 GPS 状态、坐标显示与控件：定位状态下拉框、纬度/经度输入、自动移动开关、立即发送按钮；
   - 保留原连接/心跳暂停/非法 JSON/恢复默认控件，隐藏环境遥测和模式/灯/电机/储粮状态区域；
   - 环境默认模式保持原界面与原行为。
4. 扩展 `device_simulator` 启动参数与配置：
   - 新增 `--role`（默认 `all_in_one`，可选 `gps_tracker` 等）；
   - 配置支持 `role/device_name/model/firmware_version/gps_interval_ms/gps_status/gps_latitude/gps_longitude/gps_auto_update/gps_step_latitude/gps_step_longitude`；
   - 新增 `device_simulator/config/simulator.gps.example.json`（`host=127.0.0.1`、`source=simulation`、固定模式自动移动）；原 `simulator.example.json` 保留现有用户修改，未覆盖。
   - 模拟器输出 `source` 强制为 `simulation`，与真实硬件 `hardware` 严格区分。
5. 补充自动化测试：
   - 新增 `tests/tst_simulator_gps.cpp`（3 个用例）并加入 `tests/CMakeLists.txt`；
   - 扩展 `tests/tst_protocol.cpp`：合法边界、非有限 `NaN/Infinity/-Infinity` 直接载荷及原始 JSON token 拒绝；
   - 扩展 `tests/tst_integration.cpp`：新增真实模拟器引擎+连接与 Qt 服务并发端到端测试，验证有效更新、无效状态、边界/`(0,0)`、异常帧、断线重连、环境并发、控制/喂食回归、数据库和地图 JSON 载荷；并在原 GPS 隔离测试中补充“离线期间收到 GPS 帧不得成为实时有效坐标”的断言。
6. 修复测试中发现的 2 个问题（见第 7 节）并执行完整构建、自动化测试和实际进程 GUI 冒烟验证。

---

## 2. 修改/新增文件

### 修改的源码与测试

- `device_simulator/src/simulator_engine.h`
- `device_simulator/src/simulator_engine.cpp`
- `device_simulator/src/simulator_window.h`
- `device_simulator/src/simulator_window.cpp`
- `device_simulator/src/main.cpp`
- `qt_client/src/services/gps_service.cpp`（仅修复离线期间 GPS 实时有效状态不变量）
- `tests/tst_protocol.cpp`
- `tests/tst_integration.cpp`
- `tests/CMakeLists.txt`

### 新增文件

- `device_simulator/config/simulator.gps.example.json`
- `tests/tst_simulator_gps.cpp`
- `docs/reports/gps-stage5-review.md`（本报告）

### 未修改/保留约束

- `firmware/SmartPet/`、`firmware/SmartPetGps/` 未修改、未构建烧录；`git diff --name-only -- firmware/SmartPet firmware/SmartPetGps` 为空；
- `common/protocol.*`、`qt_client` 业务/数据库/地图页面代码未在阶段五重写；仅 `gps_service.cpp` 有一处阶段五测试发现的问题修复；
- 根目录 `README.md` 保持删除状态；
- 未连接串口/硬件，未执行 Git commit/push；报告与构建产物保留在本地。

---

## 3. 各测试场景执行结果

| 场景（任务书要求） | 覆盖方式与结果 |
|---|---|
| 正常有效定位及连续位置更新 | `tst_simulator_gps::gpsModeMessagesAndPeriodicUpdates` 验证周期自动移动产生连续不同坐标；`tst_integration::gpsSimulatorEndToEndWithEnvironment` 用真实模拟器连接经 TCP 向 Qt 发送初始有效点+3 个连续点，入库并按顺序更新；实际进程 GUI 冒烟看到 8 个连续轨迹点。**PASS** |
| 无效定位、搜索中、无 Fix 状态 | `tst_simulator_gps::gpsStatusesBoundariesAndCommandRejection` 逐个验证 `searching/no_fix/unavailable` 发 `valid=false` 且不带经纬度；`tst_integration::gpsSimulatorEndToEndWithEnvironment` 经 TCP 验证 Qt 状态更新、不入库、不覆盖最近有效/历史；阶段四 UI 冒烟已验证页面“搜索卫星/当前无有效坐标”显示。**PASS** |
| 合法 `(0,0)` 坐标 | `tst_protocol::decodesValidGpsMessage`/`validatesGpsBoundaryAndNonFinitePayloads`、`tst_database::gpsSchemaMigrationAndRepository`、`tst_simulator_gps`、`tst_integration` 端到端实际模拟器→TCP→Qt→SQLite 均接受 `(0,0)`。**PASS** |
| 经纬度边界值 | 协议测试覆盖 `90/180`、`-90/-180`、`90/-180`、`-90/180`、`±89.999999/±179.999999`；模拟器单测覆盖边界并验证解码通过；集成测试经真实模拟器发送 `(0,0)`、`(90,180)`、`(-90,-180)` 并入库且来源 `simulation`。**PASS** |
| 越界、NaN、无穷大异常数据 | 协议测试覆盖越界拒绝及直接 API 的 `qQNaN()/qInf()/-qInf()`（经纬度均测）；原始 JSON 中 `NaN/Infinity/-Infinity` 被安全拒绝；模拟器单测验证非有限 setter 被忽略、有限越界值可注入并触发接收端 `INVALID_PAYLOAD`；集成测试经模拟器/TCP 注入纬度 95 和独立 socket 原始 JSON 异常帧，日志记录协议错误、不崩溃、历史/当前状态不变。**PASS** |
| 缺失字段、错误字段类型、非法 JSON | 协议既有数据行覆盖缺失 `valid/status/latitude/longitude`、类型错误（字符串/null/非法布尔/无未知状态等）；集成测试新增独立 socket 发送非法 JSON、缺 `status`、纬度字符串、越界 91、`NaN`、`Infinity` 共 6 类原始帧，全部被拒绝并记录，不改变 Qt 状态/数据库；环境模拟器原有非法 JSON 故障注入测试仍通过。**PASS** |
| GPS 设备上线、离线、断线重连 | 模拟器单测验证定时器断开停止、重连 seq 重置并恢复 GPS；集成测试用真实 `SimulatorEngine`+`SimulatorConnection` 连接、`setOnline(false)` 断线（离线清空当前实时坐标并保留历史）、`setOnline(true)` 重连发送新位置并恢复入库；另在阶段四/五集成中验证心跳超时离线、心跳恢复需新 `gps` 报文才有效，以及离线期间收到有效帧只作历史、不成为实时有效坐标。**PASS** |
| GPS 设备与环境设备同时连接 | `tst_integration::gpsSimulatorEndToEndWithEnvironment` 同时运行原环境模拟器连接与 GPS 模拟器连接；实际进程 GUI 冒烟同时启动环境模拟器（`sim-hub-001`）与 GPS 模拟器（`sim-gps-001`），截图顶栏环境在线/温湿度/储粮正常，GPS 页面同时显示在线轨迹。**PASS** |
| GPS 不覆盖环境数据或影响喂食控制 | 并发集成测试中验证环境 `environment_data` 持续增加且不含 GPS 设备样本、环境主设备/喂食器仍为环境设备、`setMode/setLight` 控制应答成功、`manualFeed` 成功扣减储粮；GPS `unavailable` 期间再次控制与喂食均成功；GUI 冒烟数据库查询：`environment_data` 仅 `sim-hub-001`（9 条），`gps_location` 仅 `sim-gps-001`（8 条），设备表 GPS 角色 `gps_tracker` 且 feeder 容量/余量 0。**PASS** |
| 有效位置入库、无效不覆盖最近有效 | 模拟器单测/集成测试均验证无效状态不新增 `gps_location` 行；`GpsService` 保留 `last_valid_*`/历史；地图更新载荷无效时不含当前 `latitude/longitude`；数据库层拒绝无效样本。**PASS** |
| 历史轨迹查询、地图 Marker 和轨迹更新 | 数据库测试验证按设备/时间范围/limit 升序查询；集成测试验证 `mapStateMessage`（含快照+track）、`mapUpdateMessage`（增量）、`mapTrackMessage`（轨迹）字段及 simulate source；GUI 冒烟日志显示 `mapReady` 后 `gpsState`→`gpsUpdate`/`track` 增量推送，WebView2 页面显示蓝色当前 Marker、蓝色历史 Polyline、OSM 署名和历史表，地图未整页重载。**PASS** |
| GPS 离线、无效定位及地图异常状态显示 | 阶段四已实现并在阶段五回归：无效定位当前坐标 `--`、灰色历史点、历史表保留；离线显示“设备离线”、`TCP 连接断开`、当前坐标 `--`、灰色历史点；地图异常错误面板/重试按钮代码保留。阶段五 GUI 冒烟实际关闭 GPS 模拟器进程后验证离线页面和环境设备继续在线；阶段五未重复注入 WebView2 Runtime 缺失（见未完成项说明）。**PASS（软件状态已验证）** |

### 3.1 任务书阶段 5 最低测试 1~10 对照

1. GPS 有效消息 Qt 正确解析并更新界面：**PASS**（模拟器单测 + 集成 + GUI 实际进程冒烟）。
2. 无效定位不覆盖最后一次有效坐标：**PASS**（模拟器单测 + 集成 + 数据库无新增行断言）。
3. 越界/缺失/错误类型不崩溃：**PASS**（协议数据行 + 非有限 API 测试 + 原始 TCP 异常帧 + 模拟器越界注入）。
4. 旧版 `telemetry/ack/status` 正常：**PASS**（环境模拟器默认模式单测、原有集成测试、协议回归、环境模拟器实际进程冒烟在线并产生遥测/控制/喂食）。
5. GPS 与环境消息交替正常：**PASS**（并发 TCP 集成测试 + 双模拟器实际进程冒烟）。
6. TCP 断开/重连 GPS 恢复上报：**PASS**（模拟器单测 + 实际模拟器集成断线重连）。
7. 数据库升级不丢原环境/设备/喂食数据：**PASS**（`tst_database::legacyV1DatabaseMigratesWithoutDataLoss`，含宠物/喂养计划/喂食器/环境/设备/设置数据保留与重复迁移幂等）。
8. 历史定位按时间正确查询展示：**PASS**（数据库时间范围/limit/升序测试 + 集成历史查询 + 地图轨迹表）。
9. 模拟器 GPS 数据标记 `simulation`：**PASS**（模拟器所有 GPS 消息 `source=simulation`；SQLite `gps_sources=[('simulation', 8)]`；`GpsService`/地图载荷 `source=simulation`）。
10. GPS 驱动初始化失败/室内无定位时其他设备正常：**软件范围 PASS** —— 以 GPS `searching/no_fix/unavailable` 状态模拟，验证环境遥测、控制、喂食继续正常；**真实 GPS 驱动初始化失败属 BearPi/GPS 固件与实物范围，阶段五未验证，标记 BLOCKED（阶段六）**。

---

## 4. 完整构建与自动化测试统计

- 生成器/工具链：CMake `3.31.6-msvc6` + `MinGW Makefiles` + Qt `5.15.2` + MinGW `g++ 8.1.0`（未更换 Qt/MinGW）。
- 构建命令：`cmake --build build -j 4`
- 构建结果：**退出码 0**；`smartpet_simulator.exe` 重新链接成功（469,579 字节），`smartpet_client.exe` 与测试目标均成功。
- 构建日志：`build/gps_stage5_build.log`
- `ctest`：**5/5 PASS**（总耗时约 7.87 s）：
  - `tst_protocol`：**60 passed, 0 failed, 0 skipped**（2 ms）
  - `tst_auto_policy`：**5 passed, 0 failed, 0 skipped**（0 ms）
  - `tst_simulator_gps`：**5 passed, 0 failed, 0 skipped**（约 609 ms；含 init/cleanup）
  - `tst_database`：**11 passed, 0 failed, 0 skipped**（约 98 ms）
  - `tst_integration`：**10 passed, 0 failed, 0 skipped**（约 6.8 s）
- 旧环境固件协议 C 回归 `scripts/test_smartpet_protocol.ps1`：**checks=8493 failures=0, RESULT: PASS**。
- 测试日志：`build/gps_stage5_ctest.log`、`build/gps_stage5_tst_*.txt`、`build/smartpet_protocol_test.log`。

### 4.1 新增模拟器测试覆盖

`tests/tst_simulator_gps.cpp`：

- `defaultEnvironmentModeUnchanged`：默认 `all_in_one` 环境模式仍发送 hello（capabilities 含 telemetry/feeder、feeder present=true）、telemetry、heartbeat，`source=simulation`；不发送 `gps`；`sendGpsNow` 在环境模式为 no-op；断开后定时器停止。
- `gpsModeMessagesAndPeriodicUpdates`：GPS 模式 hello 字段/角色/能力/占位快照正确；初始 `searching` 非法坐标载荷；固定坐标手动上报；环境 telemetry/status no-op；自动移动连续坐标并周期上报；重连 seq 重置、GPS 恢复；所有消息 `source=simulation`。
- `gpsStatusesBoundariesAndCommandRejection`：`searching/no_fix/unavailable` 无效状态；非法状态输入忽略；`(0,0)` 与全部边界有效；非有限 setter 忽略；有限越界值发送后被协议校验拒绝；GPS 模拟器拒绝控制命令并返回 `rejected/UNSUPPORTED_ROLE`；默认状态恢复。

### 4.2 新增/增强协议测试覆盖

`tests/tst_protocol.cpp::validatesGpsBoundaryAndNonFinitePayloads`：

- 边界值 `(0,0)`、`±90/±180`、交叉边界、接近边界值通过；
- 直接对象载荷中 `latitude/longitude` 为 `qQNaN()/qInf()/-qInf()` 时 `validateGpsPayload` 与 `decodeObject` 均拒绝；
- 原始 JSON 中 `NaN/Infinity/-Infinity` token 被安全拒绝，不崩溃。

---

## 5. GPS 与环境设备并发测试结果

1. **自动化并发集成测试** `tst_integration::gpsSimulatorEndToEndWithEnvironment`：
   - 原有环境模拟器连接持续在线并写入环境数据；同时启动 `SimulatorEngine(role=gps_tracker, source=simulation)` + `SimulatorConnection` 连接同一 Qt TCP 服务端；
   - GPS 有效位置连续入库、`GpsService` 当前有效；随后执行环境 `setMode("manual")`、`setLight(true)`、`manualFeed(20g)` 全部收到成功 ACK，环境储粮按预期扣减，环境数据条数继续增长且均为环境设备；
   - GPS 发送 `searching/no_fix/unavailable` 不影响环境服务；`unavailable` 期间再次执行 `setLight(false)` 与 `manualFeed(10g)` 均成功，环境遥测继续刷新；
   - GPS 断线期间环境遥测继续增长；GPS 重连恢复后环境设备仍在线、主设备/喂食器仍为环境设备；
   - 全程 `primaryDeviceId()==sim-hub-001`、`FeedingService::feederDeviceId()==sim-hub-001`，`EnvironmentService` 无 GPS 遥测，GPS 设备 feeder 容量/余量为 0。
2. **实际进程 GUI 并发冒烟**（`build/gps_stage5_ui_smoke.ps1`）：
   - 同时启动环境模拟器 `smartpet_simulator.exe`（默认角色）与 GPS 模拟器 `smartpet_simulator.exe --config simulator.gps.example.json --auto-connect --no-persist`，连接 Qt 客户端页面 6；
   - 截图 `build/gps_stage5_ui_smoke/smartpet_gps_sim_valid.png`：顶栏 `sim-hub-001 在线`，环境温度/湿度/光照/模拟储粮正常显示；GPS 页面同时显示模拟 GPS 设备在线、当前坐标、地图 Marker/轨迹与历史表；
   - 截图 `build/gps_stage5_ui_smoke/smartpet_simulator_gps_mode.png`：GPS 模拟器窗口显示 `GPS 模拟模式，source=simulation`、状态/坐标/自动移动/发送按钮和发送日志；
   - 关闭 GPS 模拟器进程后截图 `build/gps_stage5_ui_smoke/smartpet_gps_sim_offline.png`：GPS 页面显示设备离线、`TCP 连接断开`、当前坐标 `--`、灰色历史点、历史表保留；环境模拟器仍在线（`ENV_SIM_ALIVE=True`），顶栏环境遥测继续更新；
   - 冒烟结束后测试进程检查：残留 WebView2 进程 `0`，残留 `smartpet_simulator/smartpet_client` 进程 `0`。

实际冒烟数据库（临时目录 `smartpet_stage5_ui_smoke/client_data/smartpet.db`）查询结果：

- `gps_location`：8 条，`source` 全部为 `simulation`，经度范围 `114.057865 ~ 114.058145`，接收时间 `2026-12-27T13:02:31.307Z ~ 2026-12-27T13:02:38.310Z`；
- `environment_data`：9 条，来源全部 `simulation`，设备全部为 `sim-hub-001`；
- `device_state`：`sim-gps-001` 角色 `gps_tracker`，feeder 容量/余量 0；`sim-hub-001` 角色 `all_in_one`，容量 500/余量 350。

---

## 6. 数据库与地图链路测试结果

1. **数据库迁移与数据保留**：
   - `tst_database::legacyV1DatabaseMigratesWithoutDataLoss` 在临时库构造含宠物、喂养计划、喂养器状态、环境样本、设备状态、设置的旧数据，删除 GPS 表/版本 2 后模拟 v1，重新打开迁移：
     - 旧数据字段/行数全部保留；
     - `gps_location` 表及两个索引创建、`schema_version` 最大版本 2；
     - 可写入 GPS 新样本；再次 `initializeSchema/migrateSchema` 幂等，旧数据与 GPS 数据不丢、版本 2 行不重复；
   - 整个测试过程只使用临时目录数据库，未触碰真实用户数据库。
2. **GPS 仓储**：
   - `tst_database::gpsSchemaMigrationAndRepository` 验证只接受 `valid=true`、合法范围/来源/时间；无效/越界/未知来源/空设备拒绝；`latestValid`、按设备与时间范围/limit 的 `queryTrack` 升序、重复坐标保留、不同设备隔离、`(0,0)` 可入库。
3. **GPS 模拟器→TCP→Qt→SQLite→地图载荷链**：
   - 集成测试验证真实模拟器发出的每个有效点均以 `source=simulation` 写入 `gps_location`，历史按 `received_at ASC, id ASC` 返回，`rangeTrack` 数量正确；
   - `GpsService::mapStateMessage` 输出 `type=gpsState`、`online=true`、`valid=true`、当前经纬度、`source=simulation`、完整 `track` 数组；`mapUpdateMessage` 输出增量状态；`mapTrackMessage` 输出轨迹；
   - 无效/离线时地图载荷不包含当前 `latitude/longitude`，仅保留 `last_valid_*`。
4. **地图页面/WebView2**：
   - 实际进程冒烟日志显示 WebView2 Runtime `159.0.4402.78`、虚拟主机加载 `https://smartpet.local/map.html`、`mapReady` 后 Qt 发送 `gpsState`/`track`，后续逐秒发送 `gpsUpdate`/`track`（轨迹从 1 点增长到 8 点），地图当前 Marker/历史 Polyline 与历史表正确显示；
   - 关闭 GPS 模拟器后地图更新为 `online=false, valid=false` 且无当前坐标，仍以灰色圆点保留上次有效位置/轨迹；
   - 冒烟日志末尾 `CLOSED_AND_RELEASED`，关闭后无残留 WebView2 进程。

---

## 7. 发现的问题及修复情况

| 编号 | 问题 | 发现方式 | 修复与验证 |
|---|---|---|---|
| P5-01 | `SimulatorEngine::advanceGpsPosition()` 使用配置字段 `m_config.gpsAutoUpdate` 而不是运行时 `m_gpsAutoUpdate`，导致通过窗口/方法开启自动移动后坐标不递进 | `tst_simulator_gps::gpsModeMessagesAndPeriodicUpdates` 失败（`engine.gpsLatitude() > startLat` 为 false） | 改为检查 `m_gpsAutoUpdate`；补充/重跑该用例通过，实际模拟器 GUI 冒烟观察到连续坐标递增（22.543096→22.543306 等）。 |
| P5-02 | 当 GPS 设备心跳超时离线但 TCP 仍保持、且又收到 `gps valid=true` 时，`GpsService` 内部 `valid` 可能变为 true 而 `online` 仍为 false，出现“离线但实时有效”状态不一致 | 在模拟器心跳暂停/离线语义复核时发现 | 在 `GpsService::onGpsMessage` 中将实时 `valid`/当前坐标限定为仅 `st.online` 时成立；离线期间有效点只更新历史/最近有效记录；在 `tst_integration::gpsDeviceIsolationPersistenceAndReconnect` 增加离线期间收到 GPS 帧断言（`!online && !valid && 当前坐标 0 && 地图更新无当前坐标`），整套测试通过。 |

未发现其他崩溃或回归；旧环境/自动控制/协议/数据库测试均通过。

---

## 8. 未完成项目及原因

1. **真实 BearPi/GPS 固件与实物验证**：未连接、未烧录、未操作串口/GPIO/UART/天线；真实 GPS 驱动初始化失败、L80-R NMEA 输出/首次定位、室内无卫星、热点断开恢复等属于阶段六，当前 **BLOCKED（按阶段范围）**。
2. **GPS 模拟器不等于 NMEA 仿真**：GPS 模拟器在协议层生成合法/异常 GPS 状态与坐标，不模拟 UART 字节流/NMEA 句子解析；NMEA 解析与固件独立测试已在阶段二步骤 A/B 完成并通过宿主机测试，但实机项仍待阶段六。
3. **地图异常注入**：阶段五保留并回归阶段四的 WebView2 错误面板/重试实现；本阶段未再次移除 Runtime/Loader 做异常注入截图（属于已有阶段四验收范围）；OSM 底图仍需联网。
4. **阶段六未开始**：未执行室外实物验收和任何硬件相关操作，符合本阶段限制。
5. 未执行 Git commit/push，未恢复根目录 `README.md`，未覆盖已有用户修改。

---

## 9. 验收结论

- **阶段五 GPS 模拟器与软件测试：PASS**
  - GPS 模拟器扩展完成，默认环境模式兼容；
  - 所有阶段五要求的软件场景均有自动化测试或实际进程冒烟证据；
  - 完整构建成功，`ctest` 5/5 通过，协议 60 项、模拟器 GPS 5 项、数据库 11 项、集成 10 项全部通过，旧环境固件协议 C 回归 8493 checks/0 failures；
  - GPS 与环境设备并发、控制/喂食回归、SQLite 迁移与轨迹、地图 Marker/Polyline/离线状态链路均通过。
- **失败项：无。**
- **BLOCKED（属于阶段六，未执行）**：真实 BearPi/GPS 驱动初始化失败、L80-R 实机 NMEA/首次定位、室内外实物与热点断线恢复验证；不得以本阶段软件模拟结果替代阶段六实物验收。

阶段五完成，立即停止；未开始阶段六，等待人工审核。
