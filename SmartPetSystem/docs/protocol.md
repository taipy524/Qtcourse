# 智能宠物喂养与环境监测系统通信协议（阶段二固件实现 + 阶段三 GPS 协议扩展）

本文档记录阶段二第五小节 BearPi-HM Nano 2 环境固件实际实现的网络协议与行为，以及阶段三在 `common/protocol.*` / `protocol_codec.cpp` 中新增的 GPS 消息协议与角色校验。协议版本仍为 `smartpet/1.0`；阶段三不修改 Qt 界面/数据库/设备分发逻辑，也不修改 `firmware/SmartPet/` 或 GPS 固件。

## 1. 传输与分帧

- 传输：IPv4 TCP；BearPi 为 Client，Qt 为 Server。默认服务器 `192.168.88.1:45678`，均可在 `smartpet_config.h` 中覆盖。
- 分帧：每条消息为一个 UTF-8 JSON 对象，以单个 `\n` 结束；接收端兼容并裁剪每行首尾的空格、`\t`、`\r`。
- 固件单帧上限：`4096` 字节（不含行尾 `\n`）。超过上限的当前行被丢弃并忽略至下一个 `\n`，随后自动恢复解析；不发送错误应答。Qt 阶段一解析器允许更大帧，但正常协议消息均远小于本上限。
- 粘包/拆包：固件按字节累积，支持一次 `recv` 多帧、单帧跨多次 `recv`、空行和仅含空白的行（忽略）。
- 兼容性：Qt 发送的命令不带 `seq`/`source`；设备发送的消息均带 `seq`/`source="hardware"`。
- 严格解析：cJSON 解析后必须完整消费整行（只允许行尾空白），拒绝尾随垃圾、嵌入 NUL 和多余内容；`command`/`request_id`/`device_id` 字段上限均为 128 字节。

## 2. 设备消息信封

设备 → Qt 的公共字段：

| 字段 | 类型 | 说明 |
|---|---|---|
| `protocol` | string | 固定 `"smartpet/1.0"` |
| `device_id` | string | 1~128 非空白字符，来自 `SMARTPET_DEVICE_ID`，同一 TCP 会话恒定 |
| `msg_type` | string | `hello` / `heartbeat` / `telemetry` / `gps` / `ack` / `status` / `event` |
| `seq` | number | 正整数；每个新 TCP 会话从 1 开始严格递增，新消息不复用旧序号 |
| `timestamp` | string\|null | 正常为 ISO-8601 UTC 字符串；仅 `gps_tracker` 在 UTC 未同步时允许 `null`（须同时 `time_synced:false`），见“时间戳说明” |
| `time_synced` | boolean | 可选 GPS 扩展：`false` 表示未同步时间（仅 GPS `hello/heartbeat/无效 gps`），获得真实 UTC 后为 `true`；环境设备省略此字段并保持原 ISO 时间戳校验 |
| `source` | string | 固定 `"hardware"`（Qt 据此区分真实设备与模拟器） |
| `request_id` | string | 仅 `ack` 携带，原样回显被应答命令的 `request_id` |
| `payload` | object | 消息体 |

### 时间戳说明

