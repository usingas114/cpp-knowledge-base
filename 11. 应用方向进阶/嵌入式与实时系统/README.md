> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 嵌入式与实时系统

## 一、定位与解决的问题

嵌入式与实时系统指运行在微控制器（MCU）或专用硬件上的软件：软件与物理世界直接交互，通过传感器读入、通过执行器输出，通常还要在确定的截止时间内完成响应。它与桌面/服务器开发的根本区别是**约束**：RAM 可能只有几十 KB、主频几十 MHz、没有操作系统或只有一个几 KB 的 RTOS、功耗以毫安甚至微安计。代码不能假设「内存不够就加内存条」，也不能假设「偶尔慢一点没关系」。

C++ 在嵌入式的角色是**零开销抽象语言**：模板与 `constexpr` 让编译期算好查表与常量，RAII 让驱动句柄与锁的释放不依赖手工配对，强类型枚举与 `const` 把寄存器位域、单位、状态机写得更难出错。但代价要算清——异常与 RTTI 需要额外代码与栈空间，动态内存会带来碎片，因此工程上常以 `-fno-exceptions -fno-rtti`、静态分配、编译期多态（模板/CRTP）来换取可预测性。

前置知识包括：C 语言与指针、内存布局（栈/堆/.bss/.data）、中断与寄存器概念、位运算。此外要会读芯片参考手册与数据手册，因为「API 报错」的答案往往在寄存器定义和时序图里。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| MCU 微控制器 | 集成 CPU、Flash、RAM、外设的片上系统 | RAM 与 Flash 容量是硬上限，`size` 命令要随时能看懂 |
| 裸机 bare-metal | 无操作系统，`main` 里一个大循环 + 中断 | 调度靠状态机与事件标志，不能阻塞等待 |
| RTOS | 提供任务、调度、同步的实时内核 | FreeRTOS、Zephyr、RT-Thread 都提供可抢占的优先级调度 |
| 任务 task / 线程 | RTOS 中的执行单元，按优先级抢占 | 任务栈大小按最坏调用链估算，不能按经验随手给 |
| 中断 ISR | 硬件事件触发的异步处理函数 | 越短越好：清标志、置事件、返回，耗时工作交主循环 |
| 临界区 critical section | 关中断或加锁保护共享数据 | 关中断时间直接变成系统抖动，必须测最坏值 |
| 优先级反转 | 高优先级任务被低优先级任务持有的锁阻塞 | 优先级继承或天花板协议可缓解，否则可能违反时限 |
| 抖动 jitter | 实际响应时间与理想周期之间的偏差 | 实时性看最坏值（worst case），不看平均值 |
| WCET | 最坏执行时间（worst-case execution time） | 需要结合编译器优化、缓存与分支分析，而非简单计时 |
| HAL / 寄存器 | 硬件抽象层屏蔽芯片差异 | HAL 方便移植，但可能带来额外开销；关键路径可绕开直写寄存器 |
| UART / SPI / I2C | 三种最常用的板级通信总线 | 速率、线数、主从、可靠性各不相同，选型先看时序预算 |
| CAN / CAN FD | 差分、仲裁、抗干扰的现场总线 | 汽车与工业首选；消息 ID 即优先级，冲突不破坏数据 |
| 看门狗 watchdog | 超时未喂狗则强制复位 | 喂狗要放在「系统确实健康」的路径上，否则会掩盖卡死 |
| 静态分配 / 内存池 | 启动时预留固定内存，运行期不再申请 | 杜绝堆碎片与分配失败，代价是容量事先算死 |
| 交叉编译 | 在主机上生成目标架构的代码 | 工具链三元组、链接脚本、启动文件缺一不可 |

## 三、语法速查

