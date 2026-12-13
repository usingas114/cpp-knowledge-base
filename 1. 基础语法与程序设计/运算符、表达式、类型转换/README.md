> 所属章节：[1. 基础语法与程序设计](../README.md)｜[返回知识库总目录](../../README.md)

# 运算符、表达式、类型转换

## 一、定位与解决的问题

表达式是程序的计算单元。一个表达式由运算符和操作数组成，编译期要决定两件事：**怎么解析**（运算符优先级与结合性）与**按什么类型计算**（操作数类型与转换规则），运行期还要决定**什么时候求值**（求值顺序与短路）。三者中任何一环理解错，都会得到「看起来对、结果却不对」的代码。

C++ 的运算符表极长，且大部分运算符允许重载（见第 2 章），但基础语义仍来自 C。真正让初学者踩坑的不是优先级，而是**隐式类型转换**：整数提升、算术转换、布尔转换、用户定义转换会在你毫无察觉时把 `int` 变成 `unsigned`、把 `double` 截断成 `int`、把指针转成 `bool`。很多线上问题（大数比较失败、负数索引变成天文数字）都源于此。

C++ 提供四种显式转换（`static_cast`、`dynamic_cast`、`const_cast`、`reinterpret_cast`）来替代 C 风格的 `(T)x`，因为后者无法表达意图，甚至可能悄悄做出 `reinterpret_cast` 级别的危险操作。理解这四种转换各自「允许做什么、编译器检查什么」，是阅读真实工程代码的基本功。

本章还要建立「未定义行为」的直觉：有符号溢出、除零、移位越界、同一对象被无序列化地修改多次，都是 UB。UB 不是「结果随机」，而是「编译器可以完全不按你想象的方式生成代码」，因此不要写依赖 UB 的程序，也不要用它来「测试编译器」。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 左值 / 右值 | 值类别（value category）：lvalue / prvalue / xvalue | 决定能否取地址、能否绑定引用、能否被移动 |
| 优先级 | 决定表达式的解析树形状 | `*` 高于 `+`；不确定就加括号 |
| 结合性 | 同级运算符的结合方向 | 算术、关系、逻辑左结合；赋值、`?:` 右结合 |
| 求值顺序 | 操作数在何时求值 | C++17 明确了部分顺序；多数操作数仍未指定 |
| 短路求值 | `&&` / `\|\|` 左操作数决定是否求值右侧 | 依赖短路做空指针检查是惯用法 |
| 整数提升 | 小整型先提升为 `int` | `char`、`bool`、`short` 参与运算前提升，不会在 `char` 上回绕 |
| 算术转换 | 不同操作数转为公共类型 | 有符号与无符号混合时转无符号，易出坑 |
| 隐式转换 | 编译器自动插入的转换 | 可能丢精度、引发二义性；单参构造函数加 `explicit` |
| `static_cast` | 相关类型间的转换 | 数值转换、向上转型、`void*` 转回具体指针 |
| `dynamic_cast` | 多态类型的安全向下转型 | 需要 RTTI；失败返回空指针，引用失败抛 `bad_cast` |
| `const_cast` | 增删 `const` / `volatile` | 只有原对象本身可写时才能安全修改，否则 UB |
| `reinterpret_cast` | 重新解释位模式 | 平台相关，用于底层接口，业务代码基本不用 |
| 列表初始化窄化 | `{}` 禁止窄化转换 | `int x{3.9}` 编译错误，`int x(3.9)` 静默截断 |
| 位运算 | 按位与、或、异或、取反、左移、右移 | 移位数必须非负且小于位宽；有符号右移由实现定义 |

## 三、语法速查