- 公共信封 `timestamp` 正常情况下必须是带明确时区（`Z` 或 `±HH:MM`）的 ISO-8601 字符串；`common/time_utils.cpp` 与 Qt 解析器按此格式校验。Qt 历史/图表仍以收到消息时记录的 `received_at` 作为排序/展示时间。
- **阶段三/阶段六 GPS 规则（可信 UTC 与冷启动兼容）**：GPS 设备不得把 `uptime_ms` 当 Unix UTC，也不得伪造日期。获得合法 RMC A 后，GPS 固件以 RMC A 的 UTC 日期/时间（`ddmmyy`/`hhmmss[.sss]`）建立基准并用单调时钟推进，报文携带真实 ISO UTC `timestamp` 与 `time_synced:true`。
- **GPS 未同步扩展（阶段六方案 A）**：仅在 GPS 连接通过 `role="gps_tracker"` 的 `hello` 建立会话后，首次合法 RMC A 之前允许发送显式未同步信封：`"timestamp": null` 且 `"time_synced": false`，仅限 `hello`（role 必须为 `gps_tracker`）、`heartbeat` 和 `gps`；其中未同步 `gps` 只允许 `valid:false`（`searching`/`no_fix`/`unavailable`，不得携带坐标）。缺失 `time_synced`、`time_synced:true` 配 null、`time_synced:false` 配真实/伪造时间串、未同步 `gps valid=true`、或非 `gps_tracker` 会话使用该信封均按 `INVALID_FIELD`/`INVALID_PAYLOAD` 拒绝。环境设备消息不使用该扩展，仍必须提供合法 ISO 时间戳。`heartbeat.payload.uptime_ms` 仅是开机毫秒，不是 `timestamp`。
- **旧设备兼容**：阶段二环境固件没有 RTC/NTP，仍可能发送历史上由 uptime 派生的 `1970-...` 形式 `timestamp`（例如 `1970-01-01T00:00:12.345Z`）；为保持旧设备消息兼容，公共协议层继续接受任意格式合法的带时区 ISO-8601 字符串，不做硬性年份校验；该时间不代表真实墙钟，Qt 仍以 `received_at` 记录/展示。阶段六不修改环境固件，也不允许 GPS 发送 `1970-...` 伪时间。

## 3. Qt → 设备命令

信封字段：`protocol`、`device_id`、`msg_type="command"`、`request_id`、`timestamp`、`payload{command, params}`。

固件校验规则（与 `common/protocol.cpp` 字段/范围一致）：

1. 行先经 cJSON 严格解析；JSON 无效、非对象直接忽略。
2. `protocol` 必须为 `smartpet/1.0`；`device_id` 必填、非空白、≤128 字符且必须等于本机配置，否则忽略。
3. `msg_type` 必须为 `command`；`timestamp` 必须是合法 ISO-8601（`Z` 或 `±HH:MM` 时区）；`payload` 必须为对象；`request_id` 必填、非空、≤128 字符。
4. 信封不合法（`INVALID_JSON`/`NOT_OBJECT`/`UNSUPPORTED_PROTOCOL`/`MISSING_FIELD`/`INVALID_FIELD`/`UNSUPPORTED_MESSAGE`/`INVALID_PAYLOAD`/`DEVICE_MISMATCH`）时仅记录 `[NET][RX] frame rejected error=...` 并忽略，不执行、不 ACK（无法可靠定位请求）。
5. 信封合法后按 `payload.command` 校验 `payload.params`：
   - 已知命令但参数缺失/类型错误/越界 → `paramsValid=false`，仍返回 `ack`：`success=false`、`status="rejected"`、`error_code="INVALID_PARAMS"`，`error_message` 给出原因。
   - 未知命令 → `UNKNOWN_COMMAND`（`rejected`），不因未知命令阻断后续帧。
   - `params` 非对象对任何命令均视为参数无效；未知命令仍优先返回 `UNKNOWN_COMMAND`。

### 命令表

| `command` | `params` | 成功执行条件 | 失败错误码 |
|---|---|---|---|
| `set_mode` | `{"mode":"auto"|"manual"}` | 写入业务服务模式，返回状态快照 | `INVALID_PARAMS` |
| `set_light` | `{"on":true|false}` | 仅 `MANUAL` 模式；GPIO9 输出成功且确认状态更新 | `MODE_CONFLICT`（AUTO 模式拒绝）；`HARDWARE_ERROR`（GPIO 失败，确认状态不变） |
| `set_motor` | `{"on":true|false}` | 仅 `MANUAL` 模式；GPIO11 输出成功且确认状态更新 | `MODE_CONFLICT`；`HARDWARE_ERROR` |
| `set_thresholds` | `{"thresholds":{8 个数值字段}}` | 8 字段齐全、有限、范围/顺序/回差合法；保存后从下一有效采样生效 | `INVALID_PARAMS` |
| `feed` | `{"weight_g":number}` | 参数须 `0 < weight_g <= 5000`；本硬件无投喂器 | 参数合法返回 `NO_FEEDER`（`rejected`）；参数非法 `INVALID_PARAMS` |
| `refill` | `{"amount_g":number}` | 参数须 `0 < amount_g <= 5000`；本硬件无投喂器 | 参数合法返回 `NO_FEEDER`（`rejected`）；参数非法 `INVALID_PARAMS` |
| `set_feeder_auto` | `{"enabled":boolean,"threshold_g":number,"add_g":number}` | 仅独立 `role="feeder"` 模拟设备支持；阈值/补粮量须在 `(0, 5000]` 且不超过投喂器容量 | 非 feeder 返回 `UNKNOWN_COMMAND`；超容量等返回 `INVALID_PARAMS` |

