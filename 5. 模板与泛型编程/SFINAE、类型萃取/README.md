> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# SFINAE、类型萃取

## 一、定位与解决的问题

模板最棘手的问题不是「怎么生成代码」，而是「**怎么在编译期判断一个类型/表达式是否合法**」。例如：`std::vector<T>` 有 `value_type`，`int` 没有；`std::map` 的 `operator[]` 要求值类型可默认构造；某个类型是否支持 `a + b`？这些判断必须在编译期给出，而且不能因为「不适用」就报错——否则泛型代码无法对不满足条件的类型优雅地「不参与」。

SFINAE（**S**ubstitution **F**ailure **I**s **N**ot **A**n **E**rror，替换失败不是错误）正是这条规则：在重载决议期间，把模板实参代入函数**声明**（immediate context，立即上下文）时若产生非法类型/表达式，只把该候选从重载集中剔除，而不是终止编译。它使得「条件不满足就消失」的接口成为可能，C++17 之前的 `enable_if` 约束、检测惯用法全靠它。

**类型萃取（type traits）**是同一机制的查询侧：用类模板特化在编译期回答「这个类型有什么性质」「变换后的类型是什么」。`std::is_integral`、`std::decay`、`std::conditional`、`std::void_t` 都是 `<type_traits>` 提供的工具。C++20 的 concepts 大幅改善了「报错信息」与「可读性」，但底层仍依赖同一套替换与推导规则，SFINAE 依然是读懂存量代码的必修课。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| SFINAE | 替换失败只剔除候选，不报错 | 仅发生在**立即上下文**中的声明替换阶段 |
| 立即上下文 | 模板参数、返回类型、形参类型、默认模板实参等 | 函数体、类体内成员定义中的错误是硬错误 |
| `std::enable_if` | 条件为真时提供 `type` 成员 | 条件为假时 `enable_if<false>` 没有 `type`，替换失败 |
| `std::enable_if_t` | `enable_if<B, T>::type` 的别名 | C++14 起可用；常放返回类型或默认模板参数 |
| `std::void_t`（C++17） | 把所有模板实参映射为 `void` | 检测「表达式/类型是否合法」的万能探针 |
| 类型萃取 | 在编译期查询或变换类型 | `std::is_*`、`std::remove_*`、`std::decay`、`std::conditional` |
| `_v` 变量模板（C++17） | `std::is_integral_v<T>` 等价于 `::value` | 少写 `::value`，更易读 |
| `std::declval` | 在不求值语境中产生类型为 `T&&` 的表达式 | 只用于 `decltype` / `sizeof`，不能真正调用 |
| 检测惯用法 | 用 `void_t` + 偏特化判断成员/操作是否存在 | `has_member<T, void_t<...>>` 偏特化匹配即存在 |
| 标签分发 | 用标签类型的重载选择实现 | 标签的派生关系会造成重载优先级差异 |
| `std::conditional` | 编译期三元运算符 | `conditional_t<B, T, F>` 只保留一个类型 |
| 硬错误 vs 替换失败 | 替换失败静默剔除；硬错误立即终止 | `static_assert` 常配合「依赖的 `false`」产生清晰报错 |
| 依赖的 `false` | `template <typename T> struct dependent_false : std::false_type {}` | 延迟到实例化才触发的 `static_assert` |

## 三、语法速查

```cpp
#include <type_traits>
#include <utility>

// 1. enable_if 放在返回类型
template <typename T>
std::enable_if_t<std::is_integral_v<T>, T> twice(T v) { return v + v; }

// 2. enable_if 放在默认模板参数（注意别与已有参数重名）
template <typename T, typename = std::enable_if_t<std::is_floating_point_v<T>>>
void onlyFloat(T) {}

// 3. enable_if 放在非类型模板参数（可避免签名重复）
template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
void onlyInt(T) {}

// 4. void_t：检测嵌套类型
template <typename T, typename = void>
struct has_value_type : std::false_type {};
template <typename T>
struct has_value_type<T, std::void_t<typename T::value_type>> : std::true_type {};

// 5. void_t：检测成员函数调用
template <typename T, typename = void>
struct has_size : std::false_type {};
template <typename T>
struct has_size<T, std::void_t<decltype(std::declval<const T&>().size())>>
    : std::true_type {};

// 6. void_t：检测运算符 / 表达式
template <typename T, typename U, typename = void>
struct is_addable : std::false_type {};
template <typename T, typename U>
struct is_addable<T, U, std::void_t<decltype(std::declval<T>() + std::declval<U>())>>
    : std::true_type {};

// 7. conditional：编译期类型选择
template <typename T>
using ArgT = std::conditional_t<(sizeof(T) <= 2 * sizeof(void*)), T, const T&>;

// 8. 标签分发
template <typename It>
void advanceImpl(It& it, int n, std::random_access_iterator_tag) { it += n; }
template <typename It>
void advanceImpl(It& it, int n, std::input_iterator_tag) { while (n--) ++it; }
```

