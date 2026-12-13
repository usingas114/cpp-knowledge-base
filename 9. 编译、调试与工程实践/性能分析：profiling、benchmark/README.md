> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 性能分析：profiling、benchmark

## 一、定位与解决的问题

性能优化的第一原则是**测量先行**：先证明瓶颈在哪、有多大，再动手改，改完再测一次。没有测量就优化，通常是在优化「你恰好熟悉的那段代码」，而不是真正花时间的那段——现代 CPU 的多级缓存、乱序执行、分支预测和编译器优化，让人对「哪里慢」的直觉极不可靠。`profiling`（剖析）负责在真实或逼真的负载下定位热点，`benchmark`（基准测试）负责在受控条件下量化一处改动的收益，两者是「找问题」与「验证方案」的分工。

剖析工具分两类。**采样剖析器**（perf、VTune、ETW、py-spy 这类）周期性中断程序并记录调用栈，开销低（通常 1%~5%），能跑真实业务负载，代价是统计误差。**插桩剖析器**（gprof 的 `-pg`、Valgrind 的 callgrind）在每次函数调用或每条指令处记录，结果精确、可复现，但开销可能几十倍，且会改变程序的时间分布（内联、缓存行为失真）。选择依据很简单：想知道「线上/真实负载里哪里慢」用采样；想对比「两个实现谁执行的指令少」用插桩。

微基准（microbenchmark）是最容易做错的一环。编译器会删除无副作用的计算、把常量循环折叠、把结果内联到调用点；操作系统会带来调度抖动与频率变化；第一次执行还包含缺页与缓存预热。一个没有防优化、没有预热、只跑一次、只测一个数据规模的基准，测出来的数字基本不可信。Google Benchmark 把这些工程细节封装好了，这也是它成为 C++ 微基准事实标准的原因。

最后是 Amdahl 定律给出的「值不值得」判断：若某部分占端到端时间 `p`，把它加速 `s` 倍，总加速上限是 `1 / ((1-p) + p/s)`。`p` 很小时，再极致的局部优化也几乎没有端到端收益。所以正确的顺序永远是：**端到端剖析找热点（`p` 大的地方）→ 微基准验证局部加速 → 再回到端到端确认收益**。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 采样剖析器 | 周期中断并记录调用栈（perf、VTune、ETW） | 开销低、贴近真实负载；样本不足时统计噪声大 |
| 插桩剖析器 | 在调用点/指令处插桩记录（gprof、callgrind） | 精确、可复现；开销大且改变时间分布 |
| `perf record` / `report` | Linux 性能事件采样，`-g` 采集调用栈 | 需 `perf_event_paranoid` 权限；符号来自 `-g` |
| 火焰图（flame graph） | 把采样栈聚合成「宽度 = 耗时占比」的图 | 找**宽**的函数；高度只代表调用深度 |
| gprof | `-pg` 编译、运行生成 `gmon.out`，函数级统计 | 内联与模板代码失真严重，新项目不推荐 |
| callgrind / cachegrind | Valgrind 动态二进制插桩，指令/缓存级精确 | 极慢但确定性强，适合 A/B 对比指令数 |
| Google Benchmark | C++ 微基准框架：自动迭代、统计、防优化 | `DoNotOptimize`/`ClobberMemory` 是必用护栏 |
| Amdahl 定律 | 总加速上限 `1/((1-p)+p/s)` | 优化前先算 `p`；争用与串行部分会压低上限 |
| 计时噪声 | 调度、频率缩放、缓存状态、其他进程 | 多次重复、取中位数、绑核、固定频率 |
| 预热（warmup） | 首轮含缺页、动态链接、缓存冷、CPU 升频 | 丢弃前若干轮，或框架内先跑未计时轮 |
| 数据规模 | 缓存层级随 `N` 变化，复杂度曲线有交叉点 | 扫多个 `N`，报告规模与单位代价（ns/元素） |
| 死代码消除（DCE） | 结果未被使用，编译器删除整个计算 | 用 `DoNotOptimize`，并查看汇编确认核心循环存在 |
| 分析用编译选项 | `-O2 -g -fno-omit-frame-pointer` | `-O0` 的剖析只反映「未优化代码」的行为 |
| 分位数 | 平均耗时掩盖长尾 | 关注 p50/p95/p99 与最大值，而非只看均值 |

## 三、语法速查