阈值 8 字段：`temp_low_c` / `temp_high_c` / `temp_hysteresis_c` / `humidity_low_pct` / `humidity_high_pct` / `humidity_hysteresis_pct` / `light_on_below_lux` / `light_off_above_lux`。校验：温度 `-40 <= low < high <= 80`，回差 `0 <= hyst < high-low`；湿度 `0 <= low < high <= 100`，回差 `0 <= hyst < high-low`；光照 `0 <= on_below < off_above <= 200000` 且 `off_above - on_below >= 1`。固件以 `float` 保存并以 3 位小数回报阈值；若输入更多小数，回报为固件存储精度。

### 命令执行、ACK 与状态

- 命令在专用网络任务中同步执行，无异步完成队列；执行完成后依次发送 `ack` 和（成功时）`status`。Qt `CommandManager` 负责命令超时、待应答表与离线拒绝；固件不接收离线命令，也不在重连后补执行断线前命令。
- 成功：`ack.payload = {command, success:true, status:"completed", error_code:"", error_message:"", result, state}`。`result`：`set_mode` 为 `{mode}`；`set_light` 为 `{light_on}`；`set_motor` 为 `{motor_on}`；`set_thresholds` 为 `{thresholds}`；`feed`/`refill` 成功路径不存在（本硬件）。`state` 为执行后的完整权威快照，Qt 在 ACK 匹配后应用。
- 失败：`success:false`，`status` 为 `rejected`（参数/模式/无投喂器）或 `failed`（硬件/服务不可用），`error_code` 非空，`result:{}`，`state` 仍为未改变的当前权威快照。
- 远程 `set_light`/`set_motor` 不绕过业务层：AUTO 模式一律 `MODE_CONFLICT`，不驱动 GPIO；MANUAL 模式下执行器失败返回 `HARDWARE_ERROR`，不更新确认状态。`set_mode`/`set_thresholds` 不直接操作执行器，自动策略在下一有效采样重新评估。
- Qt 的 `set_thresholds` 非有限值、缺字段、回差/顺序非法会在 Qt 本地被拒绝；即使旁路发送，固件再次校验并返回 `INVALID_PARAMS`。

### 重复 `request_id` 与序号

- 每个 TCP 会话固定缓存最近 **8** 条成功/失败 ACK（受 BearPi RAM 限制，FIFO 覆盖；阶段一“建议 ≥512”不适用于本固件）。缓存键为 `request_id`，会话断开后清空且不跨重连持久化；长期运行应使用唯一 `request_id`。
- 同一 `request_id` 重复到达时**不重复执行**命令、不再次驱动执行器，重放原 ACK 的 `payload`（命令结果与状态快照）；为通过 Qt `DeviceService` 的入站序号检查（`seq <= lastSeq` 丢弃），重放帧使用新的单调 `seq` 和当前 `timestamp`，`request_id`、`payload`、`result`、`state` 保持不变。此行为较阶段一模拟器“原帧重发”做了兼容性修正，JSON schema 未变。
- 设备发出的每条消息（含重放 ACK、应答后的 status、遥测、心跳、事件）都占用新 `seq`；新会话重置为 1。重复 `request_id` 不是重复 `seq`；设备不会重复使用已发送的会话序号。

## 4. 设备 → Qt 消息

### hello（连接后第一条）

