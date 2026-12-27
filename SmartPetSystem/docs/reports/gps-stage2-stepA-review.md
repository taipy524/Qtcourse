# GPS 阶段二步骤 A 验收报告：UART 有界读取、NMEA 解析与定位状态机

- 日期：2026-12-27
- 工程路径：`E:\yuwans QT\SmartPetSystem`
- 执行范围：仅执行 GPS 阶段二步骤 A；完成后停止，未进入步骤 B。
- 依据资料（执行前已阅读核对）：
  1. `docs/reports/gps-stage1-implementation-plan.md`（第 4、5、12 节步骤 A、13~15 节）
  2. `docs/reports/gps-stage0-source-audit.md`（第 7~10 节真实 SDK 接口与阻塞风险）
  3. `SmartPetSystem_GPS功能扩展工程任务书.md`（阶段 2 及强制执行顺序）
- 执行边界：未修改 `firmware/SmartPet/`，未修改原环境监测固件、GPIO11 电机、协议、Qt、SQLite、模拟器或地图；未烧录、未连接硬件、未操作 COM6、未安装/升级 SDK 或系统环境变量；未在本地工程仓库执行 Git 提交或推送（阶段报告按用户要求在临时克隆中上传 GitHub）。

## 执行前资料核对与冲突/歧义记录

1. **任务书阶段 2 第 1 条与阶段 0/1 审计约束的表面冲突**：任务书提到“优先复用当前 SDK 中适配 BearPi-HM Nano 2 的 E53-ST1 驱动和官方 GPS 示例”；但阶段 0/1 已确认原 `E53ST1ReadData()` 通过 `uapi_uart_read()` 做 500 字节阻塞读取（timeout 被忽略），且 `E53ST1Init()` 会初始化 GPIO11 PWM 蜂鸣器，与现有 E53_IA1 电机 GPIO11 冲突。本步骤遵循用户本次明确要求及阶段 1 步骤 A 设计：**不调用/不链接 E53-ST1 原驱动、`E53ST1Init`/`E53ST1ReadData`、`IoTUartRead` 或 `uapi_uart_read`**，仅使用经真实 SDK 头文件核对的 `uapi_uart_*` RX 回调路径；未扩大修改范围。
2. **阶段 1 定位超时/状态转换描述不够唯一**：阶段 1 第 4.5 节写出 `FIXED --(status=V / 校验失败 / 超过无新有效数据超时)--> NO_FIX / SEARCHING`，且 `SEARCHING --(RMC status=V 或一直无有效句子)--> 保持 SEARCHING / NO_FIX`。本步骤记录了该歧义并采用保守实现（详见第 6 节）：校验/格式/字段错误绝不改变状态；`SEARCHING` 冷启动无数据时保持 `SEARCHING`；只有 `FIXED` 超过 `GPS_FIX_TIMEOUT_MS` 才进入 `NO_FIX`；`V` 明确进入 `NO_FIX`；`UNAVAILABLE` 只由 UART/初始化失败触发。未改变状态枚举定义，超时可配置以便阶段 6 按 L80-R 实测调参。
3. **文件范围**：阶段 1 步骤 A 预计文件包含 `gps_uart.*`、`gps_nmea.*`、`gps_config.example.h`；为满足“新增定位状态机模块”和可重复测试，额外新增 `gps_fix_state.*`、纯逻辑/假 SDK 测试及测试脚本，均处于允许范围。未新增完整 GPS 固件入口、`BUILD.gn` 固件构建或 TCP 流程（留步骤 B）。
4. **评审修正（2026-12-27）**：根据用户评审意见修正 `(0,0)` 判断——`(0,0)` 是地理上真实存在的坐标，合法性首先依据 RMC `A/V` 状态、校验和、坐标格式和范围，不再单独禁止 `(0,0)`。合法 RMC A 且坐标格式/范围正确时，`(0,0)` 允许进入 `FIXED`；合法 RMC V 仍进入 `NO_FIX` 且不暴露坐标；解析器与状态机防御校验同步调整，并新增合法 `(0,0)` A 报文测试。未做其他重构。

---

## 1. 本步骤完成情况

- [x] **UART 有界读取底层**：新增 `gps_uart` 模块，使用真实 SDK 声明的 `uapi_uart_init()`、`uapi_uart_unregister_rx_callback()`、`uapi_uart_register_rx_callback()`、`uapi_uart_deinit()`；静态 RX 缓冲、固定容量环形缓冲、仅中断上下文轻量拷贝、初始化失败状态与 `[GPS][ERROR]` 日志；非阻塞 `gps_uart_read()`，无数据时立即返回 0。
- [x] **NMEA 解析**：新增纯 C `gps_nmea` 模块，支持 `$GPRMC`/`$GNRMC`，处理 `$` 起始、字段分隔、CR/LF、长度上限、超长丢弃恢复、校验和、A/V、经纬度受控十进制解析、半球/范围校验（允许合法 A 的 `(0,0)`）、连续帧与拆包；解析统计与状态机分离。
- [x] **定位状态机**：新增纯 C `gps_fix_state` 模块，实现 `unavailable`、`searching`、`no_fix`、`fixed`，有效坐标更新、合法 V、超时转换、最后有效坐标历史保留、无效时不暴露当前坐标、错误报文不改状态。
- [x] **可重复宿主机测试**：19 组测试、1304 项检查全部 PASS（含新增合法 `(0,0)` A 报文测试）；另使用 VM 上真实 WS63 SDK 头文件和编译参数完成三个模块的目标侧对象文件语法/编译验证（3 个对象均退出码 0，`TARGET_COMPILE_OK`）。
- [x] **验收报告**：本文件。
- [ ] 真实 UART2 中断回调、L80-R 串口输出、定位超时参数和 GPIO7/8 实物连通性未验证（本步骤禁止操作硬件；见第 8、10、11 节状态说明）。

