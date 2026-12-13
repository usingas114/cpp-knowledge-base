> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# concepts 与约束（C++20）

## 一、定位与解决的问题

在 C++20 之前，模板对类型的要求只存在于文档和「实例化失败时那一屏错误信息」里。`std::sort` 要求随机访问迭代器、`std::vector` 要求可拷贝或可移动——这些约束无法写进签名，只能靠 SFINAE 在重载决议时隐式表达，报错信息动辄几百行。**concepts（概念）**把约束提升为一等公民：用 `concept` 定义「一个类型需要满足什么」，用 `requires` 子句把它写在模板签名上，约束不满足时编译器直接告诉你「T 不满足 Integral」而不是展开整个实例化栈。

concept 的能力不止「检查」：约束之间存在**偏序（subsumption）**，编译器可以据此在多个重载中选择「约束更强」的那个，这让泛型接口的分派变得声明式、可组合。标准库在 C++20 提供了大量现成 concept：`std::integral`、`std::same_as`、`std::convertible_to`、`std::invocable`，以及 `<ranges>` 中的 `std::ranges::range`、`sized_range`、`random_access_range` 等。本篇示例需 C++20 编译器（GCC 10+ / Clang 12+ / MSVC 19.30+，选项 `-std=c++20`）。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `concept` | 命名的编译期布尔约束 | `template <typename T> concept C = ...;`，可组合、可复用 |
| requires 子句 | 把约束挂在模板上的语法 | 可放在模板头之后、函数声明之后，或写成缩写形式 |
| requires 表达式 | 描述「哪些表达式/类型必须合法」 | 四种要求：简单要求、类型要求、复合要求、嵌套要求 |
| 简单要求 | `requires(T t) { t.foo(); }` | 只检查表达式是否可通过编译 |
| 类型要求 | `requires { typename T::value_type; }` | 检查嵌套类型 / 别名模板存在 |
| 复合要求 | `{ expr } noexcept -> Concept` | 同时检查表达式合法、`noexcept`、返回类型满足概念 |
| 嵌套要求 | requires 表达式内的 `requires C<T>;` | 在已有要求基础上追加子约束 |
| 约束（constraint） | 由 concept / 表达式组成的布尔条件 | 支持 `&&`、`\|\|`、`!`；`&&` 的合取参与偏序 |
| 约束偏序 | 更「强」的约束在重载中优先 | 仅当原子约束可比较（合取包含关系）时成立 |
| 标准 concept | `std::integral`、`same_as`、`convertible_to`、`invocable` | 位于 `<concepts>`，优先复用而非重复造轮子 |
| ranges concept | `range`、`sized_range`、`random_access_range`、`view` 等 | 定义在 `<ranges>`，是 C++20 算法库的基础 |
| `constexpr if` 与约束 | 约束筛选「接口是否可用」，`if constexpr` 选择「实现分支」 | 二者解决不同问题，常配合使用 |

## 三、语法速查

```cpp
#include <concepts>
#include <ranges>

// 1. 基于 type traits 定义 concept
template <typename T> concept Integral = std::is_integral_v<T>;

// 2. 基于 requires 表达式定义 concept（复合要求）
template <typename T>
concept Addable = requires(T a, T b) { { a + b } -> std::convertible_to<T>; };

// 3. 三种使用方式
template <Integral T> T twice(T v);                        // 简写模板参数
template <typename T> requires Integral<T> T thrice(T v);  // requires 子句
auto quadruple(Integral auto v) { return v * 4; }          // 缩写函数模板

// 4. 约束的组合与偏序：更受约束的重载优先
template <std::ranges::range R> void show(const R&);                              // 较弱
template <std::ranges::range R> requires std::ranges::sized_range<R> void show(const R&);  // 更强

// 5. 受约束的类模板与成员函数
template <std::ranges::range R> class View { R& r_; };
template <typename T> struct Box {
    void print() requires requires(T t) { t.size(); } { /* ... */ }
};
```

## 四、代码示例

### 示例 1：定义 concept 的三种使用形式

