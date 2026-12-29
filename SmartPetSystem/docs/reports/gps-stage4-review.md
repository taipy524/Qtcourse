# GPS 扩展任务书 · 阶段四验收报告

- 阶段：阶段四（Qt 多设备识别、SQLite 和地图集成）
- 日期：2026-12-27
- 结论：**阶段四软件实现与验证完成，等待人工审核。** 未进入阶段五，未连接 BearPi、未烧录/操作硬件，未修改 `firmware/SmartPet/` 或 `firmware/SmartPetGps/`，未提交或推送 Git，保留现有工作区修改，根目录 `README.md` 保持删除状态。

---

## 1. 实施范围与结果

| 任务要求 | 实现结果 |
|---|---|
| 1. `DeviceService` 支持 `gps_tracker` 识别与 GPS 独立分发 | 已增加 `isGpsDevice()`/`gpsDeviceIds()`、`gpsMessageReceived`/`gpsMessageRejected` 信号和 `gps` 分支；GPS 报文只进入 GPS 链路，不进入 telemetry/环境报警。 |
| 2. 新增 `GpsService` | 已新增 `GpsService`：管理每设备在线状态、定位状态、当前有效位置、最近有效位置/时间、错误与历史查询；有效点入库，无效点只更新内存状态，不覆盖历史。 |
| 3. SQLite 向前兼容迁移 | 已新增 `DatabaseManager::migrateSchema()`（版本 2）与 `gps_location` 表/两个索引；`initializeSchema()` 保持旧表幂等并调用迁移；旧 v1 数据库升级不丢数据，重复迁移幂等。 |
| 4. GPS 与环境设备隔离 | 主设备选择仅环境角色参与，GPS 永不抢占；持久化加载排除 GPS；GPS 的 `hasFeeder` 恒为 `false`、容量/余量归零；不为 GPS 发送控制命令；GPS 离线不触发环境 `device_offline` 报警；旧环境/喂食器/模拟器逻辑保持。 |
| 5. WebView2 + Leaflet 地图 | 按阶段一已验证方案接入固定 WebView2 SDK `1.0.4443.33`（X64 loader、`EventToken.h` shim、许可）和本地 Leaflet `1.9.4`；新增 `WebView2MapWidget` 与 `GpsPage`。 |
| 6. 最新有效位置与历史轨迹 | 地图当前 Marker 仅在 `online=true && valid=true && status=fixed` 时显示；历史轨迹使用数据库中 `valid=1` 点按 `received_at,id` 升序绘制 Polyline；无效/离线只显示灰色“上次有效位置（历史）”或不显示。 |
| 7. `mapReady` 后推送/更新/断线 | JS 初始化后发送 `mapReady`；Qt 收到后推送 `gpsState`（含当前快照 + 当前历史范围轨迹）；后续发送 `gpsUpdate`/`track` 增量更新，不 reload 页面；断线/无效坐标不发送当前 `latitude/longitude`。 |
| 8. 单元/迁移/集成测试 | 扩展 `tst_database.cpp`（迁移、仓库、GPS 伪喂食器防护）与 `tst_integration.cpp`（TCP 双设备隔离、有效/无效/重复/畸形/断线/重连/超时/持久化恢复/地图 JSON 载荷）；全部测试通过。 |
| 9. 阶段四验收报告 | 本报告；构建/测试日志与 UI 冒烟截图保留在 `build/` 本地。 |

---

## 2. 环境与构建

- Qt：`5.15.2`（`D:\QT\5.15.2\mingw81_64`）
- 编译器：MinGW `g++ 8.1.0`（`D:\QT\Tools\mingw810_64`）
- CMake：`3.31.6-msvc6`，生成器 `MinGW Makefiles`
- WebView2 SDK：`Microsoft.Web.WebView2` `1.0.4443.33`；x64 `WebView2Loader.dll`
- WebView2 Runtime（本机冒烟）：Evergreen `159.0.4402.78`
- Leaflet：`1.9.4`（本地 JS/CSS/图片/`LICENSE` 位于 `qt_client/resources/gps/leaflet/`）
- 构建命令：`cmake --build build -j 4`
- 构建结果：**退出码 0**；生成 `build/qt_client/smartpet_client.exe`（1,701,017 字节），并复制 `WebView2Loader.dll`（195,440 字节）和 `resources/gps/` 到可执行目录。
- 构建日志：`build/gps_stage4_build.log`

