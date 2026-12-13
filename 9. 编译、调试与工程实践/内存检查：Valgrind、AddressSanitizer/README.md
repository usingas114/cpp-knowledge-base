> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 内存检查：Valgrind、AddressSanitizer

## 一、定位与解决的问题

内存错误（泄漏、越界、use-after-free、未初始化读取、数据竞争）的共同特点是**平时不犯病、犯了就难查**：它们往往不在出错的那一行崩溃，而是在若干次分配之后、在另一个函数里、在线上才暴露；靠代码审查和随机复现效率极低。内存检查工具把这类隐性问题变成**带完整分配/释放调用栈的确定性报告**，这是工程上把「未知 bug」变成「已知缺陷」的最划算投资。

两大流派值得区分。**AddressSanitizer（ASan）** 一族是编译器插桩：编译时在每个内存访问前后插入检查指令，配合影子内存与红区（redzone），越界或访问已释放内存会当场报错并给出分配栈；配套还有 UBSan（未定义行为）、TSan（数据竞争）、MSan（未初始化读）。**Valgrind**（memcheck）是运行期动态二进制翻译：不重编译就能运行任意二进制，在模拟执行中检测非法读写、未初始化值与泄漏，代价是慢 10~30 倍。实践中的组合是：**日常与 CI 用 ASan/UBSan（快），验证与兼容老构建用 Valgrind（无需重编）**。

本篇先建立各工具的检测边界与开销量级，再用真实的错误程序与报告逐行解读，最后给出 CMake + CI 的集成方式，以及「Release 构建下为什么问题会消失」这类工程提醒。所有命令基于 GCC/Clang；MSVC 也支持 `/fsanitize=address`，但 Linux/macOS 上的 ASan 生态更完整。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| ASan | AddressSanitizer：越界、UAF、重复释放、栈/全局溢出 | `-fsanitize=address`；约 2x 时间、2~3x 内存 |
| 影子内存 + 红区 | 每块分配周围留红区，影子内存记录地址可用性 | 越界触碰红区立即报错；UAF 由隔离区延迟复用捕获 |
| UBSan | 未定义行为检测：有符号溢出、非法移位、空指针、对齐 | 开销小；默认只报告不中断，适合常开 |
| TSan | ThreadSanitizer：基于 happens-before 的数据竞争检测 | 与 ASan 互斥，必须单独构建 |
| MSan | MemorySanitizer：未初始化内存读取 | 要求所有依赖（含标准库）插桩，实践成本高 |
| LSan | LeakSanitizer：泄漏检测，通常随 ASan 自动启用 | 进程正常退出时报告；`LSAN_OPTIONS` 控制 |
| valgrind memcheck | 动态二进制翻译，检测非法读写、未初始化读、泄漏 | 慢 10~30x，无需重编；可跑没有源码的二进制 |
| 泄漏分类 | definitely / indirectly / possibly lost、still reachable | 只关心前两类；still reachable 多为单例与全局缓存 |
| ASan vs Valgrind | 编译期插桩 vs 运行期模拟 | ASan 快但要求重编；Valgrind 慢但兼容现成产物 |
| ASAN_OPTIONS | `detect_leaks`、`abort_on_error`、`halt_on_error`、`log_path`、`suppressions` | CI 固定严格配置，本地调试可放宽 |
| 抑制文件 | 屏蔽第三方库/系统库的已知误报 | 一条条写明原因，定期复审，禁止整库屏蔽 |
| CI 集成 | 独立 sanitizer 构建 + `ctest`，失败即红 | 与常规流水线并行；不要污染发布产物 |
| Release 差异 | 优化会改变时序、把错误优化没、改变行号 | sanitizer 至少覆盖 Debug 与 Release 两种构建 |
| 可复现性 | 内存错误依赖分配器状态与时序 | 固定输入、单线程复现、调大 quarantine 提高命中 |

## 三、语法速查

```bash
# ---------- 编译：ASan + UBSan（最常用组合） ----------
g++ -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer app.cpp -o app_asan
# 链接阶段也必须带 -fsanitize=...（CMake 用 target_link_options）

g++ -g -fsanitize=address    app.cpp -o app_asan     # 越界、UAF、泄漏
g++ -g -fsanitize=undefined  app.cpp -o app_ubsan    # UB；加 -fno-sanitize-recover=all 立即终止
g++ -g -fsanitize=thread     app.cpp -o app_tsan     # 数据竞争；不能与 address 同开
g++ -g -fsanitize=memory     app.cpp -o app_msan     # 未初始化读（clang，要求全插桩）

# ---------- 运行期选项 ----------
ASAN_OPTIONS=detect_leaks=1:abort_on_error=1:halt_on_error=1 ./app_asan
ASAN_OPTIONS=log_path=/tmp/asan UBSAN_OPTIONS=print_stacktrace=1 ./app_asan
LSAN_OPTIONS=suppressions=leak.supp ./app_asan
TSAN_OPTIONS=second_deadlock_stack=1 ./app_tsan
```