```cpp
#include <concepts>
#include <iostream>
#include <type_traits>

// 1) 基于 type traits 定义 concept
template <typename T>
concept Integral = std::is_integral_v<T>;

// 2) 基于 requires 表达式定义 concept
template <typename T>
concept Addable = requires(T a, T b) { { a + b } -> std::convertible_to<T>; };

// 三种使用方式
template <Integral T> T twice(T v) { return v + v; }                        // 简写模板参数
template <typename T> requires Integral<T> T triple(T v) { return v * 3; }  // requires 子句
auto quadruple(Integral auto v) { return v * 4; }                          // 缩写函数模板

int main() {
    std::cout << twice(3) << ' ' << triple(3) << ' ' << quadruple(3) << '\n';  // 6 9 12
    static_assert(Integral<int> && !Integral<double>);
    static_assert(Addable<int>);
    // twice(1.5);   // 编译错误：double 不满足 Integral，诊断直接点名约束
}
```

**要点**：三种写法语义等价，`template <Integral T>` 与 `requires Integral<T>` 只是位置不同，缩写形式 `Integral auto` 最简洁但不能用于复杂场合。concept 是**编译期布尔值**，可以像类型一样被 `static_assert`、被其他 concept 组合。

### 示例 2：requires 表达式的四种要求

```cpp
#include <concepts>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

// 复合要求：size() 存在，且返回值可转为 size_t
template <typename T>
concept Sized = requires(const T& t) { { t.size() } -> std::convertible_to<std::size_t>; };

// 类型要求：嵌套类型存在
template <typename T>
concept HasValueType = requires { typename T::value_type; };

// 简单要求 + 嵌套要求 + 组合
template <typename T>
concept Container = Sized<T> && HasValueType<T> && requires(T t, const T& ct) {
    t.begin();
    t.end();
    ct[0];
    requires std::same_as<decltype(t.size()), std::size_t>;   // 嵌套要求
};

template <Container C>
void dumpSize(const C& c) { std::cout << c.size() << '\n'; }

int main() {
    dumpSize(std::vector<int>{1, 2, 3});   // 3
    dumpSize(std::string("hello"));        // 5
    static_assert(!Container<int>);        // int 不满足
}
```

**要点**：requires 表达式只做**语法有效性检查**，不执行、不求值、也不检查语义（例如 `size()` 是否真的返回元素个数）。`{ expr } -> Concept` 复合要求额外检查返回类型；`typename T::X` 类型要求必须写 `typename`；嵌套要求让 requires 表达式内部还能继续组合其他 concept。

### 示例 3：标准 concept、ranges 与约束偏序

```cpp
#include <algorithm>
#include <concepts>
#include <functional>
#include <iostream>
#include <ranges>
#include <vector>

// 用标准 ranges concept 约束参数：随机访问范围
template <std::ranges::random_access_range R>
void sortDesc(R&& r) { std::ranges::sort(r, std::greater<>{}); }

// 约束偏序：更受约束的重载优先
template <typename T> concept Incrementable = requires(T t) { ++t; };
template <typename T> concept IntegralIncrementable = std::integral<T> && Incrementable<T>;

template <typename T> requires Incrementable<T>
void show(T) { std::cout << "incrementable\n"; }
template <typename T> requires IntegralIncrementable<T>
void show(T) { std::cout << "integral incrementable\n"; }

int main() {
    std::vector<int> v{3, 1, 2};
    sortDesc(v);
    for (int x : v) std::cout << x << ' ';   // 3 2 1
    std::cout << '\n';

    show(1);     // integral incrementable（约束更强，优先）
    show(1.5);   // incrementable（不满足 integral）

    static_assert(std::same_as<std::size_t, decltype(sizeof(int))>);
    static_assert(std::ranges::sized_range<std::vector<int>>);
    // sortDesc(std::list<int>{});   // 错误：list 不是 random_access_range
}
```

**要点**：标准 concept 是泛型代码的「公共词汇表」，优先复用而非自造，既能获得正确的偏序关系，也让接口更易理解。偏序只在 `&&` 合取与原子约束之间成立：`IntegralIncrementable<T>` 的约束集合包含 `Incrementable<T>`，所以更特化；`||` 组合不产生「更强」关系。

### 示例 4：concept 替代 SFINAE，并与 `if constexpr` 分工

