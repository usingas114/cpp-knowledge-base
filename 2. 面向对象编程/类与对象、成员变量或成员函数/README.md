> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# 类与对象、成员变量或成员函数

## 一、定位与解决的问题

类是 C++ 里的**用户自定义类型**（user-defined type）：它把「数据」和「操作数据的函数」绑定成一个整体，并通过访问控制把「对外接口」与「内部实现」分开。对象（object）是类的一个实例，是内存中真正存在的那份数据。从第 1 章的 `struct` 走到 `class`，本质变化不是多了几个关键字，而是数据与行为、接口与实现开始被当成一个整体来设计。

必须尽早建立的一个直觉是：**成员函数并不存在于对象内部**。一个类的所有对象共享同一份成员函数代码（代码段里只有一份），调用 `obj.f(x)` 时，编译器默默传入一个指向 `obj` 的隐藏参数——`this` 指针，等价于 `f(&obj, x)`。理解这个隐式参数，才能解释 `const` 成员函数是什么、静态成员函数为什么不能访问非静态成员、空类为什么 `sizeof` 为 1，以及后面虚函数如何做到「按对象实际类型调用」。

「类与对象」这一篇是第 2 章的地基：封装、继承、多态、特殊成员函数、运算符重载、`static`/`const` 成员，全部建立在「对象有布局、成员函数有 `this`」这两个事实上。面试里它也是最基础的切入点——问「类与结构体的区别」「`sizeof` 空类是多少」「`this` 是什么类型」，考的都是这里。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 类（class） | 用户自定义类型，封装数据与操作 | 类本身是编译期概念，不占运行期内存 |
| 对象（object） | 类的一个实例，拥有独立的存储 | 栈对象、堆对象、静态对象、临时对象，生命周期各不相同 |
| 成员变量（data member） | 非静态数据成员，每个对象各有一份 | 决定 `sizeof` 的主体；需在构造时初始化 |
| 成员函数（member function） | 操作对象状态的函数，隐含 `this` 参数 | 代码只有一份，被所有对象共享 |
| `this` 指针 | 指向当前对象的指针，成员函数的隐式参数 | 普通成员函数中类型为 `T*`，`const` 成员函数中为 `const T*` |
| 访问控制（access control） | `public` / `private` / `protected` | 只在编译期检查，不改变对象内存布局 |
| 类内定义 | 类体中直接写函数体 | 隐式 `inline`，适合短小函数 |
| 类外定义 | `Ret Class::func(...) { ... }` | 声明放头文件、定义放源文件，避免 ODR 冲突 |
| 空类（empty class） | 不含非静态成员和虚函数的类 | `sizeof` 至少为 1，以保证每个对象有唯一地址 |
| `struct` 与 `class` | 唯一的语言级区别是默认访问权限与默认继承方式 | `struct` 默认 `public`，`class` 默认 `private` |
| 前置声明（forward declaration） | `class Foo;` 只声明类型存在 | 可定义指针/引用，减少头文件依赖 |
| 内联成员函数 | 类内定义，或类外定义前加 `inline` | 多个翻译单元包含同一头文件时不违反 ODR |
| 聚合初始化（aggregate init） | 无用户构造函数时可用花括号逐成员初始化 | C++14 起允许默认成员初始化器，C++20 起支持指定初始化器 |

## 三、语法速查