```cpp
// 1. 中断服务例程：名字与启动文件里的向量表一致，extern "C" 防名字修饰
extern "C" void USART2_IRQHandler(void) {
    if (USART2->SR & USART_SR_RXNE) {
        g_rxByte = USART2->DR;                         // 读 DR 顺带清标志
        g_rxReady.store(true, std::memory_order_release);
    }
}
std::atomic<bool> g_rxReady{false};                    // 中断与任务共享：用原子量

// 2. FreeRTOS：创建任务、队列、静态分配版本（不调用 pvPortMalloc）
xTaskCreateStatic(controlTask, "ctrl", 256, nullptr, 3, s_stack, &s_taskBuf);
xQueueCreateStatic(8, sizeof(Msg), s_queueStorage, &s_queueBuf);
xQueueSendFromISR(queue, &msg, &higherWoken);          // ISR 中用 FromISR 版本

// 3. 静态分配 + placement new：在预分配缓冲区上构造对象
alignas(T) unsigned char storage[sizeof(T)];
T* p = new (storage) T(args);                          // 不分配堆内存
p->~T();                                               // 需要显式析构

// 4. 临界区：越短越好，嵌套计数由 RTOS 维护
taskENTER_CRITICAL(); ++g_counter; taskEXIT_CRITICAL();

// 5. 编译期查表代替浮点运算
constexpr auto kTable = [] {
    std::array<std::uint16_t, 256> t{};
    for (int i = 0; i < 256; ++i) t[i] = static_cast<std::uint16_t>(i * 256 / 100);
    return t;
}();
```

```bash
#交叉编译（Cortex-M4 示例）：关闭异常/RTTI，按段回收无用代码
arm-none-eabi-g++ -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard \
  -O2 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -T link.ld main.cpp -o app.elf
arm-none-eabi-size app.elf            # text/data 占 Flash，bss 占 RAM（启动清零）
arm-none-eabi-objdump -d app.elf      # 反汇编，核对关键函数指令数
openocd -f interface/stlink.cfg -f target/stm32f4x.cfg   # 另一终端用 gdb 连接 3333 端口
arm-none-eabi-gdb app.elf -ex "target remote :3333"      # 通过 JTAG/SWD 调试
```

## 四、代码示例

### 示例 1：静态容器替代 `std::vector`（完整可编译）

```cpp
#include <cstddef>
#include <new>

template <typename T, std::size_t N>
class StaticVector {
public:
    bool push_back(const T& v) {
        if (size_ >= N) return false;              // 容量满：显式失败，绝不扩容
        new (slot(size_)) T(v);
        ++size_;
        return true;
    }
    T& operator[](std::size_t i) { return *std::launder(slot(i)); }
    std::size_t size() const noexcept { return size_; }
private:
    T* slot(std::size_t i) { return reinterpret_cast<T*>(&buf_[i * sizeof(T)]); }
    alignas(T) unsigned char buf_[N * sizeof(T)]{};
    std::size_t size_ = 0;
};
```

**要点**：`std::vector` 的扩容依赖堆分配，在碎片化的长时间运行设备上可能突然失败。`StaticVector` 把内存放在对象内部（静态区或栈上），容量编译期确定，`push_back` 返回 `false` 表示已满，调用方必须处理。配合 `alignas` 与 placement new，内存对齐与生命周期都由代码显式负责。

### 示例 2：FreeRTOS 静态任务与队列（示意，需 FreeRTOS 环境）

```cpp
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

static QueueHandle_t s_queue;
static StaticTask_t  s_taskBuf;                    // 静态控制块，不用堆
static StackType_t   s_stack[256];
static StaticQueue_t s_queueBuf;
static std::uint8_t  s_queueStorage[8 * sizeof(SensorMsg)];

extern "C" void controlTask(void*) {
    SensorMsg msg;
    for (;;) {
        if (xQueueReceive(s_queue, &msg, portMAX_DELAY) == pdTRUE) {
            /* 控制律：读传感器 → 计算 → 写执行器，全程不阻塞 */
        }
    }
}

void startSystem() {
    s_queue = xQueueCreateStatic(8, sizeof(SensorMsg), s_queueStorage, &s_queueBuf);
    xTaskCreateStatic(controlTask, "ctrl", 256, nullptr, 3, s_stack, &s_taskBuf);
    vTaskStartScheduler();                         // 正常情况不再返回
}
```

