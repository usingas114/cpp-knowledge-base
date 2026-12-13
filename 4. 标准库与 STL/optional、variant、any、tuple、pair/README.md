> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# optional、variant、any、tuple、pair

## 一、定位与解决的问题

实际编码中有四类反复出现的「数据形状」：函数要返回多个值、查找结果**可能不存在**、某个位置**只可能是几种类型之一**、配置或插件参数**类型要到运行时才能确定**。C++17 之前，这些需求分别靠输出参数、返回指针、`union` + 手工标签、`void*` + `typeid` 硬凑，代码里到处是「调用方忘了检查」和「类型对不上」。

C++17 把这四种需求标准化成一组**值语义**工具：`std::pair` / `std::tuple` 表达「多个值」，`std::optional` 表达「有值或无值」，`std::variant` 表达「类型安全的联合体」，`std::any` 表达「任意类型的值（类型擦除）」。它们都是普通对象——拷贝即得独立副本，析构自动清理，不依赖继承与虚函数，因此可以作为容器元素、按值返回、在栈上分配。

配套的**结构化绑定**（C++17）让 `auto [a, b] = f();` 直接把多值拆成具名变量，`std::apply` 则把 tuple 展开成函数实参。本文按「pair / tuple → optional → variant → any」的顺序展开，最后统一比较它们与旧写法在安全性、开销和语义上的差异。`variant` 与 `any` 的实现依赖模板与类型推导，深入细节见[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::pair` | 两个异构值 `first` / `second` | 比较按字典序；C++17 CTAD：`std::pair p{1, 2.0}` |
| `std::tuple` | 任意个数、任意类型的值 | 用 `std::get<N>` / `std::get<T>` 取值；`tuple_size` 查长度 |
| 结构化绑定 | `auto [a, b] = ...;` 把 pair / tuple / struct 拆成具名变量 | 默认按值绑定，`auto&` 才是引用 |
| `std::tie` / `std::ignore` | 把已有变量「接到」tuple 上，或占位忽略 | 多键比较 `std::tie(a, b) < std::tie(c, d)`（C++20 前常用） |
| `std::apply`（C++17） | 把 tuple 展开成函数实参 | `std::apply(f, t)`；反向是 `std::make_from_tuple` |
| `std::optional<T>` | 要么含一个 `T`，要么为空 | `has_value()` / `operator bool` / `value_or`；无值时 `value()` 抛异常 |
| `nullopt` / `bad_optional_access` | 表示「空」的常量 / 取值失败异常 | `optional<T&>` 不合法；不能表达「无值的原因」 |
| `std::variant<Ts...>` | 类型安全联合体，任一时刻持有一个备选类型 | 默认构造第一个备选；`index()` 返回当前序号 |
| `std::visit` / `overloaded` | 对当前备选类型分派 | 各分支返回类型必须可统一；`overloaded` 把多个 lambda 合成访问器 |
| `monostate` / `valueless_by_exception` | 占位空值 / 类型切换时构造抛异常导致的「无值」 | 首个备选不可默认构造时用 `monostate` |
| `std::any` | 可存任意可拷贝类型，类型擦除 | `any_cast<T>` 取值，类型不符抛 `bad_any_cast`；大对象通常堆分配 |
| 类型擦除开销 | `any` 需要存储 + 类型信息 + 间接调用 | 比 `variant` 慢，热路径与类型集合已知时应优先 `variant` |
| tuple-like 协议 | `tuple_size` / `tuple_element` / `get` 让自定义类型支持结构化绑定 | 扩展点，见[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md) |

## 三、语法速查

```cpp
#include <any>
#include <optional>
#include <tuple>
#include <utility>
#include <variant>

// 1. pair / tuple
std::pair<int, std::string> p{1, "one"};          // first / second
std::tuple<int, double, std::string> t{1, 2.5, "x"};
std::get<0>(t);  std::get<double>(t);             // 按索引或类型取
std::tuple_size_v<decltype(t)>;                   // 3

// 2. 结构化绑定与 tie
auto [a, b] = p;                 // 值绑定（拷贝）
auto& [ra, rb] = p;              // 引用绑定，可修改成员
int x = 0, y = 0;
std::tie(x, y) = std::make_pair(3, 4);              // 赋值给已有变量
std::tie(x, std::ignore) = std::make_pair(5, 6);    // ignore 占位

// 3. apply
std::apply([](int n, double d) { return n + d; }, std::tuple{1, 2.0});

// 4. optional
std::optional<int> o1;                 // 空
std::optional<int> o2 = 42;            // 有值
o2.has_value();  *o2;  o2.value();  o2.value_or(-1);
o2.emplace(7);  o2.reset();            // 原地构造 / 清空
std::optional<int> o3 = std::nullopt;  // 显式空

// 5. variant
std::variant<int, double, std::string> v = 1;
v.index();  std::holds_alternative<int>(v);
std::get<int>(v);                       // 类型不符抛 bad_variant_access
std::get_if<int>(&v);                   // 失败返回 nullptr
v = std::string("text");                // 类型切换：析构旧值、构造新值
std::visit([](const auto& e) { }, v);   // 分派到当前备选

// 6. any
std::any a2 = 42;
a2.has_value();  a2.type();  a2.reset();
std::any_cast<int>(a2);                 // 类型不符抛 bad_any_cast
std::any_cast<int>(&a2);                // 失败返回 nullptr
a2.emplace<std::string>(3, 'x');        // 原地构造
```

## 四、代码示例

### 示例 1：pair / tuple 返回多值 + 结构化绑定

```cpp
#include <iostream>
#include <string>
#include <tuple>
#include <utility>

struct Point { int x, y; };

std::pair<bool, int> divmod(int a, int b) { return {a / b, a % b}; }
std::tuple<std::string, int, double> loadUser(int id) { return {"Alice", id, 91.5}; }

int main() {
    auto [ok, rem] = divmod(17, 5);        // 值绑定：ok、rem 是拷贝
    std::cout << std::boolalpha << ok << ' ' << rem << '\n';

    auto [name, id, score] = loadUser(7);  // 解包 tuple
    std::cout << name << ' ' << id << ' ' << score << '\n';

    Point p{3, 4};
    auto& [px, py] = p;                    // 引用绑定：能改到 p
    px = 30;
    std::cout << p.x << '\n';              // 30

    std::cout << std::apply([](int a, int b) { return a + b; }, std::tuple{1, 2}) << '\n';
}
```

**建议**：两个值用 `pair`，三四个值用 `tuple`；字段更多或语义重要时定义 `struct`——`std::get<2>` 这样的下标会让调用方无法理解含义，且重排字段时不会报错。

### 示例 2：`std::optional` 表达「可能无值」

```cpp
#include <iostream>
#include <map>
#include <optional>
#include <string>

std::optional<int> findAge(const std::map<std::string, int>& db, const std::string& name) {
    auto it = db.find(name);
    if (it == db.end()) return std::nullopt;   // 显式表达「没有」
    return it->second;
}

int main() {
    const std::map<std::string, int> db{{"Ann", 20}, {"Bob", 31}};

    if (auto age = findAge(db, "Ann")) std::cout << "Ann=" << *age << '\n';   // 20
    std::cout << "Cid=" << findAge(db, "Cid").value_or(-1) << '\n';           // -1

    auto cid = findAge(db, "Cid");
    std::cout << std::boolalpha << cid.has_value() << ' ' << (cid == std::nullopt) << '\n';

    std::optional<std::string> nick;
    nick = "neo";  nick.emplace(3, 'x');       // 原地构造 -> "xxx"
    std::cout << nick->size() << '\n';         // 3
    nick.reset();
    std::cout << nick.value_or("none") << '\n';   // none
    // C++23：findAge(db, "Ann").transform([](int a) { return a + 1; }).value_or(0)
}
```

**要点**：`optional` 是「值语义的、可能缺失的对象」，不是「可空指针」；它可以按值返回、放进容器、自动析构，但无法表达「为什么没有值」——需要错误原因时用错误码、异常或 C++23 的 `std::expected`。

### 示例 3：`std::variant` 与 `std::visit`

```cpp
#include <iostream>
#include <string>
#include <variant>
#include <vector>

// C++17 惯用法：多个 lambda 继承成一个访问器
template <class... Ts>
struct overloaded : Ts... { using Ts::operator()...; };
template <class... Ts>
overloaded(Ts...) -> overloaded<Ts...>;

int main() {
    using Value = std::variant<int, double, std::string>;
    for (const auto& v : std::vector<Value>{42, 3.14, std::string("hi")}) {
        std::visit(overloaded{
            [](int i)                { std::cout << "int: " << i << '\n'; },
            [](double d)             { std::cout << "double: " << d << '\n'; },
            [](const std::string& s) { std::cout << "string: " << s << '\n'; }
        }, v);
    }

    Value v = 42;
    v = std::string("now a string");     // 类型切换
    std::cout << v.index() << ' ' << std::get<std::string>(v) << '\n';
    if (auto* pi = std::get_if<int>(&v)) std::cout << *pi << '\n';
    else std::cout << "当前不是 int\n";

    // 默认构造第一个备选；第一个不可默认构造时用 monostate 占位
    std::variant<std::monostate, std::string> maybe;
    std::cout << std::boolalpha << std::holds_alternative<std::monostate>(maybe) << '\n';
}
```

**要点**：`variant` 的大小由**最大**备选类型决定，哪怕当前存的是小类型；它能且仅能表达编译期已知的备选集合，需要「对外可扩展的类型多态」时仍要用基类 + 虚函数。

### 示例 4：`std::any`，与旧写法的对比

```cpp
#include <any>
#include <iostream>
#include <optional>
#include <string>
#include <variant>

// 旧写法：bool + 输出参数 / 返回指针用 nullptr 表示「没有」
bool findOld(int key, int& out) { if (key != 1) return false; out = 100; return true; }
const int* findPtr(int key) { static const int t[]{100, 200}; return key >= 0 && key < 2 ? &t[key] : nullptr; }

// 新写法：把「可能没有」写进返回类型
std::optional<int> findNew(int key) {
    return key < 2 ? std::optional<int>{100 * (key + 1)} : std::nullopt;
}

int main() {
    int v = 0;
    if (findOld(1, v)) std::cout << "bool+out: " << v << '\n';
    if (const int* p = findPtr(1)) std::cout << "ptr: " << *p << '\n';
    std::cout << "optional: " << findNew(1).value_or(-1) << '\n';

    // variant 替代 union + 手工标签：自动析构旧值、构造新值，且类型安全
    std::variant<int, std::string> either = 42;
    either = std::string("text");

    // any 负责运行时任意类型（类型擦除）；大对象通常堆分配，热路径慎用
    std::any box = std::string("hello");
    if (auto* s = std::any_cast<std::string>(&box)) std::cout << s->size() << '\n';
    if (!std::any_cast<int>(&box)) std::cout << "box 当前不是 int\n";
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 结构化绑定后修改 `a` 想改原对象 | `auto [a, b]` 默认按值拷贝 | 需要修改时写 `auto& [a, b] = obj` |
| 不检查就调用 `optional::value()` | 无值时抛 `bad_optional_access` | 先 `if (o)` / `has_value()`，或直接用 `value_or` |
| 用 `T*` 代替 `optional<T>` | 指针表达不了「无值但有效」，且易悬空；`optional<T&>` 也不合法 | 值语义的「可能无值」用 `optional` |
| `variant` 第一个备选类型不可默认构造 | `variant` 默认构造依赖第一备选 | 把 `std::monostate` 放在第一位 |
| `std::get<T>` 取错类型 | 抛 `bad_variant_access`（只有索引越界才是编译期错误） | 用 `get_if` 探测，或先 `holds_alternative` |
| `visit` 各分支返回类型不一致 | `visit` 要求所有分支推导出同一返回类型 | 统一返回类型，或都返回 `void` |
| 忽略 `valueless_by_exception` | 类型切换时构造抛异常，`variant` 进入无值状态 | 用 `bool` 判断，或让备选类型可 noexcept 移动 |
| 在热路径使用 `any` | 类型擦除有间接调用，大对象会堆分配 | 类型集合已知用 `variant`；行为多态用虚函数 / `std::function` |
| 用 `std::get<2>` 访问 tuple | 魔数下标可读性差，重排字段不报错 | 语义复杂时定义 `struct` |

## 六、与其他主题的关系

- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——值语义、拷贝/移动构造、析构是这些类型行为的基础。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——`variant` / `any` 的类型切换要析构旧值、构造新值，异常安全由这些机制保障。
- **延伸**：[lambda 表达式、函数对象](../lambda%20表达式、函数对象/README.md)——`std::visit` 的 `overloaded` 惯用法依赖可变参数继承与 lambda。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——tuple-like 协议与 `variant` 的实现思路。
- **延伸**：[容器：vector、list、deque、map、set、unordered_map、unordered_set](../容器：vector、list、deque、map、set、unordered_map、unordered_set/README.md)——容器元素常是 `pair`，`optional` 适合表达查找结果。
- **延伸**：[第 7 章 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——`bad_optional_access` / `bad_variant_access` / `bad_any_cast` 与 C++23 `std::expected`。

## 七、自测与面试追问

1. `pair`、`tuple` 与自定义 `struct` 各适合什么场景？为什么字段多时建议定义 `struct`？
2. 结构化绑定 `auto [a, b]` 与 `auto& [a, b]` 有什么区别？绑定到 `tuple` 和绑定到普通 `struct` 的实现机制一样吗？
3. 什么时候用 `std::optional` 而不是返回指针？`optional<T&>` 为什么被禁止？它与 C++23 `std::expected` 的语义差别是什么？
4. `std::variant` 的大小如何确定？为什么它通常不需要堆分配？`visit` 对访问器的返回值有什么要求？
5. `variant` 在什么情况下会进入 `valueless_by_exception` 状态？如何避免？
6. `any`、`variant`、虚函数、`std::function` 在类型擦除上的开销与适用边界分别是什么？
7. 用 `union` + 标签、`void*` + `typeid` 实现「多类型值」会遇到哪些问题？`overloaded` 惯用法依赖 C++17 的哪些语言特性？
