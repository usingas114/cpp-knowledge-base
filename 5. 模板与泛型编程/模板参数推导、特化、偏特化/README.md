> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# 模板参数推导、特化、偏特化

## 一、定位与解决的问题

模板好用，很大程度是因为**实参推导（template argument deduction）**：调用 `std::max(a, b)` 时你不需要写 `std::max<int>`。推导规则决定了「哪些调用能通过、`T` 被推成什么、为什么有时必须显式指定」。它与 `auto` 推导共享同一套规则，但两者在花括号初始化、引用折叠等细节上并不完全相同，面试中经常成对出现。

推导解决的是「**自动适配类型**」，特化解决的是「**为特定类型换一套实现**」。通用的 `Serializer<T>` 可能对所有类型都够用，但 `bool` 需要输出 `true` / `false`、指针需要解引用、`std::vector<T>` 需要逐元素处理——这些差异无法靠运行期 `if` 优雅表达，于是有了**全特化（full specialization）**与**偏特化（partial specialization）**。理解特化优先级，才能预测编译器最终选中哪份实现。本篇还覆盖 C++17 的 **CTAD（类模板实参推导）** 与 `std::enable_if` 入门，为 SFINAE 与 concepts 篇铺垫。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 实参推导 | 由函数实参反推模板参数 | 只允许有限转换：数组 / 函数退化、顶层 `const` 去除、派生类到基类 |
| 按值推导 `T` | 形参是 `T`，实参拷贝 | 剥离引用与顶层 `const` / `volatile` |
| 按引用推导 `T&` | 形参是 `T&` | 保留 `const`，数组不退化为指针 |
| 转发引用推导 `T&&` | `T` 参与推导的 `T&&` | 左值实参 → `T = U&`；右值实参 → `T = U` |
| 推导失败 | 无唯一解或类型不匹配 | `T` 冲突、花括号列表、重载函数名、位域绑定非 `const` 引用 |
| `auto` 推导 | 与模板按值推导同规则 | 丢弃引用与顶层 `const`；`auto&&` 是转发引用 |
| `decltype(auto)` | 用 `decltype` 规则保留引用与 `const` | 常用来完美转发返回值 |
| CTAD（C++17） | 类模板也能从构造函数实参推导 | 隐式推导指引 + 用户自定义推导指引 |
| 推导指引 | `Pair(A, B) -> Pair<...>` | 一条指引等价于一个假想的函数模板 |
| 全特化 | `template <> struct X<int>` | 为某一组具体实参提供完全独立的实现 |
| 偏特化 | `template <typename T> struct X<T*>` | 只适用于类模板；对一族类型做特化 |
| 特化优先级 | 全特化 > 偏特化 > 主模板 | 函数模板的特化不参与重载决议的优先级比较 |
| `std::enable_if` | 条件满足时才有 `type` 成员 | 常放在返回类型或默认模板参数，用 SFINAE 剔除候选 |

## 三、语法速查

```cpp
// 1. 推导三态
template <typename T> void f1(T);        // 按值：剥离引用与顶层 cv
template <typename T> void f2(T&);       // 左值引用：保留 const
template <typename T> void f3(T&&);      // 转发引用：左值→T&，右值→T

// 2. 数组与函数退化
template <typename T, std::size_t N> void arr(T (&)[N]);  // 保留长度
template <typename T> void ptr(T*);                        // 按值传参退化为指针

// 3. CTAD（C++17）
std::pair p{1, 2.0};                     // std::pair<int, double>
std::vector v{1, 2, 3};                  // std::vector<int>

// 4. 用户自定义推导指引
template <typename A, typename B>
Pair(A, B) -> Pair<std::common_type_t<A, B>>;

// 5. 全特化 / 偏特化（偏特化仅类模板）
template <> struct Serializer<bool> {};
template <typename T> struct Serializer<T*> {};
template <typename T> struct Serializer<std::vector<T>> {};

// 6. 函数模板不能偏特化，用重载代替
template <typename T> void dump(const std::vector<T>&);

// 7. enable_if 限制参与重载的候选
template <typename T>
std::enable_if_t<std::is_integral_v<T>, T> twice(T v);
```

## 四、代码示例

### 示例 1：推导规则与推导失败场景

