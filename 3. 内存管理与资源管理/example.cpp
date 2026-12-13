// ============================================================================
// 第 3 章 内存管理与资源管理 —— 配套示例合集（example.cpp）
// 对应文档：本章 README.md 与 7 个主题子目录的 README：
//   栈/堆/静态存储区与内存布局、new delete 与 malloc free、内存对齐与对象模型、
//   内存泄漏/悬空指针/循环引用、智能指针、拷贝控制（五法则）、右值引用与移动语义。
// 构建（MSVC）: cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC）:  g++ -std=c++17 -Wall -Wextra example.cpp -o example
// 运行方式：无参数运行全部安全示例；--list 列出全部示例；<名称> 只运行指定示例。
// 仅使用 C++17 标准库；不制造真实内存错误，涉及 UB 的写法只用注释说明。
// ============================================================================

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

void print_header(const char* title)
{
    std::cout << "\n== " << title << " ==\n";
}

// 演示 1：栈、堆、静态存储区、内存布局（主题 1）
struct StorageTag {
    explicit StorageTag(const char* n) : name(n)
    {
        std::cout << "  构造 " << name << '\n';
    }
    ~StorageTag() { std::cout << "  析构 " << name << '\n'; }
    const char* name;
};

int demo_storage()
{
    print_header("演示 1：栈、堆、静态存储区、内存布局");
    // 静态存储区：静态局部变量只初始化一次，活到程序结束，地址整场运行固定。
    static int static_value = 7;
    std::cout << "  静态区对象地址=" << static_cast<const void*>(&static_value)
              << '\n';
    {
        // 栈：随函数栈帧分配，离开作用域按逆序自动析构。
        StorageTag stack_tag{"stack"};
        std::cout << "  栈对象地址=" << static_cast<const void*>(&stack_tag) << '\n';
        // 堆：生命周期与作用域无关，由 new / 智能指针显式管理。
        const auto heap_tag = std::make_unique<StorageTag>("heap");
        std::cout << "  堆对象地址=" << static_cast<const void*>(heap_tag.get())
                  << '\n';
        ++static_value;
    }
    std::cout << "  离开块后静态区 static_value=" << static_value << '\n';
    // 地址具体值可能因 ASLR 每次运行不同，这里只观察存储区分类与量级。
    std::cout << "  sizeof(void*)=" << sizeof(void*)
              << " sizeof(std::size_t)=" << sizeof(std::size_t) << '\n';
    return 0;
}

// 演示 2：new/delete 与 malloc/free 的区别（主题 2）
struct TrackedObject {
    explicit TrackedObject(int id) : id(id)
    {
        std::cout << "  构造 TrackedObject(" << id << ")\n";
    }
    ~TrackedObject() { std::cout << "  析构 TrackedObject(" << id << ")\n"; }
    int id;
};

int demo_new_delete()
{
    print_header("演示 2：new/delete 与 malloc/free 的区别");
    // new = 分配内存 + 调用构造函数；delete = 调用析构函数 + 释放内存。
    TrackedObject* object = new TrackedObject(1);
    delete object;
    object = nullptr;  // 置空，避免悬空指针
    // new[] / delete[] 必须成对；new[] 配 delete、malloc 配 new 都是 UB（不实际执行）。
    int* array = new int[3]{10, 20, 30};
    std::cout << "  new[] 初始化: " << array[0] << ' ' << array[1] << ' '
              << array[2] << '\n';
    delete[] array;
    // malloc/free 只分配裸内存，不调用构造/析构，且必须与 free 配对。
    void* raw = std::malloc(64);
    std::cout << "  malloc 返回非空=" << std::boolalpha << (raw != nullptr)
              << std::noboolalpha << '\n';
    std::free(raw);
    // nothrow new：分配失败返回 nullptr，而不是抛出 std::bad_alloc。
    TrackedObject* safe = new (std::nothrow) TrackedObject(2);
    if (safe != nullptr) delete safe;
    // 现代 C++ 优先用 make_unique：异常安全、自动配对。
    const auto managed = std::make_unique<TrackedObject>(3);
    std::cout << "  make_unique 管理的对象 id=" << managed->id << '\n';
    return 0;
}

