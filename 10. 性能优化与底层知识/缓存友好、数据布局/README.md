> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 缓存友好、数据布局

## 一、定位与解决的问题

现代 CPU 的算力与内存速度差距越拉越大：L1 命中约 4~5 个周期，L3 约 30~50 个周期，而 DRAM 访问要 100~300 个周期（约是算术指令的百倍）。CPU 靠多级缓存（cache）弥合这个鸿沟，而缓存以 **缓存行（cache line，通常 64 字节）** 为单位搬运数据。这意味着程序真正该关心的不是「读了多少字节」，而是「这些字节在内存里是否相邻、是否被重复访问」——**数据布局决定了每个缓存行里有多少有用数据**。

两个基本概念支撑一切优化：时间局部性（短时间重复访问同一数据，数据留在 cache 里）和空间局部性（访问某地址后，其邻近地址很可能被访问，整行已被搬入）。顺序遍历天然对两者都友好，还能触发硬件预取器（prefetcher）提前把后续行搬进来；随机访问则几乎每一步都可能 miss，再快的算法也会被内存拖垮。所以「数据结构选型」在性能上往往比「循环里少一条指令」重要一个量级。

布局优化的核心手段是让**访问模式与内存布局对齐**：AoS 与 SoA 的取舍、行优先与列优先的遍历顺序、结构体成员的排列与填充、热字段与冷字段的拆分。多线程下还要额外注意伪共享（false sharing）：两个线程写同一缓存行中的不同变量，会因缓存行一致性协议导致行在核心间来回失效，性能可能下降数倍，而代码看上去毫无共享。本文的每个结论都应在真实负载上用测量确认（见「性能测试与剖析」）。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 缓存层次 | L1 约 32~48KB/4~5 周期，L2 约 1MB/10~20 周期，L3 数十 MB/30~50 周期，DRAM 100~300 周期 | 优化的目标是减少 DRAM 访问、提高每行有效数据 |
| 缓存行 | cache 与内存间搬运的最小单位，通常 64 字节 | 读 1 字节也会搬整行；布局决定行内利用率 |
| 时间/空间局部性 | 重复访问同一数据 / 访问相邻地址 | 按内存顺序遍历同时满足两者 |
| 顺序 vs 随机访问 | 顺序可被预取器识别并摊薄延迟 | 随机访问每步都可能 miss，链表遍历是典型 |
| AoS（Array of Structs） | 每个对象的字段连续存放，对象之间也连续 | 一次访问通常需要全部字段时合适 |
| SoA（Struct of Arrays） | 每种字段各自组成连续数组 | 只访问少数字段时省带宽，且利于向量化 |
| 行优先 / 列优先 | C++ 多维数组按行连续存放（行优先） | 内层循环应走最后一维，保证连续地址 |
| 伪共享 | 多线程写同一缓存行中的不同变量，导致行反复失效 | 用填充/`alignas` 分离，或先局部累加再合并 |
| 对齐与填充 | 编译器按成员对齐要求在成员间插入 padding | 成员按大小降序排列常可减少 padding |
| 硬件/显式预取 | 预取器按步长预测；`__builtin_prefetch` 可手动提示 | 顺序访问已自动预取，手动预取多用于间接访问 |
| 分支预测 | CPU 预测分支走向，失败有 15~20 周期惩罚 | 排序后处理、无分支写法可减少预测失败 |

## 三、语法速查

```cpp
#include <atomic>
#include <cstddef>
#include <new>

// 1. 破坏性干扰尺寸（C++17，实现定义，通常等于 64 字节缓存行）
constexpr std::size_t kLine = std::hardware_destructive_interference_size;

// 2. 避免伪共享：高频写的变量各自占一条缓存行
struct alignas(std::hardware_destructive_interference_size) PaddedCounter {
    std::atomic<long long> value{0};
};

// 3. 成员顺序决定填充
struct Bad  { char c; int i; char d; };   // 常为 12 字节（含 6 字节 padding）
struct Good { int i; char c; char d; };   // 常为 8 字节

// 4. 拆分热/冷字段：每帧都读的放一起，偶尔用的拆出去
struct Hot  { float x, y, z; };           // 位置：热
struct Cold { float vx, vy, vz; };        // 速度：冷

// 5. 行优先遍历：内层循环走最后一维（连续地址）
for (int i = 0; i < rows; ++i)
    for (int j = 0; j < cols; ++j) sum += a[i * cols + j];   // 连续，快
// 列优先遍历：跨行跳 cols 个元素，几乎每步都 miss
for (int j = 0; j < cols; ++j)
    for (int i = 0; i < rows; ++i) sum += a[i * cols + j];   // 跨步，慢

// 6. 显式预取（GCC/Clang 扩展；MSVC 无对应内置，通常依赖硬件预取）
__builtin_prefetch(&a[i + 64], 0 /*读*/, 3 /*高局部性*/);
```

