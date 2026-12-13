> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# 算法：排序、查找、遍历、变换

## 一、定位与解决的问题

标准算法库（`<algorithm>` / `<numeric>`）是 STL 的「加工层」：它以**迭代器区间**为输入，以**返回位置、布尔结果或副作用**为输出，不关心数据存在哪个容器。所有算法都是函数模板，配合仿函数 / lambda 定制比较与变换，就能覆盖排序、查找、过滤、去重、分区、聚合等绝大多数日常需求。与其手写几十行易错的循环，不如组合标准算法——它们经过几十年优化与审计，正确性和性能都更有保障。

算法库真正的门槛不是「记名字」，而是三个契约：**迭代器类别**（算法要求什么档位的迭代器，决定能否用在 `list` / `set` / 输入流上）、**谓词语义**（一元 / 二元谓词返回 `bool`，排序比较器必须满足严格弱序）、**操作语义**（`remove` 只移动不删除、`unique` 只去相邻重复、`for_each` 可以修改元素）。违反任何一个契约，编译器未必报错，但结果可能静默错误。

从工程角度看，最该熟练的是四组：`sort` / `stable_sort` / `partial_sort` / `nth_element`（排序与 Top-K）、`lower_bound` / `upper_bound` / `binary_search`（有序区间查找）、`remove_if + erase` 与 `unique`（过滤去重）、`for_each` / `transform` / `copy_if` / `accumulate`（遍历变换聚合）。这四组覆盖了 90% 的真实代码。C++20 的 `ranges` 在此基础上把组合做得更好：`std::ranges::sort(v)` 可直接传容器，`views::filter` / `views::transform` 可惰性链式组合。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 区间 `[first, last)` | 所有算法的输入范围，左闭右开 | 空区间合法；不可解引用 `last` |
| 只读算法 | `find`、`count`、`all_of`、`binary_search` 等 | 不修改元素，可接受 `const_iterator` |
| 修改 / 重排算法 | `transform`、`copy`、`sort`、`partition`、`reverse` | 写目标区间要保证容量；重排只改顺序 |
| 删除类算法 | `remove` / `remove_if` / `unique` | **只移动不删除**，返回新逻辑末尾，必须配合 `erase` |
| 谓词 | 接受 1 个或 2 个元素并返回 `bool` 的可调用对象 | 无副作用、可重复调用；捕获引用时注意生命周期 |
| 严格弱序 | 比较器必须满足：非自反、传递、等价类传递 | 写 `a <= b` 违反非自反，`std::sort` 可能越界 |
| `std::sort` | 内省排序：快排 + 堆排 + 插入排序，O(N log N) | **不稳定**；只要求随机访问迭代器，不能用于 `list` |
| `std::stable_sort` | 保持相等元素的原始相对顺序 | O(N log N) ~ O(N log² N)，可能需要额外内存 |
| `std::partial_sort` | 只把前 K 个排好，其余顺序不保证，O(N log K) | Top-K 场景比全排序更省 |
| `std::nth_element` | 让第 n 个位置就位，左边 ≤ 它、右边 ≥ 它，平均 O(N) | 求中位数 / 第 K 大的最优选择 |
| 有序查找族 | `lower_bound`（首个 ≥）、`upper_bound`（首个 >）、`equal_range`、`binary_search` | 要求区间已按同一比较器有序，否则未定义 |
| 迭代器类别要求 | 每个算法在标准中规定最低迭代器类别 | `list` 只能用成员 `sort`；`sort` 需要随机访问 |
| `ranges` / `views`（C++20） | 可直接传容器；`views` 是惰性视图，不拷贝数据 | 管道 `v \| views::filter(...) \| views::transform(...)` |

## 三、语法速查