## 2. 实际新增和修改的文件清单

### 2.1 新增文件（均未被 Git 暂存/提交）

| 文件 | 用途 |
|---|---|
| `firmware/SmartPetGps/include/gps_config.example.h` | 步骤 A 可调参数模板/默认值：UART2 总线、9600、512 字节硬件 RX、1024 字节环形缓冲、128 触发长度、NMEA 最大 160 字节、定位超时 5000ms |
| `firmware/SmartPetGps/drivers/gps_uart.h` | UART 有界接收模块接口、状态码、统计结构 |
| `firmware/SmartPetGps/drivers/gps_uart.c` | 真实 SDK UART2 初始化/RX 回调/SPSC 环形缓冲/非阻塞读取实现 |
| `firmware/SmartPetGps/drivers/gps_nmea.h` | NMEA 行缓冲、RMC 结果、事件与统计结构 |
| `firmware/SmartPetGps/drivers/gps_nmea.c` | 纯 C 行组装、校验和、RMC/坐标解析、错误计数实现 |
| `firmware/SmartPetGps/drivers/gps_fix_state.h` | 定位状态、快照与状态机接口 |
| `firmware/SmartPetGps/drivers/gps_fix_state.c` | 纯 C 定位状态机、超时、最后有效坐标历史保留实现 |
| `firmware/SmartPetGps/tests/test_gps_stepA.c` | 19 组宿主机测试主程序 |
| `firmware/SmartPetGps/tests/fake_sdk/pinctrl.h` | 宿主机测试专用最小引脚定义（非目标 SDK） |
| `firmware/SmartPetGps/tests/fake_sdk/uart.h` | 宿主机测试专用 UART API 镜像声明（非目标 SDK） |
| `firmware/SmartPetGps/tests/fake_sdk/fake_uart.h` | 假 UART 测试辅助接口 |
| `firmware/SmartPetGps/tests/fake_sdk/fake_uart.c` | 假 UART 驱动：捕获初始化参数、回调登记、注入 RX 块/错误 |
| `scripts/test_gps_stepA.ps1` | 可重复运行的宿主机编译/测试脚本（仅编译本步骤模块和测试） |
| `docs/reports/gps-stage2-stepA-review.md` | 本验收报告 |

### 2.2 修改的既有文件

**无。** 未修改 `firmware/SmartPet/`、现有测试、Qt 客户端、协议、数据库、构建脚本、`.gitignore`、阶段 0/1 报告或 `README.md`。

### 2.3 测试生成的构建产物（位于 `.gitignore` 忽略的 `build/`）

- `build/gps_stepA/test_gps_stepA.exe`
- `build/gps_stepA/gps_stepA_test.log`

二者为测试构建产物，不纳入源码变更；未删除既有用户文件。

## 3. UART 接口依据及真实 SDK API 声明

执行前通过只读方式检查了 VM 上的 BearPi SDK `/home/bearpi/bearpi-hm_nano_2`，未修改 SDK 或任何系统环境。关键真实文件与声明如下：

### 3.1 SDK 头文件声明

文件：`device/soc/hisilicon/ws63v100/sdk/include/driver/uart.h`

```c
/* uart.h:160-165 */
typedef struct uart_buffer_config {
    void *rx_buffer;
    size_t rx_buffer_size;
} uart_buffer_config_t;

/* uart.h:180-204 */
typedef enum uart_rx_condition {
    UART_RX_CONDITION_FULL_OR_IDLE = (UART_RX_CONDITION_MASK_FULL | UART_RX_CONDITION_MASK_IDLE),
    UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA = (UART_RX_CONDITION_MASK_FULL | UART_RX_CONDITION_MASK_SUFFICIENT_DATA),
    UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE = (UART_RX_CONDITION_MASK_FULL |
                                                         UART_RX_CONDITION_MASK_SUFFICIENT_DATA |
                                                         UART_RX_CONDITION_MASK_IDLE)
} uart_rx_condition_t;

/* uart.h:206-223 */
/*
 * @note This callback is invoked in an interrupt context and the buffer will
 *       be freed after the call.
 * @param error true if there was an error on the line for this buffer...
 *              Errors registered are parity, stop bits, data bits.
 */
typedef void (*uart_rx_callback_t)(const void *buffer, uint16_t length, bool error);

/* uart.h:306-308 */
errcode_t uapi_uart_init(uart_bus_t bus, const uart_pin_config_t *pins,
                         const uart_attr_t *attr, const uart_extra_attr_t *extra_attr,
                         uart_buffer_config_t *uart_buffer_config);

/* uart.h:323 */
errcode_t uapi_uart_deinit(uart_bus_t bus);

/* uart.h:420-421 */
errcode_t uapi_uart_register_rx_callback(uart_bus_t bus, uart_rx_condition_t condition,
                                         uint32_t size, uart_rx_callback_t callback);

/* uart.h:432 */
void uapi_uart_unregister_rx_callback(uart_bus_t bus);
```

文件：`device/soc/hisilicon/ws63v100/sdk/drivers/drivers/hal/uart/hal_uart.h`