// 演示 3：内存对齐、对象模型基础（主题 3）
struct Empty {};
struct Mixed { char c; int i; double d; };
struct alignas(16) Vec4 { float x, y, z, w; };
struct WithVptr { virtual ~WithVptr() = default; };

int demo_alignment_object_model()
{
    print_header("演示 3：内存对齐、对象模型基础");
    // 空类也要有唯一地址，因此 sizeof 至少为 1。
    static_assert(sizeof(Empty) >= 1, "完整对象大小至少为 1");
    std::cout << "  空类 sizeof(Empty)=" << sizeof(Empty) << '\n';
    // 成员按各自对齐要求填充（padding），sizeof 不是成员大小之和。
    std::cout << "  Mixed sizeof=" << sizeof(Mixed) << " alignof=" << alignof(Mixed)
              << " offsetof(i)=" << offsetof(Mixed, i)
              << " offsetof(d)=" << offsetof(Mixed, d) << '\n';
    static_assert(alignof(Vec4) == 16, "alignas(16) 指定 16 字节对齐");
    std::cout << "  alignas(16) Vec4 sizeof=" << sizeof(Vec4)
              << " alignof=" << alignof(Vec4) << '\n';
    // 含虚函数的类带隐藏的 vptr（虚表指针），sizeof 通常 = 成员之和 + 一个指针。
    static_assert(sizeof(WithVptr) >= sizeof(void*), "vptr 至少占一个指针大小");
    std::cout << "  sizeof(void*)=" << sizeof(void*) << " sizeof(WithVptr)="
              << sizeof(WithVptr) << "（vptr 大小示意）\n";
    // vptr 的具体位置与虚表布局由实现定义；不要依赖对象的内存布局做序列化。
    return 0;
}

// 演示 4：内存泄漏、悬空指针、循环引用（主题 4）
struct Counted {
    static int alive;
    Counted() { ++alive; }
    ~Counted() { --alive; }
};
int Counted::alive = 0;

int demo_memory_errors()
{
    print_header("演示 4：内存泄漏、悬空指针、循环引用");
    // 泄漏（memory leak）：new 之后丢失指针且未 delete，对象永远无法释放。
    // 这里用存活计数演示「忘记 delete」的后果，随后补 delete，不制造真实泄漏。
    Counted* forgotten = new Counted;
    std::cout << "  忘记 delete 时存活对象数=" << Counted::alive << '\n';
    delete forgotten;  // 演示后补上释放
    // 悬空指针（dangling pointer）：delete 后仍指向已释放内存，解引用是 UB。
    int* dangling = new int(42);
    delete dangling;
    dangling = nullptr;  // 安全做法：释放后立即置空
    std::cout << "  置空后 (dangling == nullptr)=" << std::boolalpha
              << (dangling == nullptr) << std::noboolalpha << '\n';
    // 更安全：unique_ptr 的 reset 自动释放并置空，离开作用域自动 delete。
    auto owner = std::make_unique<int>(7);
    owner.reset();
    std::cout << "  unique_ptr reset 后为空=" << std::boolalpha
              << (owner == nullptr) << std::noboolalpha << '\n';
    // 循环引用：两个 shared_ptr 互相持有，引用计数永不归零 → 泄漏。
    // 正确做法是其中一端改用 weak_ptr（见下一演示）；检测工具：ASan / Valgrind。
    return 0;
}

// 演示 5：unique_ptr / shared_ptr / weak_ptr（主题 5）
struct Node {
    explicit Node(std::string n) : name(std::move(n)) {}
    ~Node() { std::cout << "  ~Node " << name << '\n'; }
    std::string name;
    std::shared_ptr<Node> next;
    std::weak_ptr<Node> prev;  // weak_ptr 不增加引用计数，用来打破循环
};

