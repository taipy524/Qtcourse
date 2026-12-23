# 阶段二第一小节审核报告：SDK 环境复核与固件工程准备

- 执行日期：2026-12-23（Ubuntu 虚拟机构建时间：2026-12-22 23:43:24–23:44:17）
- 执行范围：只读检查为主；未编写最小硬件验证程序，未修改 Qt 工程，未烧录，未操作 BurnTool，未执行 Git commit/push。
- 唯一依据：`智能宠物系统_全流程工程任务书.md`（已全文读取，311 行）与 `智能宠物喂养与环境监测系统_功能说明书.md`（已全文读取，143 行）。

---

## 1. 环境检查结果

### 1.1 Windows 仓库

- 工程目录：`E:\yuwans QT\SmartPetSystem`
- 当前分支：`main`
- 当前 HEAD：`c958186 docs: add README, stage-one report, verification evidence and scripts`
- `git status --short --branch`：

```text
## main
 D README.md
```

- **README.md 删除状态**：项目根目录 `README.md` 为用户主动删除的旧版说明文件，不属于阶段二待修复问题。本小节未恢复该文件，未修改与阶段二无关的其他文档。
- 除上述用户确认的删除外，工作区没有其他未提交修改；本小节未修改阶段一 Qt、模拟器、协议、数据库、测试或文档。
- `docs/protocol.md` 当前不存在。任务书第 92 行要求完整协议字段、示例报文和错误码写入该文件；计划在阶段二第五小节建立该文件，本小节不提前创建。

### 1.2 Ubuntu 虚拟机与硬件

- 虚拟机：`D:\XiaoBear\LeisBear`，当前 Ubuntu 运行中，IP `192.168.88.132`。
- SSH：`bearpi@192.168.88.132`，使用虚拟机内已有 `~/.ssh/id_ed25519` 私钥验证通过。
- SDK 源码：`/home/bearpi/bearpi-hm_nano_2`。
- 开发板：BearPi-HM Nano 2 + E53_IA1，芯片平台 WS63。
- 串口：Windows 侧检测到 `USB-SERIAL CH340 (COM6)`；此前只读读取到 Lab2 固件串口输出，说明串口链路可用（如 `T=19.24C RH=69.01%RH`）。本小节未向 COM6 写入、未烧录。
- 当前开发板运行的是之前的 Lab2 固件；后续烧录新固件会替换该固件，烧录前应备份现有 fwpkg（见第 8 节风险）。

---

## 2. SDK 与工具链信息

### 2.1 产品与 SDK 版本

来源：`vendor/bearpi/bearpi_hm_nano_2/config.json`

| 项目 | 实测值 |
|---|---|
| `product_name` | `bearpi_hm_nano_2` |
| 产品版本 | `3.0` |
| `ohos_version` | `OpenHarmony 1.0` |
| `device_company` | `bearpi` |
| `device_build_path` | `device/board/bearpi/bearpi_hm_nano_2` |
| `board` | `bearpi_hm_nano_2` |
| `kernel_type` | `liteos_m`（`kernel_is_prebuilt` = true） |
| 产品类型 | `mini` |

WS63 SDK 版本标记：`device/soc/hisilicon/ws63v100/sdk/include/cfbb_version.h` 定义 CFBB 版本为 **0.9.0.5**（`CFBB_VER_MAJOR=0`、`MINOR=9`、`RELEASE=0`、`PATCH=5`）。

### 2.2 编译工具链

来源：`device/board/bearpi/bearpi_hm_nano_2/liteos_m/config.gni`

- 内核类型：`liteos_m`
- 板级架构：`board_arch = "rv32imfc"`
- 工具链名：`board_toolchain = "riscv32-linux-musl"`
- 前缀：`riscv32-linux-musl-`
- 类型：`gcc`
- 关键宏：`-DCHIP_WS63=1`、`-DLWIP_CONFIG_FILE="lwip/lwipopts_default.h"`
- 实际编译器：`/home/bearpi/tools/cc_riscv32_musl/bin/riscv32-linux-musl-gcc-7.3.0`

实测版本输出：

```text
riscv32-linux-musl-gcc-7.3.0 (build ver100.090 2023-05-17) 7.3.0
```

其他环境：

- `hb` 工具版本：`build/hb/resources/global_var.py` 中 `VERSION = "1.0.0"`；
- `hb` 路径：`/home/bearpi/.local/bin/hb`（OpenHarmony `build/hb`）；
- Python：3.8.10；
- 虚拟机 PATH 需包含 `~/.local/bin`、`~/tools`、`~/tools/cc_riscv32_musl/bin`。

