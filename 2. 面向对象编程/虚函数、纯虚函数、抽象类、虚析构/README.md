> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# 虚函数、纯虚函数、抽象类、虚析构

## 一、定位与解决的问题

上一篇讲了「多态」，本篇讲它背后的机制与工程约束。C++ 的动态多态依赖两个隐藏结构：**虚函数表**（virtual table, vtable）与**虚表指针**（vptr）。每个多态类有一张 vtable，里面按固定顺序存放虚函数地址；每个多态对象内藏一个 vptr 指向所属类的 vtable。调用虚函数时不再直接跳地址，而是「通过 vptr 找到表、按槽位取函数地址再调用」——这就是**动态绑定**（dynamic dispatch），也是多态对象 `sizeof` 变大、调用比普通函数略慢的原因。

纯虚函数（pure virtual function）则把「接口」与「实现」彻底分开：`virtual void draw() = 0;` 只声明契约，含纯虚函数的类成为**抽象类**（abstract class），不能实例化，只能通过指针/引用使用。如果抽象类里只保留纯虚函数和虚析构，就得到**接口类**（interface class）——C++ 里表达「能力契约」的标准方式，配合多继承可以做依赖注入。

最后一件事最容易被忽视：**多态基类的析构函数必须是 virtual**。否则通过基类指针 `delete` 派生对象时，派生类析构函数不会被调用，资源泄漏且行为未定义（UB）。这条规则与纯虚析构、`override`/`final` 一起，构成「多态类型安全使用」的完整闭环。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 虚函数（virtual function） | 允许派生类覆盖、运行期按动态类型调用的成员函数 | 通过指针/引用调用才动态绑定 |
| 虚函数表（vtable） | 每个多态类一张函数指针表，按槽位存放虚函数地址 | 编译器实现细节；同类对象共享一张表 |
| 虚表指针（vptr） | 对象内的隐藏指针，指向所属类的 vtable | 构造时由编译器设置；是多态对象变大的原因 |
| 动态绑定 | 运行期根据对象实际类型选择最终覆盖版本 | 静态类型只决定「能调用哪些函数」，动态类型决定「调用哪个实现」 |
| 覆盖（override） | 派生类提供同签名虚函数的实现 | 签名必须一致（含 `const` 限定、参数列表、返回类型） |
| `override`（C++11） | 显式声明「我在覆盖基类虚函数」 | 签名不匹配时直接编译报错，避免变成静默隐藏 |
| `final`（C++11） | 禁止继续覆盖函数，或禁止继承类 | 辅助编译器去虚化，也防止误覆盖 |
| 纯虚函数（pure virtual） | `virtual void f() = 0;` 只声明契约 | 派生类必须实现才能实例化；纯虚函数可以带定义 |
| 抽象类（abstract class） | 至少含一个纯虚函数的类 | 不能创建对象；可定义指针/引用；可有构造函数与普通成员 |
| 接口类（interface class） | 只有纯虚函数与虚析构（可含常量）的抽象类 | 不放数据成员；多继承组合多个接口 |
| 纯虚析构函数 | `virtual ~Base() = 0;` | 必须提供定义，否则派生类析构调用它时链接失败 |
| 虚析构函数 | 基类析构声明为 `virtual` | 多态删除时保证派生类析构先执行 |
| 构造函数不能是虚函数 | 构造时对象尚未建立、vptr 未就绪 | 需要「按类型创建」时用工厂函数 |
| 默认参数的静态绑定 | 虚函数只有函数体动态绑定，默认参数按静态类型取 | 虚函数不要重新定义默认参数 |
| RTTI 与 `dynamic_cast` | 运行期类型信息，支持安全向下转型 | 仅对多态类型有效；指针失败返回 `nullptr`，引用失败抛 `std::bad_cast` |

## 三、语法速查