第三方文件说明：

- `third_party/webview2/`：`WebView2.h` 原文件未修改，`EventToken.h` 为 MinGW 兼容最小 shim，保留 `LICENSE.txt`、`NOTICE.txt`、`Microsoft.Web.WebView2.nuspec` 与 `README.md` 来源/版本说明。
- `qt_client/resources/gps/leaflet/`：本地 Leaflet 1.9.4 与 BSD 2-Clause `LICENSE`、`README.md` 来源说明；不依赖 CDN 脚本。
- OSM 瓦片由 WebView2 直接访问 `https://tile.openstreetmap.org/{z}/{x}/{y}.png`，地图始终显示 `© OpenStreetMap contributors` 署名；不预取/不下载离线瓦片。

---

## 3. 主要代码变更

### 3.1 设备识别与隔离

- `qt_client/src/domain/domain.h/.cpp`
  - 新增 `isGpsTrackerRole()`、`isEnvironmentRole()`、`gpsStatusDisplayName()`；
  - `deviceRoleDisplayName("gps_tracker")` 显示“GPS 定位设备”；日志类别 `gps` 显示“定位”；
  - 新增 `GpsSample`、`GpsDeviceState` 数据结构。
- `qt_client/src/services/device_service.h/.cpp`
  - `DeviceState` 增加 `lastGpsAt`；新增 `isGpsDevice()`、`gpsDeviceIds()`、GPS 接收/拒绝信号；
  - `onMessageReceived()` 增加独立 `gps` 分支：仅 `gps_tracker` 可发送 `gps`，校验失败只记 GPS 协议日志，不触发 `telemetryRejected`/环境告警；非 GPS 设备发送 `gps` 被拒绝；
  - GPS 设备发送 `telemetry/status/event` 等非 GPS 消息会被忽略并记录协议日志，不进入环境遥测或状态快照；
  - 主设备选择只允许环境角色；`loadPersistedDevices()` 按 `environment_hub(hardware) → all_in_one(hardware) → environment_hub → all_in_one → 其他非 GPS` 选择；GPS 永不成为环境主设备；
  - `handleHello()` 对 GPS 占位快照强制 `hasFeeder=false`、容量/余量 0；`sendCommand()` 拒绝 GPS 控制命令；`applySnapshot()` 拒绝修改 GPS 状态。
- `qt_client/src/database/device_repository.cpp`
  - 持久化加载 `hasFeeder` 改为显式角色/容量判断且 GPS 恒为 `false`，同时清零 GPS 的 feeder 容量/余量；旧环境/喂食器角色行为保持。
- `qt_client/src/services/control_service.cpp`
  - GPS 设备离线/上线不触发环境 `device_offline` 报警/恢复，GPS 离线状态由 `GpsService`/GPS 页面表达。
- `qt_client/src/services/feeding_service.cpp`（未新增 GPS 相关改动；已有喂食器选择保持）通过 `hasFeeder=false` 和主设备隔离，确保 GPS 不被选为喂食器。

### 3.2 GPS 服务与访问层

- 新增 `qt_client/src/database/gps_repository.h/.cpp`
  - `addValidSample()`：仅接受 `valid=true`、有限且范围合法的经纬度、合法来源、非空接收时间和合法设备 ID；`(0,0)` 作为合法坐标可写入；
  - `latestValid()`：按 `received_at DESC, id DESC LIMIT 1`；
  - `queryTrack(deviceId, fromUtc, toUtc, limit)`：仅返回 `valid=1` 且指定设备的点，按 `received_at ASC, id ASC` 排序，默认/上限 5000 条；
  - `count()`：有效 GPS 点数量。
