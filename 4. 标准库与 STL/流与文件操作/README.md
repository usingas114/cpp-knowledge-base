> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# 流与文件操作

## 一、定位与解决的问题

C++ 的输入输出建立在**流（stream）**抽象上：流是「字节序列 + 格式化规则 + 状态机」的组合，`operator<<` / `operator>>` 负责类型化数据与文本之间的转换。与 C 的 `printf` / `scanf` 相比，流是类型安全的、可扩展的（为自己的类型重载运算符），代价是格式控制分散在操纵符（manipulator）里、默认性能较差。文件流 `fstream` 只是把流的另一端从控制台换成文件，接口几乎完全一致。

真正让初学者吃亏的不是 API，而是**流的状态机**：`failbit` 一旦置位，后续所有输入操作都会静默失败，直到调用 `clear()`。理解 `good/eof/fail/bad` 四种状态，是写出健壮输入循环的前提；`getline` 与 `>>` 混用产生的「跳过一行」问题也源于此。

本文覆盖 `iostream` 状态机、`iomanip` 格式化、`stringstream` 解析、`fstream` 文本/二进制读写与定位、打开失败处理、与 C stdio 混用的代价，以及 C++20 `std::format` 与日志式输出惯用法。目录与路径操作属于另一套设施，见[filesystem 文件系统库](../filesystem%20文件系统库/README.md)。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 流 / 流缓冲区 | `basic_ios` 管格式化与状态，`basic_streambuf` 管字节搬运 | 重定向流用 `rdbuf()`；`cout << f.rdbuf()` 可整文件输出 |
| 四种状态位 | `goodbit` / `eofbit` / `failbit` / `badbit` | `fail()` 在 `failbit` 或 `badbit` 时返回 true |
| `rdstate` / `clear` | 读取与重置状态位 | 失败后必须先 `clear()` 才能继续读 |
| `eof()` | 只有**读到文件尾之后**才为真 | 不能用 `while (!cin.eof())` 判断循环结束 |
| 格式化操纵符 | `<iomanip>`：`setw` / `setprecision` / `setfill` / `fixed` / `hex` | 除 `setw` 外多数是**持久**的，影响后续输出 |
| `setw(n)` | 只为「下一次」输出补宽 | 循环里必须每次都写，否则只有第一行对齐 |
| `getline` | 读一整行（默认以 `\n` 为界），丢弃分隔符 | `>>` 不消费行尾换行，混用前要 `ignore` |
| `stringstream` | 内存中的流，`istringstream` 解析、`ostringstream` 拼接 | 复用前要 `clear()` 和 `str("")`，两个都要 |
| 打开模式 | `in` / `out` / `app` / `ate` / `trunc` / `binary` | `ofstream` 默认带 `trunc`；想追加必须显式 `app` |
| 二进制模式 | `ios::binary` | Windows 上禁用 `\n` 与 `\r\n` 转换、`Ctrl+Z` 提前 EOF |
| 定位 | `seekg` / `seekp` + `tellg` / `tellp`，基点 `beg` / `cur` / `end` | 文本模式下 `tellg` 的值只能回传 `seekg`，不是字节偏移 |
| 打开失败 | 默认**不抛异常**，靠 `is_open()` / `operator bool` 检查 | 想要异常需 `exceptions(failbit \| badbit)` |
| `sync_with_stdio` | 默认 C++ 流与 C stdio 同步 | 设为 `false` 提速，但此后混用 `printf` / `cout` 不安全 |
| `std::format`（C++20） | 类型安全的格式化字符串，替代 `iomanip` | 无状态污染、语法清晰；`std::print`（C++23）更进一步 |

## 三、语法速查

```cpp
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

// 1. 状态查询与恢复
std::cin.good();  std::cin.eof();  std::cin.fail();  std::cin.bad();
std::cin.clear();                                    // 清状态位
std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
while (std::getline(std::cin, line)) { }             // 正确的读取循环

// 2. 格式化（除 setw 外都持久生效）
std::cout << std::fixed << std::setprecision(2) << 3.14159;   // 3.14
std::cout << std::defaultfloat << std::setprecision(6);       // 恢复默认精度
std::cout << std::setw(8) << std::setfill('0') << 42;         // 00000042
std::cout << std::hex << std::showbase << 255;                // 0xff

// 3. 读取
std::getline(std::cin, line);                   // 整行，不含 '\n'
std::getline(std::cin, line, ',');              // 自定义分隔符
std::cin.get(ch);                               // 单字符，不跳过空白

// 4. stringstream
std::istringstream in("42 3.14");               // 解析
std::ostringstream out;  out << "id=" << 42;    // 拼接
ss.clear();  ss.str("");                        // 复用：先清状态，再换内容

// 5. 文件流
std::ifstream fin("a.txt");                     // 默认 ios::in
std::ofstream fout("a.txt");                    // 默认 ios::out | trunc
std::ofstream app("a.txt", std::ios::app);      // 追加，不截断
std::fstream rw("a.bin", std::ios::in | std::ios::out | std::ios::binary);
if (!fin) { }                                   // 打开失败，默认不抛异常

// 6. 二进制与定位
fout.write(reinterpret_cast<const char*>(&r), sizeof r);
fin.seekg(0, std::ios::end);  auto n = fin.tellg();   // 文件字节数
fin.seekg(k * sizeof r, std::ios::beg);         // 跳到第 k 条记录

// 7. 与 C stdio 混用 / 提速
std::ios::sync_with_stdio(false);               // 必须在任何 I/O 之前
std::cin.tie(nullptr);                          // 读 cin 前不再自动 flush cout
// #include <format>   C++20：std::format("{:>8.2f}", 3.14159)
```