- `uart_pin_config_t` 别名来自 `hal_uart_pin_config_t`（`hal_uart.h:48-57`），字段为 `tx_pin`、`rx_pin`、`cts_pin`、`rts_pin`；
- `uart_attr_t` 别名来自 `hal_uart_attr_t`（`hal_uart.h:261-272`），字段为 `uint32_t baud_rate`、`uint8_t data_bits`、`uint8_t stop_bits`、`uint8_t parity`、`uint8_t flow_ctrl`；
- 枚举：`UART_DATA_BIT_8`、`UART_STOP_BIT_1`、`UART_PARITY_NONE`、`UART_FLOW_CTRL_NONE`（`hal_uart.h:66-105, 246-252`）。

文件：`device/soc/hisilicon/ws63v100/sdk/drivers/chips/ws63/include/platform_core.h`

- `UART_BUS_0/1/2` 枚举（`platform_core.h:209-218`，UART2 = 2）；
- `S_MGPIO7 = 7`、`S_MGPIO8 = 8`（`platform_core.h:342-343`）；
- `PIN_NONE = 115`（`platform_core.h:439`）。

### 3.2 SDK 实现确认的约束

文件：`device/soc/hisilicon/ws63v100/sdk/drivers/drivers/driver/uart/uart.c`

- `uapi_uart_init()`（`uart.c:202-252`）：校验 bus/pins/attr；`uart_config_rx_state()` 要求 `uart_buffer_config`、`rx_buffer` 非空且 `rx_buffer_size > 0`，并**只保存传入的 RX buffer 指针**（`uart.c:688-701`），因此生产代码必须使用静态存储；初始化成功才置 `g_uart_inited[bus]=true` 并注册中断。
- `uapi_uart_register_rx_callback()`（`uart.c:312-346`）：校验 bus 和回调非空；保存回调/条件；在未禁用 size 优化时会把触发 `size` 截断到 RX FIFO 阈值；使能 RX/frame/parity/idle 中断；返回值来自最后一次 `hal_uart_ctrl` 调用。
- `uapi_uart_unregister_rx_callback()`（`uart.c:1194-1220`）：清空回调、关闭相关中断并清空 RX FIFO；本模块在注册前清理残留，在失败和 `deinit` 时也调用。
- RX 回调上下文：`uart_evt_callback()`（`uart.c:1087-1135`）进入 `uart_rx_isr`/`uart_idle_isr`/`uart_error_isr`，在中断上下文调用已注册回调；头文件说明回调 buffer 在回调返回后失效，所以本模块在回调内立即拷贝且只写固定环形缓冲。
- `uart_claim_pins()`（`uart.c:914-918`）忽略传入的 `pins` 值并调用 `uart_port_config_pinmux(bus)`；`uart_porting.c:149-153` 的 ASIC 分支实际将 GPIO6、GPIO7、GPIO8 配置为 `UART_2_MODE`。本模块按阶段 1 方案传入 `tx_pin=S_MGPIO8`、`rx_pin=S_MGPIO7`、`cts_pin/rts_pin=PIN_NONE`，并在报告中记录实际 pinmux 同时触及 GPIO6 的 SDK 事实。
- **未使用的阻塞 API**：`uapi_uart_read()`（`uart.c:659-684`）明确 `unused(timeout)` 并持锁在 `while (len > 0)` 中等待 RX FIFO；本模块不调用该函数，也不调用 `IoTUartRead`/`E53ST1ReadData`，因此不会因无 GPS 数据无限阻塞。

### 3.3 本步骤实际配置

| 项目 | 取值 |
|---|---|
| UART 总线 | `UART_BUS_2`（`GPS_UART_BUS=2`） |
| 波特率/格式 | 9600，8 数据位，1 停止位，无校验，无流控 |
| TX/RX 引脚参数 | `S_MGPIO8` / `S_MGPIO7`，`cts_pin/rts_pin=PIN_NONE` |
| SDK 硬件 RX buffer | 静态 `g_uart_hw_rx_buffer[512]` |
| 注册条件/大小 | `UART_RX_CONDITION_FULL_OR_SUFFICIENT_DATA_OR_IDLE`，`128`（SDK 可截断/回调积压块） |
| 回调 | `gps_uart_rx_isr(const void *buffer, uint16_t length, bool error)` |
| 初始化失败处理 | 非 OK 状态码 + `[GPS][ERROR]` 日志，不注册残留回调；注册失败时反注册并 `uapi_uart_deinit()` |

## 4. UART 接收缓冲区设计和满载处理策略

1. **静态硬件 RX buffer**：`g_uart_hw_rx_buffer[GPS_UART_HW_RX_BUFFER_SIZE]`，默认 512 字节，生命周期覆盖整个 UART 使用期，符合 SDK 只保存指针的实现。
2. **固定 SPSC 环形缓冲**：`g_uart_ring[GPS_UART_RING_BUFFER_SIZE]`，默认 1024 字节；`g_ring_head` 由 UART RX 中断（唯一生产者）推进，`g_ring_tail` 由 GPS 解析任务（唯一消费者）推进；使用 32 位单调计数差值判断满/空，保持单生产者单消费者无锁约束，不做动态分配。
3. **中断回调只做轻量操作**：
   - `rx_callbacks++`；
   - `error == true`：仅增加 `line_error_callbacks`/`line_error_dropped_bytes`，**丢弃整个错误块**，不写入环形缓冲（防止校验/帧/奇偶错误字节污染 NMEA 流）；
   - 正常块：计算当前空闲空间，最多拷贝 `min(length, free_bytes)` 字节；更新 head、enqueued/rx 计数；**不做 NMEA 解析、不打印、不 malloc、不加互斥锁、不进行网络/阻塞操作**。