- 新增 `qt_client/src/services/gps_service.h/.cpp`
  - 连接 `DeviceService` 的 `gpsMessageReceived`、`gpsMessageRejected`、设备在线/离线/状态变化信号；
  - `reload()`：启动时从 `DeviceService` 持久化设备中识别 GPS，设备保持离线状态，并从 `gps_location` 恢复最近有效位置作为历史；
  - 有效消息：更新当前坐标/最近有效坐标和设备时间，接收时间入库，发出 `gpsStateChanged`/`gpsSampleStored`/`gpsHistoryChanged`；
  - 无效消息：只更新 `fix_status`/当前无效状态并清空当前实时坐标，**不覆盖** `lastValid*` 和历史表；
  - 断线/心跳超时：`online=false, valid=false`，清空当前实时坐标，保留历史坐标/时间；重连 hello 后回到 `searching` 且必须收到新 `gps` 报文才重新有效；
  - 提供 `history()`、`latestValid()` 及地图 JSON 构造：`mapSnapshotJson()`、`mapStateMessage()`、`mapUpdateMessage()`、`mapTrackMessage()`、`trackArrayJson()`；无效/离线快照不包含当前 `latitude/longitude`，仅保留 `last_valid_*` 历史字段。

### 3.3 SQLite 向前兼容迁移

- `qt_client/src/database/database.h/.cpp`
  - 新增 `migrateSchema()`：读取 `schema_version` 最大版本；若 `<2`，在单独事务中创建 `gps_location` 表、`ix_gps_location_device_time`、`ix_gps_location_time` 并 `INSERT OR IGNORE schema_version(2)`；失败 rollback 并返回错误；版本 `>=2` 不执行 DDL；
  - `initializeSchema()` 保持原 10 张旧表幂等创建，提交基础 schema 后调用 `migrateSchema()`；
  - 不 DROP/ALTER/重建旧表；不触碰真实用户数据库。
- `qt_client/src/app/app_context.h/.cpp`
  - 新增 `GpsRepository`、`GpsService` 装配与 `gpsService()` 访问器；`initialize()` 在 `initializeSchema` 后再次幂等调用 `migrateSchema`，加载持久化设备后调用 `gpsService->reload()`。

### 3.4 GPS 页面与地图宿主

- 新增 `qt_client/src/ui/gps_page.h/.cpp`
  - 独立“宠物定位”页面：设备下拉框、在线/定位状态、当前经纬度（仅有效且在线）、最近有效历史坐标/时间、来源、最后 GPS 报文、提示信息、地图操作按钮、历史范围查询（近 1 小时/近 24 小时/自定义/跟随实时）、有效点历史表、轨迹统计；
  - 原生状态/历史表与地图解耦：WebView2 失败时显示错误面板和“重试地图”，原生状态、坐标与历史仍可用；
  - `mapReady` 后推送当前快照 + 当前范围轨迹；后续 GPS 状态增量发送 `gpsUpdate`，历史刷新节流 450 ms 发送 `track`，不重载地图；
  - 当前设备切换/断线/无效/重连均刷新原生界面和地图状态。
- 新增 `qt_client/src/ui/webview2_map_widget.h/.cpp`
  - 沿用独立 PoC 已验证的 Qt Widgets + HWND + 动态加载 x64 `WebView2Loader.dll` + 手写 COM 回调模式；
  - `smartpet.local` 虚拟主机映射本地目录并加载 `https://smartpet.local/map.html`；
  - 监听 `WebMessageReceived` / `PostWebMessageAsJson`；限制导航仅允许 `https://smartpet.local/`、本地 `map.html`、`about:blank`，拦截外部导航和新窗口，拒绝权限请求；关闭 DevTools/默认右键/状态栏；
  - 失败/导航失败释放资源并发出错误信号；支持“重试地图”重新初始化；关闭时 `Close()` 释放控制器/设置/WebView/loader 并按配对 `CoUninitialize()`。