### 2.3 构建配置与实测构建

- GN 主配置：`build/config/BUILDCONFIG.gn`（lite 系统使用板级工具链）；
- 板级配置：`device/board/bearpi/bearpi_hm_nano_2/liteos_m/config.gni`；
- 应用 feature 配置：`device/board/bearpi/bearpi_hm_nano_2/app/BUILD.gn`（当前激活 `L2_sht3x_lab:sht3x_lab`，第 28 行）；
- 本次实际执行：

```bash
export PATH=/home/bearpi/.local/bin:/home/bearpi/tools/cc_riscv32_musl/bin:$PATH
cd /home/bearpi/bearpi-hm_nano_2
hb build --product-name bearpi_hm_nano_2
```

实测结果（日志保存在 `build/sec1_build_log.txt`，为本次真实输出）：

- `BUILD_EXIT=0`
- `[OHOS INFO] bearpi_hm_nano_2 build success`
- 构建耗时：`0:00:53`
- 产物：`out/bearpi_hm_nano_2/bearpi_hm_nano_2/ws63-liteos-app/ws63-liteos-app_all.fwpkg`
- 产物大小：1,492,716 字节
- 产物时间：2026-12-22 23:44（虚拟机时间）

结论：SDK、hb、GCC 和产品配置可正常配合构建；后续每个固件小节都必须重新执行真实构建并记录本次日志，不能引用历史成功日志。

---

## 3. 原有 Lab2 工程与源码状态

SDK 内 `device/board/bearpi/bearpi_hm_nano_2/app/` 下存在 A/B/C/D/E 系列示例和用户此前的 `L2_sht3x_lab`。本小节确认：

- `app/BUILD.gn` 当前激活的 feature 是 `"L2_sht3x_lab:sht3x_lab"`（第 28 行）；
- `L2_sht3x_lab/` 包含 `src/lab02_main.c`、`src/sensor_service.c`、`src/sht3x_codec.c`、`src/sensor_transport.c` 及头文件，属于用户尚未提交的 SDK 内容；
- SDK 内 `git status --short` 还显示 `B1_basic_led_blink/led_example.c`、`B2_basic_button/button_example.c`、`D10_iot_cloud_oc_agriculture/iot_cloud_oc_sample.c`、`app/BUILD.gn` 等被用户修改，以及 `L2_sht3x_lab/` 为未跟踪目录。

保护结论：阶段二不得删除、覆盖或回退这些 Lab2/用户修改；SmartPet 固件必须使用独立 app 目录，只在 `app/BUILD.gn` 的 feature 列表中切换当前激活项，且切换前后保留原 L2 行（注释状态）。

---

## 4. 官方示例与硬件 API 源码依据

### 4.1 E53_IA1 示例

路径：`device/board/bearpi/bearpi_hm_nano_2/app/C2_e53_ia1_temp_humi_pls/`

- `src/E53_IA1.c`
  - 第 29–36 行：Nano 2 实际资源定义为补光灯 GPIO9、电机 GPIO11、I2C1 SDA GPIO16、SCL GPIO15，I2C1 功能值 `2`；
  - 第 46–59 行：`IoTGpioInit`、`IoTGpioSetFunc`、`IoTGpioSetDir`、`IoTI2cInit(IOT_I2C_IDX=1, 400000)`；
  - 第 95–110 行：BH1750 初始化（地址 `0x23`，命令 `0x01`）；
  - 第 133–149 行：SHT30 初始化（地址 `0x44`，命令 `0x2236`）；
  - 第 200 行附近：`E53IA1ReadData()` 使用 `IoTI2cRead` 读 BH1750、`IoTI2cWriteread` 读 SHT30，并做 SHT30 CRC 校验；
  - 第 286–311 行：`LightStatusSet`/`MotorStatusSet` 通过 `IoTGpioSetOutputVal` 输出高/低电平，源码注释表明高电平开启。
- `include/E53_IA1.h`：BH1750 地址 `0x23`、SHT30 地址 `0x44`、读取延迟 `180000us`、数据结构和控制枚举。
- `e53_ia1_example.c`：初始化、1 秒周期读取、光照/温湿度阈值控制的官方示例逻辑。
- `README.md`：注意其中文字描述的是旧款 BearPi-HM_Nano（GPIO8/14），与本 Nano 2 源码（GPIO9/11）不一致。**以当前 SDK 源码和实际硬件验证为准，不照搬旧 README。**

