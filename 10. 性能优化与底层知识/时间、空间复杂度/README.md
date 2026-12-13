> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 时间、空间复杂度

## 一、定位与解决的问题

复杂度分析是性能工作的第一道过滤器：它回答**「输入规模 n 增长时，代价按什么趋势增长」**，而不是「这段代码快多少纳秒」。动手优化前先用复杂度判断值不值得改：把 O(n²) 换成 O(n log n)，收益来自量级；在 O(n) 循环里抠指令，收益来自常数因子。两件事的投入产出比完全不同，量级错了，常数优化再漂亮也救不回来。

渐近记号刻意丢掉常数与低阶项，这正是它能**排除错误优化方向**的原因：O(n log n) 与 O(n²) 在 n 足够大时必然分胜负，与语言、编译器、机器无关。反过来也要清醒：n 很小时常数因子可能翻盘，而且现代 CPU 上一次 cache miss 的代价可以是几十次算术运算，内存访问模式糟糕的 O(n) 可能输给内存连续的 O(n log n)。**大 O 决定方向，测量决定收益**。

均摊复杂度（amortized complexity）是连接渐近模型与真实实现的桥梁：`std::vector::push_back` 单次最坏 O(n)，但连续 n 次的总代价是 O(n)，摊还到每次是 O(1)。工程上大量「平时很快、偶尔卡一下」的现象都能用均摊解释，看到延迟毛刺时应先怀疑扩容、批量重建这类偶发高代价操作。空间复杂度也不能只算容器元素：递归栈、临时缓冲、哈希表负载因子、内存池预分配、预计算表都要计入。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| O / Θ / Ω | 上界、紧确界、下界，描述 n→∞ 时的增长阶 | 工程口语中的「O(n)」通常指上界，讨论时说明是最坏还是平均 |
| 最坏 / 平均 / 均摊 | 最坏是单次上界；平均依赖输入分布；均摊是总代价除以操作次数 | 实时系统盯最坏，交互系统盯平均与 P99 |
| 均摊复杂度 | 把偶发的高代价操作分摊到连续多次操作上 | `push_back` 扩容是典型；均摊 O(1) ≠ 每次 O(1) |
| 常数因子 | 渐近记号忽略的系数，由指令数、cache miss、分配次数决定 | n 较小时常数因子常是决定性因素 |
| 内存层次 | 寄存器 / L1 / L2 / L3 / DRAM 的延迟相差数量级 | 复杂度相同的代码可能差 10 倍以上 |
| 空间复杂度 | 除输入输出外的辅助空间，含递归栈与临时对象 | 深度为 n 的递归即 O(n) 栈空间 |
| 递归树 / 主定理 | 分析 T(n)=aT(n/b)+f(n) 的工具 | 归并排序 T(n)=2T(n/2)+O(n) → O(n log n) |
| 摊还分析三法 | 聚合分析、记账法、势能法 | 面试高频：证明 `push_back` 均摊 O(1) |
| 空间换时间 | 预计算表、前缀和、缓存、索引 | 换来查询 O(1)，付出内存与构建成本 |

## 三、语法速查

```cpp
// 常见复杂度（n 为输入规模，均指上界/平均）
// O(1)       : 数组下标、哈希表平均查找、栈/队列出入、交换
// O(log n)   : 二分查找、平衡树查找、堆插入/删除
// O(n)       : 顺序遍历、构建前缀和、计数排序
// O(n log n) : 归并/堆/快速排序（平均）、排序后双指针
// O(n^2)     : 双层循环、冒泡/插入排序、朴素字符串匹配
// O(2^n)     : 子集枚举、朴素递归 Fibonacci；O(n!)：全排列

// 1. 数循环层数与每层规模，是最快的估算方式
for (int i = 0; i < n; ++i)        // n 次
    for (int j = 0; j < n; ++j)    // 每次内层 n 次
        sum += a[i] * b[j];        // 总计 O(n^2)

for (int len = 1; len < n; len *= 2)  // log2(n) 轮
    for (int i = 0; i < n; ++i)       // 每轮 n 次
        work(i);                      // 总计 O(n log n)

// 2. 由递归式推复杂度
// T(n)=T(n/2)+O(1)  → O(log n)   二分查找
// T(n)=T(n-1)+O(1)  → O(n)       线性递归（栈空间 O(n)）
// T(n)=2T(n/2)+O(n) → O(n log n) 归并排序
// T(n)=2T(n-1)+O(1) → O(2^n)     朴素 Fibonacci

// 3. 均摊：vector 容量按几何级数增长，n 次插入总搬移量 < 2n
//    故 push_back 单次均摊 O(1)；reserve 可消除扩容

// 4. 空间换时间：前缀和将区间求和从 O(n) 降到 O(1)（见示例 4）
```

