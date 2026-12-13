> 所属章节：[6. 现代 C++ 特性](../README.md)｜[返回知识库总目录](../../README.md)

# 右值引用与移动语义

## 一、定位与解决的问题

移动语义是 C++11 的分水岭特性：它让对象能把内部资源（堆内存、文件句柄、`unique_ptr`）**转移**给另一个对象，而不是深拷贝一遍再销毁原对象。支撑它的是右值引用（`T&&`）与值类别体系——编译器借此区分「马上要销毁的对象」和「还要继续使用的对象」，从而安全地「偷」资源。第 3 章已经拆开讲了内存、对象模型、拷贝控制与智能指针；本篇站在现代 C++ 的语言演进与工程用法角度，把移动语义的规则、写法与坑一次收拢。

演进脉络值得记住：C++03 的返回值优化（RVO）已经能在返回临时对象时省略拷贝，但只是编译器优化；C++11 引入右值引用、移动构造/赋值、`std::move` 与 `std::forward`，并规定返回局部变量时按右值处理（隐式移动）；C++17 把「纯右值初始化对象」的拷贝消除**强制化**（guaranteed copy elision），`T t = T();` 不再需要任何移动/拷贝构造函数存在；C++20 后移动语义继续与 `constexpr`、协程、ranges 等特性结合。

移动语义最容易出问题的地方不是语法，而是**何时真的移动、何时悄悄退化**：对 `const` 对象调用 `std::move` 仍是拷贝；移动构造没标 `noexcept`，`vector` 扩容就会退化为拷贝；移动后继续读源对象的值是未指定行为；函数返回时画蛇添足写 `std::move` 还可能抑制 RVO。本主题的目标是：能写出正确的移动操作、能判断一次赋值/返回到底发生了几次拷贝或移动，并能在泛型代码里正确使用完美转发。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 值类别 | 左值（lvalue，有名字可取地址）、将亡值（xvalue）、纯右值（prvalue） | 右值引用绑定右值，左值引用绑定左值 |
| 右值引用 `T&&` | C++11 引入，只能绑定右值，可延长临时对象生命周期 | `T&&` 出现在模板推导中时才可能是转发引用 |
| 转发引用 | `T&&`（`T` 被推导）或 `auto&&`；引用折叠决定最终类型 | 左值实参推导为 `T&`，右值实参推导为 `T&&` |
| `std::move` | 本质是 `static_cast<T&&>`，只是把表达式转成右值 | 它本身不移动任何东西 |
| `std::forward<T>` | 条件转换：`T` 为左值引用时保持左值，否则转右值 | 泛型代码转发实参必须用它 |
| 移动构造 | 接管源对象资源并重置源对象 | 通常标 `noexcept`；源对象进入「有效但未指定」状态 |
| 移动赋值 | 先释放自身资源，再接管；需处理自赋值 | 自赋值时不能先删自己的资源 |
| 五法则 / 零法则 | 拷贝/移动/析构的声明互相抑制隐式生成 | 优先零法则：让编译器生成，或只管理单一资源 |
| RVO / NRVO | 返回值优化省略拷贝/移动；C++17 起对纯右值强制生效 | 返回局部变量不要写 `std::move` |
| 隐式移动 | 返回局部变量或按值参数时，重载决议按右值处理 | C++17 起该场景通常直接被拷贝消除 |
| `noexcept` 与容器 | `vector` 扩容用 `std::move_if_noexcept`：移动可能抛出且可拷贝时改用拷贝 | 移动构造标 `noexcept` 才能享受扩容移动 |
| 被移动后状态 | 标准库类型为「有效但未指定」（valid but unspecified） | 只能析构/赋值/重新赋值，不要读旧值 |
| 移动与 `const` | `const T` 对象只能绑定 `const T&`，无法调用 `T(T&&)` | 对 `const` 对象 `std::move` 静默退化为拷贝 |

## 三、语法速查