### 4.2 SHT30 / BH1750 驱动依据

- I2C API：`base/iothardware/peripheral/interfaces/inner_api/iot_i2c.h`
  - `IoTI2cInit`、`IoTI2cWrite`、`IoTI2cRead`、`IoTI2cDeinit`；
  - 扩展读写：`device/board/bearpi/bearpi_hm_nano_2/iot_hardware_hals/include/iot_i2c_ex.h` 中 `IoTI2cWriteread` 与 `IotI2cData`（第 48–73 行）。
- E53_IA1 示例的具体命令序列、CRC 与换算公式均在 `C2_e53_ia1_temp_humi_pls/src/E53_IA1.c`，阶段二将按该源码实现并加强错误处理（CRC 失败不得返回伪正常值）。
- I2C1 资源：`config.gni`/E53 源码确认 I2C 索引 1、SDA GPIO16、SCL GPIO15、400 kHz；共享总线访问需在设备服务层集中协调，避免多个模块重复初始化。

### 4.3 GPIO 与按键 API

- `base/iothardware/peripheral/interfaces/inner_api/iot_gpio.h`
  - `IoTGpioInit`、`IoTGpioSetFunc`、`IoTGpioSetDir`、`IoTGpioSetOutputVal`、`IoTGpioGetOutputVal`、`IoTGpioGetInputVal`；
  - `IoTGpioSetPull` 位于板级 `iot_hardware_hals/include/iot_gpio_ex.h`（第 532 行）。
- 用户此前的 `B2_basic_button/button_example.c` 已验证模式：
  - 第 17–24 行：LED GPIO2、按键 GPIO3、10 ms 轮询、连续 3 次一致消抖；
  - 第 53–56 行：GPIO3 输入、上拉；
  - 第 65 行起：低电平表示按下，按下/释放确认后产生事件。
- 阶段二将沿用“GPIO3 输入 + 上拉 + 低有效 + 消抖”模式，但把短按/长按识别封装为独立驱动，不把按键逻辑散落在业务代码中。

---

## 5. Wi-Fi、TCP 与 cJSON API 依据

### 5.1 Wi-Fi Station 示例

路径：`device/board/bearpi/bearpi_hm_nano_2/app/D2_iot_wifi_sta_connect/wifi_sta_connect.c`

关键 API（含行号）：

- 第 50–78 行：`WifiDeviceConfig`、`AddDeviceConfig`、`ConnectTo`；
- 第 99–103 行：`Scan`、`GetScanInfoList`；
- 第 125 行：`dhcp_start`（配合 `dhcp_is_bound` 等待 DHCP）；
- 第 152–172 行：`RegisterWifiEvent`、`wifi_is_wifi_inited`、`EnableWifi`、`IsWifiActive`；
- 第 248–263 行：`WifiClientSTA` 任务入口与 `APP_FEATURE_INIT`。
- 对应 BUILD.gn 依赖 `//foundation/communication/wifi_lite/interfaces/wifiservice`、lwIP include、`LWIP_CONFIG_FILE` 定义。

风险：示例在扫描/连接/DHCP 环节使用阻塞循环，且失败时可能永久等待。SmartPet 网络模块会改为带超时、可重试、不阻塞传感器采集的实现，不直接照搬该循环。

### 5.2 lwIP socket 与 TCP

- `D3_iot_udp_client/udp_client_demo.c`：包含 `lwip/sockets.h`，演示 `socket`、`sendto`、`recvfrom`；
- `D4_iot_tcp_server/tcp_server_demo.c`：
  - 第 22 行：`#include "lwip/sockets.h"`；
  - 第 51–77 行：`socket(AF_INET, SOCK_STREAM, 0)`、`bind`、`listen`、`accept`；
  - 第 98–104 行：`recv`、`send`。
- SDK 中**没有现成 TCP Client 示例**；BearPi 必须作为 TCP Client 连接 Qt 的 TCP Server。阶段二第五小节将基于 lwIP socket 实现 client（连接、收发、非阻塞/select、断线重连、分帧缓冲），并记录其测试结果，不把 server 示例误用为客户端。

### 5.3 cJSON