## 四、代码示例

### 示例 1：均摊 O(1)——统计 `push_back` 的扩容与搬移

```cpp
#include <cstddef>
#include <iostream>
#include <vector>

int main() {
    constexpr int N = 1'000'000;
    std::vector<int> v;
    std::size_t reallocations = 0, moved = 0;
    for (int i = 0; i < N; ++i) {
        if (v.size() == v.capacity()) {          // 本次插入将触发扩容
            ++reallocations;
            moved += v.size();                   // 扩容需搬移已有元素
        }
        v.push_back(i);
    }
    std::cout << "size=" << v.size() << " capacity=" << v.capacity()
              << " reallocations=" << reallocations << " moved=" << moved << '\n';
    // libstdc++（2 倍增长）实测：reallocations=21，moved=1048575 < 2N
}
```

**要点**：均摊 O(1) 依赖「容量按几何级数增长」。若每次只加 1 的容量，总搬移量退化为 O(n²)。增长因子由实现决定（libstdc++/MSVC 约 2 倍，libc++ 约 1.5 倍），不要依赖具体数值。

### 示例 2：二分查找 O(log n) 与线性查找 O(n)

```cpp
#include <iostream>
#include <vector>

int main() {
    constexpr int N = 1 << 20;                  // 1,048,576
    std::vector<int> v(N);
    for (int i = 0; i < N; ++i) v[i] = i;
    const int target = N - 1;

    long long linear = 0;
    for (int x : v) { ++linear; if (x == target) break; }

    long long binary = 0;
    int lo = 0, hi = N;                         // 在 [lo, hi) 中查找
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;           // 防溢出写法
        ++binary;
        if (v[mid] < target) lo = mid + 1;
        else                 hi = mid;
    }
    std::cout << "linear=" << linear << " binary=" << binary << '\n';  // 1048576 / 20
}
```

**要点**：`std::lower_bound` / `std::upper_bound` 即同一算法，要求区间有序。有序数据上二分把百万级查询降到 20 次比较；若需要频繁插入删除，应改用平衡树或哈希表。

### 示例 3：递归复杂度——朴素 Fibonacci 与记忆化

```cpp
#include <iostream>
#include <vector>

long long g_naive_calls = 0;

long long fibNaive(int n) {
    ++g_naive_calls;
    return n < 2 ? n : fibNaive(n - 1) + fibNaive(n - 2);
}

// 记忆化：时间 O(n)、空间 O(n)，memo[i] == -1 表示尚未计算
long long fibMemo(int n, std::vector<long long>& memo, long long& computed) {
    if (n < 2) return n;
    if (memo[n] != -1) return memo[n];
    ++computed;
    return memo[n] = fibMemo(n - 1, memo, computed) + fibMemo(n - 2, memo, computed);
}

int main() {
    constexpr int n = 30;
    std::vector<long long> memo(n + 1, -1);
    long long computed = 0;
    std::cout << "naive=" << fibNaive(n) << " calls=" << g_naive_calls << '\n';
    std::cout << "memo=" << fibMemo(n, memo, computed)
              << " computed=" << computed << '\n';
    // 朴素调用约 2.7×10^6 次（O(2^n)）；记忆化只真正计算 29 个数（O(n)）
}
```

**要点**：递推式 T(n)=T(n-1)+T(n-2)+O(1) 的解是 O(2ⁿ)；记忆化用 O(n) 数组消掉重复子问题。这是「空间换时间」的最小样本，也是动态规划的核心思想。

### 示例 4：空间换时间——前缀和把区间和降到 O(1)

```cpp
#include <iostream>
#include <vector>

int main() {
    constexpr int N = 1'000'000, Q = 100;
    std::vector<int> a(N);
    for (int i = 0; i < N; ++i) a[i] = i % 100;

    long long naive = 0, naive_sum = 0;          // 现场累加：每次 O(n)
    for (int q = 0; q < Q; ++q)
        for (int i = q; i < q + N / 2; ++i) { ++naive; naive_sum += a[i]; }

    std::vector<long long> prefix(N + 1, 0);     // 预处理 O(n)，查询 O(1)
    for (int i = 0; i < N; ++i) prefix[i + 1] = prefix[i] + a[i];
    long long fast = N, fast_sum = 0;
    for (int q = 0; q < Q; ++q) { ++fast; fast_sum += prefix[q + N / 2] - prefix[q]; }

    std::cout << "naive_ops=" << naive << " fast_ops=" << fast << '\n';
    std::cout << "sums equal: " << (naive_sum == fast_sum) << '\n';
    // naive=5×10^7，fast=10^6+100；代价是多一列 long long 前缀数组
}
```

