> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# 右值引用、移动语义、完美转发

## 一、定位与解决的问题

C++ 的每个表达式都有**值类别**（value category）：**左值**（lvalue）表示有名字、可取地址的对象；**纯右值**（prvalue）表示临时结果；C++11 又细化了**将亡值**（xvalue），表示「即将被销毁、资源可以被窃取」的对象。值类别决定了表达式能否被赋值、能否绑定引用、以及在重载决议中选中哪个函数。

C++11 引入**右值引用**（`T&&`），让函数能够区分「实参是临时对象」还是「实参还会被继续使用」。这直接支撑了**移动语义**：临时对象的资源不必深拷贝，可以直接「偷」过来，把源对象置空。`std::vector` 扩容、函数返回大对象、`unique_ptr` 转移所有权，性能提升都源于此。

**完美转发**（perfect forwarding）解决另一个问题：泛型包装器（`make_unique`、`emplace_back`、`std::thread`、工厂函数）需要把实参**原样**传给下层函数，既不能多一次拷贝，也不能丢失「左值 / 右值」信息。答案是用**转发引用**（`T&&` 在推导语境中）加 `std::forward`。

最关键的一个认知是：**`std::move` 本身不移动任何东西**，它只是一个到右值引用的类型转换；真正发生移动是在匹配到移动构造 / 移动赋值之后。同样，**`std::forward` 不转发任何东西**，它只是有条件地把实参转换回原来的值类别。理解这两句话，就理解了本节 90% 的内容。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 左值 lvalue | 有名字、可取地址的表达式 | 变量、解引用结果、返回引用的函数调用 |
| 将亡值 xvalue | 资源可被窃取的「将死」对象 | `std::move(x)` 的结果；右值引用的来源 |
| 纯右值 prvalue | 临时计算结果 | 字面量、临时对象、返回值的函数调用 |
| 右值引用 `T&&` | 只能绑定右值的引用 | 用于移动构造 / 移动赋值；本身是左值 |
| 转发引用 forwarding reference | 模板推导中的 `T&&` / `auto&&` | 左值实参推导为 `T&`，右值推导为 `T` |
| 引用折叠 reference collapsing | `& + & = &`，其余含 `&&` 为 `&&` | 转发引用能保持值类别的机制 |
| `std::move` | 无条件转换为右值引用 | 只是 `static_cast<T&&>`，不移动、不析构 |
| `std::forward<T>` | 有条件地保持值类别 | 仅用于转发引用；模板参数必须显式给出 |
| 移动构造 / 移动赋值 | 窃取源对象资源 | 应 `noexcept`；源对象进入有效但未指定状态 |
| 被移动对象状态 | valid but unspecified | 可析构、可赋值；不要读取其内容 |
| RVO / NRVO | 返回值优化 / 具名返回值优化 | C++17 起返回纯右值时拷贝省略是强制的 |
| `noexcept` 与 `move_if_noexcept` | 扩容时优先选择不抛异常的移动 | 移动构造不是 `noexcept` 时 `vector` 可能改用拷贝 |

## 三、语法速查

```cpp
// 1. 值类别与引用绑定
int x = 1;
int& lr = x;              // 左值引用
int&& rr = 42;            // 右值引用绑定纯右值
// int&& bad = x;         // 错误：右值引用不能绑定左值
const int& cr = 42;       // const 左值引用也能绑定右值（只读）

// 2. std::move 只是类型转换
std::string s = "hello";
std::string&& r = std::move(s);   // r 绑定 s，s 并未被清空
std::string t = std::move(s);     // 这里才真正调用移动构造

// 3. 转发引用（仅出现在推导语境）
template <class T>
void wrapper(T&& arg) {           // T 被推导：左值 -> T&，右值 -> T
    target(std::forward<T>(arg)); // 保持原值类别
}
// auto&& alsoForwarding = expr;  // auto&& 同样是转发引用

// 4. 引用折叠规则
// T&  &  -> T&      T&  && -> T&
// T&& &  -> T&      T&& && -> T&&
```

## 四、代码示例

### 示例 1：值类别与重载选择

```cpp
#include <iostream>
#include <string>
#include <utility>

void take(std::string&)       { std::cout << "左值引用\n"; }
void take(const std::string&) { std::cout << "const 左值引用\n"; }
void take(std::string&&)      { std::cout << "右值引用\n"; }

int main() {
    std::string s = "hello";
    take(s);                    // 左值引用
    take(std::move(s));         // 右值引用：move 只是 static_cast<std::string&&>

    const std::string cs = "const";
    take(std::move(cs));        // const 左值引用：const T&& 不匹配 T&&
}
```

**要点**：`std::move` 的结果是 `std::string&&`，本身是个左值表达式（有名字的引用变量），所以能绑定到 `T&&` 形参；对 `const` 对象 `std::move` 得到 `const T&&`，无法匹配移动构造，只能拷贝。

### 示例 2：移动构造、移动赋值与被移动状态