- 依赖路径：`//third_party/cJSON`（`D10_iot_cloud_oc_agriculture/BUILD.gn` 第 30 行）；
- `D10_iot_cloud_oc_agriculture/iot_cloud_oc_sample.c` 第 190 行 `#include <cJSON.h>`；
- `third_party/cJSON/cJSON.h` 提供 `cJSON_Parse`、`cJSON_PrintUnformatted`、`cJSON_GetObjectItem`、`cJSON_Is*` 等接口，可用于解析 Qt 下发命令和生成 ACK/状态报文；
- 风险：cJSON 动态内存可能在 WS63 上造成碎片；协议模块将限制消息大小、复用静态缓冲并及时 `cJSON_Delete`/`free`，并在第五小节做异常输入测试。

### 5.4 Qt 侧协议现状（阶段一）

已检查 `common/protocol.h`、`common/protocol_codec.h`、`common/message_framer.h`、`qt_client/src/network/device_server.*`、`command_manager.*`、`device_simulator/src/simulator_engine.*`：

- 协议版本 `smartpet/1.0`、默认端口 45678；
- 信封字段与消息类型（hello/heartbeat/telemetry/command/ack/status/event）在 `common/protocol.h`；
- 换行分帧、字段校验、`seq`/`request_id` 关联和错误码在 `common/protocol_codec.*`；
- 阶段一实际协议实现是阶段二固件兼容性的唯一代码依据；第五小节需把字段/错误码整理进 `docs/protocol.md`。本小节未修改任何 Qt/模拟器协议文件。

---

## 6. SmartPet 固件目录设计

仓库内建议目录（源码唯一维护点）：

```text
SmartPetSystem/
└── firmware/
    └── SmartPet/
        ├── include/
        │   ├── smartpet_config.example.h   # Wi-Fi/服务器等占位配置模板
        │   ├── e53_ia1.h
        │   ├── board_button.h
        │   ├── i2c_bus.h
        │   ├── device_service.h
        │   ├── smartpet_protocol.h
        │   ├── smartpet_net.h
        │   └── smartpet_time.h
        ├── drivers/
        │   ├── i2c_bus.c
        │   ├── e53_ia1.c
        │   └── board_button.c
        ├── src/
        │   ├── smartpet_main.c
        │   ├── device_service.c
        │   ├── smartpet_protocol.c
        │   ├── smartpet_net.c
        │   └── smartpet_time.c
        ├── config/
        │   ├── smartpet_config.example.h
        │   └── README.md                  # 说明真实配置文件不入库
        ├── BUILD.gn
        └── README.md
```

SDK 构建同步方式（建议，第二小节实施时落地）：

1. 仓库 `firmware/SmartPet/` 是唯一源码来源；
2. 使用同步脚本把 `include/ src/ drivers/ BUILD.gn` 复制到虚拟机：
   `/home/bearpi/bearpi-hm_nano_2/device/board/bearpi/bearpi_hm_nano_2/app/SmartPet/`；
3. 真实 `config/smartpet_config.h` 由本地生成/复制，**不进入 Git**，同步时排除；
4. `app/BUILD.gn` 只把当前激活 feature 从 `L2_sht3x_lab:sht3x_lab` 切换为 `SmartPet:smartpet`，原 L2 行保留为注释，避免破坏用户 Lab2；
5. 构建在虚拟机执行 `hb build --product-name bearpi_hm_nano_2`，产物 fwpkg 回传仓库 `build/firmware/` 供烧录说明使用；
6. 不在 SDK 内单独维护第二套源码，避免双份代码漂移。

分层规划（对应第三小节验收）：

- 硬件适配层：I2C1/GPIO 资源初始化与共享总线协调；
- 驱动层：SHT30、BH1750、灯、电机、按键；
- 设备服务层：统一状态、有效性、控制接口和错误码；
- 业务层：自动/手动策略、按键事件、协议消息处理，不直接操作 GPIO/I2C。

---

## 7. 文件变更清单

### 本小节实际新增/修改

| 文件 | 操作 | 说明 |
|---|---|---|
| `docs/reports/stage2-section1-review.md` | 新增 | 本审核报告 |

### 本小节未改动

- `qt_client/`、`device_simulator/`、`common/`、`tests/`、`docs/阶段一报告.md` 等阶段一文件；
- SDK 内 Lab2、B1/B2/D10 等用户修改；
- 根目录 `README.md`（保持用户主动删除状态，未恢复）；
- 未执行 Git commit/push，未操作 BurnTool，未烧录。

### 后续小节计划（本小节不执行）