```bash
# ===== 1. 分析专用构建：优化级别与发布一致，同时保留符号和帧指针 =====
g++ -std=c++17 -O2 -g -fno-omit-frame-pointer app.cpp -o app

# ===== 2. perf：采样剖析 =====
perf stat ./app                     # IPC、缓存缺失、分支预测失败等计数器
perf record -F 999 -g ./app         # 约 1000Hz 采样，-g 记录调用栈
perf report                         # 交互式查看；--stdio 输出到终端
perf annotate -s <symbol>           # 指令级热点与源码对应
perf record -g --call-graph dwarf ./app   # 无帧指针时的替代：DWARF 回溯（更慢）
perf script | stackcollapse-perf.pl | flamegraph.pl > flame.svg

# ===== 3. gprof（遗留工具，仅了解）=====
g++ -O2 -pg app.cpp -o app && ./app && gprof ./app gmon.out | head -40

# ===== 4. callgrind：指令级精确剖析 =====
valgrind --tool=callgrind --callgrind-out-file=cg.out ./app
callgrind_annotate --auto=yes cg.out | head -60

# ===== 5. Google Benchmark =====
g++ -std=c++17 -O2 -g bench.cpp -lbenchmark -lpthread -o bench && ./bench
./bench --benchmark_filter=BM_Vector --benchmark_repetitions=10 \
        --benchmark_report_aggregates_only=true
```

## 四、代码示例

### 示例 1：Google Benchmark 基准（含参数扫描与防优化）

```cpp
#include <benchmark/benchmark.h>
#include <cstdint>
#include <vector>

static void BM_VectorPushBack(benchmark::State& state) {
    const auto n = static_cast<std::size_t>(state.range(0));
    for (auto _ : state) {                        // 框架自动决定迭代次数
        std::vector<int> v;
        v.reserve(n);
        for (std::size_t i = 0; i < n; ++i) v.push_back(static_cast<int>(i));
        benchmark::DoNotOptimize(v.data());       // 结果必须「被使用」，否则可能被删
        benchmark::ClobberMemory();               // 阻止内存写入被优化掉/重排
    }
    // 报告归一化指标：每处理一个元素花多少纳秒
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(n));
    state.SetBytesProcessed(state.iterations() *
                            static_cast<std::int64_t>(n * sizeof(int)));
}

// 扫描多个规模：小 N 在 L1，大 N 暴露缓存与分配开销
BENCHMARK(BM_VectorPushBack)->Arg(64)->Arg(4096)->Arg(1 << 18)
    ->Unit(benchmark::kMicrosecond);

BENCHMARK_MAIN();
```

**要点**：不要只看总耗时，要看 `SetItemsProcessed` 归一化后的「每元素纳秒」——它才能公平比较不同规模。若怀疑被优化，检查 `--benchmark_counters_tabular=true` 或直接 `objdump -d` 确认循环还在。

### 示例 2：手写计时基准的四个修正

```cpp
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

template <class F>
double median_time_us(int repeats, int warmup, F&& f) {
    using clock = std::chrono::steady_clock;      // 单调时钟，不受系统时间调整影响
    for (int i = 0; i < warmup; ++i) f();         // 修正 1：预热，丢弃前几轮
    std::vector<double> samples;
    samples.reserve(repeats);
    for (int i = 0; i < repeats; ++i) {           // 修正 2：多次重复
        const auto t0 = clock::now();
        f();
        const auto t1 = clock::now();
        samples.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];           // 修正 3：中位数，抗长尾
}

int main() {
    std::vector<int> v(1 << 20, 1);
    const double us = median_time_us(50, 5, [&] {
        volatile long long sum = 0;               // 修正 4：防止求和被整体删除
        for (int x : v) sum += x;
        (void)sum;
    });
    std::printf("%.3f us\n", us);                 // 正式基准请直接用 Google Benchmark
}
```

**要点**：`steady_clock` 是计时的唯一正确选择（`system_clock` 会被 NTP 调整）；`volatile` 只是简陋的防优化，正式代码用 `DoNotOptimize`。单次测量误差经常达到 ±20%，重复次数不够时任何「优化」都可能只是噪声。

### 示例 3：用 Amdahl 定律判断值不值得优化

```cpp
#include <cstdio>

// p：被优化部分占端到端时间的比例 [0,1]；s：该部分的局部加速比
double amdahl(double p, double s) {
    return 1.0 / ((1.0 - p) + p / s);
}

int main() {
    // 热点占 60%，把它加速 4 倍
    std::printf("p=0.6, s=4   -> %.2fx\n", amdahl(0.6, 4.0));    // 约 1.82x
    // 即使局部加速趋于无穷，端到端上限也只有 1/(1-p)
    std::printf("p=0.6, s=inf -> %.2fx\n", amdahl(0.6, 1e9));    // 上限 2.50x
    // 热点只占 5%：加速 20 倍也只换来 1.05x
    std::printf("p=0.05,s=20  -> %.2fx\n", amdahl(0.05, 20.0));  // 约 1.05x
    return 0;
}
```

**要点**：`p` 必须来自端到端剖析，而不是微基准。多核并行还要再除以并行开销与串行段（Gustafson 定律描述的是「问题规模随核数增长」的另一场景）。

### 示例 4：从 perf 采样到火焰图的完整流程

