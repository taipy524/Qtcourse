# 阶段二第三小节审核报告：正式硬件驱动与设备抽象层

## 本节目标

在保留第二小节已验证代码基线的前提下，把验证代码整理为硬件适配层、驱动层、设备服务层和回归任务，并重新构建；SHT30、BH1750、补光灯、电机、短按/长按、串口异常处理需重新做实物回归，不能只以编译通过作为完成标准。

## 实际完成情况

1. **基线保留**：第二小节通过时的源码快照已保存到 `docs/reports/evidence/section2_verified_baseline/`（含 `MANIFEST.md` 和各文件 SHA256），未改动基线文件。
2. **长按事件确认**：
   - 第二小节归档日志中两次 `LONG` 之间相隔约 10 个传感器样本（约 10 秒），是两次独立长按；
   - 第三小节回归日志（`20261223_220008`）中 `seq=1 SHORT`、`seq=2 LONG`、`seq=3 LONG`，其中两次 `LONG` 相隔约 26 个传感器样本（约 26 秒）；用户确认实际操作为短按 1 次、长按 2 次，各次只上报一次，不是一次按压重复触发；
   - 正式按键驱动保留 `g_long_fired` 保护并改用 `osKernelGetTickCount()/osKernelGetTickFreq()` 计算真实按住时长。
3. **分层重构**：
   - 硬件适配层：`drivers/i2c_bus.c`（I2C1 统一初始化与读写封装，避免重复初始化）；
   - 驱动层：`sht30_driver.c`、`bh1750_driver.c`、`light_driver.c`、`motor_driver.c`、`button_driver.c`、`status_names.c`；
   - 设备服务层：`services/device_service.c`（统一设备状态、采样有效性、执行器控制和按键轮询）；
   - 回归任务：`src/smartpet_hw_check.c` 只调用设备服务接口，不再直接操作 GPIO/I2C，串口日志格式与第二小节保持一致。
4. **构建过程问题及处理**：
   - 初次编译缺少 `NULL` 所需 `<stddef.h>`，已补充头文件；
   - 重命名源文件后旧静态库成员残留导致重复定义，清理 `libsmartpet_hw_check.a` 和旧 `.o` 后重建成功。
5. **最终构建**：

```text
hb build --product-name bearpi_hm_nano_2
BUILD_EXIT=0
bearpi_hm_nano_2 build success
Cost Time: 0:00:55
```

6. **回归固件**：

```text
本地: E:\yuwans QT\SmartPetSystem\build\firmware\smartpet_section3_all.fwpkg
大小: 1,494,892 字节
SHA256: 623FBB1C3CDB33B99CBAB0C02E0931C777357A4C9F804D5B2181323EF3ADA1CD
内容自检: [LAB2]=0 [LAST]=0 [SMARTPET]=3 [SENSOR]=5；包含 "stage2 section3 device service started"
构建日志: build/sec3_build3.log
```

7. 已同步到 SDK：`app/SmartPet/` 18 个文件；`app/BUILD.gn` 仍只激活 SmartPet，Lab2 行保持注释。
8. **实物回归结果**（用户烧录第三小节固件并操作）：
   - 启动日志出现 `[SMARTPET] stage2 section3 device service started`；
   - 补光灯/电机启动自检日志 `status=OK readback` 正确，用户确认刚启动时实物有动作；按键阶段无执行器动作是本节设计（按键只识别上报，控制绑定在第四小节）；
   - 全日志 `VALID=164`、`INVALID=0`、`SHT30_COMM=0`、`BH1750_COMM=0`、`Output illegal string=0`、`[LAB2]=0`；
   - 按键：`seq=1 SHORT`，`seq=2/3 LONG`，用户确认操作是短按 1 次 + 长按 2 次，每次只上报一次。
9. **回归证据（仅使用本条日志归档）**：

```text
docs/reports/evidence/stage2_section3_serial_20261223_220008.rtf
大小: 23,570 字节
SHA256: 0735433489F208D9E04119FF80D1838BCFE9E9E437F8EF388CB67364B0B1129C
```

### 烧录与恢复说明

