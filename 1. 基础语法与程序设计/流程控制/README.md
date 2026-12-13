> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 流程控制

## 一、定位与解决的问题

流程控制决定语句的执行顺序。任何程序都可以用三种基本结构拼出来：**顺序**（从上到下）、**选择**（`if` / `switch`）、**循环**（`while` / `for` / `do-while`）。C++ 在 C 的基础上增加了 C++17 的 `if` / `switch` 初始化语句、`if constexpr`（编译期分支）、基于范围的 `for`（range-for）以及 `[[fallthrough]]` 属性，让控制流更安全、更贴近「遍历数据」的意图。

流程控制看似是入门内容，实际是 bug 最密集的地方：悬垂 `else`、`switch` 漏写 `break`、无符号循环变量倒序死循环、循环里修改容器导致迭代器失效、`while (!in.eof())` 多读一次……这些都不是语法不会，而是边界条件和语言细节没吃透。

还有一个容易被忽略的维度：**控制流与对象生命周期的交互**。`break`、`continue`、`return`、异常都会离开作用域并触发局部对象析构，这正是 RAII 能工作的前提；反过来，`goto` 不能跨过带初始化的变量，也说明语言在刻意保护「构造 / 析构必须成对」这一约束。理解这层关系，才能写出既正确又能被编译器优化的循环。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `if` / `else` | 条件分支 | 条件按语境转换为 `bool`；C++17 起可带初始化语句 |
| 悬垂 `else` | `else` 与最近的未配对 `if` 结合 | 始终写花括号，避免缩进骗人 |
| `if constexpr` | 编译期条件分支（C++17） | 未选中分支被丢弃，不实例化，用于模板 |
| `switch` | 多分支选择 | 条件须为整型或枚举；`case` 须是常量表达式 |
| `case` 贯穿 | 无 `break` 时继续执行下一个 `case` | 现代编译器会警告；故意贯穿用 `[[fallthrough]]` |
| `while` | 前置条件循环 | 条件为假时一次都不执行 |
| `do-while` | 后置条件循环 | 至少执行一次；注意结尾分号 |
| `for` | 计数循环 | 三段均可空；循环变量作用域限于循环体 |
| range-for | 范围循环（C++11） | 按值 / 按引用 / `const&` 决定是否拷贝 |
| `break` / `continue` | 跳出最近循环或 `switch` / 跳过本次迭代 | 只作用于最内层，不会「跳出所有循环」 |
| `goto` | 无条件跳转 | 不能跳过初始化；现代 C++ 几乎不用 |
| 条件运算符 `?:` | 表达式级选择 | 两分支须能转换为公共类型 |
| 异常 | 非局部控制转移 | 栈展开会析构局部对象；`catch` 按引用捕获 |
| `return` | 结束函数并返回值 | `main` 末尾可省略 `return 0` |

## 三、语法速查

```cpp
#include <iostream>
#include <string>
// 1. if / else if / else（含 C++17 初始化语句）
int score = 85;
if (score >= 90)        std::cout << "A\n";
else if (score >= 60)   std::cout << "pass\n";
else                    std::cout << "fail\n";
// 2. switch：整型或枚举，case 为常量表达式
enum class Color { Red, Green, Blue };
Color c = Color::Green;
switch (c) {
    case Color::Red:
        std::cout << "red\n";
        [[fallthrough]];                 // C++17：显式声明故意贯穿
    case Color::Green:
        std::cout << "green\n";
        break;                           // 缺少 break 会继续执行后续 case
    case Color::Blue:
        std::cout << "blue\n";
        break;
}
// 3. 三种循环
for (int i = 0; i < 3; ++i) { }          // 计数循环
int n = 3;
while (n > 0) { --n; }                   // 前置条件
do { --n; } while (n > 0);               // 后置条件，注意分号
// 4. range-for
int arr[]{1, 2, 3};
for (const auto& v : arr) { std::cout << v; }
// 5. 跳转
for (int i = 0; i < 10; ++i) {
    if (i % 2 == 0) continue;            // 跳过本次迭代
    if (i > 7) break;                    // 结束本层循环
}
// 6. if constexpr（C++17，模板中按类型选择分支）
// template <typename T>
// void print(const T& v) {
//     if constexpr (std::is_integral_v<T>) { /* ... */ }
//     else { /* ... */ }
// }
```

## 四、代码示例

### 示例 1：`if` 初始化语句（C++17）

```cpp
#include <iostream>
#include <string>
int main() {
    std::string line;
    if (std::getline(std::cin, line); !line.empty()) {   // 初始化语句 + 条件
        std::cout << "读到: " << line << '\n';
    } else {
        std::cout << "空行或读取失败\n";
    }
    if (int code = 7; code > 5) {                        // code 的作用域限于 if
        std::cout << "code = " << code << '\n';
    }
}
```

**要点**：C++17 的 `if (init; cond)` 把「先求值再判断」的变量限制在 `if` 作用域内，避免变量泄漏到外层；`switch` 同理。

### 示例 2：`switch` 与枚举类

