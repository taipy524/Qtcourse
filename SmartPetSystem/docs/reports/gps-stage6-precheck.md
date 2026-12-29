# GPS 扩展任务书 · 阶段六实物联调准备检查报告

- 阶段：阶段六（双 BearPi 实物联调）——**仅准备检查**
- 日期：2026-12-27
- 依据：`SmartPetSystem_GPS功能扩展工程任务书.md` 阶段 6、`GPS 宠物实时定位功能说明.md`、全流程工程任务书、`docs/reports/gps-stage1-implementation-plan.md` 步骤 H，以及阶段二至阶段五实际源码/构建产物/验收报告。
- 本次边界：**只读检查和分析**；未修改源码、配置、固件或构建产物；未连接、未烧录、未操作 COM6 或其他串口；未执行 Git commit/push；未恢复根目录 `README.md`；不把模拟器测试结果当作真实硬件验证。
- 预检结论：**BLOCKED（暂不具备直接烧录条件）**。源码/构建/保护检查大多 PASS，但存在 **GPS 真实配置缺失导致现有 GPS 产物无法联网、当前 PC WLAN 地址与硬编码目标地址不一致、室内无 UTC 冷启动行为与阶段六验收要求冲突** 等烧录前必须解决的问题，以及需要人工确认的硬件事项。详见第 8、9 节。

---

## 阶段六 GPS 室内启动实机联调结果（RESET 后复测，2026-12-27）

> 用户手动对 GPS 板按 RESET 后，本轮按授权**仅读取 COM5（115200）** 35 秒，并启动 Qt 客户端 fresh 数据目录检查，**未读取/操作 COM6，未重新烧录，未修改固件或 Qt 源码，未提交 Git，未恢复 README.md**；未进入室外测试。

### 6.1 测试设置与证据

- PC 热点 WLAN IPv4 仍为 `192.168.43.4/24`；Qt 以 `--host 192.168.43.4 --port 45678 --page 6` 启动并监听成功。
- COM5 以 115200 8N1 仅读取 35 秒，共捕获 **3,488 字节**完整日志。
- 本轮证据目录：`build/gps_stage6_indoor_after_reset/`
  - COM5 完整日志：`com5_full.log`
  - Qt 日志：`qt_stderr.log`
  - 宠物定位页截图：`smartpet_gps_indoor.png`
  - 数据库副本与查询：`smartpet_stage6_indoor.db`、`db_query.txt`、`analysis.txt`
  - 运行日志：`build/gps_stage6_indoor_after_reset_run.log`

### 6.2 实机串口结果（COM5）

| 项目 | 实际结果 | 状态 |
|---|---|---|
| 串口读取 | COM5 成功打开并持续读取 35 秒，3,488 字节；含周期 TX 与 `[SYS INFO] mem` 日志 | **PASS** |
| GPS UART 初始化 / Wi-Fi 关联 / DHCP 日志原文 | 捕获窗口开始时板子已完成复位并处于已连接状态，本窗口未包含启动阶段的 `[GPS] init OK`/`Wi-Fi associated`/`DHCP` 原文；但后续 TCP 连接、周期消息和在线状态证明启动、Wi-Fi/DHCP 已完成。**启动原文日志证据缺失（非功能性失败）** | **PASS（功能间接证明）/ 启动原文未捕获** |
| TCP 连接 Qt Server | 日志明确：`[GPS-NET] TCP client connected to 192.168.43.4:45678`（1 次）；`[GPS-NET] TCP session started before reliable GPS UTC; time_synced=false` | **PASS** |
| hello / heartbeat / 无效 GPS 发送 | 串口捕获 `TX hello seq=1 device_id=bearpi-gps-001 time_synced=0`；`TX gps seq=2 valid=0 status=no_fix time_synced=0`；`TX heartbeat seq=4 uptime_ms=73030 time_synced=0`；持续到 seq=50；共 50 条（hello 1、gps 33、heartbeat 16），seq 1~50 唯一递增；全部 `valid=0/status=no_fix/time_synced=0` | **PASS** |
| 伪造时间戳/坐标 | 串口日志无 `time_synced=1`、无 `valid=1`、无 `1970-`、无坐标；全部 `time_synced=0`、无定位状态 | **PASS** |
| 协议/断线异常 | 串口无 `ERROR`、`TCP connect failed`、`session ended`、`Wi-Fi connect failed`、`TCP peer closed`；仅 1 次 TCP 连接、无反复断线重连 | **PASS** |

### 6.3 Qt 客户端与 SQLite 实机结果

- **Qt 宠物定位页面**（截图 `build/gps_stage6_indoor_after_reset/smartpet_gps_indoor.png`）：
  - 设备下拉框识别并选中 `SmartPet GPS BearPi (bearpi-gps-...)`；
  - 状态：`● GPS 设备在线`、`定位：暂无有效定位 · 当前无有效坐标`、`数据来源：硬件(hardware)`；
  - 当前经度/纬度显示 `--（无有效定位）`；最近有效定位 `--`；历史表为空；地图显示“暂无有效定位”，无当前 Marker/无伪造历史点；WebView2/Leaflet/OSM 正常加载。
- **Qt 日志**（`qt_stderr.log`）：
  - `mapReady` 后收到 `gpsState`：`device_id="bearpi-gps-001"`、`device_name="SmartPet GPS BearPi"`、`online=true`、`source="hardware"`、`valid=false`、`fix_status` 先 `unavailable`（hello 初始）→ `searching`/`no_fix`；后续 `gpsUpdate` 持续 `fix_status=no_fix`、`valid=false`，无 `latitude/longitude` 字段；`track=[]`；无协议错误/无 WebView2 失败。
- **SQLite 数据库**（`smartpet_stage6_indoor.db`，只读查询摘要 `db_query.txt` / `analysis.txt`）：
  - `schema_version=2`；
  - `device_state` 包含 `bearpi-gps-001`：`device_name=SmartPet GPS BearPi`、`role=gps_tracker`、`source=hardware`（测试运行期间在线，Qt 关闭后持久化为离线属预期）；同时包含环境板 `bearpi-hm-nano2-001`：`environment_hub`、`source=hardware`，本轮环境板也实际在线并产生 29 条硬件遥测（**双板实机并发在线旁证**）；
  - `gps_location`：**0 条**（无有效定位，未写入任何无效/伪造点）；
  - GPS 相关 `device_log` 解析统计：Qt 共接收 51 条 GPS 帧（hello 1、gps 34、heartbeat 16；串口捕获到 seq 1~50，停止读取到 Qt 关闭间多 1 条属正常时间差）；**51 条全部 `"timestamp":null`、`"time_synced":false`**；34 条 gps payload 字段仅有 `valid=false`、`status="no_fix"`，无 `latitude/longitude/altitude_m/satellites`；无坏元数据；
  - `protocol_error_logs=0`（无协议拒绝）；GPS 未产生反复断线/重连日志。
- 结果对照任务要求：
  1. 只读取 COM5：**PASS**（未访问 COM6）；
  2. 检查 UART/Wi-Fi/DHCP/TCP/hello/heartbeat/无效 GPS：**TCP/报文通过**；UART/Wi-Fi/DHCP 启动原文未在本次窗口捕获（复位发生于打开 COM5 之前）；
  3. Qt 识别 `gps_tracker` 并显示在线、暂无有效定位：**PASS**；
  4. 无伪造时间戳/坐标、无协议拒绝、无反复断线：**PASS**（全部帧 `timestamp:null/time_synced:false/valid:false/no_fix`，无坐标，无协议错误）；
  5. 室内启动联调：**PASS**（冷启动策略在实机验证成功）。

### 6.4 遗留证据缺口与结论

- 本次未直接捕获到 GPS 板复位启动瞬间的 `[GPS] init OK` 和 Wi-Fi/DHCP 原文日志（因为复位由用户在本助手打开 COM5 前完成）；功能上已由 TCP 连接、50 条连续 TX 日志、Qt 在线设备和硬件来源数据间接证明。若审核要求完整启动原文，可在下次授权时先打开 COM5 再请用户按 RESET 重采（本轮不再自行复位/重读）。
- 已停止于室内阶段：未进行室外 RMC A 获取、真实 UTC 时间戳切换、有效经纬度/地图轨迹、断线恢复、GPS-01~GPS-12 实物验收，也未修改/烧录任何固件，未操作 COM6，未提交 Git。
- **阶段六当前状态：室内冷启动联调 PASS（启动原文日志有缺口）；室外定位与完整实物验收仍 BLOCKED/未执行；等待人工审核。**

---

## 阶段六 GPS 室内启动实机联调结果（烧录后首次，2026-12-27）

> 本轮在用户完成 COM5 BurnTool 烧录并明确授权后执行**仅读取 COM5（115200）**的室内启动检查；**未读取/写入/占用 COM6 或其他串口，未重新烧录，未修改固件或 Qt 源码，未提交 Git，未恢复 README.md**。检查发生初始化/联网失败后按用户限制立即停止，未自行修复、未进入室外测试。

### 5.1 测试前置与烧录结果

- 候选固件烧录前复核 SHA256：`4331FED9DB8F74F55AE7A488B8A4F11D2CCB57113342DBEBF0771DC8AB0C0B11`（与要求一致，1,524,332 字节）。
- 用户提供的 BurnTool 输出：各分区 `Execution Successful`，最终 `All images burn successfully` / `Execution Successful`（烧录下载成功，烧录证据由用户提供）。
- 本机当前热点 WLAN IPv4 仍为 `192.168.43.4/24`；Qt 客户端以 fresh 数据目录启动监听 `192.168.43.4:45678`，页面为“宠物定位”。
- 本轮仅打开 **COM5**（`System.IO.Ports.SerialPort`，115200 8N1，无流控/DTR/RTS false）读取 35 秒；未访问 COM6。

### 5.2 实际结果（FAIL / BLOCKED）

| 检查项 | 实际结果 | 状态 |
|---|---|---|
| COM5 串口读取 | 串口成功打开，35 秒读取字节数 **0**；完整日志 `build/gps_stage6_indoor/com5_full.log`（0 字节） | **FAIL/BLOCKED** |
| GPS UART 初始化日志 | 未收到 `[GPS] init OK...`、`[UART]`、串口启动日志或任何字节 | **BLOCKED（无法验证）** |
| Wi-Fi 关联/DHCP 获取 IP | 未收到 `[GPS-NET] Wi-Fi associated and DHCP bound` 等日志；Qt 无 GPS 设备上线 | **FAIL** |
| TCP 连接 Qt Server | Qt 监听 45678 成功，但未收到 GPS 设备的 TCP 连接/hello；无 `gps_tracker` 注册 | **FAIL** |
| hello / heartbeat / 无效 GPS 消息 | 串口无 `TX hello`、`TX heartbeat`、`TX gps`；Qt 设备日志无 GPS 相关记录；无伪造时间戳/坐标/protocol 拒绝（因为完全没有 GPS 帧到达） | **FAIL/BLOCKED（未发送/未验证）** |
| Qt 识别 `gps_tracker` / 宠物定位页面 | 页面设备下拉框显示“未发现 GPS 设备”，状态“未连接 GPS 设备/设备离线”，当前坐标 `--`、无历史、地图 WebView2 已正常加载但推送为空 GPS 状态（`device_id=""`、`fix_status=unavailable`、`valid=false`） | **FAIL** |
| 伪造时间戳/坐标/协议拒绝/反复断线检查 | 未观察到 GPS 伪造时间戳、伪造坐标或 GPS 协议拒绝；原因是 COM5 无数据、Qt 未收到任何 GPS 帧；不能据此判定 GPS 协议通过；无 GPS 反复断线日志 | **BLOCKED（未形成 GPS 链路）** |
| 环境板/网络通路旁证 | Qt 实际收到环境板 `bearpi-hm-nano2-001`（`environment_hub`、`source=hardware`）30 条遥测、32 条心跳；截图顶栏显示环境板在线及真实温湿度/光照/硬件来源；证明 PC 热点 IP、Qt 45678 监听与热点局域网通路正常；本轮未读取/修改 COM6 | **PASS（仅环境旁证，不替代 GPS）** |
| SQLite 记录 | `schema_version=2`；`environment_data` 30 条全部 `hardware`（环境板）；`gps_location` **0 条**；无 GPS 设备/日志；`protocol_error_count=0` | 无 GPS 数据；**BLOCKED** |

### 5.3 证据文件（本地）

- COM5 完整日志（0 字节）：`build/gps_stage6_indoor/com5_full.log`
- Qt 标准错误日志：`build/gps_stage6_indoor/qt_stderr.log`
- Qt 宠物定位页面截图：`build/gps_stage6_indoor/smartpet_gps_indoor.png`
- 测试数据库副本：`build/gps_stage6_indoor/smartpet_stage6_indoor.db`
- 数据库只读查询摘要：`build/gps_stage6_indoor/db_query.txt`
- 本轮运行记录：`build/gps_stage6_indoor_run.log`
- 本地临时测试脚本（仅读取 COM5，未入库）：`build/gps_stage6_indoor_smoke.ps1`

