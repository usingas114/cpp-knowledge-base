> 所属章节：[3. 内存管理与资源管理](../README.md)｜[返回知识库总目录](../../README.md)

# 内存泄漏、悬空指针、循环引用

## 一、定位与解决的问题

C++ 没有垃圾回收，对象的生死由程序员显式管理。这带来三类最经典、也最容易在面试与线上事故中出现的错误：**内存泄漏**（申请了却没释放）、**悬空指针**（指向的对象已经死亡，指针还活着）、**循环引用**（对象互相持有，永远等不到释放）。它们共同的特点是：**编译期完全合法，运行时静默出错**——泄漏直到内存耗尽才暴露，悬空指针可能读写出错误数据、也可能直接崩溃。

这三类问题不是「粗心」造成的，而是所有权不清晰的必然结果。只要出现「这个指针归谁释放」「这个引用还能不能用」的模糊地带，就会埋下隐患。现代 C++ 给出的系统性答案是 **RAII**（资源获取即初始化）与**所有权语义**：让每一个资源都被一个对象拥有，由对象的析构函数保证释放；用 `unique_ptr` 表达独占，用 `shared_ptr` + `weak_ptr` 表达共享与观察。

本节聚焦**错误模式本身**：它们如何产生、如何被工具检测、如何在代码审查中识别。检测手段分两类：动态工具（ASan、Valgrind、CRT 泄漏检测）能在测试中抓住大部分问题；静态手段（RAII、所有权约定、`-Wall`、clang-tidy）则在写代码时就避免问题。工具是安全网，不是替代品——依赖工具兜底的团队，往往在生产环境才看到代价。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 内存泄漏 memory leak | 动态分配的内存在失去所有指针后仍未释放 | 进程存活期间持续占用；长驻服务中最危险 |
| 悬空指针 dangling pointer | 指针指向的对象已经销毁或内存已释放 | 解引用是未定义行为；`delete` 后置空只修好「一份」指针 |
| 野指针 wild pointer | 从未初始化或已超出作用域的指针 | 未初始化的局部指针尤其常见，应立即初始化为 `nullptr` |
| use-after-free | 使用已释放的内存 | ASan 可精确报告；可能读到旧值而不崩溃，更难排查 |
| 双重释放 double free | 对同一块内存释放两次 | 堆元数据损坏，常在释放点之后才崩溃 |
| 迭代器失效 | 容器修改后原有迭代器 / 引用 / 指针不再有效 | `vector` 扩容、`erase`、`clear` 都可能触发 |
| 循环引用 reference cycle | 两个或多个对象通过 `shared_ptr` 互相持有 | 引用计数永不归零，内存泄漏且析构不执行 |
| 所有权 ownership | 谁负责释放资源的明确约定 | 现代 C++ 用类型系统表达：`unique_ptr` / `shared_ptr` / 值 |
| RAII | 资源生命周期绑定对象生命周期 | 异常路径也能正确释放，是防泄漏的根本手段 |
| ASan | AddressSanitizer，编译器插桩的运行时检测 | `-fsanitize=address`；检测越界、UAF、双重释放、泄漏 |
| Valgrind | Linux 下的动态分析工具 | `--leak-check=full`；无需重新编译，但运行慢 |
| CRT 泄漏检测 | MSVC 运行库的 `_CrtDumpMemoryLeaks` | 仅 Windows / Debug；配合 `_CRTDBG_MAP_ALLOC` 定位文件行号 |

## 三、语法速查

```cpp
// 1. 防泄漏的根本手段：RAII（让析构函数负责释放）
{
    auto p = std::make_unique<int>(42);   // 离开作用域自动 delete
    std::vector<int> v(1000);             // 离开作用域自动释放
}   // 即使中途抛异常也安全

// 2. 悬空指针的预防
int* p = new int(1);
delete p;
p = nullptr;              // 置空只保护这一份指针，其他别名仍悬空
// 更好：根本不要出现裸 owning 指针

// 3. 容器失效后的正确写法
// for (auto it = v.begin(); it != v.end(); )
//     it = (*it % 2 == 0) ? v.erase(it) : it + 1;
// 或 v.erase(std::remove_if(...), v.end());

// 4. 打破循环引用
struct Node {
    std::shared_ptr<Node> next;    // 强引用：拥有
    std::weak_ptr<Node>   prev;    // 弱引用：观察，不增加计数
};

// 5. 检测工具
// GCC / Clang:  g++ -g -fsanitize=address,undefined main.cpp
//               ASAN_OPTIONS=detect_leaks=1 ./a.out
// Linux:        valgrind --leak-check=full --show-leak-kinds=all ./a.out
// MSVC:         #define _CRTDBG_MAP_ALLOC
//               #include <crtdbg.h>
//               _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
//               _CrtDumpMemoryLeaks();   // 程序结束时调用

```