```cpp
#include <iostream>
enum class Color { Red, Green, Blue };
const char* name(Color c) {
    switch (c) {
        case Color::Red:   return "red";
        case Color::Green: return "green";
        case Color::Blue:  return "blue";
    }
    return "unknown";        // 防御性返回，编译器可能对未覆盖枚举值告警
}
int main() {
    switch (Color::Green) {
        case Color::Red:
            std::cout << "warm\n";
            [[fallthrough]];              // 明确表达「故意贯穿」
        case Color::Green:
        case Color::Blue:
            std::cout << name(Color::Green) << '\n';
            break;
        default:
            break;
    }
}
```

**要点**：`enum class` 可以直接作为 `switch` 条件，但不会隐式转换为整数；每个 `case` 分支要么 `break` / `return`，要么用 `[[fallthrough]]` 标注，否则编译器警告。

### 示例 3：输入循环与 `do-while`

```cpp
#include <iostream>
int main() {
    int sum = 0, x = 0;
    while (std::cin >> x) {       // 流可隐式转 bool：EOF 或格式错误时退出
        sum += x;
    }
    std::cout << "sum = " << sum << '\n';
    int retry = 0;
    do {
        ++retry;
    } while (retry < 3);          // 至少执行一次，注意分号
    std::cout << "retry = " << retry << '\n';
}
```

**要点**：用 `while (std::cin >> x)` 而不是 `while (!std::cin.eof())`——后者会在最后一次读取失败后仍进入循环，多处理一次脏数据。

### 示例 4：range-for 的引用与失效问题

```cpp
#include <iostream>
#include <string>
#include <vector>
int main() {
    std::vector<std::string> words{"a", "bb", "ccc"};
    for (const auto& w : words) {          // 只读引用，避免拷贝
        std::cout << w.size() << ' ';
    }
    std::cout << '\n';
    for (auto& w : words) {                // 非 const 引用才能修改
        w += "!";
    }
    // for (auto w : words) { words.push_back(w); }
    // 错误：push_back 可能重分配，使 range-for 内部迭代器失效，行为未定义
    std::cout << words.front() << '\n';    // a!
}
```

**要点**：range-for 等价于用 `begin()` / `end()` 的普通循环，循环体内修改容器（增删元素）会导致迭代器失效。遍历时想修改元素用 `auto&`，只读大对象用 `const auto&`，小类型可以直接按值。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 悬垂 `else` | 缩进造成错觉，`else` 实际绑定最近的 `if` | 所有分支都加花括号 |
| `switch` 漏写 `break` | 控制流贯穿到下一个 `case` | 每支显式 `break` / `return`；故意贯穿写 `[[fallthrough]]` |
| `case` 后使用非常量 | `case` 标签必须是整型常量表达式 | 用 `if` 链，或改为常量 |
| 无符号循环变量倒序 | `i >= 0` 对无符号恒真 | `for (std::size_t i = n; i-- > 0; )` |
| range-for 中增删元素 | 迭代器 / 引用失效 | 先收集再修改，或改用索引并重建容器 |
| range-for 按值遍历大对象 | 每个元素都拷贝一次 | 只读用 `const auto&`，需要改动用 `auto&` |
| 浮点数作为循环结束条件 | 累加误差可能永远不等于终值 | 用整数计数，浮点只做计算 |
| 循环条件里重复求值且有副作用 | 求值次数不确定，容易多算 | 把不变量提到循环外 |
| `goto` 跳过变量初始化 | 语言禁止进入变量作用域，编译错误 | 用 RAII + `return` / 异常替代清理逻辑 |
| `do-while` 忘记分号 | 语法要求 `while (...);` | 写完立即补分号，或改 `while` |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../变量、数据类型、常量、作用域、生命周期/README.md)——块作用域与自动变量的销毁时机。
- **前置**：[运算符、表达式、类型转换](../运算符、表达式、类型转换/README.md)——条件表达式、逻辑运算与转换规则。
- **延伸**：[函数](../函数/README.md)——`return`、递归与函数体内的控制流。
- **延伸**：[输入输出](../输入输出/README.md)——`while (std::cin >> x)` 的流状态判断。
- **延伸**：[数组、字符串、结构体、枚举、联合体](../数组、字符串、结构体、枚举、联合体/README.md)——range-for 遍历聚合类型。
- **延伸**：[构造函数、析构函数、拷贝构造、赋值运算符](../../2.%20面向对象编程/构造函数、析构函数、拷贝构造、赋值运算符/README.md)——控制流离开作用域时析构。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——用对象生命周期代替手工清理与 `goto`。
- **延伸**：[内存泄漏、悬空指针、循环引用](../../3.%20内存管理与资源管理/内存泄漏、悬空指针、循环引用/README.md)——循环中的资源管理失误。

## 七、自测与面试追问

1. 悬垂 `else` 是如何产生的？为什么建议所有分支都写花括号？
2. `switch` 的 `case` 标签有什么限制？什么情况下可以故意贯穿？
3. C++17 的 `if` / `switch` 初始化语句解决了什么问题？变量作用域如何变化？
4. `if constexpr` 与普通 `if` 在模板中的行为差别是什么？为什么未选中分支不需要可编译？
5. range-for 的底层实现是什么？循环中修改容器为什么会失效？
6. 为什么 `while (!std::cin.eof())` 是错误写法？正确写法是什么？
7. 无符号循环变量倒序遍历为什么会死循环？有哪些替代写法？
8. `goto` 为什么不能跳过带初始化的变量？这与 RAII 有什么关系？
