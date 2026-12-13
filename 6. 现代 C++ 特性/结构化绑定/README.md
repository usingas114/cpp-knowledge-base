> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# 结构化绑定

## 一、定位与解决的问题

一次解包多个值是日常编码里反复出现的需求：`map::insert` 返回「迭代器 + 是否插入」两个结果，遍历 `map` 时同时要 key 和 value，函数需要返回多个值。C++17 之前只能靠 `std::tie` 提前声明变量、靠 `result.first` / `result.second` 硬编码下标，或者用输出参数破坏接口的纯粹性。结构化绑定（structured binding）用一个声明完成解包：`auto [it, inserted] = m.insert(...);`，可读性与安全性同时提升。

它的本质常被误解：结构化绑定**不是**「一次声明多个独立变量」，而是**产生一个隐藏对象 `e`，再为 `e` 的每个成员或元素起一个别名**。因此「拷贝还是引用」「能否修改原对象」「临时对象活多久」完全由 `auto` / `auto&` / `const auto&` / `auto&&` 这一个整体的声明形式决定，而不是每个名字单独决定。理解这一点，所有看似奇怪的行为都能推出来。

它支持三类目标：C 数组与 `std::array`、满足 tuple 协议的类型（`std::pair`、`std::tuple`，或自定义 `tuple_size`、`tuple_element`、`get`）、以及聚合体（所有非静态数据成员都是同一个类的公有直接成员）。C++20 起还允许 lambda 捕获结构化绑定，让「解包后在闭包里使用」变得自然。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 基本语法 | `auto [a, b, c] = expr;`，方括号内命名，数量必须与目标匹配 | 不能显式标注每个名字的类型，也不能跳过元素 |
| 隐藏对象 `e` | `expr` 先初始化一个隐藏变量，名字是 `e` 的成员/元素的别名 | 名字不是独立变量，生命周期与 `e` 一致 |
| `auto`（拷贝） | `e` 是 `expr` 的副本，修改绑定不影响原对象 | 遍历大对象时会产生拷贝，注意性能 |
| `auto&` | `e` 是对原对象的引用，修改绑定即修改原对象 | 要求 `expr` 是左值 |
| `const auto&` | 只读引用，可绑定临时对象并延长其生命周期 | 只读遍历的首选 |
| `auto&&` | 转发引用：左值绑定为 `T&`，右值绑定为 `T&&` | 通用写法，配合临时对象安全 |
| `std::pair` / `std::tuple` | 通过 tuple-like 协议解包，元素个数由 `tuple_size` 决定 | 需要 `#include <tuple>` / `<utility>` |
| `std::array` | 按 tuple 协议解包，名字数量等于数组长度 | 数组长度是编译期信息，天然匹配 |
| 聚合体 | 所有非静态数据成员为同一类的公有直接成员，且无自定义构造函数与虚函数 | 有私有成员或自定义构造函数就不能直接解包 |
| C 数组 | 支持绑定，长度必须已知 | 不能绑定到指针，绑定后引用语义由声明形式决定 |
| range for 中的用法 | `for (auto& [k, v] : m)` 一次拿到键值 | 用引用避免拷贝，并可直接修改 value |
| if / switch 初始化 | `if (auto [it, ok] = ...; ok)`，C++17 起可用 | 把「解包 + 判断」收进一条语句 |
| 临时对象生命周期 | `auto` / `const auto&` / `auto&&` 绑定临时对象安全 | 非 const 左值引用不能绑定临时对象 |
| lambda 捕获 | C++20 起可以直接捕获绑定名 | C++17 需先把绑定值复制到普通变量再捕获 |
| 自定义 tuple-like 协议 | 特化 `tuple_size` / `tuple_element` 并提供 `get<I>` | 与标准库 tuple 机制完全兼容 |

## 三、语法速查