## 四、代码示例

### 示例 1：输入状态恢复、`>>` 与 `getline` 混用、`stringstream` 解析

```cpp
#include <iostream>
#include <limits>
#include <sstream>
#include <string>

int main() {
    // 1) 读到非法输入后 failbit 置位，必须先 clear 再 ignore 才能继续
    int value = 0;
    while (std::cin >> value) { std::cout << "读到 " << value << '\n'; }
    if (!std::cin.eof()) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "非法输入，已跳过该行\n";
    }

    // 2) >> 不消费行尾换行，紧接 getline 会读到空串
    int id = 0;  std::string name;
    std::cin >> id;
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    std::getline(std::cin, name);

    // 3) istringstream 把一行拆成多个字段
    std::istringstream csv("2024,book,39.9,3");
    std::string year, kind, price, count;
    if (std::getline(csv, year, ',') && std::getline(csv, kind, ',') &&
        std::getline(csv, price, ',') && std::getline(csv, count))
        std::cout << year << '|' << kind << '|' << price << '|' << count << '\n';

    // 4) 复用 stringstream：clear() 清状态，str() 换内容
    std::stringstream ss;
    ss << "hello";
    std::string word;
    ss >> word;              // 读到 EOF，eofbit 置位，流不再 good
    ss.clear();  ss.str("world");
    ss >> word;
    std::cout << word << '\n';   // world
}
```

**记忆**：`while (std::cin >> x)` / `while (std::getline(...))` 是正确循环；`while (!std::cin.eof())` 会让循环多跑一轮并重复处理旧数据。字符串转数字时也别忘了检查流状态，纯数字场景可优先用 `std::from_chars`。

### 示例 2：`iomanip` 对齐表格与 `setw` 的一次性

```cpp
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

struct Item { std::string name; int qty; double price; };

int main() {
    std::vector<Item> items{{"apple", 3, 4.5}, {"banana", 12, 0.75}};
    std::cout << std::fixed << std::setprecision(2);        // fixed 与精度持久生效
    for (const auto& it : items) {
        std::cout << std::left << std::setw(10) << it.name  // setw 每次都要写
                  << std::right << std::setw(6) << it.qty
                  << std::setw(10) << it.price << '\n';
    }
    std::cout << std::defaultfloat << std::setprecision(6); // 恢复默认
}
```

**注意**：`setw` 只作用于紧随其后的一个输出项，`setprecision`、`fixed`、`setfill`、`left/right` 会一直保留——在库函数里改过这些标志后要恢复，否则会污染调用者的输出。

### 示例 3：`fstream` 文本与二进制读写

```cpp
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

struct Record { std::int32_t id; double score; char name[16]; };  // 同机同编译器读写

int main() {
    {
        std::ofstream out("demo.txt");                     // 默认 out | trunc
        out << "第一行\n第二行\n";                          // 文本模式 \n -> \r\n
    }
    std::ofstream("demo.txt", std::ios::app) << "追加行\n";  // app 不截断

    const std::vector<Record> records{{1, 90.5, "Ann"}, {2, 77.0, "Bob"}};
    std::ofstream bin("records.bin", std::ios::binary | std::ios::trunc);
    for (const auto& r : records) bin.write(reinterpret_cast<const char*>(&r), sizeof r);
    bin.close();                                           // 读之前先落盘

    std::ifstream in("records.bin", std::ios::binary);
    if (!in) { std::cerr << "打开失败\n"; return 1; }
    in.seekg(0, std::ios::end);                            // 定位到末尾
    const std::streamoff bytes = in.tellg();               // 文件字节数
    const auto stride = static_cast<std::streamoff>(sizeof(Record));
    in.seekg(stride, std::ios::beg);                       // 跳到第 2 条记录
    Record r{};
    if (in.read(reinterpret_cast<char*>(&r), sizeof r))
        std::cout << "count=" << bytes / stride << " id=" << r.id << '\n';
}
```