- 新 TCP 会话建立后发送的第一帧，使用最新业务快照。
- `payload`：`device_name`、`role="environment_hub"`、`model`、`firmware_version`、`heartbeat_interval_ms`、`capabilities=["telemetry","heartbeat","light","motor","mode","thresholds"]`、`state`。
- 无投喂器：`state.feeder = {present:false, capacity_g:0, stock_g:0}`；capabilities 不含 `feeder`。`state` 另含 `mode`（`auto`/`manual`）、`light_on`、`motor_on`、`thresholds`。
- 可选 feeder 自动补粮扩展（仅独立 `role="feeder"` 模拟器发送）：`state.feeder` 可增带 `auto_mode`（boolean）、`auto_threshold_g`（number）、`auto_add_g`（number）；旧环境固件省略这些字段时按 `false/0/0` 兼容。自动模式开启时，模拟器在余量低于 `auto_threshold_g` 时自动补入 `auto_add_g`（不超过容量），并发送 `status` 同步；Qt 通过 `set_feeder_auto` 配置规则。
- `heartbeat_interval_ms` 来自 `SMARTPET_HEARTBEAT_INTERVAL_MS`，合法范围 50~3600000，否则固件回退 2000ms。hello 本身为 `seq=1`；超时重连或断线重连建立新会话后重新从 `seq=1` 发 hello。
- 阶段三角色白名单新增 `role="gps_tracker"`（GPS 设备）：`capabilities=["heartbeat","gps"]`、`heartbeat_interval_ms` 为 GPS 设备心跳周期；`state` 仍为合法默认占位快照（`mode:"manual"`、`light_on:false`、`motor_on:false`、8 项默认 thresholds、`feeder:{present:false,capacity_g:0,stock_g:0}`），不得据此把 GPS 设备当作可控制环境执行器。Qt 的 GPS 角色显示、设备隔离与页面属于阶段四，阶段三未修改 Qt。

示例（节选）：

```json
{"protocol":"smartpet/1.0","device_id":"bearpi-hm-nano2-001","msg_type":"hello","seq":1,"timestamp":"1970-01-01T00:00:12.345Z","source":"hardware","payload":{"device_name":"SmartPet BearPi","role":"environment_hub","model":"BearPi-HM Nano 2 + E53_IA1","firmware_version":"0.5.0-stage2","heartbeat_interval_ms":2000,"capabilities":["telemetry","heartbeat","light","motor","mode","thresholds"],"state":{"mode":"auto","light_on":false,"motor_on":false,"thresholds":{"temp_low_c":10,"temp_high_c":30,"temp_hysteresis_c":1,"humidity_low_pct":25,"humidity_high_pct":70,"humidity_hysteresis_pct":5,"light_on_below_lux":150,"light_off_above_lux":300},"feeder":{"present":false,"capacity_g":0,"stock_g":0}}}}
```

### heartbeat

- 每 `heartbeat_interval_ms` 发送一次：`payload={"uptime_ms":<开机毫秒>}`。

### telemetry

- `payload={"temperature_c","humidity_pct","light_lux"}`。SHT30 与 BH1750 必须同时有效且通过范围检查才发送；任一传感器故障/恢复期间不发送遥测，避免 Qt 拒收越界遥测，改由 `event{sensor_anomaly}` 通知。
- 发送频率：由 `SMARTPET_TELEMETRY_INTERVAL_MS` 限制（默认 1000ms），仅发送更新后的新有效采样；传感器周期约 1 秒（BH1750 转换约 180ms），实际遥测周期受采样完成时刻约束。
- 合法范围：温度 `[-40, 80]` °C、湿度 `[0, 100]` %、光照 `[0, 200000]` lx。上报温度/湿度四舍五入到 0.1，光照四舍五入到整数 lux；本地控制策略仍使用未舍入的驱动采样值（含阈值/回差）。

### gps（阶段三新增）

- 独立消息类型 `msg_type="gps"`，不沿用 `telemetry` 字段或校验函数；`decodeObject` 的 `allowedTypes` 包含 `gps` 并调用 `validateGpsPayload`，校验失败返回 `INVALID_PAYLOAD`，不关闭 TCP 连接。
- 信封沿用公共字段：`protocol="smartpet/1.0"`、独立 `device_id`（如 `bearpi-gps-001`）、`msg_type="gps"`、正整数且会话内严格递增的 `seq`、合法带时区 ISO-8601 `timestamp`（UTC 未同步时仅允许 `timestamp:null,time_synced:false` 且仅限无效定位）、`source="hardware"`（GPS 模拟器使用 `source="simulation"`）；不携带 `request_id`，不需要业务 ACK。
- `payload` 字段：

