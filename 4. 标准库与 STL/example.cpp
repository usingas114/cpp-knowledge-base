// ==========================================================================
// 第 4 章 标准库与 STL —— 配套示例合集 example.cpp
// 对应文档：本章各主题目录下的 README.md（容器 / 迭代器与容器适配器 / 算法 /
//           lambda 表达式、函数对象 / string、string_view / 流与文件操作 /
//           时间、正则、随机数 / optional、variant、any、tuple、pair /
//           filesystem 文件系统库）
//
// 构建（MSVC）：cl /nologo /std:c++17 /EHsc /utf-8 /W4 example.cpp
// 构建（GCC） ：g++ -std=c++17 -Wall -Wextra -O2 example.cpp -o example
//
// 运行：example.exe            运行全部安全示例
//       example.exe --list     列出全部示例
//       example.exe <名称>     只运行指定示例（名称见 --list）
// 退出码：0 表示全部成功，非 0 表示失败示例数。
// ==========================================================================

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <list>
#include <map>
#include <numeric>
#include <optional>
#include <queue>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <stack>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace {

namespace fs = std::filesystem;

// 1. 容器选型与遍历：vector / list / map / set / unordered_map
//    对应《容器：vector、list、deque、map、set、unordered_map、unordered_set》
int demo_containers() {
    std::cout << "  主题：容器选型与遍历（vector / list / map / set / unordered_map）\n";
    // vector：连续存储，随机访问 O(1)，尾部增删均摊 O(1)；扩容会使迭代器/引用失效
    std::vector<int> vec{3, 1, 4, 1, 5};
    vec.reserve(8);
    for (int n = 0; n < 4; ++n) vec.push_back(n * 10);
    std::cout << "  vector:";
    for (int x : vec) std::cout << ' ' << x;
    std::cout << "（size=" << vec.size() << " capacity=" << vec.capacity() << "，容量由实现决定）\n";
    // list：双向链表，任意位置插入/删除 O(1)，无随机访问；splice 可 O(1) 搬运节点
    std::list<std::string> names{"Ann", "Bob", "Cid"};
    names.push_front("Zoe");
    names.splice(names.end(), names, names.begin());
    std::cout << "  list:";
    for (const auto& name : names) std::cout << ' ' << name;
    std::cout << "（无 operator[]）\n";
    // map：红黑树，key 有序，查找/插入 O(log N)；set：自动去重且有序
    std::map<std::string, int> scores{{"Ann", 90}, {"Bob", 85}, {"Cid", 95}};
    scores["Ann"] += 5;
    std::cout << "  map:";
    for (const auto& [key, score] : scores) std::cout << ' ' << key << '=' << score;
    std::cout << '\n';
    std::set<int> uniq{5, 1, 5, 3, 1};
    std::cout << "  set:";
    for (int x : uniq) std::cout << ' ' << x;
    std::cout << "（count(5)=" << uniq.count(5) << "）\n";
    // unordered_map：哈希表平均 O(1)，不保证顺序，适合高频查找与计数
    std::unordered_map<std::string, int> freq;
    for (const char* word : {"cpp", "stl", "cpp", "map"}) ++freq[word];
    std::cout << "  unordered_map 词频: cpp=" << freq["cpp"] << " stl=" << freq["stl"] << '\n';
    std::cout << "  选型：默认 vector；中间插入 list；有序查找 map/set；计数查找 unordered_map\n";
    return 0;
}

