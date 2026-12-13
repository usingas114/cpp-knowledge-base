> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# 运算符重载、友元

## 一、定位与解决的问题

运算符重载（operator overloading）让自定义类型获得与内置类型一致的运算语法：`a + b`、`a[i]`、`a == b`、`std::cout << a`。它本质上是**函数调用的语法糖**——`a + b` 会被解析成 `operator+(a, b)`，参与重载决议，因此隐式转换、二义性、访问控制等规则全部适用。用好它的标准只有一条：**让自定义类型的行为符合内置语义的直觉**，例如 `+=` 修改左操作数并返回自身引用，`==` 不修改操作数。

运算符重载有硬性边界：不能发明新运算符，不能改变操作数个数、优先级和结合性；少数运算符必须写成成员函数（`=`、`[]`、`()`、`->`），少数运算符根本不能重载（`::`、`.`、`.*`、`?:`、`sizeof`、`typeid`、`alignof` 等）。`<<` 与 `>>` 通常写成非成员函数，因为左操作数是 `std::ostream`/`std::istream`——你无法给标准库类型添加成员函数。

友元（friend）是配套机制：非成员函数或另一个类被授予访问私有成员的权限。它让 `operator<<` 能直接读私有数据、让「容器 + 迭代器」这类紧密协作的类型可以共享内部表示。但友元会削弱封装、增加耦合，原则是**能不用就不用**：优先通过 `public` 接口实现运算符；只有在需要对称性（左操作数可隐式转换）或确有紧密协作时才用友元。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 运算符重载 | 用函数形式定义运算符对新类型的语义 | 至少一个操作数是类/枚举类型（不能全为内置类型） |
| 必须为成员函数 | `=`、`[]`、`()`、`->` | 语言强制规定；`->` 按指针语义递归应用 |
| 通常为非成员函数 | `<<`、`>>`、`+`、`-`、`==` 等对称运算符 | 左操作数需要隐式转换时，成员版本无法命中 |
| 不能重载的运算符 | `::`、`.`、`.*`、`?:`、`sizeof`、`typeid`、`alignof` | 属于语言机制，不属于可扩展语义 |
| 赋值运算符 | `operator=`，必须是成员，返回 `*this` | 与拷贝赋值、移动赋值对应；注意自赋值 |
| 下标运算符 | `operator[]`，必须是成员，通常返回引用 | 提供 `const` 与非 `const` 两个重载 |
| 函数调用运算符 | `operator()`，必须是成员 | 让对象成为函数对象（functor），可携带状态 |
| 箭头运算符 | `operator->`，必须是成员，返回指针或支持 `->` 的对象 | 智能指针、迭代器的语法基础 |
| 流插入 / 提取 | `operator<<` / `operator>>`，通常为非成员 | 返回 `std::ostream&`/`std::istream&` 以支持链式调用 |
| 复合赋值 | `+=`、`-=`、`*=` 等，通常为成员 | 返回 `T&`；二元 `+` 常基于 `+=` 实现 |
| 前缀 / 后缀自增 | `operator++()` 与 `operator++(int)` | 后缀用哑参数 `int` 区分；后缀应返回值 |
| 友元函数（friend function） | 非成员函数被授权访问私有成员 | 类内声明、类外定义；常与 `operator<<` 搭配 |
| 友元类（friend class） | 整个类获得访问私有成员的权限 | 关系不可传递、不可继承；只在必要时使用 |
| 转换运算符 | `operator bool()`、`operator int()` 等 | 建议加 `explicit`，避免隐式转换带来的意外 |
| C++20 三路比较 | `operator<=>` 可一次性生成 `<`、`<=`、`>`、`>=` | 标 `// C++20`；常与 `= default` 配合 |

## 三、语法速查

