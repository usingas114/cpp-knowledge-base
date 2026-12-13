> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 性能测试与剖析

## 一、定位与解决的问题

性能优化的第一原则是**先测量、再优化**：没有测量的优化只是猜测，很可能改错了方向，还额外引入复杂度与维护成本。测量要回答三个问题：瓶颈在哪里（占比多少）、改动是否真的带来了提升、这个提升在真实负载下是否成立。前两个问题靠 microbenchmark 与 profiling，第三个问题靠接近生产的数据规模与 A/B 对比。

写一个「看起来专业」的 benchmark 很容易，写一个**可信**的 benchmark 很难。常见陷阱包括：没有预热，首批迭代在冷 cache、冷分支预测器和未初始化的分配器上运行；计算结果没有被使用，优化器直接删掉整个循环；数据规模太小，全部装在 L1/L2 里，测不到真实的内存瓶颈；环境噪声（CPU 频率调节、线程调度、其他进程、NUMA）远大于被测差异；只跑一次就下结论。Google Benchmark 这类框架的价值就在于自动决定迭代次数、提供 `DoNotOptimize`/`ClobberMemory` 防止结果被优化掉，并给出统计信息。

剖析（profiling）回答「时间花在哪个函数/哪条指令/哪种事件上」：`perf stat` 看 CPU 周期、指令数、缓存 miss、分支预测失败等硬件计数；`perf record` + 火焰图看调用栈上的时间分布；Valgrind 的 callgrind 做确定性的指令级计数；heap profiler 看分配热点。得到热点后，用 A/B 对比验证改动：一次只改一处、保留基线、记录指标与置信区间，并为优化准备回退方案与回归基准。指标本身要先定义清楚——吞吐、平均延迟、P99 延迟、内存峰值、每请求分配次数，不同的指标会导向完全不同的优化。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 先测量再优化 | 用 profile 找热点，按占比而不是直觉排序 | 优化一个占 2% 的函数，收益上限只有 2% |
| 指标定义 | 吞吐、平均/尾延迟、内存峰值、分配次数、CPU 时间 | 优化前先定指标与验收阈值 |
| 预热（warmup） | 冷 cache、分支预测器、首次分配都会拖慢早期迭代 | 丢弃预热阶段，只统计稳定态 |
| 死代码消除 | 计算结果未被使用，优化器删除整个计算 | `DoNotOptimize`、`volatile` 或把结果写入 sink |
| 数据规模 | 小数据常驻 cache，掩盖内存瓶颈 | 覆盖 L1/L2/L3/DRAM 多档规模 |
| 测量噪声 | 频率调节、调度、NUMA、其他进程 | 固定频率、绑核、多次重复、报告中位数与离散度 |
| Google Benchmark | 自动迭代、防优化、统计、复杂度分析 | 用 `DoNotOptimize`/`ClobberMemory`，固定随机种子 |
| `perf stat` / `perf record` | PMU 硬件计数 / 采样调用栈 | stat 看事件比例，record + 火焰图看时间归属 |
| 火焰图 | 把采样栈聚合成可视化宽度 | 宽度代表占用比例，自顶向下找热点 |
| callgrind | Valgrind 的确定性指令级计数 | 慢但稳定，适合 A/B 比较指令数 |
| A/B 与显著性 | 同一环境对比改动前后 | 多次测量、看效应量与区间，不只比单次数值 |
| 优化归因与回退 | 一次只改一处，保留基线，可开关/回退 | 纳入 CI 回归基准，防止优化在别处退化 |

## 三、语法速查

```cpp
// 1. 用 chrono 计时：steady_clock 单调，适合测耗时
#include <chrono>
auto t0 = std::chrono::steady_clock::now();
work();
auto t1 = std::chrono::steady_clock::now();
double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

// 2. 防止结果被优化掉（Google Benchmark）
#include <benchmark/benchmark.h>
benchmark::DoNotOptimize(value);   // 让编译器无法假设 value 未被使用
benchmark::ClobberMemory();        // 阻止编译器缓存写操作的重排

// 3. 自动决定迭代次数并做规模扫描
static void BM_Foo(benchmark::State& state) {
    for (auto _ : state) {
        benchmark::DoNotOptimize(Foo(state.range(0)));
    }
}
BENCHMARK(BM_Foo)->Range(1 << 10, 1 << 20)->Complexity();

// 4. 使用 volatile sink 的手写基准（简单场景）
volatile long long g_sink = 0;     // 让计算结果逃逸，阻止死代码消除
g_sink += result;

// 5. 度量离散度：多次运行后取中位数（对离群值不敏感）
// std::sort(samples.begin(), samples.end());
// double median = samples[samples.size() / 2];
```

