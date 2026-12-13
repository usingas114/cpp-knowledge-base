> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 输入输出

## 一、定位与解决的问题

程序要与人、文件、网络交互，就必须有输入输出。C++ 的标准方案是 `iostream` 库：它把「字节流」抽象成**流对象**，用 `<<` / `>>` 运算符完成格式化转换，并借助运算符重载支持自定义类型——这是 C 的 `printf` / `scanf` 无法做到的。C 的 `stdio` 仍然可用，且在高性能场景与旧代码中大量存在，因此实际工程里两套 I/O 常常共存。

流不只是「读写函数」，它还是有状态的：`goodbit`、`eofbit`、`failbit`、`badbit` 记录上次操作的结果，`clear()` 可以复位。绝大多数「读不到数据」「死循环」问题，本质都是没有检查或错误处理流状态。格式化输入 `>>` 会跳过空白，`getline` 不会；两者的混用是新手最经典的坑。

本章还要解决 I/O 的**性能与格式**问题：`std::endl` 每次刷新缓冲，循环里用它会慢一个数量级；`printf` 的格式串不做类型检查，写错就是 UB；C++20 的 `std::format` 提供了类型安全的格式化，C++23 的 `std::print` 进一步补齐输出。文件流与字符串流则是「把 I/O 对象化」的体现，配合 RAII 可以避免忘记关闭文件。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 流（stream） | 有序字符序列的抽象 | 输入流 / 输出流 / 双向流；缓冲是流的内部细节 |
| `cin` / `cout` | 标准输入 / 标准输出 | 全局对象，默认与 C stdio 同步 |
| `cerr` / `clog` | 标准错误 / 日志输出 | `cerr` 不缓冲，`clog` 缓冲；错误信息用 `cerr` |
| 流状态 | `good` / `eof` / `fail` / `bad` 四种标志 | 失败后必须 `clear()` 才能继续读 |
| 格式化输入 `>>` | 按类型解析并跳过前导空白 | 读字符串遇空白即停；类型不匹配置 `failbit` |
| `getline` | 读取一整行（可指定分隔符） | 不跳过前导空白；保留空行（返回真但内容为空） |
| 操纵符 | `setw` / `setfill` / `setprecision` / `hex` 等 | `setw` 只作用于下一次输出，其余多数持久生效 |
| 缓冲与刷新 | 数据先写入缓冲区，再批量提交 | `'\n'` 不刷新，`std::endl` 刷新；手动 `flush()` |
| `sync_with_stdio` | C++ 流与 C stdio 是否同步 | 关闭可提速，但之后不可随意混用两套 I/O |
| 文件流 | `ifstream` / `ofstream` / `fstream` | 析构自动关闭（RAII）；打开失败要检查 |
| 字符串流 | `istringstream` / `ostringstream` | 在内存中做解析与序列化，适合逐字段处理 |
| C stdio | `scanf` / `printf` / `fopen` | 快、简洁，但格式串无类型检查 |
| 格式串安全 | `printf` 的 `%d` 与实参类型必须匹配 | 不匹配是 UB；优先 iostream / `std::format` |
| `std::format` | 类型安全的格式化（C++20） | `std::format("{}", x)`；C++23 `std::print` |
| 流异常 | `exceptions()` 可让流失败时抛异常 | 默认不抛；异常与流状态需配合理解 |

## 三、语法速查

```cpp
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
// 1. 基本读写
int n = 0;
std::cin >> n;                       // 跳过空白，按 int 解析
std::cout << n << '\n';              // '\n' 不刷新缓冲
// 2. 流状态
if (!std::cin) {                     // 等价于 std::cin.fail()
    std::cin.clear();                // 清除 failbit
}
// 3. 读整行与忽略残留换行
std::string line;
std::getline(std::cin, line);        // 读一行（不含 '\n'）
// std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
// std::cin >> std::ws;              // 跳过前导空白
// 4. 格式控制（<iomanip>）
std::cout << std::hex << 255 << '\n';                 // ff
std::cout << std::showbase << std::hex << 255 << '\n'; // 0xff
std::cout << std::fixed << std::setprecision(2) << 3.14159 << '\n';  // 3.14
std::cout << std::setfill('.') << std::setw(8) << std::left << "C++" << '\n';
std::cout << std::boolalpha << true << '\n';          // true
// 5. 字符串流
std::istringstream iss("12 34");
int a = 0, b = 0;
iss >> a >> b;                       // 在内存中解析
// 6. 文件流（RAII）
std::ofstream out("data.txt", std::ios::trunc);
if (!out) { /* 处理打开失败 */ }
out << "hello\n";
// 7. 性能：竞赛 / 大批量 I/O 常用
// std::ios::sync_with_stdio(false);
// std::cin.tie(nullptr);
```

## 四、代码示例

### 示例 1：循环读取与流状态处理

```cpp
#include <iostream>
#include <limits>
int main() {
    int x = 0;
    while (std::cin >> x) {              // 失败时退出：EOF 或格式错误
        std::cout << x * 2 << ' ';
    }
    std::cout << '\n';
    if (std::cin.eof()) {
        std::cout << "到达文件末尾\n";
    } else if (std::cin.fail()) {        // 类型不匹配
        std::cin.clear();                // 先清状态
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "输入无效，已跳过该行\n";
    }
}
```

**要点**：`while (std::cin >> x)` 是读取数值序列的标准写法；失败后流会保持 `failbit`，必须 `clear()` 才能继续，且要丢弃坏输入所在的行，否则会反复触发同一个错误。

### 示例 2：`>>` 与 `getline` 混用