```cpp
#include <cstddef>
#include <type_traits>

// 按值：剥离引用与顶层 const
template <typename T> void byValue(T) { static_assert(std::is_same_v<T, int>); }
// 左值引用：保留 const
template <typename T> void byRef(T&) { static_assert(std::is_same_v<T, const int>); }
// 转发引用：左值 → T&，右值 → T
template <typename T> void forward(T&&) { static_assert(std::is_same_v<T, int&>); }
template <typename T> void forwardR(T&&) { static_assert(std::is_same_v<T, int>); }
// 数组引用：不退化，长度被推导
template <typename T, std::size_t N> void byArray(T (&)[N]) {
    static_assert(std::is_same_v<T, int> && N == 3);
}

template <typename T>
T maxValue(T a, T b) { return a < b ? b : a; }

int main() {
    const int a = 1;
    int b = 2, arr[3] = {1, 2, 3};
    byValue(a); byRef(a); forward(b); forwardR(3); byArray(arr);

    // 推导失败：两个实参推导出不同 T
    // maxValue(1, 2.5);
    // 推导失败：花括号列表无法用于函数模板推导
    // maxValue({1}, {2});
    maxValue<double>(1, 2.5);              // 修复一：显式指定模板实参
    maxValue(1.0, 2.5);                    // 修复二：先统一实参类型
}
```

**要点**：`static_assert` 在编译期验证推导结果，是学习推导规则最可靠的方式。推导阶段**不做用户定义转换**，所以 `maxValue(1, 2.5)` 不会尝试把 `int` 转成 `double`。推导失败的本质是「无法得到唯一模板实参」或「代换后形参不合法」；第 4 篇的 SFINAE 正是把「代换失败」从硬错误变成「静默剔除候选」。

### 示例 2：`auto` 与模板推导的差异

```cpp
#include <initializer_list>
#include <type_traits>

template <typename T> void take(T) {}

int main() {
    // 花括号列表：auto 得到 initializer_list，函数模板推导失败
    auto list = {1, 2, 3};
    static_assert(std::is_same_v<decltype(list), std::initializer_list<int>>);
    // take({1, 2, 3});

    // 两者都丢弃顶层 const 与引用
    const int c = 1;
    auto copy = c;                          // int
    static_assert(std::is_same_v<decltype(copy), int>);

    // auto&& 与 T&& 都是转发引用，保留引用
    int n = 5;
    auto&& r = n;
    static_assert(std::is_same_v<decltype(r), int&>);

    // decltype(auto) 保留精确类型
    decltype(auto) exact = (n);             // 括号使其成为左值表达式 → int&
    static_assert(std::is_same_v<decltype(exact), int&>);
}
```

**要点**：`auto` 与模板按值推导基本一致，差异主要在花括号初始化（`auto` 得到 `std::initializer_list`，模板无法推导）与 `decltype(auto)` 的存在。C++14 起 `auto` 可用作函数返回类型，但返回类型推导**不保留引用**，需要 `decltype(auto)` 或显式 `-> T&`。

### 示例 3：CTAD 与自定义推导指引

```cpp
#include <iostream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

template <typename T>
struct Pair {
    T first;
    T second;
    Pair(T a, T b) : first(std::move(a)), second(std::move(b)) {}
};

// 自定义推导指引：两个实参类型不同时取公共类型
template <typename A, typename B>
Pair(A, B) -> Pair<std::common_type_t<A, B>>;

int main() {
    Pair p1(1, 2);                          // Pair<int>
    Pair p2(1, 2.5);                        // Pair<double>（自定义指引）
    static_assert(std::is_same_v<decltype(p2), Pair<double>>);

    std::vector v{1, 2, 3};                 // std::vector<int>
    std::pair p3{std::string("a"), 1};      // std::pair<std::string, int>
    std::cout << p2.first << ' ' << v.size() << ' ' << p3.first << '\n';
}
```

**要点**：CTAD 的隐式推导指引来自**构造函数**；聚合类型在 C++17 中没有隐式指引（C++20 才支持聚合 CTAD），别名模板的 CTAD 从 C++20 起才支持。构造函数无法给出唯一解（如 `Pair(A, B)` 中 `A`、`B` 不同）时，用户自定义指引就是补充规则。

### 示例 4：全特化、偏特化与 `enable_if` 的配合