```bash
# Google Benchmark：编译与运行
g++ -O2 -std=c++17 bench.cpp -lbenchmark -lpthread -o bench && ./bench

# perf 硬件计数器：周期、指令、缓存 miss、分支预测失败
perf stat -e cycles,instructions,cache-misses,branch-misses ./app
perf stat -d ./app

# perf 采样 + 火焰图（需要 FlameGraph 脚本）
perf record -F 999 -g ./app
perf script | stackcollapse-perf.pl | flamegraph.pl > flame.svg

# callgrind：确定性的指令级统计与逐行注释
valgrind --tool=callgrind ./app
callgrind_annotate callgrind.out.<pid>
```

## 四、代码示例

### 示例 1：结果未被使用，编译器会删掉整个计算

```cpp
#include <chrono>
#include <cstdint>
#include <iostream>
#include <vector>

volatile std::uint64_t g_sink = 0;   // 让结果「逃逸」，阻止死代码消除

int main() {
    constexpr std::size_t N = 1 << 24;
    std::vector<int> v(N);
    for (std::size_t i = 0; i < N; ++i) v[i] = static_cast<int>(i);

    auto t0 = std::chrono::steady_clock::now();
    std::uint64_t sum1 = 0;
    for (std::size_t i = 0; i < N; ++i) sum1 += static_cast<std::uint64_t>(v[i]);
    auto t1 = std::chrono::steady_clock::now();   // sum1 从未使用 → 循环可能被删除

    std::uint64_t sum2 = 0;
    for (std::size_t i = 0; i < N; ++i) sum2 += static_cast<std::uint64_t>(v[i]);
    g_sink = sum2;                                 // 结果逃逸，循环必须执行
    auto t2 = std::chrono::steady_clock::now();

    auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
    std::cout << "dead=" << ms(t1 - t0) << "ms live=" << ms(t2 - t1) << "ms\n";
    // -O2 下典型输出：dead 接近 0ms，live 为几十 ms
}
```

**要点**：在 `-O0` 下两条循环都会执行，看起来「没问题」；一开优化，未使用的结果连同整个循环被删除，测出来的是 0。基准代码必须让结果以某种方式逃逸（`DoNotOptimize`、写入 `volatile` 变量、作为返回值打印校验和）。

### 示例 2：预热与多次重复——取中位数而不是单次结果

```cpp
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numeric>
#include <vector>

volatile long long g_sink = 0;

long long bench(int n, bool reserve) {
    auto t0 = std::chrono::steady_clock::now();
    std::vector<int> v;
    if (reserve) v.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) v.push_back(i);
    g_sink += std::accumulate(v.begin(), v.end(), 0LL);
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now() - t0).count();
}

double median(std::vector<long long> xs) {
    std::sort(xs.begin(), xs.end());
    std::size_t m = xs.size() / 2;
    return xs.size() % 2 ? static_cast<double>(xs[m])
                         : (xs[m - 1] + xs[m]) / 2.0;
}

int main() {
    constexpr int n = 100'000, R = 21;
    for (int i = 0; i < 3; ++i) { bench(n, false); bench(n, true); }  // 预热

    std::vector<long long> a, b;
    for (int i = 0; i < R; ++i) {
        a.push_back(bench(n, false));
        b.push_back(bench(n, true));
    }
    std::cout << "no reserve: median=" << median(a) << "ns\n";
    std::cout << "reserve:    median=" << median(b) << "ns\n";
    // 中位数对偶尔的调度抖动不敏感；R 为奇数便于取单个中间值
}
```

**要点**：预热让分配器、cache 与分支预测器进入稳定态，避免把冷启动成本算进结果。重复测量后取中位数（或分位数）比平均值更稳健；如果两组数据的中位数差异小于波动范围，就不能宣称优化有效。真实项目应使用 Google Benchmark 的统计与 `min_time` 配置，而不是手写计时。

### 示例 3：Google Benchmark——`DoNotOptimize` 与规模扫描

