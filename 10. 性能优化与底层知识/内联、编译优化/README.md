> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 内联、编译优化

## 一、定位与解决的问题

同一份 C++ 源码，在 `-O0` 与 `-O3`、单编译单元与 LTO（Link Time Optimization）下生成的机器码性能可能相差数倍。原因不是「编译器会魔法」，而是优化器长期运行在**保守假设**之上：它不能改变可观察行为，也不能跨越它看不到的边界。理解它能做什么、需要什么信息，比手工微优化更有价值——你写好代码，剩下的大量工作由优化器完成。

**内联（inlining）是绝大多数优化的前提**。函数边界一旦打开，常量传播、死代码消除、循环展开、向量化（vectorization）才有机会跨语句生效；反过来，调用点看不到函数体（另一编译单元、函数指针、虚函数）时，优化器只能按最坏情况生成代码。`inline` 关键字在 C++ 里的主要作用是解决 ODR（单一定义规则）与链接问题，**它只是给编译器的提示，不保证展开**；真正的内联决策由优化器按函数大小、调用频率、是否可见来做。

常见优化包括常量折叠（constant folding）、循环展开（loop unrolling）、死代码消除（dead code elimination）和自动向量化。它们的共同前提是：值在编译期已知、没有别名（aliasing）冲突、没有隐藏副作用。C++ 没有标准的 `restrict`，但 GCC/Clang/MSVC 都提供 `__restrict` 扩展；不正确使用它就是未定义行为。最后要接受取舍：优化会损失可调试性、拉长编译时间、增大二进制体积，`-O3` 也不总是比 `-O2` 快，必须用测量确认（见「性能测试与剖析」）。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `inline` 关键字 | 允许多个翻译单元出现同一函数定义，并提示内联 | 不保证展开；头文件内联函数、`constexpr` 函数常用 |
| 内联展开 | 把被调函数体直接插入调用点 | 消除调用开销，使后续优化可见；代价是代码膨胀与 i-cache 压力 |
| `constexpr` / `consteval` | 编译期求值能力；`consteval`（C++20）强制编译期 | 把计算前移到编译期，减少运行时开销 |
| 常量折叠 | 编译期算出常量表达式的结果 | 需要值已知且无副作用，`constexpr` 变量是关键 |
| 循环展开 | 减少循环控制开销、增加指令级并行 | 由优化器决定，`-O3` 更激进，可能增大代码体积 |
| 死代码消除 | 删除不可达或无副作用的代码 | 依赖优化器看到完整调用链与常量条件 |
| LTO | 链接期跨翻译单元优化 | 突破单 TU 内联限制，代价是链接更慢、构建更复杂 |
| 优化级别 | `-O0`/`-O1`/`-O2`/`-O3`/`-Os`（MSVC：`/Od`、`/O1`、`/O2`） | 生产默认 `-O2`；`-O3` 开向量化，`-Os` 优化体积 |
| 别名假设 | 编译器假设不同类型的指针不指向同一对象 | 违反是 UB；需要时用 `__restrict` 或局部拷贝 |
| 自动向量化 | 用 SIMD 指令一次处理多个元素 | 要求连续内存、无别名、循环次数可分析、无复杂分支 |
| 优化阻碍 | 虚函数、函数指针、全局状态、`try`/异常、外部调用 | 热路径上改用 `final`、直接调用、`noexcept`、局部变量 |
| 可调试性 vs 优化 | 优化后变量被合并/删除，行号可能漂移 | Debug 用 `-O0 -g`；Release 用 `-O2 -g` 分离调试信息 |

## 三、语法速查

```cpp
// 1. inline 解决 ODR：头文件中定义函数，多处包含不会重复定义
inline int square(int x) { return x * x; }

// 2. constexpr：编译期可求值，是比 inline 更强的优化信号
constexpr int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static_assert(fib(10) == 55);          // 编译期验证

// 3. C++17 inline 变量：头文件中定义全局常量不会 ODR 冲突
inline constexpr double kPi = 3.141592653589793;

// 4. C++20 consteval：必须编译期求值，否则编译错误
// consteval int twice(int x) { return x * 2; }

// 5. 常用编译选项（GCC/Clang；MSVC 对应 /Od /O1 /O2 /Ox /GL）
// -O0 关闭优化（调试）；-O1 基础；-O2 生产默认；-O3 向量化与更激进内联
// -Os 优化体积；-flto 链接期优化；-march=native 启用本机指令集

// 6. 别名假设：告诉编译器两个指针不重叠（扩展关键字，非标准 C++）
void add(float* __restrict dst, const float* __restrict src, int n);

// 7. 禁止内联（GCC/Clang 扩展；MSVC 用 __declspec(noinline)）
// __attribute__((noinline)) int slow_helper(int x);

// 8. 观察优化结果：g++ -O2 -S 生成汇编；objdump -d 反汇编二进制
```

