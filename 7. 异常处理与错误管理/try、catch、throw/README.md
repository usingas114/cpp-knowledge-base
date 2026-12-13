> 所属章节：[7. 异常处理与错误管理](../README.md)｜[返回知识库总目录](../../README.md)

# try/catch/throw

## 一、定位与解决的问题

异常（exception）是 C++ 中「当前函数无法处理、需要向上层报告」的错误传播机制。`throw` 把错误对象从出错点抛出，`catch` 在调用链某一层按类型接收，二者之间的自动对象（automatic object）会按构造逆序析构——这一过程叫**栈展开**（stack unwinding），它是 RAII 能在错误路径上正确释放资源的根本原因。学异常要同时掌握三件事：异常对象的生命周期、栈展开期间的析构规则、捕获的匹配顺序。

异常适合表达「罕见的、需要跨越多个调用层、无法用返回值优雅传递」的错误：构造函数失败、越界访问（`std::vector::at`）、内存分配失败（`std::bad_alloc`）、第三方库上报的错误等。它不适合表达高频且可预期的失败（例如用户输入格式不对），那类失败更适合错误码或 `std::expected`（见本章第 4 个主题）。工程上还要决定是否启用异常：桌面与服务端默认启用；嵌入式、内核、实时系统和部分游戏引擎会用 `-fno-exceptions` 关闭它，此时 `throw` 不可用，STL 中会抛异常的接口也不可用（详见第 5 节与第 4 个主题）。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 抛出（throw） | 用一个表达式初始化「异常对象」并开始向外传播 | 抛值不抛指针；异常对象由运行时管理 |
| 异常对象 | `throw` 时拷贝/移动构造出的对象，存放在运行时管理的存储中 | 生命周期到最后一个处理器结束，`catch` 引用绑定它 |
| 栈展开 | 从 `throw` 点到匹配 `catch` 之间，自动对象按构造逆序析构 | RAII 在错误路径上生效的机制 |
| 捕获（catch） | 按书写顺序做类型匹配，第一个匹配的处理器执行 | 派生类在前、基类在后，`catch (...)` 兜底 |
| 捕获匹配规则 | 精确类型、派生类到基类、指针与限定转换；不做用户定义转换 | 允许 `T`→`const T&`、`Derived*`→`Base*`；不允许 `int`→`long` |
| 按引用捕获 | `catch (const T&)` 绑定异常对象本身 | 避免切片与二次拷贝，保留动态类型 |
| 重抛（rethrow） | `throw;` 重新抛出当前正在处理的异常 | 保持原异常对象与动态类型；`throw e;` 会切片 |
| 未捕获异常 | 没有匹配处理器时调用 `std::terminate` | 默认 `abort`；可用 `std::set_terminate` 定制 |
| 异常规范（noexcept） | 承诺不抛；违反时同样走 `std::terminate` | 详见本章第 3 个主题 |
| 标准异常层次 | `std::exception` 派生 `logic_error`、`runtime_error`、`bad_alloc` 等 | 自定义异常通常继承 `std::runtime_error` |
| 异常开销 | 表驱动模型：不抛时几乎无运行时开销，抛出时昂贵 | 分配异常对象 + 展开栈 + 类型匹配 |
| 函数 try 块 | 包住整个函数体（含初始化列表）的 try/catch | 构造函数中的处理器必须重新抛出 |

## 三、语法速查

```cpp
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>

// 1. 抛出：抛值（对象），不要抛指针
throw std::runtime_error("磁盘只读");

// 2. 捕获：按 const 引用捕获，由具体到通用
try {
    mightThrow();
} catch (const std::invalid_argument& e) {   // 最具体的类型放最前
    // 处理参数错误
} catch (const std::exception& e) {
    // 处理其余标准异常：e.what()
} catch (...) {
    // 兜底：记录后通常重新抛出
    throw;
}

// 3. 重抛：保持动态类型（不要写 throw e;）
try {
    risky();
} catch (const std::exception& e) {
    log(e.what());
    throw;
}

// 4. 自定义异常：继承 std::runtime_error
class AppError : public std::runtime_error {
public:
    explicit AppError(const std::string& msg) : std::runtime_error(msg) {}
};

// 5. 未捕获异常 → std::terminate，可自定义处理器
std::set_terminate([] { std::abort(); });   // 处理器不能返回，也不能抛

// 6. 函数 try 块：构造函数初始化列表抛异常时清理已构造成员
Widget::Widget(int n) try : data_(n) {
    if (n < 0) throw std::invalid_argument("n < 0");
} catch (...) {
    throw;              // 构造函数处理器不能正常返回
}
```

