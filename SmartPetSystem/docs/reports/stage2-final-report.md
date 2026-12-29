# 阶段二最终报告：固件集成、构建验收与阶段二交付

- 日期：2026-12-24；范围：仅阶段二第六小节；依据《智能宠物系统_全流程工程任务书.md》。
- 边界：未修改 Qt、模拟器、阶段一协议/数据库、SDK 底层、驱动层或 Lab2；未恢复根目录 `README.md`；未烧录、未操作 COM6、未连接真实网络、未 commit/push。

## 1. 六个小节完成情况

| 小节 | 已完成内容 | 验证状态 |
|---|---|---|
| 1 SDK 环境复核 | SDK/工具链/板卡/API 调研、工程前置与文档 | 完成；无本节硬件修改 |
| 2 最小硬件验证程序 | 独立 SHT30/BH1750/补光灯/电机/GPIO3 验证固件 | 源码/构建完成；历史最小实物验证通过，仅作基线 |
| 3 正式驱动与设备抽象 | 驱动层、设备服务层、故障隔离与接口整理 | 源码/构建完成；修复版实物回归待做 |
| 4 嵌入式业务逻辑 | 纯 C AUTO/MANUAL、阈值回差、按键、故障与事件 | 源码/构建完成；业务单测通过；实物回归待做 |
| 5 网络与协议 | Wi-Fi STA、TCP Client、cJSON/协议/framer、`docs/protocol.md` | 源码/构建完成；协议单测通过；真实联网联调待做 |
| 6 集成与构建验收 | 集成审查、配置机制核查、宿主测试、完整 SDK 构建、本报告 | 本节完成；真实硬件与端到端验证未完成 |

**源码开发完成、宿主机测试通过、固件构建成功；真实硬件验证尚未完成。**

## 2. 集成审查与本节修复

- 调用关系与分层一致：驱动层 ← 设备服务层 ← 业务服务层 ← 网络服务层；传感器/按键任务与网络任务通过业务互斥量及 ready 标记衔接，无重复初始化、重复控制或明显资源泄漏。
- 协议保持 `smartpet/1.0`、固件 `source=hardware`、`role=environment_hub`、`feeder.present=false`；模拟喂食与真实环境遥测来源保持分离，`feed`/`refill` 返回 `NO_FEEDER`。
- 修复 1（安全配置）：`.gitignore` 增加 `smartpet_config.h`，与同步脚本排除规则共同避免 Wi-Fi 密码误入 Git；`docs/protocol.md` 同步说明。
- 修复 2（通信模块被裁切）：空 SSID 兜底时，编译器将 `SMARTPET_WIFI_SSID[0] == '\0'` 静态折叠为恒真并裁掉后续网络代码（首次兜底产物 1,500,012 字节，缺失通信/命令标记）。现改为 `sp_wifi_ssid_is_configured()` 跨编译单元运行期检查：缺失配置仍打印 `[NET][ERROR] Wi-Fi SSID not configured...` 并保持离线，但通信模块完整保留在固件中。

## 3. 配置状态

- 已根据用户确认的手机热点写入本地 `smartpet_config.h`：SSID 为“<???????????????>”，Qt 主机为 Windows 当前 WLAN IPv4 `192.168.43.4`，端口 `45678`；热点密码已与 Windows 当前已连接配置核对一致，不写入 Git、日志或报告。
- 本地配置受 `.gitignore` 和同步脚本保护，另通过受控 SCP 单独同步到 VM（权限 600）；本地/VM 配置 SHA256 一致，未进入 Git。
- `192.168.43.4` 为当前热点会话的 PC 地址；热点重连或网络切换后需重新核对 Windows 当前 WLAN IPv4 及 Qt Server 监听地址，不固定写入 `10.62.136.201`。

## 4. 宿主机测试（最终代码复核）

- `scripts/test_smartpet_business.ps1`：`checks=224 failures=0`，`RESULT: PASS`，`compile_exit=0`、`run_exit=0`，脚本退出码 0；日志 `build/smartpet_business_test.log`。
- `scripts/test_smartpet_protocol.ps1`：`checks=8493 failures=0`，`RESULT: PASS`，脚本退出码 0；日志 `build/smartpet_protocol_test.log`；汇总 `build/sec6_host_tests.log`。
- 仅覆盖纯 C 业务规则与协议层，不等同于硬件、GPIO 或真实 TCP 联调。

## 5. SDK 构建与最终固件

- 清理旧 SmartPet 目标文件/静态库与 `out` 下 Lab2 残留后，以真实热点配置执行 `hb build --product-name bearpi_hm_nano_2`：`build success`，退出码 0，耗时 0:00:52；编译错误/警告 0，15 个 SmartPet 源文件全部重新编译。
- 静态库 `libsmartpet_hw_check.a` 含全部 15 个目标；联网产物已确认包含配置的 SSID、主机 IP、业务逻辑、设备/业务服务、协议、Wi-Fi/TCP、命令与按键/传感器模块标记；`[LAB2]`/`Lab2`/`L2_sht3x_lab`/`libsht3x_lab` 残留均为 0。
- 最终联网固件：`build/firmware/smartpet_stage2_configured_all.fwpkg`
- 大小：`1,541,740` 字节；SHA256：`11C85BF6EE51AA2DC172E1F9BC4EA4173A18B72A956A3F9B07ACCA4BD13A58BA`；本地与 VM 校验一致。
- 构建日志：`build/sec6_configured_build.log`。此前兜底验证包 `smartpet_stage2_final_all.fwpkg` 保留用于记录，不用于本次烧录。

## 6. 已知问题与未完成事项

1. **真实硬件回归未完成**：第三小节修复版、第四小节的传感器独立故障/恢复、GPIO 故障不更新确认状态、长按时序及执行器动作，均未在本次集成固件上烧录确认。
2. **端到端网络未验证**：Wi-Fi 关联/DHCP、TCP 重连、Qt 端 hello/遥测/心跳/ACK/status/event、重复 `request_id`、断线恢复及离线拒绝均未实测；无串口或 Qt 端联调证据。
3. 联网配置与联网固件已就绪；仍需用户使用 BurnTool 在 COM6 烧录本次联网固件，真实 Wi-Fi 关联/DHCP 与 TCP 连接尚未发生。
4. 未烧录、未操作 COM6、未由固件连接真实网络、未 commit/push；Qt 与阶段一模块未做回归（相关源码未改动）。

## 7. 烧录与阶段三前置条件

1. 烧录前确认 Qt Server 监听 `192.168.43.4:45678`；由用户使用 BurnTool 在 COM6 烧录 `build/firmware/smartpet_stage2_configured_all.fwpkg`，并核对 SHA256 `11C85BF6EE51AA2DC172E1F9BC4EA4173A18B72A956A3F9B07ACCA4BD13A58BA`。
2. 烧录后读取串口日志并完成第三至第六小节实物回归、Wi-Fi 关联/DHCP、TCP 重连及 Qt Server 端到端联调；若热点重连导致 PC IPv4 变化，先更新 Qt 主机地址并重建再烧录。
3. 完成硬件验收并获用户审核及单独授权后，方可执行 Git commit/push 与进入阶段三。

## 结论

源码开发、宿主机测试、SDK 构建和联网配置均已就绪并通过；因新联网固件尚未烧录，真实硬件回归与端到端联网验证未完成，阶段二暂不具备完整交付/验收条件，等待用户烧录验证。

BLOCKED