```cpp
#include <iostream>
#include <type_traits>

template <typename T>
struct Serializer {                       // 主模板：通用实现
    static void dump(const T& v) { std::cout << "generic: " << v << '\n'; }
};

template <>
struct Serializer<bool> {                 // 全特化：完全替换
    static void dump(bool v) { std::cout << "bool: " << (v ? "true" : "false") << '\n'; }
};

template <typename T>
struct Serializer<T*> {                   // 偏特化：只覆盖指针
    static void dump(T* p) { std::cout << "ptr: " << *p << '\n'; }
};

// enable_if：仅对算术类型启用该重载
template <typename T>
std::enable_if_t<std::is_arithmetic_v<T>, T> safeDiv(T a, T b) {
    return b == 0 ? T{} : a / b;
}

int main() {
    Serializer<int>::dump(1);             // generic: 1
    Serializer<bool>::dump(true);         // bool: true（全特化优先）
    int x = 5;
    Serializer<int*>::dump(&x);           // ptr: 5（偏特化匹配 T*）
    std::cout << safeDiv(10, 3) << '\n';  // 3
    // safeDiv(std::string("a"), std::string("b"));  // 无候选：SFINAE 剔除
}
```

**要点**：`Serializer<int*>` 同时满足主模板与偏特化，编译器选择更特化的偏特化；`Serializer<bool>` 的全特化优先级最高。函数模板没有偏特化，只能靠重载；`enable_if` 通过「条件不满足时返回类型代换失败」把候选从重载集中剔除（SFINAE），这是 C++17 前约束模板的主流手段。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 以为按值推导 `T` 会保留 `const` 或引用 | 形参是副本，模板参数被剥离顶层 cv 与引用 | 需要保留时用 `T&` / `const T&` / `T&&` |
| 数组按值传参后长度丢失 | 数组退化为指针，`N` 无法推导 | 用 `T (&)[N]` 或 `std::array` / `std::span` |
| 对函数模板做偏特化 | C++ 不允许函数模板偏特化 | 改用重载，或把逻辑搬进类模板做偏特化 |
| 特化声明写在首次使用之后 | 已按主模板实例化，特化不再生效 | 特化必须出现在任何使用之前 |
| 认为函数模板全特化优先于普通重载 | 全特化只在「模板被选中后」才使用 | 需要优先时写普通函数重载 |
| 用 `auto` 推导花括号列表后误以为是数组 | `auto x = {…}` 得到 `std::initializer_list` | 需要固定数组用 `std::array` + CTAD |
| `enable_if` 条件写成运行期判断 | `enable_if` 需要编译期常量 | 用 `std::is_*_v` 等 type traits 组合 |
| 期待 CTAD 覆盖所有情况 | 聚合 CTAD 与别名模板 CTAD 都需 C++20 | 提供用户自定义推导指引或显式写实参 |

## 六、与其他主题的关系

- **前置**：[函数模板、类模板](../函数模板、类模板/README.md)——模板定义、实例化与两阶段查找是推导的前提。
- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——`auto`、类型转换与表达式值类别是推导规则的语法基础。
- **延伸**：[SFINAE、类型萃取](../SFINAE、类型萃取/README.md)——本篇的 `enable_if` 只是入门，SFINAE 才是完整的约束机制。
- **延伸**：[concepts 与约束（C++20）](../concepts%20与约束（C++20）/README.md)——用声明式约束替代 `enable_if`，错误信息更友好。
- **延伸**：[模板元编程基础](../模板元编程基础/README.md)——偏特化是编译期类型计算（如 `std::is_pointer`）的实现手段。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`std::pair` / `std::vector` 的 CTAD、`std::hash` 的特化都是本篇规则的工程应用。

## 七、自测与面试追问

1. 按值、`T&`、`const T&`、`T&&` 四种形参，分别如何推导 `T`？各举一个例子。
2. `std::max(1, 2.5)` 为什么编译失败？至少给出三种修复方式并比较优劣。
3. `auto` 推导与函数模板推导有哪些相同点和不同点？`auto x = {1, 2}` 的类型是什么？
4. 什么是转发引用？引用折叠规则是什么？为什么 `T&&` 在左值实参时推导为 `T&`？
5. CTAD 的推导指引从哪里来？什么情况下需要手写推导指引？
6. 全特化与偏特化的区别是什么？为什么函数模板不能偏特化，标准库如何绕过这一限制？
7. 特化必须放在什么位置？如果放在首次使用之后会发生什么？