```cpp
struct Base {
    virtual ~Base() = default;        // 多态基类必须有虚析构
    virtual void draw() const;        // 虚函数：派生类可覆盖
    virtual void update() = 0;        // 纯虚函数：派生类必须实现
    void common();                    // 非虚函数：静态绑定，不参与多态
};

void Base::draw() const {}            // 虚函数可以有实现
// void Base::update() {}             // 纯虚函数也可以有定义，但类仍是抽象的

struct Derived : Base {
    void draw() const override;       // C++11：签名不匹配会编译报错
    void update() override final;     // final：禁止派生类继续覆盖
};

// 多态删除：基类指针 + 虚析构，先 ~Derived 再 ~Base
Base* p = new Derived();
delete p;

// 抽象类不能实例化，但可以定义指针和引用
// Base b;                            // 编译错误
Base* q = nullptr;

// 纯虚析构函数必须提供定义
struct I {
    virtual ~I() = 0;
};
I::~I() = default;

// 接口类：纯虚函数 + 虚析构，不放数据成员
struct ILogger { virtual ~ILogger() = default; virtual void log(const char*) = 0; };

// 构造/析构中调用虚函数：动态类型是当前类，不体现多态（见示例 3）
```

## 四、代码示例

### 示例 1：虚函数 + 虚析构 + 多态删除

```cpp
#include <iostream>
#include <memory>
#include <vector>

class Shape {
public:
    virtual ~Shape() = default;                    // 关键：虚析构
    virtual void draw() const = 0;                 // 纯虚：接口契约
    virtual double area() const { return 0.0; }    // 虚函数可以有默认实现
};

class Circle : public Shape {
public:
    explicit Circle(double r) : r_(r) {}
    void draw() const override { std::cout << "Circle\n"; }
    double area() const override { return 3.14159 * r_ * r_; }
private:
    double r_;
};

class Square : public Shape {
public:
    explicit Square(double a) : a_(a) {}
    void draw() const override { std::cout << "Square\n"; }
    double area() const override { return a_ * a_; }
private:
    double a_;
};

int main() {
    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Circle>(1.0));
    shapes.push_back(std::make_unique<Square>(2.0));
    for (const auto& s : shapes) {
        s->draw();                                   // 动态绑定：按实际类型调用
    }                                                // unique_ptr 析构 -> 虚析构安全释放
}
```

### 示例 2：`override` 与 `final` 的编译期检查

```cpp
#include <iostream>

struct Base {
    virtual ~Base() = default;
    virtual void f(int) const { std::cout << "Base::f\n"; }
    virtual void g() {}
};

struct Derived : Base {
    void f(int) const override { std::cout << "Derived::f\n"; }   // 签名完全一致
};
struct Leaf final : Derived {
    void g() override {}      // 可以覆盖：基类 g 不是 final
};
// struct Bad : Leaf {};      // 编译错误：Leaf 是 final 类

struct Sealed : Base {
    void g() final {}         // 禁止再覆盖
};
// struct Bad2 : Sealed { void g() override; };      // 编译错误：覆盖 final 函数
// struct Wrong : Base { void f(int) override; };    // 编译错误：漏写 const，无匹配虚函数
```

### 示例 3：构造/析构中调用虚函数不体现多态

```cpp
#include <iostream>

struct Base {
    Base()  { std::cout << "Base ctor: ";  whoAmI(); }
    virtual ~Base() { std::cout << "Base dtor: "; whoAmI(); }
    virtual void whoAmI() const { std::cout << "Base\n"; }
};
struct Derived : Base {
    Derived()  { std::cout << "Derived ctor: "; whoAmI(); }
    ~Derived() { std::cout << "Derived dtor: "; whoAmI(); }
    void whoAmI() const override { std::cout << "Derived\n"; }
};

int main() {
    Derived d;
}
// 输出里 Base ctor / Base dtor 两行调用的是 Base::whoAmI：
// 构造期间动态类型是 Base，析构期间动态类型已退化为 Base
```

### 示例 4：`vptr` 与对象大小