### 5.4 失败原因分析与停止状态

- 烧录日志显示下载成功，但 GPS 板随后在 COM5 上**完全没有应用日志输出**，也未加入热点/连接 Qt；环境板同时正常联网并遥测，说明 PC/Qt/热点链路本身可用。
- 可能原因（尚未由用户现场确认，禁止猜测为已通过）：
  1. GPS 板烧录后尚未复位/重新上电，仍停留在 Loader/等待状态，应用未启动；
  2. GPS 板供电、USB 数据线或板卡复位/启动状态异常；
  3. GPS 板当前固件启动异常/未运行应用，或串口输出未从 COM5 输出；
  4. 物理端口/板卡对应需再次人工核对（用户已确认 COM5=GPS；本轮未读取 COM6，未做拔插验证）。
- 按“如果初始化或网络连接失败，停止并报告原因，不自行修复”的要求，本轮在此停止：未对 GPS 板执行复位/重烧/改固件，未读取/操作 COM6，未进入室外定位测试。

### 5.5 下一步建议（待用户处理/授权）

1. 请现场检查 GPS 板（COM5）供电和状态指示灯；如烧录后尚未复位，请由用户手动按 GPS 板 RESET 或重新上电（不要对环境板/COM6 操作），再仅读取 COM5 启动日志。
2. 确认 GPS 板 USB 插紧、数据线支持数据、E53-ST1/L80-R 供电和天线连接；把复位后的 COM5 完整启动日志提供给本助手或授权再次只读 COM5。
3. 若复位后仍 0 字节，请先确认 GPS 板是否正常启动/端口是否为 COM5；不要直接重复烧录，也不要尝试改烧 COM6。
4. 待 GPS 板出现 `[GPS]`/`[GPS-NET]` 日志并成功连接 Qt 后，再继续室内无定位/协议检查；当前阶段六验收状态保持 **BLOCKED**。

---

## 阶段六方案 A 实现与烧录前软件准备结果（第四轮/最终更新，2026-12-27）

> 用户已批准方案 A。本轮完成 Qt 公共协议最小兼容扩展、GPS 固件 UTC 冷启动改造、测试与 GPS 固件重新构建。**未修改环境板固件/配置/产物，未连接/读取/占用 COM5、COM6 或其他串口，未启动 BurnTool，未烧录，未提交 Git/push，未恢复根目录 README.md**；以下为最终软件准备结果，覆盖前几轮相关阻塞项。

### 4.1 已确认的硬件端口关系

- **COM6 = 环境板 Nano2（E53_IA1）**；保留原环境固件，不烧录 GPS 固件。
- **COM5 = GPS 板 Nano2（E53-ST1/L80-R）**；后续仅经人工授权后用于 GPS 固件烧录。
- 本轮未操作任何串口。

### 4.2 Qt 公共协议修改（方案 A）

- `common/protocol_codec.h/.cpp`：
  - `DecodedMessage` 增加 `bool timeSynced = true`；
  - `decodeFrame`/`decodeObject` 增加默认参数 `bool gpsTrackerSession = false`；
  - 新增唯一允许的 UTC 未同步信封：`"timestamp": null` 且 `"time_synced": false`，仅限：
    - `gps_tracker` 的初始 `hello`（payload.role 必须为 `gps_tracker`）；
    - 已通过 `gps_tracker` hello 登记的会话的 `heartbeat` 与 `gps`；
  - 未同步 `gps` 仅允许 `valid:false`（`searching/no_fix/unavailable`，无坐标）；拒绝未同步 `valid:true`、缺失/错误类型 `time_synced`、`time_synced:false` 配真实时间、`timestamp:null` 配 `time_synced:true`、环境设备未同步消息；
  - 环境设备原有校验规则不变（仍必须合法带时区 ISO-8601 `timestamp`，不因本次扩展放宽）。
- `qt_client/src/network/device_server.h/.cpp`：
  - `Session` 增加 `gpsTrackerSession` 标志；仅在成功解析 `hello` 且 `payload.role=="gps_tracker"` 后置真，后续该会话才能使用未同步 `heartbeat/gps`；环境设备会话始终为 false。
- `docs/protocol.md`：同步记录 `timestamp`/`time_synced` 扩展、限制及冷启动示例。
- 未修改环境协议语义、数据库结构、地图/页面已验收功能；Qt 除公共协议/DeviceServer/测试外无业务改动。

### 4.3 GPS 固件 UTC 冷启动修改

- `firmware/SmartPetGps/include/gps_protocol.h`、`network/gps_protocol.c`：
  - 构帧函数传 `timestamp == NULL` 时输出 `"timestamp":null,"time_synced":false`（不构造任何日期/1970 伪时间）；
  - 获得真实 RMC A UTC 后传 ISO 字符串，输出 `"timestamp":"...Z","time_synced":true`；
  - `gps_protocol_build_gps` 对 `timestamp == NULL && valid == true` 明确返回错误，禁止未同步上报有效坐标；无效状态省略 `latitude/longitude`，不发送 `altitude_m/satellites`。
- `firmware/SmartPetGps/network/gps_network_service.c`：
  - 移除 TCP 连接前的 `g_utcReady` 前置等待/推迟逻辑：Wi-Fi 关联/DHCP 后即可连接 Qt TCP Server；
  - 会话启动时无合法 UTC 也先发送 `hello` 和当前 `gps`（`valid:false`，`time_synced:false`），周期 `heartbeat` 同样未同步发送；
  - 会话中持续 `gps_net_observe_utc()` 观察合法 RMC A；首次获得 UTC 基准后立即发送一条带真实 UTC 时间戳的 `gps`（`time_synced:true`），后续 `heartbeat`/`gps` 自动使用真实时间戳；
  - 保留原 TCP 断线检测、指数退避、稳定会话阈值重置、Wi-Fi/DHCP 重连、seq 会话重置逻辑不变。
- 真实时间来源仍为合法 RMC A 的 UTC 日期/时间 + 单调时钟；未启用/伪造其他时间源；未修改环境板固件。
- GPIO11 检查：`gps_service.c` 仍只初始化 GPIO10/13 + UART2；源码检索 GPIO11 仅出现在“未触碰”的注释/启动日志，无 `E53ST1Init`/`BeepStatusSet`/PWM 调用。

### 4.4 本地 GPS 网络配置

- `firmware/SmartPetGps/include/smartpet_gps_config.h` 已创建并保持本地 Git 忽略（`.gitignore` 命中；未跟踪、不在 `git status`）；SSID/密码来自本机已匹配当前热点的配置，服务器 `192.168.43.4:45678`；值不在本报告/终端/日志记录。
- 构建时受控同步到 VM SDK `app/SmartPetGps/include/`（权限 600）用于编译；**构建后已从 VM 删除本地配置**，本地/仓库仅保留本地忽略配置；未入库。
- 新固件中已验证包含配置的 SSID/密码（布尔校验，不输出值），可直接用于当前热点（SSID 匹配当前 WLAN；热点重连 IP 变化需重新核对/重建）。

### 4.5 新 GPS 固件构建信息

- 构建方式：受控备份 SDK 原环境 `app/BUILD.gn`、旧 `libsmartpet_hw_check.a`（out/libs + interim_binary 2 份）、旧 fwpkg；临时激活 `SmartPetGps:smartpet_gps`，移除旧环境库出链接路径；`hb build --product-name bearpi_hm_nano_2`（工具链 `D:\QT\Tools\mingw810_64` 无关；VM 交叉编译器 `riscv32-linux-musl-gcc`）构建；构建后已恢复 `SmartPet:smartpet_hw_check`、旧环境库、旧环境 fwpkg 并删除 VM GPS 配置及新 `libsmartpet_gps.a` 链接副本。
- 构建日志：`build/firmware/gps_stage6_coldstart_build.log`（本地保留）。
- 构建结果：**BUILD_EXIT=0**，`bearpi_hm_nano_2 build success`，耗时 `0:00:53`，编译错误 0/编译警告 0；9 个 GPS 源文件全部编译（含 `gps_network_service.o`、`gps_protocol.o`）。
- **新 GPS 固件（候选烧录包）**：
  - 文件：`build/firmware/smartpet_gps_stage6_coldstart_all.fwpkg`
  - 大小：**1,524,332 字节**
  - SHA256：**`4331FED9DB8F74F55AE7A488B8A4F11D2CCB57113342DBEBF0771DC8AB0C0B11`**
  - 校验文件：`build/firmware/smartpet_gps_stage6_coldstart_all.fwpkg.sha256`
- 新产物静态检查（不涉及硬件）：
  - 包含 `smartpet/1.0`、`gps_tracker`、`time_synced`（5 处）、`TCP session started before reliable GPS UTC`、`reliable GPS UTC available`、`TX hello/TX gps`；
  - `1970-01-01T00:00:00.000Z` 计数 0；`SmartPetHwCheckEntry`/`environment_hub`/`telemetry`/`E53ST1Init`/`BeepStatusSet` 计数 0；未混入环境固件；
  - 已确认嵌入本地配置 SSID/密码（仅布尔校验 true；凭据不记录）。
  - 旧 GPS 产物 `smartpet_gps_stepB_network_fix_all.fwpkg`（SHA256 `02C6...`）仍保留但不应作为新冷启动版本使用。
- 环境固件保护复核：
  - 本地/VM `firmware/SmartPet` 33 个源码文件（排除本地配置）SHA256 全部一致；
  - 环境本地与 VM 配置同哈希且未修改；
  - 环境最终产物 `smartpet_stage2_configured_all.fwpkg` 1,541,740 字节 SHA256 `11C85BF6EE51AA2DC172E1F9BC4EA4173A18B72A956A3F9B07ACCA4BD13A58BA` 未变化；
  - VM `app/BUILD.gn` 已恢复 `SmartPet:smartpet_hw_check`，旧环境库/旧 fwpkg 恢复且 VM 环境 fwpkg 哈希仍为 `11c85bf6...`；未修改环境源码/配置。

### 4.6 回归测试结果（本轮实际执行）

| 测试 | 结果 | 日志/证据 |
|---|---|---|
| Qt 完整构建（含 Qt 公共协议/DeviceServer/测试） | **退出码 0** | `build/gps_stage6_coldstart_qt_build.log` |
| `ctest` | **5/5 PASS**（总耗时约 8.14 s） | `build/gps_stage6_coldstart_ctest.log` |
| `tst_protocol` | **61 passed, 0 failed, 0 skipped**（新增冷启动时间规则用例） | `build/gps_stage6_coldstart_tst_protocol.txt` |
| `tst_auto_policy` | **5 passed, 0 failed** | `build/gps_stage6_coldstart_tst_auto_policy.txt` |
| `tst_simulator_gps` | **5 passed, 0 failed**（GPS 模拟器原功能回归） | `build/gps_stage6_coldstart_tst_simulator_gps.txt` |
| `tst_database` | **11 passed, 0 failed** | `build/gps_stage6_coldstart_tst_database.txt` |
| `tst_integration` | **11 passed, 0 failed**（新增 `gpsUnsynchronizedColdStartThenSync`：TCP 未同步 hello/heartbeat/searching 接受→拒绝未同步有效坐标→RMC 同步后真实时间戳硬件来源入库→no_fix 历史保留） | `build/gps_stage6_coldstart_tst_integration.txt` |
| GPS 步骤 A NMEA/UART/fix 宿主测试 `scripts/test_gps_stepA.ps1` | **19 组 / 1304 checks, 0 failures, PASS** | `build/gps_stage6_coldstart_test_gps_stepA.ps1.log`、`build/gps_stepA/gps_stepA_test.log` |
| 新增 GPS 协议宿主测试 `scripts/test_gps_protocol.ps1` | **82 checks, 0 failures, PASS** | `build/gps_stage6_coldstart_test_gps_protocol.ps1.log`、`build/gps_step6/gps_protocol_test.log` |
| 旧环境固件协议 C 回归 `scripts/test_smartpet_protocol.ps1` | **8493 checks, 0 failures, PASS** | `build/gps_stage6_coldstart_test_smartpet_protocol.ps1.log`、`build/smartpet_protocol_test.log` |
| 旧环境业务 C 回归 `scripts/test_smartpet_business.ps1` | **224 checks, 0 failures, PASS** | `build/gps_stage6_coldstart_test_smartpet_business.ps1.log`、`build/smartpet_business_test.log` |
| GPS 模拟器原有功能 | `tst_simulator_gps` 5/5、`tst_auto_policy` 5/5、阶段五既有模拟器集成测试均通过；模拟器程序/窗口未改动 | 上述 ctest 日志；未重新启动 GUI 冒烟 |