```bash
# ---------- Valgrind ----------
valgrind --tool=memcheck --leak-check=full --track-origins=yes \
         --show-leak-kinds=definite,indirect --error-exitcode=1 ./app
valgrind --leak-check=full --log-file=vg.log ./app      # 报告写文件，便于 diff
# --track-origins=yes     追溯未初始化值的来源分配点
# --error-exitcode=1      有错误时返回非 0，方便 CI 判定
# --suppressions=file     屏蔽已知误报；--gen-suppressions=all 生成规则
# --children / --trace-children=yes  跟踪 fork 出的子进程
```

## 四、代码示例

### 示例 1：内存泄漏：ASan 与 Valgrind 双报告

```cpp
// leak.cpp
#include <cstdlib>
int main() {
    int* p = new int[100];     // 泄漏：没有 delete[]
    p[0] = 1;
    return 0;                  // 正常退出才会触发 LSan/Valgrind 的泄漏检查
}
```

```bash
$ g++ -g -O1 -fsanitize=address leak.cpp -o leak && ./leak
=================================================================
==12345==ERROR: LeakSanitizer: detected memory leaks
Direct leak of 400 byte(s) in 1 object(s) allocated from:
    #0 operator new[](unsigned long) ...
    #1 main leak.cpp:4
SUMMARY: AddressSanitizer: 400 byte(s) leaked in 1 allocation(s).

$ valgrind --leak-check=full ./leak
==12346== 400 bytes in 1 blocks are definitely lost in loss record 1 of 1
==12346==    at 0x...: operator new[](unsigned long)
==12346==    by 0x...: main (leak.cpp:4)
==12346== LEAK SUMMARY:
==12346==    definitely lost: 400 bytes in 1 blocks
```

**解读**：`Direct leak`（LSan）与 `definitely lost`（Valgrind）是同一件事，都带完整分配栈。注意 `_exit()`、`std::quick_exit` 会跳过泄漏检查；`still reachable` 通常是单例/全局缓存，不是必须修的泄漏。

### 示例 2：堆越界写与 use-after-free

```cpp
// uaf.cpp —— 注释掉其中一行，可分别复现两种错误
#include <cstdio>
int main() {
    int* p = new int[4];
    p[4] = 7;                    // 越界写一个元素
    delete[] p;
    std::printf("%d\n", p[0]);   // 释放后读取
}
```

```bash
$ g++ -g -O1 -fsanitize=address uaf.cpp -o uaf && ./uaf
==12347==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x...
WRITE of size 4 at 0x... thread T0
    #0 main uaf.cpp:5
0x... is located 0 bytes to the right of 16-byte region [0x...,0x...)
allocated by thread T0 here:
    #0 operator new[]
    #1 main uaf.cpp:4

# 只保留 UAF 那一行时：
==12348==ERROR: AddressSanitizer: heap-use-after-free on address 0x...
READ of size 4 at 0x...
freed by thread T0 here:
    #0 operator delete[]
    #1 main uaf.cpp:6
previously allocated by thread T0 here:
    #1 main uaf.cpp:4
```

**解读**：报告顺序固定为「错误类型 → 访问行为（READ/WRITE、size）→ 出错位置 → 该区域是谁分配的/谁释放的」。「0 bytes to the right of 16-byte region」表示紧贴 16 字节区域右侧越界；两个栈的对比直接告诉你对象在哪儿分配、在哪儿被释放后又被使用。

### 示例 3：UBSan 抓未定义行为

```cpp
// ubsan.cpp
#include <climits>
#include <cstdio>
int main() {
    int x = INT_MAX;
    std::printf("%d\n", x + 1);   // 有符号整数溢出：UB
    int shift = 1 << 31;          // 移位溢出：UB
    std::printf("%d\n", shift);
}
```

```bash
$ g++ -g -fsanitize=undefined -fno-sanitize-recover=all ubsan.cpp -o ubsan && ./ubsan
ubsan.cpp:5:25: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'
ubsan.cpp:6:15: runtime error: left shift of 1 by 31 places cannot be represented in type 'int'
```

**解读**：不带 `-fno-sanitize-recover=all` 时 UBSan 只打印后继续运行（程序可能跑出错误结果），CI 中建议加该选项让第一个 UB 立即失败。UBSan 开销通常低于 1.5 倍且不改变内存布局，可以常开在 Debug 与 CI 构建里。

### 示例 4：TSan 抓数据竞争

```cpp
// tsan.cpp
#include <cstdio>
#include <thread>
int g_value = 0;
void writer() { for (int i = 0; i < 100; ++i) g_value = i; }
void reader() { std::printf("%d\n", g_value); }
int main() {
    std::thread t1(writer), t2(reader);
    t1.join(); t2.join();
}
```

```bash
$ g++ -g -O1 -fsanitize=thread tsan.cpp -o tsan -pthread && ./tsan
WARNING: ThreadSanitizer: data race (pid=12349)
  Write of size 4 at 0x... by thread T1:
    #0 writer() tsan.cpp:5
  Previous read of size 4 at 0x... by main thread:
    #0 reader() tsan.cpp:6
  Location is global 'g_value' of size 4 at 0x...
SUMMARY: ThreadSanitizer: data race tsan.cpp:5 in writer()
```

