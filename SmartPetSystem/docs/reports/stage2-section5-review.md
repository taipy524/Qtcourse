# 阶段二第五小节审核报告：Wi-Fi、TCP、JSON 协议开发

## 完成内容

1. **Wi-Fi STA 接入**：新增 `network/smartpet_wifi.c`，注册连接状态回调、STA 使能、一次 AP 配置添加、关联/超时控制、`wlan0` DHCP 启动与绑定等待；掉线回调触发重新关联。
2. **TCP Client 与重连**：新增 `network/smartpet_tcp.c`、`services/network_service.c`，以 lwIP socket 连接 Qt Server（默认 `192.168.88.1:45678`）；非阻塞收发 + 有界发送超时；Wi-Fi/TCP 失败指数退避（500ms→5000ms，上限）。
3. **JSON 协议层**：新增 `smartpet_protocol.h/.c`（纯 C + cJSON），实现 4096 字节换行 framer（拆包/粘包/空行/首尾空白/超长丢弃恢复）、严格完整消费解析（拒绝尾随垃圾/嵌入 NUL）、时间戳生成校验、hello/telemetry/heartbeat/ack/status/event 构造及命令解析。
4. **协议一致性**：保持 `smartpet/1.0` schema 与 Qt `common/protocol.cpp` 校验一致；`source=hardware`；hello 首帧 `role=environment_hub`、`feeder.present=false`、capabilities 无 feeder；无 RTC/NTP 时 `timestamp=1970-01-01+uptime`，Qt 仍用 `received_at`。
5. **命令与业务隔离**：`set_mode`/`set_thresholds` 走业务服务并在下一有效采样生效；`set_light`/`set_motor` 在 AUTO 返回 `MODE_CONFLICT`，GPIO 失败返回 `HARDWARE_ERROR` 且不更新确认状态；`feed`/`refill` 返回 `NO_FEEDER`；未知命令 `UNKNOWN_COMMAND`；参数错误 `INVALID_PARAMS`。
6. **去重与异常**：当前会话固定缓存最近 8 条 `request_id` ACK；重复请求不重复执行，重放时刷新单调 `seq` 与时间戳以通过 Qt 重复序号过滤；新会话重置序号/分帧器/缓存/事件队列。无效 JSON、缺字段、协议/消息类型/设备不匹配均忽略。
7. **事件/状态/遥测**：短按/长按事件 + status、自动策略变化 status、传感器故障/恢复 `sensor_anomaly`（整机 active 在双传感器均恢复前保持 true）；仅 SHT30 与 BH1750 同时有效才发遥测；心跳按配置周期发送。
8. **配置与范围**：新增 `include/smartpet_config.example.h` 兜底模板（空 SSID、默认 IP/端口/设备 ID/周期）；未修改 Qt、模拟器、阶段一协议/数据库、SDK 底层、驱动层、Lab2 或根 `README.md`（保持删除）。

## 文件变更

- 新增：`include/smartpet_protocol.h`、`include/smartpet_wifi.h`、`include/smartpet_tcp.h`、`include/network_service.h`、`include/smartpet_config.example.h`。
- 新增：`network/smartpet_protocol.c`、`network/smartpet_wifi.c`、`network/smartpet_tcp.c`、`services/network_service.c`。
- 修改：`include/business_logic.h`、`business/business_logic.c`（阈值校验）、`include/business_service.h`、`services/business_service.c`（快照/事件/远程命令/ready 标志）、`src/smartpet_hw_check.c`（启动网络任务）、`BUILD.gn`（新源/cJSON/WiFi/lwIP include）。
- 新增：`tests/test_smartpet_protocol.c`、`scripts/test_smartpet_protocol.ps1`、`docs/protocol.md`、本报告。

## 宿主机测试（模拟输入）

- 协议：`scripts/test_smartpet_protocol.ps1`（MinGW GCC 8.1.0，`-std=c99 -O2 -Wall -Wextra -Werror`），日志 `build/smartpet_protocol_test.log`，`checks=8493 failures=0`、`RESULT: PASS`。
- 覆盖：时间戳格式/闰年/非法值；framer 分片、粘包、空白、超长丢弃恢复；全部消息构造与字段范围；阈值边界与 double 精度校验；命令参数/错误码分类；尾随垃圾/嵌入 NUL/超长命令；ACK 缓存淘汰、重放刷新与最大长度帧适配发送缓冲。
- 回归：`scripts/test_smartpet_business.ps1`，日志 `build/smartpet_business_test.log`，`checks=224 failures=0`、`RESULT: PASS`。
- 说明：network_service/smartpet_tcp/smartpet_wifi 依赖 RTOS/lwIP/WiFi SDK，仅通过交叉编译验证，未做宿主机 mock 测试。

## 固件交叉构建（实际执行）

- 经 SSH 同步 33 个固件文件（排除 `smartpet_config.h`；VM 无该文件，使用示例空 SSID 兜底）；删除旧 `libsmartpet_hw_check.a`、`libsht3x_lab.a` 后执行 `hb build --product-name bearpi_hm_nano_2`。
- `BUILD_EXIT=0`，`bearpi_hm_nano_2 build success`，耗时 `0:00:58`；构建日志 `build/sec5_build_final.log`（20,699 字节）。
- 15 个 SmartPet 源对象全部交叉编译成功，无 `warning:`/`error:`（仅环境提示找不到 ccache）；`libsht3x_lab.a` 保持不存在。
- 产物：`build/firmware/smartpet_section5_all.fwpkg`，1,500,012 字节。
- SHA256：`52E5E989AD3A82E019939A3B762A9C5FFB08D9324E75B55F3F8219298E88AD10`。
- 二进制字符串确认含 `[SMARTPET] stage2 section5 Wi-Fi/TCP/JSON network started`、`[NET] stage2 section5 network task started...` 与 `[NET]` 日志标记；无旧 `[LAB2]`/`Lab2` 残留。

## 未解决风险与遗留

1. **真实硬件/网络联调未进行**：未烧录、未操作 COM6；Wi-Fi 关联/DHCP、TCP 重连、Qt 端 hello/遥测/ACK/status/event 显示、重复请求、断线恢复需获授权后烧录并联合 Qt Server 实测。
2. **当前产物为离线配置兜底**：VM 与本地均无实际 `smartpet_config.h`；直接烧录本产物会打印 SSID 未配置并保持离线，实测前需按部署环境创建本地 `smartpet_config.h`（SSID/密码/Qt PC IP/端口/设备 ID）重新同步构建并烧录。
3. **第三、四小节硬件回归仍遗留**：传感器故障、GPIO 故障、长按时序、执行器动作与串口日志未实物确认；旧串口证据不能替代新固件验证。
4. **协议边界**：ACK 去重缓存为 8 条且不跨重连；事件队列 16 条满时丢弃新事件；时间戳非墙钟；重复 request_id 重放使用新 seq（较阶段一模拟器原帧重发有修正）；`docs/protocol.md` 已记录。
5. 未修改 Qt、模拟器、协议、数据库和阶段一测试，未做 Qt 端到端回归；未执行 commit/push。

## 下一节计划

- 等待用户审核第五小节源码、`docs/protocol.md` 与本报告；获明确授权后再进行配置真实网络参数、烧录联调与阶段二整体验收，不擅自烧录、提交或推送。

PASS