说明：以上均为软件/宿主/模拟器/交叉编译验证，不是实物硬件测试；未使用模拟器结果冒充真实硬件验收。Qt 公共协议改动未影响原有环境 telemetry/ack/status 校验（旧协议/业务 C 回归与 Qt 阶段三至五测试均通过）。

### 4.7 尚未解决的硬件/实物确认事项（仍为 BLOCKED）

1. E53-ST1/L80-R 实物插接、供电/电平、GPIO7/8/10/13/GPIO6 连续性、GPIO10/13 `EN/RST` 低电平是否真正使能模块、天线连接/室外朝向、GPIO11 不触碰的硬件复核。
2. 环境板当前实际板载固件版本/是否已烧录环境联网最终产物（禁止串口读取，未确认）；GPS 板当前板载固件状态未知。
3. 热点客户端互访/AP 隔离、目标机防火墙 TCP 45678 入站；当前 PC 热点 IPv4 `192.168.43.4` 仅本轮会话有效，重连可能变化。
4. 阶段六真实串口日志、真实 TCP 流量、真实 `source=hardware` SQLite/地图截图、室外/室内/断线恢复及 GPS-01~GPS-12 证据全部未采集；不得用模拟器证据替代。
5. 实际烧录需用户单独授权并由人工使用 BurnTool 对 COM5（GPS）操作；本轮未启动 BurnTool/未操作串口。

### 4.8 当前烧录条件结论

- **软件准备：PASS** —— GPS 本地配置已就绪且不入库；方案 A 协议与固件冷启动改造完成；Qt/协议/模拟器/环境回归通过；新 GPS 候选固件构建成功并已记录 SHA256；环境板源码/配置/产物未修改；GPS 仍不使用 GPIO11。
- **烧录放行：仍需人工确认上述硬件事项并单独授权**；当前**未烧录、未操作 COM5/COM6**。软件侧已具备进入受控烧录步骤的候选固件条件，但不得在本轮直接烧录；实际烧录前须确认 COM5=GPS 板、新包 SHA256、硬件接线/天线/供电/EN-RST/热点互访。
- 本轮未进入烧录环境，未提交 Git/push，未恢复 `README.md`。

---

## 阶段六 GPS 固件烧录前软件准备检查（第三轮，2026-12-27）

> 本轮按“只做烧录前软件准备、不实际烧录”执行；完成了本地 GPS 网络配置创建与 Git 忽略验证。检查 UTC 冷启动改造时发现**必要的 Qt 协议兼容问题**，按“若发现必要兼容问题先停止并报告”的要求，**已在修改固件/Qt 之前停止**。本轮未修改 GPS/环境固件源码、Qt 源码、测试或环境配置；未构建新 GPS 固件；未打开 BurnTool；**未连接、读取、占用 COM5、COM6 或其他串口**；未执行烧录/Git commit/push；根目录 `README.md` 保持删除。以下第三轮结论覆盖前两轮相关状态。

### 3.1 手工确认与端口

| 项目 | 结果 |
|---|---|
| COM6 | **环境板 Nano2（E53_IA1）**，人工确认；保留原环境固件，后续不烧录 GPS 固件到 COM6。 |
| COM5 | **GPS 板 Nano2（E53-S​​T1/L80-R）**，人工确认；后续专用 GPS 固件烧录端口。 |
| 本轮串口操作 | 无；未打开/读写/占用 COM5、COM6 或其他串口。 |

### 3.2 GPS 本地网络配置结果（PASS）

- 已创建本地、Git 忽略的 `firmware/SmartPetGps/include/smartpet_gps_config.h`（363 字节，UTF-8 无 BOM）：
  - `SMARTPET_GPS_WIFI_SSID` / `SMARTPET_GPS_WIFI_PASSWORD`：从本机已核对、与当前热点 SSID 匹配的本地环境配置安全复制（**SSID/密码值不输出到终端、日志或本报告**）；
  - `SMARTPET_GPS_SERVER_HOST = "192.168.43.4"`；
  - `SMARTPET_GPS_SERVER_PORT = 45678`；
  - 未包含其他无关修改；未同步到 VM SDK（本轮不构建，待获得烧录前构建授权后受控同步到 SDK，且不得入库）。
- 安全/忽略验证：
  - 配置中的 SSID/密码非空且与本地环境配置复制一致（仅输出布尔校验，未输出值）；
  - 当前连接热点 SSID 与 GPS 配置 SSID 匹配（布尔为 true）；
  - `git check-ignore -v firmware/SmartPetGps/include/smartpet_gps_config.h` 命中 `firmware/SmartPetGps/.gitignore:1:include/smartpet_gps_config.h`；
  - `git ls-files` 确认未被 Git 跟踪；`git status` 未出现该文件（已被忽略）；
  - 本报告不含 SSID/密码原文；
  - 环境本地配置与 VM 配置 SHA256 仍一致，未修改环境配置。
- **注意**：现有 `build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg` 仍是创建本地配置之前、使用空 SSID 示例构建的旧产物，**尚未包含本配置**，不能用于烧录；新固件尚未构建（见 3.3/3.4）。

### 3.3 UTC 冷启动策略：发现必要兼容问题，已停止改造（BLOCKED）

原要求与现有系统存在硬冲突：

1. 现有 Qt 协议解码 `common/protocol_codec.cpp::decodeObject()` 对所有设备→Qt 报文（`hello`/`heartbeat`/`gps` 等）**强制要求 `timestamp` 字段存在、为字符串且可被 `parseIsoTimestamp()` 解析为带时区的 ISO-8601 时间**；缺失、空字符串、`null` 或非 ISO 标记均直接返回 `INVALID_FIELD`，帧不会进入 `DeviceService`，设备不会注册/显示。
2. GPS 固件在首次合法 RMC A 前没有任何可信墙钟/UTC 来源（SDK `rtc.h` 为定时器、SNTP 未启用/未验证）；`uptime` 或 `1970-...` 属于伪造时间，已被禁止。
3. 因此，“未获得合法 UTC 时发送 hello/heartbeat/无定位 `gps`”在**不修改 Qt 协议校验**的前提下，无法同时满足：
   - 不伪造时间戳；
   - 报文不被 Qt 拒绝；
   - Qt 能识别设备并显示“暂无有效定位”。
   若只修改 GPS 固件（例如省略/置空 timestamp），Qt 会拒绝所有 pre-UTC 帧，仍看不到 GPS 设备；若继续发送旧 `1970-...` 则是明确禁止的伪造；若加入 SNTP/RTC 可信时间源则超出当前授权且需验证网络/时间源。以上任一可行方案均涉及需要用户明确授权的协议/Qt 兼容修改或可信时间源设计。

**处理**：按限制“不修改 Qt 已验收功能，若发现必要兼容问题先停止并报告”，本轮**未修改 GPS 固件网络/协议源码，未修改 Qt/公共协议/测试，未构建新固件**；UTC 冷启动策略（要求 1~7）**尚未实现**，状态 **BLOCKED**。

### 3.4 构建、回归测试与固件产物（因兼容阻塞未执行）

- 本轮未重新构建 GPS 固件；无新固件文件名/大小/SHA256；现有旧 GPS 产物保持原哈希：
  - `build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg` 1,524,268 字节，SHA256 `02C6C3876944B37559A666D94433E9FFA00DF1C04D70C053AA45921A7452323D`（旧产物，空 SSID 配置，**不可烧录**）；
  - 环境产物 `build/firmware/smartpet_stage2_configured_all.fwpkg` 1,541,740 字节，SHA256 `11C85BF6EE51AA2DC172E1F9BC4EA4173A18B72A956A3F9B07ACCA4BD13A58BA` 未变化；
  - 环境源码/配置/VM 副本未修改；GPS 源码哈希未修改（`gps_network_service.c` `3C4F1B6CA768…`、`gps_protocol.c` `0EDFA2AD52CB…`、`smartpet_gps_main.c` `B5DB1446092D…`）。
- 因未进行固件改造，本轮未执行新的 GPS 构建、GPS NMEA/协议回归或阶段三至五 Qt 软件回归；此前阶段五验收基线（`ctest` 5/5：协议 60、自动策略 5、模拟器 GPS 5、数据库 11、集成 10；步骤 A 19 组/1304 检查）仅作为既有基线，不能表述为本轮新构建回归结果。未将模拟器结果冒充真实硬件测试。
- GPIO11 检查：GPS 源码未修改，仍保持不初始化 GPIO11（`gps_service.c` 只初始化 GPIO10/13 + UART2）；环境板未修改。
- 因未生成包含真实配置且满足冷启动策略的新固件，**当前不具备烧录条件**。

### 3.5 需要用户决策/授权的事项（UTC 冷启动兼容）

请选择其一后再继续：

- **方案 A（推荐，需授权修改 Qt/公共协议的必要兼容扩展）**：为 `gps_tracker` 的 `hello`/`heartbeat`/`gps` 定义明确的可选“未同步时间”表示（例如允许 `timestamp` 为 `null`/缺省并增加 `"time_synced": false` 标记；明确只对 GPS 角色/消息生效，旧环境消息校验不变）；Qt 对无时间 GPS 消息使用自身接收时间 `received_at` 展示/入库并保留无时间戳字段，获得 RMC A 后 GPS 发送真实 UTC 时间戳；需同步修改公共协议测试/GPS 固件/回归测试。
- **方案 B（需新增可信时间源并验证）**：在 GPS 固件启用并验证 SNTP 或等效可信墙钟（或协议支持安全缺省时间），无 RMC A 时用真实可信 UTC 发送 hello/heartbeat/gps；需确认热点公网/NTP 可达，固件与测试改动范围更大。
- **方案 C（不改协议，保持现有 RMC-A-后建连/上报）**：接受室内冷启动无 UTC 时 Qt 显示“未连接 GPS 设备”，阶段六室内验证改为先室外取得 RMC A 后转入室内；需修订验收方法并由人工确认接受该已知限制。

### 3.6 尚未解决的硬件/验收确认事项（仍为 BLOCKED）

- E53-ST1/L80-R 实物插接方向、排针/供电/电平、GPIO7/8/10/13/GPIO6 连续性、GPIO10/13 `EN/RST` 低电平是否有效使能模块、天线连接/室外朝向；GPIO11 不触碰需在硬件上复核。
- 热点客户端互访/AP 隔离及目标机防火墙/TCP 45678 入站（当前热点 PC `192.168.43.4` 仅为本机当前会话地址，重连可能变化）。
- 环境板当前实际板载固件版本/是否已烧录环境联网最终产物（禁止串口读取，尚未确认）；GPS 板当前板载固件状态未知。
- 阶段六真实串口日志、真实 TCP 流量、真实 `source=hardware` SQLite/地图截图、室外/室内/断线恢复及 GPS-01~GPS-12 证据全部未采集；不可用模拟器证据替代。

### 3.7 第三轮结论

- **GPS 本地网络配置：已完成（本地 Git 忽略文件已创建并验证）**。
- **UTC 冷启动策略：BLOCKED（必要 Qt 协议兼容冲突，按约束停止；未修改固件/Qt）**。
- **新 GPS 固件构建/回归：未执行（依赖 UTC 策略决策）；旧 GPS 固件产物不可烧录**。
- **当前烧录条件：不具备（BLOCKED）**；等待用户选择 3.5 方案并授权后继续，不进入实际烧录。

---

## 0. 第二轮硬件准备检查更新（2026-12-27 21:56 +08:00）

> 本轮仅通过 Windows PnP/注册表元数据和只读命令检查；**未打开、未读取、未写入、未占用任何串口，未打开 BurnTool，未烧录，未修改源码/配置/固件**。仅更新本报告。以下为第二轮结论；与后文第一轮基线不一致处，以本节为准（尤其是 PC IPv4 地址）。

### 0.1 第二轮检查结果汇总

