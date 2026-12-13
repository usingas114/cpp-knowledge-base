> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 调试工具：gdb、lldb

## 一、定位与解决的问题

`printf` 调试的极限是「把能想到的值都打出来」；调试器真正的价值在于**不改代码就冻结程序、查看任意变量、回溯调用栈、事后分析崩溃现场**。定位一次崩溃只要三步：程序在哪儿崩的（调用栈）、当时数据是什么（变量、内存、寄存器）、怎么走到这里的（切帧与动态观察）。这三步用调试器是几条命令，靠打印就要反复改代码、重编译、猜。

调试器能「看见」源码，依赖编译器写入的**调试信息**：`-g` 生成 DWARF（Linux/macOS）或 PDB（MSVC），把机器地址映射回源文件、行号、变量名与类型；没有 `-g` 的二进制对调试器只是黑盒。优化又是另一个维度：`-O2/-O3` 会把变量放进寄存器甚至彻底消除、重排语句、内联函数，导致断点乱跳、变量显示 optimized out。所以调试构建的标准组合是 `-g -O0`（或 `-Og`）。

gdb 是 Linux 的标准调试器，lldb 是 LLVM 的工具、macOS 的默认选择，两者**命令不同但模型一致**：启动/attach → 下断点 → 运行单步 → 查看变量与内存 → 看调用栈。学会一个，另一个查对照表即可。调试器还承担两个工程职责：分析 **core dump**（线上崩溃的事后现场）和排查**多线程死锁**（谁卡在哪个锁上）。本篇示例均可在 Linux 上直接复现，Windows 下用 Visual Studio/WinDbg 获得等价能力。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `-g` | 生成调试信息（DWARF/PDB） | 与优化级别独立；发布包可 `strip` 后单独保留符号文件 |
| `-O0` / `-Og` | 关闭优化 / 面向调试的轻度优化 | 调试默认 `-O0`；`-Og` 兼顾可读与速度 |
| 调试信息格式 | DWARF（Linux/macOS）、PDB（MSVC）、dSYM（macOS） | 必须与二进制同一次构建，否则断点错行 |
| 启动与 attach | `gdb ./app`、`gdb -p PID` | attach 需 ptrace 权限（容器加 `SYS_PTRACE`） |
| 断点 | 文件:行、函数名、地址、正则（`rbreak`） | 模板/重载要写全签名，可先 tab 补全 |
| 条件断点与监视点 | `condition` 加条件；`watch` 在写时停 | 监视点依赖内存地址，`-O0` 下最可靠 |
| 单步 | `step` 进入、`next` 越过、`finish` 返回、`until` 跳出循环 | 与调用栈层级一一对应 |
| 调用栈 | `backtrace`、`frame N`、`up`/`down` | 崩溃现场的第一手证据 |
| 变量与内存 | `print`、`ptype`、`info locals`、`x/16xb` | 调试器看到的是真实内存而非推测 |
| core dump | `ulimit -c unlimited` + `/proc/sys/kernel/core_pattern` | `gdb ./app core` 事后复盘；容器用 `coredumpctl` |
| 多线程 | `info threads`、`thread N`、`thread apply all bt` | 死锁排查的标准动作 |
| lldb 对应 | `b`/`run`/`n`/`s`/`bt`/`frame select`/`p`/`memory read` | 命令名不同，调试模型一致 |

## 三、语法速查

```bash
# ---------- 准备：带调试信息、关优化 ----------
g++ -g -O0 -std=c++17 app.cpp -o app          # 标准调试构建
g++ -g3 -Og -std=c++17 app.cpp -o app         # -g3 含宏信息；-Og 调试友好优化

# ---------- 启动与 attach ----------
gdb ./app                                     # 加载程序
gdb ./app core                                # 分析 core dump
gdb -p 12345                                  # attach 到运行中的进程
```

```gdb
run / r                     # 运行；r --input data.txt 可带参数
start                       # 停在 main 第一行
break app.cpp:42            # 文件:行断点
break ns::Class::method     # 函数断点（模板需写实例化形式）
rbreak ^parse_              # 正则批量下断点
condition 2 i == 100        # 给 2 号断点加条件
next / n                    # 单步，不进入函数
step / s                    # 单步，进入函数
finish                      # 执行到当前函数返回
until 55                    # 运行到第 55 行（跳出循环神器）
continue / c                # 继续
print x / p x               # 打印变量；p *ptr、p arr[0]@5 亦可
ptype x                     # 查看类型定义
info locals / info args     # 当前帧全部局部变量 / 形参
x/16xb &buf                 # 以十六进制字节查看 buf 起 16 字节
display x                   # 每次停下自动打印
backtrace / bt              # 调用栈；bt full 带局部变量
frame 2 / f 2               # 切到第 2 帧；up/down 在帧间移动
watch g_counter             # 写监视点
info threads                # 线程列表
thread apply all bt         # 所有线程打印调用栈（死锁排查）
catch throw                 # 捕获异常抛出点
```

