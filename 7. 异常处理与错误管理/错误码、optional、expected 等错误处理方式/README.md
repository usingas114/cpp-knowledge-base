> 所属章节：[7. 异常处理与错误管理](../README.md)｜[返回知识库总目录](../../README.md)

# 错误码、optional、expected 等错误处理方式

## 一、定位与解决的问题

异常不是错误处理的唯一方式，也不总是合适的方式。当失败**频繁发生、属于正常业务分支**（用户输入不合法、查表未命中），或者运行环境**禁用异常**（嵌入式、内核、实时系统、部分游戏引擎）时，用异常表达错误会带来开销与限制。C++ 因此提供了多种「返回式」错误处理工具：`std::error_code`（携带错误值 + 错误域）、`std::optional`（表示可能没有值）、`std::expected`（C++23，表示值或错误原因，即 Result 模式），以及最朴素的返回码。

关键不是选出「最好的机制」，而是**在不同层使用合适的机制并明确转换边界**：底层系统调用与 C 接口用错误码，跨多个调用层、调用方无法就近处理的失败用异常，业务层可预期失败用 `expected`/`optional`；在模块边界处统一转换，避免同一工程出现多套并行且互不衔接的错误处理。选型错了会表现为两种坏味道：要么各处 `if (ret != 0)` 淹没主逻辑，要么用异常做高频正常分支导致性能骤降。本篇负责「不用异常时怎么表达错误」，异常的传播、异常安全与 `noexcept` 契约见本章其余主题。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| `std::error_code` | 一个整数值 + 一个 `std::error_category*`，表示具体错误 | 轻量、可拷贝、无分配；`if (ec)` 为真表示失败 |
| `std::error_condition` | 可移植的「错误条件」，与具体错误码做等价比较 | 用于跨平台判断「是不是同类错误」 |
| `std::errc` | 标准错误条件枚举（`invalid_argument`、`result_out_of_range` 等） | 通过 `std::make_error_code(errc)` 转成 `error_code` |
| `std::error_category` | 错误域，提供 `name()` 与 `message()` | 必须是全局唯一实例，`error_code` 按 category 地址比较 |
| `std::system_error` | 携带 `error_code` 的异常，派生自 `runtime_error` | 在边界处把错误码「升级」成可抛出的异常 |
| `std::optional<T>` | 「有值 / 没有值」的容器式类型，无错误原因 | 适合查表未命中、可选配置；不要用它表达「为什么失败」 |
| `std::expected<T,E>`（C++23） | 要么是 `T`，要么是 `E`，按值返回错误原因 | Result 模式；`value()`、`error()`、`and_then`、`transform` |
| `std::unexpected<E>` | 构造 `expected` 的错误分支 | `return std::unexpected(Error{...});` |
| Result 模式 | 函数返回值显式携带成功值或错误，调用方必须处理 | 不需要异常、无栈展开开销，错误类型可静态检查 |
| 错误码 API 设计 | 返回值 + 输出参数，或返回 `expected`；`[[nodiscard]]` 防忽略 | 成功用零值/空 `error_code`，失败返回具体域错误 |
| 边界转换 | `errno`/C 返回值 → `error_code`；`error_code` → 异常；异常 → `expected` | 只在模块边界转换一次，内部保持一致 |
| no-exceptions 工程 | `-fno-exceptions`，禁用 `throw` | 依赖 `error_code`/`expected`/断言；STL 配置要一致 |
| 性能特征 | 失败路径：异常昂贵（分配 + 展开）；错误码/`expected` 恒定小成本 | 高频失败场景优先返回式；成功路径异常几乎零成本 |

## 三、语法速查