```cpp
#include <cstdint>
#include <vector>
// 1. 优先级（从高到低，节选）与结合性
// 后缀: () [] . -> ++ --           左
// 一元: ! ~ + - * & ++ -- sizeof   右
// 乘除模 -> 加减 -> 移位 -> 关系 -> 相等
// 位与 -> 位异或 -> 位或 -> 逻辑与 -> 逻辑或
// 三目(右) -> 赋值(右) -> 逗号(左)
int r = 1 + 2 * 3;            // 7，不是 9
int s = (1 + 2) * 3;          // 9
// 2. 短路求值
int* p = nullptr;
if (p != nullptr && *p > 0) { /* 左操作数为假，右侧不求值 */ }
// 3. 整数提升与算术转换
char c = 'A';
int n = c + 1;                // char 先提升为 int
unsigned u = 1;
int i = -1;
bool mixed = (i < u);         // false：i 被转为大无符号数
// 4. 四种显式转换
double d = 3.99;
int a = static_cast<int>(d);              // 3：截断，有定义
const int ci = 10;
int* pi = const_cast<int*>(&ci);          // 可编译，但通过 pi 写入是 UB
std::uintptr_t addr = reinterpret_cast<std::uintptr_t>(pi);
// 5. 列表初始化
int i1{42};
// int i2{3.14};              // 错误：窄化
std::vector<int> v1(3);       // 3 个 0
std::vector<int> v2{3};       // 1 个元素 3
// 6. 位运算
constexpr unsigned kRead  = 1u << 0;
constexpr unsigned kWrite = 1u << 1;
unsigned flags = kRead | kWrite;
bool hasWrite = (flags & kWrite) != 0;
flags &= ~kRead;
// 7. sizeof、三目、逗号
auto sz = sizeof(int);                    // std::size_t
int m = (a > 0) ? a : -a;
for (int i = 0, j = 10; i < j; ++i, --j) { }
// 8. C++20：类型双关的安全写法
// auto bits = std::bit_cast<std::uint32_t>(1.0f);
```

## 四、代码示例

### 示例 1：有符号与无符号混用的陷阱

```cpp
#include <iostream>
#include <vector>
int main() {
    std::vector<int> v{1, 2, 3};
    // for (std::size_t i = v.size() - 1; i >= 0; --i)  // 死循环：无符号永不为负
    for (std::size_t i = v.size(); i-- > 0; ) {          // 先判断再自减的惯用法
        std::cout << v[i] << ' ';
    }
    std::cout << '\n';
    int i = -1;
    unsigned u = 1;
    std::cout << std::boolalpha << (i < u) << '\n';      // false：-1 转为 UINT_MAX
}
```

**规则**：有符号与同宽无符号比较时，有符号操作数先转为无符号，负数会变成极大值。容器下标统一用 `std::size_t` 时，要特别小心倒序循环与 `size() - 1`。

### 示例 2：整数提升

```cpp
#include <cstdint>
#include <iostream>
int main() {
    std::uint8_t a = 200, b = 100;
    auto sum = a + b;              // 二者先提升为 int，sum 是 int，值 300
    std::cout << sum << '\n';      // 300，没有回绕
    std::uint8_t c = a + b;        // 300 赋回 8 位，对 256 取模得到 44
    std::cout << static_cast<int>(c) << '\n';   // 44
    std::uint16_t x = 65535;
    auto y = x + 1;                // 提升为 int 后计算，y == 65536
    std::cout << y << '\n';
}
```

**要点**：`uint8_t` / `uint16_t` 参与运算前会被提升为 `int`，所以中间结果不会在窄类型上回绕；只有赋回窄类型时才发生转换。

### 示例 3：四种显式转换的正确用法

```cpp
#include <iostream>
struct Base { virtual ~Base() = default; };
struct Derived : Base { void hello() const { std::cout << "Derived\n"; } };
struct Other : Base {};
int main() {
    double d = 3.99;
    int n = static_cast<int>(d);                 // 数值转换：截断，有定义
    Derived der;
    Base* bp = &der;
    if (auto* dp = dynamic_cast<Derived*>(bp)) { // 安全向下转型
        dp->hello();
    }
    Other* op = dynamic_cast<Other*>(bp);        // 失败返回 nullptr
    const int ci = 42;
    // int* p = const_cast<int*>(&ci); *p = 0;   // 写 const 对象是 UB
    int* pm = const_cast<int*>(&n);              // n 本身可写，合法
    *pm = 7;
    std::cout << n << ' ' << (op == nullptr) << '\n';
}
```

**选择顺序**：能用 `static_cast` 就别用 `reinterpret_cast`；需要运行期类型检查才用 `dynamic_cast`；`const_cast` 只用于兼容旧接口，且保证对象本身非 `const`。

### 示例 4：列表初始化与 `vector` 的括号差异

```cpp
#include <iostream>
#include <vector>
int main() {
    // int a{3.14};            // 编译错误：列表初始化禁止窄化
    int b(3.14);               // 3：允许窄化，容易静默出错
    int c = 3.14;              // 3
    std::vector<int> v1(5);    // 5 个 0：调用 (count)
    std::vector<int> v2{5};    // 1 个 5：调用 initializer_list
    std::vector<int> v3{1, 2, 3};
    std::cout << v1.size() << ' ' << v2.size() << ' ' << v3.size() << '\n';
    std::cout << b << ' ' << c << '\n';
}
```