## 四、代码示例

### 示例 1：用 `enable_if` 让重载只在特定类型上可用

```cpp
#include <iostream>
#include <string>
#include <type_traits>
// 两个重载的签名只在返回类型上不同，靠 enable_if 保证互斥
template <typename T>
std::enable_if_t<std::is_integral_v<T>, std::string> kind(T) {
    return "integral";
}
template <typename T>
std::enable_if_t<std::is_floating_point_v<T>, std::string> kind(T) {
    return "floating";
}
int main() {
    std::cout << kind(42) << '\n';     // integral
    std::cout << kind(1.5) << '\n';    // floating
    // kind("hi");                     // 两个候选都被剔除：无匹配函数
    // kind(true);                     // bool 是整型：integral
}
```

**要点**：`enable_if_t<B, T>` 在 `B == false` 时是非法类型，代入返回类型时触发**替换失败**，该重载被静默移出候选集，于是另一个重载成为唯一可行解。这是「一个函数名、多种约束实现」的标准写法；C++20 起可以换成 `requires std::integral<T>`，报错信息与可读性都更好。

### 示例 2：`void_t` 检测成员与操作是否存在

```cpp
#include <iostream>
#include <type_traits>
#include <utility>
#include <vector>
// 检测嵌套类型 value_type
template <typename T, typename = void>
struct has_value_type : std::false_type {};
template <typename T>
struct has_value_type<T, std::void_t<typename T::value_type>> : std::true_type {};
// 检测 const 对象上能否调用 size()
template <typename T, typename = void>
struct has_size : std::false_type {};
template <typename T>
struct has_size<T, std::void_t<decltype(std::declval<const T&>().size())>>
    : std::true_type {};
// 检测 a + b 是否合法
template <typename T, typename U, typename = void>
struct is_addable : std::false_type {};
template <typename T, typename U>
struct is_addable<T, U, std::void_t<decltype(std::declval<T>() + std::declval<U>())>>
    : std::true_type {};
int main() {
    static_assert(has_value_type<std::vector<int>>::value);
    static_assert(!has_value_type<int>::value);
    static_assert(has_size<std::vector<int>>::value);
    static_assert(!has_size<int>::value);
    static_assert(is_addable<int, double>::value);
    static_assert(!is_addable<int, void*>::value);
    std::cout << "all checks passed\n";
}
```

**要点**：`void_t<...>` 把模板实参全部映射为 `void`，因此主模板的第二个参数默认是 `void`；当 `...` 中的表达式非法时，偏特化发生替换失败，退回主模板（`false_type`）。这正是「检测惯用法（detection idiom）」的核心。注意它检测的是**语法合法性**而非语义：`size()` 返回 `void` 也会判定为存在。

### 示例 3：标签分发（tag dispatch）按迭代器类别选实现

```cpp
#include <cstddef>
#include <forward_list>
#include <iostream>
#include <iterator>
#include <list>
#include <vector>
// 随机访问迭代器：O(1) 直接相减
template <typename It>
std::size_t myDistanceImpl(It first, It last, std::random_access_iterator_tag) {
    return static_cast<std::size_t>(last - first);
}
// 其他迭代器：O(n) 逐个前进
template <typename It>
std::size_t myDistanceImpl(It first, It last, std::input_iterator_tag) {
    std::size_t n = 0;
    for (; first != last; ++first) ++n;
    return n;
}
template <typename It>
std::size_t myDistance(It first, It last) {
    using category = typename std::iterator_traits<It>::iterator_category;
    return myDistanceImpl(first, last, category{});   // 按标签类型选重载
}
int main() {
    std::vector<int> v{1, 2, 3, 4};
    std::list<int> l{1, 2, 3};
    std::forward_list<int> f{1, 2};
    std::cout << myDistance(v.begin(), v.end()) << '\n';  // 4
    std::cout << myDistance(l.begin(), l.end()) << '\n';  // 3
    std::cout << myDistance(f.begin(), f.end()) << '\n';  // 2
}
```

**要点**：`std::random_access_iterator_tag` 派生自 `std::input_iterator_tag`，因此传入随机访问标签时，随机访问重载是**精确匹配**，优先于需要基类转换的通用重载；其他类别则走通用实现。标签分发是 C++17 前实现「编译期分发」的主要手段，C++17 的 `if constexpr` 与 C++20 的 concepts 让很多场景不再需要它。

### 示例 4：`std::conditional` 与 type traits 组合

