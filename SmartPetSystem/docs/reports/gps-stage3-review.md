# GPS 阶段三验收报告：TCP JSON 协议扩展

- 日期：2026-12-27
- 工程路径：`E:\yuwans QT\SmartPetSystem`
- 执行范围：仅执行 GPS 阶段三 TCP JSON 协议扩展；完成后停止，未进入阶段四及后续阶段。
- 依据资料：
  1. `SmartPetSystem_GPS功能扩展工程任务书.md`（阶段 3）
  2. `docs/reports/gps-stage1-implementation-plan.md`（步骤 C、第 6 节 GPS 协议草案、第 7 节 Qt 边界）
  3. 现有 `common/protocol.h/.cpp`、`common/protocol_codec.cpp`、`common/time_utils.cpp`、`docs/protocol.md`
  4. 步骤 A/B 验收报告（坐标来源、`GpsData` 语义与可信 UTC 时间戳规则）
- 执行边界：只修改公共协议、协议测试、协议文档和本报告；未修改 `qt_client/`、`device_simulator/`、数据库、地图、`firmware/SmartPet/` 或 `firmware/SmartPetGps/`；未烧录、未操作硬件；未执行 Git commit/push；保留原有工作区修改和用户删除的根目录 `README.md`。

---

## 1. 本步骤完成情况

- [x] 在公共协议模型中新增 `GpsData` 结构及 `validateGpsPayload()` 独立校验函数。
- [x] `protocol_codec.cpp` 设备消息 `allowedTypes` 增加 `"gps"`，并在独立分支调用 `validateGpsPayload()`；GPS 不进入 `validateTelemetryPayload()`。
- [x] `validateHelloPayload()` 角色白名单新增 `gps_tracker`，兼容其默认占位 `state` 快照；原有 `all_in_one`/`environment_hub`/`feeder` 与未知角色拒绝语义保持不变。
- [x] GPS payload 支持 `valid`、`status`、`latitude`、`longitude`，并可选兼容 `altitude_m`、`satellites`；当前 GPS 固件不提供高度/卫星数时省略，不得伪造。
- [x] 严格校验经纬度有限数值与范围、状态与有效标志一致性、无效定位不携带数值坐标；`(0,0)` 在 `valid=true,status=fixed` 时允许；有效性不通过坐标是否为零判断。
- [x] 沿用现有 `smartpet/1.0` 信封、LF 分帧、`seq` 正整数规则、`source` 规则和带时区 ISO-8601 `timestamp` 校验；未修改 TCP/分帧/旧消息字段语义。
- [x] 协议文档 `docs/protocol.md` 增加 GPS 消息/角色/字段/坐标单位/时间戳/兼容性说明，并明确历史环境固件 `1970-...` uptime 形式时间戳继续兼容、GPS 固件使用可信 UTC 且未同步时不伪造。
- [x] 增加 GPS 协议测试和旧协议回归测试；Qt `tst_protocol` 59 项通过，环境固件协议 C 测试 8493 项通过，完整 CMake 构建和现有 4 组测试通过。
- [ ] Qt `DeviceService` 的 GPS 分发、`GpsService`、数据库持久化与页面展示属于阶段四，本步骤未实现（NOT RUN，符合范围限制）。

## 2. 修改/新增文件清单

### 2.1 修改文件

| 文件 | 修改内容 |
|---|---|
| `common/protocol.h` | 新增 `GpsData` 结构体与 `validateGpsPayload()` 声明 |
| `common/protocol.cpp` | 实现 `validateGpsPayload()`；`validateHelloPayload()` 增加 `gps_tracker` 角色白名单 |
| `common/protocol_codec.cpp` | `allowedTypes` 增加 `"gps"`；新增独立 `gps` 校验分支 |
| `tests/tst_protocol.cpp` | 新增 GPS 有效/无效/(0,0)/边界/缺字段/未知状态/可选字段/`gps_tracker` hello/时间戳信封/旧时间戳兼容测试 |
| `docs/protocol.md` | 增加阶段三 GPS 协议、角色、字段、坐标单位、时间戳与兼容边界说明；更新测试对应说明 |

### 2.2 新增文件

| 文件 | 用途 |
|---|---|
| `docs/reports/gps-stage3-review.md` | 本阶段三验收报告 |