## 四、代码示例

### 示例 1：栈展开会按构造逆序析构局部对象

```cpp
#include <iostream>
#include <stdexcept>

struct Guard {
    const char* name;
    explicit Guard(const char* n) : name(n) { std::cout << "构造 " << name << '\n'; }
    ~Guard() { std::cout << "析构 " << name << '\n'; }
};

void inner() { Guard g1("g1"); throw std::runtime_error("inner 失败"); }
void middle() { Guard g2("g2"); inner(); }   // 异常穿过 middle，g2 也被析构

int main() {
    try {
        Guard g3("g3");
        middle();
    } catch (const std::runtime_error& e) {
        std::cout << "捕获: " << e.what() << '\n';
    }
}
```

输出顺序是 `构造 g3 → g2 → g1 → 析构 g1 → g2 → g3 → 捕获`。即使 `inner`、`middle` 没有写 `catch`，它们的局部对象也会被析构——这正是「用 RAII 管理资源就不会在异常路径泄漏」的原因。

### 示例 2：catch 按书写顺序匹配，派生类必须在前

```cpp
#include <iostream>
#include <stdexcept>
#include <string>

struct AppError : std::runtime_error {
    explicit AppError(const std::string& msg) : std::runtime_error(msg) {}
};
struct NetworkError : AppError {
    explicit NetworkError(const std::string& msg) : AppError(msg) {}
};

void mayFail(int code) {
    if (code == 0) throw NetworkError("连接超时");
    if (code == 1) throw AppError("业务错误");
    if (code == 2) throw std::runtime_error("标准错误");
}

int main() {
    for (int code = 0; code < 4; ++code) {
        try {
            mayFail(code);
        } catch (const NetworkError& e) {          // 最派生类型必须最先写
            std::cout << "NetworkError: " << e.what() << '\n';
        } catch (const AppError& e) {
            std::cout << "AppError: " << e.what() << '\n';
        } catch (const std::exception& e) {
            std::cout << "std::exception: " << e.what() << '\n';
        }
    }
}
```

若先写 `catch (const AppError&)`，`NetworkError` 会被它接住，后面的处理器永远不可达（编译器通常不报错，属于逻辑错误）。把 `catch (AppError e)` 写成按值捕获还会切片，丢失派生类型并多一次拷贝。

### 示例 3：异常对象是拷贝出来的

```cpp
#include <iostream>

struct Payload {
    Payload() { std::cout << "构造 "; }
    Payload(const Payload&) { std::cout << "拷贝 "; }
};

void throwValue() { Payload p; throw p; }   // 输出：构造 拷贝（异常对象）

int main() {
    try {
        throwValue();
    } catch (const Payload&) {   // 按引用绑定异常对象，不再拷贝
        std::cout << "捕获\n";
    }
}
```

按值捕获还会再拷贝一次并切片。异常对象不是抛出的那个局部变量，所以**不要抛局部对象的地址或引用**，也不要抛 `new` 出来的指针——异常对象本由运行时销毁，抛指针只会引入「谁来 `delete`」的歧义。

### 示例 4：rethrow 保留动态类型

```cpp
#include <iostream>
#include <stdexcept>

void readConfig() { throw std::runtime_error("配置文件不存在"); }

void load() {
    try {
        readConfig();
    } catch (const std::exception& e) {
        std::cerr << "[load] 记录日志: " << e.what() << '\n';
        throw;              // 重新抛出原异常对象，动态类型仍是 runtime_error
    }
}

int main() {
    try {
        load();
    } catch (const std::runtime_error& e) {   // 仍能按最派生类型捕获
        std::cout << "上层处理: " << e.what() << '\n';
    }
}
```

