> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# 概念与 ranges（C++20）

## 一、定位与解决的问题

C++20 之前，泛型算法有两个长期痛点。第一是**约束无法表达**：`std::sort` 对类型的要求（随机访问迭代器、可比较）只写在文档里，传错类型时编译器会展开几十层模板，报错信息几乎无法阅读。第二是**算法以迭代器对为单位**：调用方要写 `std::sort(v.begin(), v.end())`，想按成员排序就得手写比较 lambda；想把「过滤 + 变换 + 截断」串起来，要么写循环，要么引入 range-v3 这样的第三方库。

C++20 用两个特性分别回应：**concepts** 把模板对类型的约束写进签名，让不满足约束的调用在函数边界就报错，并参与重载决议；**ranges** 把算法和视图（views）提升到「范围」这一抽象层，提供整容器重载、**投影**（projection）、可与管道 `|` 组合的**惰性视图**。两者合起来，让泛型代码从「靠文档约定」变成「靠类型系统约束」，从「命令式循环」变成「声明式数据流」。

本篇是**快速上手段**：concepts 的完整机制（约束归一化、偏序、自定义 concept 设计）在第 5 章「模板与泛型编程」展开，这里只讲怎么写、怎么用、怎么读报错。ranges 的重点是三种东西——范围算法（`std::ranges::sort` 等）、视图适配器（`views::filter` 等）以及它们背后的惰性求值模型。掌握「视图不拥有数据、算法优先用范围版、投影省掉 lambda」这三条，日常代码就能明显变短且更难写错。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| concept | 编译期的类型约束谓词 | 用 `requires` 表达式定义；可用 `&&`/`||` 组合；不满足时在调用处直接报错 |
| `requires` 子句 | 在模板声明上附加约束 | 可写 `template<std::integral T>` 或 `template<class T> requires ...`；函数、类、成员均可加 |
| `requires` 表达式 | 检查一组表达式是否合法 | 简单/复合/类型/嵌套要求；只做编译期检查，不产生运行时代码 |
| 简写函数模板 | `void f(std::integral auto x)` | 即 abbreviated function template；等价于带约束的模板参数 |
| 标准 concepts | `<concepts>` 提供 `integral`、`same_as`、`copyable` 等 | ranges 相关概念在 `<ranges>`：`range`、`input_range`、`sortable` 等 |
| range | 能取到 `begin`/`end` 的类型 | `ranges::begin/end` 兼容成员函数、ADL 与 C 数组；容器天然满足 |
| view | 轻量、可拷贝的惰性范围 | 通常 O(1) 拷贝、不拥有元素；`owning_view` 是接管所有权的例外 |
| 视图适配器 | `filter`、`transform`、`take`、`drop`、`iota` 等 | 惰性求值：不迭代就不计算；返回 view，可继续接管道 |
| 投影 projection | 算法内部「先取成员再比较」 | `ranges::sort(v, {}, &T::field)`；省去手写比较 lambda |
| 范围算法 | `std::ranges::sort/find/count/contains` 等 | 接受整个范围 + 投影；迭代器版仍在 `std::` 命名空间 |
| 悬垂保护 | `std::ranges::dangling` | 对临时范围调用返回迭代器的算法会得到 `dangling`，解引用即编译错误 |
| 物化 | C++23 `ranges::to<Container>` | 视图是惰性的，需要独立数据时显式收集成容器 |

## 三、语法速查

```cpp
#include <algorithm>
#include <concepts>
#include <ranges>
#include <vector>
// 1. 定义 concept：requires 表达式检查表达式是否合法
template <class T>
concept Addable = requires(T a, T b) { a + b; };

// 2. requires 子句：给模板加约束
template <class T> requires Addable<T>
T add(T a, T b) { return a + b; }

// 3. 范围算法：整容器 + 投影
std::ranges::sort(v);                                        // 等价于 sort(v.begin(), v.end())
std::ranges::sort(people, std::ranges::greater{}, &Person::age);  // 比较器 + 投影
auto it = std::ranges::find(v, 42);
bool ok = std::ranges::contains(v, 42);                      // C++23

// 5. 视图管道：惰性、可组合
auto r = v | std::views::filter([](int x) { return x % 2 == 0; })
           | std::views::transform([](int x) { return x * x; })
           | std::views::take(3);
for (int x : r) { /* 迭代时才计算 */ }
// 6. 无限序列 + 截断；其它常用视图
for (int i : std::views::iota(0) | std::views::take(5)) { }
auto words = text | std::views::split(',');                   // 子范围序列

// 7. C++23：物化为具体容器
auto vec = std::views::iota(1, 6) | std::ranges::to<std::vector>();
```

## 四、代码示例