### 2.3 明确未修改

- `firmware/SmartPet/`、`firmware/SmartPetGps/`：未修改（`git diff --name-only -- firmware/SmartPet firmware/SmartPetGps` 为空）。
- `qt_client/`（含 `DeviceService`、数据库访问、UI）、`device_simulator/`、SQLite schema、地图/WebView2/Leaflet：未修改。
- 原有环境协议 C 实现 `firmware/SmartPet/network/smartpet_protocol.c`：未修改，仅用于旧协议回归测试。
- 现有公共协议 `hello/heartbeat/telemetry/ack/status/event` 字段、严格校验规则和命令解析逻辑未改变；只增加 GPS/角色扩展。
- 根目录 `README.md` 保持用户删除状态，未恢复。

### 2.4 测试/构建产物（`.gitignore` 忽略的 `build/`）

- `build/gps_stage3_tst_protocol.log`：Qt `tst_protocol` 详细测试日志（59 项通过）。
- `build/smartpet_protocol_test.log`：环境固件旧协议 C 测试日志（8493 项通过）。
- `build/tests/tst_protocol.exe`：CMake 重新构建的协议测试可执行文件。
- 完整 CMake 构建更新了 `build/` 下原有 Qt/模拟器/测试产物；未新增仓库源码文件。

## 3. 协议实现与校验规则

### 3.1 公共信封与分帧

沿用现有 TCP 连接、UTF-8 JSON 单行 LF 分帧、`protocol="smartpet/1.0"`、`device_id`、`msg_type`、正整数 `seq`、带时区 ISO-8601 `timestamp`、`source` 及 `payload` 对象规则；未修改 `message_framer.cpp`、`encodeJsonLine()` 或事务/序号相关逻辑。

- `gps` 为设备侧允许的新 `msg_type`；不携带 `request_id`，不需要业务 ACK（沿用阶段一草案）。
- 新 TCP 会话 `seq` 从 1 开始递增、重复/乱序消息由阶段四 Qt 分发层按现有规则处理；协议层只保留现有正整数/整数字段校验。
- `source` 继续只接受 `hardware`/`simulation`；当前 GPS 固件发送 `hardware`，阶段五模拟器可使用 `simulation`。
- `timestamp` 继续要求合法带时区 ISO-8601 字符串；阶段三不改变公共信封时间格式校验（详见 3.4）。

### 3.2 `GpsData` 与 `validateGpsPayload()` 规则

`common/protocol.h` 新增：

```cpp
struct GpsData
{
    bool valid = false;
    QString status;              // fixed | searching | no_fix | unavailable
    double latitude = 0.0;       // 十进制度 [-90, 90]，仅 valid=true 有效
    double longitude = 0.0;      // 十进制度 [-180, 180]，仅 valid=true 有效
    bool hasAltitudeM = false;   // 可选；当前 GPS 固件不提供时省略
    double altitudeM = 0.0;
    bool hasSatellites = false;  // 可选；当前 GPS 固件不提供时省略
    int satellites = 0;
};
```

`validateGpsPayload()` 校验规则：

1. `valid` 必填且必须为布尔值；不是布尔值/缺失 → 拒绝（错误信息 `gps.valid 必须是布尔值`）。
2. `status` 必填且必须为字符串；只允许 `fixed`、`searching`、`no_fix`、`unavailable`。
3. `valid=true`：
   - `status` 必须为 `"fixed"`；
   - `latitude`、`longitude` 必须存在且为有限数值（`std::isfinite`），否则拒绝；
   - 纬度范围 `[-90, 90]`、经度范围 `[-180, 180]`，越界拒绝；
   - **不禁止 `(0,0)`**：只要状态为 `fixed`/`valid=true`，`(0,0)` 是合法坐标（对应步骤 A/B 已经修正的语义）；协议不通过“坐标是否为零”判断有效定位。
4. `valid=false`：
   - `status` 只能为 `searching`、`no_fix`、`unavailable`；`fixed` 或未知状态拒绝；
   - `latitude`、`longitude` 必须省略或为 JSON `null`；若携带数值字段则拒绝，防止旧坐标/无效坐标被当作当前有效位置；
   - `altitude_m`、`satellites` 同样只允许省略或 `null`；非 null 数值拒绝。
