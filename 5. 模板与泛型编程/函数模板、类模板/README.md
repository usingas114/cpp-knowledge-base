> 所属章节：[5. 模板与泛型编程](../README.md)｜[返回知识库总目录](../../README.md)

# 函数模板、类模板

## 一、定位与解决的问题

模板是 C++ 的**编译期代码生成机制**：你写一份「蓝图」，编译器在遇到具体类型时把它实例化成真正的函数或类。它的直接价值是消除「为 `int` 写一遍、为 `double` 再写一遍、为自定义类型再写一遍」的重复；更深层的价值是**零开销抽象**——泛型代码在编译后与手写特化代码性能相同，没有虚函数调用、没有装箱、没有运行期类型检查。

理解模板要抓住一个核心事实：**模板本身不是代码，实例化后才是代码**。`template <typename T> T max(T, T)` 在未被使用时不生成任何机器码；只有出现 `max(1, 2)` 时，编译器才推导出 `T = int` 并生成一个具体的 `max<int>` 函数。这解释了模板的绝大多数「怪现象」：为什么定义要放头文件、为什么错误信息很长、为什么未使用的成员函数即使有语法错误也能通过编译。

与普通函数 / 类相比，模板多了两个阶段：**定义阶段**只做与模板参数无关的检查（两阶段查找的第一阶段），**实例化阶段**才用具体实参替换并检查依赖名。后续「推导与特化」「可变参数」「SFINAE」「concepts」全部建立在本篇的实例化模型之上。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 函数模板 | 用类型参数描述一族函数 | 调用时由实参推导 `T`，每个实参组合生成一个实例 |
| 类模板 | 用类型 / 非类型参数描述一族类 | 类名不是类型，`Box` 不是类型，`Box<int>` 才是 |
| 类型参数 | `typename T` 或 `class T` | 二者等价；统一写 `typename` 更清晰 |
| 非类型模板参数 | `int N`、`std::size_t N`、指针 / 引用；C++20 增加浮点与字面类型 | 必须是编译期常量，参与类型身份（`A<3>` ≠ `A<4>`） |
| 模板模板参数 | 参数本身是一个模板，如 `template <typename...> class C` | 用于「传入容器模板」；C++17 起可用 `typename` 代替 `class` |
| 隐式实例化 | 使用模板时由编译器自动生成实例 | 同一实参组合在程序中只生成一份（ODR 合并） |
| 显式实例化 | `template class Box<int>;` 强制在指定位置生成 | 可把实现藏在 `.cpp`，但必须预先知道全部实参 |
| 成员函数模板 | 类模板或普通类内部的模板成员函数 | 不能是 `virtual`；不能与类模板参数推导同时依赖 |
| 延迟实例化 | 类模板成员函数只在被使用时才实例化 | 未调用成员里的错误不会被发现 |
| 两阶段查找 | 非依赖名在定义期查，依赖名在实例化期查 | 依赖类型加 `typename`，依赖模板成员加 `.template` |
| 分离编译限制 | 实例化需要看到完整定义 | 定义放头文件，或显式实例化 + `extern template` 声明 |
| 模板重载 | 同名模板与非模板函数共存 | 若匹配程度相同，**非模板函数优先** |
| 代码膨胀 | 每个实参组合生成独立代码 | 共同逻辑提取到非模板基类或 `void*` 实现层 |

## 三、语法速查

```cpp
// 1. 函数模板：类型参数由调用实参推导
template <typename T>
T myMax(T a, T b) { return a < b ? b : a; }

// 2. 显式指定模板实参（绕过推导）
myMax<double>(1, 2.5);          // T = double，int 提升为 double

// 3. 类模板：类名不是类型，Box<int> 才是
template <typename T, std::size_t N = 1>
class Box {
    T data_[N]{};
public:
    T& operator[](std::size_t i) { return data_[i]; }
};

// 4. 类模板的成员函数模板（常配合完美转发）
template <typename T>
struct Wrapper {
    T value;
    template <typename U>
    void assign(U&& u) { value = std::forward<U>(u); }   // 需要 <utility>
};

// 5. 非类型模板参数
template <int N>
struct Fact { static constexpr int value = N * Fact<N - 1>::value; };
template <> struct Fact<0> { static constexpr int value = 1; };

// 6. 模板模板参数：接受「模板」本身
template <template <typename, typename> class C, typename T>
struct Stack { C<T, std::allocator<T>> impl; };          // 需要 <memory>

// 7. 显式实例化定义 / 声明
template class Box<double, 4>;      // 定义：在此 TU 生成代码
extern template class Box<int, 8>;  // 声明：别处已生成，避免重复

// 8. 依赖名消歧
template <typename C>
void first(const C& c) {
    typename C::value_type v = *c.begin();  // 依赖类型：typename
}
template <typename M>
int row0(const M& m) { return m.template row<0>(); } // 依赖模板成员：.template
```