### 示例 1：concepts 快速上手

```cpp
#include <concepts>
#include <cstddef>
#include <iostream>
#include <string>
// 复合要求：t.size() 合法且结果可转 size_t；类型要求：存在 value_type
template <typename T>
concept Sized = requires(T t) {
    { t.size() } -> std::convertible_to<std::size_t>;
    typename T::value_type;
};

template <Sized T>
void report(const T& c) {
    std::cout << c.size() << '\n';
}
// 约束参与重载决议：整型与浮点各选一个模板
template <std::integral T>
std::string kind(T) { return "integral"; }

template <std::floating_point T>
std::string kind(T) { return "floating"; }

int main() {
    report(std::string("abc"));                 // 3
    std::cout << kind(1) << ' ' << kind(1.0) << '\n';   // integral floating
    // report(42);   // 编译错误：int 不满足 Sized，错误信息直接指向约束
}
```

**要点**：`requires` 表达式本身不执行、不产生代码，它只是告诉编译器「这些表达式必须合法」。相比 SFINAE，报错位置从「模板实例化深处」前移到「调用点」，这是 concepts 最直接的工程收益。

### 示例 2：范围算法与投影

```cpp
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>
struct Person {
    std::string name;
    int age;
};

int main() {
    std::vector<int> v{5, 2, 8, 1, 9};
    std::ranges::sort(v);                          // 省去 begin()/end()
    std::cout << *std::ranges::find(v, 8) << '\n'; // 8
    std::cout << std::ranges::count(v, 8) << '\n'; // 1
    std::vector<Person> people{{"Tom", 30}, {"Ann", 25}, {"Bob", 35}};
    // 投影：第三个参数指定「用哪个成员比较」，第二参数用 {} 取默认比较器
    std::ranges::sort(people, {}, &Person::age);            // 按年龄升序
    for (const auto& p : people) std::cout << p.name << ' ';
    std::cout << '\n';                                      // Ann Tom Bob
    std::ranges::sort(people, std::ranges::greater{}, &Person::age);  // 降序
    for (const auto& p : people) std::cout << p.name << ' ';
    std::cout << '\n';                                      // Bob Tom Ann
}
```

**对比**：迭代器版要写 `std::sort(people.begin(), people.end(), [](const Person& a, const Person& b) { return a.age < b.age; });`；范围版用投影把「怎么比较」压缩成 `&Person::age`，语义更清楚，也不容易在 lambda 里写错参数顺序。

### 示例 3：视图的惰性求值与管道组合

```cpp
#include <iostream>
#include <ranges>
#include <vector>
int main() {
    std::vector<int> data{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    // 管道：保留偶数 → 求平方 → 取前 3 个
    auto pipeline = data
        | std::views::filter([](int x) { return x % 2 == 0; })
        | std::views::transform([](int x) { return x * x; })
        | std::views::take(3);

    // 惰性 + 引用语义：创建视图时什么都没算，迭代时才逐元素计算；
    // 修改底层 data，视图看到的是最新值
    data[1] = 100;                                  // 索引 1（原 2）改为 100
    for (int x : pipeline) std::cout << x << ' ';   // 10000 16 36
    std::cout << '\n';
    // 同一视图可以反复迭代（每次重新计算，除非元素本身被修改）
    for (int x : pipeline) std::cout << x << ' ';   // 10000 16 36
}
```

**要点**：视图是**惰性**的——构造管道不产生任何元素，只有 range for / 算法真正迭代时才逐个调用谓词与变换。这既避免了中间容器与拷贝，也意味着「昂贵计算」会被每次迭代重复执行，必要时应先 `ranges::to` 物化。

### 示例 4：常用视图一览（`iota`/`drop`/`reverse`/`split`）

```cpp
#include <iostream>
#include <ranges>
#include <string>
#include <vector>
int main() {
    // iota 生成序列，drop 跳过前 2 个，take 截取 3 个
    for (int i : std::views::iota(1, 10) | std::views::drop(2) | std::views::take(3))
        std::cout << i << ' ';                       // 3 4 5
    std::cout << '\n';
    // reverse + take_while：从后往前取到不满足条件为止
    std::vector<int> v{1, 2, 3, 4, 5};
    for (int x : v | std::views::reverse
                   | std::views::take_while([](int x) { return x > 3; }))
        std::cout << x << ' ';                       // 5 4
    std::cout << '\n';
    // split：按分隔符切成子范围序列，再收集成字符串
    std::string text = "a,b,c";
    std::vector<std::string> words;
    for (auto part : text | std::views::split(','))
        words.emplace_back(part.begin(), part.end());
    std::cout << words.size() << '\n';               // 3
    // C++23 补充：enumerate 同时给出下标与元素，zip 并行遍历
    // for (auto [i, x] : v | std::views::enumerate) std::cout << i << ':' << x;
    // C++23 物化：把惰性视图收集成独立容器
    // auto squares = std::views::iota(1, 6)
    //              | std::views::transform([](int x) { return x * x; })
    //              | std::ranges::to<std::vector>();
}
```