| 检查项 | 第二轮状态 | 结果 |
|---|---|---|
| 两块 Nano2 对应 COM 端口识别 | **PASS（元数据枚举）** / **需人工最终确认** | 发现两个 CH340：COM5、COM6；无 COM7。历史阶段二记录 COM6 用于环境板，故 **COM6=环境板（历史记录依据）**、**COM5=GPS 板（两板中另一块 CH340，推断）**；两者 VID/PID 相同，未打开串口/未读取固件，最终物理归属需人工按 USB 端口确认。 |
| 环境板当前固件版本及保护 | **PASS（仓库保护/构建产物）** / **BLOCKED（板载实际版本）** | 环境源码/配置保护与产物校验仍 PASS；当前 SSID 与环境配置一致（不记录 SSID/密码）。**未操作串口，无法读取环境板当前实际固件版本**，需人工确认当前板载版本或后续授权烧录/查看。 |
| GPS 固件产物与缺失 Wi-Fi 配置 | **PASS（源码/产物一致性）** / **FAIL（部署配置）** | 产物哈希仍与报告一致；本地/VM 仍**无 `smartpet_gps_config.h`**，现有 GPS fwpkg 仍是空 SSID 示例构建，直接烧录会保持网络离线；烧录前必须创建本地配置并重建。 |
| 当前手机热点下 PC 实际 IPv4 | **PASS（已核对）** | 当前 WLAN 已连接手机热点，IPv4 **`192.168.43.4/24`**，网关 `192.168.43.1`，DHCP，Internet；**第一轮记录的 `10.62.136.201` 不再适用于当前热点会话**。热点重连后仍需复核 IP。 |
| Qt Server / 环境固件 / GPS 固件 TCP 地址一致性 | **PASS（当前地址数值一致）** / **FAIL（GPS 凭据配置缺失）** | Qt 默认 `192.168.43.4:45678`、`run_client.ps1` 默认同值；环境配置/最终产物 `192.168.43.4:45678`；GPS 模板 `192.168.43.4:45678`；均与当前 PC IPv4 一致。但 GPS 本地配置仍缺失（空 SSID），尚未达到可联网状态；Qt 当前未运行/45678 未监听（预检正常）。 |
| GPS UTC 冷启动行为与待解决问题 | **FAIL / BLOCKED（未改变）** | 源码未变、未修改；首次合法 RMC A 前 `g_utcReady=false`，网络任务仍推迟 TCP 连接/上报；室内无 UTC 冷启动时 Qt 仍看不到 GPS 设备，与“暂无有效定位”验收要求冲突；烧录前需决定修改实现或修订验收方法。 |

### 0.2 COM 端口证据（仅元数据，无串口访问）

通过 `Get-PnpDevice -PresentOnly`、注册表 `HKLM\HARDWARE\DEVICEMAP\SERIALCOMM` 和 `HKLM\SYSTEM\CurrentControlSet\Enum\USB\VID_1A86&PID_7523` 读取（均未打开端口）：

| 端口 | 设备类型 | 硬件 ID / 实例 | USB 位置信息 | 判定 |
|---|---|---|---|---|
| COM3 | 蓝牙链接上的标准串行 | `BTHENUM\...` | 蓝牙虚拟串口 | 不是 BearPi |
| COM4 | 蓝牙链接上的标准串行 | `BTHENUM\...` | 蓝牙虚拟串口 | 不是 BearPi |
| **COM5** | **USB-SERIAL CH340** | `USB\VID_1A86&PID_7523\6&1cb538dd&0&1` | `Port_#0001.Hub_#0002` | **GPS 板（推断）**：当前两块 CH340 之一，阶段二记录仅环境板使用 COM6；无 COM7，COM5 为另一块新增 CH340。需人工核对 USB 插口确认。 |
| **COM6** | **USB-SERIAL CH340** | `USB\VID_1A86&PID_7523\6&22d4cb77&0&1` | `Port_#0001.Hub_#0001` | **环境板**：阶段二 `stage2-final-report.md` / `stage2-section1/2-review.md` 明确使用 COM6 烧录/观察环境板；本次再次枚举到 COM6。 |
| COM7 | 不存在 | — | — | 当前没有 COM7；不要假设/预留无效端口。 |

- 两个 CH340（VID `1A86`、PID `7523`、制造商 `wch.cn`）元数据相同，无法仅凭 USB 描述符区分哪块是环境/GPS 板；**禁止通过打开串口读固件来区分**（本次也未做）。人工确认方法：按 `LocationInformation`（COM5=Hub#2/Port#1，COM6=Hub#1/Port#1）核对实际 USB 插口，或在获授权后仅拔插/观察 PnP（不读写串口）。
- 本次对 COM6 也仅做了 PnP/注册表元数据枚举，**没有读取、写入或占用 COM6/COM5/COM7 或其他串口**；未使用 `SerialPort`、未调用任何串口读写工具、未启动 BurnTool。

### 0.3 当前热点 IPv4 与地址一致性

- 当前网络（只读）：
  - 适配器：`WLAN`（MediaTek Wi-Fi 7 MT7925）；
  - IPv4：**`192.168.43.4/24`**，DHCP 获取，Preferred；
  - 默认网关：`192.168.43.1`；默认路由走 WLAN；
  - 网络配置文件为 Public，IPv4 Internet 可达；
  - 当前 WLAN SSID 与环境配置 `SMARTPET_WIFI_SSID` **匹配（布尔比较为 true；SSID/密码值不在本报告记录）**；环境配置文件仍存在且非空凭据，环境产物配置保护状态未变。
- 地址一致性核对：
  - Qt `AppOptions::listenHost="192.168.43.4"`、`listenPort=45678`；
  - `scripts/run_client.ps1` 默认 `-ListenHost 192.168.43.4 -Port 45678`；
  - 环境本地配置 `SMARTPET_SERVER_HOST="192.168.43.4"`、`SMARTPET_SERVER_PORT=45678`，环境最终产物哈希未变；
  - GPS 配置模板 `SMARTPET_GPS_SERVER_HOST="192.168.43.4"`、`SMARTPET_GPS_SERVER_PORT=45678`；
  - **结论：当前热点会话下三端地址数值一致，第一轮“当前 IP≠192.168.43.4”的地址冲突已解除。**
- 仍需注意：
  - 该地址由手机热点 DHCP 分配，热点重启/更换手机/重连后可能变化；若变化需同步调整 Qt `--host`、GPS 本地配置及环境固件配置（环境固件为编译期地址，可能需要重建）；
  - GPS 本地真实配置仍不存在，空 SSID 问题仍未解决；
  - 当前 Qt 客户端进程未运行、45678 未监听（预检阶段正常）；阶段六测试前需启动 `smartpet_client.exe --host 192.168.43.4 --port 45678 --page 6`（`run_client.ps1` 的 `-Page` 仍只传 0..5，需直接运行 exe 或 UI 点击“宠物定位”）；
  - 当前 Windows 防火墙 Domain/Private/Public 均为关闭；目标演示机仍需确认 TCP 45678 入站放行和手机热点 AP 客户端互访（热点客户端隔离需人工/阶段六确认）。

### 0.4 环境板与 GPS 板当前固件/配置复核

- **环境板**：
  - 仓库本地环境最终联网产物仍为 `build/firmware/smartpet_stage2_configured_all.fwpkg`，1,541,740 字节，SHA256 `11C85BF6EE51AA2DC172E1F9BC4EA4173A18B72A956A3F9B07ACCA4BD13A58BA`，与 `.sha256`/报告一致；
  - 环境源码/配置/产物保护结论不变；
  - **未读取板载固件**（不能操作 COM6/串口），因此“环境板当前实际运行固件版本是否等于该产物”仍为 **BLOCKED/待人工确认**；阶段二报告亦记载该联网产物尚未完成真实硬件回归。
- **GPS 板**：
  - 本地/VM 仍无 `firmware/SmartPetGps/include/smartpet_gps_config.h`（也无 `gps_config.h`）；GPS 源码哈希与上一轮一致（`gps_network_service.c` `3C4F1B6CA768…`、`gps_protocol.c` `0EDFA2AD52CB…`、`smartpet_gps_main.c` `B5DB1446092D…`）；
  - 最终历史产物 `build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg`，1,524,268 字节，SHA256 `02C6C3876944B37559A666D94433E9FFA00DF1C04D70C053AA45921A7452323D`，与 `.sha256`/报告一致；
  - 该产物仍是示例空 SSID 构建（产物包含 `Wi-Fi SSID not configured` 分支），不能联网；**缺失配置仍是 P0 阻塞项**，需人工授权后创建被忽略的本地 `smartpet_gps_config.h`（当前热点 SSID/密码、`192.168.43.4`、`45678`、`bearpi-gps-001`）并重新构建 GPS 固件，不能直接烧录现有包；
  - 未读取 GPS 板当前板载固件（无串口访问）；无法确认其当前是否已烧录任何版本。

### 0.5 GPS UTC 冷启动行为复核

- 源码复核结果与第一轮一致、未被修改：
  - `gps_network_service.c` 中 `g_utcReady` 仅在 `gps_net_observe_utc()` 从合法 RMC A 的 UTC 日期/时间解析成功后置真；
  - 未获得 UTC 时打印 `[GPS-NET] waiting for reliable GPS UTC; no timestamp fabricated, TCP reporting deferred`，并 `continue`，不会调用 `sp_tcp_connect()`；
  - 因此室内无 RMC A 冷启动时不会发送 hello/gps，Qt 不会注册/显示 GPS 设备（只会是未连接状态），不能显示“暂无有效定位/搜索卫星”；有合法 RMC A 取得 UTC 后转入室内，才可能使用已建立/持续的 UTC 基准发送 searching/no_fix。
- 该问题仍未解决，属于烧录前必须人工决策的 **FAIL/BLOCKED**：
  - 方案 A：接受限制，阶段六室内无定位按“先室外取得 UTC→再室内观察无效状态/历史不覆盖”方法验证，并在验收报告如实记录冷启动限制；
  - 方案 B：另行授权修改固件（可信 SNTP/RTC 或协议兼容策略）以在无 RMC A 时发送 searching/unavailable，再重建并回归测试；本次预检不修改固件。

### 0.6 第二轮剩余阻塞项（更新）

1. **P0-1（未解决）**：GPS 真实配置缺失、现有 GPS fwpkg 空 SSID，无法联网；需创建本地被忽略配置并重建 GPS 固件，核对新产物 SHA256。
2. **P0-2（部分缓解/仍动态）**：当前热点 IPv4 已核实为 `192.168.43.4`，与 Qt/环境/GPS 模板地址一致；热点重连可能改变 IP，演示前需复核；环境配置 SSID 与当前热点匹配（密码值未记录）。仍需确认热点 AP 互访/防火墙放行，且 GPS 配置尚未写入。
3. **P0-3（未解决）**：GPS UTC 冷启动无 TCP 行为与“室内显示暂无有效定位”验收冲突，烧录前需决定方案 A/B。
4. **P0-4（未解决）**：无法通过串口读取板载固件版本；环境板当前实际版本及是否需烧录环境联网包仍需人工确认；GPS 板当前固件状态未知。
5. **P0-5（硬件/物理）**：COM5=GPS 板为基于历史 COM6 环境板记录的推断，两块 CH340 无法由 USB 元数据唯一区分；需人工按 USB 位置确认（COM6=`Port_#0001.Hub_#0001`，COM5=`Port_#0001.Hub_#0002`），确认前禁止任何串口/烧录操作。
6. **P0-6（硬件，未变）**：E53-ST1 插接、L80-R 天线/供电、GPIO7/8/10/13/GPIO6 连续性、GPIO10/13 EN/RST 低电平时序、GPIO11 隔离、室外环境及串口用途均需人工确认；阶段六真实证据仍未采集。
7. **工具小项**：`scripts/run_client.ps1` 的 `-Page` 仍只支持 0..5；阶段六直接用 `smartpet_client.exe --host 192.168.43.4 --port 45678 --page 6` 或 UI 导航。

### 0.7 第二轮结论

- 当前两板已通过 USB 枚举为两个 CH340 串口：**COM6（环境板，历史依据）/ COM5（GPS 板，推断）**；未打开/操作任何串口。
- 手机热点下 PC IPv4 已确认 **`192.168.43.4`**，Qt/环境/GPS 模板 TCP 目标地址一致；第一轮 IP 不一致阻塞对当前会话已解除。
- **仍为 BLOCKED，暂不可烧录**：GPS 本地配置缺失/空 SSID、UTC 冷启动验收冲突、板载实际固件版本未知、COM5 物理归属需人工确认、硬件事项未确认。
- 本轮未修改源码、配置、固件或其他用户文件；仅更新本报告；未打开 BurnTool、未烧录、未操作串口、未 commit/push、未恢复根目录 `README.md`。

---

## 1. 检查项总览