4. **满载策略（明确的 drop-newest-tail）**：环形缓冲满时保留已排队数据，不覆盖旧字节；丢弃本次回调尾部放不下的字节，增加 `dropped_bytes` 与 `overflow_events`（至少丢 1 字节则事件 +1）。这样不会在中断中搬移/覆盖旧数据；解析器依靠 `$` 起始和换行重新同步，后续完整句子可恢复。该策略由测试 `13_ring_buffer_full` 验证（1024 字节容量，1200 字节输入，丢弃 176 字节，排空后可继续接收并解析完整 RMC）。
5. **非阻塞消费接口**：`gps_uart_read(buffer, max_len)` 仅拷贝当前已有字节并推进 tail，返回 `0` 表示当前没有数据；没有 `while(!available)`、延时或阻塞读取。`gps_uart_available()` 和 `gps_uart_get_stats()` 提供无阻塞观测。
6. **错误状态与日志**：`gps_uart_init()` 对 `uapi_uart_init`/`uapi_uart_register_rx_callback` 返回值逐一检查；失败时设置 `GPS_UART_ERR_INIT_FAILED`/`GPS_UART_ERR_CALLBACK_FAILED`，`gps_uart_get_status()` 可读取，且在任务上下文打印带总线号、返回码、名称的 `[GPS][ERROR]` 日志。`gps_uart_deinit()` 先反注册再反初始化，不触碰任何 GPIO。

## 5. NMEA 解析规则

实现于纯 C 模块 `gps_nmea.c/.h`，不依赖 SDK/RTOS/locale/动态内存：

1. **行组装**：
   - 只从 `$` 开始组句；句外垃圾字节忽略；句中出现新的 `$` 时丢弃前一个未结束句（`resync_drop++`）并从新 `$` 重新开始；
   - 忽略 CR（`\r`）；LF（`\n`）结束句子；空行忽略；
   - 句子内容最大长度 `GPS_NMEA_MAX_SENTENCE_LEN = 160` 字节（不含 CR/LF）；达到上限后若再来普通字节，设置 `discard_until_newline=true`、`overlong_drop++`，丢弃到下一个 LF 后自动恢复；
   - 结束的普通行写入 NUL 终止符后解析，解析器长度有界。
2. **校验和/包装**：
   - 要求长度至少 7、以 `$` 开头且倒数第 3 字节为 `*`，后两位为十六进制；格式不满足（缺失/截断 `*HH`、非十六进制）→ `BAD_FORMAT`，`bad_format++`；
   - 对 `$` 与 `*` 之间所有字节做 XOR，与两位十六进制比较；不相等 → `CHECKSUM_ERROR`，`checksum_fail++`，不进入 RMC 字段解析；
   - 校验和合法后切分字段；非 `GPRMC`/`GNRMC`（字段 0 为其他 talker/sentence）→ `ignored_sentences++`，不产生 RMC 事件。
3. **RMC 字段**：
   - 要求至少字段 0~7 存在（字段 0 为 `GPRMC`/`GNRMC`，字段 1 时间、2 状态、3 纬度、4 N/S、5 经度、6 E/W、7 速度）；不足 → `BAD_FIELD`；
   - 字段 2 必须严格为 `A` 或 `V`，否则 `BAD_FIELD`；
   - 字段 1（时间）和字段 9（日期，如存在且非空）仅做有界原始字符串保存到结果结构（分别最长 15/7 字符），超长则 `BAD_FIELD`；不使用它们作为超时时钟，不伪造 UTC epoch；
   - `A`：必须同时解析成功纬度/半球和经度/半球；通过格式/范围校验的坐标即为合法，**包括 `(0,0)`**（不单独按坐标值判无定位）；解析失败或越界 → `BAD_FIELD`；
   - `V`：允许坐标/半球四字段全部为空（合法无定位 RMC）；如果部分为空或任一非空字段格式/范围非法，则拒绝为 `BAD_FIELD`，**不会把损坏的 V 句转成合法 `NO_FIX` 事件**；若四字段非空且格式合法则接受为合法 V，但结果 `fix_valid=false`，不暴露坐标；
   - **有效性判定原则**：由 RMC 的 `A/V` 状态、校验和、坐标格式和范围共同决定，不把 `(0,0)` 当作“无定位”的替代判据。
4. **坐标解析（手动十进制，不使用 `atof`/`strtod`）**：
   - 纬度要求恰好 2 位度数字 + 2 位分数字（`ddmm`），经度恰好 3 位度数字 + 2 位分数字（`dddmm`），可选 `.` 后 1~12 位小数分；
   - 分值必须 `0 <= minutes < 60`；度必须为数字；字符/小数格式非法或超长 → 失败 → `BAD_FIELD`；
   - 半球仅接受单字符：纬度 `N`/`S`，经度 `E`/`W`；南纬/西经取负；
   - 转换：`decimal = degrees + (minutes + fractional_minutes)/60`；范围纬度 `[-90,90]`、经度 `[-180,180]`；使用 `double`；负零归一化；
   - 示例已测试：`3113.1234,N` ≈ `31.2187233333`，`11403.1234,E` ≈ `114.0520566667`；`3352.1234,S` ≈ `-33.8687233333`，`07039.1234,W` ≈ `-70.6520566667`；标准句 `$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A` 得 `48.1173, 11.5166666667`。
