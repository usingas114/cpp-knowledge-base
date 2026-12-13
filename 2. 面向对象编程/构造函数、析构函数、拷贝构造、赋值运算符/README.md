> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# 构造函数、析构函数、拷贝构造、赋值运算符

## 一、定位与解决的问题

一个 C++ 对象的一生由**特殊成员函数**（special member functions）管理：构造函数在对象诞生时建立不变量，析构函数在对象消亡时收尾，拷贝构造与拷贝赋值负责「从另一个对象复制出一个等价对象」。编译器会隐式地为你生成这些函数，成员逐个拷贝、逐个销毁——只要类里只有普通数据（`int`、`std::string`、`std::vector`），默认版本就够用，这被称为**零法则**（Rule of Zero）。

麻烦从「类自己持有资源」开始：裸指针、文件句柄、socket、锁。默认生成的拷贝是**浅拷贝**（shallow copy），两个对象指向同一份资源，析构两次就是双重释放；默认析构也不会释放你 `new` 出来的内存。于是就有了**三法则**（Rule of Three）：需要自定义析构函数，通常也需要自定义拷贝构造和拷贝赋值；C++11 引入移动语义后扩展为**五法则**（Rule of Five）。

理解本篇还绕不开一个底层事实：**成员在进入构造函数体之前就已经被初始化**。初始化列表决定如何初始化，初始化顺序由成员的**声明顺序**决定，与列表书写顺序无关。引用、`const` 成员、没有默认构造函数的成员，也只能通过初始化列表初始化。这是面试的高频题，也是无数「值莫名其妙」缺陷的来源。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 构造函数（constructor） | 对象创建时自动调用，负责建立不变量 | 无返回类型；可重载；可以 `explicit`；可以 `= default` / `= delete` |
| 默认构造函数 | 可不带实参调用 | 一旦用户声明了其他构造函数，默认版本就不再隐式生成 |
| 转换构造函数 | 单参数（或其余参数有默认值）的构造函数 | 默认允许隐式转换，`explicit` 可关闭 |
| 成员初始化列表 | 冒号后「成员(初值)」依次初始化 | 引用、`const` 成员、无默认构造成员的唯一初始化途径 |
| 初始化顺序 | 基类 → 成员（按声明顺序）→ 构造函数体 | 与初始化列表书写顺序无关，`-Wreorder` 可提示 |
| 拷贝构造函数 | `T(const T&)`，用同类型对象初始化新对象 | 按值传参/返回可能触发；现代编译器会用 RVO 省略 |
| 拷贝赋值运算符 | `T& operator=(const T&)` | 必须处理自赋值，返回 `*this` 以支持链式赋值 |
| 移动构造 / 移动赋值 | `T(T&&)`、`T& operator=(T&&) noexcept` | 转移资源而非复制；细节见第 3 章「右值引用」 |
| 析构函数（destructor） | `~T()`，对象生命周期结束时自动调用 | 无参数、不能重载；析构顺序与构造相反 |
| 「特殊成员函数」默认生成 | 默认构造、析构、拷贝构造、拷贝赋值、移动操作 | `= default` 显式使用，`= delete` 显式禁用 |
| 三法则（Rule of Three） | 自定义析构 → 通常也要自定义拷贝构造和拷贝赋值 | 防止浅拷贝引发的双重释放 |
| 五法则（Rule of Five） | 三法则 + 移动构造 + 移动赋值 | 移动操作应标 `noexcept`，否则容器扩容退化为拷贝 |
| 零法则（Rule of Zero） | 资源交给 RAII 成员，特殊成员全部用默认 | 现代 C++ 的首选方案 |
| 委托构造 / 继承构造 | 构造函数调用同类另一构造；`using Base::Base;` | 均为 C++11；避免重复的初始化逻辑 |

## 三、语法速查