// 2. 迭代器与容器适配器：迭代器类别、插入迭代器、stack/queue/priority_queue
//    对应《迭代器与容器适配器》
int demo_iterators_adapters() {
    std::cout << "  主题：迭代器与容器适配器（stack / queue / priority_queue）\n";
    std::vector<int> v{10, 20, 30, 40, 50};
    // 迭代器是容器与算法解耦的粘合剂：算法只依赖迭代器类别，不依赖容器类型
    std::cout << "  正向遍历:";
    for (auto it = v.begin(); it != v.end(); ++it) std::cout << ' ' << *it;
    std::cout << "\n  反向遍历:";
    for (auto rit = v.rbegin(); rit != v.rend(); ++rit) std::cout << ' ' << *rit;
    std::cout << '\n';
    // 插入迭代器：让算法向目标容器追加元素，无需提前 resize
    std::vector<int> dst;
    std::copy(v.begin(), v.end(), std::back_inserter(dst));
    std::cout << "  back_inserter 拷贝后 dst.size()=" << dst.size() << '\n';
    // 迭代器类别决定算法可用性：vector 随机访问，list 双向（不能用 std::sort）
    static_assert(std::is_same_v<std::iterator_traits<std::vector<int>::iterator>::iterator_category, std::random_access_iterator_tag>);
    std::cout << "  vector 迭代器: random_access；list: bidirectional\n";
    // stack：LIFO 适配器，默认以 deque 为底层容器
    std::stack<int> st;
    for (int x : {1, 2, 3}) st.push(x);
    std::cout << "  stack 出栈:";
    while (!st.empty()) { std::cout << ' ' << st.top(); st.pop(); }
    std::cout << "（后进先出）\n";
    // queue：FIFO 适配器
    std::queue<std::string> q;
    q.push("a"); q.push("b"); q.push("c");
    std::cout << "  queue 出队:";
    while (!q.empty()) { std::cout << ' ' << q.front(); q.pop(); }
    std::cout << "（先进先出）\n";
    // priority_queue：默认大顶堆，出队为降序
    std::priority_queue<int> pq;
    for (int x : {3, 1, 4, 1, 5, 9, 2, 6}) pq.push(x);
    std::cout << "  priority_queue 出队:";
    while (!pq.empty()) { std::cout << ' ' << pq.top(); pq.pop(); }
    std::cout << "（默认大顶堆）\n";
    return 0;
}

// 3. 算法：sort / find_if / transform / remove-erase / lower_bound / accumulate
//    对应《算法：排序、查找、遍历、变换》
int demo_algorithms() {
    std::cout << "  主题：算法（sort / find_if / transform / remove-erase / lower_bound）\n";
    std::vector<int> v{5, 2, 8, 1, 9, 3, 7, 4, 6};
    std::sort(v.begin(), v.end());  // 内省排序 O(N log N)，要求随机访问迭代器
    std::cout << "  sort 后:";
    for (int x : v) std::cout << ' ' << x;
    std::cout << '\n';
    // find_if：返回首个满足谓词的迭代器
    const auto it = std::find_if(v.begin(), v.end(), [](int x) { return x % 2 == 0; });
    std::cout << "  find_if 找偶数: " << (it != v.end() ? std::to_string(*it) : "未找到") << '\n';
    // transform：逐元素变换到输出区间
    std::vector<int> squares(v.size());
    std::transform(v.begin(), v.end(), squares.begin(), [](int x) { return x * x; });
    std::cout << "  transform 平方:";
    for (int x : squares) std::cout << ' ' << x;
    std::cout << '\n';
    // remove-erase 惯用法：remove_if 只移动元素并返回新逻辑末尾，必须再 erase
    std::vector<int> filtered = v;
    filtered.erase(std::remove_if(filtered.begin(), filtered.end(), [](int x) { return x % 2 == 1; }), filtered.end());
    std::cout << "  remove-erase 保留偶数:";
    for (int x : filtered) std::cout << ' ' << x;
    std::cout << "（size=" << filtered.size() << "）\n";
    // 有序区间二分查找：lower_bound 首个 >=，upper_bound 首个 >
    const auto lo = std::lower_bound(v.begin(), v.end(), 7);
    const auto hi = std::upper_bound(v.begin(), v.end(), 7);
    const int sum = std::accumulate(v.begin(), v.end(), 0);
    const auto evens = std::count_if(v.begin(), v.end(), [](int x) { return x % 2 == 0; });
    std::cout << "  lower_bound(7)=" << std::distance(v.begin(), lo) << "，upper_bound(7)=" << std::distance(v.begin(), hi) << '\n';
    std::cout << "  accumulate 求和=" << sum << "，count_if 偶数=" << evens << "，max_element=" << *std::max_element(v.begin(), v.end()) << '\n';
    return 0;
}

// 4. lambda 与函数对象：捕获、mutable、初始化捕获、泛型 lambda、std::function
//    对应《lambda 表达式、函数对象》
struct Multiplier {
    int factor;
    int operator()(int x) const { return x * factor; }
};

