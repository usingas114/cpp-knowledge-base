> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 函数

## 一、定位与解决的问题

函数是 C++ 程序的基本组织单元：它把一段逻辑封装成可复用的代码块，通过参数接收输入、通过返回值输出结果。掌握函数的关键在于三点——**怎么传参**（值 / 引用 / 指针）、**怎么返回**（值 / 引用 / `void`）、**编译器怎么挑中它**（重载决议与转换序列）。这三点决定了后续「类与对象」中成员函数、运算符重载、虚函数等一切高级特性的行为基础。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 声明 vs 定义 | 声明告诉编译器「有这个东西」，定义给出实体 | 声明可重复，定义只能一次（ODR） |
| 参数传递 | 按值、按引用、按指针、按 `const` 引用 | 小类型传值，大对象传 `const&` |
| 返回值 | 值、引用、指针、`void` | 严禁返回局部变量或临时对象的引用 |
| 默认参数 | 调用时可省略的末尾参数 | 重载 + 默认参数同时用容易产生二义性 |
| 函数重载 | 同名不同参数列表 | 只按参数列表区分，不看返回值 |
| 内联 | 建议编译器在调用点展开 | `inline` 只是建议；现代 C++ 常用头文件定义 + `constexpr` |
| 函数指针 / `std::function` | 把函数作为值传递 | 回调、排序比较器的基础 |
| `main` | 程序入口 | 返回 0 表示成功，也可不写 `return` |

## 三、语法速查

```cpp
// 1. 声明与定义
int add(int a, int b);          // 声明（一般放头文件）
int add(int a, int b) {         // 定义
    return a + b;
}

// 2. 四种参数传递
void byValue(int x)        { x = 100; }      // 拷贝一份，不改实参
void byRef(int& x)         { x = 100; }      // 传引用，改实参
void byPtr(int* x)         { if (x) *x = 100; } // 传地址，需判空
void byConstRef(const std::string& s) { }    // 大对象只读，避免拷贝

// 3. 默认参数（从右往左连续给）
int power(int base, int exp = 2);

// 4. 重载
int max(int a, int b);
double max(double a, double b);

// 5. 内联 / 常量表达式
inline int square(int x) { return x * x; }
constexpr int cube(int x) { return x * x * x; }   // C++11，编译期可求值

// 6. 函数指针
using BinOp = int(*)(int, int);  // 或 typedef int(*BinOp)(int, int);
BinOp op = add;
op(1, 2);

// 7. 返回引用：返回的对象必须活得比函数久
int& getElement(std::vector<int>& v, std::size_t i) { return v[i]; }
```

## 四、代码示例

### 示例 1：值传递 vs 引用传递 vs const 引用

```cpp
#include <iostream>
#include <string>

void byValue(int x)        { x = 100; }
void byRef(int& x)         { x = 100; }
void byConstRef(const std::string& s) {
    std::cout << s.size() << '\n';   // 不拷贝，只读
}

int main() {
    int a = 1;
    byValue(a);            // a 仍是 1
    byRef(a);              // a 变为 100
    byConstRef(std::string("hello"));  // 绑定临时对象合法，函数调用期间有效
    std::cout << a << '\n';            // 输出 100
}
```

**判断规则**：需要修改实参 → 非 `const` 引用；大对象只读 → `const` 引用；小类型（`int`、指针、枚举）→ 传值；需要「没有对象」这一状态 → 指针或 `std::optional`（C++17）。

### 示例 2：返回值的坑与 RVO

```cpp
#include <string>

std::string makeName() {
    std::string s = "C++";
    return s;              // 合法：返回拷贝，RVO/NRVO 会消除这次拷贝
}

std::string& badReturn() {
    std::string local = "临时";
    return local;          // 未定义行为！函数结束时 local 已销毁
}

std::string&& okMove() {
    std::string s = "move";
    return std::move(s);   // 合法但一般不推荐，返回值优化反而更高效
}
```

**最佳实践**：直接 `return 局部变量;`，让编译器做 RVO/NRVO；不要画蛇添足写 `std::move`（会抑制 RVO，见第 3 章「右值引用、移动语义、完美转发」）。

### 示例 3：函数指针与回调

```cpp
#include <algorithm>
#include <vector>

bool desc(int a, int b) { return a > b; }

int main() {
    std::vector<int> v{3, 1, 2};
    std::sort(v.begin(), v.end(), desc);            // 传函数指针
    std::sort(v.begin(), v.end(), [](int a, int b) { return a > b; }); // 传 lambda
}
```

### 示例 4：默认参数与重载的配合

```cpp
// 错误示范：两个调用点都可能匹配，编译器报二义性
// void f(int a, int b = 1);
// void f(int a);
// f(1);   // 不知道调哪个

// 正确做法：要么只用默认参数，要么只用重载
void draw(int w, int h = 10);
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 返回局部变量或临时对象的引用 | 对象已销毁，悬空引用，未定义行为 | 返回值，或返回指向静态/成员对象的引用 |
| 大对象按值传参 | 每次调用都拷贝，性能损失 | 传 `const T&`，需要转移时传 `T&&` |
| 默认参数重复写在声明和定义处 | 编译错误「重定义默认参数」 | 只在声明（头文件）写默认值一次 |
| 重载 + 隐式转换产生二义性 | 多个重载都能通过标准转换匹配 | 显式类型转换，或减少重载并对参数类型精确化 |
| 把数组当作参数理解错误 | 数组参数衰变为指针，`sizeof` 丢失长度 | 用 `std::array`/`std::vector`，或显式传长度 |
| 对传值参数使用 `std::move` | 对象是形参副本，移动意义有限 | 传 `T` 再 `move` 是常用「sink 参数」写法，但不要对 `const&` 用 `move` |
| 依赖未规定的实参求值顺序 | C++17 前实参求值顺序未指定 | 不要把有副作用的多个实参写在一个调用里 |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../变量、数据类型、常量、作用域、生命周期/README.md)——理解形参是独立变量、引用不产生新对象。
- **前置**：[运算符、表达式、类型转换](../运算符、表达式、类型转换/README.md)——重载决议中的隐式转换序列。
- **延伸**：[命名空间、预处理指令、头文件](../命名空间、预处理指令、头文件/README.md)——函数声明放在头文件、`inline` 与 ODR。
- **延伸**：[类与对象、成员变量或成员函数](../../2.%20面向对象编程/类与对象、成员变量或成员函数/README.md)——成员函数其实是隐含 `this` 参数的函数。
- **延伸**：[lambda 表达式、函数对象](../../4.%20标准库与%20STL/lambda%20表达式、函数对象/README.md)——把函数作为值传递的现代写法。

## 七、自测与面试追问

1. 值传递和引用传递在内存层面分别发生了什么？函数调用栈如何变化？
2. 为什么 C++ 不允许返回局部变量的引用，但允许返回局部变量的值？
3. 默认参数和函数重载一起用时为什么可能产生二义性？举出编译报错的例子。
4. `inline` 在现代 C++ 中的主要作用是什么？为什么头文件里定义函数常用 `inline`？
5. 函数指针、`std::function`、lambda 三者在开销和用法上的区别？
6. 什么是 ADL（参数依赖查找）？它如何影响函数调用？
7. 说明为什么 `const T&` 能绑定临时对象，而 `T&` 不能。
