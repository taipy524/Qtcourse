# 阶段二第四小节审核报告：嵌入式业务逻辑开发

## 完成内容

1. **纯 C 业务策略**：新增 `business_logic`，实现阶段一既定阈值/回差、AUTO/MANUAL 模式、短按/长按决策、SHT30/BH1750 独立有效性、传感器故障/恢复和“目标状态/确认状态”分离。
2. **业务服务层**：新增 `business_service`，用 CMSIS-RTOS2 互斥量串行化采样、按键、策略、执行器控制与日志；复用第三小节设备服务和驱动，不重复实现驱动。
3. **控制规则**：沿用 `tempLow=10C, tempHigh=30C, hysteresis=1C`、`humLow=25%, humHigh=70%, hysteresis=5%`、`lightOn<150lx, lightOff>=300lx`；电机为持续开关控制，300ms 仅用于启动自检。
4. **模式与按键**：启动默认 AUTO；GPIO3/F1 短按切换 AUTO/MANUAL；长按 1500ms 进入 MANUAL 并切换补光灯，F2 不处理；手动模式不执行自动策略。
5. **异常处理**：SHT30/BH1750 故障独立处理，单个故障不阻断另一个有效传感器的自动控制；无效数据不参与决策，故障期间保持执行器确认状态，恢复后下一有效采样重新评估；GPIO 控制失败保留错误且不更新确认状态。
6. **状态日志**：保留 `[SENSOR]` 整数格式并新增 `[BUSINESS]`、`[KEY]`、`[CTRL]`、`[FAULT]`、`[RECOVER]` 日志；无浮点 `printf` 格式。
7. **范围控制**：未实现第五小节 Wi-Fi/TCP/JSON；未修改 Qt、模拟器、协议、数据库、驱动层、SDK 底层或 Wi-Fi 配置；根目录 `README.md` 保持删除状态。

## 文件变更

- 新增：`firmware/SmartPet/include/business_logic.h`、`include/business_service.h`、`business/business_logic.c`、`services/business_service.c`。
- 新增：`firmware/SmartPet/tests/test_business_logic.c`、`scripts/test_smartpet_business.ps1`、`docs/reports/stage2-section4-review.md`。
- 修改：`firmware/SmartPet/src/smartpet_hw_check.c`（接入业务服务/按键/同步）、`firmware/SmartPet/BUILD.gn`（加入业务模块）。
- 未修改：`services/device_service.c`、全部 `drivers/*`、`include/smartpet_types.h`、阶段一工程及第三小节报告与基线快照。

## 宿主机单元测试（模拟输入）

执行 `scripts/test_smartpet_business.ps1`：MinGW GCC 8.1.0，`-std=c99 -Wall -Wextra -Werror`，`compile_exit=0`、`run_exit=0`，日志 `build/smartpet_business_test.log`。

| 覆盖项 | 结果 |
|---|---|
| 温度/湿度触发与恢复阈值、回差保持、无低阈值电机策略 | 通过 |
| 光照 150/300lx 边界与回差保持 | 通过 |
| AUTO/MANUAL 短按切换；手动模式不被自动策略覆盖；切回 AUTO 重评估 | 通过 |
| 长按进入 MANUAL 并切换灯；已手动时再长按只切灯 | 通过 |
| SHT30/BH1750 单故障互不阻断；恢复后重评估 | 通过 |
| 无效数据（含极端值）不触发控制；故障/恢复标志正确 | 通过 |
| 灯/电机开关 GPIO 失败不更新确认状态、保留错误并可重试 | 通过 |
| 汇总 | `checks=224 failures=0`，`RESULT: PASS` |

## 固件构建结果（实际执行）

- 经 SSH 同步 23 个固件文件（排除本地 `smartpet_config.h`），删除旧 `libsmartpet_hw_check.a` 与 `libsht3x_lab.a` 后执行 `hb build --product-name bearpi_hm_nano_2`。
- `BUILD_EXIT=0`，`bearpi_hm_nano_2 build success`，耗时 `0:00:56`；日志 `build/sec4_build1.log`。
- 11 个 SmartPet 源对象参与交叉编译，无 `error:`/编译 `warning:`；仅有 `ccache` 未找到的环境警告。
- 归档成员确认含 `business_logic.o`、`business_service.o`、`device_service.o` 及既有驱动；远程 `libs` 无 `libsht3x_lab.a`。
- 产物：`build/firmware/smartpet_section4_all.fwpkg`，1,498,604 字节。
- SHA256：`6A0DBAEC0D0230111222ECB879EA0CB9D00E422AC95046D49EE5045BD0A2C7D9`。
- 二进制检查：含 `stage2 section4 business logic started`、`init guard failed`；无第三小节 `section3` 启动标记，无 `[LAB2]`/`Lab2` 残留。

## 未解决风险与遗留

1. **真实硬件回归未进行**：本节只完成模拟输入单元测试和交叉编译；SHT30/BH1750 实际故障注入、GPIO 故障、长按时序、灯/电机动作及串口日志需烧录后实物确认。
2. **第三小节修复版实物回归仍遗留**：`smartpet_section3_fix_all.fwpkg` 尚未烧录验证；旧归档日志不能替代修复版及第四小节新固件验证。
3. **服务层未做宿主机 mock 单测**：业务规则已由纯 C 测试覆盖；设备服务/按键驱动集成由交叉编译和后续实物回归覆盖。
4. 未测试阶段一 Qt/模拟器/协议/数据库回归（相关代码未改动）；未进行 Git commit/push。

## 下一节计划

- 等待用户审核本报告和第四小节源码；获明确批准后再进入第五小节（Wi-Fi/TCP/JSON 通信），当前未开始。

PASS
