> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# string、string_view

## 一、定位与解决的问题

`std::string` 是 `std::basic_string<char>` 的别名，本质是「管理一块字符缓冲区并维护长度」的容器：连续存储、随机访问、自动扩容、自动释放，还能与 C 接口所需的「以 `'\0'` 结尾的 `const char*`」互转。相比 C 的 `char[]` + `strlen`，它把长度记在对象里，`size()` 是 O(1)，追加是摊还 O(1)，也不用担心忘释放或用错缓冲区大小。它是日常 C++ 代码里使用频率最高的标准类型，也是最容易出性能与生命周期问题的地方。

`std::string` 的核心设计是 **SSO**（small string optimization，小字符串优化）：短字符串的字符直接存在对象内部缓冲区里，不申请堆内存；长字符串才走堆。这让「大量短字符串」的场景（日志、键值、路径片段）免去频繁 `new` / `delete`，也解释了为什么 `sizeof(std::string)` 通常有 32 字节、而 `capacity()` 常常大于 `size()`。移动一个短字符串要逐字节拷贝，移动长字符串只是换指针。

`std::string_view`（C++17）解决的是「只读、不拥有地查看一段字符串」的需求：只保存指针 + 长度，拷贝 O(1)、不分配内存，`substr` 不再返回新字符串而是新视图。代价是**生命周期**——视图不延长底层数据寿命，底层 `std::string` 一旦销毁、扩容或元素被修改（可能触发重分配），视图就悬空。它最适合做函数参数：既能接 `std::string`、也能接字符串字面量与 `const char*`，避免为只读参数构造临时 `std::string`。字符串处理还牵涉**转换**（`to_string` / `stoi` 有异常与本地化开销，C++17 `charconv` 提供无异常、无分配、无 locale 的方案）与**格式化**（C++20 `std::format`），以及「`char` 是字节而非字符」的编码问题。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::string` | `basic_string<char>` 的别名，连续存储的字符容器 | 随机访问迭代器；`size()` O(1)；尾部追加摊还 O(1) |
| SSO | 短字符串内容内嵌在对象内部，不申请堆内存 | 阈值实现相关（libstdc++ 约 15 字节，MSVC 约 15/16 字节） |
| `size` / `length` | 字符个数，不含结尾 `'\0'` | C++11 起二者等价 |
| `capacity` / `reserve` | 已分配容量 / 预分配空间 | 扩容策略与 `vector` 类似；`reserve` 不改变 `size` |
| `c_str` / `data` | 返回以 `'\0'` 结尾的 `const char*` | C++11 起 `data()` 也保证零结尾；用于 C 接口 |
| `npos` | `size_type(-1)`，表示「未找到」 | `find` 返回 `npos` 时不可用作下标 |
| `substr` | 返回新 `std::string`（拷贝） | 每次调用都分配内存，热路径应避免 |
| `std::string_view` | C++17 非拥有只读视图 `(ptr, size)` | 拷贝 O(1)、不分配；**不保证零结尾** |
| 视图生命周期 | 视图指向的数据由别人管理 | 底层销毁 / 扩容后悬空，未定义行为 |
| `find` 族 | `find` / `rfind` / `find_first_of` 返回下标或 `npos` | 大小写敏感；UTF-8 下按字节查找 |
| 拼接 | `operator+` 产生新临时对象；`+=` / `append` 原地追加 | 循环里 `s = s + x` 是 O(n²)，先 `reserve` 再用 `+=` |
| `to_string` / `stoi` | 格式化数值 / 解析数值 | `stoi` 受 locale 影响、越界抛异常、只解析前缀 |
| `charconv`（C++17） | `to_chars` / `from_chars`，无异常、无分配、无 locale | 高性能解析 / 输出首选；浮点支持依赖实现版本 |
| `std::format`（C++20） | 类型安全的格式串，替代 `sprintf` 与流拼接 | 需 C++20 库支持；老编译器可用 `{fmt}` |
| 编码与宽字符 | `char` 是字节；`std::wstring` 的宽度平台相关 | UTF-8 用 `std::string`；跨界用 UTF-8 + 显式转换 |

## 三、语法速查

```cpp
#include <charconv>
#include <string>
#include <string_view>

// 1. 构造与容量
std::string s = "hello";                  // 从字面量
std::string s2(5, 'x');                   // "xxxxx"
std::string s3(s, 1, 3);                  // 从 s[1] 起取 3 个字符："ell"
s.reserve(100);                           // 预留容量，避免多次扩容
s.resize(10, '?');                        // 改变 size，新增位置填 '?'

// 2. 查找与截取
std::size_t pos = s.find("ll");           // 首次出现下标
if (pos != std::string::npos) { /* 找到 */ }
std::string sub = s.substr(1, 2);         // 返回新字符串（分配）
std::string_view sv(s.data() + 1, 2);     // 视图截取，不分配