int demo_lambda_function() {
    std::cout << "  主题：lambda 与函数对象（捕获 / 泛型 lambda / std::function）\n";
    // 值捕获拷贝副本，引用捕获可修改外部变量；mutable 允许修改值捕获副本
    int base = 10;
    const auto byValue = [base](int x) { return x + base; };
    const auto byRef = [&base](int x) { base += x; };
    byRef(5);
    std::cout << "  值捕获仍是 10，byValue(1)=" << byValue(1) << "；引用捕获后 base=" << base << '\n';
    // 初始化捕获（C++14）：把对象搬进闭包，可捕获 move-only 值
    const auto owned = [text = std::string("closure")]() { return text.size(); };
    std::cout << "  初始化捕获 text.size()=" << owned() << '\n';
    // 泛型 lambda（C++14）：参数写 auto，等价于模板 operator()
    const auto twice = [](const auto& x) { return x + x; };
    std::cout << "  泛型 lambda: int=" << twice(21) << "，string=" << twice(std::string("ab")) << '\n';
    // 函数对象：重载 operator()，可携带状态，能被算法像函数一样调用
    const Multiplier times3{3};
    std::cout << "  函数对象 Multiplier{3}(7)=" << times3(7) << '\n';
    // std::function：类型擦除，可统一存放 lambda / 函数指针 / 函数对象
    std::function<int(int)> op = [base](int x) { return x - base; };
    op = times3;  // 重新绑定为函数对象
    std::cout << "  std::function 绑定函数对象后 op(7)=" << op(7) << '\n';
    // 算法接收 lambda 比较器；比较器必须满足严格弱序（不能写 <=）
    std::vector<std::string> words{"apple", "kiwi", "banana"};
    std::sort(words.begin(), words.end(), [](const std::string& a, const std::string& b) { return a.size() < b.size(); });
    std::cout << "  lambda 比较器按长度排序:";
    for (const auto& w : words) std::cout << ' ' << w;
    std::cout << '\n';
    return 0;
}

// 5. string 与 string_view：SSO、数值转换、常用操作、视图生命周期
//    对应《string、string_view》
int demo_string_view() {
    std::cout << "  主题：string 与 string_view（SSO / 转换 / 生命周期）\n";
    // SSO（短字符串优化）：短串通常直接存放在 string 对象内部，不分配堆内存
    std::string shortStr = "hello";
    std::string longStr(64, 'x');
    const auto shortAddr = reinterpret_cast<std::uintptr_t>(shortStr.data());
    const auto objAddr = reinterpret_cast<std::uintptr_t>(&shortStr);
    const bool sso = shortAddr >= objAddr && shortAddr < objAddr + sizeof(shortStr);
    std::cout << "  短串 capacity=" << shortStr.capacity() << "，长串 capacity=" << longStr.capacity()
              << "，短串数据在对象内（实现相关）=" << (sso ? "是" : "否") << '\n';
    // 数值与字符串互转
    const std::string number = std::to_string(2026);
    std::cout << "  to_string/stoi: " << number << " -> " << std::stoi(number) << "，stod(3.14)=" << std::stod("3.14") << '\n';
    // 常用操作：拼接、查找、替换、截取
    std::string text = "C++ STL";
    text += " 标准库";
    const auto pos = text.find("STL");
    std::cout << "  拼接后=\"" << text << "\"，find(\"STL\")=" << pos << "，substr(0,3)=\"" << text.substr(0, 3) << "\"\n";
    text.replace(pos, 3, "Standard Library");
    std::cout << "  replace 后=\"" << text << "\"\n";
    // string_view：只读视图，不拥有内存、不拷贝，适合参数传递与临时查找
    const std::string_view view = text;
    std::cout << "  string_view 长度=" << view.size() << "，substr(0,3)=\"" << view.substr(0, 3)
              << "\"，compare(0,3,\"C++\")=" << view.compare(0, 3, "C++") << '\n';
    // 生命周期警告：view 不能指向已销毁的临时 string，也不能在 string 修改后继续使用
    const std::string_view stableView = text;
    std::cout << "  安全视图首字符=" << stableView.front() << "（反例：先 erase 再用旧 view 会悬空，不执行）\n";
    return 0;
}

// 6. 流与文件：stringstream 解析/格式化、fstream 读写、filesystem 临时目录
//    对应《流与文件操作》《filesystem 文件系统库》
struct TempDirGuard {
    fs::path path;
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);  // 演示结束清理临时目录，不抛异常
    }
};