**要点**：`tellg()` 返回 `std::streamoff`，文本模式下它的值**只保证能传给 `seekg`**；要得到真实字节偏移必须用二进制模式。跨平台交换二进制文件时不要直接写结构体（对齐、字节序、`sizeof` 都不同），只写固定宽度字段并显式处理字节序。

### 示例 4：日志式输出惯用法与 C++20 `std::format`

```cpp
#include <iostream>
#include <string>

// C++17 日志惯用法：一行一次写入；用 '\n' 而非 std::endl（后者每次都 flush）
void logLine(std::ostream& os, const std::string& level, const std::string& msg) {
    os << '[' << level << "] " << msg << '\n';   // 需要立刻落盘时再 os.flush()
}

int main() {
    logLine(std::cout, "INFO", "started");
    logLine(std::cout, "WARN", "cache miss ratio=" + std::to_string(0.32));
}
```

```cpp
// C++20：<format> 与流状态解耦，格式化结果可存成字符串
#include <format>
#include <iostream>

int main() {
    std::cout << std::format("{:<8}|{:>6}|{:08.2f}\n", "apple", 42, 3.14159);
    // std::print("{}\n", 42);   // C++23：直接输出，无需先构造字符串
}
```

**日志建议**：不在库代码里用 `std::endl`；多线程中每行日志应一次性拼接后写入，避免多次插入被打断；统一格式后交给 spdlog 之类的日志库处理异步与滚动。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `while (!std::cin.eof())` 读文件 | `eofbit` 在失败读取之后才置位，循环多跑一轮 | 用 `while (std::getline(in, line))` 或 `while (in >> x)` |
| `>>` 后直接 `getline` | `>>` 不消费行尾换行，`getline` 读到空行 | 先 `cin.ignore(max, '\n')`，或全程用 `getline` 再解析 |
| 输入失败后不 `clear` | `failbit` 一直置位，后续读取全部静默失败 | `clear()` 后 `ignore` 掉这一行的非法字符 |
| 循环里用 `std::endl` | `endl` 每次都 flush，等于逐行系统调用 | 用 `'\n'`，需要时再显式 `std::flush` |
| `setw` 只写一次 | `setw` 只对下一次输出生效 | 每次输出前都调用，或封装成格式化函数 |
| 不检查 `is_open()` | 流默认不抛异常，读的是空流 | `if (!in)` 判断；或开启 `exceptions` |
| `ofstream` 打开已存在文件 | 默认 `trunc`，内容被清空 | 追加用 `app`；读写用 `fstream` + `in \| out` |
| 文本模式写二进制 | Windows 上 `\n` 被翻译、`0x1A` 被当 EOF | 二进制一律加 `ios::binary` |
| 混用 `cout` 与 `printf` 且关闭同步 | 两个缓冲独立，输出顺序不确定 | 保持默认同步，或统一用一种接口 |
| 复用 `stringstream` 只清其一 | 只 `str("")` 不清状态、只 `clear()` 不换内容 | `clear()` 与 `str("")` 同时做 |

## 六、与其他主题的关系

- **前置**：[string、string_view](../string、string_view/README.md)——`getline` / `stringstream` 的边界，读取结果如何保存与交给解析器。
- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——重载的 `operator<<` / `operator>>` 本质是自由函数。
- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——`ios_base` 继承体系，以及流对象不可拷贝的语义来源。
- **延伸**：[filesystem 文件系统库](../filesystem%20文件系统库/README.md)——`fstream` 读写文件内容，`filesystem` 操作路径、目录与元数据。
- **延伸**：[时间、正则、随机数](../时间、正则、随机数/README.md)——日志时间戳、`put_time` / `std::format` 的格式化输出。
- **延伸**：[第 7 章 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——`exceptions()`、`ios_base::failure` 与错误码风格的取舍。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——真实工程的日志框架与 I/O 瓶颈定位。

## 七、自测与面试追问

1. `goodbit`、`eofbit`、`failbit`、`badbit` 分别在什么情况下置位？`fail()` 与 `bad()` 的区别是什么？
2. 为什么 `while (!std::cin.eof())` 会多处理一行？正确的循环写法有哪些？
3. `>>` 与 `getline` 混用时为什么会「跳过一行」？有几种修复方式，各自适用于什么场景？
4. `setw` 与 `setprecision` 在生效范围上有什么区别？为什么库函数不应随意修改流的格式标志？
5. Windows 上文本模式与二进制模式读写文件的行为差异是什么？为什么二进制文件必须用 `ios::binary`？
6. 如何向已经读到 EOF 的 `stringstream` 写入新内容？为什么 `clear()` 和 `str("")` 都要调用？
7. `std::ios::sync_with_stdio(false)` 带来什么收益、什么风险？在什么条件下可以安全使用？
8. 与 `printf` / `std::format` 相比，`iostream` 在类型安全、性能、可扩展性上各有什么优劣？