```cpp
class Widget {
public:
    Widget();                                   // 默认构造（声明）
    explicit Widget(int id);                    // 转换构造：禁止 int 隐式转 Widget
    Widget(const Widget&);                      // 拷贝构造
    Widget& operator=(const Widget&);           // 拷贝赋值
    Widget(Widget&&) noexcept;                  // 移动构造（C++11）
    Widget& operator=(Widget&&) noexcept;       // 移动赋值（C++11）
    ~Widget();                                  // 析构

private:
    int id_ = 0;                                // 类内默认值（C++11）
    std::string name_;
};

// 初始化列表：按成员声明顺序初始化；引用、const、无默认构造成员只能这样初始化
Widget::Widget(int id) : id_(id), name_("widget") {}

// 委托构造：复用另一个构造函数，避免重复逻辑
Widget::Widget() : Widget(0) {}

// 拷贝构造 / 拷贝赋值的完整实现（深拷贝、自赋值保护）见示例 3

// 现代写法：显式 default / delete
struct NoCopy {
    NoCopy() = default;
    NoCopy(const NoCopy&) = delete;             // 禁止拷贝
    NoCopy& operator=(const NoCopy&) = delete;
};

// 析构：noexcept（默认就是），不要在析构里抛异常
Widget::~Widget() = default;
```

## 四、代码示例

### 示例 1：构造与析构的顺序

```cpp
#include <iostream>

struct Base {
    Base()  { std::cout << "Base()\n"; }     ~Base() { std::cout << "~Base()\n"; }
};
struct Member {
    Member()  { std::cout << "Member()\n"; } ~Member() { std::cout << "~Member()\n"; }
};
struct Derived : Base {
    Member m_;
    Derived()  { std::cout << "Derived()\n"; } ~Derived() { std::cout << "~Derived()\n"; }
};

int main() { Derived d; }   // 构造 Base -> Member -> Derived；析构完全相反
```

**顺序规则**：构造 = 虚基类 → 基类（按继承声明顺序）→ 成员（按声明顺序）→ 函数体；析构严格逆序。若 `Base` 析构函数不是 `virtual`，通过基类指针 `delete` 就是未定义行为，见「虚函数」一篇。

### 示例 2：初始化列表的顺序陷阱

```cpp
#include <iostream>

class Order {
public:
    Order() : second_(first_ + 1), first_(1) {}   // 书写顺序与声明顺序不一致
    void dump() const { std::cout << first_ << ' ' << second_ << '\n'; }
private:
    int first_;      // 先初始化
    int second_;     // 后初始化：此时 first_ 已是 1
};

int main() { Order o; o.dump(); }   // 输出 1 2：实际按声明顺序，不是列表顺序
```

如果把两个成员的声明顺序调换（`int second_; int first_;`），`second_(first_ + 1)` 会读取尚未初始化的 `first_`，是**未定义行为**。规则：**初始化列表的书写顺序应与声明顺序一致**，并开启 `-Wreorder`。

### 示例 3：三法则与深拷贝

```cpp
#include <cstring>
#include <iostream>

class Buffer {
public:
    explicit Buffer(const char* s)
        : data_(new char[std::strlen(s) + 1]), size_(std::strlen(s)) { std::memcpy(data_, s, size_ + 1); }
    ~Buffer() { delete[] data_; }                        // 需要自定义析构

    Buffer(const Buffer& other)                          // 拷贝构造：深拷贝
        : data_(new char[other.size_ + 1]), size_(other.size_) { std::memcpy(data_, other.data_, size_ + 1); }

    Buffer& operator=(const Buffer& other) {             // 拷贝赋值
        if (this == &other) return *this;                // 自赋值保护
        char* fresh = new char[other.size_ + 1];         // 先分配：分配失败时对象仍有效
        std::memcpy(fresh, other.data_, other.size_ + 1);
        delete[] data_;                                  // 再释放旧资源
        data_ = fresh;
        size_ = other.size_;
        return *this;
    }

    const char* c_str() const { return data_; }

private:
    char* data_;
    std::size_t size_;
};

int main() {
    Buffer a("hello"), b = a;        // 拷贝构造
    Buffer c("x");
    c = a;                           // 拷贝赋值
    std::cout << b.c_str() << ' ' << c.c_str() << '\n';   // hello hello
}
```

**如果删掉拷贝构造与拷贝赋值**，默认版本会让 `b`、`c` 与 `a` 共享同一块 `data_`，三次析构 → 双重释放（double free）。

### 示例 4：`= default`、`= delete`、`explicit` 与委托构造