```cpp
#include <iostream>

struct Plain { int x; };                               // 普通结构体
struct Polymorphic { int x; virtual ~Polymorphic() = default; };

int main() {
    std::cout << sizeof(Plain) << '\n';                // 通常 4
    std::cout << sizeof(Polymorphic) << '\n';          // 通常 16（64 位：vptr 8 + int 4 + 填充）
    // 具体数值依赖编译器和 ABI；结论：多态对象多一个 vptr
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 多态基类析构函数不是 `virtual` | 通过基类指针 `delete` 时只调用基类析构，派生部分泄漏且是 UB | 多态基类写 `virtual ~Base() = default;` |
| 签名不一致却以为在覆盖 | 少了 `const` 或参数类型不同，变成名字隐藏 | 一律写 `override`，让编译器检查；基类函数也标 `virtual` |
| 在构造函数/析构函数里调用虚函数 | 构造时动态类型还是当前类，析构时已退化 | 不在构造/析构里依赖多态；需要时用工厂或两段式初始化 |
| 给虚函数重新定义默认参数 | 默认参数静态绑定，函数体动态绑定，两者可能不一致 | 虚函数不要改默认参数，或所有覆盖保持一致 |
| 通过值传递多态类型 | 对象切片，派生部分丢失 | 使用 `const Base&` 或智能指针/裸指针 |
| 纯虚析构函数只声明不定义 | 派生类析构会隐式调用基类析构，链接时报未定义 | `Base::~Base() = default;` 或给出定义 |
| 接口类里放数据成员 | 接口被实现细节污染，多继承时语义混乱 | 接口类只保留纯虚函数、虚析构和常量 |
| 类有虚函数却按 `memcpy`/`memset` 复制 | 会破坏 vptr，且违反对象语义 | 用拷贝/移动构造；POD 才考虑按字节复制 |

## 六、与其他主题的关系

- **前置**：[类与对象、成员变量或成员函数](../类与对象、成员变量或成员函数/README.md)——对象布局、`this` 与成员函数。
- **前置**：[封装、继承、多态](../封装、继承、多态/README.md)——`is-a`、访问控制、对象切片、`override`/隐藏的区别。
- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../构造函数、析构函数、拷贝构造、赋值运算符/README.md)——构造/析构顺序是理解虚析构的前提。
- **延伸**：[静态成员、常成员函数](../静态成员、常成员函数/README.md)——`const` 虚函数与接口契约的只读性。
- **延伸**：[RAII 思想](../RAII%20思想/README.md)——多态对象的所有权交给智能指针，虚析构保证正确释放。
- **延伸**：[内存对齐、对象模型基础](../../3.%20内存管理与资源管理/内存对齐、对象模型基础/README.md)——vptr 在对象布局中的位置与 `sizeof` 推导。
- **延伸**：[内存泄漏、悬空指针、循环引用](../../3.%20内存管理与资源管理/内存泄漏、悬空指针、循环引用/README.md)——缺少虚析构导致的泄漏排查。
- **延伸**：[lambda 表达式、函数对象](../../4.%20标准库与%20STL/lambda%20表达式、函数对象/README.md)——用 `std::function` 做类型擦除，替代部分虚函数场景。

## 七、自测与面试追问

1. 虚函数表与虚表指针分别是什么？对象大小为什么会因 `virtual` 变大？
2. 动态绑定需要同时满足哪些条件？为什么值语义调用不会走 vtable？
3. `virtual` 与 `override` 各起什么作用？为什么建议对所有覆盖都写 `override`？
4. `final` 可以加在哪两个位置？它如何帮助编译器优化，又如何防止误覆盖？
5. 纯虚函数可以有定义吗？纯虚析构函数为什么必须有定义？
6. 抽象类与接口类的区别？接口类为什么不应该有数据成员？
7. 多态删除为什么必须虚析构？把基类析构设为 `protected` 非虚又是什么用意？
8. 构造函数和析构函数中调用虚函数会发生什么？为什么标准要这样规定？