**要点**：`xQueueCreateStatic`/`xTaskCreateStatic` 的所有内存都由调用者提供，链接期就能确定 RAM 占用，也不存在启动后分配失败。队列长度与栈大小要按消息最坏突发量和调用链深度计算；`portMAX_DELAY` 只在确定不会被饿死的任务里用。

### 示例 3：ISR 只置事件，主循环做重活（示意，非完整可编译）

```cpp
#include <atomic>
#include <cstdint>

std::atomic<std::uint32_t> g_ticks{0};             // 中断写、任务读

extern "C" void TIM2_IRQHandler(void) {            // 名字与向量表严格一致
    TIM2->SR = ~TIM_SR_UIF;                        // 先清标志，否则反复进入
    g_ticks.fetch_add(1, std::memory_order_relaxed);// wait-free，几十个周期
}

void appMain() {
    std::uint32_t seen = g_ticks.load(std::memory_order_relaxed);
    for (;;) {
        std::uint32_t now = g_ticks.load(std::memory_order_relaxed);
        if (now != seen) {                         // 事件到达，做真正的处理
            seen = now;
            /* handleTick(); 非阻塞、耗时可控 */
        }
    }
}
```

**要点**：ISR 的耗时直接挤压其他中断与任务的响应时间，所以只做「清标志 + 记录事件」。共享数据用 `std::atomic`（单字节/字长的读写在多数 MCU 上是原子的，但仍需内存序约束），不要用裸 `volatile` 当同步原语——它只阻止编译器优化，不提供原子性与内存序。

### 示例 4：控制周期与抖动测量（完整可编译，host 演示）

```cpp
#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    using clock = std::chrono::steady_clock;
    constexpr auto period = std::chrono::milliseconds(10);   // 100 Hz 控制周期
    auto next = clock::now();
    double worst = 0.0;
    for (int i = 0; i < 500; ++i) {
        next += period;                                      // 按绝对时间规划，误差不累积
        std::this_thread::sleep_until(next);
        double late = std::chrono::duration<double, std::milli>(
                          clock::now() - next).count();
        if (late > worst) worst = late;                       // 真正关心的是最坏值
    }
    std::printf("最坏抖动 = %.3f ms\n", worst);
}
```

**要点**：用 `sleep_for(period)` 会让误差逐周期累积，`sleep_until(绝对时刻)` 才能保持长期频率准确。实时系统评估的是最坏抖动与截止时间是否满足，而非平均耗时；在桌面 OS 上跑这段代码会看到毫秒级抖动，换到 RTOS 上同样逻辑抖动可降到几十微秒。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 在中断里 `printf`/`malloc`/浮点运算 | 不可重入、耗时不可控，可能死锁 | ISR 只清标志、置事件；格式化与计算放主循环 |
| 用 `volatile` 当同步原语 | 只禁止优化，不保证原子性与内存序 | 共享数据用 `std::atomic` 或 RTOS 原语 |
| 关中断区间过长 | 直接增大所有中断延迟与抖动 | 临界区只保护几条指令，避免在内部调函数 |
| 优先级反转 | 低优先级任务持锁，高优先级被间接阻塞 | 使用优先级继承/天花板协议的互斥量，缩短持锁时间 |
| 运行期频繁 `new`/`delete` | 堆碎片导致后期分配失败，且耗时不定 | 静态分配、内存池、`std::array`/自研固定容量容器 |
| 看门狗在主循环里无条件喂 | 掩盖了某任务已死锁的事实 | 各任务上报心跳，全部健康才喂狗 |
| 任务栈按经验给 | 中断嵌套 + 浮点 + 局部数组会超出栈 | 用栈水位统计（high water mark）实测并留余量 |
| 结构体直接映射寄存器/协议 | 编译器填充与对齐破坏内存布局 | 用 `#pragma pack`/`alignas` 与固定宽度整数，加 `static_assert` 校验大小 |
| 依赖主机 `int`/`long` 宽度 | 目标平台宽度不同，溢出行为改变 | 一律用 `<cstdint>` 的 `int32_t`/`uint16_t` 等固定宽度类型 |