```cpp
// —— 手写移动构造 / 移动赋值（完整实现见示例 1）——
class Buffer {
public:
    Buffer(Buffer&& other) noexcept;                 // 移动构造：窃取资源
    Buffer& operator=(Buffer&& other) noexcept;      // 移动赋值：先释放再接管
    ~Buffer();
};

// —— std::move：只是类型转换 ——
std::string s = "hello";
std::string t = std::move(s);       // 调用移动构造，s 有效但未指定
// const std::string cs = "x";
// std::string u = std::move(cs);   // 实际是拷贝：const 无法移动

// —— std::forward：保持值类别的转发 ——
template <typename T>
void wrapper(T&& arg) {             // 转发引用
    target(std::forward<T>(arg));   // 左值仍左值，右值仍右值
}
```

## 四、代码示例

### 示例 1：手写移动构造与移动赋值

```cpp
#include <cstddef>
#include <iostream>
#include <utility>

class Buffer {
public:
    explicit Buffer(std::size_t n) : data_(new int[n]{}), size_(n) {}

    Buffer(const Buffer& other)                      // 拷贝：深拷贝
        : data_(new int[other.size_]), size_(other.size_) {
        for (std::size_t i = 0; i < size_; ++i) data_[i] = other.data_[i];
    }
    Buffer& operator=(const Buffer&) = delete;       // 拷贝赋值：禁止，保持五法则完整

    Buffer(Buffer&& other) noexcept                  // 移动：接管指针
        : data_(other.data_), size_(other.size_) {
        other.data_ = nullptr;
        other.size_ = 0;
    }
    Buffer& operator=(Buffer&& other) noexcept {     // 移动赋值
        if (this != &other) {
            delete[] data_;
            data_ = other.data_;
            size_ = other.size_;
            other.data_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    ~Buffer() { delete[] data_; }
    std::size_t size() const { return size_; }

private:
    int* data_ = nullptr;
    std::size_t size_ = 0;
};

int main() {
    Buffer a(1024);
    Buffer b = a;                 // 拷贝构造：深拷贝 1024 个 int
    Buffer c = std::move(a);      // 移动构造：只接管指针与长度，a 变为空
    std::cout << b.size() << ' ' << c.size() << ' ' << a.size() << '\n';
    // 输出：1024 1024 0
}
```

**要点**：移动构造只做两次赋值（接管指针与长度），复杂度从 O(n) 降到 O(1)；但必须把源对象置为「可析构、可赋值」状态，否则它的析构函数会释放已被接管的内存，造成重复释放。

### 示例 2：返回值的隐式移动与 RVO

```cpp
#include <iostream>
#include <string>
#include <utility>

struct Holder {
    std::string data;
    std::string release() { return std::move(data); }  // 返回成员：需要显式 move
};

std::string makeGood() {
    std::string s(1000, 'x');
    return s;                    // 隐式移动 / NRVO；写成 return std::move(s) 会抑制 NRVO
}

int main() {
    std::string a = makeGood();
    Holder h{"abc"};
    std::string c = h.release();
    std::cout << a.size() << ' ' << c << '\n';
    // 输出：1000 abc
}
```

**要点**：返回局部变量时编译器会自动按右值处理（隐式移动），并在可能时直接省略构造（RVO/NRVO）；`return std::move(局部变量)` 会阻止 NRVO，通常更慢。返回**成员变量**则不同：成员是左值，必须显式 `std::move` 才会移动。

### 示例 3：noexcept 决定 vector 扩容是移动还是拷贝

```cpp
#include <iostream>
#include <vector>

struct ThrowyMove {
    ThrowyMove() = default;
    ThrowyMove(const ThrowyMove&) { std::cout << "copy\n"; }
    ThrowyMove(ThrowyMove&&) noexcept(false) { std::cout << "throwing move\n"; }
};

struct NoThrowMove {
    NoThrowMove() = default;
    NoThrowMove(const NoThrowMove&) { std::cout << "copy\n"; }
    NoThrowMove(NoThrowMove&&) noexcept { std::cout << "noexcept move\n"; }
};

int main() {
    std::vector<NoThrowMove> v1;
    v1.reserve(1);
    v1.emplace_back();
    v1.emplace_back();            // 扩容：移动构造是 noexcept，选择移动

    std::vector<ThrowyMove> v2;
    v2.reserve(1);
    v2.emplace_back();
    v2.emplace_back();            // 扩容：移动可能抛异常且可拷贝，退化为拷贝
    // 实际输出：noexcept move / copy
}
```