```cpp
#include <benchmark/benchmark.h>
#include <cstddef>
#include <numeric>
#include <vector>

// 编译：g++ -O2 -std=c++17 bench.cpp -lbenchmark -lpthread -o bench
static void BM_PushBack(benchmark::State& state) {
    const auto n = static_cast<std::size_t>(state.range(0));
    for (auto _ : state) {
        std::vector<int> v;
        for (std::size_t i = 0; i < n; ++i) v.push_back(static_cast<int>(i));
        benchmark::DoNotOptimize(v.data());   // 防止整段被优化掉
        benchmark::ClobberMemory();
    }
}

static void BM_Reserve(benchmark::State& state) {
    const auto n = static_cast<std::size_t>(state.range(0));
    for (auto _ : state) {
        std::vector<int> v;
        v.reserve(n);
        for (std::size_t i = 0; i < n; ++i) v.push_back(static_cast<int>(i));
        benchmark::DoNotOptimize(v.data());
        benchmark::ClobberMemory();
    }
}

BENCHMARK(BM_PushBack)->Range(1 << 10, 1 << 20)->Complexity();
BENCHMARK(BM_Reserve)->Range(1 << 10, 1 << 20)->Complexity();
BENCHMARK_MAIN();
```

**要点**：`Range` 让同一函数在多个数据规模上跑，`Complexity()` 把耗时对 n 做拟合，验证实际复杂度是否与预期一致。输出中的 `Time`、`CPU`、`Iterations` 与 CV 值要一起看：迭代次数过少或 CV 很大的结果不可信。Google Benchmark 需要单独安装并链接（vcpkg、apt、源码构建均可），示例代码本身不依赖其他 C++ 库。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 没有预热就计时 | 冷 cache、分支预测器、首次分配拖慢早期迭代 | 先跑几轮丢弃，或让框架自动 warmup |
| 结果未被使用 | 优化器删除整个计算，测出接近 0 的假数据 | `DoNotOptimize`、`volatile` sink、输出校验和 |
| 数据规模过小 | 全部命中 L1/L2，掩盖真实内存瓶颈 | 扫描多个规模，覆盖到 DRAM 容量以上 |
| 只跑一次就下结论 | 噪声可能远大于真实差异 | 多次重复，取中位数/分位数并报告离散度 |
| 只看平均值 | 偶发长尾被平均掉，用户仍感受到卡顿 | 同时报告 P50、P99、最大值与直方图 |
| 忽略环境噪声 | 频率调节、调度、NUMA、其他进程干扰 | 固定频率、绑核、隔离环境，多轮交叉运行 |
| 多项改动混在一起测 | 无法归因到具体改动，也难回退 | 一次只改一处，保留基线与每步数据 |
| 只在开发机验证 | 生产数据分布、并发度与机器配置不同 | 用生产采样数据与相近配置做验证 |
| 没有回归基准 | 优化可能在别的负载上退化 | 纳入 CI 基准，设置阈值与回归检测 |
| 用指令数代替真实耗时 | 指令少不等于更快（cache、分支、并行度不同） | 同时看周期、IPC、cache miss 与实际耗时 |

## 六、与其他主题的关系

- **前置**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——编译选项、调试器与性能工具链的使用。
- **前置**：[时间、空间复杂度](../时间、空间复杂度/README.md)——先用复杂度筛选方向，再测量常数因子与真实收益。
- **延伸**：[缓存友好、数据布局](../缓存友好、数据布局/README.md)——用 `perf stat` 的 cache-miss 计数验证布局改动。
- **延伸**：[拷贝开销与移动优化](../拷贝开销与移动优化/README.md)——用构造/析构计数与基准对比验证拷贝消除。
- **延伸**：[内联、编译优化](../内联、编译优化/README.md)——不同优化级别的差异必须通过 A/B 基准确认。
- **延伸**：[内存分配器](../内存分配器/README.md)——用分配计数与 heap profiler 定位分配热点。

## 七、自测与面试追问

1. 为什么「先测量再优化」是性能工作的第一原则？不测量直接优化可能带来哪些问题？
2. 一个 microbenchmark 有哪些常见陷阱？至少说出五种并给出对策。
3. 什么是预热？为什么冷启动的数据不能代表稳定态性能？
4. Google Benchmark 的 `DoNotOptimize` 与 `ClobberMemory` 分别解决什么问题？
5. `perf stat`、`perf record` 与火焰图分别适合回答什么问题？
6. callgrind 与 perf 的测量方式有什么不同？各自适合什么场景？
7. 如何设计一次可信的 A/B 对比？需要控制哪些变量、报告哪些统计量？
8. 优化上线前应该准备哪些回退与回归手段？如何定义「优化成功」？