```cpp
#include <algorithm>
#include <functional>
#include <numeric>
#include <vector>

std::vector<int> v{5, 2, 8, 1, 9, 3};

// 1. 排序家族
std::sort(v.begin(), v.end());                                    // 升序，不稳定
std::sort(v.begin(), v.end(), std::greater<int>());               // 降序
std::sort(v.begin(), v.end(), [](int a, int b) { return a > b; });// 自定义比较器
std::stable_sort(v.begin(), v.end());                             // 稳定排序
std::partial_sort(v.begin(), v.begin() + 3, v.end());             // 前 3 个有序
std::nth_element(v.begin(), v.begin() + 2, v.end());              // 下标 2 就位

// 2. 有序区间查找（区间必须已排序）
bool has = std::binary_search(v.begin(), v.end(), 8);
auto lo  = std::lower_bound(v.begin(), v.end(), 5);    // 第一个 >= 5
auto hi  = std::upper_bound(v.begin(), v.end(), 5);    // 第一个 > 5
auto [f, l] = std::equal_range(v.begin(), v.end(), 5); // 相等的整个区间

// 3. 查找与判断
auto it1 = std::find(v.begin(), v.end(), 8);
auto it2 = std::find_if(v.begin(), v.end(), [](int x) { return x > 6; });
bool any = std::any_of(v.begin(), v.end(), [](int x) { return x < 0; });
bool all = std::all_of(v.begin(), v.end(), [](int x) { return x > 0; });
std::size_t n = std::count_if(v.begin(), v.end(), [](int x) { return x % 2 == 0; });
int mx = *std::max_element(v.begin(), v.end());

// 4. 过滤：remove-erase 惯用法（C++17）
v.erase(std::remove_if(v.begin(), v.end(),
                       [](int x) { return x % 2 == 0; }), v.end());
// C++20： std::erase_if(v, [](int x) { return x % 2 == 0; });

// 5. 去重：unique 只去「相邻」重复，通常先排序
v.erase(std::unique(v.begin(), v.end()), v.end());

// 6. 遍历、变换与聚合
std::for_each(v.begin(), v.end(), [](int& x) { x *= 2; });    // 可修改元素
std::vector<int> out(v.size());
std::transform(v.begin(), v.end(), out.begin(), [](int x) { return x + 1; });
std::copy_if(v.begin(), v.end(), std::back_inserter(out),
             [](int x) { return x > 3; });
int sum = std::accumulate(v.begin(), v.end(), 0);             // <numeric>
auto mid = std::partition(v.begin(), v.end(), [](int x) { return x % 2 == 1; });

// 7. C++20 ranges（需 <ranges>）
// std::ranges::sort(v);
// auto view = v | std::views::filter([](int x) { return x > 3; })
//              | std::views::transform([](int x) { return x * x; });
```

## 四、代码示例

### 示例 1：排序家族与二分查找

```cpp
#include <algorithm>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

struct Employee { std::string name; int age; int salary; };

int main() {
    std::vector<int> v{5, 2, 8, 1, 9, 3};
    std::sort(v.begin(), v.end());                       // 升序，不稳定
    std::sort(v.begin(), v.end(), std::greater<int>());  // 降序
    for (int x : v) std::cout << x << ' ';               // 9 8 5 3 2 1
    std::cout << '\n';

    // 多字段排序：年龄升序，同龄按薪资降序（比较器必须满足严格弱序）
    std::vector<Employee> staff{{"ann", 30, 100}, {"bob", 25, 200}, {"cid", 30, 50}};
    std::sort(staff.begin(), staff.end(), [](const Employee& a, const Employee& b) {
        if (a.age != b.age) return a.age < b.age;
        return a.salary > b.salary;
    });
    for (const auto& e : staff) std::cout << e.name << ' ';   // bob ann cid
    std::cout << '\n';

    // Top-K 用 partial_sort（O(N log K)），第 K 名用 nth_element（平均 O(N)）
    std::vector<int> top{7, 1, 9, 3, 5, 8};
    std::partial_sort(top.begin(), top.begin() + 3, top.end());  // 前 3 个：1 3 5
    std::nth_element(top.begin(), top.begin() + 2, top.end());   // 第 3 名：5

    // 二分查找族：要求区间已按同一比较器排好序
    std::vector<int> s{1, 2, 2, 2, 4, 4, 7};
    std::cout << std::boolalpha
              << std::binary_search(s.begin(), s.end(), 4) << '\n';   // true
    auto lo = std::lower_bound(s.begin(), s.end(), 2);   // 第一个 >= 2
    auto hi = std::upper_bound(s.begin(), s.end(), 2);   // 第一个 > 2
    std::cout << "first 2 at " << (lo - s.begin())
              << ", count " << (hi - lo) << '\n';        // 1, 3
    s.insert(std::lower_bound(s.begin(), s.end(), 3), 3);   // 保持有序的插入
}
```

