> 所属章节：[4. 标准库与 STL](../README.md)｜[返回知识库总目录](../../README.md)

# 时间、正则、随机数

## 一、定位与解决的问题

时间、正则、随机数这三件事在工程里几乎无处不在，却各有各的坑。`<chrono>` 用强类型把「时长」与「时间点」分开：单位在编译期被编码进类型，`seconds` 和 `milliseconds` 不能随意相加或赋值，换算必须显式 `duration_cast`，从而杜绝「把毫秒当秒」这类事故。

随机数的问题在于很多人把「产生随机数」误解成「调用一个函数」。标准库把它拆成两层：**引擎（engine）**产生均匀分布的随机比特流，**分布（distribution）**把比特流映射到目标区间。用 `rand() % n` 同时承担这两件事，既有取模偏差，又受 `RAND_MAX` 和全局状态限制，早已不该出现在新代码里。

`std::regex` 是标准库中口碑最差的组件之一：语法完整，但实现普遍基于回溯，构造与匹配都很慢，且存在被恶意输入引爆 CPU 的风险（ReDoS）。它适合「低频、模式复杂、可信输入」的场景，高频或不可信输入应手写解析或换用 RE2 / PCRE2 / Boost.Regex。C++20 的日历与 `zoned_time` 大幅简化了日期处理，但各标准库实现支持程度不一，文中会标注。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `duration` | 时长 = 数值 + 单位（`ratio` 编译期分数） | `seconds`、`milliseconds`、`duration<double>` 是不同类型 |
| `time_point` | 时间点 = 时钟 + 距离该时钟纪元的时长 | `tp.time_since_epoch()` 取出时长再做运算 |
| `clock` | 提供 `now()` 与时间点类型 | 时钟的纪元（epoch）由实现决定 |
| `system_clock` | 墙钟（wall clock），可转 `time_t` | C++20 起计时基准为 Unix 纪元；可能被 NTP 或用户回拨 |
| `steady_clock` | 单调钟（monotonic），不会倒退 | **测耗时、超时等待**必须用它 |
| `duration_cast` | 显式换算单位，向零截断 | C++17 起用 `floor` / `ceil` / `round` 精确舍入 |
| 日历类型（C++20） | `year_month_day` / `sys_days` / `zoned_time` | 支持 `std::format("{:%F %T}", tp)`；实现支持程度不一 |
| `tm` / `put_time` | C 风格分解时间与格式化输出 | `localtime` 返回静态缓冲，非线程安全 |
| `std::regex` | 正则表达式模板类，默认 ECMAScript 语法 | 构造与匹配都慢，模式非法抛 `regex_error` |
| `regex_match` / `regex_search` / `regex_replace` | 整体匹配 / 查找子串 / 替换 | 用 `smatch` 取捕获组，`$1` 引用分组 |
| 随机数引擎 | `mt19937`（32 位）、`mt19937_64` 等 URBG | 引擎输出由标准规定，固定种子可跨实现复现 |
| 分布 `distribution` | 把引擎输出映射到区间或分布 | 分布结果**不保证跨实现一致**；分布对象有内部状态 |
| 播种与 `rand()` | `random_device` / `seed_seq` 提供种子 | `rand()` 质量差、全局状态、易产生取模偏差，新代码禁用 |

## 三、语法速查

```cpp
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <random>
#include <regex>
#include <string>

using namespace std::chrono_literals;   // C++14：1s、100ms、2h

// 1. duration：时长 = 数值 + 单位
std::chrono::seconds a = 90s;
std::chrono::milliseconds b = std::chrono::duration_cast<std::chrono::milliseconds>(a);
std::chrono::duration<double> c = a;            // 90.0（浮点秒）
auto d = 1min + 30s + 250ms;  d.count();        // 公共类型 milliseconds，count()=90250
std::chrono::floor<std::chrono::seconds>(1250ms);   // 1s（C++17 精确舍入）

// 2. 时钟与时间点
auto t1 = std::chrono::steady_clock::now();     // 单调钟：测耗时
auto tp = std::chrono::system_clock::now();     // 墙钟：取日历时间
std::time_t tt = std::chrono::system_clock::to_time_t(tp);
std::tm tmv{};
localtime_s(&tmv, &tt);                         // Windows；POSIX 用 localtime_r
std::cout << std::put_time(&tmv, "%Y-%m-%d %H:%M:%S") << '\n';

// 3. C++20 日历与 zoned_time（支持程度不一，使用前查编译器支持表）
// auto day = std::chrono::floor<std::chrono::days>(tp);
// std::chrono::year_month_day ymd{day};
// std::cout << std::format("{:%Y-%m-%d}", ymd);
// std::chrono::zoned_time zt{std::chrono::current_zone(), tp};
// std::cout << std::format("{:%F %T %Z}", zt);

// 4. regex（默认 ECMAScript 语法）
std::regex re(R"((\d{4})-(\d{2})-(\d{2}))");
std::smatch m;                        // 对 std::string 使用 smatch
std::regex_match(text, m, re);        // 整个串必须匹配
std::regex_search(text, m, re);       // 在串中找子串
std::regex_replace(text, re, "$1/$2/$3");
m[0]; m[1]; m.position(0); m.prefix(); m.suffix();   // 整体、分组、位置、前后缀

// 5. 随机数：引擎 + 分布
std::random_device rd;                          // 尽量读取系统熵源
std::mt19937 gen(rd());                         // 32 位 Mersenne Twister
std::uniform_int_distribution<int> dice(1, 6);          // 闭区间 [1, 6]
std::uniform_real_distribution<double> unit(0.0, 1.0);  // 半开区间 [0, 1)
std::normal_distribution<double> gauss(0.0, 1.0);
dice(gen); unit(gen); gauss(gen);               // 分布需要引擎（引用）
gen.seed(42);                                   // 固定种子 = 可复现
std::shuffle(v.begin(), v.end(), gen);          // C++11，替代已删除的 random_shuffle
```

