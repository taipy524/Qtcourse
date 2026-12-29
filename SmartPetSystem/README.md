# 智能宠物喂养与环境监测系统（SmartPetSystem）

Qt Widgets 桌面端 + 独立设备模拟器 + BearPi-HM Nano2 固件的课程设计项目，覆盖环境监测与调节、智能喂养、宠物档案、设备管理、报警记录和 GPS 宠物定位/地图轨迹等完整业务链路。

Qt 客户端作为 TCP 服务端（默认 `192.168.43.4:45678`），环境模拟器、专用投喂模拟器、GPS 模拟器以及真实 BearPi 设备作为客户端接入；设备消息采用 `smartpet/1.0` 换行分帧 JSON 协议，数据持久化到 SQLite。

## 1. 主要功能

- **宠物档案**：宠物信息维护，作为喂养计划、喂食记录和报警关联对象。
- **环境监测**：温度、湿度和光照实时卡片、趋势曲线与历史查询；区分 `hardware` 与 `simulation` 数据来源。
- **环境调节**：自动/手动模式切换、补光灯和电机控制、阈值与回差配置、设备 ACK/状态驱动反馈及控制日志。
- **智能喂养**：
  - 每日定时喂养计划；
  - 手动添加饲料（补充模拟储粮，不依赖宠物选择）；
  - 手动投喂指定宠物并记录结果；
  - 自动补粮规则（余量低于阈值时模拟器自动补粮）；
  - 喂食记录与统计、低余量报警。
- **设备管理**：TCP 监听控制、设备会话与在线状态、通信日志/原始报文查看。
- **报警管理**：环境异常、低余量、设备离线、喂食失败、命令超时等报警记录与处理流程。
- **宠物定位**：独立 `gps_tracker` 接入、室内无定位/未同步冷启动、室外有效定位、WebView2 + Leaflet 地图、历史轨迹查询与 GPX/CSV 导出。
- **独立模拟器**：
  - `smartpet_simulator.exe`：环境/综合模拟器，支持遥测、控制、故障注入和 GPS 模拟模式；
  - `smartpet_feeding_simulator.exe`：独立投喂器模拟器，模拟储粮余量、投喂/加料和自动补粮；
  - 模拟数据固定标记 `source=simulation`，不伪装真实硬件。

## 2. 技术栈与开发环境

| 项目 | 版本 / 说明 |
|---|---|
| 桌面框架 | Qt 5.15.2（Widgets / Network / Sql / Test），MinGW 64-bit |
| 编译器 | MinGW 8.1.0（默认 `D:\Qt\Tools\mingw810_64\bin`） |
| 构建系统 | CMake + MinGW Makefiles，C++17 |
| 数据库 | SQLite（Qt `QSQLITE` 驱动），当前 schema version 2 |
| 通信 | TCP + 单行 JSON 分帧；Qt 为服务端，设备/模拟器为客户端 |
| 地图 | WebView2 Runtime + 本地 Leaflet/OSM 资源，在线瓦片需联网 |
| 图表 | `TrendChartWidget` 基于 `QWidget + QPainter` 自绘 |
| 硬件 | BearPi-HM Nano2 + E53_IA1 环境扩展板；BearPi-HM Nano2 + E53-ST1/L80-R GPS 扩展板 |
| 第三方 | `third_party/webview2`（WebView2 SDK / Loader，附许可证） |

未使用 Designer `.ui` 文件，界面全部由 C++ 和布局管理器搭建。

## 3. 目录结构

```text
SmartPetSystem/
├─ CMakeLists.txt
├─ README.md
├─ common/                       # 公共协议、分帧、时间工具
├─ device_simulator/             # 综合/环境模拟器与独立投喂模拟器
│  ├─ src/simulator_engine.*
│  ├─ src/feeding_simulator_*
│  └─ config/                    # 模拟器配置示例
├─ qt_client/                    # Qt 桌面客户端
│  ├─ src/app/                   # AppContext 与启动选项
│  ├─ src/domain/                # 领域数据结构和显示名称
│  ├─ src/database/              # DatabaseManager 与各 Repository
│  ├─ src/network/               # DeviceServer、CommandManager
│  ├─ src/services/              # 设备/环境/控制/喂养/报警/GPS 服务
│  ├─ src/models/                # RecordTableModel
│  ├─ src/widgets/               # 趋势图、数据卡片
│  ├─ src/ui/                    # 主窗口、各业务页面、WebView2 地图
│  └─ resources/                 # QSS、Leaflet/OSM 地图资源
├─ firmware/                     # BearPi 环境固件与 GPS 固件
├─ tests/                        # QtTest 单元/集成/模拟器测试
├─ scripts/                      # 构建、测试、运行和固件同步脚本
├─ docs/                         # 协议文档、阶段报告、截图与测试记录
└─ third_party/                  # WebView2 SDK、许可证
```

