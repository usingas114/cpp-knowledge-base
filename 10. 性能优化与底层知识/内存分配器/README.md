> 所属章节：[10. 性能优化与底层知识](../README.md)｜[返回知识库总目录](../../README.md)

# 内存分配器

## 一、定位与解决的问题

`new` 与 `malloc` 不是免费的：每次分配都要维护元数据、在空闲结构里找块、可能加锁，块不够时还要通过 `brk`/`mmap` 向操作系统要内存。单次开销看起来只有几十纳秒，但热路径上每秒百万次小块分配就会成为主要成本，更麻烦的是**分配器返回的地址越来越分散**，进而破坏缓存局部性。性能上真正该盯住的是「分配次数与生命周期模式」，而不只是「分配了多少字节」。

通用分配器（glibc 的 ptmalloc、Facebook 的 jemalloc、Google 的 tcmalloc）已经为此做了大量工程：按尺寸分级（size class）、每线程缓存（thread cache）、独立竞技场（arena）来降低锁竞争与碎片。但它们必须为任意使用模式服务，无法利用「这批对象的生命周期完全相同」这类信息。于是内存池（memory pool）、竞技场（arena）、对象池（object pool）、自定义 allocator 与 C++17 的 `std::pmr` 有了用武之地：**用分配策略换取更低的单次成本与更好的局部性**。

标准库容器的每次扩容、每个链表节点、每个哈希桶节点都通过 allocator 向系统申请内存，这是 C++ 程序里最常见的分配来源。优化手段因此很具体：`reserve` 消除扩容、用连续结构替代节点结构、批量生命周期用 arena 统一释放、固定类型高频对象用对象池复用。定位分配热点时，可以从重载 `operator new` 计数开始，再上 heap profiler（heaptrack、Valgrind massif、jemalloc 的 profiling）看调用栈与大小分布。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `malloc`/`new` 的成本 | 元数据维护、空闲块查找、可能的加锁、系统调用 | 小块频繁分配是热点；对齐与元数据还有额外开销 |
| 内部 / 外部碎片 | 分配器向上取整浪费的空间 / 空闲块分散无法利用 | 长期运行的服务尤其怕外部碎片 |
| size class | 按固定尺寸档位管理内存块 | 降低查找成本，但产生内部碎片 |
| 线程缓存 / arena | 每个线程独立缓存或独立堆，减少锁竞争 | 多线程分配热点优先考虑 |
| ptmalloc | glibc 默认分配器，arena + bins 管理 | 常见默认；多线程下 arena 数量与锁仍需关注 |
| jemalloc / tcmalloc | 高性能通用分配器，线程缓存 + size class | 可链接替换默认分配器，提升多线程吞吐 |
| 内存池 / arena | 一次申请大块，内部切分，统一释放 | 适合请求/帧级生命周期；不支持单独 `free` |
| 对象池 | 复用固定类型对象，回避分配与构造/析构 | 回收时必须显式析构；注意线程安全 |
| 自定义 allocator | 满足 Allocator 契约，控制容器分配 | 无状态/有状态、相等比较、传播规则 |
| `std::pmr`（C++17） | 多态内存资源，运行时切换分配策略 | `monotonic_buffer_resource`、`unsynchronized_pool_resource` |

## 三、语法速查

```cpp
#include <cstddef>
#include <memory>
#include <memory_resource>   // C++17
#include <new>
#include <vector>

// 1. 替换全局 operator new/delete 做统计（完整实现见示例 1）
void* operator new(std::size_t n);
void operator delete(void* p) noexcept;
//    类内重载 operator new 可为特定类型定制分配

// 2. 自定义 allocator 的最小契约（无状态版本）
template <class T>
struct MyAlloc {
    using value_type = T;
    MyAlloc() = default;
    template <class U> MyAlloc(const MyAlloc<U>&) noexcept {}
    T* allocate(std::size_t n) { return static_cast<T*>(::operator new(n * sizeof(T))); }
    void deallocate(T* p, std::size_t) noexcept { ::operator delete(p); }
    template <class U> bool operator==(const MyAlloc<U>&) const noexcept { return true; }
    template <class U> bool operator!=(const MyAlloc<U>&) const noexcept { return false; }
};

// 3. C++17 pmr：运行时选择分配策略
char buffer[64 * 1024];
std::pmr::monotonic_buffer_resource arena{buffer, sizeof(buffer)};
std::pmr::vector<int> v{&arena};        // 从栈上 buffer 分配
std::pmr::unsynchronized_pool_resource pool;   // 按尺寸类复用块

// 4. 预分配消除扩容分配
std::vector<int> v2;
v2.reserve(1000);

// 5. 一次性生命周期：离开作用域统一释放，无需逐个 free
{
    std::pmr::monotonic_buffer_resource req_arena;
    std::pmr::vector<std::pmr::string> strings{&req_arena};
}
```