```cpp
// 1. 定义类：class 默认 private，struct 默认 public
class Point {
public:                                  // 对外接口
    Point(int x, int y);                 // 构造函数声明（定义在类外）
    int  x() const { return x_; }        // 类内定义 -> 隐式 inline
    int  y() const { return y_; }
    void moveTo(int x, int y);
    static int count();                  // 静态成员函数：没有 this
private:                                 // 实现细节
    int x_ = 0;                          // 非静态成员：每个对象一份，类内默认值
    int y_ = 0;
};

// 2. 类外定义：函数名必须带 类名::
inline Point::Point(int x, int y) : x_(x), y_(y) {}   // 头文件里定义需 inline
inline void Point::moveTo(int x, int y) { x_ = x; y_ = y; }

// 3. 创建对象：p.moveTo(3, 4) 等价于 Point::moveTo(&p, 3, 4)
Point p{1, 2};                             // 栈对象：离开作用域自动析构
Point* q = new Point{1, 2};                // 堆对象：需 delete q;（或交给智能指针）
Point arr[2]{{0, 0}, {1, 1}};              // 对象数组：逐个构造

// 4. this 的两种典型用法
//   a) 区分同名成员与参数：this->x_ = x_;
//   b) 返回对象自身，实现链式调用：
struct Chain {
    Chain& set(int v) { value_ = v; return *this; }   // 返回引用，不拷贝
    int value_ = 0;
};

// 5. const 成员函数：this 类型为 const Point*
// int bad() const { x_ = 1; }   // 编译错误：不能修改 const 对象的成员
```

## 四、代码示例

### 示例 1：`this`、链式调用与同名遮蔽

```cpp
#include <iostream>
#include <string>

class Counter {
public:
    Counter& add(int n) { value_ += n; return *this; }   // 返回 *this 的引用
    Counter& setName(const std::string& name) {
        name_ = name;          // 左侧是成员 name_，右侧是参数 name
        return *this;
    }
    int value() const { return value_; }
    const std::string& name() const { return name_; }
private:
    int value_ = 0;
    std::string name_ = "counter";
};

int main() {
    Counter c;
    c.add(1).add(2).add(3);          // 链式调用：每次返回同一个对象的引用
    c.setName("hits");
    std::cout << c.name() << ": " << c.value() << '\n';   // hits: 6
}
```

**要点**：链式调用必须返回 `Counter&`；若返回值，后续 `add` 作用在临时副本上，原对象不变。

### 示例 2：类内定义与类外定义

```cpp
#include <iostream>
#include <vector>

class Stack {
public:
    Stack() = default;
    void push(int v) { data_.push_back(v); }     // 类内定义，短小函数隐式 inline
    bool empty() const { return data_.empty(); }
    int  size()  const { return static_cast<int>(data_.size()); }
    int  top()   const;                          // 声明，定义在类外
    void clear();
private:
    std::vector<int> data_;
};

int Stack::top() const {                         // 类外定义：必须写 Stack::
    return data_.back();                         // 空栈调用是未定义行为，调用方负责判空
}

void Stack::clear() { data_.clear(); }

int main() {
    Stack s;
    s.push(10);
    s.push(20);
    std::cout << s.top() << ' ' << s.size() << '\n';   // 20 2
    s.clear();
    std::cout << std::boolalpha << s.empty() << '\n';  // true
}
```

### 示例 3：`const` 成员函数与 `const` 重载

```cpp
#include <iostream>
#include <string>
#include <utility>

class Buffer {
public:
    explicit Buffer(std::string data) : data_(std::move(data)) {}

    char& operator[](std::size_t i)             { return data_[i]; }  // 非 const 对象
    const char& operator[](std::size_t i) const { return data_[i]; }  // const 对象

    std::size_t size() const { return data_.size(); }

private:
    std::string data_;
};

int main() {
    Buffer b("hello");
    b[0] = 'H';                       // 选中非 const 重载，返回 char&
    const Buffer cb("world");
    char ch = cb[0];                  // 选中 const 重载
    // cb[0] = 'W';                   // 编译错误：返回 const char&，不能写
    std::cout << b[0] << ch << b.size() << '\n';   // Hw5
}
```

### 示例 4：对象布局与 `sizeof`

```cpp
#include <iostream>

struct Empty {};                                  // 空类
struct WithData { int a; int b; };                // 两个 int
struct WithFunc { int a; void f() { a = 1; } };   // 成员函数不占对象空间

int main() {
    std::cout << sizeof(Empty)    << '\n';   // 通常为 1：保证对象有唯一地址
    std::cout << sizeof(WithData) << '\n';   // 通常为 8
    std::cout << sizeof(WithFunc) << '\n';   // 通常为 4：只有成员 a 占空间
    // 具体大小随平台、ABI、对齐规则变化，不要把结果写死到业务逻辑里
}
```