## 四、代码示例

### 示例 1：函数模板与普通函数重载

```cpp
#include <cstring>
#include <iostream>
#include <string>
template <typename T>
T maxValue(T a, T b) {
    return a < b ? b : a;
}
// 非模板重载：指针的 < 比较的是地址，语义不对，必须单独处理
const char* maxValue(const char* a, const char* b) {
    return std::strcmp(a, b) < 0 ? b : a;
}
int main() {
    std::cout << maxValue(3, 7) << '\n';                             // T = int
    std::cout << maxValue(std::string("a"), std::string("b")) << '\n'; // T = std::string
    const char* s1 = "apple";
    const char* s2 = "banana";
    std::cout << maxValue(s1, s2) << '\n';  // 非模板重载精确匹配，优先于模板
    // maxValue(1, 2.5);  // 编译错误：T 同时被推导为 int 和 double
    std::cout << maxValue<double>(1, 2.5) << '\n';  // 显式指定 T 即可
}
```

**要点**：模板推导不做隐式类型转换（除数组 / 函数退化、顶层 `const` 去除等少数例外），所以 `maxValue(1, 2.5)` 推导冲突。当非模板函数与模板特化都精确匹配时，**非模板函数优先**，这正是给 `const char*` 单独写重载的原因。

### 示例 2：类模板 + 成员函数模板

```cpp
#include <iostream>
#include <string>
#include <utility>
template <typename T>
class Box {
public:
    explicit Box(T value) : value_(std::move(value)) {}
    T& get() { return value_; }
    const T& get() const { return value_; }
    // 成员函数模板：接受任意能赋值给 T 的类型
    template <typename U>
    void set(U&& value) {
        value_ = std::forward<U>(value);   // 保留值类别
    }
private:
    T value_;
};
int main() {
    Box<std::string> b("hello");
    b.set("world");                        // U = const char (&)[6]
    b.set(std::string("!!"));              // U = std::string，走移动赋值
    std::cout << b.get() << '\n';          // 输出 world!!
    const Box<int> ci(42);
    std::cout << ci.get() << '\n';         // 调用 const 版本 get
}
```

**要点**：成员函数模板不参与类模板参数推导，`Box b("hi")` 在 C++17 前无法推导 `T`（C++17 的 CTAD 可以，见[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)）。`U&&` 是转发引用而非右值引用，`std::forward` 才能把实参的值类别原样传下去。

### 示例 3：非类型模板参数与模板模板参数

```cpp
#include <cstddef>
#include <iostream>
#include <list>
#include <memory>
#include <vector>
template <typename T, std::size_t N>
struct FixedArray {
    T data[N]{};
    static constexpr std::size_t size = N;
    T& operator[](std::size_t i) { return data[i]; }
    const T& operator[](std::size_t i) const { return data[i]; }
};
// Container 是「模板」而不是具体类型
template <template <typename, typename> class Container, typename T>
class Stack {
public:
    void push(const T& v) { c_.push_back(v); }
    void pop() { c_.pop_back(); }
    const T& top() const { return c_.back(); }
    bool empty() const { return c_.empty(); }
private:
    Container<T, std::allocator<T>> c_;   // 补上分配器参数以匹配 vector/list
};
int main() {
    FixedArray<int, 4> a;
    a[0] = 42;
    std::cout << a[0] << ' ' << FixedArray<int, 4>::size << '\n';  // 42 4
    Stack<std::vector, int> sv;   // 底层用 vector
    sv.push(1);
    sv.push(2);
    std::cout << sv.top() << '\n';  // 2
    Stack<std::list, int> sl;     // 同一个 Stack 复用 list
    sl.push(9);
    std::cout << sl.top() << '\n';  // 9
}
```

**要点**：`FixedArray<int, 4>` 与 `FixedArray<int, 8>` 是**不同类型**，`N` 参与类型身份。`std::array` 无法直接作为 `template <typename, typename> class` 的实参，因为它的签名是 `<typename, std::size_t>`；模板模板参数必须签名匹配。