5. **统计字段（与状态机分离）**：`bytes_received`、`sentences_completed`、`rmc_valid`、`rmc_no_fix`、`checksum_fail`、`overlong_drop`、`bad_format`、`bad_field`、`ignored_sentences`、`resync_drop`，均由 `gps_nmea_get_stats()` 读取；解析器不在高频错误路径打印日志。

## 6. 定位状态机转换规则

实现于纯 C `gps_fix_state.c/.h`，调用方传入单调毫秒 `now_ms`，不读取 SDK 时间，不生成伪造 UTC 时间。

### 6.1 状态和进入条件

| 状态 | 进入条件 | `valid` / 当前坐标 | 历史坐标 |
|---|---|---|---|
| `UNAVAILABLE` | `gps_fix_init()` 初始；`gps_fix_set_available(false, now)`（UART/初始化不可用） | `valid=false`，当前经纬度清零 | 保留 `last_valid_*` 若曾经有效 |
| `SEARCHING` | UART/初始化 `set_available(true)` 且此前为 `UNAVAILABLE` | `valid=false`，当前清零 | 无或保留之前历史 |
| `NO_FIX` | 收到解析器确认的合法 RMC `V`；或 `FIXED` 超过 `GPS_FIX_TIMEOUT_MS` 没有新的合法 A | `valid=false`，当前清零 | 保留最后有效经纬度/时间/UTC 原始字段 |
| `FIXED` | 在非 `UNAVAILABLE` 状态收到合法 RMC `A` 且坐标通过范围校验（含合法的 `(0,0)`） | `valid=true`，保存当前经纬度 | 同时更新 `last_valid_*` 和接收时间 |

### 6.2 数据更新和超时

- `gps_fix_handle_rmc()` 只应使用解析器返回的 `GPS_NMEA_EVENT_RMC` 调用；校验/格式/字段/长度错误事件不会调用该函数，因此不会改变状态、不会覆盖最后有效坐标。
- 合法 A 的 `now_ms` 写入 `last_valid_uptime_ms`（本地单调接收时间），同时保存原始 RMC 时间/日期字符串；持续每秒 A 会刷新超时起点。
- 合法 V 立即置 `NO_FIX`，`last_rmc_uptime_ms=now_ms`，不修改 `last_valid_*`；即使进入无定位，也不会把旧坐标作为当前有效坐标（`valid=false`、当前经纬度为 0，历史字段仅供后续历史展示/数据库策略使用）。
- `gps_fix_tick(tracker, now_ms)`：仅当状态为 `FIXED` 且 `(int64_t)(now_ms - last_valid_uptime_ms) >= GPS_FIX_TIMEOUT_MS`（默认 5000ms，阶段 6 可调）时转为 `NO_FIX`，`timeout_count++`、当前坐标清零、历史保留；`SEARCHING`/`NO_FIX`/`UNAVAILABLE` 不因无数据或 tick 自行变更。
- `UNAVAILABLE` 状态忽略 RMC；恢复须由上层显式 `gps_fix_set_available(true, now)`（从 `UNAVAILABLE` 到 `SEARCHING`）。
- 状态机对 `fix_valid=true` 的入参再做一次范围防御校验（纬度 `[-90,90]`、经度 `[-180,180]`，不拒绝合法 `(0,0)`），越界输入直接忽略，防止客户端误传覆盖历史。
- 状态变化计数/最近状态变化时间、超时计数保存在快照中；解析错误计数不并入状态机，满足“解析错误计数与定位状态分开管理”。

### 6.3 阶段 1 超时歧义的保守处理说明

- 阶段 1 未唯一规定 `SEARCHING` 长时间无有效句是否应进入 `NO_FIX`，且曾列出校验失败可能影响 `FIXED` 的箭头。本步骤按用户要求记录并采用最保守规则：
  1. **损坏报文（校验/格式/字段/超长）永不触发状态转换**，不把损坏报文当明确无定位；
  2. `SEARCHING` 为冷启动搜索状态，无数据/无 `A` 句时保持 `SEARCHING`，不误报硬件故障或 `NO_FIX`；
  3. 已取得的 `FIXED` 才有时钟超时，超时进入 `NO_FIX`；
  4. `NO_FIX` 只由合法 V 或上述超时进入；恢复只由合法 A 进入 `FIXED`。
- 该实现没有改变阶段 1 的状态定义名称和语义；若后续人工审核认为 `SEARCHING` 超时应进入 `NO_FIX`，需先修订设计再改测试，不在本步骤擅自改变。

## 7. 错误报文与合法 RMC V 的区别

| 输入 | 解析结果/计数 | 是否调用状态机 | 状态/坐标影响 |
|---|---|---|---|
| 校验和正确的 `$GPRMC/$GNRMC ...,V,...` | `GPS_NMEA_EVENT_RMC`，`fix_valid=false`，`rmc_no_fix++` | 是 | 进入 `NO_FIX`，当前坐标清零，`last_valid_*` 历史保留，不改写最后有效坐标 |
| 校验和正确、状态 `A`、坐标格式/范围合法且为 `(0,0)` | `GPS_NMEA_EVENT_RMC`，`fix_valid=true`，`rmc_valid++` | 是 | 进入 `FIXED`，当前/最后有效坐标均为 `(0,0)`，`valid=true` |
| 校验和错误的任意 RMC（即使状态字段为 `V`） | `CHECKSUM_ERROR`，`checksum_fail++` | 否 | 状态不变；若之前 `FIXED` 仍为 `FIXED`，不会变成 `NO_FIX`；若 `SEARCHING` 仍为 `SEARCHING` |
| 缺少 `*HH`、截断、非十六进制校验 | `BAD_FORMAT`，`bad_format++` | 否 | 状态不变，最后有效坐标不变 |
| 超长行 | `OVERLONG`，`overlong_drop++` | 否 | 状态不变，丢弃到下一个 LF 后恢复 |
| 校验和正确但字段缺失/状态非 A/V/坐标格式错/越界/半缺失 | `BAD_FIELD`，`bad_field++` | 否 | 状态不变，最后有效坐标不变 |
| UART `error==true` 接收块 | UART `line_error_callbacks++`，块整体丢弃 | 否（字节不进解析器） | 状态不变，不能伪装为合法 NMEA |