```bash
# 1) 用与发布一致的优化级别构建，并保留符号与帧指针
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_CXX_FLAGS="-fno-omit-frame-pointer"
cmake --build build-rel -j

# 2) 采样真实负载（示例：跑 30 秒压测）
perf record -F 999 -g -- ./build-rel/bench_server --seconds 30
perf report --stdio | head -40          # 先看函数级热点占比

# 3) 生成火焰图：宽度 = 该栈出现频率（≈ 时间占比）
perf script > perf.out
stackcollapse-perf.pl perf.out > perf.folded
flamegraph.pl perf.folded > flame.svg

# 4) 对最宽的函数做指令级下钻
perf annotate -s hot_function

# 5) 用 callgrind 做确定性 A/B（同一输入、同一二进制行为）
valgrind --tool=callgrind --callgrind-out-file=a.out ./build-rel/bench_a
valgrind --tool=callgrind --callgrind-out-file=b.out ./build-rel/bench_b
callgrind_annotate a.out | head -30
```

**要点**：火焰图只告诉你「时间花在哪个调用栈」，不告诉你「为什么慢」——是算法复杂度、缓存不友好、锁竞争还是分支预测失败，要结合 `perf stat` 的计数器与源码判断。`perf record` 的 `-F` 太低（如 99Hz）在短程序上样本不足，太高则开销显著。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用 `-O0` 或 Debug 构建测性能 | 未优化代码的瓶颈与发布版完全不同 | 用与发布一致的 `-O2/-O3`，并记录完整编译命令 |
| 基准循环被编译器优化掉 | 结果未使用，DCE 删除整个计算 | `DoNotOptimize`/`ClobberMemory`，并检查汇编确认循环存在 |
| 不做预热、只跑一轮 | 首轮含缺页、动态链接、缓存冷、CPU 升频 | 预热若干轮，基准框架内先跑未计时轮 |
| 单次计时直接下结论 | 调度与频率噪声远大于真实差异 | 多次重复取中位数/置信区间，报告方差 |
| 只测一个数据规模 | 小 `N` 全在 L1，大规模才暴露缓存/分配问题 | 扫多个 `N`，标注缓存层级与单位代价 |
| 忽略数据布局与访问模式 | 顺序/随机、AoS/SoA 的缓存行为差异巨大 | 固定数据分布、对齐与内存布局，对比才公平 |
| 在共享/降频机器上测 | 其他进程干扰、thermal throttling | 绑核（`taskset`）、锁频、避免云上噪声实例 |
| 只看平均耗时 | 长尾（p99）才是用户体验与实际超时来源 | 同时报告 p50/p95/p99 与最大值 |
| 优化占比很小的代码 | Amdahl 上限低，端到端几乎无收益 | 先剖析找占比 >5% 的热点，再谈局部加速 |
| 用 gprof 分析内联/模板密集代码 | `-pg` 插桩阻止内联，调用归属失真 | 改用 perf 采样或 callgrind |

## 六、与其他主题的关系

- **前置**：[CMake、Makefile](../CMake、Makefile/README.md)——构建类型、优化级别与自定义分析配置的组织方式。
- **前置**：[调试工具：gdb、lldb](../调试工具：gdb、lldb/README.md)——符号表、栈回溯与 attach 运行中进程，是理解剖析输出的基础。
- **延伸**：[ABI、符号、链接错误排查](../ABI、符号、链接错误排查/README.md)——符号可见性与内联直接影响剖析器能否正确归因。
- **延伸**：[内存检查：Valgrind、AddressSanitizer](../内存检查：Valgrind、AddressSanitizer/README.md)——callgrind/cachegrind 与 ASan 同属 Valgrind 家族，但目标（性能 vs 正确性）不同。
- **跨章**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——缓存友好、分支预测、SIMD 与算法常数优化，建立在本章「先测量」的方法论之上。
- **跨章**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——锁竞争、伪共享与并行扩展性的剖析手段。

## 七、自测与面试追问

1. 采样剖析与插桩剖析的核心差异是什么？各自适合回答什么问题？
2. 为什么性能分析要用与发布一致的优化级别？`-O0` 剖析会得出哪些错误结论？
3. 火焰图的横轴、纵轴与色块宽度分别代表什么？为什么说「找宽的不找高的」？
4. 一个微基准测出 0 ns，可能的原因有哪些？如何验证核心循环没有被优化掉？
5. 预热和多次重复分别消除了哪类误差？为什么中位数通常比均值更可靠？如何判断一次「优化」是真实提升而不是噪声？
6. 什么是 Amdahl 定律？热点占 10% 时，把它加速 10 倍，端到端最多提升多少？
7. `perf record -g` 依赖什么？为什么需要 `-fno-omit-frame-pointer`，`--call-graph dwarf` 又解决了什么问题？
8. gprof 在现代 C++（大量内联、模板、lambda）中为什么会严重失真？