- 新增本地地图资源 `qt_client/resources/gps/`
  - `map.html`、`map.css`、`map.js`：Leaflet 1.9.4 + OSM 瓦片层；当前有效点蓝色 Marker、仅单点时支持定位；历史轨迹蓝色 Polyline；无效/离线时隐藏当前 Marker，仅以灰色圆点显示“上次有效位置（历史）”；图例和状态浮层；保留 Leaflet attribution；
  - `mapReady` 握手、`gpsState`/`gpsUpdate`/`track`/`fitTrack`/`goCurrent` 消息处理；首次自动 fit 一次，后续不抢用户视角。
- `qt_client/src/ui/main_window.cpp/.h`、`qt_client/src/main.cpp`
  - 侧边导航末尾追加“宠物定位”，原页面索引 0~5 保持不变；`--page` 支持 `6`，边界 `qBound(0, ..., 6)`；
  - `m_stack` 增加 `GpsPage`，连接 GPS 服务信号由页面自身完成。
- `qt_client/CMakeLists.txt`
  - 加入 `GpsRepository`、`GpsService`、`GpsPage`、`WebView2MapWidget`；
  - 添加 WebView2 include 路径、MinGW 兼容编译定义与 Windows 系统库，构建后复制 `WebView2Loader.dll` 和 `resources/gps` 到可执行目录。
- `qt_client/resources/style.qss`
  - 增加地图错误面板/文字样式。

### 3.5 未修改内容

- `firmware/SmartPet/` 与 `firmware/SmartPetGps/` 未修改、未构建烧录；
- `common/protocol.*`、`common/protocol_codec.cpp` 保持阶段三实现未改动；
- 原环境服务、控制/喂养业务、模拟器源码未做 GPS 扩展（阶段五范围）；
- 根目录 `README.md` 保持删除，不恢复；
- 未执行 Git commit/push。

---

## 4. 自动化测试结果

| 测试 | 结果 | 日志 |
|---|---|---|
| 完整 CMake 构建 | 退出码 0 | `build/gps_stage4_build.log` |
| `ctest`（4 项） | **4/4 PASS**（0.02s/0.02s/0.12s/5.76s） | `build/gps_stage4_ctest.log` |
| `tst_protocol` | **59 passed, 0 failed, 0 skipped** | `build/gps_stage4_tst_protocol.txt` |
| `tst_auto_policy` | **5 passed, 0 failed, 0 skipped** | `build/gps_stage4_tst_auto_policy.txt` |
| `tst_database` | **11 passed, 0 failed, 0 skipped** | `build/gps_stage4_tst_database.txt` |
| `tst_integration` | **9 passed, 0 failed, 0 skipped** | `build/gps_stage4_tst_integration.txt` |
| 旧环境固件协议 C 回归（`scripts/test_smartpet_protocol.ps1`） | **checks=8493 failures=0, RESULT: PASS** | `build/smartpet_protocol_test.log` |

### 4.1 数据库测试新增覆盖

`tst_database.cpp` 新增并通过：

- `gpsSchemaMigrationAndRepository`：
  - 校验 `gps_location` 表、两个索引、`schema_version` 最大版本 2；
  - 校验 `initializeSchema()`/`migrateSchema()` 重复执行幂等；
  - 无效样本（`valid=false`、纬度 91、经度 -181、未知来源、空设备 ID）全部拒绝且不写库；
  - 有效样本按设备/接收时间查询、`latestValid()`、时间范围过滤、limit、重复坐标保留、其他设备隔离；
  - 特别验证 `(0,0)` 合法有效坐标可写入并按 `received_at` 排序。
- `legacyV1DatabaseMigratesWithoutDataLoss`：
  - 在临时数据库创建含宠物、喂养计划、喂食器状态、环境样本、设备状态、设置的完整旧数据后，删除 `gps_location` 与版本 2 记录模拟 v1 旧库；
  - 重新打开并迁移后校验上述旧数据字段/行数完全保留、新表/索引/版本 2 就绪、可写入 GPS 新样本；
  - 再次初始化/迁移后旧数据与 GPS 数据保持不变、版本 2 不重复。