**要点**：比较器写 `a < b` 表示升序、`a > b` 表示降序；**绝不能写 `a <= b`**——它违反严格弱序，标准库内部可能越界访问。二分查找快不代表插入快：`vector` 插入仍是 O(n) 移动，数据量大时「有序数组 + 二分」未必优于哈希表。

### 示例 2：`remove` 不删除、`unique` 只去相邻、`partition` 分组

```cpp
#include <algorithm>
#include <iostream>
#include <vector>

int main() {
    // remove_if 只把保留元素前移，返回新的逻辑末尾，size 不变
    std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8};
    auto newEnd = std::remove_if(v.begin(), v.end(), [](int x) { return x % 2 == 0; });
    std::cout << "size=" << v.size()
              << " 逻辑末尾=" << (newEnd - v.begin()) << '\n';   // 8 4
    v.erase(newEnd, v.end());                     // 必须再 erase，才真正删除
    for (int x : v) std::cout << x << ' ';        // 1 3 5 7
    std::cout << '\n';

    // unique 只去除「相邻」重复，全局去重必须先排序
    std::vector<int> dup{1, 1, 2, 2, 3, 1};
    dup.erase(std::unique(dup.begin(), dup.end()), dup.end());   // 1 2 3 1
    std::sort(dup.begin(), dup.end());
    dup.erase(std::unique(dup.begin(), dup.end()), dup.end());   // 1 2 3

    // partition：满足条件的排前面，返回分界点；两段内部顺序不保证
    std::vector<int> nums{1, 2, 3, 4, 5, 6};
    auto bound = std::partition(nums.begin(), nums.end(),
                                [](int x) { return x % 2 == 1; });
    std::cout << "奇数 " << (bound - nums.begin()) << " 个\n";   // 3
}
```

**为什么必须 `erase`**：算法只拿到迭代器区间，不知道容器类型，无法改变 `size`，所以 `remove` 只能移动元素并返回新末尾。忘记 `erase` 会留下「已移走的垃圾元素」且 `size` 不变。C++20 的 `std::erase_if(v, pred)` 把两步合成一步，对关联容器同样适用。

### 示例 3：遍历、变换、聚合与 C++20 `ranges` 对照

```cpp
#include <algorithm>
#include <iostream>
#include <iterator>
#include <numeric>
#include <string>
#include <vector>
#if __cplusplus >= 202002L
#include <ranges>
#endif

int main() {
    std::vector<int> v{1, 2, 3, 4, 5, 6};
    std::for_each(v.begin(), v.end(), [](int& x) { x *= 2; });   // 可修改元素
    std::vector<int> out(v.size());
    std::transform(v.begin(), v.end(), out.begin(), [](int x) { return x + 1; });
    std::vector<int> big;
    std::copy_if(v.begin(), v.end(), std::back_inserter(big),
                 [](int x) { return x >= 6; });
    int sum = std::accumulate(big.begin(), big.end(), 0);   // 6+8+10+12
    std::cout << "back=" << out.back() << " sum=" << sum << '\n';   // 13 36

    std::vector<std::string> words{"apple", "fig", "banana", "kiwi", "cherry"};
#if __cplusplus >= 202002L
    // C++20：views 惰性视图，不拷贝元素，可链式组合
    auto lens = words
        | std::views::filter([](const std::string& s) { return s.size() >= 5; })
        | std::views::transform([](const std::string& s) { return s.size(); });
    for (auto n : lens) std::cout << n << ' ';      // 5 6 6
    std::cout << '\n';
    std::ranges::sort(words);                       // 直接传容器
#else
    // C++17 等价写法：需要构造中间容器
    std::vector<std::size_t> lens;
    for (const auto& s : words)
        if (s.size() >= 5) lens.push_back(s.size());
    for (auto n : lens) std::cout << n << ' ';      // 5 6 6
    std::cout << '\n';
    std::sort(words.begin(), words.end());
#endif
    for (const auto& w : words) std::cout << w << ' ';
    std::cout << '\n';
}
```