| 序号 | 检查项 | 状态 | 简要结论 |
|---|---|---|---|
| 1 | 环境 BearPi 原固件及功能保护 | **PASS**（保护/构建产物）；**BLOCKED**（实际板载版本/回归） | 源码与 VM 副本一致、配置已隔离、环境最终联网产物校验一致；但阶段二报告明确该联网固件尚未烧录做硬件回归，需确认环境板当前实际版本。 |
| 2 | GPS BearPi 阶段二最终固件、构建配置、烧录文件 | **PASS**（源码/构建/产物完整性）；**FAIL**（烧录部署配置） | 9 个源文件、独立构建、产物 SHA256 与报告一致；但本地和 VM 均无 `smartpet_gps_config.h`，现有 `smartpet_gps_stepB_network_fix_all.fwpkg` 用空 SSID 示例构建，网络任务会直接离线，不能直接用于实物联调。 |
| 3 | GPS UART 引脚、波特率、供电、硬件连接 | **PASS**（软件参数）；**BLOCKED**（实物） | 源码确认 UART2 9600 8N1、GPIO7/8、GPIO10/13、未触碰 GPIO11；实物连续性、供电、EN/RST 极性时序、天线与扩展板连接需人工确认。 |
| 4 | GPS 固件 Wi-Fi/TCP Server 地址端口配置 | **FAIL**（真实配置/IP 对齐）；**PASS**（代码参数） | 代码参数/校验/重连逻辑完整；GPS 真实配置缺失，当前 PC WLAN IP 为 `10.62.136.201` 而环境配置/Qt 默认/GPS 模板均为 `192.168.43.4:45678`，必须在热点环境重新确认并可能重建两块固件与调整 Qt 监听参数。 |
| 5 | GPS 上报协议、设备角色、数据来源、时间戳 | **PASS**（协议/角色/来源/UTC 实现）；**FAIL/BLOCKED**（室内无 UTC 冷启动验收要求） | `smartpet/1.0`、`gps_tracker`、`source=hardware`、RMC UTC、无伪造时间均正确；但首次合法 RMC A 前不建立 TCP，室内冷启动无 RMC A 时 Qt 看不到 GPS 设备，无法显示“暂无有效定位”，需人工决定修改策略或接受限制。 |
| 6 | Qt 真实 GPS 接收/SQLite/地图链路 | **PASS**（软件链路）；**BLOCKED**（真实硬件） | 阶段三至五代码/测试/模拟器冒烟证明软件链路可用，数据库 `source` 允许 `hardware`；真实硬件数据尚未接入，受配置/IP/硬件条件阻塞。 |
| 7 | 双 BearPi 隔离及测试方法 | **PASS**（隔离设计与软件验证）；**BLOCKED**（实机并发） | 角色/主设备/喂食器/控制/报警隔离已实现并通过软件测试；第 7 节给出双板联调步骤与预期隔离结果，实机项待授权后执行。 |
| 8 | 阶段六日志、截图、验收证据 | **PASS**（既有软件证据）；**BLOCKED**（硬件证据缺失） | 现有日志/截图均为构建、宿主测试或模拟器数据；无阶段六实物串口、真实 TCP、真实硬件 SQLite/地图证据，需按第 8 节采集。 |

---

## 2. 检查项 1：环境 BearPi 原固件及功能保护（PASS / BLOCKED）

### 2.1 已核实事实

- `firmware/SmartPet/BUILD.gn` 仍为原环境 15 个源文件，包含 `business_logic.c`、`sht30_driver.c`、`bh1750_driver.c`、`light_driver.c`、`motor_driver.c`、`button_driver.c`、`smartpet_protocol.c`、`smartpet_wifi.c`、`smartpet_tcp.c` 等；不包含 GPS 源文件或环境板 GPS 初始化路径。
- 源码静态检索：`firmware/SmartPet/` 未出现 `gps_tracker`、`[GPS]`、`gps_protocol`、`gps_uart`、`UART2` 初始化或 `E53ST1Init/BeepStatusSet`；15 个环境源文件 vs VM SDK `app/SmartPet` 副本 **33 文件全部 SHA256 一致（排除本地凭据配置）**。
- 环境协议角色为 `environment_hub`、`source="hardware"`（`smartpet_protocol.c`），设备 ID 默认 `bearpi-hm-nano2-001`，喂食器 `present=false`，仍为环境监测/控制设备；与 GPS 的 `gps_tracker` 明确区分。
- 凭据保护：
  - 本地 `firmware/SmartPet/include/smartpet_config.h` 存在，SSID/密码均非空（值不在本报告记录）；
  - `.gitignore` 忽略 `smartpet_config.h`；`git check-ignore` 命中；
  - `scripts/sync_bearpi_firmware.ps1` 排除 `smartpet_config.h`；本地与 VM 环境配置 SHA256 一致；配置未进入 Git 跟踪。
- 环境最终产物：
  - `build/firmware/smartpet_stage2_configured_all.fwpkg`，1,541,740 字节；
  - SHA256 `11C85BF6EE51AA2DC172E1F9BC4EA4173A18B72A956A3F9B07ACCA4BD13A58BA`，与 `.sha256` 文件及 `docs/reports/stage2-final-report.md` 一致；
  - 产物静态扫描包含 `smartpet/1.0`、`environment_hub`、`source/hardware`、`[SENSOR] hardware init OK`，验证到已配置 SSID 字面量存在（不输出 SSID/密码）；`gps_tracker`、`TX gps`、`SpGpsTask`、`UART2`、`[GPS]` 计数均为 0；
  - `build/sec6_configured_build.log`：`bearpi_hm_nano_2 build success`，耗时 `0:00:52`，15 个环境源文件目标编译入 `libsmartpet_hw_check.a`。
- GPS 独立固件未链接/初始化环境驱动，双板独立固件方案避免了 E53-ST1 蜂鸣器 GPIO11 与环境板电机 GPIO11 的同板冲突；环境源码未被 GPS 改动。

### 2.2 尚未确认/阻塞项

- `docs/reports/stage2-final-report.md` 明确记录：该联网环境固件构建完成后**尚未烧录/未操作 COM6、未做真实硬件回归、未做端到端联网验证**，且第三/四节修复版传感器/执行器/按键回归仍待实物确认。
- 因此无法仅凭本仓库确认环境板**当前实际烧录的固件版本**是否为上述 `smartpet_stage2_configured_all.fwpkg`；烧录前需人工核对板载固件版本/烧录记录，决定是否重新烧录环境最终联网固件。若重新烧录或热点 IP 变化需要重建环境固件，须按授权流程执行并回归环境遥测/控制/按键/喂食。

**状态：源码保护、配置保护与已构建产物校验 PASS；环境板当前版本与真实硬件回归 BLOCKED。**

---

## 3. 检查项 2：GPS BearPi 阶段二最终固件、构建配置和烧录文件（PASS / FAIL）

### 3.1 已核实事实（源码/构建/产物完整性 PASS）

- `firmware/SmartPetGps/BUILD.gn` 独立静态库 `smartpet_gps`，精确 9 个源文件：
  - `src/smartpet_gps_main.c`
  - `services/gps_service.c`
  - `network/gps_network_service.c`、`network/gps_protocol.c`
  - `network/smartpet_wifi.c`、`network/smartpet_tcp.c`
  - `drivers/gps_uart.c`、`drivers/gps_nmea.c`、`drivers/gps_fix_state.c`
- 不包含环境驱动/业务/按键/灯/电机/I2C 源文件；`gps_service.c` 只初始化 GPIO10/13 和 UART2；启动日志明确 `GPIO11 untouched`；源码/产物未发现 `E53ST1Init`、`BeepStatusSet`、环境入口、`environment_hub`、`telemetry`。
- 本地 `firmware/SmartPetGps/` 全部源码/头文件/BUILD.gn 与 VM `app/SmartPetGps/` 副本 **20 个文件 SHA256 全部一致**（不含 tests/.gitignore）；本地 `network/smartpet_wifi.c/.h`、`smartpet_tcp.c/.h` 与环境固件对应文件内容一致（仅作为独立副本）。
- 真实配置保护：`firmware/SmartPetGps/.gitignore` 忽略 `include/smartpet_gps_config.h`；`git check-ignore` 命中；仓库/VM 均**不存在**真实 `smartpet_gps_config.h` 或 `gps_config.h`，未发现真实密码硬编码/进入 Git。
- 阶段二最终产物：
  - 文件：`build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg`，1,524,268 字节；
  - SHA256：`02C6C3876944B37559A666D94433E9FFA00DF1C04D70C053AA45921A7452323D`，与 `.sha256` 文件及 `docs/reports/gps-stage2-stepB-review.md` 一致；
  - 构建日志：`build/firmware/gps_stepB_fix_build.log`，`bearpi_hm_nano_2 build success`，耗时 `0:00:52`，`gps_network_service.o`/`gps_protocol.o` 重新编译并归档入 `libsmartpet_gps.a`；构建错误/编译警告 0（仅有 OHOS/ccache 环境提示）；
  - 产物静态检查：`smartpet/1.0`、`gps_tracker`、`hardware`、`TX hello/TX heartbeat/TX gps`、`waiting for reliable GPS UTC`、`stable session ended`、`[GPS] init OK`、`UART2 9600 8N1` 均存在；`1970-01-01T00:00:00.000Z`、环境入口/驱动禁词/遥测/`environment_hub` 均为 0；
  - 历史产物 `smartpet_gps_stepB_network_all.fwpkg`、`smartpet_gps_stepB_all.fwpkg` 保留但不应作为最终烧录版本。
- SDK 当前状态（只读）：
  - `Z:\...\app\BUILD.gn` 当前激活项为 `SmartPet:smartpet_hw_check`（环境），GPS 副本存在但未激活；
  - 这是阶段二“临时切换激活项构建 GPS 后恢复环境激活”的结果，不是 GPS 源码缺失；后续若获授权重建 GPS，必须按受控方式临时切换并恢复，不覆盖环境配置/产物。

### 3.2 阻塞性发现（配置/部署能力 FAIL）

- **本地与 VM 均缺少 `firmware/SmartPetGps/include/smartpet_gps_config.h`**；构建只能回退到 `smartpet_gps_config.example.h`：
  - `SMARTPET_GPS_WIFI_SSID = ""`、`SMARTPET_GPS_WIFI_PASSWORD = ""`；
  - `SMARTPET_GPS_SERVER_HOST = "192.168.43.4"`、`PORT=45678`；
  - 设备 ID `bearpi-gps-001` 等默认值。
- 产物静态字符串中确认存在 `"Wi-Fi SSID not configured; create smartpet_gps_config.h ... network stays offline, GPS task continues"` 分支；`gps_network_service_task()` 在任务开头检查 `sp_wifi_ssid_is_configured(SMARTPET_GPS_WIFI_SSID)`，空 SSID 直接打印错误并 `return`，**不会关联 Wi-Fi、不会建立 TCP、不会上报任何 hello/heartbeat/gps**。
- 结论：**现有 `smartpet_gps_stepB_network_fix_all.fwpkg` 是“代码/协议验证通过的构建产物”，但不是可直接烧录部署的联网固件**。任何实物烧录前必须：
  1. 按模板创建本地被忽略的 `firmware/SmartPetGps/include/smartpet_gps_config.h`；
  2. 填入真实热点 SSID/密码（不写入报告/日志/Git）、当前 PC 热点 IPv4、端口；
  3. 将 GPS 源码连同本地配置同步到 SDK 受控构建目录（确保配置权限/不入库），临时切换 `app/BUILD.gn` 激活 GPS，重新 `hb build`，构建后恢复环境激活项与旧库/产物；
  4. 记录新产物 SHA256/构建日志；烧录前核对哈希；
  5. 检查本地/VM 配置不被 `scripts/sync_bearpi_firmware.ps1` 误同步（该脚本当前仅同步环境且只排除 `smartpet_config.h`，没有 GPS 同步/排除逻辑，需手工控制，不修改脚本）。

**状态：源码/构建/产物完整性 PASS；真实网络配置与可直接烧录性 FAIL（烧录前必须解决）。**

---

## 4. 检查项 3：GPS UART 引脚、波特率、模块供电及硬件连接（PASS / BLOCKED）

### 4.1 软件配置（PASS）

| 项目 | 源码/配置证据 | 检查结论 |
|---|---|---|
| UART 总线 | `gps_config.example.h`: `GPS_UART_BUS 2`；`gps_uart.c`: `((uart_bus_t)GPS_UART_BUS)` | UART2 |
| 波特率/格式 | `gps_config.example.h`: `GPS_UART_BAUD_RATE 9600U`；`gps_uart.c`: `UART_DATA_BIT_8`、`UART_STOP_BIT_1`、`UART_PARITY_NONE`、`UART_FLOW_CTRL_NONE` | **9600 8N1 无流控** |
| 引脚 | `gps_uart.c`: `pins.tx_pin = S_MGPIO8`、`pins.rx_pin = S_MGPIO7`、`cts_pin/rts_pin = PIN_NONE`；阶段 0 核对 SDK ASIC `uart_port_config_pinmux(UART_BUS_2)` 配置 GPIO6/7/8，GPIO7=RXD、GPIO8=TXD，同时触及 GPIO6 RTS 复用 | 软件映射 GPIO7/8；GPIO6 被 pinmux 触及 |
| 接收机制 | RX 回调 `uapi_uart_register_rx_callback` 条件 `FULL_OR_SUFFICIENT_DATA_OR_IDLE`，触发尺寸 128，硬件缓冲 512B，静态环形缓冲 1024B；任务每轮最多 256B；回调只拷贝/计数 | 不使用阻塞 `uapi_uart_read`/`IoTUartRead`/`E53ST1ReadData` |
| NMEA/定位参数 | 最大句子 160B；`GPS_FIX_TIMEOUT_MS 5000ms`；解析 `GPRMC/GNRMC` + XOR 校验和 + A/V/半球/范围；NMEA 状态机支持 searching/no_fix/fixed/unavailable | 静态检查通过（步骤 A 19 组/1304 检查与步骤 B 回归 PASS） |
| GPS 控制引脚 | `gps_service.c`: GPIO10（`GPS_RST_GPIO`）配置 GPIO 输出低；GPIO13（`GPS_EN_GPIO`）配置 GPIO 输出低；不初始化 GPIO11、不调用 `E53ST1Init`/`BeepStatusSet`/PWM/I2C/灯/电机/按键 | 独立 GPS 板；GPIO11/环境外设未触碰 |
| 任务/隔离 | `smartpet_gps_main.c`: `SpGpsTask` 优先级 22、栈 8KB；`SpNetworkTask` 优先级 23、栈 10KB；网络任务只读 `gps_service_get_snapshot()` 互斥快照，不访问 UART/GPIO | 软件隔离结构成立；实机优先级/栈/阻塞需阶段六验证 |
| 环境板保护 | 环境板 GPIO9/11/15/16/3 分别用于灯/电机/I2C/按键；GPS 独立固件不编译环境驱动；双板不共享 GPIO | 双板无 GPIO11 同板冲突 |