// 3. C 接口互转：c_str() 零结尾；string 修改后可能失效，不要长期保存
const char* c = s.c_str();
std::string back(c);

// 4. 拼接与比较
std::string out;
out.reserve(64);                          // 预留，避免反复重分配
out += "id=";                             // 原地追加，摊还 O(1)
out.append("42");
// C++20：s.starts_with("he")、s.ends_with("lo")、s.contains("ell")

// 5. 数值转换
int n1 = std::stoi("123");                // 抛 invalid_argument / out_of_range
std::string num = std::to_string(3.14);   // "3.140000"
int n2 = 0;
auto [ptr, ec] = std::from_chars("456x", "456x" + 4, n2);   // C++17，无异常
char buf[32];
auto res = std::to_chars(buf, buf + sizeof buf, 255);        // 输出 "255"

// 6. string_view
std::string_view view = "literal";         // 字面量有静态存储期，安全
std::string owner = "owned";
std::string_view v2 = owner;               // 只观察，不拥有
v2.remove_prefix(2);                       // 视图左端右移，O(1)
v2.remove_suffix(1);                       // 视图右端左移
```

## 四、代码示例

### 示例 1：SSO 与容量管理

```cpp
#include <iostream>
#include <string>

// 教学校验：字符缓冲区是否位于 string 对象内部（实现相关，标准不保证）
bool usesSSO(const std::string& s) {
    const char* p = s.data();
    const char* o = reinterpret_cast<const char*>(&s);
    return p >= o && p < o + sizeof(std::string);
}

int main() {
    std::string small = "hi";                    // 短字符串：内嵌缓冲区
    std::string large(100, 'x');                 // 长字符串：堆缓冲区
    std::cout << std::boolalpha
              << "small SSO=" << usesSSO(small)
              << " capacity=" << small.capacity() << '\n'
              << "large SSO=" << usesSSO(large)
              << " capacity=" << large.capacity() << '\n';

    std::string s;
    s.reserve(64);                               // 预留容量，size 仍为 0
    for (int i = 0; i < 50; ++i) s += 'a';       // 不再触发扩容
    std::cout << "size=" << s.size() << " capacity=" << s.capacity() << '\n';
}
```

**意义**：短字符串不分配堆内存，所以「大量短字符串」开销很小；但拷贝 / 移动短字符串要拷贝字符本身，而长字符串的移动只是指针交换。别把「移动一定比拷贝快」当作绝对规律。

### 示例 2：`find` / `substr` 切分、`c_str` 与拼接性能

```cpp
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