5. 可选字段（仅 `valid=true` 时接受非 null 值）：
   - `altitude_m` 若存在且非 null，必须为有限数值（单位米）；不接受字符串等类型；
   - `satellites` 若存在且非 null，必须为 `[0, 1024]` 内整数（`std::floor` 相等）；负数、小数、字符串、越界拒绝；
   - 当前 GPS 固件没有可靠海拔/卫星数来源，发送时省略这两个字段；协议支持可选字段不代表要求设备伪造或提供它们，`GpsData.hasAltitudeM/hasSatellites` 默认为 `false`。
6. 校验成功时若提供 `out` 则完整输出 `GpsData`；失败时设置中文 `error` 信息并返回 `false`。

### 3.3 `gps` 独立解码与 `gps_tracker` 角色

- `common/protocol_codec.cpp` 的设备侧 `allowedTypes` 增加 `QStringLiteral("gps")`，对应分支调用 `validateGpsPayload(payload, nullptr, &semanticError)`；失败返回 `INVALID_PAYLOAD`，不关闭 TCP 连接。
- GPS 不调用 `validateTelemetryPayload()`，也不复用温度/湿度/光照字段；测试中验证了同一 GPS payload 通过 `validateGpsPayload()` 但会被 `validateTelemetryPayload()` 拒绝，确认解析路径独立。
- `validateHelloPayload()` 角色白名单由 `all_in_one`/`environment_hub`/`feeder` 扩展为包含 `gps_tracker`；GPS hello 使用 `role="gps_tracker"`、`capabilities=["heartbeat","gps"]`、默认占位 `state`（`mode:"manual"`、`light_on:false`、`motor_on:false`、8 项默认 thresholds、`feeder:{present:false,capacity_g:0,stock_g:0}`）可通过现有 `DeviceSnapshot::fromJson()`；未知角色仍被拒绝。
- 阶段三只完成公共协议识别/校验；Qt `DeviceService` 的 `gps` 分发、`gps_tracker` 主设备隔离、`hasFeeder` 修正、`GpsService`、数据库/页面留阶段四，未修改 Qt。

### 3.4 时间戳可信来源规则与旧兼容

- 公共信封 `timestamp` 仍由 `common/time_utils.cpp` / `protocol_codec.cpp` 校验为带明确时区（`Z` 或 `±HH:MM`）的 ISO-8601，格式校验保持原样。
- 阶段三文档明确 GPS 语义：GPS 固件不得把 `uptime_ms` 当 Unix UTC，也不得伪造日期；当前 GPS 固件使用步骤 A/B 中通过校验的 RMC A UTC 日期/时间（`ddmmyy`/`hhmmss[.sss]`）加单调时钟推进，尚未获得可靠 UTC 时推迟 TCP 上报而不发送伪 UTC。`heartbeat.payload.uptime_ms` 仅表示开机毫秒，不是 `timestamp`。
- 旧设备兼容：阶段二环境固件无 RTC/NTP，历史上仍沿用 `1970-01-01T...+uptime` 形式时间戳；为了不破坏既有环境设备、Qt 记录/展示逻辑，公共协议继续接受任意格式合法的带时区 ISO-8601 字符串，不增加硬性年份/来源校验。该历史时间不是真实墙钟，Qt 记录/展示仍以 `received_at` 为准；阶段三未修改环境固件。
- 测试覆盖 GPS 真实 UTC 时间戳消息接受、GPS `timestamp` 缺失/无时区/数值类型拒绝（`INVALID_FIELD`），以及旧环境 `telemetry` 的 `1970-01-01T00:00:03.000Z` 仍被接受（兼容回归）。

### 3.5 坐标单位、范围与转换核对