```cpp
// —— 四种声明形式 ——
std::pair<int, std::string> p{1, "one"};
auto [id, name] = p;            // 拷贝：e 是 p 的副本
auto& [rid, rname] = p;         // 引用：可修改 p
const auto& [cid, cname] = p;   // 只读引用
auto&& [uid, uname] = p;        // 转发引用

// —— tuple / array / 聚合体 ——
std::tuple<int, double, char> t{1, 2.5, 'x'};
auto [a, b, c] = t;
std::array<int, 3> arr{1, 2, 3};
auto [x, y, z] = arr;
struct Point { int px; int py; };
auto [px, py] = Point{3, 4};

// —— 容器遍历 ——
std::map<std::string, int> m{{"a", 1}};
for (const auto& [key, value] : m) { }        // 只读、零拷贝
for (auto& [key, value] : m) { value += 1; }  // key 是 const，不能改

// —— 与 if 初始化语句组合（C++17）——
if (auto [it, ok] = m.insert({"b", 2}); ok) { }

// —— 结构化绑定 + lambda 捕获（C++20）——
auto [lo, hi] = std::pair{1, 10};
auto sum = [lo, hi] { return lo + hi; };
```

## 四、代码示例

### 示例 1：pair、tuple、array 与聚合体的解包

```cpp
#include <array>
#include <iostream>
#include <string>
#include <tuple>
#include <utility>

struct Point { int x; int y; };

int main() {
    std::pair<int, std::string> p{1, "one"};
    auto [id, name] = p;          // 拷贝：修改 id 不影响 p
    id = 100;
    auto& [rid, rname] = p;       // 引用：修改 rname 即修改 p
    rname = "ONE";

    std::tuple<int, double, char> t{7, 2.5, 'x'};
    auto [a, b, c] = t;
    std::array<int, 3> arr{1, 2, 3};
    auto [x, y, z] = arr;
    Point pt{3, 4};
    auto [px, py] = pt;

    std::cout << p.first << ' ' << id << ' ' << a << ' ' << b << ' '
              << c << ' ' << x + y + z << ' ' << px + py << '\n';
    // 输出：1 100 7 2.5 x 6 7
}
```

**要点**：所有形式共用同一个隐藏对象机制，区别只在声明形式；`auto&` 修改的是原对象，`auto` 修改的是副本。

### 示例 2：遍历 map 与 if 初始化语句

```cpp
#include <iostream>
#include <map>
#include <string>

int main() {
    std::map<std::string, int> scores{{"alice", 90}, {"bob", 80}};

    for (const auto& [name, score] : scores)          // 只读遍历
        std::cout << name << ": " << score << '\n';

    for (auto& [name, score] : scores) {              // 解包 name 的类型是 const std::string
        score += 5;                                   // 只能改 value
        // name += "!";                               // 错误：key 是 const
    }

    if (auto [it, inserted] = scores.insert({"carol", 70}); inserted)
        std::cout << "inserted " << it->first << '\n';
    else
        std::cout << "exists, score = " << it->second << '\n';
}
```

**要点**：`std::map` 的 key 是 `const Key`，`auto& [name, score]` 中 `name` 推导为 `const std::string&`；value 可写。`if` 初始化语句把解包、插入、判断合并在一行，`it` 与 `inserted` 作用域限于 `if` 及其分支。

### 示例 3：引用语义与临时对象生命周期

```cpp
#include <iostream>
#include <string>
#include <utility>

std::pair<int, std::string> makePair() { return {1, "tmp"}; }

int main() {
    auto [id, name] = makePair();          // 安全：值被移入隐藏对象，临时对象无需延长
    auto&& [rid, rname] = makePair();      // 安全：转发引用延长临时对象生命周期
    const auto& [cid, cname] = makePair(); // 安全：const 引用同样延长
    // auto& [bid, bname] = makePair();    // 错误：非 const 左值引用不能绑定临时对象

    std::cout << id << ' ' << name << ' ' << rid << ' '
              << cid << ' ' << cname << '\n';
}
```

**要点**：临时对象能否绑定、生命周期是否延长，由整体声明形式决定；`auto` / `const auto&` / `auto&&` 都安全，非 const 左值引用直接编译错误——这比手写 `std::tie` 更不容易出悬空引用。

### 示例 4：为自定义类型实现 tuple-like 协议