## 四、代码示例

### 示例 1：顺序遍历 vs 随机遍历

```cpp
#include <algorithm>
#include <chrono>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>

int main() {
    constexpr int N = 8'000'000;                 // 约 32MB，超出多数 L3
    std::vector<int> v(N);
    std::iota(v.begin(), v.end(), 0);
    std::vector<int> idx(N);
    std::iota(idx.begin(), idx.end(), 0);
    std::mt19937 rng(42);
    std::shuffle(idx.begin(), idx.end(), rng);

    auto bench = [&](bool random) {
        auto t0 = std::chrono::steady_clock::now();
        long long s = 0;
        for (int i = 0; i < N; ++i) s += v[random ? idx[i] : i];
        auto t1 = std::chrono::steady_clock::now();
        std::cout << (random ? "random" : "linear") << ": " << s << "  "
                  << std::chrono::duration<double, std::milli>(t1 - t0).count()
                  << " ms\n";
    };
    bench(false);
    bench(true);
    // 示意输出（机器相关）：linear 约 10~30ms，random 约 100~300ms
}
```

**要点**：同样访问 N 个 `int`、同样 O(n)，随机访问慢数倍到十倍，因为几乎每个元素都触发一次 DRAM 访问。这解释了「数组优于链表」「排序后再查询」的底层原因：把访问变成顺序的。

### 示例 2：AoS 与 SoA——只访问部分字段时 SoA 更快

```cpp
#include <chrono>
#include <iostream>
#include <vector>

struct ParticleAoS { float x, y, z, vx, vy, vz; };

int main() {
    constexpr int N = 1'000'000;
    std::vector<ParticleAoS> aos(N);                          // 每对象 24 字节
    std::vector<float> sx(N), sy(N), sz(N), svx(N), svy(N), svz(N);

    auto bench = [](auto&& f) {
        auto t0 = std::chrono::steady_clock::now();
        f();
        return std::chrono::duration<double, std::milli>(
                   std::chrono::steady_clock::now() - t0).count();
    };

    // 只更新 x（热字段占 1/6）：AoS 仍要把整条 24 字节结构拉进 cache
    double t_aos = bench([&] { for (auto& p : aos) p.x += 1.0f; });
    double t_soa = bench([&] { for (int i = 0; i < N; ++i) sx[i] += 1.0f; });

    std::cout << "AoS=" << t_aos << "ms SoA=" << t_soa << "ms\n";
    // 只碰 1/6 数据时 SoA 有效带宽约高数倍；若六个字段都要用，差距很小
}
```

**要点**：SoA 不是无条件更优。如果每次操作本就需要全部字段，AoS 的「一次预取拿齐一个对象全部数据」反而更好。取舍依据是**每次运算实际触及哪些字段、字段之间是否总是同时使用**。

### 示例 3：伪共享——两个线程写同一缓存行

```cpp
#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>

struct Packed { std::atomic<long long> a{0}, b{0}; };       // 相邻，可能同一行
struct alignas(64) Padded { std::atomic<long long> v{0}; }; // 每个独占一行

int main() {
    constexpr int ITER = 30'000'000;

    auto run = [](std::atomic<long long>& a, std::atomic<long long>& b) {
        auto t0 = std::chrono::steady_clock::now();
        std::thread t1([&] { for (int i = 0; i < ITER; ++i) a.fetch_add(1, std::memory_order_relaxed); });
        std::thread t2([&] { for (int i = 0; i < ITER; ++i) b.fetch_add(1, std::memory_order_relaxed); });
        t1.join();
        t2.join();
        return std::chrono::duration<double, std::milli>(
                   std::chrono::steady_clock::now() - t0).count();
    };

    Packed packed;
    Padded p1, p2;
    std::cout << "packed=" << run(packed.a, packed.b) << "ms\n";
    std::cout << "padded=" << run(p1.v, p2.v) << "ms\n";
    // 示意：packed 常比 padded 慢 2~10 倍（取决于核心数），且核越多越明显
}
```