## 四、代码示例

### 示例 1：常量折叠与编译期查表

```cpp
#include <array>
#include <iostream>

constexpr int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

// C++14 起 constexpr 函数允许循环与局部变量，可在编译期生成整张表
constexpr std::array<int, 20> makeTable() {
    std::array<int, 20> t{};
    t[0] = 0;
    t[1] = 1;
    for (int i = 2; i < 20; ++i) t[i] = t[i - 1] + t[i - 2];
    return t;
}

constexpr auto kTable = makeTable();
static_assert(kTable[10] == 55);           // 编译期已算出
static_assert(fib(20) == 6765);

int main() {
    long long sum = 0;
    for (int i = 0; i < 1'000'000; ++i) sum += kTable[i % 20];  // 运行时只剩查表
    std::cout << sum << ' ' << fib(20) << '\n';
}
```

**要点**：编译器把 `makeTable()` 与 `fib(20)` 在编译期求值，运行时不再有循环计算。把不依赖输入的计算改成 `constexpr` 是最稳的优化之一：零运行时成本，且 `static_assert` 可在编译期抓错。注意 `constexpr` 函数在参数非编译期已知时也能在运行时执行。

### 示例 2：函数指针阻止内联

```cpp
#include <chrono>
#include <iostream>
#include <vector>

int add_one(int x) { return x + 1; }

int main() {
    constexpr int N = 1 << 22;
    std::vector<int> in(N), out(N);
    for (int i = 0; i < N; ++i) in[i] = i;

    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) out[i] = add_one(in[i]);   // 可内联、可向量化
    auto t1 = std::chrono::steady_clock::now();

    int (*fp)(int) = add_one;                              // 函数指针：目标不可见
    for (int i = 0; i < N; ++i) out[i] = fp(in[i]);        // 间接调用，不能内联
    auto t2 = std::chrono::steady_clock::now();

    std::cout << "direct=" << std::chrono::duration<double, std::milli>(t1 - t0).count()
              << "ms  pointer=" << std::chrono::duration<double, std::milli>(t2 - t1).count()
              << "ms  check=" << out[N - 1] << '\n';
    // 示意：函数指针版本通常慢数倍，且无法向量化
}
```

**要点**：函数指针、`std::function`、回调接口会让调用目标在编译期不可见，内联与向量化都失效。热路径上若必须用回调，可考虑模板参数（编译期绑定）、`final` 去虚化、或把调用点搬进泛型代码。

### 示例 3：指针别名阻止向量化（`__restrict`）

```cpp
#include <chrono>
#include <iostream>
#include <vector>

// 编译器不知道 a 与 b 是否重叠，必须按顺序执行每次读写
void add_scalar(float* a, const float* b, int n) {
    for (int i = 0; i < n; ++i) a[i] += b[i];
}

// 扩展关键字：承诺 a 与 b 不重叠，于是可向量化（GCC/Clang/MSVC 均支持）
void add_restrict(float* __restrict a, const float* __restrict b, int n) {
    for (int i = 0; i < n; ++i) a[i] += b[i];
}

int main() {
    constexpr int N = 1 << 24;
    std::vector<float> a(N, 1.0f), b(N, 2.0f);

    auto t0 = std::chrono::steady_clock::now();
    add_scalar(a.data(), b.data(), N);
    auto t1 = std::chrono::steady_clock::now();
    add_restrict(a.data(), b.data(), N);
    auto t2 = std::chrono::steady_clock::now();

    std::cout << "scalar=" << std::chrono::duration<double, std::milli>(t1 - t0).count()
              << "ms  restrict=" << std::chrono::duration<double, std::milli>(t2 - t1).count()
              << "ms  a[0]=" << a[0] << '\n';
    // -O2/-O3 下 restrict 版本通常快 2~4 倍（AVX2 一次处理 8 个 float）
}
```

**要点**：严格别名（strict aliasing）与指针重叠是编译器最保守的地方。`__restrict` 不是标准 C++，是各编译器的扩展，且**一旦违反承诺（指针确实重叠）就是未定义行为**。需要可移植时，先把 `b` 拷到局部临时数组再计算，或改用 `std::memcpy`/`std::valarray` 等明确语义的接口。