int demo_smart_pointers()
{
    print_header("演示 5：unique_ptr / shared_ptr / weak_ptr");
    // unique_ptr：独占所有权，只能移动不能拷贝。
    auto unique_owner = std::make_unique<int>(42);
    std::cout << "  unique_ptr 管理值=" << *unique_owner << '\n';
    std::unique_ptr<int> transferred = std::move(unique_owner);  // 所有权转移
    std::cout << "  转移后原 unique_ptr 为空=" << std::boolalpha
              << (unique_owner == nullptr) << std::noboolalpha << '\n';
    // shared_ptr：共享所有权，引用计数归零才销毁（控制块保存强/弱引用计数）。
    auto shared = std::make_shared<Node>("shared");
    std::cout << "  shared_ptr 初始引用计数=" << shared.use_count() << '\n';
    {
        const auto copy = shared;
        std::cout << "  拷贝后引用计数=" << shared.use_count() << '\n';
    }
    std::cout << "  离开块后引用计数=" << shared.use_count() << '\n';
    // 循环引用 + 打破：A.next 强引用 B，B.prev 弱引用 A，作用域结束后可正常释放。
    auto a = std::make_shared<Node>("A");
    auto b = std::make_shared<Node>("B");
    a->next = b;   // A 强引用 B
    b->prev = a;   // B 弱引用 A：不增加 A 的引用计数
    std::cout << "  引用计数: a=" << a.use_count() << " b=" << b.use_count()
              << '\n';
    const auto locked = b->prev.lock();
    std::cout << "  weak_ptr::lock() 可安全取得对象=" << std::boolalpha
              << (locked != nullptr) << std::noboolalpha
              << "，lock 期间 a 计数=" << locked.use_count() << '\n';
    std::cout << "  若 prev 也用 shared_ptr 会形成循环引用，两个对象都不释放\n";
    return 0;
}

// 演示 6：拷贝控制——五法则与深浅拷贝（主题 6）
class Buffer {
public:
    explicit Buffer(std::size_t n) : size_(n), data_(new int[n]{}) { ++constructed_; }
    Buffer(const Buffer& other)
        : size_(other.size_), data_(size_ != 0 ? new int[size_] : nullptr)
    {
        ++copied_;
        if (size_ != 0) std::copy(other.data_, other.data_ + size_, data_);  // 深拷贝
    }
    Buffer(Buffer&& other) noexcept : size_(other.size_), data_(other.data_)
    {
        ++moved_;
        other.size_ = 0;
        other.data_ = nullptr;  // 被移动对象仍可析构
    }
    Buffer& operator=(const Buffer& other)  // copy-and-swap：强异常安全
    {
        if (this != &other) {
            Buffer tmp(other);
            swap(tmp);
        }
        return *this;
    }
    Buffer& operator=(Buffer&& other) noexcept
    {
        if (this != &other) {
            delete[] data_;
            data_ = other.data_;
            size_ = other.size_;
            other.data_ = nullptr;
            other.size_ = 0;
            ++moved_;
        }
        return *this;
    }
    ~Buffer()
    {
        delete[] data_;
        ++destroyed_;
    }
    void swap(Buffer& other) noexcept
    {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
    }
    std::size_t size() const { return size_; }
    static void print_stats()
    {
        std::cout << "  统计: 构造=" << constructed_ << " 拷贝=" << copied_
                  << " 移动=" << moved_ << " 析构=" << destroyed_ << '\n';
    }
private:
    std::size_t size_ = 0;
    int* data_ = nullptr;
    static int constructed_;
    static int copied_;
    static int moved_;
    static int destroyed_;
};
int Buffer::constructed_ = 0;
int Buffer::copied_ = 0;
int Buffer::moved_ = 0;
int Buffer::destroyed_ = 0;