**要点**：`{}` 会优先匹配 `initializer_list` 构造函数，`()` 不会。构造容器时两者语义可能完全不同，这是 C++11 之后最常见的「初始化歧义」。

### 示例 5：优先级、结合性与求值顺序

```cpp
#include <iostream>
int main() {
    int x = 10, y = 20;
    x = y = 30;                    // 右结合：x = (y = 30)
    int a = 1, b = 2;
    int c = a + b * 3;             // 7：乘先于加
    int d = a << 1 + 1;            // 4：加法优先于移位，等价 a << 2
    // f(next(), next());          // 两个实参的求值顺序未指定（C++17 起保证不交错）
    // int i = 0; i = i++ + 1;     // C++17 前 UB；语义易误读，不要这样写
    std::cout << x << ' ' << y << ' ' << c << ' ' << d << '\n';
}
```

**要点**：优先级决定「谁和谁结合」，求值顺序决定「谁先算」，两者互不替代。有副作用的表达式不要依赖求值顺序。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 依赖优先级记忆写表达式 | `a & b == c` 实际解析为 `a & (b == c)` | 不确定就加括号，比较运算显式写 `!= 0` |
| 有符号与无符号混合运算 | 有符号操作数被转为无符号 | 开启 `-Wsign-compare`；容器下标用 `std::size_t` 并注意边界 |
| 无符号倒序循环 | `i >= 0` 永远为真 | 用 `for (std::size_t i = n; i-- > 0; )` 或反向迭代器 |
| 有符号整数溢出 | UB，优化后结果不可预测 | 运算前检查边界，或提升到更宽的有符号类型 |
| 移位越界或负数移位 | 移位量小于 0 或不小于位宽是 UB | 先判断范围；无符号右移语义明确 |
| 通过 `const_cast` 写真正的 `const` 对象 | 修改 `const` 对象是 UB | 只用于旧接口，并确保对象本身可写 |
| 对非多态类型用 `dynamic_cast` | 基类没有虚函数，无法做 RTTI | 至少保留虚析构或虚函数 |
| 使用 C 风格转换 `(T)x` | 无法区分转换种类，可能退化为 `reinterpret_cast` | 优先四种命名转换，并按意图选择 |
| `printf` 格式符与参数类型不匹配 | 可变参数无类型检查，UB | 用 iostream / `std::format`（C++20），或开足编译警告 |
| 浮点数直接用 `==` 比较 | 二进制表示存在舍入误差 | 用容差比较 `std::abs(a - b) <= eps` |

## 六、与其他主题的关系

- **前置**：[变量、数据类型、常量、作用域、生命周期](../变量、数据类型、常量、作用域、生命周期/README.md)——类型决定提升与转换的方向。
- **前置**：[第 1 章索引](../README.md)——本章在知识地图中的位置。
- **延伸**：[流程控制](../流程控制/README.md)——条件与循环都依赖表达式转 `bool`。
- **延伸**：[函数](../函数/README.md)——实参到形参的隐式转换与重载决议。
- **延伸**：[数组、字符串、结构体、枚举、联合体](../数组、字符串、结构体、枚举、联合体/README.md)——数组退化、枚举与整型的转换。
- **延伸**：[运算符重载、友元](../../2.%20面向对象编程/运算符重载、友元/README.md)——为用户定义类型赋予运算符语义。
- **延伸**：[类与对象、成员变量或成员函数](../../2.%20面向对象编程/类与对象、成员变量或成员函数/README.md)——用户定义转换与 `explicit`。
- **延伸**：[右值引用、移动语义、完美转发](../../3.%20内存管理与资源管理/右值引用、移动语义、完美转发/README.md)——值类别决定了能否移动。

## 七、自测与面试追问

1. 运算符优先级和求值顺序有什么区别？各举一个反例。
2. C++17 对求值顺序补充了哪些规则？函数实参的求值顺序是否已确定？
3. 为什么 `-1 < 1u` 的结果是 `false`？完整的转换规则是什么？
4. 四种命名转换分别适用什么场景？为什么工程规范要求禁用 C 风格转换？
5. 列表初始化为什么更安全？`std::vector<int> v(10)` 与 `v{10}` 有什么区别？
6. 哪些移位操作是未定义行为？有符号数的右移为什么是「实现定义」？
7. 为什么浮点数不能直接用 `==` 比较？如何正确比较两个浮点数？
8. 短路求值有什么风险？举例说明把有副作用的表达式放在右侧会怎样。