| 字段 | 类型 | 必填条件 | 规则 |
|---|---|---|---|
| `valid` | boolean | 必填 | 必须由真实定位状态决定；不得通过经纬度是否为零判断 |
| `status` | string | 必填 | `"fixed"`/`"searching"`/`"no_fix"`/`"unavailable"`；`valid=true` 时必须为 `"fixed"`，`valid=false` 时只能为 `"searching"`/`"no_fix"`/`"unavailable"` |
| `latitude` | number | `valid=true` 必填 | 十进制度，有限数值，范围 `[-90, 90]`；北纬为正、南纬为负；`(0,0)` 是合法坐标，只要状态 `fixed`/`valid=true` 即接受 |
| `longitude` | number | `valid=true` 必填 | 十进制度，有限数值，范围 `[-180, 180]`；东经为正、西经为负 |
| `altitude_m` | number | 可选 | 若提供必须为有限数值（米）；当前 GPS 固件无可靠来源时省略，不得伪造；`valid=false` 时若非 null 则拒绝 |
| `satellites` | number | 可选 | 若提供必须为 `[0, 1024]` 内整数；当前 GPS 固件无可靠来源时省略，不得伪造；`valid=false` 时若非 null 则拒绝 |

- `valid=false` 时 `latitude`/`longitude` 必须省略或为 `null`；若携带数值字段按 `INVALID_PAYLOAD` 拒绝，避免旧坐标/无效坐标被当作当前位置。
- 坐标单位/转换：NMEA RMC `ddmm.mmmm`/`dddmm.mmmm` 转换为十进制度（`deg + minutes/60`），半球 `N/S/E/W` 决定正负；协议层只接收十进制度 `double`，不接收原始 NMEA 数值或弧度。
- `timestamp` 必须来自可信 UTC 来源：首次合法 RMC A 前 GPS 固件可立即建立 TCP，并发送 `timestamp:null,time_synced:false` 的 hello/heartbeat/无效定位 gps；获得 RMC A 后改用真实 UTC 时间戳及 `time_synced:true`，不得发送伪造日期或 UTC 未同步的 `valid:true`。旧环境固件的 `1970-...` 历史时间戳仍被公共信封解析器兼容（见“时间戳说明”）。
- 示例（有效，带真实 UTC 与 `time_synced:true`；当前固件不发送可选高度/卫星数）：

```json
{"protocol":"smartpet/1.0","device_id":"bearpi-gps-001","msg_type":"gps","seq":2,"timestamp":"2026-12-27T12:35:19.500Z","time_synced":true,"source":"hardware","payload":{"valid":true,"status":"fixed","latitude":22.543096,"longitude":114.057865}}
```

- 示例（UTC 已同步后的无效状态，不携带坐标）：

```json
{"protocol":"smartpet/1.0","device_id":"bearpi-gps-001","msg_type":"gps","seq":3,"timestamp":"2026-12-27T12:35:20.000Z","time_synced":true,"source":"hardware","payload":{"valid":false,"status":"searching"}}
```

- 示例（冷启动 UTC 未同步，允许 hello/heartbeat/无效定位；不得含坐标）：

```json
{"protocol":"smartpet/1.0","device_id":"bearpi-gps-001","msg_type":"gps","seq":2,"timestamp":null,"time_synced":false,"source":"hardware","payload":{"valid":false,"status":"searching"}}
```

- 阶段三仅修改公共协议解析/校验与测试/文档；Qt `DeviceService` 的 GPS 消息分发、`GpsService` 状态、数据库持久化与页面属于阶段四，未在阶段三实现。

### ack

- 结构见“命令执行、ACK 与状态”。`payload.state` 与 `payload.error_code`/`error_message` 总是存在；成功时错误字段为空串。

失败示例：