## 四、代码示例

### 示例 1：异常路径上的泄漏与 RAII 修复

```cpp
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

void risky() { throw std::runtime_error("boom"); }

void bad() {
    std::string* s = new std::string("hello");
    risky();            // 抛出异常：delete 永远执行不到
    delete s;
}

void good() {
    auto s = std::make_unique<std::string>("hello");
    risky();            // 异常传播，unique_ptr 析构照常释放
}

int main() {
    try { bad(); }  catch (const std::exception& e) { std::cout << "bad:  " << e.what() << '\n'; }
    try { good(); } catch (const std::exception& e) { std::cout << "good: " << e.what() << '\n'; }
}
```

**结论**：只要有「申请资源」和「释放资源」两个分开的语句，中间就可能插入 `return`、`throw`、`break`、`goto` 而泄漏。把释放写进析构函数（RAII），这些控制流就都不再是问题。

### 示例 2：悬空指针的三种常见来源

```cpp
#include <iostream>
#include <vector>

int main() {
    // 1) delete 后仍通过别名访问
    int* p = new int(42);
    int* alias = p;
    delete p;
    p = nullptr;              // 只修好了 p，alias 仍悬空
    // std::cout << *alias;   // use-after-free，未定义行为

    // 2) 保存了容器元素的指针 / 引用，之后容器扩容
    std::vector<int> v{1, 2, 3};
    const int& ref = v[0];
    v.push_back(4);           // 可能重新分配内存，ref 悬空
    // std::cout << ref;      // 未定义行为

    // 3) 函数返回局部变量地址（见「栈、堆、静态存储区、内存布局」）
    // int* bad();  // 返回栈上数组的指针

    std::cout << "done\n";
}
```

**识别技巧**：看到「保存了指向某对象的指针 / 引用，之后该对象被删除、容器被修改、或所在作用域结束」，就要立刻怀疑悬空。生命周期比指针短的引用一律不能长期保存。

### 示例 3：迭代器失效

```cpp
#include <algorithm>
#include <iostream>
#include <vector>

int main() {
    std::vector<int> v{1, 2, 3, 4, 5, 6};

    // 错误：erase 后 it 失效，++it 是未定义行为
    // for (auto it = v.begin(); it != v.end(); ++it)
    //     if (*it % 2 == 0) v.erase(it);

    // 正确写法一：使用 erase 的返回值
    for (auto it = v.begin(); it != v.end(); ) {
        if (*it % 2 == 0) it = v.erase(it);
        else ++it;
    }

    // 正确写法二：erase-remove 惯用法（一次遍历完成）
    // v.erase(std::remove_if(v.begin(), v.end(),
    //                        [](int x) { return x % 2 == 0; }), v.end());

    for (int x : v) std::cout << x << ' ';
    std::cout << '\n';   // 1 3 5
}
```

**要点**：不同容器失效规则不同——`vector` / `deque` 的 `push_back` 可能使全部迭代器失效；`std::map` / `std::set` 的 `erase` 只使被删元素失效；`std::list` 的 `erase` 只使被删元素失效。写代码时查清规则，不要凭感觉复用旧迭代器。

### 示例 4：循环引用与 weak_ptr 修复