**结论**：对象的字节数 = 非静态数据成员（含对齐填充、基类子对象、可能的 vptr）。成员函数、静态成员、类型别名都不进对象。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 内置类型成员未初始化 | 默认初始化后值未定义 | 类内写默认值 `int n_ = 0;`，或在构造初始化列表中初始化 |
| 类外定义成员函数漏写 `Class::` | 被当成自由函数，链接期报 undefined reference | 定义处写 `Ret Class::func(...)`，并确认类已完整定义 |
| 头文件里类外定义普通成员函数 | 多个翻译单元各有一份定义，违反 ODR | 类内定义，或类外定义前加 `inline` |
| 链式调用返回值而非引用 | 每次调用都拷贝临时对象，原对象不被修改 | 返回 `Class&`，如 `return *this;` |
| 在 `const` 成员函数中修改成员 | `this` 是 `const T*`，成员被视为只读 | 该改状态的接口就不要声明 `const`；确有缓存需求用 `mutable` |
| 认为成员函数占对象空间 | 成员函数在代码段，所有对象共享 | 用 `sizeof` 验证；对比空类、有无虚函数后的差异 |
| 对 `this` 做判空 | 编译器可能假定 `this` 非空而优化掉判断 | 调用成员函数前保证对象有效，不要用 `if (this)` 兜底 |
| 在构造/析构函数里依赖虚函数多态 | 构造与析构期间动态类型尚未建立或已退化 | 见「虚函数、纯虚函数、抽象类、虚析构」一篇，避免这种调用设计 |

## 六、与其他主题的关系

- **前置**：[函数](../../1.%20基础语法与程序设计/函数/README.md)——成员函数就是带隐含 `this` 参数的普通函数，先理解传参、返回引用与重载。
- **前置**：[数组、字符串、结构体、枚举、联合体](../../1.%20基础语法与程序设计/数组、字符串、结构体、枚举、联合体/README.md)——`struct` 的聚合初始化与对象内存布局的来源。
- **前置**：[命名空间、预处理指令、头文件](../../1.%20基础语法与程序设计/命名空间、预处理指令、头文件/README.md)——类声明放头文件、`inline` 与 ODR 的工程约定。
- **延伸**：[构造函数、析构函数、拷贝构造、赋值运算符](../构造函数、析构函数、拷贝构造、赋值运算符/README.md)——对象如何诞生、复制与消亡。
- **延伸**：[封装、继承、多态](../封装、继承、多态/README.md)——访问控制、`is-a` 关系与动态绑定。
- **延伸**：[静态成员、常成员函数](../静态成员、常成员函数/README.md)——`this` 的 `const` 限定与 `static` 成员没有 `this`。
- **延伸**：[内存对齐、对象模型基础](../../3.%20内存管理与资源管理/内存对齐、对象模型基础/README.md)——从字节偏移与 vptr 的角度复盘对象布局。
- **延伸**：[lambda 表达式、函数对象](../../4.%20标准库与%20STL/lambda%20表达式、函数对象/README.md)——`operator()` 让对象本身成为可调用体。

## 七、自测与面试追问

1. 类和对象在内存层面分别是什么？编译器为一个空类默认生成了哪些成员函数？
2. 成员函数调用时 `this` 是怎样传进去的？为什么成员函数不占对象空间？
3. `const` 成员函数里 `this` 的类型是什么？为什么 `const` 与重载能配合实现「读写两套接口」？
4. 为什么空类的 `sizeof` 是 1 而不是 0？EBO（空基类优化）解决的是什么问题？
5. `struct` 与 `class` 有哪些区别？哪些区别是语言强制的，哪些只是编码约定？
6. 类内定义与类外定义在链接层面有什么区别？`inline` 与 ODR 的关系是什么？
7. 链式调用为什么必须返回引用？返回 `*this` 时还有哪些 ownership（所有权）风险？
8. 能否在成员函数中 `delete this;`？需要满足什么条件，为什么这种写法罕见而危险？