int demo_copy_control()
{
    print_header("演示 6：拷贝控制——五法则与深浅拷贝");
    Buffer a{4};
    Buffer b = a;  // 拷贝构造：深拷贝，两块独立内存
    Buffer c{1};
    c = b;         // 拷贝赋值：copy-and-swap
    {
        std::vector<Buffer> buffers;
        buffers.reserve(2);               // 预留容量，避免扩容带来的额外移动
        buffers.push_back(Buffer{2});     // 临时对象 → 移动构造
        buffers.push_back(std::move(a));  // 显式转移所有权 → 移动构造
        std::cout << "  容器内元素个数=" << buffers.size() << '\n';
    }
    Buffer::print_stats();
    // 若只复制指针（浅拷贝），两个对象析构时会重复 delete → 双重释放（UB）。
    return 0;
}

// 演示 7：右值引用、移动语义、完美转发（主题 7）
void take(const std::string& value)
{
    std::cout << "  左值重载: " << value << '\n';
}
void take(std::string&& value)
{
    std::cout << "  右值重载: " << value << '\n';
}

template <typename T>
void forward_value(T&& value)
{
    take(std::forward<T>(value));  // 完美转发：保持实参的值类别
}

int demo_move_forward()
{
    print_header("演示 7：右值引用、移动语义、完美转发");
    std::string lvalue = "lvalue";
    forward_value(lvalue);                 // T 推导为 string&，转发后是左值
    forward_value(std::string{"rvalue"});  // T 推导为 string，转发后是右值
    forward_value(std::move(lvalue));      // std::move = static_cast<string&&>
    // std::move 本身不移动任何东西，只把表达式变成右值；
    // 被移动对象处于「有效但未指定」状态，不应再依赖其内容。
    std::string source = "payload";
    std::string target = std::move(source);  // 窃取缓冲区，通常不发生拷贝
    std::cout << "  移动后 target=" << target
              << "（source 状态未指定，不再依赖）\n";
    return 0;
}

// 演示注册表：支持 --list / 全部运行 / 单个运行
struct Demo { const char* name; const char* title; int (*fn)(); };

const Demo kDemos[] = {
    {"storage", "栈、堆、静态存储区、内存布局", demo_storage},
    {"new_delete", "new/delete 与 malloc/free 的区别", demo_new_delete},
    {"alignment_model", "内存对齐与对象模型基础", demo_alignment_object_model},
    {"memory_errors", "内存泄漏、悬空指针、循环引用", demo_memory_errors},
    {"smart_pointers", "unique_ptr / shared_ptr / weak_ptr", demo_smart_pointers},
    {"copy_control", "拷贝控制——五法则与深浅拷贝", demo_copy_control},
    {"move_forward", "右值引用、移动语义、完美转发", demo_move_forward},
};

constexpr std::size_t kDemoCount = sizeof(kDemos) / sizeof(kDemos[0]);

void list_demos()
{
    std::cout << "第 3 章配套示例（共 " << kDemoCount << " 个）：\n";
    for (const Demo& demo : kDemos)
        std::cout << "  " << std::left << std::setw(20) << demo.name << demo.title << '\n';
}

const Demo* find_demo(std::string_view name)
{
    for (const Demo& demo : kDemos) {
        if (name == demo.name) return &demo;
    }
    return nullptr;
}

int run_demo(const Demo& demo)
{
    try {
        return demo.fn() == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "示例 \"" << demo.name << "\" 抛出异常: " << e.what() << '\n';
        return 1;
    }
}

}  // namespace

int main(int argc, char* argv[])
{
    if (argc > 2) {
        std::cerr << "用法: " << argv[0] << " [--list | 示例名称]\n";
        return 2;
    }
    if (argc == 2) {
        const std::string_view arg{argv[1]};
        if (arg == "--list") { list_demos(); return 0; }
        const Demo* demo = find_demo(arg);
        if (demo == nullptr) {
            std::cerr << "未找到示例或选项: " << arg << '\n';
            list_demos();
            return 2;
        }
        return run_demo(*demo);
    }
    std::cout << "第 3 章 内存管理与资源管理 —— 配套示例合集\n";
    int failures = 0;
    for (const Demo& demo : kDemos) failures += run_demo(demo);
    std::cout << "\n== 运行结束：共 " << kDemoCount << " 个示例，失败 " << failures
              << " 个 ==\n";
    return failures == 0 ? 0 : 1;
}