```json
{"protocol":"smartpet/1.0","device_id":"bearpi-hm-nano2-001","msg_type":"ack","seq":4,"timestamp":"1970-01-01T00:00:20.000Z","source":"hardware","request_id":"req-...","payload":{"command":"set_light","success":false,"status":"rejected","error_code":"MODE_CONFLICT","error_message":"AUTO mode rejects manual control; switch to MANUAL first","result":{},"state":{"mode":"auto","light_on":false,"motor_on":false,"thresholds":{"temp_low_c":10,"temp_high_c":30,"temp_hysteresis_c":1,"humidity_low_pct":25,"humidity_high_pct":70,"humidity_hysteresis_pct":5,"light_on_below_lux":150,"light_off_above_lux":300},"feeder":{"present":false,"capacity_g":0,"stock_g":0}}}}
```

### status

- `payload={"reason_code","changed":[...],"state":{...}}`；`state` 为最新权威快照，Qt 收到后直接应用并更新设备状态。
- 远程命令成功后紧跟 ACK 发送一条 status：`CMD_SET_MODE`/`CMD_SET_LIGHT`/`CMD_SET_MOTOR`/`CMD_SET_THRESHOLDS`，`changed` 分别为 `mode`/`light_on`/`motor_on`/`thresholds`。
- 自动策略或本地按键引起的状态变化发送 status（`changed` 标明变化字段）：

| `reason_code` | 触发 | `changed` |
|---|---|---|
| `KEY_SHORT_PRESS` | GPIO3/F1 短按切换 AUTO/MANUAL | `["mode"]` |
| `KEY_LONG_TOGGLE_LIGHT` | 长按 1500ms 进入 MANUAL 并切换补光灯 | `["mode"]`，灯切换成功时追加 `"light_on"` |
| `AUTO_LIGHT_ON_LOW_LUX` | AUTO 下光照低于开灯阈值 | `["light_on"]` |
| `AUTO_LIGHT_OFF_RECOVERED` | AUTO 下光照回升到关灯阈值 | `["light_on"]` |
| `AUTO_MOTOR_ON_ENV_HIGH` | AUTO 下温度/湿度高于开电机阈值 | `["motor_on"]` |
| `AUTO_MOTOR_OFF_RECOVERED` | AUTO 下环境回落到关电机阈值 | `["motor_on"]` |

- 断线期间发生的自动/按键状态变化不缓存逐条 status；重连 hello 的 `state` 即为最新状态。远程命令仅在当前在线会话执行，无离线队列。

### event

`payload` 至少含 `event`，可含 `active`、`mode`、`light_on`、`motor_on`、`message`、`sensor`。

| `event` | `active` | 触发与字段 |
|---|---|---|
| `button_short_press` | `true` | GPIO3/F1 短按；带 `mode`、`light_on`、`motor_on`、`message`；紧跟 `KEY_SHORT_PRESS` status |
| `button_long_press` | `true` | GPIO3/F1 长按 ≥1500ms；带模式与执行器状态；紧跟 `KEY_LONG_TOGGLE_LIGHT` status |
| `sensor_anomaly` | 当前是否仍有传感器故障 | 带 `sensor="sht30"|"bh1750"`、`message`；SHT30/BH1750 故障与恢复独立上报，但 `active` 表示“整机是否仍存在任一传感器故障”，仅当两者均恢复才为 `false`，避免单传感器恢复误清另一故障告警 |

- 事件队列容量有限（16 条环形缓存，满时丢弃新事件）；网络会话循环逐个取出事件并发送；新会话开始时清空旧事件，避免重连后重放过期事件。按键/传感器状态本身已由 hello 快照和后续实时事件体现。

## 5. 会话状态机、重连与离线行为