- 协议字段 `latitude`/`longitude` 均为**十进制度（decimal degrees）**，不是 NMEA 原始 `ddmm.mmmm`/`dddmm.mmmm`，也不是弧度。
- 步骤 A UART/NMEA 模块已核对真实 SDK/驱动实现：`ddmm.mmmm` 转 `deg + minutes/60`，`dddmm.mmmm` 同理，`N`/`E` 为正、`S`/`W` 为负；步骤 B 的 `gps_protocol_build_gps()` 直接输出该十进制度 `double`；协议层只校验范围/类型，不重复转换原始 NMEA。
- 范围：纬度 `[-90, 90]`、经度 `[-180, 180]`；`(0,0)` 按 `valid=true/status=fixed` 接受（有专门测试）；`valid=false` 时不接受数值坐标，避免把 0,0 或旧坐标作为有效当前位置。
- SDK `E53ST1Data` 仅提供经纬度 float、无可靠性标志/海拔/卫星数；阶段 A/B 明确第一版不实现海拔/卫星数，协议因此将其作为可选字段而非必填/伪造项。

## 4. 测试用例与结果

### 4.1 Qt 公共协议测试（实际 PASS）

构建命令：

```powershell
cmake --build build --target tst_protocol
```

结果：`cmake_build_tst_protocol_exit=0`。运行：

```powershell
build\tests\tst_protocol.exe -o build\gps_stage3_tst_protocol.log,txt
```

实际结果：**`Totals: 59 passed, 0 failed, 0 skipped, 0 blacklisted, 3ms`**（退出码 0）。

新增/覆盖测试：

| 测试 | 结果 | 覆盖内容 |
|---|---|---|
| `decodesValidGpsMessage` | PASS | 有效 `fixed` 消息 `gps` 解析；`GpsData` 字段提取；`(0,0)` 合法；`searching/no_fix/unavailable` 无效定位（经纬度 null/省略）解析；可选 `altitude_m`/`satellites`；确认 GPS payload 无法通过 telemetry 校验器（独立路径） |
| `validatesGpsHelloRole` | PASS | `role="gps_tracker"` + `capabilities=["heartbeat","gps"]` + 默认占位 state 通过 hello 校验；未知角色仍拒绝 |
| `legacyUptimeTimestampRemainsAccepted` | PASS | 旧环境 `telemetry` 使用 `1970-01-01T00:00:03.000Z` 仍可解码（旧设备兼容） |
| `rejectsInvalidGpsPayloads`（21 行数据） | PASS | `valid` 缺失/类型错误；`status` 缺失/未知；`valid=true` 配 `searching`；`valid=false` 配 `fixed`/未知；经度/纬度缺失、超上/下界、字符串/null；无效状态携带数值经纬度；无效状态携带 altitude/satellites；altitude 类型错误；satellites 负数/小数/字符串/过大（1025）；全部返回 `INVALID_PAYLOAD` 且带错误信息 |
| `gpsTimestampEnvelopeValidation` | PASS | GPS 消息合法时间戳通过；缺失 `timestamp`、无时区字符串、数值类型时间戳均返回 `INVALID_FIELD` |
| 原有协议测试（framing、telemetry、命令、ACK、快照、阈值等） | PASS | 全部保留并通过，无回归 |

