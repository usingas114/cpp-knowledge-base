> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 拷贝开销与移动优化

## 一、定位与解决的问题

拷贝是 C++ 中最常见的隐性成本：源码里看不到 `memcpy` 和内存分配，但按值传参、按值返回、容器插入与扩容、字符串拼接都在制造临时对象和深拷贝。一次大对象的拷贝往往是「一次分配 + 一次整块内存搬运」，在热路径上反复发生就会成为主要开销。性能优化的第一步不是写移动构造，而是**识别哪些拷贝本来就不该发生**。

C++11 引入移动语义、C++17 把部分复制消除（copy elision）提升为语言保证，规则因此变得微妙：返回局部对象的 `return s;` 现代编译器会直接构造在调用方空间（RVO/NRVO），既不拷贝也不移动；而 `return std::move(s);` 反而会抑制 NRVO，强制一次移动。`std::move` 本身不移动任何东西，它只是一个到右值引用的类型转换；对 `const` 对象使用它会静默退化为拷贝。

真正决定收益的是**对象大小与资源归属**：持有堆内存的大对象（`std::string` 长串、`std::vector`、`std::unique_ptr`）移动是 O(1) 的指针接管；使用小对象优化（SSO）的短字符串、`std::array` 这类数据就在对象内部的对象，移动与拷贝的成本接近。理解这套规则后，`emplace_back`、`reserve`、sink 参数、`noexcept` 移动构造这些手段才有明确的适用边界。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 拷贝构造 / 拷贝赋值 | 从同类型左值创建新对象 / 赋给已有对象 | 深拷贝通常伴随分配与整块搬运 |
| 移动构造 / 移动赋值 | 接管源对象的资源（指针、缓冲区） | 源对象进入「有效但未指定」状态 |
| RVO / NRVO | 返回值优化 / 具名返回值优化，省略返回时的拷贝 | NRVO 非强制，但主流编译器默认开启 |
| 复制消除（copy elision） | C++17 起以纯右值初始化对象时保证省略 | `T x = T();` 与按值返回临时对象不再有拷贝 |
| `std::move` | 无条件转换为右值引用，本身不产生移动 | 移动发生在随后调用的移动构造/赋值中 |
| 右值引用 `T&&` | 绑定临时对象或被 `move` 的对象 | 是移动构造的形参类型，不延长生命周期 |
| `emplace_back` | 在容器缓冲区上原地构造元素 | 省去临时对象，但参数直接转发可能触发隐式转换 |
| `noexcept` 移动 | 声明不抛异常的移动构造/赋值 | `vector` 扩容时只有 `noexcept` 移动才会被采用 |
| 小对象优化（SSO） | 短字符串把字符存在对象内部 | 此类对象 move 与 copy 成本接近 |
| 悬挂引用风险 | 移动/返回后源对象被继续使用 | 移动后只可析构、重新赋值或 `clear` |

## 三、语法速查

```cpp
#include <string>
#include <utility>
#include <vector>

// 1. 按值返回局部对象：让编译器做 RVO/NRVO，不要画蛇添足 std::move
std::string make() {
    std::string s = "hello";
    return s;                        // NRVO 或移动，零额外拷贝
}

// 2. std::move 只是类型转换，真正移动发生在构造/赋值时
std::string a = "abc";
std::string b = std::move(a);        // 移动构造：偷走 a 的缓冲区
// a 现在「有效但未指定」，不要依赖其内容

// 3. 对 const 对象 move 会退化为拷贝（const 右值无法绑定 T&&）
const std::string c = "xyz";
std::string d = std::move(c);        // 实际调用拷贝构造

// 4. 原位构造 vs 先构造再移动
std::vector<std::string> v;
v.emplace_back(10, 'x');             // 直接在容器内存上构造，无临时对象
v.push_back(std::string(10, 'x'));   // 构造临时对象，再移动进容器

// 5. 移动构造应标 noexcept，否则 vector 扩容会退化为拷贝
struct Buffer {
    Buffer(Buffer&&) noexcept = default;
    Buffer& operator=(Buffer&&) noexcept = default;
};

// 6. 循环拼接字符串：避免 s = s + piece 的 O(n^2)
std::string s;
s.reserve(total_size);               // 预留容量，避免反复扩容
for (const auto& piece : pieces) s += piece;

// 7. 从容器取出元素：move 出来避免拷贝
std::string take_last(std::vector<std::string>& vs) {
    std::string r = std::move(vs.back());
    vs.pop_back();
    return r;
}
```