```cpp
#include <expected>        // C++23
#include <optional>
#include <string_view>
#include <system_error>
#include <vector>
// 1. error_code 与 errc
std::error_code ec = std::make_error_code(std::errc::invalid_argument);
if (ec)                                  // 非零 = 失败
    std::cout << ec.message() << '\n';
// 2. 边界处把错误码升级为异常
if (ec)
    throw std::system_error(ec, "解析配置失败");
// 3. optional：有值 / 没有值（不携带原因）
std::optional<int> findIndex(const std::vector<int>& v, int target);
// 4. expected（C++23）：值或错误原因
std::expected<int, ParseError> parse(std::string_view s);
if (auto r = parse("42")) use(*r); else useError(r.error());
// 5. expected 的链式组合与构造错误
auto doubled = parse(s).transform([](int v) { return v * 2; });
return std::unexpected(ParseError::Empty);
// 6. [[nodiscard]] 防止调用方忽略错误
[[nodiscard]] std::error_code save(const std::string& path) noexcept;
```

## 四、代码示例

### 示例 1：`std::error_code` + `std::errc` 与 system_error 边界

```cpp
#include <charconv>
#include <iostream>
#include <system_error>
#include <string_view>
// 返回值 + 输出参数：接口 noexcept，失败不抛
std::error_code parseInt(std::string_view s, int& out) noexcept {
    if (s.empty())
        return std::make_error_code(std::errc::invalid_argument);
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
    if (ec == std::errc::result_out_of_range)
        return std::make_error_code(std::errc::result_out_of_range);
    if (ec != std::errc{} || ptr != s.data() + s.size())
        return std::make_error_code(std::errc::invalid_argument);
    return {};                                // 成功：空 error_code
}
int main() {
    int value = 0;
    if (auto ec = parseInt("42", value))
        std::cout << "失败: " << ec.message() << '\n';
    else
        std::cout << "成功: " << value << '\n';
    // 边界层：把错误码升级为异常，交给上层统一处理
    try {
        if (auto ec = parseInt("x", value))
            throw std::system_error(ec, "解析用户输入");
    } catch (const std::system_error& e) {
        std::cout << "捕获: " << e.what() << " / code=" << e.code().value() << '\n';
    }
}
```

`std::error_code` 只有「值 + 错误域指针」两个字段，拷贝就是两个机器字，没有堆分配。它适合底层接口和 `noexcept` 边界，但错误**域**被擦除了：调用方拿到一个 `int` 与一个 category，必须理解该域的含义。`std::from_chars` 自身返回 `std::errc`，转成 `error_code` 后才能与其他域统一比较和传递。设计业务错误时，应自定义 `error_category` 单例（函数内 `static` 或 `inline` 变量）、实现 `name()`/`message()`，并在枚举所在命名空间提供 `make_error_code` 与 `std::is_error_code_enum` 特化，这样才能安全地按错误域比较（见语法速查第 3 条）。

### 示例 2：`std::optional` 只表示「可能没有」，不表示「为什么没有」

```cpp
#include <iostream>
#include <optional>
#include <vector>
// 查找下标：未找到是正常结果，不需要原因 → optional
std::optional<std::size_t> findIndex(const std::vector<int>& v, int target) {
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i] == target)
            return i;
    return std::nullopt;
}
int main() {
    std::vector<int> data{10, 20, 30};
    if (auto idx = findIndex(data, 20))
        std::cout << "找到，下标 " << *idx << '\n';
    // 注意：0 是合法下标，不能用 0/-1 表示「未找到」
    std::cout << "兜底值: " << findIndex(data, 99).value_or(0) << '\n';
}
```

`optional` 的价值是消除「用魔法值表示无效」（-1、空指针、空字符串），并把检查强制到类型层面。但它**不携带失败原因**，也不适合热路径中「失败必须被区分并上报」的 API；那种场景用 `expected`。另外 `std::optional<T&>` 是非法的，需要引用语义时用 `T*` 或 `std::reference_wrapper<T>`。

### 示例 3：`std::expected`（C++23）实现 Result 模式