**要点**：空间换时间要计入构建成本 O(n) 与额外内存；只有查询次数足够多时摊销才划算。静态数据、频繁区间查询（统计、图像积分图）是经典场景。

### 示例 5：用复杂度排除错误方向——两数之和

```cpp
#include <iostream>
#include <unordered_set>
#include <vector>

bool twoSumQuadratic(const std::vector<int>& a, int target, long long& steps) {
    steps = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        for (std::size_t j = i + 1; j < a.size(); ++j) {
            ++steps;
            if (a[i] + a[j] == target) return true;
        }
    return false;
}

bool twoSumLinear(const std::vector<int>& a, int target, long long& steps) {
    steps = 0;
    std::unordered_set<int> seen;
    for (int x : a) {
        ++steps;
        if (seen.count(target - x)) return true;
        seen.insert(x);
    }
    return false;
}

int main() {
    constexpr int N = 20000;
    std::vector<int> a(N);
    for (int i = 0; i < N; ++i) a[i] = i;
    const int target = -1;                       // 不存在，保证走完全部比较
    long long steps = 0;
    std::cout << "quadratic: " << twoSumQuadratic(a, target, steps)
              << " steps=" << steps << '\n';
    std::cout << "linear:    " << twoSumLinear(a, target, steps)
              << " steps=" << steps << '\n';
    // 暴力约 n(n-1)/2 ≈ 2×10^8 次比较；哈希一次遍历约 2×10^4 次探测
}
```

**要点**：先看量级再谈常数。n=20000 时暴力已是 2 亿次比较，即便每次 1ns 也要零点几秒；哈希把「找配对」降到平均 O(n)。这不需要 benchmark 就能下结论——**复杂度负责筛选，测量负责确认**。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用大 O 判断「能快多少」 | 渐近记号丢弃常数，实际耗时由指令、cache、分配决定 | 量级用复杂度判断，收益用测量验证（见「性能测试与剖析」） |
| 忽略 n 的真实范围 | O(n²) 在 n≤32 时常比 O(n log n) 更快（无额外开销） | 按真实规模选择，小规模可用插入排序等简单实现 |
| 把均摊 O(1) 当成每次 O(1) | 扩容那一次仍是 O(n)，会造成延迟毛刺 | 延迟敏感场景提前 `reserve`，或用分段/分块结构 |
| 只分析平均情况 | 最坏或构造输入可能触发 O(n²)（哈希碰撞、快排劣化） | 明确输入分布，安全相关场景评估最坏情况 |
| 递归只算时间不算空间 | 每层递归占用栈帧，深度 O(n) 即空间 O(n) | 估算栈深，深递归改迭代或显式栈，避免栈溢出 |
| 空间换时间不计构建成本 | 预计算需要一次 O(n) 甚至 O(n log n) 的构建 | 按查询次数摊销，核对内存上限与缓存压力 |

## 六、与其他主题的关系

- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器与算法的复杂度承诺是本文速查表的依据。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——空间复杂度涉及的容量增长、对齐与递归栈。
- **延伸**：[缓存友好、数据布局](../缓存友好、数据布局/README.md)——复杂度相同的代码，常数因子由内存访问顺序决定。
- **延伸**：[拷贝开销与移动优化](../拷贝开销与移动优化/README.md)——扩容搬移是均摊成本的主要来源，移动语义降低其单价。
- **延伸**：[性能测试与剖析](../性能测试与剖析/README.md)——复杂度排除方向，测量确认收益与回归。

## 七、自测与面试追问

1. O、Θ、Ω 分别是什么含义？为什么工程里经常笼统地说「O(n log n)」？
2. `std::vector::push_back` 的均摊复杂度为什么是 O(1)？请用聚合分析和记账法各推导一次。
3. 什么情况下 O(n²) 算法会战胜 O(n log n) 算法？请给出具体场景和理由。
4. 朴素递归求 Fibonacci 的复杂度是多少？如何从递推式推导？记忆化后时间与空间复杂度分别是什么？
5. 归并排序为什么是 O(n log n)？它的空间复杂度是多少，额外空间花在哪里？
6. 哈希表查找的「平均 O(1)」在什么条件下成立？最坏情况是什么？
7. 缓存 miss 会如何改变「复杂度更优算法更快」这一结论？这对优化顺序有什么启示？
