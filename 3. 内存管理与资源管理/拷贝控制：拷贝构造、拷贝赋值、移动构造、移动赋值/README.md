> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# 拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值

## 一、定位与解决的问题

一个类默认会得到编译器生成的五个特殊成员函数：**析构函数、拷贝构造函数、拷贝赋值运算符、移动构造函数、移动赋值运算符**。对只含 `int`、`std::string` 这类成员的类，默认版本就是正确的；但对**自己管理资源**的类（裸数组、`FILE*`、socket、锁），默认的逐成员拷贝会复制指针而不复制资源，于是两个对象析构时释放同一块内存——这就是**浅拷贝**引发的双重释放。

拷贝控制要回答三个问题：**拷贝对象时资源怎么复制**（深拷贝）、**赋值时旧资源怎么处理**（先释放再复制，并防自赋值）、**临时对象 / 将亡对象的资源能否直接窃取**（移动而非拷贝）。把这三个问题处理正确，类才能在容器、异常路径、返回值优化中行为一致。

C++11 之后，拷贝与移动构成一个完整的语义体系：拷贝表示「两个独立对象拥有等价资源」，移动表示「资源所有权转移，源对象进入有效但未指定状态」。理解二者的边界，是理解 `std::vector` 扩容、`unique_ptr` 转移、函数返回值的性能前提。

工程上最重要的原则是 **Rule of Zero（零法则）**：优先用 `std::string`、`std::vector`、`std::unique_ptr` 等已经正确实现五法则的成员，让自己的类**不写**任何特殊成员函数，编译器生成的版本自然正确。只有实现底层资源管理类型时，才需要手写五法则。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 拷贝构造 `T(const T&)` | 用同类型对象初始化新对象 | 参数必须传引用，否则无限递归；通常深拷贝 |
| 拷贝赋值 `operator=(const T&)` | 把已有对象的值赋给另一个已有对象 | 先处理自赋值，再释放旧资源，返回 `T&` |
| 移动构造 `T(T&&) noexcept` | 从将亡对象「窃取」资源 | 应声明 `noexcept`；被移动对象必须仍可析构 |
| 移动赋值 `operator=(T&&) noexcept` | 释放自身资源后接管源对象资源 | 同样处理自赋值并置空源对象 |
| 析构函数 `~T()` | 释放对象持有的资源 | 默认 `noexcept`；析构中抛异常会 `std::terminate` |
| 五法则 Rule of Five | 五个特殊成员函数需成套定义 | 定义了其中一个，通常五个都要考虑 |
| 零法则 Rule of Zero | 不手写任何特殊成员函数 | 用 RAII 成员表达资源，编译器版本全部正确 |
| 深拷贝 / 浅拷贝 | 复制资源本身 / 只复制指针值 | 管理资源的类必须深拷贝，否则双重释放 |
| 自赋值 | `a = a` | 先释放再复制会导致自己释放自己的资源 |
| copy-and-swap | 按值传参 + `swap` 实现赋值 | 天然支持拷贝 / 移动，提供强异常安全 |
| `=default` / `=delete` | 显式要求或禁止生成 | `=delete` 用于禁止拷贝；`=default` 保持平凡实现 |
| 隐式生成规则 | 声明拷贝 / 移动 / 析构会抑制其他函数生成 | 手写析构会让隐式移动构造不再生成 |

## 三、语法速查

```cpp
class T {
public:
    T();                                  // 默认构造
    T(const T&);                          // 拷贝构造
    T(T&&) noexcept;                      // 移动构造
    T& operator=(const T&);               // 拷贝赋值
    T& operator=(T&&) noexcept;           // 移动赋值
    ~T();                                 // 析构
};

// 显式默认 / 删除
T(const T&) = default;                    // 要求编译器生成
T& operator=(const T&) = delete;          // 禁止拷贝赋值
T(T&&) = default;

// 拷贝赋值的三步：自赋值检查 -> 释放旧资源 -> 深拷贝
// 移动的两步：窃取资源 -> 把源对象置为「有效但未指定」状态

// 按值传参 + swap：一次实现覆盖拷贝与移动，且强异常安全
// T& operator=(T other) noexcept { swap(other); return *this; }

```

## 四、代码示例

### 示例 1：完整实现五法则的动态数组类

```cpp
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <utility>

class Buffer {
public:
    explicit Buffer(std::size_t n) : data_(new int[n]{}), size_(n) {}
    ~Buffer() { delete[] data_; }

    Buffer(const Buffer& o) : data_(new int[o.size_]), size_(o.size_) {   // 深拷贝
        std::copy(o.data_, o.data_ + size_, data_);
    }

    Buffer& operator=(const Buffer& o) {                                  // 拷贝赋值
        if (this != &o) { Buffer tmp(o); swap(tmp); }                     // copy-and-swap
        return *this;
    }

    Buffer(Buffer&& o) noexcept : data_(o.data_), size_(o.size_) {        // 移动构造
        o.data_ = nullptr;
        o.size_ = 0;
    }

    Buffer& operator=(Buffer&& o) noexcept {                              // 移动赋值
        if (this != &o) {
            delete[] data_;
            data_ = o.data_;
            size_ = o.size_;
            o.data_ = nullptr;
            o.size_ = 0;
        }
        return *this;
    }

    void swap(Buffer& o) noexcept {
        std::swap(data_, o.data_);
        std::swap(size_, o.size_);
    }

    std::size_t size() const { return size_; }

private:
    int* data_;
    std::size_t size_;
};

int main() {
    Buffer a(3);
    Buffer b = a;              // 拷贝构造
    Buffer c = std::move(a);   // 移动构造，a 变为空可析构
    b = c;                     // 拷贝赋值
    c = std::move(b);          // 移动赋值
    std::cout << c.size() << '\n';
}
```