### 4.2 环境固件旧协议回归（实际 PASS）

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\test_smartpet_protocol.ps1
```

实际结果：**`checks=8493 failures=0`、`RESULT: PASS`**；日志 `build/smartpet_protocol_test.log`。该测试使用未修改的 `firmware/SmartPet/network/smartpet_protocol.c`、`business_logic.c` 和旧协议测试，验证环境消息/命令/ACK/分帧旧兼容不受阶段三影响。

### 4.3 完整构建与现有测试回归（实际 PASS）

- `cmake --build build --parallel 4`：退出码 0；`smartpet_common`、Qt 客户端、模拟器、4 个测试目标均编译/链接成功。
- `ctest --test-dir build --output-on-failure`（`QT_QPA_PLATFORM=offscreen`）：
  - `tst_protocol` PASS
  - `tst_auto_policy` PASS
  - `tst_database` PASS
  - `tst_integration` PASS
  - **4/4 passed, 0 failed**。

### 4.4 PASS / FAIL / BLOCKED / NOT RUN 状态

| 验证项 | 状态 | 说明 |
|---|---|---|
| 公共协议新增 GPS 类型/字段校验及 `gps_tracker` 角色 | **PASS** | 代码实现并经 `tst_protocol` 59 项覆盖 |
| GPS 独立解析、不误走 telemetry | **PASS** | `protocol_codec.cpp` 独立分支 + 测试验证 telemetry 校验拒绝 GPS payload |
| 坐标单位/范围/`(0,0)`/无效不携带数值坐标校验 | **PASS** | 协议测试覆盖；单位与转换依据步骤 A/B 源码/审计 |
| 时间戳信封校验与旧环境时间戳兼容 | **PASS** | GPS 时间戳缺失/无效拒绝、合法 UTC 接受、旧 `1970-...` telemetry 兼容测试通过 |
| 旧协议 C 回归 | **PASS** | 8493 项检查 0 失败 |
| 完整 CMake 构建与现有 4 组测试 | **PASS** | 构建退出码 0；ctest 4/4 通过 |
| 阶段三实现项最终 FAIL | 无 | 无最终失败项 |
| Qt `DeviceService` GPS 分发、`GpsService`、`gps_tracker` 主设备隔离/`hasFeeder`、数据库/UI 展示 | **NOT RUN** | 属于阶段四及后续，本步骤明确不修改 Qt/DB/地图 |
| GPS 模拟器发送 `gps`/`simulation`、网络与硬件端到端联调 | **NOT RUN** | 属于阶段五/六及后续；本步骤只做协议与回归测试 |
| 阶段三环境/依赖阻塞项 | 无（BLOCKED 无） | 协议层测试不依赖真实硬件/COM6，未受阻塞 |

## 5. 遗留问题

1. **Qt 尚未消费 GPS 消息（阶段四待办）**：公共协议现在接受 `msg_type="gps"` 与 `role="gps_tracker"`，但 `DeviceService`/`GpsService` 分发、主设备隔离、`hasFeeder` 修正、数据库持久化、GPS 页面和地图均未实现/未修改；当前 Qt 端到端 GPS 功能不能视为可用。
2. **协议层不能证明设备真实定位/时间来源**：`validateGpsPayload()` 只能检查 `valid`/`status` 一致性与坐标范围，无法验证设备实际来自真实卫星定位；可信 UTC 规则依赖 GPS 固件按步骤 B 约定（仅使用合法 RMC A UTC，未同步时推迟上报）。旧环境固件的 `1970-...` 时间戳继续被兼容接受，不做年份强制拒绝，以保持旧设备兼容。
3. **可选 `altitude_m`/`satellites` 无当前可靠数据源**：当前 GPS 固件明确省略这两个字段，协议按可选字段定义并做类型/范围校验（`satellites` 约定 `[0,1024]` 整数）；未来若启用必须接入可靠来源，不得用占位/默认值伪造。
4. **无 GPS 模拟器/真实网络联调**：`source="simulation"` 的 GPS 模拟器与真实 TCP/设备联调留阶段五/六；阶段三测试为纯协议/构建回归，未连接硬件或 Qt 实网。
5. **阶段四边界**：不改动 Qt 代码、数据库或地图是本次任务约束；后续接入 GPS 时需继续按阶段一/任务书处理主设备隔离、历史 `received_at` 排序、离线旧坐标不伪装实时位置等规则。
6. **`gps_tracker` hello 的 `capabilities` 校验**：现有 `validateHelloPayload()` 原本不校验 `capabilities` 数组，阶段三未额外改变既有 hello 校验语义；仅增加角色白名单。若后续需要强制 GPS 能力字段，应在阶段四/协议评审统一约定。

## 6. Git 状态（未提交、未推送）

- 分支：`main`
- HEAD：`c958186d90b5974eeca4a78cee9937d06c7a78ba`（与本阶段开始前一致）。
- 未执行 `git commit`、`git push`、`git reset`、`git checkout`、`git clean` 或暂存操作；`git diff --cached --name-only` 为空。
- 本阶段修改的已跟踪文件：`common/protocol.h`、`common/protocol.cpp`、`common/protocol_codec.cpp`、`tests/tst_protocol.cpp`；更新的原有未跟踪文件：`docs/protocol.md`；新增未跟踪报告：`docs/reports/gps-stage3-review.md`。
- 既有工作区修改/删除（`.gitignore`、用户删除的 `README.md`、`device_simulator/...`、`qt_client/...`、`scripts/run_*.ps1` 等）保持原样；`firmware/SmartPet/` 与 `firmware/SmartPetGps/` 本阶段未修改。
- 本报告未上传 GitHub，符合“不提交或推送 Git”的约束。
