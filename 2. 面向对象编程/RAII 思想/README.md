> 所属章节：[2. 面向对象编程](../README.md)｜[返回知识库总目录](../../README.md)

# RAII 思想

## 一、定位与解决的问题

RAII（Resource Acquisition Is Initialization，资源获取即初始化）是 C++ 最核心的工程思想之一：**把资源的所有权绑定到对象的生命周期上**——对象构造成功就持有资源，对象析构就自动释放资源。它解决的是「成对操作」问题：`new`/`delete`、`fopen`/`fclose`、`lock`/`unlock`、`acquire`/`release` 必须精确配对，而人工配对在提前 `return`、异常抛出、多分支跳转时极容易漏掉。

RAII 的威力来自一个语言保证：**局部对象离开作用域时一定会析构，包括异常栈展开（stack unwinding）路径**。因此只要资源被 RAII 对象持有，任何退出路径都会释放资源，不需要写 `goto cleanup`，也不需要每处 `catch` 里补一行清理代码。C++ 的智能指针、`std::lock_guard`、`std::vector`、`std::string` 都是 RAII 的标准实现。

用好 RAII 要抓住三个前提：**构造成功即资源可用**（失败就抛异常，不留下「半初始化」对象）、**析构必须释放且不得抛异常**（否则栈展开时可能 `std::terminate`）、**所有权必须清晰**（独占就禁拷贝、允许移动；共享就用引用计数）。这些前提合起来，就是「异常安全」的工程基础。

> 本篇讲思想与手段（文件、锁、动态内存、句柄）。智能指针的实现细节、移动语义与拷贝控制留给第 3 章，这里只把它们当作 RAII 的代表使用。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| RAII | 资源获取即初始化：构造获取、析构释放 | 析构由语言保证执行，包括异常路径 |
| 资源（resource） | 需要成对获取/释放的东西：内存、文件、锁、socket、句柄 | 所有成对资源都适合封装成 RAII 类型 |
| 所有权（ownership） | 谁负责最终释放资源 | 由 RAII 对象持有；优先单一所有权 |
| 构造成功 = 资源可用 | 构造完成即进入有效状态 | 获取失败就抛异常，不留下半成品对象 |
| 析构释放 | 析构函数无条件释放资源 | 析构函数默认 `noexcept`，失败只能记录不能抛 |
| 栈展开（stack unwinding） | 异常传播时，已构造的局部对象依次析构 | RAII 在异常路径上依然生效 |
| 异常安全保证 | 不抛（nothrow）、基本（basic）、强（strong）三种级别 | 强保证常通过 copy-and-swap 实现 |
| copy-and-swap | 先构造副本、再交换、旧资源随副本析构 | 同时获得自赋值安全与强异常保证 |
| 零法则（Rule of Zero） | 资源交给成员 RAII 类型，特殊成员函数全部用默认 | 现代 C++ 的首选做法 |
| 移动与所有权转移 | 移动构造/赋值转移资源，源对象置空 | 移动操作标 `noexcept`，源对象仍可析构 |
| 智能指针 | `unique_ptr`/`shared_ptr`/`weak_ptr` 是标准 RAII 类型 | 本篇只讲角色；实现细节见第 3 章 |
| 锁守卫 | `lock_guard`/`unique_lock` 构造加锁、析构解锁 | 避免手动 `lock`/`unlock` 的遗漏与死锁 |
| 作用域退出守卫 | 第三方/自研的 `scope_exit`、`gsl::finally` 等 | 适合「函数退出时执行一次」的清理动作 |
| 句柄封装 | 把 `int fd`、`HANDLE`、socket 包装成 RAII 类型 | 禁拷贝、可移动，析构时关闭 |
| 两段式初始化反例 | `open()`/`close()` 手动配对 | 改为构造函数获取、析构释放 |

## 三、语法速查