```cpp
#include <iostream>
#include <limits>
#include <string>
int main() {
    int age = 0;
    std::cout << "age: ";
    std::cin >> age;                     // 只读走数字，换行符留在缓冲区
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::string name;
    std::cout << "name: ";
    std::getline(std::cin, name);        // 现在能读到完整一行
    std::cout << name << " (" << age << ")\n";
}
```

**要点**：`>>` 遇到数字停下时，行尾的 `'\n'` 仍在输入缓冲区；紧接着的 `getline` 会立即读到空字符串。修复方式是在两者之间 `ignore` 到行尾，或用 `std::ws`。

### 示例 3：格式化表格输出

```cpp
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>
struct Row { std::string name; int score; };
int main() {
    std::vector<Row> rows{{"Alice", 92}, {"Bob", 78}, {"Catherine", 100}};
    std::cout << std::left << std::setw(12) << "name"
              << std::right << std::setw(8) << "score" << '\n';
    std::cout << std::string(20, '-') << '\n';       // 分隔线
    for (const auto& r : rows) {
        std::cout << std::left << std::setw(12) << r.name
                  << std::right << std::setw(8) << r.score << '\n';
    }
    std::cout << std::fixed << std::setprecision(2)
              << "rate = " << 0.8765 << '\n';
}
```

**要点**：`std::setw` 只对**下一次**输出生效，所以循环里每次都要写；`left` / `right` / `fixed` / `setprecision` 会持续生效，注意在合适位置复位。

### 示例 4：字符串流做解析与序列化

```cpp
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
int main() {
    std::string line = "2026,12,12,Friday";
    std::istringstream iss(line);
    std::string field;
    std::vector<std::string> fields;
    while (std::getline(iss, field, ',')) {   // 以逗号分隔逐段读取
        fields.push_back(field);
    }
    std::ostringstream oss;
    oss << "year=" << fields[0]
        << ", month=" << fields[1]
        << ", day=" << fields[2];
    std::cout << oss.str() << '\n';
    std::istringstream nums("3 1 4 1 5");
    int sum = 0, v = 0;
    while (nums >> v) sum += v;               // 内存中的格式化解析
    std::cout << "sum = " << sum << '\n';
}
```

**要点**：`istringstream` 让「解析字符串」和「从 `cin` 读」共用同一套 `>>` / `getline` 逻辑；`ostringstream` 适合拼接复杂输出后再一次性写出。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `>>` 之后直接 `getline` 读到空行 | 残留的 `'\n'` 被 `getline` 立即消费 | 先 `cin.ignore(...)` 或 `cin >> std::ws` |
| 循环里使用 `std::endl` | 每次都刷新缓冲，性能成倍下降 | 用 `'\n'`，需要刷新时显式 `std::flush` |
| 关闭同步后混用 `printf` / `cout` | 两套缓冲独立，输出顺序错乱 | 关闭 `sync_with_stdio` 后只用一套 I/O |
| 未检查流状态就使用结果 | 读取失败时变量不反映真实输入（C++11 起通常被置 0） | 检查 `if (!cin)` / `while (cin >> x)` |
| `while (!in.eof())` 读文件 | 最后一次读取失败仍进入循环，多处理一次 | `while (std::getline(in, line))` 或 `while (in >> x)` |
| `printf` 格式串与实参不匹配 | 可变参数无类型检查，UB | 用 iostream / `std::format`，或开 `-Wformat` |
| 用 `>>` 读取含空格的字符串 | `>>` 遇空白即停止 | 用 `std::getline` 读整行 |
| 忘记 `clear()` 就继续读 | `failbit` 一直保持，后续输入全部失败 | `clear()` + `ignore()` 丢弃坏输入 |
| 认为 `setw` 会持续生效 | 宽度只作用于下一次输出 | 每次输出前重新设置 `setw` |
| 打开文件不检查是否成功 | 文件不存在 / 无权限时后续操作静默失败 | 打开后立即 `if (!file) { ... }` |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../变量、数据类型、常量、作用域、生命周期/README.md)——I/O 依赖类型转换与对象生命周期。
- **前置**：[流程控制](../流程控制/README.md)——`while (cin >> x)` 与流状态驱动的循环。
- **前置**：[命名空间、预处理指令、头文件](../命名空间、预处理指令、头文件/README.md)——`std` 命名空间与头文件包含。
- **延伸**：[数组、字符串、结构体、枚举、联合体](../数组、字符串、结构体、枚举、联合体/README.md)——`std::string`、`string_view` 与格式化输出。
- **延伸**：[函数](../函数/README.md)——运算符重载让自定义类型支持 `<<` / `>>`。
- **延伸**：[运算符重载、友元](../../2.%20面向对象编程/运算符重载、友元/README.md)——为自定义类型实现流式输入输出。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——文件流析构自动关闭。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器、算法与 `std::format` 的配合。

## 七、自测与面试追问

1. `cin` / `cout` / `cerr` / `clog` 有什么区别？什么时候用 `cerr`？
2. 流的四种状态分别代表什么？读取失败后如何恢复？
3. 为什么 `cin >> n` 之后紧接着 `getline` 会读到空行？有哪几种修复方式？
4. `std::endl` 和 `'\n'` 有什么区别？为什么循环里应避免 `endl`？
5. `sync_with_stdio(false)` 做了什么？关闭后为什么不能随意混用 `printf` 和 `cout`？
6. `printf` 的格式串写错为什么危险？C++20 的 `std::format` 如何解决？
7. `istringstream` 适合哪些场景？如何用它解析一行 CSV？
8. 如何安全地读取整个文件？文件流如何保证一定被关闭？