- `deviceStateAndLogs` 增补：持久化 `gps_tracker` 即使旧数据快照带 feeder 字段，加载后仍强制 `hasFeeder=false`、容量/余量归零。

### 4.2 集成测试新增覆盖

`tst_integration.cpp` 新增 `gpsDeviceIsolationPersistenceAndReconnect`，与现有环境模拟器同时连接真实 TCP loopback：

- 旧环境设备发送 `gps` 消息被拒绝（协议日志记录 `非 gps_tracker`），不进入 GPS 历史和 GpsService，环境主设备/遥测不改变；
- GPS `gps_tracker` hello 后：`hasFeeder=false`、容量/余量 0，环境主设备仍为 `sim-hub-001`，喂食器仍为环境设备，`sendCommand` 对 GPS 拒绝；
- 有效 GPS 消息：GpsService 当前坐标/最近有效坐标更新，`gps_location` 入库 1 条，`mapStateMessage` 含 `type=gpsState` 与 track，`mapUpdateMessage` 含当前经纬度；
- 无效 `no_fix`：当前 `valid=false`、当前坐标清零，最近有效坐标/历史条数不变；地图更新消息 `valid=false` 且不含当前 `latitude/longitude`，只保留 `last_valid_*`；
- 重复 seq 被忽略（即使载荷是有效坐标也不改变状态/历史）；
- 畸形 GPS（纬度 95）被协议层拒绝并记录 `protocol/error` 日志，不改变 GPS 状态/历史，不产生 `telemetryRejected` 或环境 `sensor_anomaly` 告警；
- 后续有效点正常入库，轨迹按接收时间升序；TCP 断开后 GPS 离线、当前坐标清零、历史保留、地图离线载荷无当前坐标；主设备/喂食器不变；
- 新 TCP 会话 seq 从 1 重新开始：hello 后仅恢复 `searching`、不恢复实时有效坐标，收到新 `gps` 后重新有效；`last_valid` 仍保留；
- 心跳超时离线：GPS `online=false, valid=false`，传输仍连接，历史保留；收到新 heartbeat 恢复在线但仍需新 `gps` 消息才有效；随后有效点继续入库；
- 新建 `GpsService` 重新 `reload()` 可从 SQLite 恢复最近有效坐标为历史；新建 `DeviceService` 从持久化加载时主设备仍选择环境设备、GPS 仍非喂食器；
- GPS 断线/超时未产生以 GPS device_id 为目标的 `device_offline` 报警，`telemetryRejected` 计数为 0。

### 4.3 原有回归

- `tst_protocol` 59 项（阶段三 GPS 协议 + 旧协议）全部通过；
- `tst_database` 原 7 个测试逻辑全部保留并通过；
- `tst_integration` 原环境握手/遥测/控制、自动策略、喂养/补粮/失败、定时喂养、超时离线重连、畸形遥测测试全部通过；
- 旧环境固件协议 C 测试 8493 项检查 0 失败。

---

## 5. 软件 UI 冒烟验证（localhost 模拟 GPS，无硬件）

脚本：`build/gps_stage4_ui_smoke.ps1`（仅临时验证脚本，属于 `/build` 下本地产物，不进入仓库源码/固件）

- 启动 `smartpet_client.exe --data-dir <临时目录> --host 127.0.0.1 --port 45817 --page 6 --no-scheduler`；
- 通过本机 TCP 模拟 `gps_tracker` 设备发送 hello + 4 个有效 GPS 点，随后发送无效 `searching`，最后断开连接；
- 结果日志 `build/gps_stage4_ui_smoke_run.log` / `build/gps_stage4_ui_smoke/client_stderr.log`：
  - WebView2Loader 加载成功，Runtime `159.0.4402.78`；
  - `CreateCoreWebView2EnvironmentWithOptions` / `CreateCoreWebView2Controller` 返回 `0x00000000`；
  - `SetVirtualHostNameToFolderMapping`、`Navigate https://smartpet.local/map.html` 成功，`NAVIGATION_COMPLETED success=true`；
  - JS 发送 `{"type":"mapReady","href":"https://smartpet.local/map.html"}`；
  - Qt 收到 `mapReady` 后发送含当前快照 + 历史 `track` 的 `gpsState`，随后按每个有效点发送 `gpsUpdate` 与 `track`；
  - 无效消息发送 `gpsUpdate`：`online=true, valid=false, fix_status=searching`，无当前 `latitude/longitude`，保留 `last_valid_*`；
  - 断开后发送 `gpsUpdate`：`online=false, valid=false`，无当前坐标，保留历史坐标；
  - 关闭窗口后日志出现 `CLOSED_AND_RELEASED`，2.5 秒后残留 WebView2 进程数 **0**。