## 六、与其他主题的关系

- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——静态分配、placement new、RAII 是嵌入式内存策略的核心。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——原子操作、内存序与锁的语义，直接决定 ISR 与任务之间的正确性。
- **前置**：[编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——交叉编译工具链、链接脚本、`-fno-exceptions` 等开关。
- **前置**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——Cache、分支预测与 WCET 分析是实时性评估的基础。
- **同章**：[系统编程与 Linux API](../系统编程与%20Linux%20API/README.md)——RTOS 与 Linux 在任务、信号、I/O 模型上可相互对照。
- **延伸**：[现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——`constexpr`、`std::array`、编译期多态在无堆无异常环境下更有价值。

## 七、自测与面试追问

1. 裸机程序与 RTOS 程序在任务组织和时间确定性上有什么本质差异？
2. 中断服务例程为什么必须尽量短？哪些操作绝对不能在 ISR 里做？
3. 优先级反转是怎么发生的？优先级继承与优先级天花板分别如何解决？
4. 实时系统中「抖动」和「平均延迟」哪个更重要？如何测量最坏响应时间？
5. 为什么嵌入式项目常关闭异常与 RTTI？关闭后如何做错误处理？
6. `volatile`、`std::atomic`、内存屏障三者解决的是不是同一类问题？举例说明。

## 八、入门路线与练手项目

### 学习路径

1. **打通工具链**：用 `arm-none-eabi-gcc` + OpenOCD 让一块开发板跑起 LED 闪烁，理解启动文件、链接脚本与向量表。
2. **玩外设**：按手册操作 GPIO、定时器与 UART，自己实现轮询版与中断版串口收发，对比两者的 CPU 占用。
3. **上 RTOS**：用 FreeRTOS/Zephyr 实现多任务 + 队列 + 信号量，体会优先级调度与临界区。
4. **做实时分析**：用逻辑分析仪/示波器量中断响应与任务周期，记录最坏抖动。
5. **补可靠性**：加入看门狗、掉电检测、参数存储（Flash 磨损均衡）与故障日志。
6. **读源码**：选一个成熟 RTOS 的调度器与 HAL 层通读，理解可移植抽象如何设计。

### 必读 / 必会

- 芯片参考手册（Reference Manual）与数据手册（Datasheet）——寄存器和时序的权威来源。
- 《ARM Cortex-M 权威指南》——异常模型、NVIC、栈与启动流程。
- FreeRTOS 官方文档与其内核源码——调度、同步、内存管理实现。
- MISRA C++ / 汽车电子编码规范——安全相关项目的工程约束。
- `size`、`objdump`、`map` 文件、OpenOCD/GDB——没有这些工具就无法定位内存与启动问题。

### 练手项目

1. **裸机数据采集器（易）**：定时器中断采样 ADC，通过 UART 按帧输出。验收标准：不丢采样点（用序号校验）；ISR 内无阻塞调用；`size` 显示 RAM 占用小于芯片容量 50%；连续运行 24 小时无复位。
2. **RTOS 多任务温控器（中）**：采样任务 + 控制任务 + 通信任务，队列传递数据，看门狗监护。验收标准：控制周期抖动小于 ±1 ms；故意让采样任务卡死后系统能复位恢复；参数掉电保存且写入次数受限。
3. **CAN 总线节点（难）**：实现周期性报文发送、事件报文接收与故障诊断，支持在线升级（bootloader）。验收标准：总线负载 70% 时仍不丢关键报文；CRC/超时错误能记录并上报；升级中断后能回滚到旧固件；用 CAN 分析仪验证时序符合规范。