1. 上电：第四小节业务逻辑初始化/自检并标记 ready；网络任务优先级 23（低于采样与按键），等待该标记后启动。
2. Wi-Fi：注册连接状态回调 → 使能 STA → 添加一次 AP 配置（空密码按开放网络）→ 连接 AP 并等待关联（15s 超时）→ 轮询 `wlan0` 并启动 DHCP，等待绑定成功（15s 超时）。超时或失败不无限阻塞，记录 `[NET][ERROR]` 后进入退避重试。
3. TCP：连接 Qt Server；`connect` 在低优先级网络任务中阻塞，收发采用 `MSG_DONTWAIT` + `send` 超时轮询，避免 WiFi/事件处理被永久卡住。
4. 建连成功：重置分帧器、ACK 缓存、事件队列与 `seq=1`，先发 hello，再进入循环：非阻塞收帧/处理命令 → 发送事件/状态 → 到期发心跳 → 到间隔且有新有效采样时发遥测 → 20ms 轮询等待。
5. 断线检测：TCP `recv` 返回 0/错误、发送失败、或 Wi-Fi 连接状态回调变为断开。检测到后关闭 socket，按指数退避重连：初始 500ms，每次失败/重连后等待加倍，上限 5000ms（`SMARTPET_RECONNECT_MIN_MS`/`MAX_MS`）；Wi-Fi 关联仍在时只重试 TCP，关联丢失时重新关联并获取 DHCP。
6. 离线控制拒绝：TCP 断开时设备无法接收命令；Qt `DeviceService`/`CommandManager` 在本地拒绝手动控制并记录 `rejected`，不等待 ACK。固件不排队、不补执行离线命令。重连后只接收新命令。

## 6. 配置与兼容性边界

- 环境固件配置模板：`firmware/SmartPet/include/smartpet_config.example.h`。实际 SSID/密码、Qt 服务器 IP、端口、设备 ID/名称/版本/周期在本地 `smartpet_config.h` 中覆盖；该文件由同步脚本排除且已被 `.gitignore` 忽略，不进入仓库或 VM 覆盖，密码不写入日志。缺少 `smartpet_config.h` 时使用示例空 SSID，编译通过但网络任务打印 `[NET][ERROR] Wi-Fi SSID not configured...` 并保持离线。
- GPS 固件配置模板：`firmware/SmartPetGps/include/smartpet_gps_config.example.h`（本地 `smartpet_gps_config.h` 由 `firmware/SmartPetGps/.gitignore` 忽略）；独立于环境配置，同样要求真实密码不入库、不输出日志。
- 阶段二环境固件未修改阶段一 Qt 客户端、模拟器、`common/protocol.*`、数据库 schema 或阶段一测试；未修改 SDK 底层、Wi-Fi 配置、驱动层原文件与 `Lab2` 源码。阶段三仅扩展 `common/protocol.*`、`protocol_codec.cpp`、协议测试和本协议文档，未修改 Qt 客户端/数据库/地图、环境固件或 GPS 固件。
- 已知边界：环境固件无喂食器（`feed`/`refill` 恒 `NO_FEEDER`）、无 RTC/NTP（历史上沿用 `1970-...` uptime 形式 `timestamp`，非真实墙钟）；GPS 固件依赖合法 RMC A 的 UTC 时间，未获得可靠 UTC 时推迟 TCP 上报而不伪造日期；ACK 去重缓存仅当前会话 8 条；事件/状态不在断线期间持久化；遥测/阈值上报有舍入；环境固件 4096 字节单帧限制；阶段三只完成协议层，Qt GPS 分发/展示/存储留阶段四，硬件实物回归需另行烧录验证。

## 7. 测试对应

- 环境固件协议单测 `scripts/test_smartpet_protocol.ps1` → `build/smartpet_protocol_test.log`：覆盖时间戳生成/严格校验、分帧拆包/粘包/空行/首尾空白/超长丢弃与恢复、hello/heartbeat/telemetry/ack/status/event 构造与字段范围、阈值 8 字段校验、命令解析与全部错误码分类、重复 `request_id` 缓存/淘汰/重放刷新序号、最大长度帧在 1500 字节发送缓冲区内的边界。
- Qt 公共协议单测 `tests/tst_protocol.cpp`（目标 `tst_protocol`）：覆盖原有环境协议解析/命令/快照/阈值及阶段三新增 GPS 有效/(0,0)/无效状态、越界/类型错误/缺字段/未知状态、可选 altitude_m/satellites、`gps_tracker` hello 角色、GPS 时间戳信封校验和旧 `1970-...` 兼容时间戳。
- 固件交叉构建与产物信息见 `docs/reports/stage2-section5-review.md` 与阶段三验收报告。