- 本地截图（仅保存在 `build/`，未上传）：
  - `build/gps_stage4_ui_smoke/smartpet_gps_valid.png`：内嵌地图显示 OSM 底图、蓝色当前 Marker、蓝色历史轨迹 Polyline、OSM 署名、4 条历史记录；仅 GPS 在线时顶栏环境主设备仍为“未连接设备”、储粮 `--`，说明 GPS 未抢占环境主设备；
  - `build/gps_stage4_ui_smoke/smartpet_gps_invalid.png`：定位状态“搜索卫星 · 当前无有效坐标”，当前经纬度 `--`，地图隐藏当前蓝色 Marker，仅保留灰色“上次有效位置（历史）”圆点，历史表保留 4 点；报警徽章为 0；
  - `build/gps_stage4_ui_smoke/smartpet_gps_offline.png`：设备离线、`TCP 连接断开` 提示，当前坐标 `--`，灰色历史点保留，历史表保留，未产生 GPS 离线环境报警。

说明：截图浏览器背景是测试机桌面其他窗口，仅作为本地冒烟证据；阶段四交付代码不依赖这些本地截图或验证脚本。

---

## 6. 遗留问题与未执行项（不虚报）

1. **阶段五未开始**：`device_simulator` 尚未加入正式 GPS 模拟角色/配置和阶段五完整软件测试清单；本次仅用临时 PowerShell TCP 客户端做软件验证。未修改模拟器源码，符合“不进入阶段五”。
2. **阶段六不得视为通过**：未连接 BearPi、未烧录、未操作 COM/GPIO/UART/天线；真实 GPS 固件联调仍为 `BLOCKED`，本次所有 GPS 数据均为 `source=simulation` 的软件模拟消息。
3. **WebView2 异常路径**：已实现本地页面缺失/loader 缺失/Runtime 缺失/导航失败错误面板与“重试地图”，但本次未在移除 Runtime 的目标机上做端到端实测；目标机器需确认安装 WebView2 Evergreen Runtime。
4. **OSM 网络依赖**：底图瓦片需联网；本机冒烟能够访问 `tile.openstreetmap.org` 并显示署名；无网络时底图瓦片不显示但页面/坐标/轨迹/历史表仍可用。未实现离线瓦片或批量下载，符合 OSM Tile Usage Policy。
5. **高 DPI/长时间稳定性**：本次未做极端 DPI、多显示器缩放、长时间 WebView2 稳定性压力测试；PoC 已验证基础缩放，阶段四冒烟在 Release 构建下通过。
6. **旧数据库样本**：迁移测试使用临时数据库 fixture 模拟 v1（真实旧表结构 + 代表性数据）完成升级验证，未对任何真实用户 `smartpet.db` 执行迁移操作。
7. **报告与上传**：本报告及阶段四源码均在本地工作区；按约束未提交/推送 Git，未上传 GitHub。

---

## 7. 阶段四审核建议

1. 审核 `DeviceService`/`GpsService`/`ControlService` 的隔离边界和 GPS 消息语义；
2. 审核 `gps_location` 版本 2 迁移与 `GpsRepository` 查询规则；
3. 审核 `WebView2MapWidget` / `GpsPage` / `map.js` 的 `mapReady` 握手与无效/离线地图状态；
4. 阶段四已停止，未进入阶段五；如审核通过后再另行授权阶段五模拟器扩展和完整软件测试。
