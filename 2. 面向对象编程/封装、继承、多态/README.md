> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# 封装、继承、多态

## 一、定位与解决的问题

封装、继承、多态是面向对象编程（object-oriented programming, OOP）的三个支柱，分别回答三个工程问题：**谁可以访问数据和实现**（封装）、**如何复用既有类型并表达「是一种」关系**（继承）、**如何用同一接口对不同对象调用不同实现**（多态）。三者不是语法清单，而是设计手段：封装保护不变量（invariant），继承表达类型关系（`is-a`），多态把「选择实现」推迟到运行期。

封装（encapsulation）常被误解为「给每个成员配一个 `get`/`set`」。真正的封装是：**对象内部表示私有，对外只暴露能维护不变量的操作**。这样类可以随时更换内部实现（数组换链表、`double` 换定点数）而不影响调用方；调用方也无法绕过校验把对象改成非法状态。C++ 用访问控制（`public`/`protected`/`private`）和 `friend` 实现这一点，但访问控制只是手段，不是目的。

继承（inheritance）与多态（polymorphism）经常被混为一谈：继承是类型与代码的组织方式，多态是调用的决议方式。C++ 的多态默认是**静态绑定**，只有「通过指针或引用调用虚函数」才是**动态绑定**；对象按值传递时，派生类部分会被切掉——这就是**对象切片**（object slicing）。因此本节的结论是：想用多态，就传引用/指针（现代写法是智能指针）；想复用实现，优先用**组合**（composition）而不是继承。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 封装（encapsulation） | 隐藏内部表示、暴露受控接口 | 目的是维护不变量，不是简单地加 `private` |
| 访问控制 | `public` / `protected` / `private` | 编译期检查；`friend` 可部分突破；不影响对象布局 |
| 不变量（invariant） | 对象在任何公开操作后都必须满足的约束 | 构造函数建立，成员函数维护，接口负责校验 |
| 继承（inheritance） | 派生类获得基类成员，并形成类型关系 | 派生类对象内含基类子对象；表达 `is-a` |
| public 继承 | 接口继承 + 实现继承 | 基类指针/引用可指向派生对象，多态的前提 |
| protected 继承 | 基类的 public/protected 在派生类中都降为 protected | 只在派生类内部可用，对外不构成 `is-a` |
| private 继承 | 基类所有成员在派生类中都降为 private | 仅实现复用；优先考虑组合 |
| 访问权限传播 | 继承方式决定基类成员在派生类中的可见性 | `public` 保持、`protected` 降级、`private` 降级 |
| 对象切片（object slicing） | 派生对象按值赋给基类对象 | 派生部分被丢弃，多态失效，`sizeof` 变小 |
| 组合（composition） | 用成员对象表达 `has-a` | 优先组合：低耦合、易替换、无脆弱基类问题 |
| 名字隐藏（name hiding） | 派生类同名成员隐藏基类所有重载 | `using Base::f;` 恢复基类重载（C++11） |
| 重载 / 覆盖 / 隐藏 | overload / override / hide | 覆盖要求虚函数 + 同签名；隐藏只要同名 |
| 多态（polymorphism） | 同一接口表现不同行为 | 静态多态（重载、模板）与动态多态（虚函数） |
| 动态绑定（dynamic binding） | 运行期按对象动态类型选择函数 | 必须通过指针或引用调用虚函数；构造/析构期间不生效 |

## 三、语法速查