```cpp
#include <iostream>
#include <string>
#include <type_traits>
// 小对象按值传，大对象按 const 引用传
template <typename T>
using ArgT = std::conditional_t<(sizeof(T) <= 2 * sizeof(void*)), T, const T&>;
template <typename T>
void consume(ArgT<T> value) {
    std::cout << "size=" << sizeof(T) << '\n';
    (void)value;
}
// 组合变换：先退化（去引用 / cv / 数组 / 函数），再选择存储类型
template <typename T>
using StoredT = std::conditional_t<std::is_arithmetic_v<std::decay_t<T>>,
                                   std::decay_t<T>,
                                   std::string>;
int main() {
    consume<int>(1);                              // size=4，按值
    consume<std::string>(std::string("hello"));   // size=32，按 const&
    static_assert(std::is_same_v<StoredT<const int&>, int>);
    static_assert(std::is_same_v<StoredT<std::string>, std::string>);
    static_assert(std::is_same_v<StoredT<double>, double>);
    std::cout << std::is_same_v<StoredT<std::string>, std::string> << '\n';
}
```

**要点**：`std::conditional_t` 是编译期三元选择，只实例化被选中的类型（另一个分支作为模板实参仍需「是合法类型」，但不会实例化其成员）。`std::decay_t` 一次性完成「去引用、去顶层 cv、数组 / 函数退化」，是写泛型接口时最常用的清洗工具；`ArgT` 这种「按大小选传参方式」的写法在库代码中很常见。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 把会失败的表达式写进函数体 | 函数体不在立即上下文，错误是硬错误 | 把条件放进返回类型 / 模板参数 / `decltype` 中 |
| 两个重载只有默认模板参数不同 | 签名可能被视为重复定义 | 让 `enable_if` 出现在返回类型或非类型参数上以区分 |
| 用 `enable_if` 但条件不是常量 | 需要编译期 `bool` | 用 `std::is_*_v`、`constexpr` 变量组合 |
| 手写 `void_t` 检测在 C++17 前有缺陷 | CWG 1558：未使用参数导致 `void_t` 不生效 | C++17 直接用 `std::void_t`；更早版本用 `make_void` 变通 |
| `static_assert(false, ...)` 放在模板里 | 非依赖表达式，编译器直接报错 | 用依赖类型的 `false`（如 `sizeof(T) == 0`）延迟到实例化 |
| 认为检测到成员就代表语义正确 | 检测只看表达式是否合法 | 配合 concepts 或文档约束语义（如「返回可比较的值」） |
| 标签类型层级导致重载不精确 | 派生类标签可转换为基类标签 | 为常用类别都提供重载，或使用 `if constexpr` |
| SFINAE 当成排序工具 | 多个可行候选仍可能歧义 | SFINAE 只做「可用 / 不可用」，排序靠更特化的重载或 concepts 的偏序 |
| 在 C++20 环境中仍大量手写 SFINAE | concepts 可读性与诊断更好 | 新代码优先 `requires`，存量代码理解即可 |

## 六、与其他主题的关系

- **前置**：[函数模板、类模板](../函数模板、类模板/README.md)——SFINAE 发生在模板实参代换阶段，依赖两阶段查找与实例化模型。
- **前置**：[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)——`enable_if` 的入门、类模板偏特化是检测惯用法的实现骨架。
- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——`iterator_traits` 标签体系与继承关系是标签分发的对象。
- **延伸**：[concepts 与约束（C++20）](../concepts%20与约束（C++20）/README.md)——concepts 是 SFINAE 的声明式替代，约束偏序取代了大部分标签分发。
- **延伸**：[模板元编程基础](../模板元编程基础/README.md)——`integral_constant`、`conditional` 等萃取工具是编译期计算的积木。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`std::iterator_traits`、`std::hash` 特化、`std::is_invocable` 都是本篇机制的工程应用。

## 七、自测与面试追问

1. SFINAE 的完整含义是什么？它发生在编译的哪个阶段？
2. 什么是「立即上下文」？为什么把非法表达式放进函数体就不是 SFINAE 了？
3. `std::enable_if` 的三种常见放置位置（返回类型、默认模板参数、非类型模板参数）各有什么优缺点？
4. `std::void_t` 为什么能检测成员是否存在？它的实现原理是什么？
5. 检测惯用法能判断 `size()` 返回 `void` 吗？这暴露了 SFINAE 检测的什么局限？
6. 标签分发如何利用标签类型的继承关系选择重载？它和 `if constexpr` 分别适合什么场景？
7. `std::conditional` 与普通 `if` 在类型选择上有什么本质区别？为什么它只保留一个类型？
8. 如果要求「类型 T 可默认构造且可比较」，用 C++17 和 C++20 分别如何表达？错误信息有何差异？

> 下一篇：[concepts 与约束（C++20）](../concepts%20与约束（C++20）/README.md)