```cpp
#include <concepts>
#include <iostream>
#include <string>
#include <type_traits>

// C++17：enable_if 放在返回类型
template <typename T>
std::enable_if_t<std::is_integral_v<T>, T> twiceOld(T v) { return v + v; }

// C++20：标准 concept 直接约束
template <std::integral T>
T twiceNew(T v) { return v + v; }

// 约束筛选「接口能否调用」；if constexpr 选择「分支实现」
template <typename T>
std::string describe(T v) {
    if constexpr (std::integral<T>) return "integral: " + std::to_string(v);
    else return "other";
}

int main() {
    std::cout << twiceOld(21) << ' ' << twiceNew(21) << '\n';  // 42 42
    std::cout << describe(1) << '\n';                          // integral: 1
    std::cout << describe(1.5) << '\n';                        // other
    // twiceNew(1.5);  // 错误：constraint not satisfied；enable_if 版本信息则长得多
}
```

**要点**：两者都实现「只接受整数」，但 concepts 的约束写在**接口声明**处，调用者读签名即可知道要求，错误信息直接指出违反的约束。**约束与 `if constexpr` 分工**：concept 决定「这个函数能否被调用」，`if constexpr` 决定「函数内部走哪个分支」；不要用 concept 做运行期条件，也不要用 `if constexpr` 去替代接口约束。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 以为 requires 表达式会检查「语义正确」 | 它只检查表达式/类型是否**合法** | 语义要求写进文档，或用 `-> Concept` 进一步约束返回类型 |
| 在 requires 子句里写非法表达式 | 约束表达式必须是合法的常量 `bool`，否则硬错误 | 用 requires 表达式包裹「探测性」表达式 |
| 用 `\|\|` 组合约束期待偏序 | 析取不形成蕴含关系，两个重载可能歧义 | 需要优先级时用 `&&` 合取或拆分 concept |
| concept 只约束了函数，没约束类成员 | 类模板本身合法即可实例化，错误延迟到成员调用 | 在成员函数上追加 `requires`，或约束整个类模板 |
| 缩写形式 `Integral auto` 用错位置 | 只能用于参数（及 `auto` 占位符） | 返回类型用 `->` 尾置约束或显式模板参数 |
| 重复实现标准 concept | 自造约束与标准库不共享偏序，接口不兼容 | 优先 `std::integral`、`std::ranges::range` 等 |
| 用 concept 做运行期分支 | concept 是编译期约束，不是条件 | 实现分支用 `if constexpr`；接口约束用 concept |
| 忘记 C++20 编译选项 | concepts 需要 `-std=c++20` 与足够新的编译器 | 确认 GCC ≥ 10 / Clang ≥ 12 / MSVC ≥ 19.30 |

## 六、与其他主题的关系

- **前置**：[SFINAE、类型萃取](../SFINAE、类型萃取/README.md)——concepts 的语义基础仍是替换与重载决议，理解 SFINAE 才能理解旧代码。
- **前置**：[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)——concept 的约束检查发生在推导与替换阶段。
- **延伸**：[模板元编程基础](../模板元编程基础/README.md)——concept 与 `if constexpr` 结合，可在编译期做类型分派与计算。
- **延伸**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——ranges、三路比较、consteval 与 concepts 共同构成现代 C++ 的抽象工具集。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——ranges 算法库全面使用 concepts 表达范围要求。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——concepts 的错误诊断质量、编译时间与编译器版本要求。

## 七、自测与面试追问

1. concept 与 SFINAE 解决的是同一个问题吗？concepts 在哪些方面更优？
2. requires 表达式有哪四种要求？分别举一个你写过的例子。
3. 什么是约束偏序（subsumption）？为什么 `A && B` 比 `A` 更受约束，而 `A || B` 不行？
4. concept 只约束了函数模板参数，实例化时为什么还会报错？错误发生在哪个阶段？
5. `std::same_as` 与 `std::convertible_to` 的区别？写一个需要「可转换为 `std::string_view`」的 concept。
6. 什么时候该用 concept，什么时候该用 `if constexpr`？能各举一个典型场景吗？
7. 如果项目只能使用 C++17，如何模拟本篇中的 `Container` concept？会损失什么？
