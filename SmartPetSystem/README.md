# 智能宠物喂养与环境监测系统（阶段一）

Qt Widgets 桌面端 + 独立设备模拟器，完成课程设计选题 6 的阶段一：在**不开发/不烧录 BearPi、不连接真实硬件**的前提下，用真实 TCP + 换行分帧 JSON 打通“模拟设备—Qt 应用—SQLite—六大业务模块”的完整链路。

- 完整阶段一报告：[`docs/阶段一报告.md`](docs/阶段一报告.md)
- 实际运行截图：[`docs/screenshots/`](docs/screenshots/)
- 实际测试输出：[`docs/test-results/`](docs/test-results/)

## 1. 技术栈与版本

| 项目 | 版本 / 说明 |
|---|---|
| 桌面框架 | Qt 5.15.2（Widgets / Network / Sql / Test），MinGW 64-bit |
| 编译器 | MinGW 8.1.0（`D:\Qt\Tools\mingw810_64\bin`） |
| 构建系统 | CMake 3.31.6 + `MinGW Makefiles`，C++17 |
| 数据库 | SQLite（Qt `QSQLITE` 驱动） |
| 图表 | `QWidget + QPainter` 自绘趋势图，**不依赖 Qt Charts** |
| 通信 | 真实本地 TCP；Qt 为服务端（默认 `127.0.0.1:45678`），独立模拟器为客户端 |
| 进程模型 | `smartpet_client.exe` 与 `smartpet_simulator.exe` 两个独立 GUI 进程 |

未安装或更换 Qt、MinGW、CMake；未使用 Designer `.ui` 文件，界面全部由 C++ 和布局管理器搭建。

## 2. 目录结构

```text
SmartPetSystem/
├─ CMakeLists.txt
├─ README.md
├─ common/                     # 协议公共库（协议无关 UI）
│  ├─ protocol.*               # 报文/快照/阈值结构、校验、命令/消息构造
│  ├─ protocol_codec.*         # 单帧 JSON 解析 + 语义校验
│  ├─ message_framer.*         # 换行分帧、粘包/拆包、超长帧保护
│  └─ time_utils.*             # UTC ISO-8601 时间工具
├─ device_simulator/           # 独立设备模拟器进程
│  ├─ src/simulator_engine.*   # 设备状态机：遥测/心跳/命令/ACK/自动策略/故障注入
│  ├─ src/auto_policy.*        # 设备侧自动控制与回差（纯逻辑）
│  ├─ src/simulator_connection.* # TCP 客户端、自动重连
│  ├─ src/simulator_window.*   # 模拟器 GUI（连接、状态、遥测、故障注入、日志）
│  ├─ src/main.cpp
│  └─ config/simulator.example.json
├─ qt_client/                  # Qt 桌面客户端
│  ├─ src/app/                 # AppContext 组装与启动参数
│  ├─ src/domain/              # 业务数据结构与中文显示名
│  ├─ src/database/            # DatabaseManager + 各 Repository（参数化 SQL）
│  ├─ src/network/             # DeviceServer（TCP 服务端）、CommandManager（待应答/超时）
│  ├─ src/services/            # 设备、环境、控制、喂养、宠物、报警服务
│  ├─ src/models/              # RecordTableModel（QAbstractTableModel）
│  ├─ src/widgets/             # TrendChartWidget（QPainter 趋势图）、ValueCard
│  ├─ src/ui/                  # 主窗口 + 六个页面 + 对话框
│  ├─ resources/               # style.qss、resources.qrc
│  └─ src/main.cpp
├─ tests/                      # QtTest：协议、自动策略、数据库、真实 TCP 集成
├─ scripts/                    # build/test/run_client/run_simulator PowerShell 脚本
└─ docs/                       # 阶段一报告、实际截图、实际测试输出
```

## 3. 快速开始