```cpp
// 1. 手写 RAII：文件句柄 —— 构造获取、析构释放、禁拷贝、可移动
class File {
public:
    explicit File(const char* path) : fp_(std::fopen(path, "rb")) {
        if (!fp_) throw std::runtime_error("open failed");   // 失败即抛
    }
    ~File() { if (fp_) std::fclose(fp_); }                    // 无条件释放，不抛
    File(const File&) = delete;                               // 单一所有权
    File& operator=(const File&) = delete;
    File(File&& o) noexcept : fp_(o.fp_) { o.fp_ = nullptr; } // 移动转移所有权
    std::FILE* get() const { return fp_; }
private:
    std::FILE* fp_ = nullptr;
};

// 2. 锁守卫：构造加锁、析构解锁；异常路径同样解锁
{
    std::lock_guard<std::mutex> lock(mtx);
    // 临界区：任何退出路径（return / throw）都会解锁
}

// 3. 标准库中的 RAII 代表
std::unique_ptr<T> p = std::make_unique<T>();   // 独占所有权
std::shared_ptr<T> q = std::make_shared<T>();   // 共享所有权（引用计数）
std::lock_guard<std::mutex> guard(mtx);         // 互斥量
std::vector<int> v;                             // 动态数组内存

// 4. 指南针式规则（C++ Core Guidelines 风格）
//   - 不直接写 new/delete，用容器与智能指针
//   - 不手写成对的 open/close、lock/unlock
//   - 构造函数里获取资源，失败就抛
//   - 析构函数只释放、不抛异常
//   - 拥有资源就禁拷贝或实现移动
```

## 四、代码示例

### 示例 1：文件句柄的 RAII 封装

```cpp
#include <cstdio>
#include <iostream>
#include <stdexcept>

class File {
public:
    explicit File(const char* path) : fp_(std::fopen(path, "rb")) {
        if (!fp_) throw std::runtime_error("open failed");
    }
    ~File() { if (fp_) std::fclose(fp_); }          // 任何退出路径都会执行
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    File(File&& o) noexcept : fp_(o.fp_) { o.fp_ = nullptr; }
    std::FILE* get() const { return fp_; }
private:
    std::FILE* fp_ = nullptr;
};

void readFirst(const char* path) {
    File f(path);                                   // 构造成功 = 持有句柄
    char buf[8]{};
    std::fread(buf, 1, sizeof(buf) - 1, f.get());
    throw std::runtime_error("simulated failure");  // 即使抛出，f 也会析构并关闭文件
}

int main() {
    try {
        readFirst("data.txt");
    } catch (const std::exception& e) {
        std::cout << e.what() << '\n';              // 文件已关闭，没有句柄泄漏
    }
}
```

### 示例 2：构造失败时发生什么

```cpp
#include <iostream>
#include <stdexcept>

struct Member {
    Member()  { std::cout << "Member ctor\n"; }
    ~Member() { std::cout << "Member dtor\n"; }
};

class Owner {
public:
    Owner() : m_() {
        std::cout << "Owner ctor body\n";
        throw std::runtime_error("fail");          // 构造失败
    }
    ~Owner() { std::cout << "Owner dtor\n"; }      // 不会执行！
private:
    Member m_;                                     // 已构造成员会被正常析构
};

int main() {
    try { Owner o; } catch (...) { std::cout << "caught\n"; }
}
```

**输出顺序**：`Member ctor` → `Owner ctor body` → `Member dtor` → `caught`。规则：构造失败时，**已完成构造的基类与成员会析构**，但当前类自己的析构函数不执行。所以构造函数体里用裸指针获取的资源必须立刻交给 RAII 成员，否则泄漏。

### 示例 3：copy-and-swap 与移动

```cpp
#include <cstring>
#include <iostream>
#include <utility>

class Buffer {
public:
    explicit Buffer(std::size_t n) : data_(new char[n]), size_(n) {}
    ~Buffer() { delete[] data_; }

    Buffer(const Buffer& o) : data_(new char[o.size_]), size_(o.size_) {
        std::memcpy(data_, o.data_, size_);
    }
    Buffer(Buffer&& o) noexcept
        : data_(std::exchange(o.data_, nullptr)), size_(std::exchange(o.size_, 0)) {}

    void swap(Buffer& o) noexcept {
        std::swap(data_, o.data_);
        std::swap(size_, o.size_);
    }
    Buffer& operator=(Buffer o) {                  // 按值：拷贝/移动已由参数完成
        swap(o);                                   // 交换后旧资源随 o 析构
        return *this;
    }

private:
    char* data_ = nullptr;
    std::size_t size_ = 0;
};

int main() {
    Buffer a(4), b(8);
    b = a;                                         // 拷贝赋值：强异常安全
    b = Buffer(16);                                // 移动赋值
    std::cout << "ok\n";
}
```