## 四、代码示例

### 示例 1：统计分配次数——`list` 与 `vector` 的差异

```cpp
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <new>
#include <vector>

static std::atomic<long long> g_allocs{0};

void* operator new(std::size_t n) {
    ++g_allocs;
    if (void* p = std::malloc(n)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main() {
    constexpr int N = 1000;
    g_allocs = 0;
    { std::list<int> l; for (int i = 0; i < N; ++i) l.push_back(i); }
    std::printf("std::list:            %lld allocations\n", g_allocs.load());

    g_allocs = 0;
    { std::vector<int> v; v.reserve(N); for (int i = 0; i < N; ++i) v.push_back(i); }
    std::printf("std::vector+reserve:  %lld allocations\n", g_allocs.load());
    // 典型输出：list 约 1000 次，vector 1 次
}
```

**要点**：`std::list` 每个节点单独分配，1000 个元素就是 1000 次分配（外加节点指针开销）；`vector` 预留后只需 1 次。**减少分配次数的第一步是换连续结构 + `reserve`**。注意全局替换 `operator new` 会影响整个进程，正式项目应谨慎并覆盖所有重载形式。

### 示例 2：C++17 `pmr` 的 monotonic 与 pool 资源

```cpp
#include <cstdio>
#include <memory_resource>
#include <string>
#include <vector>

int main() {
    alignas(64) char buffer[64 * 1024];                 // 栈上缓冲区
    std::pmr::monotonic_buffer_resource mono{buffer, sizeof(buffer)};

    std::pmr::vector<int> v{&mono};                     // 不和全局 new 打交道
    for (int i = 0; i < 1000; ++i) v.push_back(i);

    std::pmr::string s{&mono};
    s = "pmr string";
    std::printf("size=%zu s=%s\n", v.size(), s.c_str());

    std::pmr::unsynchronized_pool_resource pool;         // 按尺寸类复用空闲块
    std::pmr::vector<std::pmr::string> names{&pool};
    names.emplace_back("alpha");
    names.emplace_back("beta");
    std::printf("names=%zu\n", names.size());
}
```

**要点**：`monotonic_buffer_resource` 只增不减、离开作用域一次性释放，分配是「指针加法」，极适合请求/帧级临时数据；`unsynchronized_pool_resource` 按固定尺寸复用块，适合大量同尺寸小对象（单线程使用；多线程用 `synchronized_pool_resource`）。注意资源对象必须活得比使用它的容器长，否则容器析构时会访问已销毁的资源。

### 示例 3：自定义 allocator——观察容器的分配行为

```cpp
#include <cstddef>
#include <cstdio>
#include <new>
#include <vector>

static long long g_alloc_calls = 0;

template <class T>
struct CountingAlloc {
    using value_type = T;
    CountingAlloc() = default;
    template <class U> CountingAlloc(const CountingAlloc<U>&) noexcept {}
    T* allocate(std::size_t n) {
        ++g_alloc_calls;
        return static_cast<T*>(::operator new(n * sizeof(T)));
    }
    void deallocate(T* p, std::size_t) noexcept { ::operator delete(p); }
    template <class U> bool operator==(const CountingAlloc<U>&) const noexcept { return true; }
    template <class U> bool operator!=(const CountingAlloc<U>&) const noexcept { return false; }
};

int main() {
    std::vector<int, CountingAlloc<int>> v;    // 未预留：反复扩容
    for (int i = 0; i < 1000; ++i) v.push_back(i);
    std::printf("no reserve: %lld allocations\n", g_alloc_calls);

    g_alloc_calls = 0;
    std::vector<int, CountingAlloc<int>> w;
    w.reserve(1000);
    for (int i = 0; i < 1000; ++i) w.push_back(i);
    std::printf("reserve:    %lld allocations\n", g_alloc_calls);
    // 典型输出：无预留约 11 次（2 倍增长），预留后 1 次
}
```