```cpp
#include <cstddef>
#include <iostream>
#include <utility>

class Buffer {
public:
    explicit Buffer(std::size_t n) : data_(new int[n]{}), size_(n) {}
    ~Buffer() { delete[] data_; }

    Buffer(const Buffer& o) : data_(new int[o.size_]), size_(o.size_) {   // 拷贝
        for (std::size_t i = 0; i < size_; ++i) data_[i] = o.data_[i];
        std::cout << "拷贝\n";
    }
    Buffer(Buffer&& o) noexcept : data_(o.data_), size_(o.size_) {        // 移动
        o.data_ = nullptr;
        o.size_ = 0;
        std::cout << "移动\n";
    }
    Buffer& operator=(Buffer&& o) noexcept {
        if (this != &o) {
            delete[] data_;
            data_ = o.data_;
            size_ = o.size_;
            o.data_ = nullptr;
            o.size_ = 0;
        }
        return *this;
    }
    std::size_t size() const { return size_; }

private:
    int* data_;
    std::size_t size_;
};

int main() {
    Buffer a(4);
    Buffer b = std::move(a);         // 移动构造
    std::cout << "a.size = " << a.size() << '\n';   // 0（本实现）
    Buffer c(2);
    c = std::move(b);                // 移动赋值
    std::cout << c.size() << '\n';   // 4
}
```

**要点**：移动操作必须把源对象的指针置空，否则源对象析构时会释放已被窃取的资源。被移动对象之后只能析构或重新赋值；示例中读取 `a.size()` 只是本实现的观察，标准并不保证具体值。

### 示例 3：引用折叠与完美转发

```cpp
#include <iostream>
#include <string>
#include <utility>

void target(int&)  { std::cout << "int&\n"; }
void target(int&&) { std::cout << "int&&\n"; }

template <class T>
void relay(T&& arg) {                    // 转发引用
    target(std::forward<T>(arg));        // 保持值类别
}

int main() {
    int x = 1;
    relay(x);                 // T 推导为 int&，引用折叠后是左值
    relay(2);                 // T 推导为 int，转发为右值
    relay(std::move(x));      // T 推导为 int，转发为右值
}
```

**要点**：`std::forward<T>(arg)` 只在 `T` 是推导出来的模板参数时才有意义；循环或多次调用中对同一实参反复 `forward` 是危险写法（第一次转发就可能把资源移走）。

### 示例 4：RVO 与 `return std::move`

```cpp
#include <iostream>
#include <string>
#include <utility>

std::string makeValue() {
    std::string s = "local";
    return s;                  // NRVO：直接在返回值位置构造，零拷贝零移动
}

std::string makeMoved() {
    std::string s = "local";
    return std::move(s);       // 抑制 NRVO，强制多一次移动
}

int main() {
    std::cout << makeValue() << ' ' << makeMoved() << '\n';
}
```

**要点**：C++17 起，返回纯右值（如 `return std::string("x");`）的拷贝省略是**语言强制**的；返回具名局部变量是 NRVO（允许但非强制，主流编译器都会做）。写 `return std::move(s);` 会让编译器失去优化机会，属于画蛇添足。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 认为 `std::move` 会移动对象 | 它只是类型转换 | 移动由移动构造 / 移动赋值完成；转换后对象内容不变 |
| 对 `const` 对象 `std::move` | 得到 `const T&&`，匹配不到移动构造 | 移动语义要求非 `const` 对象 |
| 使用被移动对象的值 | 状态有效但未指定 | 只析构或重新赋值；容器元素移动后不要读 |
| 移动构造缺少 `noexcept` | `vector` 扩容退化为拷贝 | 不抛异常时标记 `noexcept`；必要时 `=default` |
| `return std::move(局部变量)` | 抑制 NRVO，多一次移动 | 直接 `return 局部变量;` |
| 把 `T&&` 形参都当成右值 | 具名右值引用本身是左值 | 需要继续传递时用 `std::move` 或 `std::forward` |
| 对转发引用做多次 `forward` | 第一次转发可能已移走资源 | 每个实参只转发一次；循环中避免重复转发 |
| 转发花括号列表 / `NULL` / 重载函数名 | 无法推导或语义错误 | 显式构造对象、用 `nullptr`、用函数指针或 lambda 包装 |
| 通用引用模板与普通重载同名 | 模板精确匹配，普通重载被遮蔽 | 用 concepts / `enable_if` 限制模板适用范围 |

## 六、与其他主题的关系

- **前置**：[拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值](../拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值/README.md)——移动语义的落点是五个特殊成员函数。
- **前置**：[运算符、表达式、类型转换](../../1.%20基础语法与程序设计/运算符、表达式、类型转换/README.md)——`std::move` 的本质是一次 `static_cast`。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——`unique_ptr` 的独占转移完全依赖移动语义。
- **延伸**：[栈、堆、静态存储区、内存布局](../栈、堆、静态存储区、内存布局/README.md)——栈上临时对象是右值的主要来源。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——移动语义与 RAII 共同构成现代 C++ 的资源管理模型。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`emplace_back`、`std::thread`、`std::function` 都是完美转发的使用者。

## 七、自测与面试追问

1. 左值、将亡值、纯右值分别是什么？`std::move(x)` 的结果属于哪一类？
2. `std::move` 到底做了什么？为什么说它「不移动任何东西」？
3. 什么是转发引用？`T&&` 在模板参数和普通函数参数中有什么区别？
4. 引用折叠的四条规则是什么？它如何让 `T&&` 同时接受左值和右值？
5. `std::forward` 与 `std::move` 的区别是什么？为什么 `std::forward` 必须显式写模板参数？
6. `vector` 扩容时为什么优先选择 `noexcept` 的移动构造？`move_if_noexcept` 的决策逻辑是什么？
7. 什么时候会发生 RVO / NRVO？为什么 `return std::move(局部变量)` 反而更慢？
8. 完美转发在哪些情况下会失败？如何在 C++20 中用 concepts 改进通用引用模板的重载问题？