**说明**：`views` 惰性求值，遍历时才计算，且不拥有底层数据——底层容器一旦被修改或销毁，视图即悬空（与 `string_view` 同类问题）。`std::ranges::sort` 属于 C++20 `<algorithm>` 的 ranges 重载，`views` 需要 `<ranges>`。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 比较器写成 `return a <= b;` | 违反严格弱序（`a <= a` 为真），`sort` 可能越界 | 写严格 `<`；相等返回 `false` |
| 对未排序区间用 `binary_search` / `lower_bound` | 二分查找以有序为前提，否则结果未定义 | 先 `sort`，或改用 `find` / `unordered_*` |
| 调用 `remove` 后不 `erase` | `remove` 只移动元素、返回新末尾，不改 `size` | `v.erase(std::remove(...), v.end())` 或 C++20 `std::erase_if` |
| 对 `list` / `set` 用 `std::sort` | 不满足随机访问迭代器要求，编译失败 | 用 `list::sort()`；`set` / `map` 本身有序 |
| 未排序就期望 `unique` 全局去重 | `unique` 只删除相邻重复 | 先 `sort` 再 `unique`，或用 `unordered_set` 判重 |
| `transform` / `copy` 写入空间不足的区间 | 目标区间必须已有元素或使用插入迭代器 | 先 `resize`，或用 `back_inserter` |
| 谓词有副作用或捕获悬空引用 | 算法可能多次调用、复制谓词 | 谓词保持纯函数；捕获生命周期足够的对象 |
| 在 `for_each` 中增删容器元素 | 迭代器失效，算法继续使用失效区间 | 遍历只读或原地修改；增删用 `erase` 循环 |
| 排序与二分查找使用不同比较器 | 两处准则不一致，查找结果未定义 | 排序 / 查找共用同一个比较器对象 |

## 六、与其他主题的关系

- **前置**：[容器：vector、list、deque、map、set、unordered_map、unordered_set](../容器：vector、list、deque、map、set、unordered_map、unordered_set/README.md)——算法作用于容器区间，容器的迭代器类别决定能用哪些算法。
- **前置**：[迭代器与容器适配器](../迭代器与容器适配器/README.md)——半开区间、迭代器类别与失效规则是理解算法签名与安全边界的基础。
- **前置**：[lambda 表达式、函数对象](../lambda%20表达式、函数对象/README.md)——比较器、谓词、变换函数都靠可调用对象传入。
- **延伸**：[string、string_view](../string、string_view/README.md)——字符串查找 / 切分 / 替换大量复用 `find` 与算法。
- **延伸**：[第 5 章 模板与泛型编程](../../5.%20模板与泛型编程/README.md)——算法是函数模板，自定义比较器 / 迭代器是模板约束的实践场。
- **延伸**：[第 6 章 现代 C++ 特性](../../6.%20现代%20C++%20特性/README.md)——`ranges`、`views`、概念把算法组合与约束提升到了语言层面。

## 七、自测与面试追问

1. `std::sort` 的复杂度与稳定性分别是什么？为什么标准不要求 `sort` 稳定？`stable_sort` 的额外代价在哪里？
2. 什么是严格弱序？为什么比较器写 `<=` 会让 `std::sort` 崩溃或死循环？请构造一个反例。
3. `lower_bound`、`upper_bound`、`equal_range`、`binary_search` 的返回值与语义分别是什么？如何用它们求「插入位置」和「出现次数」？
4. 求 Top-K 时 `sort`、`partial_sort`、`nth_element` 的复杂度各是多少？分别适合什么场景？
5. `remove` / `remove_if` 为什么不真正删除元素？为什么必须再调用 `erase`？`remove` 之后 `[new_end, old_end)` 里的元素状态是什么？
6. `unique` 的语义是什么？为什么「先排序再去重」能得到真正的去重结果？不排序时有什么替代方案？