**要点**：`vector` 扩容要保证强异常安全，因此用 `std::move_if_noexcept`：只有移动构造 `noexcept`（或类型不可拷贝）时才移动。给移动构造标 `noexcept` 不是可选项，而是性能契约。

### 示例 4：完美转发与工厂函数

```cpp
#include <memory>
#include <string>
#include <utility>

class Person {
public:
    Person(std::string name, int age) : name_(std::move(name)), age_(age) {}
private:
    std::string name_;
    int age_;
};

template <typename T, typename... Args>
std::unique_ptr<T> make(Args&&... args) {          // 转发引用包
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

int main() {
    auto p = make<Person>(std::string("Tom"), 18); // 右值：forward 后仍右值
    std::string name = "Ann";
    auto q = make<Person>(name, 20);               // 左值：forward 后仍左值，发生拷贝
    (void)p; (void)q;
}
```

**要点**：`Args&&...` 在模板中每个 `Args` 独立推导，左值得到 `T&`、右值得到 `T&&`；`std::forward<Args>(args)...` 保证下层构造拿到与调用方完全一致的值类别。漏写 `std::forward` 会让所有实参都以左值传递，移动语义失效。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 对 `const` 对象使用 `std::move` | `const T&&` 无法绑定 `T(T&&)`，只能拷贝 | 移动语义只对非 const 右值有效；接口按值接收再 move |
| `return std::move(局部变量);` | 返回值变成右值表达式，NRVO 被抑制 | 直接 `return 局部变量;` |
| 移动后继续读取源对象内容 | 标准库类型处于「有效但未指定」状态 | 移动后只做析构/赋值/清空，不依赖旧值 |
| 移动构造未标 `noexcept` | `vector` 扩容时退化为拷贝，性能骤降 | 移动构造/赋值一律标 `noexcept`（除非确实会抛） |
| 移动构造忘了重置源对象 | 源对象析构时重复释放资源 | 移动后把指针置空、容器清空、句柄置无效 |
| 在移动赋值里忘记自赋值检查 | 先 `delete` 自己的资源再接管，自己已被清空 | 先判断 `this != &other`，或用 swap 实现 |
| 泛型中转发了但没写 `std::forward` | 实参统一按左值传递，移动/拷贝语义丢失 | 用 `std::forward<Args>(args)...`，不要用 `std::move` 代劳 |
| 自移动 `x = std::move(x)` | 结果通常有效但未指定，逻辑上几乎总是错误 | 避免自赋值场景，或显式判断 |

## 六、与其他主题的关系

- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——移动语义的原理、拷贝控制五法则、智能指针的资源模型。
- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器扩容、`emplace_back`、算法对移动的依赖。
- **前置**：[统一初始化](../统一初始化/README.md)——初始化过程中的拷贝省略与移动构造选择。
- **延伸**：[智能指针](../智能指针/README.md)——`std::unique_ptr` 是 move-only 类型的典型代表。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——`std::thread`、`std::future` 通过移动转移执行体与结果。
- **延伸**：[第 7 章 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——`noexcept` 与异常安全保证的关系。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——移动语义减少分配与拷贝的实际收益。

## 七、自测与面试追问

1. 右值引用 `T&&` 能绑定哪些表达式？为什么 `T&&` 在模板中可能是转发引用，而在普通函数参数中不是？
2. `std::move` 到底做了什么？为什么说它「不移动任何东西」？
3. 移动构造与拷贝构造在资源管理上的本质区别是什么？移动后源对象必须满足什么条件？
4. 为什么移动构造通常要标 `noexcept`？`vector` 扩容在移动可能抛异常时会怎么处理？
5. 返回值优化（RVO/NRVO）与 `std::move` 是什么关系？为什么 `return std::move(x);` 通常更差？
6. `std::forward` 与 `std::move` 的区别是什么？在完美转发中为什么必须用 `std::forward<T>`？
7. 什么是「有效但未指定状态」？列举三种标准库类型被移动后的典型表现。
8. 如果类只声明了析构函数，隐式移动操作还会生成吗？五法则与零法则分别适用什么场景？