环境变量默认指向 `D:\Qt\5.15.2\mingw81_64` 与 `D:\Qt\Tools\mingw810_64\bin`；若本机路径不同，可设置 `SMARTPET_QT_ROOT`、`SMARTPET_MINGW_BIN`。

### 3.1 构建与测试

```powershell
# 在项目根目录执行；-Clean 可选
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -RunTests

# 仅重跑测试（使用已有 build）
powershell -ExecutionPolicy Bypass -File scripts\test.ps1
```

生成物：

- `build\qt_client\smartpet_client.exe`
- `build\device_simulator\smartpet_simulator.exe`
- 四个测试程序：`build\tests\tst_*.exe`

### 3.2 运行（两个独立进程）

先启动 Qt 客户端（自动监听 TCP），再启动模拟器并上线：

```powershell
# 终端 1：启动 Qt 客户端
powershell -ExecutionPolicy Bypass -File scripts\run_client.ps1

# 终端 2：启动独立模拟器并自动连接
powershell -ExecutionPolicy Bypass -File scripts\run_simulator.ps1 -AutoConnect
```

也可以直接双击两个 exe，或在模拟器窗口点击“上线并连接”。

默认数据位置：

- 客户端 SQLite：`%APPDATA%\SmartPet\SmartPetSystem\smartpet.db`
- 模拟器状态：`%APPDATA%\SmartPet\SmartPetSimulator\simulator_state.json`

可用 `scripts\run_client.ps1 -DataDir <目录> -Port 45705` 与 `scripts\run_simulator.ps1 -DataDir <目录> -Port 45705` 指定其他端口/数据目录做隔离验证。

### 3.3 常用启动参数

客户端（`smartpet_client.exe`）：

- `--data-dir <dir>`：数据库目录
- `--host <host>` / `--port <port>`：TCP 服务端监听地址，默认 `127.0.0.1` / `45678`
- `--heartbeat-timeout <ms>`（默认 6000）、`--control-timeout <ms>`（3000）、`--feeding-timeout <ms>`（5000）、`--telemetry-stale <ms>`（5000）
- `--no-listen`、`--no-scheduler`
- `--page <0..5>`、`--tab <0..2>`：启动时定位到指定页面/喂养页签（便于演示）

模拟器（`smartpet_simulator.exe`）：

- `--config <file>`：读取 JSON 配置（见 `device_simulator/config/simulator.example.json`）
- `--host`、`--port`、`--device-id`
- `--data-dir`、`--no-persist`
- `--auto-connect`：启动后自动上线连接（等价于点击“上线并连接”）

## 4. 第一阶段验收操作路径

1. **连接与实时数据**：启动客户端 → 启动模拟器并上线 → “环境监测”页应显示在线、实时温度/湿度/光照、趋势图与历史记录（`数据来源：模拟(simulation)`）。
2. **自动调节**：在模拟器勾选“手动固定遥测值”，设置光照 `10 lx` → 设备侧自动开灯；设到 `200 lx` 保持；设到 `400 lx` 自动关灯。设置温度 `35 ℃` → 电机开；`29.5 ℃` 保持；`28 ℃` 关。“环境调节”页控制日志出现“自动调节”记录。
3. **手动控制与 ACK**：自动模式下手动开关按钮不可用（强行下发会被设备以 `MODE_CONFLICT` 拒绝）；切换为手动模式后可手动开关补光灯/电机；修改阈值并下发，收到 ACK 后界面才变化。
4. **模拟喂食**：先在“宠物档案”新增宠物 → “智能喂养”新增计划/手动投喂。只有收到设备 ACK 后记录才变为“完成”，模拟余量同步减少；失败/超量/余量不足会记为失败/拒绝并产生报警。
5. **故障注入**：模拟器提供“暂停心跳”“命令延迟”“仅下一命令失败/所有命令失败”“异常遥测（温度 999）”“发送非法 JSON 帧”“下线”。可观察超时、离线拒绝、断线重连、协议错误日志和报警；迟到的 ACK 不会把超时命令改成成功。
6. **设备管理与历史**：设备页查看监听状态、握手/心跳/遥测/命令/应答/状态/协议错误日志及原始报文；报警页按类型、处理状态、异常中/已恢复、时间筛选，确认/填写说明后处理。