std::vector<std::string> split(const std::string& text, char delim) {
    std::vector<std::string> parts;
    for (std::size_t start = 0;;) {
        std::size_t pos = text.find(delim, start);      // 从 start 起找分隔符
        if (pos == std::string::npos) {                 // npos 表示未找到
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

int main() {
    for (const auto& t : split("alpha,beta,,gamma", ','))
        std::cout << '[' << t << ']';        // [alpha][beta][][gamma]
    std::cout << '\n';

    std::string name = "cpp";
    std::printf("%s\n", name.c_str());       // c_str() 零结尾，供 C 接口使用

    // 拼接：reserve + += 避免 O(n²) 的中间临时对象
    std::string out;
    out.reserve(64);
    for (int i = 0; i < 5; ++i) { out += "x"; out += std::to_string(i); }
    std::cout << out << '\n';                // x0x1x2x3x4
}
```

**注意**：`substr` 每次返回新 `std::string`（分配 + 拷贝）。切分大字符串且只需要「看」的阶段，可改用 `std::string_view` 返回视图，最后按需拷贝。`reserve` 只解决目标串的重分配，`std::to_string` 的临时对象仍在，高频场景可改用 `std::to_chars`。

### 示例 3：`string_view` 的语义与生命周期陷阱

```cpp
#include <iostream>
#include <string>
#include <string_view>

void print(std::string_view sv) {        // 参数用视图：不构造临时 string
    std::cout << '[' << sv << "] len=" << sv.size() << '\n';
}

int main() {
    std::string owner = "hello world";
    std::string_view view = owner;       // 非拥有：只保存指针与长度
    owner[0] = 'H';
    std::cout << view << '\n';           // Hello world（视图看到同一块内存）
    std::cout << view.substr(0, 5) << '\n';   // Hello：视图截取，不分配

    print("literal");                    // OK：字面量静态存储期
    print(std::string("temporary"));     // OK：临时对象活到本次调用结束

    // 危险 1：底层 string 销毁后视图悬空
    std::string_view dangling;
    {
        std::string local = "gone";
        dangling = local;
    }
    // std::cout << dangling;            // 未定义行为
}
```

**规则**：`string_view` 只能用于**调用期间保证底层数据存活且不被修改**的场景；它不保证零结尾，不能直接传给需要 `const char*` 的 C 接口。绝不把它存成类成员或容器元素，需要长期持有时拷贝成 `std::string`。

### 示例 4：数值转换与 `std::format` 概述

```cpp
#include <charconv>
#include <iostream>
#include <string>
#include <string_view>

int main() {
    // stoi / to_string：方便，但抛异常、受 locale 影响、只解析前缀
    try {
        int a = std::stoi("42abc");       // 解析 42，多余字符被忽略
        std::cout << "stoi -> " << a << '\n';
    } catch (const std::invalid_argument&) { std::cout << "invalid_argument\n"; }
      catch (const std::out_of_range&)     { std::cout << "out_of_range\n"; }
    std::cout << std::to_string(3.14) << '\n';       // 3.140000

    // from_chars：不抛异常、不分配、不受 locale 影响
    int value = 0;
    std::string_view input = "1234xyz";
    auto [ptr, ec] = std::from_chars(input.data(), input.data() + input.size(), value);
    if (ec == std::errc{})
        std::cout << value << " 剩余 "
                  << (input.data() + input.size() - ptr) << " 字节\n";

#if __cplusplus >= 202002L
    // std::format（C++20）：类型安全格式串，替代 sprintf 与流拼接
    // std::cout << std::format("{} + {} = {}, {:.2f}\n", 1, 2, 3, 3.14159);
#else
    std::cout << "C++20 起可用 std::format，旧环境可用 {fmt}\n";
#endif
}
```

**选择**：需要异常风格、代码简单时用 `stoi`；高频解析、服务端输入校验、对异常敏感的代码用 `from_chars`——错误通过 `errc` 返回，不中断控制流，也不分配内存。浮点的 `from_chars` / `to_chars` 早期 libstdc++ 未实现，用前确认编译器版本。`std::format` 是 C++20 内容，库不支持时可用 `{fmt}`（其设计来源，接口几乎一致）。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 保存 `c_str()` / `data()` 的返回值后继续修改字符串 | 扩容会重分配，指针悬空；写入 `'\0'` 也是未定义行为 | 需要长期持有时拷贝成 `std::string`，或每次重新取 |
| 返回局部 `std::string` 的 `string_view` | 视图不拥有数据，函数结束即悬空 | 返回 `std::string`，或让调用方提供存储 |
| 把 `string_view` 存成类成员 / 容器元素 | 底层字符串销毁后全部悬空 | 长期持有用 `std::string`；视图只在调用范围内使用 |
| 用 `printf("%s", str)` 打印 `std::string` | 传的是对象而非 `const char*`，未定义行为 | 用 `str.c_str()`，或改用 `std::cout` / `std::format` |
| 循环里 `s = s + chunk` 拼接 | 每次生成新临时对象并拷贝，总体 O(n²) | `reserve` 后用 `+=` / `append` |
| 热路径频繁 `substr` / `operator+` | 每处都分配内存 + 拷贝 | 只读切分用 `string_view`；预留容量后原地追加 |
| 默认 `stoi` 对任意输入都安全 | 空串 / 非数字抛 `invalid_argument`，越界抛 `out_of_range` | 校验结果 / 用 `from_chars` 走错误码路径 |

## 六、与其他主题的关系

- **前置**：[容器：vector、list、deque、map、set、unordered_map、unordered_set](../容器：vector、list、deque、map、set、unordered_map、unordered_set/README.md)——`std::string` 就是字符容器，扩容、容量、迭代器失效与 `vector` 同源。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——SSO、堆分配、移动语义与 `string` 的拷贝 / 移动开销直接相关。
- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——C 字符串、字面量、指针算术是理解 `c_str` 与视图的基础。
- **延伸**：[算法：排序、查找、遍历、变换](../算法：排序、查找、遍历、变换/README.md)——`find`、`substr`、`transform` 组合完成大小写转换、替换、切分。
- **延伸**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——`string_view`、`charconv`、`std::format` 是现代标准库演进的重点。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——SSO 阈值、临时对象、内存分配是字符串性能分析的核心。

## 七、自测与面试追问

1. `std::string` 的 SSO 是什么？它改变了哪些操作的复杂度？为什么 `sizeof(std::string)` 比「指针 + 长度」大得多？
2. `size()`、`capacity()`、`reserve()`、`resize()` 之间是什么关系？`shrink_to_fit` 为什么不保证生效？
3. `c_str()` 返回的指针什么时候会失效？为什么 C++11 起 `data()` 也保证零结尾？
4. `std::string_view` 与 `const std::string&`、`const char*` 三种参数形式相比各有什么优缺点？为什么视图不能保证零结尾？
5. 写出一个「切分字符串」的函数：分别用返回 `std::string` 与返回 `string_view` 实现，说明生命周期责任分别在哪一方。
6. 循环中用 `s = s + x` 拼接 N 段字符串的时间复杂度是多少？`reserve` + `+=` 能优化到什么程度？
