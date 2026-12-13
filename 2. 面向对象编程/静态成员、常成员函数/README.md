> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# 静态成员、常成员函数

## 一、定位与解决的问题

`static` 与 `const` 是给成员加的两个**限定词**，方向正好相反：`static` 把成员从「每个对象一份」提升到「整个类一份」，`const` 则把成员函数对对象的修改权限收窄为只读。二者组合起来解决一类很实际的问题——属于类型本身而非某个实例的状态（计数器、配置、工厂、单例），以及「操作后对象对外状态不变」的只读接口（查询、打印、比较）。

静态成员变量（static data member）在整个程序中只有一份存储，必须在类外定义（C++17 起 `inline static` 允许在类内定义）。静态成员函数（static member function）**没有 `this` 指针**，因此不能访问非静态成员，也不能被声明为 `const`、`virtual`。理解「没有 `this`」这一点，本节所有限制都能自己推导出来。

`const` 成员函数（const member function）把 `this` 的类型从 `T*` 变成 `const T*`：函数体内不能修改非 `mutable` 成员，而 `const` 对象也只能调用 `const` 成员函数。这套规则被称为 **const 正确性**（const correctness），它把「只读」写进类型系统，让编译器替我们检查。`mutable` 是实现**逻辑 const**（logical const）的合法例外——缓存、互斥锁、调试计数器可以在 `const` 函数里修改。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 静态成员变量 | 属于类、所有对象共享一份存储 | 类内声明，类外定义（C++17 前必须）；C++17 `inline static` 可在类内定义 |
| 静态成员函数 | 没有 `this` 指针的成员函数 | 只能访问静态成员；不能是 `const`/`virtual`/`volatile` |
| 静态成员的访问 | `类名::成员` 或 `对象.成员` | 推荐 `类名::`，语义更清晰 |
| `inline static`（C++17） | 类内直接定义并初始化静态成员 | 头文件安全，解决多翻译单元重复定义问题 |
| `static constexpr` | 编译期常量成员 | C++17 起隐式 `inline`，通常无需类外定义 |
| 静态局部变量 | 函数内 `static` 对象，首次执行到达声明时初始化 | C++11 起初始化线程安全（magic statics） |
| 单例（singleton） | 静态成员函数 + 函数内静态局部对象 | 惰性初始化、线程安全、析构顺序明确 |
| `const` 成员函数 | 承诺不修改对象可见状态，`this` 为 `const T*` | `const` 对象只能调用 `const` 成员函数 |
| `const` 重载 | 同名函数的 `const`/非 `const` 两个版本 | 按对象 cv 限定选择；常用于 `operator[]`、`begin`/`end` |
| `mutable` 成员 | 允许在 `const` 成员函数中被修改 | 用于缓存、锁、计数等逻辑 const 场景 |
| bitwise const | 编译器检查：函数不修改任何非 `mutable` 成员 | 语言层面的 const 语义 |
| logical const | 设计层面：对象对外可观察状态不变 | 内部缓存变化不影响语义，用 `mutable` 实现 |
| `const` 对象 / `const` 引用 | 只读访问对象 | 只能调用 `const` 成员、读 `public` 数据成员 |
| 静态初始化顺序问题 | 不同翻译单元的全局/静态对象初始化顺序未定义 | 用函数内局部静态对象或 `constexpr` 规避 |

## 三、语法速查

```cpp
class Counter {
public:
    Counter()  { ++count_; }
    ~Counter() { --count_; }
    static int count() { return count_; }        // 静态成员函数：没有 this
    static Counter make() { return Counter{}; }  // 工厂函数
private:
    static int count_;                           // 类内声明
};
int Counter::count_ = 0;                         // 类外定义（C++17 前必需）

// C++17：inline static 可在类内定义并初始化
struct Config { inline static int instances = 0; };

// C++17：static constexpr 隐式 inline
struct Limits { static constexpr int kMax = 100; };

// const 成员函数：this 类型为 const T*；const 重载按对象 cv 限定选择
class Buffer {
public:
    std::size_t size() const { return data_.size(); }          // 只读
    int&       at(std::size_t i)       { return data_[i]; }    // 非 const 对象
    const int& at(std::size_t i) const { return data_[i]; }    // const 对象
private:
    std::vector<int> data_;
};

// 单例：函数内静态局部对象，C++11 起初始化线程安全
struct Singleton {
    static Singleton& instance() { static Singleton s; return s; }
    Singleton(const Singleton&) = delete;
    Singleton& operator=(const Singleton&) = delete;
private:
    Singleton() = default;
};
```

## 四、代码示例

### 示例 1：静态计数器（含 C++17 `inline static`）

```cpp
#include <iostream>

class Widget {
public:
    Widget()  { ++alive_; }
    ~Widget() { --alive_; }
    static int alive() { return alive_; }        // 无 this：访问全局/静态状态
private:
    static int alive_;                           // 类内声明
};
int Widget::alive_ = 0;                          // 类外定义，整个程序只有一份

struct Gadget {                                  // C++17：类内 inline 定义
    inline static int alive = 0;
    Gadget()  { ++alive; }
    ~Gadget() { --alive; }
};

int main() {
    {
        Widget a, b;
        std::cout << Widget::alive() << '\n';    // 2
    }
    std::cout << Widget::alive() << '\n';        // 0
    Gadget g;
    std::cout << Gadget::alive << '\n';          // 1
}
```

### 示例 2：`const` 成员函数与 `const` 重载