## 四、代码示例

### 示例 1：用 `duration` 与 `steady_clock` 测量耗时

```cpp
#include <chrono>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;

int main() {
    auto t0 = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(120ms);
    auto t1 = std::chrono::steady_clock::now();

    auto us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0);
    std::cout << "耗时约 " << us.count() << " us\n";       // 约 120000

    // duration_cast 向零截断；要四舍五入用 C++17 的 round
    std::cout << std::chrono::duration_cast<std::chrono::seconds>(1250ms).count()
              << " / " << std::chrono::round<std::chrono::seconds>(1250ms).count() << '\n';
}
```

**要点**：测量间隔永远用 `steady_clock`，它不会因为校时或用户改系统时间而倒退；`system_clock` 只用来表示「日历上的某个时刻」。

### 示例 2：`system_clock` 与可读时间

```cpp
#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>

int main() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);

    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &tt);              // Windows
#else
    localtime_r(&tt, &tmv);              // POSIX
#endif
    std::cout << std::put_time(&tmv, "%Y-%m-%d %H:%M:%S") << '\n';

    // C++20：日历类型 + std::format，无需经过 tm（需 <format> 与日历支持）
    // auto day = std::chrono::floor<std::chrono::days>(now);
    // std::chrono::year_month_day ymd{day};
    // std::cout << std::format("{:%Y-%m-%d}", ymd) << '\n';
    // std::chrono::zoned_time zt{std::chrono::current_zone(), now};   // 需要 tzdb
    // std::cout << std::format("{:%F %T %Z}", zt) << '\n';
}
```

**注意**：`std::localtime` / `std::gmtime` 返回指向内部静态对象的指针，多线程同时调用会互相覆盖；Windows 用 `localtime_s`，POSIX 用 `localtime_r`。

### 示例 3：`regex_search` / `regex_match` / `regex_replace`

```cpp
#include <iostream>
#include <regex>
#include <string>

int main() {
    const std::string text = "订单 A123 金额 45.50，订单 B77 金额 120.00";

    // 1) regex_search：在串中找第一处匹配，用捕获组取值
    std::regex orderRe(R"(订单\s+([A-Z]\d+)\s+金额\s+(\d+(?:\.\d+)?))");
    std::smatch m;
    if (std::regex_search(text, m, orderRe)) {
        std::cout << "整体: " << m[0] << '\n';      // 订单 A123 金额 45.50
        std::cout << "编号: " << m[1] << " 金额: " << m[2] << '\n';
    }

    // 2) regex_match：要求整个串完全匹配，常用来做格式校验
    std::regex dateRe(R"((\d{4})-(\d{2})-(\d{2}))");
    std::cout << std::boolalpha
              << std::regex_match("2024-06-01", dateRe) << '\n'         // true
              << std::regex_match("2024-06-01 12:00", dateRe) << '\n';  // false

    // 3) regex_replace：$1、$2 引用捕获组
    std::cout << std::regex_replace("v1.2.3", std::regex(R"((\d+)\.(\d+)\.(\d+))"),
                                    "major=$1 minor=$2 patch=$3") << '\n';
}
```

**性能现实**：`std::regex` 的每次匹配都可能涉及回溯与动态分配，比手写解析慢一到两个数量级；模式里嵌套量词（如 `(a+)+`）遇到刻意构造的输入会指数级回溯。规则简单就手写；规则复杂但可信、调用不频繁再用 `regex`；高吞吐场景换 RE2 / PCRE2，或采用编译期正则方案。

### 示例 4：`mt19937` + 分布，以及为什么不用 `rand()`