int demo_files_streams() {
    std::cout << "  主题：流与文件（stringstream / fstream / filesystem 临时目录）\n";
    // stringstream：把内存字符串当流，用于解析与格式化
    std::istringstream input("42 3.14 cpp");
    int number = 0;
    double ratio = 0.0;
    std::string word;
    input >> number >> ratio >> word;
    std::cout << "  istringstream 解析: number=" << number << " ratio=" << ratio << " word=" << word << '\n';
    std::ostringstream output;
    output << "格式化: " << std::hex << 255 << " / " << std::fixed << std::setprecision(2) << 3.14159;
    std::cout << "  " << output.str() << '\n';
    // fstream + filesystem：在系统临时目录读写文件，不落盘到知识库目录
    TempDirGuard guard{fs::temp_directory_path() / "kb_stl_example"};
    fs::remove_all(guard.path);  // 清理上次异常退出可能留下的目录
    fs::create_directories(guard.path);
    const fs::path file = guard.path / "demo.txt";
    std::ofstream out(file);  // 默认 trunc：覆盖写
    if (!out) { std::cout << "  无法创建临时文件\n"; return 1; }
    out << "line1: vector\nline2: map\nline3: algorithm\n";
    out.close();
    std::ofstream append(file, std::ios::app);  // 追加模式
    append << "line4: filesystem\n";
    append.close();
    std::ifstream in(file);
    std::string line;
    std::cout << "  文件内容:";
    while (std::getline(in, line)) std::cout << " [" << line << "]";
    std::cout << '\n';
    std::cout << "  filesystem 文件大小=" << fs::file_size(file) << " 字节，exists=" << fs::exists(file)
              << "，临时目录=" << guard.path.string() << "（结束自动删除）\n";
    return 0;
}

// 7. 时间、正则、随机数：chrono 单位换算与计时、regex 匹配替换、random 分布
//    对应《时间、正则、随机数》
int demo_time_regex_random() {
    std::cout << "  主题：时间、正则、随机数（chrono / regex / random）\n";
    // chrono：时长单位换算（只打印固定值，保证输出确定）
    using namespace std::chrono;
    const auto total = milliseconds(1500);
    const auto wholeSeconds = duration_cast<seconds>(total);
    const auto restMillis = total - wholeSeconds;
    std::cout << "  1500ms = " << wholeSeconds.count() << "s + " << restMillis.count() << "ms\n";
    // steady_clock 单调递增，适合测耗时；具体耗时不打印，只校验区间有效
    const auto start = steady_clock::now();
    volatile long long sum = 0;  // volatile 防止循环被优化掉
    for (long long k = 0; k < 100000; ++k) sum += k;
    const auto elapsed = steady_clock::now() - start;
    std::cout << "  计时循环结果=" << sum << "，耗时区间有效=" << (elapsed >= steady_clock::duration::zero() ? "是" : "否")
              << "（具体耗时不打印）\n";
    // regex：整体匹配、搜索、替换、迭代全部匹配
    const std::regex datePattern(R"((\d{4})-(\d{2})-(\d{2}))");
    const std::string text = "发布日期: 2026-12-13, 更新日期: 2027-01-01";
    std::smatch match;
    if (std::regex_search(text, match, datePattern)) {
        std::cout << "  regex_search 首个日期: " << match.str(0) << "，年=" << match.str(1) << '\n';
    }
    std::cout << "  regex_match 整体匹配: " << std::regex_match(std::string("2026-12-13"), datePattern) << '\n';
    std::cout << "  regex_replace: " << std::regex_replace(text, datePattern, "[$1/$2/$3]") << '\n';
    int matches = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), datePattern); it != std::sregex_iterator(); ++it) ++matches;
    std::cout << "  sregex_iterator 共匹配 " << matches << " 处\n";
    // random：固定种子 + 分布，输出可复现（分布序列由实现定义，同一构建稳定）
    std::mt19937 engine(2026);
    std::uniform_int_distribution<int> dice(1, 6);
    std::cout << "  mt19937(2026) 掷骰 8 次:";
    for (int n = 0; n < 8; ++n) std::cout << ' ' << dice(engine);
    std::cout << '\n';
    std::vector<int> cards{1, 2, 3, 4, 5};
    std::shuffle(cards.begin(), cards.end(), engine);
    std::cout << "  同一引擎打乱 [1..5]:";
    for (int c : cards) std::cout << ' ' << c;
    std::cout << '\n';
    return 0;
}