## 5. 测试组成

| 测试程序 | 内容 | 最近一次实际结果 |
|---|---|---|
| `tst_protocol` | 分帧/粘包拆包/超长帧、JSON 与字段校验、命令/ACK/阈值语义 | 31 PASS，0 FAIL |
| `tst_auto_policy` | 设备侧自动策略与回差 | 5 PASS，0 FAIL |
| `tst_database` | 表结构、外键、级联/置空、唯一约束、报警去重与处理、重开持久化、日志 | 9 PASS，0 FAIL |
| `tst_integration` | 真实 TCP 回环：握手、遥测、ACK、自动调节、超时、心跳离线、断线重连、喂食成功/失败、定时去重、异常数据、报警恢复 | 8 PASS，0 FAIL |

`ctest` 实际输出：`100% tests passed, 0 tests failed out of 4`，并已保存到 `docs/test-results/`。QtTest 的 `Totals` 包含各程序的 `initTestCase`/`cleanupTestCase` 与数据行，因此总数大于业务场景数。

## 6. Qt Creator 构建套件

本机 Qt Creator 20.0.1 用户配置中已新增（原有套件/配置未删除，修改前已备份到 `%APPDATA%\QtProject\qtcreator_smartpet_backup_20261222`）：

- Qt 版本：`Qt 5.15.2 MinGW 64-bit (SmartPet)` → `D:/Qt/5.15.2/mingw81_64/bin/qmake.exe`
- CMake 工具：`CMake 3.31.6 (SmartPet)` → VS 2022 自带 `cmake.exe`
- 套件：`SmartPet Qt 5.15.2 MinGW 64-bit`（MinGW 8.1.0 64-bit、GDB `Debugger.qt.tools.win64_mingw810`、Generator `MinGW Makefiles`）

用 Qt Creator 打开根目录 `CMakeLists.txt`，选择该套件即可 Configure/Build。套件配置通过 `sdktool get` 校验；未删除旧配置，备份文件包含 `qtversion.xml`、`cmaketools.xml`、`profiles.xml`、`toolchains.xml`、`debuggers.xml`、`QtCreator.ini`。若 Qt Creator 已打开，请先关闭再打开项目以重新读取配置。

## 7. 阶段一范围与已知边界

已实现阶段一全部要求；以下为明确未做/范围外事项：

- **不包含**阶段二 BearPi 固件、阶段三硬件烧录联调、真实传感器/执行器、摄像头、云平台/手机 App。
- 喂食、投喂重量、储粮余量是**模拟器/软件模拟**，不是真实机械投喂或称重；界面与数据库均带 `simulation`/`hardware` 来源字段和中文标识。
- 定时喂食仅在 Qt 客户端运行期间触发；应用关闭期间错过的计划不会补跑。到期时设备离线或执行失败只记录失败和报警，不自动重试。
- 命令超时不自动重试；超时后到达的 ACK/status 不改变已超时命令日志，但其中合法的设备状态快照仍可用于状态同步。
- 后端按 `device_id` 支持多设备会话，但界面当前固定使用首个/主设备，未提供多设备切换器。
- TCP 明文、无 TLS/身份认证，定位为本地受信链路；阶段二接入真实网络前需另行确认安全需求。
- 没有录制 GUI 按钮级自动化点击测试；集成测试通过真实 TCP socket 调用与页面相同的服务层方法，GUI 冒烟测试验证了两个进程的启动、连接、接收与持久化。
- 阶段二硬件接口与待用户确认事项见 [`docs/阶段一报告.md`](docs/阶段一报告.md) 第 10 节。