```cpp
#include <cstddef>
#include <iostream>
#include <tuple>

struct Range { int lo; int hi; };

// 特化 tuple_size / tuple_element，并提供 get<I>，即可支持结构化绑定
namespace std {
template <> struct tuple_size<Range> : integral_constant<size_t, 2> {};
template <> struct tuple_element<0, Range> { using type = int; };
template <> struct tuple_element<1, Range> { using type = int; };
}  // namespace std

template <std::size_t I>
int get(const Range& r) {
    if constexpr (I == 0) return r.lo;
    else                  return r.hi;
}

int main() {
    Range r{3, 9};
    auto [lo, hi] = r;            // 走 tuple 协议，而不是聚合体分解
    std::cout << lo << ' ' << hi << '\n';
}
```

**要点**：自定义类型默认走聚合体分解；一旦特化 `std::tuple_size` 为完整类型，编译器就改走 tuple 协议，要求 `get<I>` 可被 ADL 找到。这解释了标准库 `pair`、`tuple`、`array` 的解包原理。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用 `auto [a, b]` 后修改却怪原对象没变 | 隐藏对象是副本，名字只是副本成员的别名 | 要改原对象就写 `auto& [a, b]` |
| 遍历大对象时用 `auto [k, v]` | 每个元素都被完整拷贝 | 只读用 `const auto&`，要改用 `auto&` |
| 试图通过 `auto& [k, v]` 修改 map 的 key | key 类型是 `const Key`，推导为 `const` 引用 | 需要改 key 就先 erase 再 insert |
| 用 `auto&` 绑定函数返回的临时对象 | 非 const 左值引用不能绑定右值 | 改用 `auto`、`const auto&` 或 `auto&&` |
| 绑定的元素数量与目标不匹配 | 名字数量必须等于 `tuple_size` 或聚合体成员数 | 用 `std::ignore` 无法跳过，直接改用 `std::get` 按需取 |
| 对含位域或私有成员的类型解包 | 位域不可绑定；私有成员不参与聚合分解 | 改用 `get` 接口或先复制到聚合体 |
| 在 C++17 的 lambda 里捕获绑定名 | C++17 不支持，C++20 才允许 | 先 `auto tmp = a;` 复制到普通变量再捕获 |
| 解包后继续使用被移动的对象 | 隐藏对象可能接管了原对象资源 | 把结构化绑定当作「消耗」操作，之后不再依赖原对象 |
| 依赖绑定名字的地址或类型 | 名字是别名，`decltype` 结果由隐藏对象与声明形式决定 | 需要精确类型时显式声明普通变量 |

## 六、与其他主题的关系

- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——数组、结构体与聚合类型，是解包的数据模型基础。
- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`std::pair`、`std::tuple`、`std::array` 与 tuple-like 协议。
- **前置**：[auto、范围 for、nullptr](../auto、范围%20for、nullptr/README.md)——`auto`/`auto&`/`auto&&` 的推导规则直接决定绑定语义。
- **延伸**：[统一初始化](../统一初始化/README.md)——聚合体初始化与解包共用「成员按声明顺序」的模型。
- **延伸**：[lambda 与闭包](../lambda%20与闭包/README.md)——C++20 起 lambda 可捕获结构化绑定，实现就地解包。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——tuple 协议依赖类模板显式特化，是模板定制的入门案例。

## 七、自测与面试追问

1. 结构化绑定到底声明了什么？隐藏对象 `e` 与各个名字之间是什么关系？
2. `auto [a, b] = p;` 与 `auto& [a, b] = p;` 在修改语义上有什么区别？
3. 结构化绑定支持哪三类类型？聚合体要满足什么条件才能被分解？
4. 遍历 `std::map` 时 `for (auto& [k, v] : m)` 的 `k` 是什么类型？为什么不能修改？
5. 为什么 `auto& [a, b] = makePair();` 编译失败，而 `auto&& [a, b] = makePair();` 安全？
6. `std::tie` 与结构化绑定相比有哪些局限？
7. 如何让自定义类型支持结构化绑定？`tuple_size`、`tuple_element` 与 `get` 各起什么作用？
8. C++17 中如何在 lambda 里使用结构化绑定的值？C++20 有什么变化？