**结论：** 损坏报文永远不会被当作合法 RMC `V`；校验和错误计数与 `rmc_no_fix`、状态机状态完全分离。测试 `4/5/16` 分别验证丢弃、不会直接改 `NO_FIX`、不覆盖最后有效坐标。

## 8. 测试用例、执行命令和真实测试结果

### 8.1 执行命令

在工程根目录 `E:\yuwans QT\SmartPetSystem` 执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\test_gps_stepA.ps1
```

脚本使用固定 `D:\Qt\Tools\mingw810_64\bin\gcc.exe`（MinGW g++ 8.1.0 工具链的 gcc），编译参数 `-std=c99 -Wall -Wextra -Werror`，将测试源码与假 SDK 一起编译为独立宿主机可执行文件，不连接真实 GPS、不访问 COM6、不烧录、不修改环境固件。

### 8.2 最终宿主机测试结果

**编译：`compile_exit=0`**（无警告，`-Werror` 通过）
**运行：`run_exit=0`，`RESULT PASS`，`checks=1304 failures=0`**

| # | 测试名称 | 实际结果 | 检查数 | 覆盖点 |
|---|---|---|---:|---|
| 1 | `normal_rmc_a_and_gnrmc` | PASS | 34 | 标准 `$GPRMC` A 句经纬度/UTC 时间/日期保存；`$GNRMC` 支持；合法 `(0,0)` A 报文进入 `FIXED` |
| 2 | `south_west_conversion` | PASS | 6 | 南纬/西经负号转换及状态保存 |
| 3 | `legal_rmc_v_no_fix` | PASS | 20 | 合法 V（空坐标及带坐标 V）进入 `no_fix`、保留历史、不暴露当前有效坐标 |
| 4 | `checksum_error_discarded` | PASS | 7 | 校验和错误事件、计数、不产生 RMC |
| 5 | `checksum_error_does_not_change_state` | PASS | 13 | 搜索/已定位状态下错误校验不改成 `no_fix`、不移动坐标 |
| 6 | `truncated_and_resync` | PASS | 8 | 截断行丢弃；新 `$` 重同步后正常解析 |
| 7 | `overlong_sentence` | PASS | 9 | 超过 160 字节行丢弃并恢复 |
| 8 | `missing_required_fields` | PASS | 7 | 字段不足、空状态字段拒绝 |
| 9 | `bad_coordinate_format` | PASS | 9 | 经度/纬度格式、半球字符错误拒绝 |
| 10 | `coordinate_out_of_range` | PASS | 7 | 纬度/经度越界拒绝 |
| 11 | `continuous_multiple_frames` | PASS | 9 | 一次输入多帧 RMC，最终状态/坐标取第二帧 |
| 12 | `split_across_uart_callbacks` | PASS | 21 | 一句 RMC 拆为 3 次 UART 回调，经假 SDK/环形缓冲/解析/状态机完整恢复 |
| 13 | `ring_buffer_full` | PASS | 1040 | 2 次共 1200 字节、1024 字节容量、丢弃 176 字节、排空后恢复解析 |
| 14 | `uart_no_data_nonblocking` | PASS | 6 | 10000 次无数据读取立即返回 0；搜索状态无数据保持 `searching` |
| 15 | `fix_timeout` | PASS | 30 | `FIXED` 超时边界（timeout-1 保持、=timeout 转 `no_fix`）、历史保留、恢复、不可用状态 |
| 16 | `invalid_packets_do_not_overwrite_last_valid` | PASS | 29 | 错误校验/超长/截断/越界/合法 V/错误 A 均不覆盖最后有效坐标 |
| 17 | `rmc_v_malformed_coordinates_rejected` | PASS | 4 | 校验和正确的 V 但坐标非法时拒绝，不能进入 `no_fix` |
| 18 | `uart_init_errors_and_params` | PASS | 35 | UART init/register 失败状态、日志路径、9600 8N1/GPIO7/8/512 buffer/回调条件参数核对 |
| 19 | `uart_error_callback_discards_block` | PASS | 10 | UART 回调 error=true 整块丢弃并计数 |

测试日志：`build/gps_stepA/gps_stepA_test.log`。日志中测试 18 的 `[GPS][ERROR]` 为故意注入失败路径产生的预期错误日志，不是失败测试。

### 8.3 诚实状态区分（PASS / FAIL / BLOCKED / NOT RUN）

| 验证项 | 状态 | 说明 |
|---|---|---|
| 宿主机 NMEA/状态机/环形缓冲假 SDK 测试（19 组） | **PASS** | 实际执行，1304 项检查全部通过 |
| 目标侧真实 WS63 SDK 头文件编译（3 个对象） | **PASS** | VM 临时目录实际调用 `riscv32-linux-musl-gcc`，3 个对象均退出码 0；不涉及烧录/硬件 |
| 完整 GPS 固件链接/启动流程 | **NOT RUN** | 属步骤 B 范围，本步骤未创建 `BUILD.gn`/启动入口，未链接整机固件 |
| 真实 BearPi UART2 RX 中断回调、L80-R 实际 NMEA、COM6/GPIO7/8 实物验证 | **BLOCKED** | 本步骤禁止连接/操作硬件和 COM6、禁止烧录；SDK 回调运行时行为只有阶段 6/B 实物验证后才能判定 |
| 实机定位超时参数调参/首次定位时间 | **BLOCKED** | 需真实 L80-R 和室外/室内实测，本步骤未执行 |
| 本步骤是否存在 FAIL | 无 | 首次宿主机执行发现行结束清零顺序 bug（见第 10 节），修复后最终无 FAIL |

未执行项均未写成 PASS。

## 9. 构建结果

### 9.1 宿主机构建（实际执行，PASS）

- 工具链：`D:\Qt\Tools\mingw810_64\bin\gcc.exe`（MinGW-W64 8.1.0）
- 参数：`-std=c99 -Wall -Wextra -Werror`
- 编译命令由 `scripts/test_gps_stepA.ps1` 生成，包含：
  - `drivers/gps_uart.c`
  - `drivers/gps_nmea.c`
  - `drivers/gps_fix_state.c`
  - `tests/fake_sdk/fake_uart.c`
  - `tests/test_gps_stepA.c`
  - include 路径：`include`、`drivers`、`tests/fake_sdk`
- 结果：`compile_exit=0`、`run_exit=0`；输出 `build/gps_stepA/test_gps_stepA.exe`；测试日志 `build/gps_stepA/gps_stepA_test.log`。

### 9.2 目标侧 WS63 SDK 编译验证（实际执行，PASS）

在 VM `/tmp/gps_step_a_check` 临时目录（执行后已清理）复制本步骤 `drivers/` 与 `include/`，使用 VM 现有 SDK 构建参数：

- 编译器：`/home/bearpi/bearpi-hm_nano_2/device/soc/hisilicon/ws63v100/sdk/tools/bin/compiler/riscv/cc_riscv32_musl_100/cc_riscv32_musl_fp/bin/riscv32-linux-musl-gcc`
- 版本：`riscv32-linux-musl-gcc (build ver102.010 2024-04-2) 7.3.0`
- 标志来源：`/home/bearpi/bearpi-hm_nano_2/device/soc/hisilicon/ws63v100/sdk/output/ws63/acore/ws63-liteos-app/hal/uart/CMakeFiles/hal_uart.dir/flags.make` 的 `C_FLAGS`、`C_DEFINES`、`C_INCLUDES`（包含 `-DBOARD_ASIC -DPRE_ASIC`、`-Werror` 等），额外添加 `-Iinclude -Idrivers`
- 执行结果：
  - `gps_uart.c` → `gps_uart.o`（39,868 字节），退出码 0；
  - `gps_nmea.c` → `gps_nmea.o`（46,464 字节），退出码 0；
  - `gps_fix_state.c` → `gps_fix_state.o`（25,168 字节），退出码 0；
  - 脚本输出 `TARGET_COMPILE_OK`，脚本退出码 0。
- 未修改 VM 上的 SDK 源文件/构建配置；仅编译对象文件，未链接/生成固件包、未烧录。未运行完整 `firmware/SmartPet/` 构建（该目录未修改，非本步骤目标）。

## 10. 尚未解决的问题

1. **实物 UART 回调与 L80-R 行为仍未验证**：真实 L80-R 实际输出 talker/语句集合、室内无定位原始输出、RX 回调条件/积压大小、GPIO7/8 物理连通性、供电/天线、首次定位时间均依赖阶段 6 实物验证（`BLOCKED-GPS-01/02/04/05`）。
2. **定位超时默认值待实测调参**：当前默认 `GPS_FIX_TIMEOUT_MS=5000`，在阶段 1 给出的 3~5 秒示例范围内；需阶段 6 按 L80-R 输出频率、冷启动/遮挡场景确认是否改为 3000ms 或其他值。
3. **超时状态歧义已保守实现但未获人工最终确认**：`SEARCHING` 无数据保持 `SEARCHING`，`FIXED` 超时才转 `NO_FIX`；这是记录冲突后的保守选择，若审核要求不同语义，需先修订阶段 1 设计再改代码/测试。
4. **RMC 时间/日期仅原始保存**：字段 1/9 只做有界原始字符串保存，不校验完整 UTC 日历语义、不作为超时时钟；后续步骤 B/C/D 需要明确协议时间字段规则（避免设备时钟未同步时伪造准确时间）。
5. **环形缓冲满载采用丢弃尾部策略**：极端阻塞时尾部字节丢弃并计数，解析器依赖 `$`/LF 重同步；测试覆盖恢复，但真实任务调度下长期满载行为需步骤 B/6 实测。
6. **首次宿主机执行发现并修复的缺陷**：`gps_nmea_feed_byte()` 最初在调用行解析前清零 `parser->length`，导致所有句子被判 `bad_format`；已修复为解析后再清长度，最终 19 组测试通过。该项留作实现记录，不遗留为当前缺陷。
7. **未验证完整 GPS 固件和网络**：本步骤没有独立固件任务、没有 TCP/Qt/数据库/地图，无法进行端到端验证，属于边界而不是失败。
8. **评审修正已完成**：原先单独拒绝 `(0,0)` 的判断已从解析器与状态机防御校验中移除；合法 RMC A 的 `(0,0)` 现在进入 `FIXED`，合法 RMC V 仍进入 `NO_FIX` 且不暴露坐标；对应测试已新增并通过，未做其他重构。

## 11. 未完成项目及原因

| 未完成项目 | 原因/边界 |
|---|---|
| 完整 GPS 独立固件启动入口、`BUILD.gn`、GPIO10/13 初始化、GPS 任务创建、RTOS tick 接入 | 用户明确要求只做步骤 A，禁止实现完整启动流程（步骤 B） |
| L80-R 实物串口读取、COM6 操作、烧录、真实 UART2 中断与 GPIO7/8 实测 | 用户禁止烧录/连接操作真实硬件/操作 COM6；需阶段 6 授权 |
| GPS TCP 协议/网络上报、GPS 模拟器 | 禁止在步骤 A 实现（步骤 B/C/G） |
| Qt 客户端、SQLite 数据库、WebView2/Leaflet/地图页面 | 禁止修改，未触碰 |
| 环境监测固件及 E53_IA1 逻辑的任何修改 | 禁止修改；本步骤未修改 `firmware/SmartPet/` |
| 原 E53-ST1 驱动复用 | 因阻塞读取和 GPIO11 PWM 冲突，按阶段 0/1 审计及本次要求明确不沿用原读取/初始化 API |
| 完整目标固件链接/镜像构建 | 步骤 A 不创建固件构建入口；仅完成模块级真实 SDK 头文件对象编译验证，整机链接留步骤 B |

## 12. Git 状态（确认没有提交或推送）

执行完成后的实际状态（工程根目录 `E:\yuwans QT\SmartPetSystem`）：

- 分支：`main`
- HEAD：`c958186d90b5974eeca4a78cee9937d06c7a78ba`（`c958186 docs: add README, stage-one report, verification evidence and scripts`，与本步骤开始前一致）
- 本步骤实现在本地工程仓库**没有执行** `git commit`、`git push`、`git reset`、`git checkout`、`git clean` 等操作，也没有暂存任何文件；报告按用户要求通过临时克隆单独提交并上传 GitHub，不改变本地工作区 Git 状态/HEAD。
- 原有工作区状态保持不变：
  - 原有 13 项已跟踪修改/删除仍为：`.gitignore`、`README.md`（用户主动删除，未恢复）、`device_simulator/config/simulator.example.json`、`device_simulator/src/main.cpp`、`qt_client/src/app/app_context.h`、`qt_client/src/main.cpp`、`qt_client/src/services/device_service.cpp`、`qt_client/src/services/feeding_service.cpp`、`qt_client/src/services/feeding_service.h`、`qt_client/src/ui/feeding_page.cpp`、`qt_client/src/ui/main_window.cpp`、`scripts/run_client.ps1`、`scripts/run_simulator.ps1`；
  - 原有未跟踪项仍包括 `docs/protocol.md`、`docs/reports/`、`firmware/SmartPet/`、`scripts/sync_bearpi_firmware.ps1`、`scripts/test_smartpet_business.ps1`、`scripts/test_smartpet_protocol.ps1` 等；
  - 本步骤仅新增未跟踪文件：`firmware/SmartPetGps/...`、`scripts/test_gps_stepA.ps1`、`docs/reports/gps-stage2-stepA-review.md`。未修改任何原有已跟踪或未跟踪源码文件。
- `git diff --name-only` 中无 `firmware/SmartPet/`、`docs/reports/gps-stage0-source-audit.md`、`docs/reports/gps-stage1-implementation-plan.md` 的修改。

## 13. 对原 SmartPet 环境监测固件的影响说明

1. **零源码改动**：本步骤没有修改 `firmware/SmartPet/` 中任何文件（`BUILD.gn`、`src/`、`drivers/`、`services/`、`network/`、`include/`、`tests/` 均未改），没有把新模块加入环境固件 `BUILD.gn` 或任何环境任务，因此当前环境固件的编译、烧录内容、运行行为与之前完全一致。
2. **零硬件资源接触**：新增代码只实现 GPS 板将来使用的 UART2 模块封装，未调用 `E53ST1Init()`，未初始化 GPIO11 PWM 蜂鸣器，未操作 I2C1、GPIO15/16、GPIO9 灯、GPIO11 电机、GPIO3 按键，也没有初始化环境固件的任何外设。
3. **未引入冲突 API**：新 `gps_uart.c` 不调用 `E53ST1ReadData()`/`IoTUartRead()`/`uapi_uart_read()`，避免 500 字节阻塞读取进入环境任务链；仅在有独立 GPS 固件的将来步骤 B 中使用 `gps_uart_init()`。
4. **原有已验收功能保护**：E53_IA1、SHT30、BH1750、灯光、电机、按键、AUTO/MANUAL、Wi-Fi/TCP 和旧 `smartpet/1.0` 协议均未改动；本步骤未触碰 Qt、数据库、模拟器、地图与协议文件。
5. **后续接入边界**：步骤 B 若创建独立 GPS 固件，必须单独增加 GPS `BUILD.gn`/启动流程，只链接 GPS 模块所需代码；不得把 GPS 模块直接插入 `firmware/SmartPet/` 环境任务或调用会占用 GPIO11 的 `E53ST1Init()`。本步骤未进行该接入，等待人工审核/授权。