### 4.2 必须由人工确认的硬件事项（BLOCKED）

仓库/任务资料中没有 E53-ST1/L80-R 实物原理图或接线照片，仅能依据 SDK 参考源码和阶段 0 审计；以下项无法用源码确认，**烧录/上电前必须人工检查**：

1. **扩展板安装**：BearPi B 与 E53-ST1 插接方向/排针接触可靠，供电跳线/开关（若有）处于工作状态；确认 E53-ST1 与 BearPi-HM Nano 2 引脚定义匹配。
2. **GPS 天线**：L80-R 天线座/天线连接可靠、无松动；室外水平或朝天放置；确认天线类型与接口匹配。
3. **UART 连通性**：GPIO7（UART2 RXD）、GPIO8（UART2 TXD）到 E53-ST1/L80-R 的收发引脚连续性；是否需要交叉连接/板载已固定连线；确认 GPIO6 UART2 RTS 复用不会与扩展板其他电路冲突。
4. **GPIO10 / GPIO13**：GPS_RST（GPIO10）与 GPS_EN（GPIO13）到模块的连线、所需有效电平、上电/复位时序。**注意：当前固件参照 SDK 参考代码只把 GPIO10/13 置低一次，没有复位脉冲或使能拉高动作**；必须确认低电平是否真正使能 L80-R/符合 E53-ST1 电路，否则可能出现“固件运行正常但模块无输出”的假故障。
5. **模块供电**：确认 E53-ST1/L80-R 所需供电电压/电流、GND 共地、上电是否稳定；确认 UART 电平与 BearPi 3.3V IO 兼容；不要在未确认前长时间上电或热插拔。
6. **串口调试**：确认两块板各自 USB/COM 端口映射与串口日志端口；**本次预检未连接或操作 COM6/任何串口**；后续阶段六须人工确认后使用，避免把 GPS 板日志与命令发到错误端口。
7. **物理环境**：室外开阔天空、远离遮挡/金属/强干扰；携带两块板固定可靠，防止杜邦线/天线松脱。

**状态：软件引脚/波特率/协议参数 PASS；实物供电/连接/EN-RST 时序/天线/串口映射 BLOCKED（需人工确认）。**

---

## 5. 检查项 4：GPS 固件 Wi-Fi、TCP Server 地址和端口配置（静态 PASS / 部署 FAIL）

### 5.1 源码与参数（PASS）

- `firmware/SmartPetGps/include/smartpet_gps_config.example.h`：
  - `SMARTPET_GPS_WIFI_SSID=""`、`PASSWORD=""`（空示例，必须本地覆盖）；
  - `SMARTPET_GPS_SERVER_HOST="192.168.43.4"`、`SMARTPET_GPS_SERVER_PORT=45678`；
  - `DEVICE_ID="bearpi-gps-001"`、`DEVICE_NAME="SmartPet GPS BearPi"`、`MODEL="BearPi-HM Nano 2 + E53-ST1 (L80-R)"`、`FIRMWARE_VERSION="0.1.0-gps"`；
  - `HEARTBEAT_INTERVAL_MS=2000`、`REPORT_INTERVAL_MS=1000`、`WIFI_TIMEOUT_MS=15000`；
  - `RECONNECT_MIN_MS=500`、`RECONNECT_MAX_MS=5000`、`STABLE_CONNECTION_MS=30000`。
- `gps_network_service.c`：
  - 校验 SSID 非空、server host 非空、端口 `1..65535`；不合法打印错误并保持网络离线，不终止 GPS 任务；
  - Wi-Fi STA 使用复制自环境固件的 `smartpet_wifi.c`（内容与环境文件一致）；连接/关联/DHCP 带超时，失败按 500→1000→2000→4000→5000ms 指数退避封顶；
  - TCP 使用复制自环境固件的 `smartpet_tcp.c`，`inet_pton(AF_INET, host)` 仅接受 **IPv4 字面量**（不支持主机名/DNS），`sp_tcp_connect` 阻塞连接在独立 `SpNetworkTask` 中；
  - 连接失败/短会话递增退避，只有会话持续 ≥30s 稳定后才重置最小退避；断线检测包括 peer close/recv error/发送失败/Wi-Fi link-DHCP 丢失；
  - 日志输出 `device_id`、server host/port、心跳/上报周期，不输出密码/SSID；配置与源码分离，本地配置文件被 `.gitignore` 忽略。
- Qt 端默认：`AppOptions::listenHost="192.168.43.4"`、`listenPort=45678`；`scripts/run_client.ps1` 默认 `-ListenHost 192.168.43.4 -Port 45678`。

### 5.2 当前阻塞问题（FAIL / 烧录前必须解决）

1. **GPS 本地配置不存在**：本地与 VM 均无 `smartpet_gps_config.h`；现有 GPS 产物使用空 SSID，直接烧录将停留在网络离线状态（见第 3.2 节）。
2. **当前 PC 网络与硬编码地址不一致**（只读检查）：
   - 当前 Windows WLAN 接口 IPv4 为 **`10.62.136.201`**（网络 `莞工全光无线`，Public，Internet）；当前未连接手机热点；
   - 环境固件配置与已构建环境产物中 `SMARTPET_SERVER_HOST` 为 `192.168.43.4`；Qt 默认监听也是 `192.168.43.4:45678`；GPS 模板默认同样为 `192.168.43.4:45678`；
   - 若阶段六使用手机热点且 PC 获得地址不是 `192.168.43.4`，则 Qt 默认监听会失败/ `smartpet_client` 报监听错误，且环境固件（已编译主机地址）与 GPS 固件均无法连到 PC；**必须在使用手机热点时实测 PC WLAN IPv4**，然后：
     - Qt 用 `--host <实际PC热点IP> --port 45678`（或修改启动脚本参数，但不能改配置时直接传参）；
     - GPS 本地配置写入相同 `<实际PC热点IP>`/45678 后重建；
     - 若实际 IP 不是 `192.168.43.4`，环境固件也需要更新本地 `smartpet_config.h` 后重新构建（当前构建产物写死 192.168.43.4），否则环境板也连不上；
     - 记录并在报告中写“实际测试时 PC 热点 IP”，不写热点密码。
3. **Windows 防火墙/网络类型**：当前机器防火墙配置文件 `Domain/Private/Public` 均为 `Enabled=False`，未发现 smartpet 或端口 45678 专用规则；当前 WLAN 为 `Public`。目标演示机若启用防火墙或切换到其他设备，需确保允许 `smartpet_client.exe` 或 TCP 45678 入站，并确认手机热点关闭“客户端隔离/AP 隔离”。当前防火墙关闭只是本机现状，不代表其他机器。
4. **工具脚本小限制（不阻塞固件，但影响操作便利）**：`scripts/run_client.ps1` 的 `-Page` 仅在 `0..5` 时传 `--page`，无法通过该脚本直接打开第 7 页“宠物定位”（索引 6）；阶段六应直接运行 `smartpet_client.exe --host <IP> --port 45678 --page 6` 或启动后人工点击“宠物定位”。本阶段不修改脚本。
5. **凭据保护**：真实 Wi-Fi 密码只能写入被 `.gitignore` 忽略的本地配置；禁止写入报告、日志、截图或提交 Git。注意环境固件旧代码有打印 SSID 的日志语句、GPS 日志不打印 SSID/密码；采集串口日志后对外提交前应按要求脱敏（本次不改固件）。

**状态：代码级地址/端口/校验/重连参数 PASS；真实配置、实际热点 IP 对齐和部署可用性 FAIL（烧录前必须解决）。**

---

## 6. 检查项 5：GPS 上报协议、设备角色、来源标识和时间戳（PASS / BLOCKED）

### 6.1 已核实协议实现（PASS）

| 项目 | 实际实现/证据 | 结论 |
|---|---|---|
| 协议版本/帧格式 | `gps_protocol.h`: `GPS_PROTOCOL_VERSION "smartpet/1.0"`；`gps_protocol.c` 使用 cJSON 输出紧凑单行 JSON + `\n` | 与 Qt `MessageFramer`/`decodeFrame` 的 LF 分帧/`smartpet/1.0` 一致 |
| 角色/能力 | `gps_protocol_build_hello`: payload `role="gps_tracker"`、`capabilities=["heartbeat","gps"]`、默认占位 `state`（`mode=manual, light_on=false, motor_on=false`, 8 项默认 thresholds, `feeder.present=false, capacity_g=0, stock_g=0`） | Qt 阶段三白名单和阶段四设备隔离兼容 |
| 来源标识 | `GPS_PROTOCOL_SOURCE "hardware"`，所有信封 `source="hardware"`；模拟器 `source="simulation"`；Qt `GpsService`/`GpsRepository`/地图载荷保留 `source`；SQLite `gps_location.source CHECK IN ('simulation','hardware')` | 硬件/模拟器严格区分 |
| 消息范围 | 仅 `hello`、`heartbeat`、`gps`，无 `request_id`、无 ACK 命令处理；网络任务只做有界 RX 丢弃以检测关闭/错误 | 与 Qt 设计一致；GPS 不支持控制命令 |
| GPS valid | `valid=true` 强制 `status="fixed"` 且纬度 `[-90,90]`、经度 `[-180,180]`；payload 含 `latitude/longitude`；不发送 `altitude_m/satellites` | 满足阶段三协议；不伪造海拔/卫星数 |
| GPS invalid | 仅 `searching/no_fix/unavailable` 且 `valid=false`；payload 不含 `latitude/longitude`；`FIXED` 但 `valid=false` 的防御分支按 `no_fix` 不发送坐标 | 无效不覆盖当前坐标；不伪造 |
| NMEA/坐标 | `gps_nmea.c/.h` 支持 `$GPRMC/$GNRMC`、XOR 校验、A/V 状态、半球符号、`ddmm.mmmm/dddmm.mmmm` 十进制度转换、范围和字段校验；拒绝错误/超长/不完整句子 | 步骤 A 19 组 1304 检查 PASS；实机 talker/输出语句/校验和需阶段六确认 |
| 定位状态机 | `UNAVAILABLE/SEARCHING/NO_FIX/FIXED`；合法 RMC A→FIXED 并更新历史；RMC V→NO_FIX 保留历史；FIXED 超过 `GPS_FIX_TIMEOUT_MS=5000`→NO_FIX；无数据保持 SEARCHING | 不依赖非零坐标；`(0,0)` 可合法；阶段 A 测试覆盖 |
| 时间戳 | `gps_protocol_format_utc_timestamp()` 仅接受真实 Unix UTC 毫秒，输出 24 字符 ISO UTC；`gps_network_service.c` 用合法 RMC A 的 UTC 日期/时间 `ddmmyy/hhmmss[.sss]` 建立 UTC 基准，单调时钟推进；`gps_protocol_parse_rmc_utc()` 严格校验日历/时间；非法/缺失不伪造；heartbeat 的 `uptime_ms` 仅为负载字段 | 去除 `1970` 伪日期；Qt `parseIsoTimestamp` 接受该 ISO UTC；Qt 历史排序仍用 `received_at` |
| seq/重连 | 每会话 `seq=0`，hello seq1，随后立即当前 gps seq2，之后递增；断线重连新会话重置；不重放旧队列；发送失败/peer close 触发退避重连 | 与 Qt `seq` 严格递增/新连接重置规则一致 |
| 任务隔离 | GPIO/解析/快照在 `SpGpsTask`，Wi-Fi/TCP/JSON 在 `SpNetworkTask`；网络故障不影响 GPS 任务；UART 初始化失败设置 UNAVAILABLE 后仍创建网络任务 | 代码结构上满足“异常不影响其他任务”；实机 RTOS 行为待验证 |