```cpp
#include <cstdlib>
#include <iostream>
#include <map>
#include <random>
#include <string>

int main() {
    // 1) 播种：从 random_device 取多个值，再交给 seed_seq 充分混合
    std::random_device rd;
    std::seed_seq seq{rd(), rd(), rd(), rd()};
    std::mt19937 gen(seq);

    // 2) 分布负责区间与边界语义
    std::uniform_int_distribution<int> dice(1, 6);          // 闭区间 [1, 6]
    std::map<int, int> hist;
    for (int i = 0; i < 60000; ++i) ++hist[dice(gen)];
    for (const auto& [face, count] : hist)
        std::cout << face << ' ' << std::string(count / 600, '#') << '\n';

    // 3) 分布与引擎都不是线程安全的：每线程一个引擎
    thread_local std::mt19937 tlsGen{std::random_device{}()};
    std::cout << tlsGen() << '\n';

    // 4) 固定种子时引擎输出跨平台一致（分布算法则不保证一致）
    std::mt19937 fixed(42);
    std::cout << dice(fixed) << '\n';

    // 5) rand() 弃用原因：RAND_MAX 可能仅 32767、全局状态、% n 有取模偏差
    std::srand(42);
    std::cout << "rand dice=" << std::rand() % 6 + 1 << '\n';
    //    需要不可预测（口令、令牌）时用 OS 的 CSPRNG，
    //    而不是 random_device —— 某些实现上它可能退化为确定性序列
}
```

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用 `system_clock` 测耗时 | 墙钟可能被 NTP 校正或用户修改，出现负数间隔 | 测间隔一律用 `steady_clock` |
| 把 `high_resolution_clock` 当单调钟 | 它在部分实现里就是 `system_clock` | 只用于「分辨率最高」的场景，计时仍用 `steady_clock` |
| 直接比较不同单位的 `duration` | 类型不同，隐式转换可能截断 | 先 `duration_cast`；需要精确舍入用 `floor` / `round` |
| 热路径上用 `std::regex` | 回溯实现慢，构造开销大 | 手写解析、预编译缓存，或换 RE2 / PCRE2 |
| 用不可信输入构造正则 | 嵌套量词触发灾难性回溯（ReDoS） | 限制输入长度、避免嵌套量词、校验放在隔离环境 |
| `rand() % n` 造区间随机数 | 取模偏差、`RAND_MAX` 小、全局状态 | `std::uniform_int_distribution` + `mt19937` |
| 多线程共享引擎 / 分布 | 两者都有内部状态，数据竞争 | 每线程 `thread_local` 引擎，或加锁 |
| 默认构造 `random_device` 就以为安全 | 某些实现确定性（`entropy() == 0`） | 安全场景用 OS 提供的 CSPRNG 接口 |
| 假设分布结果跨实现一致 | 引擎输出有标准规定，分布算法没有 | 可复现性要求高时自己实现映射，或锁定工具链 |

## 六、与其他主题的关系

- **前置**：[string、string_view](../string、string_view/README.md)——正则的操作对象是字符串，时间与随机数最终也常格式化成字符串。
- **前置**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——chrono 类型的值语义、运算符重载与不可变设计。
- **延伸**：[流与文件操作](../流与文件操作/README.md)——`put_time` 与 `std::format` 负责把时间输出到流或字符串，日志时间戳是典型组合。
- **延伸**：[filesystem 文件系统库](../filesystem%20文件系统库/README.md)——`last_write_time` 返回 `file_time_type`，与 chrono 类型相互配合。
- **延伸**：[第 8 章 并发与多线程](../../8.%20并发与多线程/README.md)——用 `steady_clock` 做超时等待、每线程独立随机引擎。
- **延伸**：[第 10 章 性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——基准计时、计时精度与噪声、正则性能剖析。

## 七、自测与面试追问

1. `system_clock`、`steady_clock`、`high_resolution_clock` 的语义差异是什么？各自适合什么用途？
2. `duration` 的类型参数是什么？`duration_cast` 与 C++17 的 `floor` / `round` 有什么区别？
3. 为什么 C++20 之前 `time_t` 与 `tm` 的用法容易出错？`localtime` 的线程安全问题如何解决？
4. `regex_match` 和 `regex_search` 的区别？捕获组与 `$1` 在 `regex_replace` 中如何工作？
5. 为什么说 `std::regex` 性能差？什么情况下可以接受它，什么情况下必须换方案？
6. `mt19937` 与 `uniform_int_distribution` 各自负责什么？为什么分布结果不能假设跨实现一致？
7. `rand()` / `srand()` 有哪些具体缺陷？如何用 `<random>` 正确替代？
8. 多线程程序里应该怎样使用随机数引擎？为什么共享引擎是错的？