若把 `throw;` 写成 `throw e;`，抛出的会是基类 `std::exception` 的切片副本，`main` 里的 `catch (const std::runtime_error&)` 就匹配不到。

### 示例 5：未捕获异常触发 std::terminate

```cpp
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>

void onTerminate() {
    std::cerr << "terminate: 有异常逃出 main\n";
    std::abort();       // 不能返回，也不能再抛异常
}

int main() {
    std::set_terminate(onTerminate);
    throw std::runtime_error("无人捕获");   // 进程终止，仅供阅读
}
```

未捕获异常、`noexcept` 函数内抛异常、栈展开中析构函数抛出的第二个异常，最终都会走到 `std::terminate`；默认实现是 `std::abort`，这也是「程序崩掉」最常见的现场之一。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 按值捕获异常 | 异常对象被切片、多一次拷贝，丢失派生类型 | `catch (const T&)` |
| 基类处理器写在派生类之前 | 后续派生类处理器不可达，逻辑被静默吞掉 | 从最具体到最通用排列 |
| `catch (...)` 吞掉所有异常后继续执行 | 掩盖 bug，状态可能已损坏 | 兜底处理器记录后重新抛出 |
| 抛指针或抛局部对象的引用 | 归属不清、悬空；异常对象本应由运行时管理 | 直接抛值（异常对象） |
| `throw e;` 代替 `throw;` | 拷贝并切片，破坏动态类型 | 用 `throw;` 重抛 |
| 在析构函数中抛异常 | 栈展开中再抛 → `std::terminate` | 析构函数保持 `noexcept`，内部 `try/catch` 记录 |
| 用异常做正常控制流 | 抛出路径要分配、展开栈，比返回慢几个数量级 | 预期失败用返回值、`optional`、`expected` |
| 异常跨过 `noexcept` 边界 | 直接 `std::terminate`，现场难查 | 核对接口的异常规范，在边界处转换或捕获 |
| `-fno-exceptions` 下混用会抛异常的 STL/三方库 | 编译或链接配置不一致，行为不可预期 | 全工程统一编译选项，封装边界 |

## 六、与其他主题的关系

- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——继承、虚函数、RAII 思想是理解异常层次与栈展开的前提。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——栈展开时的资源释放、异常路径下的 `new`/`delete` 与智能指针。
- **延伸**：[异常安全](../异常安全/README.md)——栈展开只保证已构造对象析构，离「操作失败后状态仍可控」还差三个保证级别。
- **延伸**：[noexcept](../noexcept/README.md)——异常规范与函数类型、移动构造、`std::terminate` 的关系。
- **延伸**：[错误码、optional、expected 等错误处理方式](../错误码、optional、expected%20等错误处理方式/README.md)——不是所有错误都该用异常。
- **延伸**：[断言与日志](../断言与日志/README.md)——不可恢复的程序错误与可观测信息的处理方式。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——`std::exception_ptr` 跨线程传递异常、线程函数中异常逃逸导致终止。

## 七、自测与面试追问

1. `throw` 一个局部对象后，异常对象和原来的局部对象是什么关系？各在什么时机析构？
2. 栈展开具体做了什么？为什么说它是 RAII 的基础？构造函数未完成的对象会析构吗？
3. `catch (const T&)`、`catch (T&)`、`catch (T)` 三者有什么区别？为什么推荐按引用捕获？
4. 捕获匹配支持哪些转换？会不会发生 `int` 到 `long` 的隐式转换？用户定义转换呢？
5. `throw;` 和 `throw e;` 在动态类型与对象副本上有什么区别？
6. 哪些情况会调用 `std::terminate`？`set_terminate` 的处理器有哪些限制？
7. 「零成本异常」是什么意思？抛出异常的代价主要花在哪里？
8. 在启用 `-fno-exceptions` 的工程里，STL 和第三方库可能带来哪些问题？如何设计边界？