**要点**：allocator 是标准库与内存资源之间的接口，容器所有分配都经它转发。最小契约包括 `value_type`、`allocate`/`deallocate`，以及（C++17 起）跨类型相等比较。无状态 allocator 可以随意复制；有状态 allocator 要处理传播规则（`propagate_on_container_copy_assignment` 等），否则容器移动/交换后可能用错资源释放内存。

### 示例 4：固定容量对象池——复用槽位、避免反复分配

```cpp
#include <cstddef>
#include <cstdio>
#include <new>

struct Widget {
    int value;
    Widget(int v) : value(v) { std::printf("ctor(%d) ", v); }
    ~Widget() { std::printf("dtor(%d) ", value); }
};

int main() {
    constexpr std::size_t N = 4;
    alignas(Widget) static unsigned char storage[N][sizeof(Widget)];
    bool used[N] = {};                       // 简易占用表，真实池用空闲链表

    auto create = [&](int v) -> Widget* {
        for (std::size_t i = 0; i < N; ++i)
            if (!used[i]) { used[i] = true; return new (storage[i]) Widget(v); }
        return nullptr;                      // 池耗尽
    };
    auto destroy = [&](Widget* w) {
        auto* p = reinterpret_cast<unsigned char*>(w);
        std::size_t i = static_cast<std::size_t>(p - storage[0]) / sizeof(Widget);
        w->~Widget();                        // 必须手动析构
        used[i] = false;
    };

    Widget* a = create(1);
    Widget* b = create(2);
    destroy(a);
    Widget* c = create(3);                   // 复用 a 的槽位，不再向系统申请
    destroy(b);
    destroy(c);
    std::printf("\n");
}
```

**要点**：对象池把「分配」变成「取一个空闲槽位」，把「释放」变成「归还槽位 + 显式析构」。它适合数量可控、创建频繁的固定类型；容量耗尽时要定义兜底策略（扩容或返回失败）。真实实现用空闲链表把取/还都做成 O(1)，并考虑对齐（`alignas`）与线程安全。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 每帧/每请求大量小对象直接用 `new` | 通用分配器的固定成本被高频放大 | 用内存池、arena 或对象池按生命周期管理 |
| 认为 `new` 一定会进内核 | 通用分配器多数从缓存取块，只有扩容时进内核 | 关注分配次数与锁竞争，而不只怪系统调用 |
| 内存池不调用对象析构 | placement new 构造的对象不会自动析构 | 回收接口显式调用 `~T()`，再归还槽位 |
| 自定义 allocator 不满足契约 | 缺少 `value_type`/`rebind`/相等比较或状态不一致 | 实现最小 allocator 接口并测试容器拷贝、移动、交换 |
| 多线程共享同一 arena | 分配路径需要加锁，竞争严重 | 每线程一个池，或用线程缓存分配器 |
| `pmr` 资源比容器先销毁 | 容器析构时访问已销毁的资源，UB | 保证 resource 生命周期覆盖所有使用者 |
| 盲目替换全局 `operator new` | 影响全进程，容易破坏对齐、异常与统计假设 | 优先类内重载或 allocator；全局替换必须全量覆盖并测试 |

## 六、与其他主题的关系

- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——`new`/`delete`、RAII 与内存布局是分配器的基础。
- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——容器如何调用 allocator、扩容与节点分配的行为。
- **延伸**：[缓存友好、数据布局](../缓存友好、数据布局/README.md)——池化与连续分配提升局部性，减少 cache miss。
- **延伸**：[拷贝开销与移动优化](../拷贝开销与移动优化/README.md)——每减少一次深拷贝，就减少一次分配。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——线程缓存分配器与锁竞争、伪共享的关系。
- **延伸**：[性能测试与剖析](../性能测试与剖析/README.md)——用分配计数与 heap profiler 定位分配热点。

## 七、自测与面试追问

1. 一次 `malloc`/`new` 的开销由哪些部分组成？什么情况下会进入内核？
2. 内部碎片与外部碎片有什么区别？为什么长时间运行的服务更怕外部碎片？
3. ptmalloc、jemalloc、tcmalloc 的共同思路是什么？各自的侧重点有什么不同？
4. 内存池与 arena 适合什么样的生命周期？为什么它们通常不支持单独的 `free`？
5. 自定义 allocator 至少需要满足哪些接口？有状态 allocator 的传播规则是什么？
6. `std::pmr` 的 `monotonic_buffer_resource` 与 `unsynchronized_pool_resource` 各适合什么场景？
7. `std::list`、`std::deque`、`std::unordered_map` 与 `std::vector` 的分配行为有什么差异？