```cpp
#include <iostream>
#include <memory>
#include <string>

struct Person {
    std::string name;
    std::shared_ptr<Person> partner;   // 双向强引用：循环引用
    // std::weak_ptr<Person> partner;  // 修复：一方改为弱引用
    ~Person() { std::cout << "析构 " << name << '\n'; }
};

int main() {
    auto a = std::make_shared<Person>();
    auto b = std::make_shared<Person>();
    a->name = "A";
    b->name = "B";

    a->partner = b;
    b->partner = a;      // 引用计数互相加一，离开作用域后谁都不为 0

    std::cout << "a.use_count = " << a.use_count() << '\n';   // 2
    std::cout << "b.use_count = " << b.use_count() << '\n';   // 2
}   // 没有任何析构输出：循环引用导致泄漏
```

**修复思路**：按**语义**选择方向——「拥有」用 `shared_ptr`，「观察 / 回指」用 `weak_ptr`。父子、双向链表、观察者模式里通常只有一方是强引用。父对象持有子对象的 `shared_ptr`，子对象回指父对象用 `weak_ptr`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 申请与释放之间插入 `throw` / `return` | 释放语句被跳过 | RAII：用 `unique_ptr`、容器、自定义 RAII 包装类 |
| `delete` 后只把一个指针置空 | 其他别名仍然悬空 | 置空是辅助手段；根本方案是明确唯一所有权 |
| 保存容器元素的引用 / 指针后修改容器 | 扩容、`erase`、`clear` 使引用失效 | 保存索引或值；需要稳定地址用 `std::list` / `std::deque` 并说明前提 |
| 循环遍历时 `erase` 后继续 `++it` | 迭代器已失效 | 用 `it = c.erase(it)` 或 erase-remove 惯用法 |
| 双向关系两边都用 `shared_ptr` | 引用计数永不归零 | 一方用 `weak_ptr`；`weak_ptr` 不延长生命周期 |
| 用 `shared_ptr<T>(this)` 返回自身 | 产生第二个独立控制块，最终双重释放 | 继承 `std::enable_shared_from_this<T>`，调用 `shared_from_this()` |
| 只释放内存，不释放其他资源 | 文件句柄、socket、锁未关闭 | 资源统一用 RAII 包装（`shared_ptr` 自定义删除器亦可） |
| 把裸指针放进容器长期保存 | 所有权与生命周期无人负责 | 存 `unique_ptr` / `shared_ptr` / 值类型 |

## 六、与其他主题的关系

- **前置**：[栈、堆、静态存储区、内存布局](../栈、堆、静态存储区、内存布局/README.md)——悬空指针的本质是「指针比对象活得久」。
- **前置**：[new delete、malloc free 的区别](../new%20delete、malloc%20free%20的区别/README.md)——不配对是泄漏与双重释放的起点。
- **延伸**：[智能指针：unique_ptr、shared_ptr、weak_ptr](../智能指针：unique_ptr、shared_ptr、weak_ptr/README.md)——所有权语义与 `weak_ptr` 打破循环引用。
- **延伸**：[拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值](../拷贝控制：拷贝构造、拷贝赋值、移动构造、移动赋值/README.md)——浅拷贝是双重释放的常见根因。
- **延伸**：[RAII 思想](../../2.%20面向对象编程/RAII%20思想/README.md)——防泄漏的通用范式。
- **延伸**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器迭代器失效规则是本节结论的工程延伸。

## 七、自测与面试追问

1. 内存泄漏有哪几种类型？为什么「隐式泄漏」在长驻服务中比一次性泄漏更麻烦？
2. `delete p` 之后立刻 `p = nullptr`，能完全避免 use-after-free 吗？为什么？
3. 哪些操作会让 `std::vector` 的迭代器失效？`std::map` 呢？`std::list` 呢？
4. 循环引用为什么会导致内存泄漏？`weak_ptr` 为什么能打破它？`weak_ptr` 本身如何知道对象是否还活着？
5. `shared_ptr<T>(this)` 与 `enable_shared_from_this` 有什么区别？前者会造成什么后果？
6. ASan、Valgrind、CRT 泄漏检测各自的工作原理与适用平台是什么？为什么 ASan 与 Valgrind 不能同时使用？
7. 一个对象在析构时被另一线程通过回调访问，属于哪类问题？如何用 `weak_ptr` 或同步机制解决？
8. 如果线上服务内存持续上涨，你会如何区分「内存泄漏」与「内存碎片 / 缓存增长」？