**要点**：两个线程没有逻辑共享，却因变量落在同一缓存行而产生物理共享。修复方式：`alignas(64)` 填充、把变量分到不同数组、或让每个线程写自己的 `thread_local` 副本最后汇总。注意 `memory_order_relaxed` 不消除伪共享，伪共享是缓存协议层面的问题。

### 示例 4：结构体填充分与紧凑布局

```cpp
#include <cstddef>
#include <iostream>

struct Bad  { char c; int i; char d; };   // char + pad + int + char + pad
struct Good { int i; char c; char d; };   // int + char + char + pad

int main() {
    std::cout << "sizeof(Bad)=" << sizeof(Bad)
              << " sizeof(Good)=" << sizeof(Good) << '\n';
    std::cout << "offsetof(Bad, i)=" << offsetof(Bad, i)
              << " offsetof(Good, i)=" << offsetof(Good, i) << '\n';
    // 典型 64 位平台：Bad=12，Good=8；每 64 字节缓存行
    // Bad 只能放 5 个对象，Good 能放 8 个，遍历时 miss 次数相差 60%
}
```

**要点**：`offsetof` 只对标准布局类型有定义，上面的结构体满足标准布局。成员按「大 → 小」排列通常能把填充压到最少；数组场景下 `sizeof` 的差距会直接转化为缓存行容纳对象数的差距，从而影响遍历性能。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 认为缓存只影响常数、不重要 | 一次 DRAM miss 相当于数百条指令，常数因子可能主导结果 | 把访问模式纳入数据结构与算法选型 |
| 在 AoS 上只读少量字段 | 每行缓存大部分数据用不上，有效带宽浪费 | 热/冷字段拆分，或改 SoA |
| 多线程分别写相邻变量 | 同一缓存行反复失效（伪共享） | 填充到独立缓存行，或线程本地累加后合并 |
| 二维数组内层循环走行下标 | 跨步访问，每步都可能 miss | 内层循环走最后一维（连续地址） |
| 按「链表插入 O(1)」选链表 | 节点在堆上分散，遍历几乎全是随机访问 | 顺序遍历为主时优先 `vector`/扁平数组 |
| 硬编码缓存行 64 字节 | 平台相关，部分 ARM 为 128 字节 | 用 `std::hardware_destructive_interference_size` 或配置化 |
| 盲目 SoA 化 | 全字段一起用时 AoS 的预取更高效 | 按实际字段使用模式取舍并测量 |
| 过度对齐与填充 | 结构体变大，浪费内存与带宽 | 只在高频并发写入或向量化场景对齐 |

## 六、与其他主题的关系

- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——对象大小、对齐与堆分配布局是本文布局优化的基础。
- **前置**：[时间、空间复杂度](../时间、空间复杂度/README.md)——先用量级排除方向，再用缓存解释常数因子。
- **延伸**：[拷贝开销与移动优化](../拷贝开销与移动优化/README.md)——拷贝的代价本质上是搬多少字节、访问是否连续。
- **延伸**：[对象模型、虚函数表](../对象模型、虚函数表/README.md)——对象大小与 vptr 决定每条缓存行能放多少对象。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——伪共享与锁竞争是并发场景下的缓存问题。
- **延伸**：[性能测试与剖析](../性能测试与剖析/README.md)——布局改动必须用可复现的测量验证。

## 七、自测与面试追问

1. 为什么说「顺序访问 `vector` 比随机访问链表快一个数量级」？请从缓存行与预取两个角度解释。
2. 什么是伪共享？两个线程写不同变量为什么还会互相影响？给出至少三种修复方式。
3. AoS 与 SoA 各自适合什么场景？如果一次运算用到全部字段，应该选哪个？
4. C++ 的二维数组为什么是行优先？如果把内层循环写反了，会发生什么？
5. `std::hardware_destructive_interference_size` 的作用是什么？为什么它标注为实现定义？
6. 结构体的成员顺序如何影响 `sizeof`？应该如何排列成员以减少填充？
7. 什么是数据布局重构？请描述一次把 AoS 改为 SoA 的完整步骤与验证方法。
8. 分支预测失败为什么有开销？有哪些写法可以减少失败（排序、无分支编程）？