```cpp
class Vec2 {
public:
    Vec2(double x, double y) : x_(x), y_(y) {}

    Vec2& operator+=(const Vec2& r) { x_ += r.x_; y_ += r.y_; return *this; }  // 成员
    bool  operator==(const Vec2& r) const { return x_ == r.x_ && y_ == r.y_; } // 成员
    double operator[](std::size_t i) const { return i == 0 ? x_ : y_; }        // 成员

    friend std::ostream& operator<<(std::ostream& os, const Vec2& v);          // 友元声明
    friend Vec2 operator+(const Vec2& a, const Vec2& b);                       // 友元声明

private:
    double x_, y_;
};

// 非成员友元定义：可直接访问 x_ / y_，且左操作数 ostream 可正常参与
std::ostream& operator<<(std::ostream& os, const Vec2& v) {
    return os << '(' << v.x_ << ", " << v.y_ << ')';    // 返回 os 以支持链式
}
Vec2 operator+(const Vec2& a, const Vec2& b) {         // 对称运算符用非成员
    return Vec2{a.x_ + b.x_, a.y_ + b.y_};             // 左/右操作数都允许隐式转换
}

// 自增：前缀返回引用，后缀用哑参数 int 区分且返回值
struct Counter {
    Counter& operator++()    { ++n_; return *this; }   // 前置
    Counter  operator++(int) { Counter old = *this; ++n_; return old; }  // 后缀
    int n_ = 0;
};

// explicit 转换运算符（C++11）：只允许显式上下文
struct Flag {
    explicit operator bool() const { return ok_; }
    bool ok_ = false;
};

// C++20：三路比较，编译器自动生成全部比较运算符
// struct Version { int major, minor; auto operator<=>(const Version&) const = default; };
```

## 四、代码示例

### 示例 1：完整的值类型运算符组

```cpp
#include <iostream>

class Vec2 {
public:
    Vec2(double x, double y) : x_(x), y_(y) {}

    Vec2& operator+=(const Vec2& r) { x_ += r.x_; y_ += r.y_; return *this; }
    bool  operator==(const Vec2& r) const { return x_ == r.x_ && y_ == r.y_; }
    bool  operator!=(const Vec2& r) const { return !(*this == r); }

    friend Vec2 operator+(Vec2 a, const Vec2& b) {   // 第一个参数按值，便于复用
        a += b;
        return a;
    }
    friend std::ostream& operator<<(std::ostream& os, const Vec2& v) {
        return os << '(' << v.x_ << ", " << v.y_ << ')';
    }

private:
    double x_, y_;
};

int main() {
    Vec2 a{1, 2}, b{3, 4};
    std::cout << a + b << '\n';      // (4, 6)
    std::cout << (a == b) << (a != b) << '\n';   // 01
}
```

**设计要点**：`+=` 做成员、返回 `*this`；`+` 做非成员、复用 `+=`；`<<` 做非成员友元、返回 `os`；比较运算符成对提供。

### 示例 2：`operator[]` 的 `const` 重载与 `operator()`

```cpp
#include <iostream>
#include <vector>

class Grid {
public:
    Grid(std::size_t n) : data_(n, 0) {}

    int&       operator[](std::size_t i)       { return data_.at(i); }  // 非 const
    const int& operator[](std::size_t i) const { return data_.at(i); }  // const

    int operator()(std::size_t i) const { return data_.at(i) * 2; }      // 函数对象

    std::size_t size() const { return data_.size(); }

private:
    std::vector<int> data_;
};

int main() {
    Grid g(3);
    g[0] = 10;                       // 调用非 const 版本，返回 int&
    const Grid& cg = g;
    std::cout << cg[0] << ' ' << g(0) << '\n';   // 10 20
}
```

### 示例 3：友元类与「该不该用友元」

```cpp
#include <iostream>
#include <vector>

class Matrix {
public:
    explicit Matrix(std::size_t n) : n_(n), data_(n * n, 0) {}
    int& at(std::size_t r, std::size_t c) { return data_[r * n_ + c]; }
    std::size_t size() const { return n_; }

    friend class MatrixView;              // 允许视图类直接读内部表示

private:
    std::size_t n_ = 0;
    std::vector<int> data_;
};

class MatrixView {                        // 紧密协作：只读访问
public:
    explicit MatrixView(const Matrix& m) : m_(m) {}
    int get(std::size_t r, std::size_t c) const { return m_.data_[r * m_.n_ + c]; }
private:
    const Matrix& m_;
};

int main() {
    Matrix m(2);
    m.at(0, 0) = 42;
    MatrixView v(m);
    std::cout << v.get(0, 0) << '\n';     // 42
}
```