```bash
# ---------- lldb 对照（macOS 默认 / LLVM 工具链） ----------
(lldb) run / next / step / finish / continue
(lldb) breakpoint set --file app.cpp --line 42     # 或 --name ns::Class::method
(lldb) frame variable                              # ≈ info locals
(lldb) expression x                                # ≈ print x
(lldb) thread backtrace                            # ≈ bt
(lldb) frame select 2                              # ≈ frame 2
(lldb) thread list / thread select 3               # ≈ info threads / thread 3
(lldb) memory read --size 1 --format x --count 16 &buf   # ≈ x/16xb &buf
(lldb) process attach --pid 12345                  # ≈ gdb -p 12345
(lldb) target create --core core ./app             # ≈ gdb ./app core
```

## 四、代码示例

### 示例 1：断点 + 条件断点 + 单步定位逻辑错误

```cpp
// debug_demo.cpp —— 期望输出 9，实际输出 -6
#include <iostream>
#include <vector>

int sum_positive(const std::vector<int>& v) {
    int s = 0;
    for (int x : v) {
        if (x < 0) s += x;          // bug：条件写反，累加的是负数
    }
    return s;
}
int main() {
    std::vector<int> data{1, -2, 3, -4, 5};
    std::cout << "total = " << sum_positive(data) << '\n';
}
```

```gdb
$ g++ -g -O0 -std=c++17 debug_demo.cpp -o debug_demo && gdb -q ./debug_demo
(gdb) break debug_demo.cpp:8      # 断在累加语句那一行
Breakpoint 1 at 0x1247: file debug_demo.cpp, line 8.
(gdb) run
(gdb) display s                  # 每次停下自动打印 s
(gdb) print x                    # 第一轮 x = 1，正值却被累加 → 条件写反
(gdb) condition 1 x < 0          # 只在真正进入累加分支时停
(gdb) continue
Breakpoint 1, sum_positive (v=...) at debug_demo.cpp:8
(gdb) p x                        # x = -2，确认命中的是累加分支
(gdb) finish                     # 直接跑完函数看返回值
```

**要点**：`display` 让「每步都看」自动化，`condition` 把大海捞针变成一次命中。多数 bug 不是崩溃而是「值不符合预期」，这类问题全靠变量观察。

### 示例 2：监视点回答「谁改了这个变量」

```cpp
// watch_demo.cpp
#include <cstdio>
int g_counter = 0;
void on_event(int kind) { if (kind == 3) g_counter = 42; }   // 隐藏的写入点
int main() {
    for (int i = 0; i < 5; ++i) { g_counter += i; on_event(i); }
    std::printf("counter = %d\n", g_counter);
}
```

```gdb
$ g++ -g -O0 watch_demo.cpp -o watch_demo && gdb -q ./watch_demo
(gdb) break main
(gdb) run
(gdb) watch g_counter            # 变量被写时暂停
Hardware watchpoint 2: g_counter
(gdb) continue
Old value = 3
New value = 42
on_event (kind=3) at watch_demo.cpp:4
4       if (kind == 3) g_counter = 42;
(gdb) bt
#0  on_event (kind=3) at watch_demo.cpp:4
#1  main () at watch_demo.cpp:8
```

**要点**：`watch` 只对「写入」触发，是追查全局状态被谁篡改的最快手段；优化构建下变量可能被寄存器化，监视点会失效，务必用 `-O0`/`-Og` 复现。

### 示例 3：core dump 事后分析崩溃现场

```cpp
// crash_demo.cpp
#include <vector>
int main() {
    std::vector<int>* v = nullptr;
    v->push_back(1);          // 解引用空指针 → SIGSEGV
}
```

```bash
$ ulimit -c unlimited                     # 当前 shell 允许生成 core
$ g++ -g -O0 crash_demo.cpp -o crash_demo && ./crash_demo
Segmentation fault (core dumped)

$ gdb -q ./crash_demo core
(gdb) bt
#0  ... in std::vector<int>::push_back(...) from /lib/.../libstdc++.so.6
#1  ... in main () at crash_demo.cpp:5
(gdb) frame 1
(gdb) info locals
v = (std::vector<int> *) 0x0              # 一眼看出空指针
```

**要点**：栈顶常在标准库里，关键一步永远是切回**自己的帧**再看局部变量。若 `core_pattern` 走管道，用 `coredumpctl list` + `coredumpctl gdb <pid>`；发布包须单独保留符号文件，否则只有地址没有行号。

### 示例 4：多线程死锁排查