## 四、代码示例

### 示例 1：RVO / NRVO 与 `return std::move`

```cpp
#include <iostream>
#include <string>
#include <utility>

struct Tracked {
    std::string name;
    static inline int copies = 0, moves = 0;   // C++17 inline 静态成员
    explicit Tracked(std::string n) : name(std::move(n)) {}
    Tracked(const Tracked& o) : name(o.name) { ++copies; }
    Tracked(Tracked&& o) noexcept : name(std::move(o.name)) { ++moves; }
};

Tracked makeNRVO() {
    Tracked t("nrvo");
    return t;                     // NRVO：直接构造到调用方
}

Tracked makeWithMove() {
    Tracked t("move");
    return std::move(t);          // 抑制 NRVO，强制一次移动
}

int main() {
    Tracked a = makeNRVO();
    std::cout << "NRVO: copies=" << Tracked::copies
              << " moves=" << Tracked::moves << '\n';   // 通常 0 / 0
    Tracked b = makeWithMove();
    std::cout << "move: copies=" << Tracked::copies
              << " moves=" << Tracked::moves << '\n';   // moves=1
    std::cout << a.name << ' ' << b.name << '\n';
}
```

**要点**：`return std::move(t);` 会让编译器无法应用 NRVO（具名对象被显式转成右值），只能老老实实做一次移动。正确的写法是 `return t;`，让编译器选择最省的方式。可以用 `-fno-elide-constructors`（GCC/Clang）观察关闭消除后的构造次数。

### 示例 2：移动的收益边界——大对象、`const` 对象、小对象

```cpp
#include <iostream>
#include <string>
#include <utility>

int main() {
    std::string big(1 << 20, 'x');        // 1MB 缓冲区
    std::string moved = std::move(big);   // O(1)：只交换指针
    std::cout << "big=" << big.size() << " moved=" << moved.size() << '\n';
    // big 通常为空，但标准只保证「有效但未指定」，不要依赖具体内容

    const std::string c = "const";
    std::string d = std::move(c);         // 拷贝：const 阻止了移动
    std::string small = "hi";             // 短串走 SSO，数据在对象内
    std::string e = std::move(small);     // 移动不会比拷贝快
    std::cout << d << ' ' << e << '\n';
}
```

**要点**：移动的收益与「对象持有的资源量」成正比。持有堆内存的大对象移动是常数时间；SSO 短字符串、小 `std::array`、纯标量聚合体移动约等于拷贝。对 `const` 对象、对 `const&` 形参调用 `std::move` 都只会得到拷贝。

### 示例 3：`emplace_back` 与 `push_back` 的构造次数

```cpp
#include <iostream>
#include <string>
#include <vector>

struct Item {
    std::string s;
    static inline int ctor = 0, copy = 0, move = 0;
    explicit Item(const char* p) : s(p) { ++ctor; }
    Item(const Item& o) : s(o.s) { ++copy; }
    Item(Item&& o) noexcept : s(std::move(o.s)) { ++move; }
};

int main() {
    std::vector<Item> v;
    v.reserve(4);                       // 排除扩容干扰
    v.emplace_back("emplace");          // 原位构造：ctor 一次
    v.push_back(Item("push"));          // 临时对象 + 移动进容器
    std::cout << "ctor=" << Item::ctor << " copy=" << Item::copy
              << " move=" << Item::move << '\n';
    // 典型输出：ctor=2 copy=0 move=1；emplace 路线只构造一次
}
```

**要点**：`emplace_back` 把参数完美转发给构造函数，省掉临时对象与一次移动；`push_back` 若传的是已构造对象则多一次移动。但 `emplace_back` 直接转发参数，遇到有隐式转换的构造函数可能产生意外（尤其当构造函数是 `explicit` 以外的形式），必要时仍应用 `push_back` + 显式类型。

### 示例 4：移动构造是否为 `noexcept` 决定扩容行为

