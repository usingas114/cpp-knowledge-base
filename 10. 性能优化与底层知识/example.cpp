// =============================================================================
// 第 10 章 性能优化与底层知识 —— 配套示例合集 example.cpp
//
// 对应文档：时间、空间复杂度；缓存友好、数据布局；拷贝开销与移动优化；
// 内联、编译优化；对象模型、虚函数表；内存分配器；性能测试与剖析。
// 说明：复杂度用比较次数计数（与机器无关）；计时给出相对结论并标注机器相关。
// 构建（MSVC）：cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
// 构建（GCC） ：g++ -std=c++17 -Wall -Wextra -O2 example.cpp -o example
// 运行：example（全部）｜example --list（列表）｜example <名称>（单个）
// =============================================================================
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
namespace {
void section(const char* title) { std::cout << "\n==== " << title << " ====\n"; }
// 演示 1：复杂度对比（用比较次数计数，结果与机器无关）
//   对应「时间、空间复杂度」：n 增大 4 倍，O(n^2) 的比较次数约增 16 倍。
std::size_t insertion_sort_comparisons(std::vector<int> data) {
    std::size_t comparisons = 0;
    for (std::size_t i = 1; i < data.size(); ++i) {
        const int key = data[i];
        std::size_t j = i;
        while (j > 0) {
            ++comparisons;
            if (data[j - 1] <= key) break;
            data[j] = data[j - 1];
            --j;
        }
        data[j] = key;
    }
    return comparisons;
}
std::size_t merge_sort_comparisons(std::vector<int>& data, std::vector<int>& buffer,
                                   std::size_t lo, std::size_t hi) {
    if (hi - lo <= 1) return 0;
    const std::size_t mid = lo + (hi - lo) / 2;
    std::size_t comparisons = merge_sort_comparisons(data, buffer, lo, mid) +
                              merge_sort_comparisons(data, buffer, mid, hi);
    std::size_t i = lo, j = mid, k = lo;
    while (i < mid && j < hi) {
        ++comparisons;
        if (data[i] <= data[j]) buffer[k++] = data[i++];
        else buffer[k++] = data[j++];
    }
    while (i < mid) buffer[k++] = data[i++];
    while (j < hi) buffer[k++] = data[j++];
    const auto off = static_cast<std::ptrdiff_t>(lo);
    const auto len = static_cast<std::ptrdiff_t>(hi - lo);
    std::copy(buffer.begin() + off, buffer.begin() + off + len, data.begin() + off);
    return comparisons;
}
int demo_complexity() {
    section("1. 复杂度：O(n^2) 与 O(n log n) 的比较次数实测");
    std::cout << "  n        插入排序   归并排序   比值\n";
    for (std::size_t n : {64u, 256u, 1024u}) {
        std::vector<int> data(n);
        for (std::size_t i = 0; i < n; ++i) data[i] = static_cast<int>(n - i);
        const std::size_t insertion = insertion_sort_comparisons(data);
        std::vector<int> buffer(n);
        const std::size_t merge = merge_sort_comparisons(data, buffer, 0, n);
        std::cout << "  " << std::setw(5) << n << std::setw(12) << insertion
                  << std::setw(10) << merge << std::setw(8) << std::fixed
                  << std::setprecision(1)
                  << (static_cast<double>(insertion) / static_cast<double>(merge))
                  << (std::is_sorted(data.begin(), data.end()) ? "   正确" : "   错误")
                  << "\n";
    }
    return 0;
}
// 演示 2：AoS 与 SoA 数据布局的顺序访问计时（数值与机器相关）
//   对应「缓存友好、数据布局」：只累加 x 时 SoA 每元素只碰 4 字节，AoS 跨越 16 字节。
struct ParticleAoS { float x; float y; float z; float w; };
double best_aos_ms(const std::vector<ParticleAoS>& particles, int repeats) {
    double best = 1e100;
    for (int r = 0; r < repeats; ++r) {
        const auto start = std::chrono::steady_clock::now();
        double sum = 0.0;
        for (const ParticleAoS& p : particles) sum += static_cast<double>(p.x);
        const auto stop = std::chrono::steady_clock::now();
        if (sum == -1.0) std::cout << "";   // 使用 sum，避免循环被优化掉
        best = std::min(best, std::chrono::duration<double, std::milli>(
                                  stop - start).count());
    }
    return best;
}
double best_soa_ms(const std::vector<float>& xs, int repeats) {
    double best = 1e100;
    for (int r = 0; r < repeats; ++r) {
        const auto start = std::chrono::steady_clock::now();
        double sum = 0.0;
        for (float x : xs) sum += static_cast<double>(x);
        const auto stop = std::chrono::steady_clock::now();
        if (sum == -1.0) std::cout << "";
        best = std::min(best, std::chrono::duration<double, std::milli>(
                                  stop - start).count());
    }
    return best;
}
int demo_layout() {
    section("2. 数据布局：AoS vs SoA 顺序访问（数值与机器相关）");
    constexpr std::size_t count = 200000;
    std::vector<ParticleAoS> aos(count);
    std::vector<float> xs(count);
    for (std::size_t i = 0; i < count; ++i) {
        const float value = static_cast<float>(i % 1000u) / 10.0f;
        aos[i].x = value; aos[i].y = value; aos[i].z = value; aos[i].w = value;
        xs[i] = value;
    }
    const double aos_ms = best_aos_ms(aos, 7);
    const double soa_ms = best_soa_ms(xs, 7);
    std::cout << "  元素 " << count << " 个，sizeof(ParticleAoS) = " << sizeof(ParticleAoS)
              << " 字节；AoS 只累加 x：最佳 " << std::fixed << std::setprecision(3)
              << aos_ms << " ms；SoA 最佳 " << soa_ms << " ms\n"
              << "  相对结论：" << (soa_ms < aos_ms ? "本次 SoA 更快" : "本次 AoS 更快")
              << "（SoA/AoS 耗时比 = " << (soa_ms / aos_ms) << "）；数值与机器相关\n";
    return 0;
}
// 演示 3：拷贝与移动——计数器观察每一次构造/拷贝/移动
//   对应「拷贝开销与移动优化」：std::move 只是把左值转成右值引用，真正的转移
//   发生在移动构造/移动赋值；C++17 起返回临时对象的拷贝会被直接省略。
struct Tracked {
    static long long constructions, copies, moves, destructions;
    int value = 0;
    Tracked() { ++constructions; }
    explicit Tracked(int v) : value(v) { ++constructions; }
    Tracked(const Tracked& o) : value(o.value) { ++copies; ++constructions; }
    Tracked(Tracked&& o) noexcept : value(o.value) {
        o.value = -1;
        ++moves;
        ++constructions;
    }
    Tracked& operator=(const Tracked& o) { value = o.value; ++copies; return *this; }
    Tracked& operator=(Tracked&& o) noexcept {
        value = o.value;
        o.value = -1;
        ++moves;
        return *this;
    }
    ~Tracked() { ++destructions; }
};
long long Tracked::constructions = 0;
long long Tracked::copies = 0;
long long Tracked::moves = 0;
long long Tracked::destructions = 0;
void take_by_value(Tracked item) { (void)item; }
void take_by_const_ref(const Tracked& item) { (void)item; }
void take_by_rvalue_ref(Tracked&& item) { (void)item; }
int demo_copy_move() {
    section("3. 拷贝与移动：用计数器观察每一次构造/拷贝/移动");
    Tracked source(7);
    std::cout << "  构造 source：构造 " << Tracked::constructions << "，拷贝 "
              << Tracked::copies << "，移动 " << Tracked::moves << "\n";
    take_by_value(source);
    std::cout << "  按值传参：拷贝 +1 -> " << Tracked::copies << "\n";
    take_by_const_ref(source);
    std::cout << "  按 const 引用传参：拷贝不变 -> " << Tracked::copies << "\n";
    take_by_rvalue_ref(Tracked(9));
    std::cout << "  按右值引用传参：拷贝不变 -> " << Tracked::copies << "\n";
    Tracked moved = std::move(source);
    std::cout << "  移动构造：移动 " << Tracked::moves
              << "，源对象 value = " << source.value << "\n";
    moved = Tracked(12);
    std::cout << "  移动赋值：移动 " << Tracked::moves << "\n";
    std::string text(100, 'x');
    const char* buffer = text.data();
    std::string stolen = std::move(text);
    std::cout << "  std::string 移动是 O(1) 指针转移："
              << (stolen.data() == buffer ? "是" : "否") << "\n";
    return 0;
}
// 演示 4：内联与编译期计算（constexpr / inline / noexcept）
//   对应「内联、编译优化」：constexpr 编译期求值后就是常量；inline 允许跨 TU
//   定义但不保证内联；noexcept 让容器敢于移动而不拷贝。
constexpr long long fibonacci(int n) {
    return n < 2 ? n : fibonacci(n - 1) + fibonacci(n - 2);
}
static_assert(fibonacci(10) == 55, "constexpr 函数必须在编译期可求值");
inline int inline_add(int a, int b) noexcept { return a + b; }
constexpr std::array<long long, 11> make_fib_table() {
    std::array<long long, 11> table{};
    for (std::size_t i = 0; i < table.size(); ++i) table[i] = fibonacci(static_cast<int>(i));
    return table;
}
constexpr std::array<long long, 11> kFibTable = make_fib_table();
#if __cplusplus >= 202002L
consteval int compile_time_square(int x) { return x * x; }
#endif
int demo_inline_constexpr() {
    section("4. 内联与编译期计算：constexpr、inline、noexcept");
    std::cout << "  编译期生成的 Fibonacci 表：";
    for (std::size_t i = 0; i < kFibTable.size(); ++i) std::cout << kFibTable[i] << " ";
    std::cout << "\n  fibonacci(20) = " << fibonacci(20)
              << "，inline_add(2, 3) = " << inline_add(2, 3) << "\n";
#if __cplusplus >= 202002L
    std::cout << "  consteval compile_time_square(7) = " << compile_time_square(7) << "\n";
#else
    std::cout << "  当前 __cplusplus = " << __cplusplus << "，consteval（C++20）已跳过\n";
#endif
    return 0;
}
// 演示 5：对象模型——sizeof、空基类优化与虚函数表
//   对应「对象模型、虚函数表」：空类至少 1 字节；EBO 让空基类不占空间；
//   含虚函数的类多一个 vptr，虚调用多一次间接跳转。
struct Empty {};
struct DerivedFromEmpty : Empty { int value = 0; };
struct Polymorphic {
    virtual int kind() const { return 1; }
    virtual ~Polymorphic() = default;
};
struct DerivedPolymorphic : Polymorphic {
    int b = 2;
    int kind() const override { return 2; }
};
int demo_object_model() {
    section("5. 对象模型：sizeof、空基类优化与虚函数表");
    std::cout << "  sizeof(Empty) = " << sizeof(Empty) << "（空类至少 1 字节）\n"
              << "  sizeof(DerivedFromEmpty) = " << sizeof(DerivedFromEmpty)
              << "（EBO：空基类不占空间）\n"
              << "  sizeof(Polymorphic) = " << sizeof(Polymorphic)
              << "（多一个 vptr），sizeof(DerivedPolymorphic) = "
              << sizeof(DerivedPolymorphic) << "（数值随平台/ABI 可能不同）\n";
    const DerivedPolymorphic derived;
    const Polymorphic& base = derived;
    std::cout << "  通过基类引用调用虚函数 kind() = " << base.kind()
              << "（运行期查虚表，多一次间接跳转）\n";
    static_assert(std::is_empty_v<Empty>, "Empty 应是空类");
    static_assert(std::is_polymorphic_v<Polymorphic>, "含虚函数的类是多态类型");
    return 0;
}
// 演示 6：简易内存池/竞技场（Arena）分配器
//   对应「内存分配器」：一次申请大块内存，内部指针上推分配，结束时整体复位；
//   对象析构必须由使用者显式调用 —— 竞技场只管理内存，不管理生命周期。
struct TrackedResource {
    static int alive;
    TrackedResource() { ++alive; }
    ~TrackedResource() { --alive; }
};
int TrackedResource::alive = 0;
class Arena {
public:
    Arena(std::byte* buffer, std::size_t capacity)
        : begin_(buffer), current_(buffer), end_(buffer + capacity) {}
    template <class T, class... Args>
    T* create(Args&&... args) {
        static_assert(alignof(T) <= alignof(std::max_align_t),
                      "本示例的竞技场只保证 max_align_t 对齐");
        void* place = current_;
        std::size_t space = static_cast<std::size_t>(end_ - current_);
        void* aligned = std::align(alignof(T), sizeof(T), place, space);
        if (aligned == nullptr) throw std::bad_alloc();
        current_ = static_cast<std::byte*>(aligned) + sizeof(T);
        return new (aligned) T(std::forward<Args>(args)...);
    }
    template <class T>
    static void destroy(T* object) noexcept { object->~T(); }
    void reset() { current_ = begin_; }   // 整块回收：O(1)
    std::size_t used() const { return static_cast<std::size_t>(current_ - begin_); }
private:
    std::byte* begin_;
    std::byte* current_;
    std::byte* end_;
};
int demo_arena() {
    section("6. 简易竞技场分配器：整块申请、指针上推、O(1) 复位");
    alignas(std::max_align_t) std::byte buffer[256];
    Arena arena(buffer, sizeof(buffer));
    int* number = arena.create<int>(42);
    TrackedResource* resource = arena.create<TrackedResource>();
    const std::ptrdiff_t offset_number =
        reinterpret_cast<const std::byte*>(number) - buffer;
    const std::ptrdiff_t offset_resource =
        reinterpret_cast<const std::byte*>(resource) - buffer;
    std::cout << "  256 字节栈缓冲区：int 偏移 " << offset_number
              << "，TrackedResource 偏移 " << offset_resource
              << "，已用 " << arena.used() << " 字节，*number = " << *number
              << "，存活对象数 = " << TrackedResource::alive << "\n";
    Arena::destroy(resource); Arena::destroy(number);
    std::cout << "  显式析构后存活对象数 = " << TrackedResource::alive
              << "（竞技场不会自动调用析构）\n";
    arena.reset();
    double* reused = arena.create<double>(3.5);
    const std::ptrdiff_t offset_reused =
        reinterpret_cast<const std::byte*>(reused) - buffer;
    std::cout << "  reset 后重新分配：偏移回到 " << offset_reused << "，已用 "
              << arena.used() << " 字节\n";
    Arena::destroy(reused);
    return 0;
}
// 演示 7：性能测量方法论——预热、多轮取最小值、防止死代码消除
//   对应「性能测试与剖析」：绝对数值与机器相关，只在同一台机器上做相对比较。
std::size_t sum_all(const std::vector<std::size_t>& data) {
    std::size_t sum = 0;
    for (std::size_t value : data) sum += value;
    return sum;
}
int demo_benchmark() {
    section("7. 性能测量：预热 + 多轮取最小值 + 防止死代码消除");
    std::cout << "  steady_clock 计时精度："
              << std::chrono::steady_clock::period::num << "/"
              << std::chrono::steady_clock::period::den << " 秒\n";
    constexpr std::size_t count = 100000;
    std::vector<std::size_t> data(count);
    for (std::size_t i = 0; i < count; ++i) data[i] = i;
    constexpr int kRuns = 9;
    double sink = static_cast<double>(sum_all(data));   // 预热：进入稳态
    double best = 1e100;
    double total = 0.0;
    for (int run = 0; run < kRuns; ++run) {
        const auto start = std::chrono::steady_clock::now();
        const std::size_t sum = sum_all(data);
        const auto stop = std::chrono::steady_clock::now();
        sink += static_cast<double>(sum);
        const double ms =
            std::chrono::duration<double, std::milli>(stop - start).count();
        total += ms;
        best = std::min(best, ms);
    }
    std::cout << "  " << kRuns << " 次运行：最小值 " << std::fixed
              << std::setprecision(4) << best << " ms，平均值 "
              << (total / static_cast<double>(kRuns)) << " ms\n"
              << "  校验值（防止循环被优化掉）=" << std::fixed
              << std::setprecision(0) << sink
              << "；预热 + 多轮取最小值，数值与机器相关\n";
    return 0;
}
// ===========================================================================
// 示例注册表与命令行入口
// ===========================================================================
struct Demo { const char* name; const char* title; int (*fn)(); };
const Demo kDemos[] = {
    {"complexity", "复杂度对比：O(n^2) vs O(n log n)", &demo_complexity},
    {"layout", "缓存友好：AoS vs SoA 数据布局", &demo_layout},
    {"copy_move", "拷贝与移动：构造/拷贝/移动计数", &demo_copy_move},
    {"inline_constexpr", "内联与编译期计算", &demo_inline_constexpr},
    {"object_model", "对象模型：sizeof/EBO/虚函数表", &demo_object_model},
    {"arena", "简易内存池/竞技场分配器", &demo_arena},
    {"benchmark", "性能测量：预热与多轮取最小值", &demo_benchmark},
};
void print_usage() {
    std::cout << "用法：\n"
              << "  example           运行全部示例\n"
              << "  example --list    列出全部示例\n"
              << "  example <名称>    只运行指定示例\n";
}
void list_demos() {
    std::cout << "共 " << std::size(kDemos) << " 个示例：\n";
    for (const Demo& demo : kDemos) {
        std::cout << "  " << demo.name << "  -  " << demo.title << "\n";
    }
}
const Demo* find_demo(std::string_view name) {
    for (const Demo& demo : kDemos) if (name == demo.name) return &demo;
    return nullptr;
}
int run_demo(const Demo& demo) {
    std::cout << "\n### 运行示例：" << demo.name << " —— " << demo.title << " ###\n";
    try {
        return demo.fn();
    } catch (const std::exception& error) {
        std::cout << "  [异常] 示例抛出 std::exception：" << error.what() << "\n";
        return 1;
    } catch (...) {
        std::cout << "  [异常] 示例抛出未知异常\n";
        return 1;
    }
}
}  // namespace
int main(int argc, char** argv) {
    std::cout << "第 10 章 性能优化与底层知识 —— 示例合集\n"
              << "（无参数运行全部；--list 查看列表；<名称> 只跑单个）\n";
    if (argc > 1) {
        const std::string_view arg = argv[1];
        if (arg == "--list" || arg == "-l") { list_demos(); return 0; }
        if (arg == "--help" || arg == "-h") { print_usage(); return 0; }
        const Demo* demo = find_demo(arg);
        if (demo == nullptr) {
            std::cout << "未知示例：" << arg << "\n";
            print_usage();
            return 2;
        }
        return run_demo(*demo);
    }
    int failed = 0;
    for (const Demo& demo : kDemos) if (run_demo(demo) != 0) ++failed;
    std::cout << "\n全部示例执行完毕：" << std::size(kDemos) << " 个中 " << failed
              << " 个失败\n";
    return failed == 0 ? 0 : 1;
}
