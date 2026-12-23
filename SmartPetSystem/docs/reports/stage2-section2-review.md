# 阶段二第二小节审核报告：最小硬件验证程序

## 本节目标

编写并构建独立的最小硬件验证程序，只验证 SHT30、BH1750、补光灯、电机和 GPIO3 按键；不包含 Wi-Fi、TCP、JSON 和业务逻辑。

## 实际完成情况

### 已完成

1. 新增 `firmware/SmartPet/`：`include/smartpet_hw_check.h`、`drivers/e53_ia1_probe.c`、`drivers/board_button_probe.c`、`src/smartpet_hw_check.c`、`BUILD.gn`。
2. 新增同步脚本 `scripts/sync_bearpi_firmware.ps1`（SSH/SCP 同步，排除本地配置）。
3. 已同步到 SDK：`device/board/bearpi/bearpi_hm_nano_2/app/SmartPet/`（5 个文件）。
4. SDK `app/BUILD.gn` 激活 `SmartPet:smartpet_hw_check`，原 `L2_sht3x_lab` 行仅注释保留，Lab2 源码未改动。
5. 构建过程定位并修正三个问题：
   - 旧 `libsht3x_lab.a` 被 `hm_build.sh` 一并链接，导致 Lab2 与 SmartPet 同时运行；已删除该生成库；
   - SHT30 首次读取缺少测量建立时间；已加 20 ms 延时并先读 BH1750；
   - LiteOS `printf` 不支持 `%.2f`/`%u`；已改为整数定点格式。
6. 最终构建：

```text
hb build --product-name bearpi_hm_nano_2
BUILD_EXIT=0
bearpi_hm_nano_2 build success
Cost Time: 0:00:53
```

7. 最终固件：

```text
本地: E:\yuwans QT\SmartPetSystem\build\firmware\smartpet_hw_check_all.fwpkg
大小: 1,493,996 字节
SHA256: C6FEECF8CFF551C6A84A4A0092A6B06F9016092D785D283B03F9999C639560A6
fwpkg 字符串自检: [LAB2]=0 [LAST]=0 [SMARTPET]=3 [SENSOR]=5
```

8. 已由用户用 BurnTool 烧录到 COM6，并在 MobaXterm（115200）观察串口；用户确认补光灯实际亮灭、电机实际短暂动作。
9. 测试证据（仅使用本条日志归档）：

```text
docs/reports/evidence/stage2_section2_serial_20261223_183556.rtf
SHA256: F8A641C2F20311F20FA199A528DC6AE12EB89512B4542DD31EB1F774C59CD130
```

### 烧录说明

- 烧录工具：`D:\XiaoBear\BurnTool_H3863\BurnTool.exe`，串口 COM6、115200。
- 烧录前关闭占用 COM6 的串口助手；选择 fwpkg 后 Connect，必要时按 RESET。
- 恢复 Lab2 使用备份：`E:\E盘桌面\嵌入式材料\实验二\Lab2_ws63-liteos-app_all.fwpkg`。

## 文件变更

### 新增（仓库）

- `firmware/SmartPet/`（5 个源码/构建文件）
- `scripts/sync_bearpi_firmware.ps1`
- `docs/reports/stage2-section2-review.md`
- `docs/reports/evidence/stage2_section2_serial_20261223_183556.rtf`

### 修改

- SDK 内（非仓库）：`app/BUILD.gn`，注释 L2、激活 SmartPet。
- 无 Qt/模拟器/协议/数据库修改。

### 删除

- 无。

## 测试结果

| 项目 | 结果 | 证据 |
|---|---|---|
| 固件构建（`hb build`） | 通过 | `build/sec2_build3.log` |
| fwpkg 内容检查 | 通过（无 Lab2 残留） | 字符串自检 |
| SHT30 实物读取 | 通过（连续 `VALID`，无 COMM/CRC 错误） | 归档 RTF |
| BH1750 实物读取 | 通过（连续 `VALID`，光照随遮挡变化） | 归档 RTF |
| 补光灯实物开关 | 通过（日志 readback 正确 + 用户确认实物亮灭） | 归档 RTF + 用户确认 |
| 电机实物动作 | 通过（日志 readback 正确 + 用户确认短暂动作） | 归档 RTF + 用户确认 |
| GPIO3 短按/长按 | 通过（`seq=1 SHORT`、`seq=2/3 LONG`、`seq=4 SHORT`） | 归档 RTF |
| 串口格式与异常处理 | 通过（无 `Output illegal string`、无 SHT30_COMM） | 归档 RTF |
| Wi-Fi/TCP/JSON | 本节未实现，不测试 | — |

日志统计：RESET 后传感器 `VALID` 87 条；按钮事件 4 次（2 次 SHORT、2 次 LONG）。

## 未解决问题与风险

1. 启动阶段偶发 SDK 底层日志（`Flash Init Fail`、`LOS_HwiCreate failed`、`osal_kthread_set_priority parameter invalid`），不影响本次功能，保留为已知 SDK/板级噪声。
2. 电机仅验证 GPIO 控制和 300 ms 短脉冲，不宣称真实通风效果。
3. 本节固件无网络功能；Wi-Fi/TCP/JSON 属第五小节。
4. 后续小节构建前必须清理 `out/.../libs/` 中旧应用静态库，避免再次混链。
5. 烧录会替换 Lab2 运行固件，恢复依赖 Lab2 备份 fwpkg。

## 审核结论及下一节计划

- 本节结论：**源码完成、构建通过、已实物验证通过**。
- 等待用户审核本报告与归档日志。
- 审核通过后进入第三小节：把本节代码整理为正式硬件驱动与设备抽象层（SHT30、BH1750、灯、电机、按键驱动 + 设备服务层），保证验证功能不退化并重新构建。