**为什么赋值比「先 `delete` 再 `new`」好**：如果 `new` 抛异常，旧的 `data_` 已经被释放，对象处于损坏状态；copy-and-swap 在参数构造阶段完成分配，失败时原对象毫无变化。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 析构函数抛出异常 | 栈展开中再次抛异常会 `std::terminate` | 析构默认 `noexcept`；释放失败只记录日志，不向外抛 |
| 手工 `delete`/`close`，异常路径漏写 | 提前 `return` 或 `throw` 跳过了清理代码 | 把资源交给 RAII 对象，清理由析构完成 |
| 构造函数先获取资源、再抛异常 | 对象未构造完成，析构不会执行，裸资源泄漏 | 把资源放进成员 RAII 类型，或临时用 `unique_ptr` 持有 |
| 拥有资源的类仍可拷贝（裸指针） | 两个对象析构同一资源，双重释放 | 删除拷贝、实现深拷贝，或改为移动语义 |
| 移动后源对象未置空 | 源对象析构时再次释放已被转移的资源 | 用 `std::exchange` 把源指针置 `nullptr` |
| 手动 `lock`/`unlock` 或分多个函数加解锁 | 异常或提前返回导致死锁 | `lock_guard`/`unique_lock` 管理锁的生命周期 |
| 成员声明顺序与依赖顺序相反 | 析构逆序执行，使用者先于被依赖者销毁 | 按依赖关系声明成员：被依赖者先声明（后析构） |
| 认为 RAII 只用于内存 | 文件、锁、socket、句柄同样需要配对管理 | 所有「获取/释放」成对资源都封装成 RAII 类型 |
| 任何场景都用 `shared_ptr` | 循环引用泄漏、原子计数开销 | 默认 `unique_ptr`；确需共享再用 `shared_ptr` + `weak_ptr` |

## 六、与其他主题的关系

- **前置**：[构造函数、析构函数、拷贝构造、赋值运算符](../构造函数、析构函数、拷贝构造、赋值运算符/README.md)——构造获取、析构释放、三/五法则就是 RAII 的语言基础。
- **前置**：[类与对象、成员变量或成员函数](../类与对象、成员变量或成员函数/README.md)——对象生命周期与成员声明顺序。
- **前置**：[封装、继承、多态](../封装、继承、多态/README.md)——把资源封装成类型，用接口隐藏释放细节。
- **延伸**：[虚函数、纯虚函数、抽象类、虚析构](../虚函数、纯虚函数、抽象类、虚析构/README.md)——多态对象的所有权交给 RAII 类型时，虚析构保证正确释放。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../../3.%20内存管理与资源管理/智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——标准库 RAII 的实现细节与选择标准。
- **延伸**：[拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值](../../3.%20内存管理与资源管理/拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值/README.md)——所有权语义与特殊成员函数的完整规则。
- **延伸**：[右值引用、移动语义、完美转发](../../3.%20内存管理与资源管理/右值引用、移动语义、完美转发/README.md)——所有权转移的实现机制。

## 七、自测与面试追问

1. RAII 的两半分别是什么？为什么它能在异常路径上保证资源释放？
2. 为什么析构函数不应该抛异常？如果释放资源本身可能失败，应该怎么处理？
3. 构造函数抛出异常时，哪些对象会被析构？构造函数体里用 `new` 获取的资源会怎样？
4. 不抛（nothrow）、基本（basic）、强（strong）三种异常安全保证分别是什么？copy-and-swap 属于哪一种？
5. 为什么 RAII 类型通常要禁止拷贝或实现移动？移动后源对象必须处于什么状态？
6. 手动 `open`/`close`、`lock`/`unlock` 相比 RAII，容易在哪些路径上出错？各举一例。
7. 智能指针、`lock_guard`、`std::vector` 分别 RAII 了什么资源？它们的所有权语义有何不同？
8. 如何用「零法则 + 指南式规则」把 RAII 落到日常代码里？列出你会在 code review 中检查的 3 条。