- 第二小节：新增 `firmware/SmartPet/` 最小硬件验证源码与同步方式，构建并输出烧录说明；
- 第三小节：按分层要求整理驱动与设备服务；
- 第四小节：加入采集、自动/手动、按键与异常业务；
- 第五小节：加入 Wi-Fi/TCP/JSON/协议与 `docs/protocol.md`；
- 第六小节：集成、完整构建、文档与最终报告。

---

## 8. 可能的技术风险

1. **Wi-Fi 配置不确定**：用户当前未确认可用 2.4 GHz 热点。D10 示例中存在本地配置，但不能保证仍然有效，也不能把真实密码写入 Git。第五小节若无法连接，必须暂停向用户索要可用热点，不得伪造联网成功。
2. **Qt 服务端网络拓扑**：Qt 运行在 Windows 主机（实测 WLAN IP `10.62.136.201`），BearPi 需连接同一局域网并访问 `10.62.136.201:45678`；Windows 防火墙入站规则和主机网络变化需在联调时处理。
3. **TCP Client 示例缺失**：SDK 只有 UDP client 和 TCP server 示例；客户端连接、分帧、重连和非阻塞收发需要自行实现并测试，不能假设 `recv` 一次即一条 JSON。
4. **E53 文档与源码引脚不一致**：C2 README 为旧款 Nano 的 GPIO8/14 描述，Nano 2 源码为 GPIO9/11；必须以源码和实物验证为准，第二小节验证灯/电机时确认实际响应。
5. **BH1750 读取耗时**：官方读取含约 180 ms 等待；与按键轮询、TCP 收发并发时需安排任务/时序，避免阻塞网络。
6. **I2C 共享总线**：SHT30 与 BH1750 共用 I2C1，需要统一初始化和访问序列，避免重复 `IoTI2cInit` 或并发冲突。
7. **cJSON 内存与消息边界**：WS63 内存有限，需限制报文长度、复用缓冲、及时释放，防止非法 JSON 或超长帧耗尽内存。
8. **时间同步**：SDK 含 lwIP SNTP（`lwip/sntp.h`、`sntp.c`），但是否可用、NTP 是否可达需实测；无法同步时只能使用明确的可配置基准时间，不得把开机时间冒充真实日期。
9. **烧录替换 Lab2**：当前板上是 Lab2 固件；第二小节烧录前需备份当前 fwpkg，并按用户规则由用户本人操作 BurnTool，不能自动烧录。
10. **motor 安全**：电机实际用途/驱动能力尚未实测，阶段二只声明 GPIO 控制能力，不得宣称真实通风效果。

---

## 9. 尚待用户确认的事项

1. Wi-Fi：是否允许先使用虚拟机 D10 示例中的现有配置试连？若失败，需要用户提供可用 2.4 GHz 热点名称与密码（密码仅本地配置，不进 Git、不进日志/报告）。
2. 按键方案已确认：短按切换自动/手动模式，长按切换到手动并切换补光灯；若第二小节实测 GPIO3 行为不符，将先报告再调整。
3. 烧录：确认第二小节完成后由你本人使用 `D:\XiaoBear\BurnTool_H3863\BurnTool.exe`、COM6 烧录，并确认是否需要我先备份当前 Lab2 fwpkg。
4. 根目录 README.md 保持删除状态（已确认，不恢复）。

---

## 10. 第二小节实施计划

第二小节只做**最小硬件验证程序**，不集成完整业务和网络通信：

1. 在 `firmware/SmartPet/` 建立最小源码（I2C1、SHT30、BH1750、GPIO9 灯、GPIO11 电机、GPIO3 按键），先不写 Wi-Fi/TCP/JSON 业务；
2. 同步到 SDK `app/SmartPet/`，在 `app/BUILD.gn` 临时激活 `SmartPet:smartpet`（保留 L2 注释行）；
3. 执行 `hb build --product-name bearpi_hm_nano_2`，记录本次真实构建日志、fwpkg 路径、大小和时间；
4. 输出烧录说明（用途、会替换 Lab2、fwpkg 位置、BurnTool 步骤、预期串口日志、通过标准、恢复方式）；
5. 由你决定是否烧录；我只提供程序、构建结果、烧录说明、预期输出和测试分析，不启动 BurnTool、不操作 COM6；
6. 输出 `docs/reports/stage2-section2-review.md`，若未烧录或无串口证据，只能标记“源码完成、编译通过、待实物验证”。

**本小节审核报告到此结束，等待用户审核。未获审核通过前不进入第二小节。**