```cpp
#include <iostream>

class Config {
public:
    Config() : Config(8080) {}                  // 委托构造（C++11）
    explicit Config(int port) : port_(port) {}  // explicit：禁止隐式转换
    Config(const Config&) = default;            // 显式保留默认拷贝
    Config& operator=(const Config&) = default;
    int port() const { return port_; }
private:
    int port_ = 8080;
};

int main() {
    Config a;            // 委托构造 -> 8080
    Config b(81);        // 直接初始化
    // Config c = 81;    // 编译错误：explicit 禁止拷贝初始化
    Config d = b;        // 拷贝构造
    std::cout << a.port() << ' ' << b.port() << ' ' << d.port() << '\n';
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 在构造函数体内「赋值」而不是用初始化列表 | 成员先被默认初始化，再被赋值，多一次构造；`const`、引用成员根本不能赋值 | 一律用成员初始化列表，并在其中初始化所有成员 |
| 初始化列表顺序与声明顺序不一致 | 实际按声明顺序初始化，可能读到未初始化成员 | 让列表顺序与声明顺序一致，开 `-Wreorder` |
| 浅拷贝导致双重释放 | 默认拷贝逐成员复制指针，两个对象共享资源 | 深拷贝、转移所有权，或干脆用 RAII 成员（零法则） |
| 拷贝赋值未处理自赋值 | `delete` 掉自己的资源后再从 `other` 读，数据已失效 | 先判 `this == &other`，或采用 copy-and-swap |
| 拷贝赋值先释放旧资源再分配 | 分配抛异常时对象已损坏 | 先分配新资源、成功后再释放旧资源（强异常保证） |
| 析构函数抛出异常 | 栈展开过程中再次抛异常会 `std::terminate` | 析构函数默认 `noexcept`，资源释放失败只记录不抛出 |
| 持有裸资源却依赖默认析构 | 默认析构不 `delete`，内存/句柄泄漏 | 遵循三/五法则，或把资源交给 `unique_ptr` 等 RAII 类型 |
| 移动操作未标 `noexcept` | `std::vector` 扩容时无法安全移动，退化为拷贝 | 移动构造与移动赋值标 `noexcept`，且移动后源对象保持可析构状态 |
| 用户声明了构造函数后还依赖默认构造 | 默认构造被抑制，编译失败 | 需要时显式写 `T() = default;` |

## 六、与其他主题的关系

- **前置**：[类与对象、成员变量或成员函数](../类与对象、成员变量或成员函数/README.md)——成员变量、`this`、类外定义与 ODR。
- **前置**：[变量、数据类型、常量、作用域、生命周期](../../1.%20基础语法与程序设计/变量、数据类型、常量、作用域、生命周期/README.md)——对象何时创建、何时销毁的存储期规则。
- **延伸**：[封装、继承、多态](../封装、继承、多态/README.md)——派生类的构造/析构顺序、基类子对象初始化。
- **延伸**：[虚函数、纯虚函数、抽象类、虚析构](../虚函数、纯虚函数、抽象类、虚析构/README.md)——为什么多态基类必须有 `virtual ~Base()`。
- **延伸**：[RAII 思想](../RAII%20思想/README.md)——把「构造获取资源、析构释放资源」上升为设计原则。
- **延伸**：[拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值](../../3.%20内存管理与资源管理/拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值/README.md)——三/五法则的完整展开与 `noexcept` 细节。
- **延伸**：[右值引用、移动语义、完美转发](../../3.%20内存管理与资源管理/右值引用、移动语义、完美转发/README.md)——`std::move`、移动构造的底层机制。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../../3.%20内存管理与资源管理/智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——零法则最常用的实现手段。

## 七、自测与面试追问

1. 编译器默认生成了哪些特殊成员函数？什么情况下默认构造函数、默认拷贝构造会停止生成？
2. 成员初始化列表和构造函数体内赋值有什么区别？哪些成员必须用初始化列表？
3. 构造和析构的完整顺序是什么？为什么析构顺序与构造顺序相反？
4. 三法则、五法则、零法则分别解决什么问题？现代 C++ 为什么首选零法则？
5. 拷贝赋值运算符必须处理哪些边界情况？copy-and-swap 如何同时获得自赋值安全与强异常安全？
6. 为什么 `explicit` 能阻止「隐式转换」，而它对拷贝初始化意味着什么？
7. 移动构造为什么建议 `noexcept`？`vector` 扩容时如何依赖这个承诺？
8. 构造函数抛出异常时，已经构造好的基类和成员会被析构吗？裸指针资源会怎样？