## 4. 构建与测试

```powershell
# 构建 Qt 客户端与模拟器
powershell -ExecutionPolicy Bypass -File scripts\build.ps1

# 构建并运行全部测试
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -RunTests
```

生成物：

- `build\qt_client\smartpet_client.exe`
- `build\device_simulator\smartpet_simulator.exe`
- `build\device_simulator\smartpet_feeding_simulator.exe`
- `build\tests\tst_*.exe`

## 5. 运行方式

### 5.1 Qt 客户端

```powershell
# 默认监听 192.168.43.4:45678；热点地址变化时用 --host 指定
powershell -ExecutionPolicy Bypass -File scripts\run_client.ps1 -ListenHost 192.168.43.4 -Port 45678

# 仅本机离线演示，可使用 127.0.0.1
powershell -ExecutionPolicy Bypass -File scripts\run_client.ps1 -ListenHost 127.0.0.1 -Port 45678
```

### 5.2 环境/综合模拟器

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run_simulator.ps1 -HostName 192.168.43.4 -Port 45678
```

### 5.3 独立投喂模拟器

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run_feeding_simulator.ps1 -HostName 192.168.43.4 -Port 45678
```

投喂模拟器默认启动后自动连接 Qt；设置余量会通过 `status` 同步到 Qt 智能喂养页。Qt 可通过 `feed`、`refill` 和 `set_feeder_auto` 命令执行投喂、添加饲料和自动补粮规则配置。

### 5.4 模拟器配置

- 综合/环境模拟器示例：`device_simulator\config\simulator.example.json`
- GPS 模拟器示例：`device_simulator\config\simulator.gps.example.json`
- 独立投喂模拟器示例：`device_simulator\config\feeding_simulator.example.json`

## 6. 协议与持久化

- 协议规范见 [`docs/protocol.md`](docs/protocol.md)。
- 设备消息字段包括 `protocol`、`device_id`、`msg_type`、`seq`、`timestamp`、`source`、`request_id`（ACK）和 `payload`。
- 支持 `hello`、`heartbeat`、`telemetry`、`gps`、`ack`、`status`、`event`、`command`。
- GPS 未获得合法 RMC A 的 UTC 前，仅允许 `gps_tracker` 使用 `timestamp:null` + `time_synced:false` 的未同步冷启动扩展，且只能发送 `hello`、`heartbeat` 或 `valid:false` 的 `gps`。
- 独立投喂器支持可选状态字段 `feeder.auto_mode`、`feeder.auto_threshold_g`、`feeder.auto_add_g` 和命令 `set_feeder_auto`；旧环境固件省略这些字段时按默认值兼容。
- SQLite 数据库保存宠物、环境数据、GPS 轨迹、喂养计划/记录、设备状态/日志、报警记录和系统设置。

## 7. BearPi 固件说明

- 环境固件：`firmware/SmartPet/`，使用 E53_IA1 传感器与执行器，通过 TCP 接入 Qt。
- GPS 固件：`firmware/SmartPetGps/`，使用 E53-ST1/L80-R，独立角色 `gps_tracker`，不初始化 GPIO11。
- 固件本地网络配置 `smartpet_config.h` / `smartpet_gps_config.h` 已被忽略，不应提交到 Git；仓库只保留 `*.example.h` 示例，实际部署时在本地配置 Wi-Fi SSID、密码与 Qt 服务端地址。
- 固件编译与烧录需使用对应的 BearPi-HM Nano2 SDK 环境，详见阶段报告与固件目录说明。

## 8. 已知边界

- Qt 桌面端为课程设计主交付物；投喂器为软件模拟，真实环境板本身不带投喂执行器。
- GPS 在室内无合法 RMC A 时显示“暂无有效定位”，不会伪造坐标或时间；室外开阔环境才可验证有效定位与轨迹。
- 地图在线瓦片依赖网络；离线时底图可能无法加载，但设备状态和历史表格仍可使用。
- 本机系统代理可能影响模拟器连接局域网地址；模拟器已强制直连，不经过 HTTP 代理。
- 本地数据库、构建目录、日志和模拟器状态文件不应提交到仓库。

## 9. 文档与测试

- 协议说明：[`docs/protocol.md`](docs/protocol.md)
- 阶段报告与证据：[`docs/reports/`](docs/reports/)
- 阶段一报告：[`docs/阶段一报告.md`](docs/阶段一报告.md)
- 历史截图：[`docs/screenshots/`](docs/screenshots/)
- 历史测试输出：[`docs/test-results/`](docs/test-results/)

当前测试覆盖协议编解码、自动策略、SQLite 数据库、真实 TCP 集成、GPS 模拟器和独立投喂模拟器，使用 `ctest` 统一运行。