### 示例 4：延迟实例化与显式实例化

```cpp
#include <iostream>
#include <string>
template <typename T>
class Holder {
public:
    void ok() { value_ = T{}; }
    // 只有被调用时才会实例化；T 没有 foo() 也不影响编译
    void broken() { value_.foo(); }
private:
    T value_{};
};
// 显式实例化 Holder<int> 会立即实例化 broken()，导致编译错误
// template class Holder<int>;   // 取消注释即报错：int 没有 foo()
int main() {
    Holder<int> h;
    h.ok();          // 合法
    // h.broken();   // 取消注释：int 没有 foo()，此时才报错
    std::cout << "ok\n";
}
```

**要点**：类模板成员函数是**延迟实例化**的，未使用的成员即使逻辑有错也不会被检查。反过来说，这也意味着模板的某些错误会「藏」到调用点才暴露。显式实例化（`template class Holder<int>;`）会立即生成所有成员，因此 `broken()` 的错误此时就会暴露。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 模板定义只放在 `.cpp` 里 | 实例化需要完整定义，链接期找不到符号 | 定义放头文件；或显式实例化并在头文件 `extern template` 声明 |
| 依赖类型漏写 `typename` | 编译器默认把 `T::X` 当值而非类型 | 依赖类型前加 `typename`；依赖模板成员用 `.template` |
| 对 `const char*` 用模板做 `<` 比较 | 比较的是指针地址而不是内容 | 为指针写非模板重载，或改用 `std::string_view` |
| 显式实例化与显式特化混淆 | `template class X<int>;` 是实例化，`template<> class X<int>` 是特化 | 按语义选；特化必须出现在首次使用之前 |
| 非类型模板参数传运行期变量 | 模板参数必须是编译期常量 | 用 `constexpr` 常量或字面量；C++20 起支持浮点与部分类类型 |
| 指望实参推导做隐式转换 | 推导阶段不允许用户定义转换 | 显式指定模板实参，或先转换实参类型 |
| 以为未使用的成员会被检查 | 类模板成员函数延迟实例化 | 依赖该特性时注意错误可能推迟到调用点 |
| 模板参数写 `class` 与 `typename` 混用 | 历史上 `class` 仅表示类型参数 | 统一 `typename`；C++17 前模板模板参数只能用 `class` |
| 模板递归过深 | 编译器实例化深度有上限（常见约 900 层） | 改用折叠表达式、`constexpr` 循环或显式展开 |
| 头文件里定义普通辅助函数 | 多个翻译单元包含导致重复定义 | 加 `inline`，或放入匿名命名空间 |

## 六、与其他主题的关系

- **前置**：[第 1 章 基础语法与程序设计](../../1.%20基础语法与程序设计/README.md)——函数声明 / 定义、重载决议与隐式转换序列是理解模板重载的基础。
- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——类模板的成员函数、构造 / 析构规则与普通类的规则完全一致。
- **延伸**：[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)——本篇只讲了「定义与实例化」，下一步是编译器如何推导实参、如何为特定类型定制实现。
- **延伸**：[可变参数模板](../可变参数模板/README.md)——成员函数模板配合参数包，才能写出 `emplace` 风格的通用接口。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——STL 容器与算法全部是类模板 / 函数模板，本篇是读懂它们的钥匙。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——模板实例化对编译时间、目标文件体积与符号链接的影响。

## 七、自测与面试追问

1. 模板是什么时候变成机器码的？为什么说「模板本身不是代码」？
2. 为什么函数模板的实参推导不做隐式类型转换？`maxValue(1, 2.5)` 为什么失败，有哪几种修复方式？
3. 类模板的成员函数为什么可以延迟实例化？这一特性带来的好处和风险各是什么？
4. 模板的定义为什么通常必须放在头文件里？显式实例化能在什么场景下解决分离编译问题，代价是什么？
5. 非类型模板参数允许哪些类型？`FixedArray<int, 4>` 与 `FixedArray<int, 8>` 是什么关系？
6. 模板模板参数的签名匹配规则是什么？为什么 `std::array` 不能直接传给 `template <typename, typename> class` 参数？
7. `typename` 和 `.template` 分别在什么情况下必须写？不写会发生什么？
8. 函数模板、函数重载、显式特化同时存在时，编译器按什么顺序选择？

> 下一篇：[模板参数推导、特化、偏特化](../模板参数推导、特化、偏特化/README.md)