**解读**：TSan 报告「竞争对」：读/写各在哪个线程、哪一行，以及变量是不是全局。修法是用 `std::atomic`、锁或把数据限制在单线程内。注意 TSan 与 ASan 不能同时启用，必须分别构建；TSan 会显著改变时序，掩盖不了的问题也可能因它而暴露。

### 示例 5：CMake + CI 集成

```cmake
# CMakeLists.txt 片段：开关式 sanitizer
option(SANITIZE "启用 ASan+UBSan" OFF)
if(SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()
```

```yaml
# .github/workflows/sanitizers.yml
name: sanitizers
on: [push, pull_request]
jobs:
  asan:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4
      - run: cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DSANITIZE=ON
      - run: cmake --build build-asan -j
      - run: ctest --test-dir build-asan --output-on-failure
        env:
          ASAN_OPTIONS: detect_leaks=1:abort_on_error=1
          UBSAN_OPTIONS: print_stacktrace=1:halt_on_error=1
```

**要点**：sanitizer 流水线独立于发布流水线，产物只用于测试；`--output-on-failure` 保证失败时能看到完整报告；想要更严格可加 `ASAN_OPTIONS=strict_string_checks=1`、`detect_stack_use_after_return=1`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 只在 Release 构建里复现，问题「消失」 | 优化重排/消除代码，错误被掩盖或行为改变 | sanitizer 构建固定 `-g -O1`；同时保留 Release 配置测试 |
| 编译带了 `-fsanitize` 但链接没带 | 运行时库未链接，报 undefined reference 或运行异常 | 编译与链接都加；CMake 用 `add_link_options`/`target_link_options` |
| 泄漏检测没有任何输出 | 调用了 `_exit`、`quick_exit`，或进程被信号终止 | 用正常 `return`/`exit`；ASan 的 `atexit` 钩子才会执行 |
| 只在大项目里开 ASan 导致内存爆 | ASan 内存放大 2~3 倍、quarantine 占额外空间 | 调小 `quarantine_size_mb`，或对大测试分片运行 |
| Valgrind 太慢，跑不动完整测试 | 动态翻译 10~30x 开销 | 离线/夜间跑 Valgrind，日常用 ASan；只跑关键用例 |
| ASan 抓不到未初始化读 | ASan 不检测该类别 | 用 MSan（需全插桩）或 Valgrind memcheck |
| 抑制文件越写越多 | 为让 CI 变绿而屏蔽整个库 | 每条抑制注明原因与上游 issue，定期清理 |
| sanitizer 与静态链接/自定义分配器冲突 | 分配器不变式被破坏，误报增多 | 测试构建避免 `-static` 与自制 malloc 替换 |
| 多线程程序在 Valgrind 下极慢或超时 | 序列化执行 + 线程调度改变 | 用 TSan 排查竞态，Valgrind 只用来找内存错误 |

## 六、与其他主题的关系

- **前置**：[调试工具：gdb、lldb](../调试工具：gdb、lldb/README.md)——工具先报出错误，调试器负责停下来逐帧检查现场。
- **前置**：第 3 章——[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)的泄漏、悬空指针、栈与堆布局，是读懂 ASan/Valgrind 报告的前提。
- **延伸**：[单元测试：GoogleTest、Catch2](../单元测试：GoogleTest、Catch2/README.md)——把内存检查挂进测试，才能持续回归而不是一次性排查。
- **延伸**：[性能分析：profiling、benchmark](../性能分析：profiling、benchmark/README.md)——剖析与内存检查都要区分构建类型，避免把工具开销算进性能结论。
- **延伸**：第 8 章——[并发与多线程](../../8.%20并发与多线程/README.md)——TSan 报告的竞争对需要结合 happens-before 与锁的知识来修。
- **延伸**：第 10 章——[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——分配器、缓存与局部性知识能解释报告背后的真实内存行为。

## 七、自测与面试追问

1. ASan 是怎么发现堆越界的？影子内存和红区各起什么作用？
2. 泄漏、use-after-free、未初始化读取分别用哪个工具检测最合适？ASan 为什么检测不了未初始化读取？
3. Valgrind 与 ASan 的原理差异是什么？各自适合什么场景？开销大约几倍？
4. `definitely lost`、`indirectly lost`、`possibly lost`、`still reachable` 有什么区别？哪些必须修？
5. UBSan 默认「只报告不中断」，为什么？CI 里应该怎么配置才不被漏掉？
6. TSan 为什么不能和 ASan 同时启用？它报告的「竞争对」如何修复？
7. 为什么同一个内存 bug 在 Debug 能稳定复现、Release 却消失了？如何设计构建矩阵让问题暴露？
8. 如何在 CI 中集成 sanitizer 而不拖慢主流水线？抑制文件应该怎么管？