```cpp
#include <charconv>
#include <expected>       // C++23
#include <iostream>
#include <string_view>
#include <system_error>
enum class ParseError { Empty, NotNumber, OutOfRange };
// 成功返回 int，失败返回错误原因；类型系统强制调用方处理
std::expected<int, ParseError> parse(std::string_view s) {
    if (s.empty())
        return std::unexpected(ParseError::Empty);
    int value = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec == std::errc::result_out_of_range)
        return std::unexpected(ParseError::OutOfRange);
    if (ec != std::errc{} || ptr != s.data() + s.size())
        return std::unexpected(ParseError::NotNumber);
    return value;
}
int main() {
    auto r = parse("42");
    if (r)
        std::cout << "解析成功: " << *r << '\n';
    else
        std::cout << "错误码 " << static_cast<int>(r.error()) << '\n';
    // C++23 单子式组合：失败会短路，不需要层层 if
    auto doubled = parse("21").transform([](int v) { return v * 2; });
    if (doubled)
        std::cout << "翻倍: " << *doubled << '\n';
}
```

`expected<T, E>` 的语义是「恰好持有 `T` 或 `E` 之一」，没有动态分配、没有异常；`E` 通常用轻量枚举或小结构体，因为它会放进返回值参与拷贝。它比 `optional` 多出**失败原因**，比错误码多出**类型信息**（编译器能检查错误类型是否被正确匹配）。C++20 及以前可用 `tl::expected` 或自研 `Result<T, E>`。

### 示例 4：在边界处转换异常、错误码与 expected

```cpp
#include <cerrno>
#include <cstdio>
#include <expected>       // C++23
#include <system_error>
// 底层 C API：errno → error_code
std::error_code openFile(const char* path) noexcept {
    if (std::FILE* f = std::fopen(path, "rb")) {
        std::fclose(f);
        return {};
    }
    return std::error_code(errno, std::generic_category());
}
// 中间层：错误码 → 异常（升级为可跨层传播的错误）
int readOrThrow(const char* path) {
    if (auto ec = openFile(path))
        throw std::system_error(ec, "读取失败");
    return 0;
}
// 上层禁用异常：异常 → expected（降级为返回值）
template <class F>
std::expected<int, std::error_code> asExpected(F&& f) noexcept {
    try {
        return f();
    } catch (const std::system_error& e) {
        return std::unexpected(e.code());
    } catch (...) {
        return std::unexpected(std::make_error_code(std::errc::io_error));
    }
}
int main() {
    auto r = asExpected([] { return readOrThrow("/no/such/file"); });
    if (!r)
        std::printf("失败: %s\n", r.error().message().c_str());
}
```

原则是**边界转换、内层统一**：C 接口与系统调用返回 `errno`，封装时立即转成 `error_code`；上层若选择异常模型，就在模块边界用 `std::system_error` 升级；若上层禁用异常，就用 `expected`/`error_code` 降级。转换点越少越好，每层的错误语义（哪些可恢复、哪些应终止）要写在接口注释里。

### 选型矩阵

| 机制 | 适合场景 | 失败路径成本 | 携带原因 |
| --- | --- | --- | --- |
| 异常 | 罕见、跨多层、调用方无法就近处理 | 高（分配异常对象 + 展开栈 + 匹配） | 类型 + 消息 |
| `std::error_code` | 底层接口、系统调用、`noexcept` 边界 | 低（两个机器字） | 值 + 错误域，类型被擦除 |
| `std::optional<T>` | 预期内的「没有值」 | 低 | 无 |
| `std::expected<T,E>` | 业务层可预期失败、需上报原因 | 低（无分配、无展开） | 有，且类型明确 |
| 返回码 + 输出参数 | C 风格 API、极致控制 | 最低 | 有（整数），容易忘记检查 |