```cpp
#include <iostream>
#include <string>
#include <vector>

struct NoThrowMove {
    std::string data;
    NoThrowMove() = default;
    NoThrowMove(const NoThrowMove& o) : data(o.data) { std::cout << "copy\n"; }
    NoThrowMove(NoThrowMove&& o) noexcept : data(std::move(o.data)) { std::cout << "move\n"; }
};

struct ThrowingMove {
    std::string data;
    ThrowingMove() = default;
    ThrowingMove(const ThrowingMove& o) : data(o.data) { std::cout << "copy\n"; }
    ThrowingMove(ThrowingMove&& o) : data(std::move(o.data)) { std::cout << "move\n"; } // 未标 noexcept
};

int main() {
    std::cout << "-- NoThrowMove --\n";
    std::vector<NoThrowMove> a;
    a.reserve(1);
    for (int i = 0; i < 3; ++i) a.push_back(NoThrowMove{});  // 扩容搬移用 move

    std::cout << "-- ThrowingMove --\n";
    std::vector<ThrowingMove> b;
    b.reserve(1);
    for (int i = 0; i < 3; ++i) b.push_back(ThrowingMove{}); // 扩容搬移退化为 copy
}
```

**要点**：`vector` 扩容要保证强异常安全，移动构造未标 `noexcept` 时无法保证「搬移中途失败还能恢复原状态」，于是标准库改用拷贝。实测会看到 `ThrowingMove` 在扩容时打印 `copy`。所以**移动构造/移动赋值应尽量标 `noexcept`**，这是性能优化而非细节。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| `return std::move(局部变量)` | 抑制 NRVO，反而多一次移动 | 直接 `return 局部变量;` |
| 对 `const` 对象 `std::move` | `const T&&` 无法匹配 `T&&`，退化为拷贝 | 确认对象可修改再移动，或别用 `move` |
| 移动后继续读取源对象 | 处于有效但未指定状态，内容不可依赖 | 移动后只析构、重新赋值或 `clear` |
| 移动构造未标 `noexcept` | `vector` 扩容为保证异常安全改用拷贝 | 移动构造/赋值加 `noexcept` |
| 期待小对象 move 提速 | SSO 的 `string`、`array` 数据在对象内部 | 小对象按值传递即可，别为 move 改造接口 |
| 循环里 `s = s + piece` | 每次产生新临时串，整体 O(n²) | `+=`、`append`，必要时 `reserve` |
| `emplace_back` 万能论 | 参数完美转发，可能触发意外的隐式转换 | 关注构造函数签名，必要时显式构造 |
| 对 `const&` 形参 `std::move` | 只能移动借来的对象且被 `const` 阻止 | 需要接管所有权时按值传参再 `move`（sink 参数） |

## 六、与其他主题的关系

- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——拷贝控制、RAII 与移动语义的完整规则。
- **前置**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——右值引用、完美转发与 `std::move` 的类型系统基础。
- **前置**：[时间、空间复杂度](../时间、空间复杂度/README.md)——扩容搬移的均摊成本正是拷贝/移动优化的目标。
- **延伸**：[缓存友好、数据布局](../缓存友好、数据布局/README.md)——拷贝的底层成本是搬运字节数与访问模式。
- **延伸**：[内存分配器](../内存分配器/README.md)——每次深拷贝都可能是两次分配，减少拷贝即减少分配压力。
- **延伸**：[性能测试与剖析](../性能测试与剖析/README.md)——用构造/析构计数与基准测试证明优化有效。

## 七、自测与面试追问

1. RVO 与 NRVO 分别是什么？C++17 对哪些情形的复制消除作出了强制保证？
2. 为什么 `return std::move(x);` 可能比 `return x;` 更慢？编译器分别做了什么？
3. `std::move` 本身做了什么工作？为什么对 `const` 对象使用它会变成拷贝？
4. 移动后的对象处于什么状态？哪些操作在移动后仍然安全？
5. `vector` 扩容时如何决定移动还是拷贝元素？这与异常安全有什么关系？
6. `emplace_back` 一定比 `push_back` 快吗？请举出反例并解释。
7. 什么情况下拷贝比移动更划算？请从对象大小与资源归属两方面说明。
8. 如何系统地定位代码中不必要的拷贝？构造/析构计数、`-ftime-report`、profile 各自能发现什么？