```cpp
// 1. 封装：private 数据 + 维护不变量的 public 接口
class Account {
public:
    explicit Account(double initial) : balance_(initial) {}
    void deposit(double amount) { if (amount > 0) balance_ += amount; }
    double balance() const { return balance_; }
private:
    double balance_ = 0;                       // 外部无法直接修改
};

// 2. public 继承（is-a）：基类指针/引用可指向派生对象
struct Shape {
    virtual ~Shape() = default;                // 多态基类必须有虚析构
    virtual double area() const = 0;           // 纯虚函数：派生类必须实现
};
struct Circle : public Shape {
    explicit Circle(double r) : r_(r) {}
    double area() const override { return 3.14159 * r_ * r_; }  // override 让编译器检查
private:
    double r_;
};

// 3. 访问权限传播：public 继承保持原权限；protected/private 继承降级为 protected/private

// 4. 组合优于继承：成员对象表达 has-a
struct Engine { void start(); };
struct Car { Engine engine_; };                // 不是 Car is-a Engine

// 5. 多态调用：传引用或指针（千万不要按值传基类）
void printArea(const Shape& s) { std::cout << s.area() << '\n'; }

```

## 四、代码示例

### 示例 1：封装维护不变量

```cpp
#include <iostream>
#include <stdexcept>

class Account {
public:
    explicit Account(double initial) : balance_(initial) {
        if (initial < 0) throw std::invalid_argument("negative initial");
    }
    void deposit(double amount) {
        if (amount <= 0) throw std::invalid_argument("amount must be positive");
        balance_ += amount;                    // 唯一修改路径，保证不变量
    }
    double balance() const { return balance_; }   // 只读接口，不返回可写引用
private:
    double balance_;
};

int main() {
    Account a(100);
    a.deposit(50);
    // a.balance_ = -1;                       // 编译错误：private 成员
    std::cout << a.balance() << '\n';         // 150
}
```

**判断标准**：如果调用方可以直接改 `balance_`，那么「余额永远非负」这条不变量就无处保证；封装的价值在于把不变量集中到一个地方维护。

### 示例 2：继承方式与访问权限

```cpp
#include <iostream>

class Base {
public:    int pub = 1;
protected: int prot = 2;
private:   int priv = 3;                       // 派生类同样不可见
};

class PubDerived : public Base {
public:  void dump() { std::cout << pub << ' ' << prot << '\n'; }   // 可访问 public/protected
};

class PrivDerived : private Base {
public:  void dump() { std::cout << pub << ' ' << prot << '\n'; }   // 类内可用，对外不可见
};

int main() {
    PubDerived d;
    std::cout << d.pub << '\n';      // OK：public 继承保持 public
    PrivDerived p;
    // std::cout << p.pub;           // 编译错误：private 继承，pub 降为 private
    // Base* b = &p;                 // 编译错误：private 继承不构成对外 is-a
    d.dump();  p.dump();
}
```

### 示例 3：对象切片

```cpp
#include <iostream>
#include <string>

class Animal {
public:
    virtual ~Animal() = default;
    virtual std::string speak() const { return "..."; }
};
class Dog : public Animal {
public:
    std::string speak() const override { return "Woof"; }
};

void byValue(Animal a)       { std::cout << "byValue: " << a.speak() << '\n'; }
void byRef(const Animal& a)  { std::cout << "byRef:   " << a.speak() << '\n'; }

int main() {
    Dog d;
    Animal sliced = d;                 // 对象切片：只拷贝 Animal 子对象
    std::cout << "sliced:  " << sliced.speak() << '\n';   // ...
    byValue(d);                        // 形参切片 -> ...
    byRef(d);                          // 引用传递 -> Woof
}
```

**结论**：按值传递基类参数、把派生对象放进 `std::vector<Animal>`、按值返回基类，都会发生切片。要用多态就把接口写成 `const Animal&`，或容器存 `std::unique_ptr<Animal>`（见第 3 章「智能指针」）。

### 示例 4：名字隐藏与 `using` 恢复

