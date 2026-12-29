# 阶段二第三小节审核报告：正式硬件驱动与设备抽象层（审核修复）

## 本节目标

保留第二小节基线，修复第三小节审核问题：GPIO 初始化返回值、设备初始化线程安全、各驱动初始化失败处理、报告精简和 Lab2 恢复说明；不进入第四小节。

## 实际完成情况

1. **GPIO 初始化检查**：`i2c_bus.c`、`light_driver.c`、`motor_driver.c`、`button_driver.c` 中所有 `IoTGpioInit/SetFunc/SetDir/SetPull/SetOutputVal` 调用均检查 `IOT_SUCCESS`；失败返回 `SP_HW_ERR_GPIO`，不置 `g_ready=1`。
2. **初始化线程安全**：已核对 SDK 配置 `LOSCFG_BASE_IPC_MUX=y`，CMSIS-RTOS2 提供 `osMutexNew/osMutexAcquire/osMutexRelease`（LiteOS 实现为 `LOS_MuxCreate/LOS_MuxPend/LOS_MuxPost`）。启动任务前创建 `g_initMutex`；`sp_device_init()` 全程持锁，互斥量创建/获取/释放失败返回 `SP_HW_ERR_INIT_SYNC`。
3. **初始化失败处理**：`sp_device_init()` 汇总检查 I2C、补光灯、电机、按键四个驱动初始化状态；任一失败则 `initialized=0` 并返回对应错误状态，只有全部成功才 `initialized=1`。SHT30/BH1750 读数错误仍在采样路径返回并使样本无效。
4. **报告与 Lab2 说明**：本文件精简至 60 行内；用户已明确选择不备份 Lab2，因此不声称存在可靠的 Lab2 恢复包。
5. **范围控制**：`docs/reports/evidence/section2_verified_baseline/` 及 SHA256 清单未修改；阶段一 Qt、模拟器、协议、数据库、Wi-Fi 配置未修改。
6. **重新构建**：同步 18 个固件文件到 SDK，清理旧 `libsmartpet_hw_check.a` 与 `libsht3x_lab.a` 后执行 `hb build --product-name bearpi_hm_nano_2`。

## 文件变更

- 修改：`firmware/SmartPet/drivers/i2c_bus.c`、`light_driver.c`、`motor_driver.c`、`button_driver.c`、`status_names.c`。
- 修改：`firmware/SmartPet/include/smartpet_types.h`（新增 `SP_HW_ERR_INIT_SYNC`）、`include/device_service.h`（新增初始化锁创建接口）、`services/device_service.c`（互斥保护与全驱动失败处理）、`src/smartpet_hw_check.c`（任务启动前创建初始化锁）。
- 修改：`docs/reports/stage2-section3-review.md`。
- 保留但未纳入源码版本控制：`build/sec3_fix_build1.log`、`build/firmware/smartpet_section3_fix_all.fwpkg`。
- 未修改：第二小节基线快照、阶段一工程、模拟器、协议、数据库、Wi-Fi 配置；根目录 `README.md` 保持用户删除状态。

## 测试结果

| 项目 | 结果 | 说明 |
|---|---|---|
| 固件构建 | 实际执行通过 | `BUILD_EXIT=0`，58 秒，日志无 `error:`/`warning:` |
| fwpkg 内容检查 | 实际执行通过 | 1,495,212 字节；`[LAB2]=0`、`[LAST]=0`，含第三小节启动与锁失败标记 |
| 基线快照完整性 | 检查通过 | `section2_verified_baseline` 与 SHA256 清单保留未改 |
| 本次修复固件实物回归 | **尚未重新进行** | 新固件尚未烧录，SHT30/BH1750/灯/电机/按键/串口需重新实物验证 |
| 第三小节旧固件实物回归 | 已实际执行（历史） | 归档 `20261223_220008`：`VALID=164`，无通信错误/非法串口，短按 1 次、长按 2 次各只上报一次 |
| 阶段一 Qt/模拟器/协议/数据库回归 | 未重新执行 | 本节未修改相关代码 |

```text
构建：bearpi_hm_nano_2 build success，Cost Time 0:00:58，BUILD_EXIT=0
固件：build/firmware/smartpet_section3_fix_all.fwpkg
大小：1,495,212 字节
SHA256：CB312C87204B914EDE64D2D00C786C74CC5BE16C4E619461B5D18F948BF9D72E
日志：build/sec3_fix_build1.log
```

## 未解决风险

1. 修复后的固件尚未进行实物回归；旧日志只证明修复前固件通过，不能替代新固件验证。
2. 按键动作绑定仍属于第四小节，本小节只完成识别和上报。
3. 烧录会替换板子当前固件；按用户决定不备份 Lab2，不提供可靠恢复包。
4. SDK 启动噪声日志（`LOS_HwiCreate failed`、`osal_kthread_set_priority` 等）仍可能存在。

## 审核结论

- 审核问题已修复、重新构建通过；本次修复固件的实物回归尚未重新进行。
- 等待用户审核，不进入第四小节；如用户要求，再烧录 `smartpet_section3_fix_all.fwpkg` 进行本次固件的实物回归。