### 示例 5：悬垂与生命周期——`ranges::dangling`

```cpp
#include <algorithm>
#include <iostream>
#include <ranges>
#include <vector>
std::vector<int> makeVec() { return {1, 2, 3, 4}; }

int main() {
    // 1) 对临时范围调用返回迭代器的算法：返回值类型是 std::ranges::dangling
    auto d = std::ranges::find(makeVec(), 3);   // 编译通过，但 d 是 dangling
    // std::cout << *d;                         // 编译错误：dangling 不可解引用
    // 2) 具名左值范围：返回普通迭代器，安全
    auto v = makeVec();
    auto it = std::ranges::find(v, 3);
    std::cout << *it << '\n';                   // 3
    // 3) 视图只保存对底层范围的引用：确保范围活得比视图久
    auto evens = v | std::views::filter([](int x) { return x % 2 == 0; });
    for (int x : evens) std::cout << x << ' ';  // 4（v 仍有效）
    std::cout << '\n';
    // 4) 需要独立数据时显式物化（C++23），彻底摆脱生命周期耦合
    // auto copy = v | std::views::filter([](int x) { return x % 2 == 0; })
    //            | std::ranges::to<std::vector>();
}
```

**要点**：`ranges::dangling` 是一个空类型，专门用来在编译期拦住「算法作用在临时范围上、又想把结果当迭代器用」的用法。视图则没有这层保护——它只存引用，底层范围一销毁，视图就悬空，这一点必须靠纪律保证。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 视图比底层范围活得久 | 视图通常只引用、不拥有数据 | 让底层范围先于视图销毁；需要独立数据就物化 |
| 对临时范围取算法返回值 | `borrowed_iterator_t` 退化为 `dangling` | 先把范围存成具名左值，或用范围版直接返回结果 |
| 把 ranges 当迭代器算法的完全替代 | 需要子区间/自定义迭代器对时迭代器版更灵活 | 优先范围版；边界操作仍用 `std::sort(begin, end)` |
| 在视图管道里放昂贵计算 | 惰性视图每次迭代都重新计算 | 先物化成容器，再对容器迭代 |
| 对 view 调 `ranges::sort` | 视图多为只读、元素不可交换 | 排序底层容器，或先 `ranges::to` 物化 |
| 投影参数位置写错 | `sort(range, comp, proj)` 第二个是比较器 | `ranges::sort(v, {}, &T::field)` 用 `{}` 占位默认比较器 |
| concept 只写在注释/文档里 | 约束不满足时报错位置远离定义 | 用 concept + `requires` 显式约束接口 |
| 在 C++17 工程直接使用 ranges | `<ranges>` 与 concepts 都要求 C++20 | 升级标准；旧工具链可用 range-v3 过渡 |

## 六、与其他主题的关系

- **前置**：[5. 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——concepts 的完整机制（约束归一化、约束偏序、设计自定义 concept）在本篇只做入门。
- **前置**：[4. 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器、迭代器与迭代器版算法是范围算法与视图的参照系。
- **同章**：[lambda 与闭包](../lambda%20与闭包/README.md)——`filter` 的谓词、`transform` 的变换函数几乎都是 lambda。
- **同章**：[协程（C++20）](../协程（C++20）/README.md)——`std::generator` 可直接接入 views 管道。
- **延伸**：[10. 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md) / [9. 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——视图的零中间容器成本模型与 concepts 对报错信息的改善。
- **延伸**：[7. 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——视图算法不抛异常的约定与迭代中的异常安全。

## 七、自测与面试追问

1. `concept` 与 SFINAE、`static_assert` 相比，在约束表达和报错信息上分别有什么优势？
2. `requires` 子句和 `requires` 表达式有什么区别？各写一个例子。
3. 一个 concept 的约束不满足时，为什么重载决议会跳过这个候选而不是硬错误？这叫什么规则？
4. ranges 解决了迭代器版算法的哪三个具体问题？「投影」在其中扮演什么角色？
5. 视图为什么说是「惰性」的？构造管道时发生了什么，迭代时又发生了什么？
6. `std::ranges::dangling` 是什么？它如何把「对临时范围取迭代器」变成编译错误？
7. 为什么通常不能对 `views::filter` 的结果调用 `ranges::sort`？要怎么做？
8. 视图与底层范围的生命周期关系是什么？什么情况下必须用 `ranges::to`（C++23）物化？