```cpp
#include <iostream>

struct Base {
    void g(int)    { std::cout << "Base::g(int)\n"; }
    void g(double) { std::cout << "Base::g(double)\n"; }
};
struct Derived : Base {
    void g(int) { std::cout << "Derived::g(int)\n"; }   // 隐藏基类的所有 g
};
struct Fixed : Base {
    using Base::g;                                       // 恢复基类重载（C++11）
    void g(int) { std::cout << "Fixed::g(int)\n"; }
};

int main() {
    Derived d;
    d.g(1);      // Derived::g(int)
    d.g(1.5);    // 仍调用 Derived::g(int)：Base::g(double) 被隐藏
    Fixed f;  f.g(1.5);    // Base::g(double)
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 给每个成员都配 `get`/`set` | 等于把数据公开，不变量没有维护点 | 只暴露业务语义操作（`deposit`、`withdraw`），而不是字段级接口 |
| 基类参数按值传递、容器存基类对象 | 对象切片，派生部分丢失，多态失效 | 传 `const Base&` 或指针；容器存 `unique_ptr<Base>` |
| 多态基类析构函数没有 `virtual` | 通过基类指针 `delete` 时派生部分不析构，未定义行为 | 多态基类写 `virtual ~Base() = default;` |
| 派生类声明同名函数后调用基类重载失败 | 名字查找在派生类作用域找到名字即停止，隐藏全部基类重载 | `using Base::f;` 引入，或显式写 `Base::f()` |
| 在构造函数/析构函数里调用虚函数 | 此时动态类型是当前构造/析构的类，不体现多态 | 不在构造/析构里依赖多态；需要时用工厂 + 两段式初始化 |
| 用 `protected` 数据成员「方便派生类」 | 派生类可任意改内部状态，封装被破坏 | 数据保持 `private`，给派生类提供 `protected` 成员函数 |
| 为了复用实现而 `public` 继承 | `is-a` 不成立，基类变化会破坏派生类 | 组合优先；确实需要实现复用时考虑 `private` 继承 + `using` 暴露 |
| 多继承菱形结构 | 公共基类子对象重复，成员访问有歧义 | 用虚继承（谨慎，有额外开销），或改用接口类 + 组合 |

## 六、与其他主题的关系

- **前置**：[类与对象、成员变量或成员函数](../类与对象、成员变量或成员函数/README.md)——类的定义、`this`、访问控制基础。
- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../构造函数、析构函数、拷贝构造、赋值运算符/README.md)——派生类构造/析构顺序、基类子对象初始化。
- **延伸**：[虚函数、纯虚函数、抽象类、虚析构](../虚函数、纯虚函数、抽象类、虚析构/README.md)——多态的实现机制、`override`/`final`、虚析构。
- **延伸**：[运算符重载、友元](../运算符重载、友元/README.md)——`friend` 如何受控地突破封装。
- **延伸**：[静态成员、常成员函数](../静态成员、常成员函数/README.md)——`const` 接口是多态契约的一部分。
- **延伸**：[RAII 思想](../RAII%20思想/README.md)——多态基类 + 智能指针 + 虚析构共同保证资源安全释放。
- **延伸**：[内存对齐、对象模型基础](../../3.%20内存管理与资源管理/内存对齐、对象模型基础/README.md)——从布局看基类子对象与切片。
- **延伸**：[迭代器与容器适配器](../../4.%20标准库与%20STL/迭代器与容器适配器/README.md)——静态多态（模板/迭代器）与动态多态的对比。

## 七、自测与面试追问

1. 封装的本质是什么？为什么「所有成员都加 getter/setter」反而破坏封装？
2. `public`、`protected`、`private` 继承分别表达什么语义？`private` 继承与组合如何取舍？
3. 什么是对象切片？哪些写法会触发？为什么传引用能避免？
4. 重载（overload）、覆盖（override）、隐藏（hide）三者的判定条件分别是什么？
5. 为什么多态基类的析构函数必须是 `virtual`？不写时实际发生了什么？
6. C++ 中动态多态生效需要同时满足哪些条件？构造函数里调用虚函数为什么不算多态？
7. 为什么说「组合优于继承」？继承带来的耦合具体体现在哪里？
8. 多继承的菱形问题是什么？虚继承解决它，却引入了哪些代价与限制？