**判断标准**：能用 `public` 接口完成就别用 `friend`；当需要「对称运算符」或两个类型必须共享内部表示（容器/迭代器、矩阵/视图、工厂与产品）时，友元是合理工具。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 把 `operator<<` 重载成成员函数 | 成员版本的左操作数必须是本类，而 `cout` 不是 | 写成非成员（可声明为友元），返回 `std::ostream&` |
| `operator<<` 返回 `void` | 无法链式 `os << a << b` | 返回 `os`，保持与标准库一致 |
| `operator=` 返回值或返回 `void` | 无法链式赋值，也违背内置语义 | 返回 `T&`（通常 `return *this;`） |
| 重载 `&&`、`||`、`,` | 破坏短路求值或求值顺序，行为反直觉 | 不要重载这三个运算符 |
| 转换运算符不加 `explicit` | 意外隐式转换，导致重载决议二义或逻辑错误 | 用 `explicit operator bool()` 等，只在显式上下文转换 |
| 后缀 `operator++` 返回引用 | 语义错误：应返回自增前的旧值 | 后缀返回值；前置返回 `T&` |
| 对称运算符只做成员版本 | `a + b` 可用但 `b + a` 需要隐式转换时失效 | 对称运算符做非成员，必要时用友元 |
| 无必要地声明 `friend` | 扩大耦合、破坏封装，私有实现暴露给更多代码 | 优先 public 接口；仅对称运算符、测试辅助、紧密协作类型用友元 |
| 重载运算符改变直觉语义 | 如 `+` 执行减法，调用方无法预测 | 语义与内置类型保持一致；不确定时改用具名函数 |

## 六、与其他主题的关系

- **前置**：[函数](../../1.%20基础语法与程序设计/函数/README.md)——重载决议、隐式转换序列是运算符重载的行为基础。
- **前置**：[类与对象、成员变量或成员函数](../类与对象、成员变量或成员函数/README.md)——成员函数、访问控制、`this`。
- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../构造函数、析构函数、拷贝构造、赋值运算符/README.md)——重载的 `operator=` 就是拷贝赋值/移动赋值；`explicit` 抑制隐式转换。
- **延伸**：[静态成员、常成员函数](../静态成员、常成员函数/README.md)——`const` 成员函数决定哪些运算符可用于常量对象。
- **延伸**：[封装、继承、多态](../封装、继承、多态/README.md)——友元与访问控制的关系；虚运算符（如虚 `operator()`）的取舍。
- **延伸**：[RAII 思想](../RAII%20思想/README.md)——`operator->` / `operator*` 是智能指针 RAII 语义的入口。
- **延伸**：[lambda 表达式、函数对象](../../4.%20标准库与%20STL/lambda%20表达式、函数对象/README.md)——`operator()` 让对象可调用。
- **延伸**：[迭代器与容器适配器](../../4.%20标准库与%20STL/迭代器与容器适配器/README.md)——迭代器大量重载 `*`、`->`、`++`、`==`。

## 七、自测与面试追问

1. 运算符重载的本质是什么？`a + b` 在编译器眼里变成了什么？
2. 哪些运算符必须是成员函数？哪些通常应写成非成员函数？为什么？
3. 为什么 `operator<<` 通常返回 `std::ostream&`？返回 `void` 会破坏什么？
4. `operator[]` 为什么常提供两个版本（`const` 与非 `const`）？重载决议如何选择？
5. 前缀与后缀 `operator++` 如何区分？为什么后缀版本要带一个 `int` 哑参数？
6. 友元破坏了封装，为什么 `operator<<` 仍然常用友元实现？有没有替代写法？
7. `explicit operator bool()` 相比 `operator bool()` 解决了什么问题？
8. C++20 的 `operator<=>` 能自动生成哪些运算符？与手写比较运算符相比有哪些注意事项？