- 回归固件：`E:\yuwans QT\SmartPetSystem\build\firmware\smartpet_section3_all.fwpkg`（BurnTool、COM6、115200）。
- 第二小节固件保留在 `build/firmware/smartpet_hw_check_all.fwpkg`。
- 恢复 Lab2 使用 `E:\E盘桌面\嵌入式材料\实验二\Lab2_ws63-liteos-app_all.fwpkg`。

## 文件变更

### 新增（仓库）

- `firmware/SmartPet/include/`：`smartpet_types.h`、`i2c_bus.h`、`sht30_driver.h`、`bh1750_driver.h`、`light_driver.h`、`motor_driver.h`、`button_driver.h`、`device_service.h`
- `firmware/SmartPet/drivers/`：`i2c_bus.c`、`sht30_driver.c`、`bh1750_driver.c`、`light_driver.c`、`motor_driver.c`、`button_driver.c`、`status_names.c`
- `firmware/SmartPet/services/device_service.c`
- `docs/reports/evidence/section2_verified_baseline/`（第二小节基线快照）
- `docs/reports/evidence/stage2_section3_serial_20261223_220008.rtf`（第三小节回归日志）
- `docs/reports/stage2-section3-review.md`

### 修改

- `firmware/SmartPet/src/smartpet_hw_check.c`（改为调用设备服务的回归任务）
- `firmware/SmartPet/BUILD.gn`（新源文件列表）
- `docs/reports/stage2-section3-review.md`（更新为回归通过）
- SDK 内 `app/SmartPet/` 同步文件（非仓库）
- 无 Qt/模拟器/协议/数据库修改。

### 删除

- `firmware/SmartPet/include/smartpet_hw_check.h`
- `firmware/SmartPet/drivers/e53_ia1_probe.c`
- `firmware/SmartPet/drivers/board_button_probe.c`
- 项目根目录 `README.md` 保持用户主动删除状态，未恢复。

## 测试结果

| 项目 | 结果 |
|---|---|
| 第二小节代码基线保留 | 通过（`section2_verified_baseline` + SHA256 清单） |
| 长按事件独立性确认 | 通过（两次 LONG 间隔约 26 个传感器样本；用户确认两次独立长按，各只上报一次） |
| 第三小节正式驱动/服务分层 | 通过 |
| 固件构建 | 通过（55 秒，无编译错误/警告） |
| fwpkg 内容检查 | 通过（无 Lab2 残留，包含第三小节标记） |
| SHT30 实物回归 | 通过（`VALID` 持续，无 `SHT30_COMM`/CRC/越界错误） |
| BH1750 实物回归 | 通过（`VALID` 持续，光照随环境变化，无 `BH1750_COMM`） |
| 补光灯实物回归 | 通过（自检 readback 正确 + 用户确认实物动作） |
| 电机实物回归 | 通过（自检 readback 正确 + 用户确认短暂动作） |
| 短按/长按实物回归 | 通过（1 次短按、2 次独立长按，各自只上报一次） |
| 串口格式/异常处理回归 | 通过（无 `Output illegal string`、无 COMM/INVALID，无 Lab2 日志） |

## 未解决问题与风险

1. 按键在第三小节只做识别和上报，尚未绑定执行器动作；短按切换模式、长按切换手动并切换补光灯属于第四小节，本小节不做实物动作验证。
2. 构建目录在重命名源文件后需清理旧静态库/对象，后续小节继续注意。
3. SDK 启动噪声日志（`LOS_HwiCreate failed`、`osal_kthread_set_priority` 等）仍可能出现，不影响功能。
4. 电机只做 300 ms 安全脉冲，不宣称真实通风效果。
5. 烧录会替换 Lab2 运行固件，恢复依赖 Lab2 备份 fwpkg。

## 审核结论及下一节计划

- 本节结论：**源码分层整理完成、构建通过、已实物回归通过**。
- 等待用户审核本报告与归档日志。
- 审核通过后进入第四小节：嵌入式业务逻辑与本地控制（自动/手动模式、阈值回差、按键短按/长按动作绑定、传感器异常处理），本小节不提前实现。