```cpp
// deadlock_demo.cpp —— 两个线程以相反顺序抢两把锁
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
std::mutex m1, m2;

void task_a() {
    std::lock_guard<std::mutex> a(m1);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::lock_guard<std::mutex> b(m2);      // 等 m2，而 task_b 持有 m2 等 m1
    std::cout << "A\n";
}
void task_b() {
    std::lock_guard<std::mutex> b(m2);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::lock_guard<std::mutex> a(m1);
    std::cout << "B\n";
}
int main() {
    std::thread t1(task_a), t2(task_b);
    t1.join(); t2.join();
}
```

```gdb
$ g++ -g -O0 -pthread deadlock_demo.cpp -o deadlock_demo && gdb -q ./deadlock_demo
(gdb) run
# 程序卡住后按 Ctrl-C 中断
(gdb) thread apply all bt
Thread 1:
#0 ... futex_wait     #2 task_a () at deadlock_demo.cpp:10   ← 等 m2
Thread 2:
#0 ... futex_wait     #2 task_b () at deadlock_demo.cpp:16   ← 等 m1
```

**要点**：死锁时所有线程都停在 `pthread_mutex_lock`，`bt` 指出各自卡在哪一行；排查线上问题先抓全量栈。修法是统一加锁顺序，或用 `std::scoped_lock(m1, m2)`（C++17）一次获取多把锁。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 二进制没有符号，只能看汇编 | 编译没加 `-g`，或发布后被 `strip` | 调试构建固定 `-g -O0`；符号文件单独保留 |
| `-O2` 下断点乱跳、变量 optimized out | 优化重排语句、变量进寄存器、函数被内联 | 用 `-O0`/`-Og` 复现；必要时结合反汇编与寄存器 |
| 断点打不上（模板、头文件内联函数） | 符号被内联或实例化到别处；路径不匹配 | 用 `rbreak`、按地址下断点；`info line` 确认行信息 |
| attach 失败 | `ptrace_scope` 限制或容器缺 `SYS_PTRACE` | `sysctl kernel.yama.ptrace_scope=0`；容器加 `--cap-add=SYS_PTRACE` |
| core 文件不生成 | `ulimit -c 0`、`core_pattern` 走管道、容器未挂载 | `ulimit -c unlimited`；用 `coredumpctl`；检查 `core_pattern` |
| 监视点在优化构建下失效 | 变量被优化进寄存器，没有内存地址可监视 | 用 `-O0`/`-Og` 复现，或监视具体地址 |
| 单步掉进 STL 内部 | 标准库也是源码，`step` 会进入 | 用 `next`/`finish`；gdb 的 `skip` 跳过指定函数 |
| 崩溃栈里大量 `??` 帧 | 缺少对应库的调试符号 | 装 `libc6-dbg` 等符号包；`info sharedlibrary` 确认加载 |
| 多线程断点暂停所有线程，掩盖竞态 | 调试器默认 suspend-all，改变时序 | 竞态用日志/TSan 观察；或 `set scheduler-locking on` |

## 六、与其他主题的关系

- **前置**：[编译链接过程、头文件与源文件](../编译链接过程、头文件与源文件/README.md)——`-g` 写入的调试信息、目标文件与符号表是调试器的数据来源。
- **前置**：[CMake、Makefile](../CMake、Makefile/README.md)——Debug/RelWithDebInfo 构建类型就是在组织 `-g`/`-O` 组合。
- **前置**：第 3 章——[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)的栈帧与堆对象布局，决定你如何解读调试器里的变量与内存。
- **延伸**：[内存检查：Valgrind、AddressSanitizer](../内存检查：Valgrind、AddressSanitizer/README.md)——工具比人更早发现内存问题，调试器负责事后取证。
- **延伸**：[性能分析：profiling、benchmark](../性能分析：profiling、benchmark/README.md)——采样工具面对优化构建，符号信息同样关键。
- **延伸**：第 8 章——[并发与多线程](../../8.%20并发与多线程/README.md)的死锁与数据竞争，正是多线程调试技能的应用场景。

## 七、自测与面试追问

1. `-g`、`-O0`、`-Og`、`strip` 之间是什么关系？为什么调试构建推荐 `-g -O0`？
2. 断点、条件断点、监视点分别适合什么场景？为什么监视点在优化构建里容易失效？
3. `step`、`next`、`finish`、`until`、`continue` 的语义区别？如何快速跳出一次大循环？
4. 拿到 core dump 后你的定位步骤是什么？栈顶在标准库时怎么办？
5. 线上服务不能 attach 也没有 core，你会怎么收集证据？（信号处理器、backtrace、日志、minidump 思路）
6. 多线程死锁怎么用调试器证明？为什么调试器本身可能掩盖竞态问题？