```cpp
#include <iostream>
#include <vector>

class Readings {
public:
    void add(int v) { data_.push_back(v); }

    // 非 const：允许修改元素
    int& operator[](std::size_t i) { return data_[i]; }
    // const：只读视图
    const int& operator[](std::size_t i) const { return data_[i]; }

    std::size_t size() const { return data_.size(); }

private:
    std::vector<int> data_;
};

void print(const Readings& r) {                  // const 引用 -> 只能调用 const 成员
    std::cout << r.size() << '\n';
    // r.add(1);                                  // 编译错误：add 不是 const 成员
    // r[0] = 1;                                  // 编译错误：调用 const 版本，返回 const int&
}

int main() {
    Readings r;
    r.add(10);
    r[0] = 20;                                   // 非 const 重载：可写
    print(r);
    std::cout << r[0] << '\n';                   // 20
}
```

### 示例 3：`mutable` 与逻辑 const（缓存）

```cpp
#include <iostream>

class Expensive {
public:
    int compute(int x) const {                    // const 承诺：对外状态不变
        if (!cached_ || x != last_) {             // 内部缓存更新属于逻辑 const
            value_ = x * x;
            last_ = x;
            cached_ = true;
            std::cout << "(computed) ";
        }
        return value_;
    }
private:
    mutable bool cached_ = false;                 // 允许在 const 函数中修改
    mutable int  last_ = 0;
    mutable int  value_ = 0;
};

int main() {
    const Expensive e;
    std::cout << e.compute(9) << '\n';            // (computed) 81
    std::cout << e.compute(9) << '\n';            // 81（命中缓存）
}
```

**注意**：`mutable` 只用于「不改变对象可观察状态」的内部实现细节。如果 `const` 函数真的改变了对外可见的业务状态，那是设计错误，应该去掉 `const`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 静态成员变量只有类内声明 | 没有定义，链接期 `undefined reference` | 在某个 `.cpp` 中定义一次；或 C++17 用 `inline static` |
| 在头文件中类外定义静态成员 | 每个包含头文件的翻译单元都定义一份，违反 ODR | 定义放 `.cpp`；需要头文件定义时用 `inline`（C++17） |
| 静态成员函数访问非静态成员 | 静态函数没有 `this`，不知道操作哪个对象 | 通过参数传对象，或改为普通成员函数 |
| 尝试把静态成员函数声明为 `const` | `const` 修饰的是 `this`，静态函数没有 `this` | 静态函数本身就不修改对象；`const` 只用于非静态成员 |
| 在 `const` 成员函数里直接改成员 | `this` 是 `const T*`，成员被视作只读 | 用 `mutable`（逻辑 const），或去掉该函数的 `const` |
| 对 `const` 对象调用非 `const` 成员 | const 正确性检查失败 | 提供 `const` 版本；把只读接口都标 `const` |
| 用 `mutable` 修饰大部分成员 | 等于放弃 const 语义，只求编译通过 | 只给缓存、互斥锁、调试计数等真正的实现细节用 `mutable` |
| 依赖跨翻译单元的静态初始化顺序 | 顺序未定义，可能未构造就使用 | 改用函数内局部静态对象（magic statics）或 `constexpr` |
| 误以为静态成员函数可以是 `virtual` | 虚函数需要对象/`this` 参与动态绑定 | 用「工厂 + 多态」替代静态虚函数的需求 |

## 六、与其他主题的关系

- **前置**：[类与对象、成员变量或成员函数](../类与对象、成员变量或成员函数/README.md)——成员函数的隐含 `this` 是理解静态成员的钥匙。
- **前置**：[函数](../../1.%20基础语法与程序设计/函数/README.md)——重载、`static` 局部变量、`constexpr` 函数。
- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../构造函数、析构函数、拷贝构造、赋值运算符/README.md)——单例需要私有构造；`= delete` 禁止拷贝。
- **延伸**：[封装、继承、多态](../封装、继承、多态/README.md)——`const` 接口是多态契约的一部分；静态成员不能是虚函数。
- **延伸**：[运算符重载、友元](../运算符重载、友元/README.md)——运算符常声明为 `const` 成员函数，友元与 `static` 无关。
- **延伸**：[RAII 思想](../RAII%20思想/README.md)——`const` 成员函数里用 `mutable std::mutex` 配合锁守卫是常见写法。
- **延伸**：[命名空间、预处理指令、头文件](../../1.%20基础语法与程序设计/命名空间、预处理指令、头文件/README.md)——静态成员定义放源文件、`inline` 与 ODR。

## 七、自测与面试追问

1. 静态成员变量与普通成员变量在存储和生命周期上有什么区别？为什么它必须类外定义？
2. 静态成员函数为什么不能访问非静态成员？为什么不能声明为 `const` 或 `virtual`？
3. C++17 的 `inline static` 解决了什么问题？它与 `static constexpr` 有何不同？
4. `const` 成员函数中 `this` 的类型是什么？它如何影响重载决议与 `const` 重载？
5. `mutable` 的语义是什么？为什么说它是「逻辑 const」而不是绕过 const 的后门？
6. 什么是「静态初始化顺序问题」？函数内静态局部对象如何规避它？C++11 的 magic statics 保证了什么？
7. 单例为什么常用「函数内静态局部对象」实现？这种实现有哪些已知局限（析构顺序、测试、多线程）？
8. 一个 `const` 成员函数返回内部成员的引用，可能带来哪些风险？接口该如何设计？