// 8. optional / variant / tuple / 结构化绑定
//    对应《optional、variant、any、tuple、pair》
int demo_optional_variant_tuple() {
    std::cout << "  主题：optional / variant / tuple / 结构化绑定\n";
    // optional：表达「可能没有值」；解析失败用 nullopt 而不是魔法值 -1
    std::optional<int> good = 123;
    std::optional<int> bad;
    try { bad = std::stoi("abc"); } catch (const std::exception&) { bad = std::nullopt; }
    std::cout << "  optional: good=" << (good ? std::to_string(*good) : "无值") << "，stoi(\"abc\") 失败后 bad.has_value()="
              << bad.has_value() << "，bad.value_or(-1)=" << bad.value_or(-1) << '\n';
    // variant：类型安全的 union，存放若干类型之一，用 std::visit 统一处理
    using Value = std::variant<int, std::string>;
    const std::vector<Value> values{42, std::string("text")};
    for (const auto& value : values) std::visit([](const auto& v) { std::cout << "  variant 访问: " << v << '\n'; }, value);
    std::cout << "  holds_alternative<int>(values[0])=" << std::holds_alternative<int>(values[0])
              << "，get<std::string>(values[1])=\"" << std::get<std::string>(values[1]) << "\"\n";
    // tuple：打包多个返回值；结构化绑定一次性解包
    const auto info = std::make_tuple(std::string("C++"), 17, true);
    const auto& [name, version, isModern] = info;
    std::cout << "  tuple 解包: name=" << name << " version=" << version
              << " isModern=" << (isModern ? "true" : "false")
              << "，tuple_size=" << std::tuple_size<decltype(info)>::value << '\n';
    // 结构化绑定同样适用于 pair
    const std::pair<int, int> pairValue{1, 2};
    const auto [first, second] = pairValue;
    std::cout << "  pair 解包: first=" << first << " second=" << second << '\n';
    return 0;
}

// 示例注册表：统一入口，支持 --list / 无参全跑 / 指定名称跑单个
struct Demo {
    const char* name;
    const char* title;
    int (*fn)();
};

const Demo kDemos[] = {
    {"containers", "容器选型与遍历", &demo_containers},
    {"iterators", "迭代器与容器适配器", &demo_iterators_adapters},
    {"algorithms", "标准算法组合", &demo_algorithms},
    {"lambda", "lambda 与函数对象", &demo_lambda_function},
    {"string", "string 与 string_view", &demo_string_view},
    {"streams", "流、文件与 filesystem", &demo_files_streams},
    {"time_regex_random", "时间、正则、随机数", &demo_time_regex_random},
    {"optional_variant", "optional/variant/tuple", &demo_optional_variant_tuple},
};

constexpr std::size_t kDemoCount = sizeof(kDemos) / sizeof(kDemos[0]);

}  // namespace

int main(int argc, char* argv[]) {
    std::ios::sync_with_stdio(false);
    if (argc > 2) {
        std::cerr << "参数过多：一次只能指定一个示例名（--list 查看全部示例）。\n";
        return 2;
    }
    if (argc == 2) {
        const std::string_view arg = argv[1];
        if (arg == "--list") {
            std::cout << "第 4 章示例列表（共 " << kDemoCount << " 个）:\n";
            for (const auto& demo : kDemos)
                std::cout << "  " << std::left << std::setw(24) << demo.name << demo.title << '\n';
            return 0;
        }
        for (const auto& demo : kDemos) {
            if (arg != demo.name) continue;
            try { return demo.fn(); }
            catch (const std::exception& e) { std::cerr << "示例 " << demo.name << " 抛出异常: " << e.what() << '\n'; return 1; }
        }
        std::cerr << "未知示例: " << arg << "（用 --list 查看全部示例）\n";
        return 2;
    }
    int failed = 0;
    std::cout << "第 4 章 标准库与 STL —— 配套示例（共 " << kDemoCount << " 个）\n";
    for (const auto& demo : kDemos) {
        std::cout << "\n=== " << demo.name << " · " << demo.title << " ===\n";
        try { if (demo.fn() != 0) ++failed; }
        catch (const std::exception& e) { ++failed; std::cout << "  [异常] " << demo.name << ": " << e.what() << '\n'; }
    }
    std::cout << "\n完成: 共 " << kDemoCount << " 个示例，失败 " << failed << " 个\n";
    return failed;  // 失败计数作为退出码，0 表示全部成功
}