### 示例 4：虚函数调用与去虚化

```cpp
#include <chrono>
#include <iostream>
#include <memory>

struct Base {
    virtual ~Base() = default;
    virtual int compute(int x) const { return x + 1; }
};

struct Derived final : Base {
    int compute(int x) const override { return x + 2; }
};

int main() {
    constexpr int N = 50'000'000;
    Base* p = new Derived;
    Derived d;
    long long s1 = 0, s2 = 0;

    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < N; ++i) s1 += p->compute(i);   // 间接跳转，通常不能内联
    auto t1 = std::chrono::steady_clock::now();

    for (int i = 0; i < N; ++i) s2 += d.compute(i);    // 目标可见，可内联
    auto t2 = std::chrono::steady_clock::now();

    std::cout << "virtual=" << std::chrono::duration<double, std::milli>(t1 - t0).count()
              << "ms  direct=" << std::chrono::duration<double, std::milli>(t2 - t1).count()
              << "ms  " << s1 << ' ' << s2 << '\n';
    delete p;
    // 示意：-O2 下直接调用可能比虚调用快数倍；final 有助于去虚化
}
```

**要点**：虚调用本身的开销由「读 vptr → 读 vtable 项 → 间接跳转」组成，更贵的是**无法内联**带来的连锁效应（常量传播、向量化全部失效）。把类标 `final`、在已知具体类型的路径上直接调用、或改用 CRTP/`std::variant` + `visit`，都可能让优化器去虚化。注意 `-O2` 可能对上述代码做推测性去虚化，因此测量前应确认实际生成的代码。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 以为 `inline` 保证内联 | `inline` 主要解决 ODR，展开由优化器决定 | 把小热函数放头文件/同一 TU，或开 LTO |
| 在 `-O0` 下评估性能 | `-O0` 不内联、不向量化，结论完全失真 | 用 `-O2`/`-O3` 测 Release 行为 |
| 依赖「恰好能跑」的未定义行为 | 开优化后 UB 的表现可能变化 | 消除 UB，用 `-fsanitize=undefined` 检查 |
| 违反严格别名规则 | 编译器假设不同类型的指针不重叠 | 用 `memcpy`/`char*`/`union` 正确访问，或关闭该假设（不推荐） |
| 滥用 `__restrict` | 指针实际重叠时属于 UB | 确认不重叠才使用；可移植代码改用局部拷贝 |
| 给小函数强行加 `always_inline` | 代码膨胀、i-cache 压力，反而变慢 | 只对极热的小函数考虑，并用基准验证 |
| 依赖全局状态与单例 | 阻碍常量传播、重排与缓存 | 传参或依赖注入，热路径用局部变量 |
| 只开 `-O3` 不做测量 | `-O3` 不一定更快，可能增大体积与编译时间 | A/B 基准对比，同时关注二进制体积 |

## 六、与其他主题的关系

- **前置**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——编译流程、优化选项、构建配置与调试信息。
- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——`inline`、`constexpr`、函数与链接的基本规则。
- **前置**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——模板实例化在编译期完成，天然适合内联与静态派发。
- **延伸**：[对象模型、虚函数表](../对象模型、虚函数表/README.md)——虚函数为何阻碍内联、去虚化有哪些途径。
- **延伸**：[缓存友好、数据布局](../缓存友好、数据布局/README.md)——内联与向量化同时影响 i-cache 和数据 cache 行为。
- **延伸**：[性能测试与剖析](../性能测试与剖析/README.md)——编译选项与内联改动必须用可复现测量验证。

## 七、自测与面试追问

1. `inline` 在 C++ 中的确切语义是什么？为什么头文件里的函数定义要加 `inline`？
2. 内联为什么是常量传播、向量化等优化的前提？内联的代价是什么？
3. `constexpr` 与 `consteval` 有什么区别？各举一个适合的场景。
4. 编译器在什么情况下无法内联一个调用？至少说出四种原因。
5. 什么是严格别名规则？`__restrict` 与它是什么关系？违反了会怎样？
6. 虚函数调用比直接调用多了哪些步骤？`final`、CRTP、`std::variant` 各自如何帮助去虚化？
7. 为什么 `-O3` 不一定比 `-O2` 快？应该从哪些指标判断该用哪个优化级别？
8. 在需要调试 Release 程序时，如何兼顾优化与可调试性？