### 6.2 阻塞性行为：无可靠 UTC 前不建立 TCP（FAIL/BLOCKED，烧录前必须决策）

- `gps_network_service_task()` 在 Wi-Fi 关联成功后读取快照并调用 `gps_net_observe_utc()`；若 `g_utcReady == false`，打印 `waiting for reliable GPS UTC; no timestamp fabricated, TCP reporting deferred`，然后每 1s 循环等待，**不会执行 `sp_tcp_connect()`，不会发送 hello/heartbeat/gps**。
- 合法 RMC A 是唯一 UTC 来源；室内冷启动（或 UART/模块初始化失败）没有合法 RMC A → `g_utcReady` 永远为 false。
- 结果：**室内无定位冷启动时，Qt 根本看不到 `gps_tracker` 设备，只会显示未连接 GPS 设备；不会显示“搜索卫星/暂无有效定位/定位不可用”。** 这不满足阶段六任务第 9 项“室内无定位时界面显示‘暂无有效定位’”的字面要求（虽然确实没有伪造位置）。
- 该限制在 `docs/reports/gps-stage2-stepB-review.md` 第 7 节已记录为待决策项；阶段四/五平台测试通过是以模拟器直接发 `searching/no_fix/unavailable` 状态为前提，不能替代真机冷启动场景。
- **烧录前必须二选一**：
  1. **接受并修改验收方法**：明确室内冷启动无 RMC A 时 Qt 显示“未连接 GPS 设备/等待可靠 UTC”为已知限制，阶段六室内无定位演示改为“先室外获得过合法 RMC A（已有 UTC），再移至室内观察 RMC V/超时后的 searching/no_fix、无效不覆盖/历史保留”；需在验收报告中如实标注，不宣称冷启动室内显示“暂无有效定位”。
  2. **修改固件实现**（需另行授权，阶段六预检不修改）：设计可信时间源（启用并验证 SNTP/RTC，或协议支持无可信时间状态）以在无 RMC A 时安全连接并上报 `searching/unavailable`，随后重新构建、回归步骤 A/B 和 Qt 协议测试；不能伪造 UTC。
- 在该决策完成前，阶段六“室内无定位”验收项按字面要求为 **FAIL/BLOCKED**。

**状态：协议/角色/来源/有效无效/时间戳实现 PASS；室内冷启动无 UTC 场景与验收要求冲突 FAIL/BLOCKED（需决策）。**

---

## 7. 检查项 6：Qt 端真实 GPS 数据接收、SQLite 保存和地图显示链路（PASS / BLOCKED）

### 7.1 软件链路检查（PASS）

- **接收/分发**：
  - `common/protocol_codec.cpp` 已允许 `gps`，`common/protocol.cpp` 允许 `role="gps_tracker"`，`validateGpsPayload` 校验 `valid/status/lat/lon`、范围、有限数、无效状态不得带坐标；
  - `DeviceService::onMessageReceived` 对 `gps` 走独立分支，仅 `gps_tracker` 可发送 `gps`；GPS 的不可控消息/控制命令被拒绝；GPS 不进入 `telemetry`/环境报警；`message_received` 日志类别 `gps`；
  - 真实硬件 `source="hardware"` 通过协议校验；`DeviceService::handleHello` 将 GPS 占位快照强制 `hasFeeder=false`、容量/余量 0，并排除出环境主设备选择；
  - `DeviceService::loadPersistedDevices` 加载历史设备时继续排除 GPS 主设备；已通过阶段五集成/持久化测试。
- **业务与 SQLite**：
  - `GpsService` 监听 `gpsMessageReceived`，有效点写入 `GpsRepository::addValidSample`，无效点只更新状态不写库；断线/心跳超时清空实时坐标并保留 `lastValid*`；`source` 从消息保存到 `GpsSample`/`gps_location`；
  - `DatabaseManager::migrateSchema()` 版本 2 创建 `gps_location`（`source CHECK IN ('simulation','hardware')`、`valid CHECK`、经纬度范围 CHECK）和两个索引；`legacyV1DatabaseMigratesWithoutDataLoss` 已验证旧环境/设备/喂食数据不丢；
  - `GpsPage` 显示 `sourceDisplayName("hardware")` 为“硬件(hardware)”、当前坐标仅在线有效显示；无效/离线当前坐标显示 `--`，历史表保留；`mapSnapshotJson/mapStateMessage/mapUpdateMessage/mapTrackMessage` 输出 `source`、`last_valid_*`，无效/离线不发送当前 `latitude/longitude`；
  - 阶段五自动化基线：`ctest` **5/5 PASS**（协议 60、自动策略 5、模拟器 GPS 5、数据库 11、集成 10）；旧环境协议 C 回归 **8493 checks/0 failures**；阶段五实际进程冒烟只验证 `simulation` 数据链，**没有验证 `hardware` 真实设备**（阶段五报告已明确）。
- **Qt 运行环境**：
  - `build/qt_client/smartpet_client.exe` 存在（1,701,017 字节，SHA256 `7C90695833B0C5092BC39EF06BFCBBECA344E13C1BC2BDB620A967618ECE568D`）；
  - WebView2 Runtime 本机检测到 `159.0.4402.78`；Leaflet/OSM 资源在 `build/qt_client/resources/gps`；WebView2 地图宿主阶段四/五已验证（模拟数据场景）；
  - 真实硬件来源 `hardware` 的页面显示/数据库记录/地图在代码上支持，但尚无实测记录。

### 7.2 真实硬件链路阻塞与注意点（BLOCKED）

- 当前缺少真实 `source=hardware` 消息；受 GPS 空 SSID、PC 热点 IP 不一致、未烧录/未授权硬件阻塞。阶段五模拟器截图/数据库（`source=simulation`）不能作为阶段六真实硬件验收证据。
- Qt 默认监听 `192.168.43.4:45678`；当前 PC WLAN 为 `10.62.136.201`，阶段六必须使用 `--host <当前热点 IP>` 或对齐配置；否则 Qt 监听启动失败，GPS/环境均无法连接。
- Qt `GpsPage` 当前设备选择来自 `GpsService` 的 GPS 设备列表，不依赖 `primaryDeviceId`；环境页面仍只显示环境主设备；地图 OSM 瓦片需要互联网，演示环境需确认 PC 能访问 `https://tile.openstreetmap.org`。
- `scripts/run_client.ps1` 的 `-Page` 范围未覆盖 `6`，阶段六请直接运行可执行文件参数或 UI 点击进入“宠物定位”。

**状态：Qt 软件接收/数据库/地图链路 PASS（阶段三至五测试覆盖）；真实硬件接入 BLOCKED。**

---

## 8. 烧录前必须解决的问题（按优先级）

> 以下问题在本阶段**均未修改处理**（只读预检），需用户审核/授权后再进行相应修改/构建/烧录。

### P0-1：GPS 本地真实配置缺失，现有 GPS fwpkg 不能联网（FAIL）
- 事实：本地/VM 都没有 `firmware/SmartPetGps/include/smartpet_gps_config.h`；当前 `smartpet_gps_stepB_network_fix_all.fwpkg` 使用空 SSID 示例构建，产物包含 `Wi-Fi SSID not configured` 分支，任务启动即网络离线。
- 解决：创建本地被忽略的 `smartpet_gps_config.h`（按 `smartpet_gps_config.example.h`），填写真实热点 SSID/密码、目标 PC 热点 IPv4、端口 45678、设备 ID 保持 `bearpi-gps-001`；重新按受控流程构建 GPS 固件，核对 SHA256/构建日志，替换旧的待烧录包；凭据不得进入 Git/报告/日志。

### P0-2：热点/PC IPv4 与编译地址不一致，环境固件可能需要重建（FAIL/BLOCKED）
- 事实：当前 PC WLAN IPv4 `10.62.136.201`（非热点会话），Qt 默认、环境配置/产物、GPS 模板均硬编码 `192.168.43.4:45678`。
- 解决：阶段六开始前先连接手机热点并记录 PC WLAN IPv4；确认热点允许客户端互访、关闭 AP 隔离；若实际 IP ≠ `192.168.43.4`：
  - Qt 启动传 `--host <实际IP> --port 45678`；
  - GPS 本地配置与重建使用 `<实际IP>`；
  - 环境本地 `smartpet_config.h` 更新 `<实际IP>` 后需重新构建环境固件（不可用旧地址产物），并重新校验产物/环境回归；
  - 若热点能给 PC 固定 `192.168.43.4`，可保留现有环境产物，但仍需验证当前 Qt 监听绑定成功与端口可达。
- 同时确认目标运行机 Windows 防火墙允许 TCP 45678 入站（当前测试机关闭防火墙，不可假定其他机器）。

### P0-3：室内无 UTC 冷启动与阶段六“室内无定位显示暂无有效定位”冲突（FAIL/BLOCKED）
- 事实：GPS 固件在获得首个合法 RMC A 的 UTC 前不建立 TCP、不发送 hello/gps；室内冷启动无 RMC A 时 Qt 不会看到 GPS 设备，只会显示未连接设备。
- 解决/决策：烧录前必须明确：
  - 方案 A（不改固件）：修订验收方法，冷启动室内记录为已知限制；室内无定位状态测试改为先室外取得 UTC/定位后再转入室内，验证 RMC V/超时/无效不覆盖与页面“暂无有效定位/搜索卫星”；验收报告如实注明。
  - 方案 B（另行授权改固件）：增加可信 UTC 来源（SNTP/RTC 验证）或协议兼容策略，使无 RMC A 也能上报 searching/unavailable；修改后必须重新构建/烧录前回归步骤 A/B 及 Qt 端测试，严禁伪造时间。
- 未决策前不得宣称阶段六“室内无定位”项通过。

### P0-4：确认环境板当前固件与是否重新烧录（BLOCKED）
- 阶段二报告明确环境最终联网固件尚未烧录并做硬件回归；当前环境板实际固件版本/是否带联网配置未知。
- 烧录前人工确认环境板当前版本；若烧录 `smartpet_stage2_configured_all.fwpkg`（SHA256 `11C85BF6...A13A58BA`）或重建版本，需安排环境监测/控制/按键/喂食回归并记录固件版本/哈希。

### P0-5：构建/部署隔离与产物管理（PASS 前提下的操作要求）
- 当前 SDK `app/BUILD.gn` 激活环境 `SmartPet:smartpet_hw_check`，GPS 副本未激活；后续 GPS 重建必须沿用阶段二受控切换/恢复流程，备份 `app/BUILD.gn`、环境库/产物，构建后恢复环境激活并清理 GPS 临时库副本，避免混链/覆盖环境产物；
- 同步 GPS 本地配置时不得把 `smartpet_gps_config.h` 提交/纳入报告；现有 `sync_bearpi_firmware.ps1` 只针对环境，操作 GPS 时使用受控手工复制；
- 烧录前核对两份 fwpkg 的 SHA256 与构建日志，禁止误用 `smartpet_stage2_final_all.fwpkg`（空 SSID 兜底）或旧 GPS 历史包。

### P0-6：凭据与日志脱敏
- 阶段六采集串口/Wi-Fi 日志和截图后，确保不包含 Wi-Fi 密码；不在报告/聊天/文件/命令行参数公开密码；环境固件串口日志目前会打印 SSID（`network_service.c` 日志），如对外提交需脱敏/避免截取该行；本报告未记录任何 Wi-Fi 凭据。

---

## 9. 需要人工确认的硬件事项清单

| 编号 | 确认事项 | 当前状态 | 说明/确认方法 |
|---|---|---|---|
| HW-01 | 两块 BearPi 开发板型号/供电/USB 数据线/串口端口映射 | BLOCKED | 不连接/不操作 COM6；授权后逐一确认设备管理器端口、板卡丝印/标识，避免把日志/命令发错板。 |
| HW-02 | 环境板 + E53_IA1 当前固件版本与传感器/执行器/按键硬件状态 | BLOCKED | 确认是否需烧录环境最终联网固件；检查 E53_IA1 插接、I2C 传感器、灯/电机/按键，授权后做环境回归。 |
| HW-03 | GPS 板 + E53-ST1 插接方向、排针接触、供电/地/电平 | BLOCKED | 检查扩展板与 BearPi B 接口方向/引脚、模块供电电压/电流、UART 3.3V 兼容；仓库无原理图/照片，不能凭源码确认。 |
| HW-04 | L80-R 天线连接、天线朝向/室外环境 | BLOCKED | 检查 IPEX/天线座牢固、天线朝天/开阔；室内先确认是否能输出 RMC A，记录卫星/定位状态（不伪造）。 |
| HW-05 | GPIO7/8/10/13（及 GPIO6 RTS）连通性与 GPIO10/13 EN/RST 有效电平时序 | BLOCKED | 固件按 SDK 参考输出 GPIO10/13 低电平，无复位脉冲/使能拉高；需核对 E53-ST1 电路/实测确认模块是否唤醒；检查 GPIO11 不被使用/无冲突。 |
| HW-06 | 手机热点参数与 PC 当前 WLAN IPv4、AP 客户端互访 | BLOCKED | 启动阶段六热点后确认 PC 地址、热点隔离设置；与 P0-2 对齐；密码不写入报告。 |
| HW-07 | Windows 防火墙/杀毒、WebView2 Runtime、OSM 互联网访问 | PARTIAL / 需确认 | 本机 WebView2 `159.0.4402.78` 已确认、当前防火墙关闭；目标环境仍需确认允许 TCP 45678 入站和 OSM HTTPS 瓦片访问。 |
| HW-08 | 串口/USB 供电稳定性、上电/复位操作顺序 | BLOCKED | 两块板同时上电/复位后确认无掉电/重启循环；GPS 板与电脑共享热点；不热插拔 GPS/天线。 |