**要点**：移动构造 / 移动赋值把源对象指针置空，保证源对象析构时不会释放已被窃取的资源；被移动对象之后只能析构或重新赋值，不能假设其内容。

### 示例 2：noexcept 移动构造与 vector 扩容

```cpp
#include <iostream>
#include <string>
#include <utility>
#include <vector>

struct Good {
    std::string s;
    explicit Good(std::string v) : s(std::move(v)) {}
    Good(const Good& o) : s(o.s) { std::cout << "拷贝\n"; }
    Good(Good&& o) noexcept : s(std::move(o.s)) { std::cout << "移动\n"; }
};

struct Bad {   // 移动构造缺少 noexcept：扩容时退化为拷贝
    std::string s;
    explicit Bad(std::string v) : s(std::move(v)) {}
    Bad(const Bad& o) : s(o.s) { std::cout << "拷贝\n"; }
    Bad(Bad&& o) : s(std::move(o.s)) { std::cout << "移动\n"; }
};

int main() {
    std::vector<Good> g;
    g.reserve(2);
    g.emplace_back("a");
    g.emplace_back("b");
    g.emplace_back("c");        // 扩容：Good 输出「移动」

    std::vector<Bad> b;
    b.reserve(2);
    b.emplace_back("a");
    b.emplace_back("b");
    b.emplace_back("c");        // 扩容：Bad 输出「拷贝」
}
```

**原因**：`vector` 扩容要把旧元素搬到新缓冲区。若移动构造不是 `noexcept` 而拷贝构造可用，标准库会选择拷贝，以保证「搬一半抛异常时」的强异常安全。因此**移动构造 / 移动赋值应尽量声明 `noexcept`**。

### 示例 3：零法则与 `=delete`

```cpp
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct RuleOfZero {                  // 成员自己管理资源，五件套全交给编译器
    std::string name;
    std::vector<int> values;
    std::unique_ptr<int> cache;
};

class NonCopyable {
public:
    NonCopyable() = default;
    NonCopyable(const NonCopyable&) = delete;
    NonCopyable& operator=(const NonCopyable&) = delete;
    std::mutex m;                    // mutex 本身不可拷贝
};

int main() {
    RuleOfZero a;
    RuleOfZero b = std::move(a);     // 隐式移动构造可用
    NonCopyable n;
    // NonCopyable m = n;            // 编译错误：拷贝被删除
}
```

**要点**：`RuleOfZero` 的成员里 `std::unique_ptr` 不可拷贝，因此它的拷贝构造被隐式定义为删除，移动构造正常生成——这正是我们想要的行为。自己管理资源是例外，不是常态。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 拷贝赋值不释放旧资源 | 内存 / 句柄泄漏 | 先释放或使用 copy-and-swap |
| 拷贝赋值不检查自赋值 | `a = a` 时先释放了自己的资源 | 判断 `this != &other`，或用 copy-and-swap |
| 手写析构后仍依赖隐式移动 | 声明析构会抑制移动构造生成 | 五法则成套定义，或改用零法则 |
| 移动构造未声明 `noexcept` | `vector` 扩容退化为拷贝 | 移动操作标记 `noexcept`（不抛异常时） |
| 移动后继续读取源对象内容 | 源对象处于有效但未指定状态 | 只析构或重新赋值；需要保留时不要移动 |
| 析构函数中抛异常 | 栈展开时再次抛出导致 `std::terminate` | 析构函数标记 `noexcept`，内部吞掉异常 |

## 六、与其他主题的关系

- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../../2.%20面向对象编程/构造函数、析构函数、拷贝构造、赋值运算符/README.md)——特殊成员函数的基本语法与调用时机。
- **前置**：[栈、堆、静态存储区、内存布局](../栈、堆、静态存储区、内存布局/README.md)——资源在堆上时，拷贝控制才真正重要。
- **延伸**：[右值引用、移动语义、完美转发](../右值引用、移动语义、完美转发/README.md)——移动构造背后的值类别与引用折叠规则。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——零法则最常用的成员类型。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——析构函数是资源释放的唯一可靠位置。

## 七、自测与面试追问

1. 编译器在什么条件下会隐式生成拷贝构造、移动构造？声明析构函数会带来什么影响？
2. 浅拷贝为什么会导致双重释放？请给出一个具体的类与崩溃过程。
3. 拷贝赋值需要处理哪三件事？copy-and-swap 如何同时获得异常安全与代码复用？
4. 移动构造为什么应声明 `noexcept`？`vector` 扩容时 `move_if_noexcept` 的选择逻辑是什么？
5. 被移动对象处于什么状态？标准保证了什么、没保证什么？哪些操作仍然合法？
6. 什么是零法则？为什么它比手写五法则更推荐？什么情况下必须手写？