性能上要区分成功路径与失败路径：启用异常时，成功路径几乎零额外开销（表驱动模型只增加二进制元数据）；失败路径要分配异常对象、展开栈、做类型匹配，通常比一次错误码返回昂贵数个数量级。`error_code`/`expected`/`optional` 在两条路径上成本基本相同，只需一次分支判断。因此「高频预期失败」优先返回式机制，「罕见且跨层」才用异常——反过来用会分别得到「异常拖慢热点路径」与「错误码淹没业务逻辑」两种反模式。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 用 `optional` 表示失败 | 丢失失败原因，调用方无法诊断/上报 | 需要原因时用 `expected`/`error_code` |
| 用魔法值表示无效（-1、空串） | 合法值可能与魔法值冲突，检查易遗漏 | `optional`/`expected` 把无效状态放进类型 |
| 忽略返回的错误码 | 失败被静默吞掉，问题延迟暴露 | 标 `[[nodiscard]]`，或返回 `expected` 强制处理 |
| `error_code` 与异常混用且无边界 | 错误处理路径分裂，调用方无所适从 | 规定「哪层用哪种」，只在边界转换 |
| 自定义错误域的 category 不是单例 | `error_code` 相等比较依赖地址，判断失效 | 函数内 `static` 或 `inline` 全局唯一实例 |
| `expected` 的 `E` 类型过重 | 每次返回都拷贝大对象，签名耦合 | `E` 用轻量枚举/小结构；重信息用异常或日志 |
| 用异常表达高频正常失败 | 抛出路径昂贵，且打乱控制流 | 预期失败用 `expected`/错误码 |
| 在 `-fno-exceptions` 工程里依赖会抛的 STL 接口 | 编译或运行配置不一致，行为不可预期 | 全工程统一选项，用不抛接口并在边界封闭 |
| 错误码语义不统一（0/负数/枚举混用） | 调用点判断易错 | 统一约定并用强类型包装 |
| 返回错误码但对象处于部分构造状态 | 调用方可能误用无效对象 | 返回 `expected<T,E>` 或明确 out 参数有效性 |

## 六、与其他主题的关系

- **前置**：[try/catch/throw](../try、catch、throw/README.md)——理解异常的传播成本，才能公平比较「为什么不用异常」。
- **前置**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)——`optional`/`variant`/`any`/`tuple` 以及 `string_view` 的用法。
- **前置**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——资源获取失败如何用返回值表达而不泄漏。
- **同章**：[异常安全](../异常安全/README.md)——返回式错误处理同样要保证对象状态可控。
- **同章**：[noexcept](../noexcept/README.md)——`error_code`/`expected` 接口通常配合 `noexcept` 使用。
- **延伸**：[断言与日志](../断言与日志/README.md)——不可恢复的错误与可观测信息的区分。
- **延伸**：[第 9 章 编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——编译选项、测试与错误处理规范。
- **延伸**：[第 11 章 应用方向进阶](../../11.%20应用方向进阶/README.md)——网络/嵌入式/系统编程中的错误码与超时处理。

## 七、自测与面试追问

1. `std::error_code`、`std::error_condition`、`std::errc`、`std::system_error` 四者分别是什么关系？
2. 如何自定义一个错误域？为什么 `error_category` 必须是全局唯一实例？`make_error_code` 该放在哪里？
3. `std::optional` 适合什么场景？它为什么不能表达「为什么失败」？`optional<T&>` 为什么不允许？
4. `std::expected`（C++23）与 `optional`、错误码、异常相比各解决了什么问题？`and_then`/`transform` 的作用是什么？
5. 异常、错误码、`expected` 三者在成功路径与失败路径上的性能差异来源分别是什么？
6. 「边界处转换」具体指什么？C API 的 `errno` 如何接入 C++ 错误模型？
7. 在 `-fno-exceptions` 工程里，STL 与第三方库可能带来哪些隐患？如何组织项目分层？
8. 设计一个网络库的公开 API：哪些函数用异常、哪些用 `expected`/`error_code`？说明你的边界划分。