---

## 10. 双 BearPi 同时运行时设备隔离与测试方法（软件 PASS / 实机 BLOCKED）

### 10.1 隔离规则与预期

| 维度 | 环境板 BearPi A | GPS 板 BearPi B | Qt 预期行为 |
|---|---|---|---|
| 设备 ID | `bearpi-hm-nano2-001`（环境配置默认） | `bearpi-gps-001` | 两个独立 TCP 会话，互不覆盖 |
| 角色 | `environment_hub` | `gps_tracker` | 仅环境角色参与 `primaryDeviceId`；GPS 永不成为环境主设备 |
| 来源 | `hardware` | `hardware` | `device_log`、`environment_data`、`gps_location` 均标记 `hardware` |
| 喂食器 | `feeder.present=false`（真实环境板无喂食器）；模拟喂食器由独立软件/模拟设备承担 | 占位 `feeder.present=false`、容量/余量 0 | `FeedingService` 不会把 GPS 当喂食器；顶栏/喂养页不被 GPS 改变 |
| 消息链 | `telemetry/status/ack/event/heartbeat` | `hello/heartbeat/gps`（无 ACK/无控制命令） | GPS 独立进入 `GpsService`/`gps_location`；不进入环境遥测/报警/控制；控制命令不发送给 GPS |
| 离线/重连 | 环境心跳超时/断线重连 | GPS 心跳超时/TCP 断线重连，离线保留历史 | GPS 离线只由 GPS 页显示；不产生环境 `device_offline` 报警；环境继续运行 |
| 地图/历史 | 环境历史页面 | GPS 页面 Marker/Polyline/历史表按 `device_id=bearpi-gps-001` 过滤 | 环境数据与 GPS 轨迹互不混写 |

### 10.2 建议阶段六执行步骤（待授权后进行，本次不执行）

1. **前置检查**：完成第 8/9 节决策和配置；记录两块板固件哈希/版本、PC 热点 IP、测试时间/地点/天气、热点信息（不含密码）；清空/新建本次专用 Qt 数据目录，确保无模拟器进程/模拟数据流入；启动 Qt（`smartpet_client.exe --host <PC热点IP> --port 45678 --page 6`，或打开后人工进入“宠物定位”）；确认环境/控制/喂养页面可正常打开。
2. **上电/串口**：授权后为两块板接 USB 串口并记录各自端口日志；确认 GPS 板日志 `[GPS] init OK: UART2 9600 8N1, GPIO10=RST low, GPIO13=EN low, GPIO11 untouched`，环境板确认传感器/网络任务启动；确认 Wi-Fi 关联/DHCP、TCP client connected（GPS 需先获得可靠 UTC）。
3. **室内冷启动记录**：记录 GPS 是否收到 RMC A；按 P0-3 已确认的验收口径记录（无 UTC 时 Qt 未连接属已知限制；不得伪造“暂无有效定位”通过）。
4. **室外 GPS 有效定位**：开阔环境天线朝天，等待合法 RMC A；记录串口 `[GPS] state=fixed...`、`relay UTC available`、`TX hello seq=1`、`TX gps seq=2 valid=1 status=fixed`；Qt GPS 页确认设备在线、来源“硬件(hardware)”、有效经纬度、当前时间/接收时间、地图当前 Marker/轨迹、SQLite 历史；核对经纬度格式/范围及走动变化。
5. **双板并发环境回归**：环境板在线后确认 Qt 环境页显示 `bearpi-hm-nano2-001` 真实 `hardware` 遥测；确认顶栏环境设备为环境主设备、储粮显示/喂养模拟器仍正常（环境板无喂食器）；执行手动/自动模式切换、灯/电机命令并核对 ACK/状态（按硬件安全操作），验证 GPS 在线/上报不抢占环境主设备、不触发环境报警、不改变环境数据；进行按键本地操作回归。
6. **轨迹走动/历史查询**：携带 GPS 板在室外步行 1–2 分钟，记录起点/终点/时长/距离/方向；Qt GPS 页观察 Marker/Polyline/历史表增长；在 SQLite 查询 `gps_location` 的 `source='hardware'` 行、`device_id`、经纬度范围与按时间排序的轨迹；验证重启 Qt/重新加载历史可查询。
7. **无效/无 Fix 状态**：在已取得 UTC 后移至室内/遮挡处，观察串口 RMC V/超时与 `TX gps valid=0 status=searching/no_fix`；Qt 当前坐标变为 `--`、显示搜索/暂无有效定位、最近有效灰色历史点保留、历史表不新增无效点；如发生 GPS 驱动/UART 失败记录 `UNAVAILABLE` 状态和影响范围（其他设备/环境页面保持正常）。
8. **断线/重连**：临时关闭/远离热点或停止 Qt 服务端，记录串口连接失败/指数退避日志；恢复热点或重启 Qt，确认两块板自动重连、GPS 新会话 `seq=1` 重新 hello 并恢复有效定位上报、环境遥测恢复；检查 Qt 离线/恢复状态与历史保留，不能把旧坐标当实时新坐标。
9. **异常/兼容性回归**：确认环境旧协议（telemetry/ack/status/event）正常、按键/喂食模拟/报警/日志页面正常；检查无 GPS 消息误入环境数据；记录已知问题；完成 GPS-01~GPS-12 验收表和证据归档（见第 11 节）。

### 10.3 实机验收判定要点

- 必须同时满足：环境主设备始终为环境板、GPS 只出现在 GPS 设备列表/页面、`gps_location` 只含 `source=hardware` 的 `bearpi-gps-001` 有效点、`environment_data` 只含环境板 `source=hardware`、喂食器/环境控制功能无回归、GPS 无效/断线不覆盖/不伪造、地图及历史表与真实坐标一致。
- 实机测试本项目前 **BLOCKED（未执行）**，以上为待执行方案，不是通过结果。

---

## 11. 阶段六日志、截图和验收证据检查

### 11.1 已有证据（仅软件/构建，不能替代实物）

| 证据 | 路径 | 说明/状态 |
|---|---|---|
| 阶段二环境固件最终报告与构建 | `docs/reports/stage2-final-report.md`、`build/sec6_configured_build.log`、`build/firmware/smartpet_stage2_configured_all.fwpkg(.sha256)` | 构建/宿主测试 PASS；报告明确未烧录/未硬件回归 |
| 阶段二 GPS 步骤 A/B 报告与产物 | `docs/reports/gps-stage2-stepA-review.md`、`docs/reports/gps-stage2-stepB-review.md`、`build/firmware/gps_stepB_fix_build.log`、`build/firmware/smartpet_gps_stepB_network_fix_all.fwpkg(.sha256)`、`build/gps_stepA/gps_stepA_test.log` | 源码/构建/宿主测试 PASS；未实网/实机，现有 GPS 产物空 SSID |
| 阶段三至五报告与测试日志 | `docs/reports/gps-stage3-review.md` … `gps-stage5-review.md`、`build/gps_stage5_ctest.log`、`build/gps_stage5_tst_*.txt`、`build/smartpet_protocol_test.log` | 软件协议/数据库/集成/模拟器测试 PASS；`source=simulation`，非真实硬件 |
| 模拟器 UI 冒烟 | `build/gps_stage5_ui_smoke/`（日志/截图/运行日志）、`build/gps_stage4_ui_smoke/` | 仅本地模拟 GPS/环境模拟器证据，**不得作为阶段六硬件验收证据** |
| 历史串口证据 | `docs/reports/evidence/stage2_section2_serial_*.rtf`、`stage2_section3_serial_*.rtf` | 早期阶段二小节模块证据，不是 GPS 双板/阶段六联调证据 |

### 11.2 阶段六必须补充的证据清单（当前 BLOCKED/待采集）

| 证据类别 | 必须包含内容 | 当前状态 |
|---|---|---|
| 烧录前/版本证据 | 两块板当前/烧录固件版本、fwpkg 文件名/大小/SHA256、烧录时间/操作者/工具记录（仅在实际获得授权烧录后） | BLOCKED（未烧录） |
| GPS 串口日志 | 启动 `[GPS] init OK...`、UART/NMEA 统计、RMC A/V、状态变化、UTC 等待/可用、`TX hello/heartbeat/gps`、Wi-Fi/DHCP/TCP、重连/退避日志；无密码/敏感信息 | BLOCKED（无实物日志） |
| 环境串口日志 | 环境板传感器/按键/网络启动、Wi-Fi/TCP、hello/telemetry/heartbeat、命令/ACK/状态日志 | BLOCKED（无阶段六双板日志） |
| Qt 通信/应用日志 | 收到 `bearpi-gps-001` hello/gps 的 `source=hardware`、`gps` 类别日志、`gps_tracker` 注册/在线/离线、无环境误报；环境 `bearpi-hm-nano2-001` 同步在线 | BLOCKED |
| SQLite 证据 | 实际测试数据库 `schema_version=2`；`gps_location` 中 `device_id=bearpi-gps-001`、`source=hardware` 的有效点数量/时间范围/经纬度样本；`environment_data` 中环境板 `source=hardware`；无 GPS 混入环境表、无效点不写库；重启后历史可查 | BLOCKED |
| Qt 截图 | 环境页真实硬件遥测/来源 hardware；控制/喂食页面回归；GPS 页在线有效定位 Marker+Polyline+历史表（source 显示硬件）；室内/无效状态当前坐标 `--`、历史保留；断线/重连状态；双板同时在线顶栏/设备页；OSM 署名可见 | BLOCKED |
| 室外环境记录 | 日期/时间、地点/开阔程度、天气/可见天空、天线朝向、测试时长、步行路段/距离/方向、热点类型（不含密码）、两块板实物连接照片（可选但建议） | BLOCKED |
| 异常/恢复记录 | GPS 无效/无 Fix（含冷启动限制说明或修复验证）、热点/网络断开恢复、Qt 重启恢复、GPS 驱动初始化失败（如可安全模拟/发生）对其他功能无影响 | BLOCKED |
| 验收矩阵 | 任务书 GPS-01~GPS-12 与阶段六 10 项逐项结果、证据索引、已知限制、人工签字/审核意见 | BLOCKED |

---

## 12. 最终预检结论

- **源码/构建完整性检查：PASS**
  - 环境固件保护、配置隔离、环境最终产物校验通过；GPS 9 源文件独立构建、产物哈希/静态检查/阶段 A/B 测试通过；Qt 软件链与阶段五测试通过。
- **烧录前准备检查：BLOCKED**
  - **FAIL/P0**：
    1. GPS 本地真实配置缺失，现有 GPS fwpkg 使用空 SSID，不能联网；
    2. 当前 PC WLAN IP `10.62.136.201` 与硬编码 `192.168.43.4` 不一致，热点会话下需重新核对并可能重建环境/GPS 固件及调整 Qt 监听；
    3. 室内冷启动无 RMC A 时 GPS 固件不建 TCP，Qt 显示未连接设备而非“暂无有效定位”，与阶段六验收第 9 项冲突，需修改实现或修订验收方法；
    4. 环境板实际烧录固件版本/是否重烧环境最终固件未确认；
    5. 硬件事项（E53-ST1/L80-R 连接、供电、EN/RST 电平、天线、串口映射、热点互访/防火墙）未确认。
- **阶段六实物联调/验收：BLOCKED（未执行）**
  - 本次按限制只做只读检查，未连接、未烧录、未操作 COM6 或其他串口、未开始阶段六实际烧录；没有真实硬件日志/截图/SQLite/地图证据，不得将阶段五模拟器结果写成硬件 PASS。
- 建议：先由人工审核并确认 P0-1~P0-6 与硬件事项，明确 P0-3 的处理方案；获得单独授权后再修改本地配置/必要源码并重建固件，然后按第 10 节流程执行阶段六烧录与实物联调。
