> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 单元测试：GoogleTest、Catch2

## 一、定位与解决的问题

单元测试是用代码验证代码：为每个可独立测试的单元（函数、类、模块）写一段自动执行的程序，断言它在给定输入下产生预期输出。它替代的是「改完代码手工点一遍界面 / 临时打印几行验证」这种做法。核心价值不是「证明代码正确」（测试无法穷举输入），而是**建立一个可重复执行、秒级反馈的回归网**：任何一次修改破坏已有行为，测试立刻变红，并且直接指到出问题的函数。

从工程视角看，单元测试还改变设计。写不出测试的代码往往是「耦合太重」的代码——依赖全局状态、在构造函数里连数据库、逻辑与 IO 搅在一起。为了可测，你被迫依赖注入、面向接口、纯函数化；这种「测试压力」是单元测试最容易被低估的收益。同时，测试本身就是可执行的规格文档：命名清晰的用例比注释更不容易过期。

需要划清边界：单元测试只覆盖单个组件的行为，**不能替代**集成测试（多组件协作）、端到端测试（真实环境）与人工探索测试。它也不适合测第三方库、标准库实现细节或 UI 布局。合理的结构是测试金字塔：大量快速的单元测试在底层，少量集成/端到端测试在顶层。追求「单元测试覆盖率 100%」通常是自我欺骗——覆盖率只说明代码被执行过，不说明断言写对了。

工具层面，GoogleTest（gtest）是工业界事实标准，配套 gmock 解决依赖隔离；Catch2 以单头文件（v2）/ 单库（v3）、自然语言断言和 SECTION 就地展开著称，适合小项目与快速起步。两者都通过 CTest 统一接入 CI，差异主要在断言风格与生态。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 测试用例（test case） | 一个最小的、验证单一行为的检查单元 | 一个用例只断言一个行为，失败信息才可定位 |
| 断言（assertion） | 对实际值与预期值的比较 | 断言失败必须携带「期望 vs 实际」，否则等于没测 |
| `EXPECT_*` / `ASSERT_*` | 非致命断言 / 致命断言 | `ASSERT_*` 失败立即 `return`，用于保护后续代码的前置条件 |
| 测试夹具（fixture） | `TEST_F` 使用的类，`SetUp`/`TearDown` 做用例级准备与清理 | 每个 `TEST_F` 都新建夹具对象，用例之间天然隔离 |
| 参数化测试 | `TEST_P` + `INSTANTIATE_TEST_SUITE_P`，同一逻辑跑多组数据 | 数据驱动，新增用例只加一行数据；`TYPED_TEST` 是类型参数化 |
| 测试替身（test double） | 用假对象替代真实依赖（stub / fake / mock） | mock 关注「交互是否发生」，stub 关注「返回什么」 |
| gmock | Google 的 mock 框架，`MOCK_METHOD` 生成 mock 方法 | `EXPECT_CALL` 声明期望：调用次数、参数匹配、返回值 |
| CTest 与测试发现 | CMake 的测试驱动层；`*_discover_tests` 构建后自动枚举用例 | `ctest` 统一跑 gtest、Catch2、脚本测试；每个用例是独立 CTest 项 |
| 覆盖率（coverage） | 行/分支/函数被执行的比例 | 用来发现「完全没测到的盲区」，不能当作质量指标 |
| 死亡测试（death test） | `EXPECT_DEATH` 验证进程以预期方式崩溃 | 测 `assert`、段错误路径；与 sanitizer 配合使用 |
| 测试金字塔 | 单元测试多而快，集成测试少而慢，端到端更少 | 越靠底层反馈越快、定位越准，应占测试量的大头 |

## 三、语法速查

```cpp
// ===== GoogleTest 断言：EXPECT 非致命（失败继续）/ ASSERT 致命（失败返回）=====
EXPECT_EQ(a, b);  EXPECT_NE(a, b);  EXPECT_LT(a, b);  EXPECT_GE(a, b);
EXPECT_TRUE(cond);  EXPECT_FALSE(cond);  EXPECT_NEAR(a, b, eps);   // 浮点
EXPECT_THROW(stmt, Exc);  EXPECT_NO_THROW(stmt);
EXPECT_STREQ(cstr1, cstr2);   // 比较 C 字符串内容

// ===== 测试结构：TEST / TEST_F（夹具，每个用例新建对象）/ TEST_P（参数化）=====
TEST(SuiteName, CaseName) { /* ... */ }
TEST_F(FixtureClass, CaseName) { /* ... */ }
TEST_P(ParamFixture, CaseName) { auto p = GetParam(); /* ... */ }
INSTANTIATE_TEST_SUITE_P(Prefix, ParamFixture, ::testing::Values(...));
TYPED_TEST(TypedSuite, CaseName) { /* TypeParam 当类型使用 */ }
SetUp() / TearDown()                    // 每个 TEST_F 前后各一次
SetUpTestSuite() / TearDownTestSuite()  // 每个套件前后各一次（static）

// ===== Catch2 断言 =====
REQUIRE(expr);                    // 失败终止当前用例
CHECK(expr);                      // 失败继续执行
REQUIRE_THROWS_AS(stmt, Exc);     // 期望抛指定异常
REQUIRE_THROWS_WITH(stmt, "msg"); // 期望异常消息匹配
REQUIRE(0.1 + 0.2 == Catch::Approx(0.3));   // 浮点用 Approx
```

```cmake
# CMakeLists.txt：把两种测试框架接进构建与 CTest
enable_testing()
find_package(GTest CONFIG REQUIRED)      # 或 add_subdirectory(third_party/googletest)
find_package(Catch2 3 CONFIG REQUIRED)
add_executable(gtest_demo tests/test_stack.cpp)
target_link_libraries(gtest_demo PRIVATE stack_lib GTest::gtest_main)
add_executable(catch_demo tests/test_stack_catch.cpp)
target_link_libraries(catch_demo PRIVATE stack_lib Catch2::Catch2WithMain)
include(GoogleTest)
include(Catch)
gtest_discover_tests(gtest_demo)   # 每个 TEST 注册为独立 ctest 用例
catch_discover_tests(catch_demo)
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build -j
ctest --test-dir build --output-on-failure   # 失败时打印测试输出
ctest --test-dir build -R StackTest -V       # 只跑匹配用例
# 覆盖率（GCC/Clang）：-O0 编译插桩，跑完汇总
cmake -S . -B build-cov -DCMAKE_CXX_FLAGS="--coverage -O0 -g" && cmake --build build-cov -j
ctest --test-dir build-cov && gcovr -r . --filter src/ --html-details coverage.html
```

## 四、代码示例

### 示例 1：gtest 最小闭环（`TEST` 与断言）

```cpp
// stack.hpp —— 被测代码
#include <cstddef>
#include <stdexcept>
#include <vector>

class Stack {
public:
    void push(int v) { data_.push_back(v); }
    int pop() {
        if (data_.empty()) throw std::underflow_error("empty");
        auto v = data_.back(); data_.pop_back(); return v;
    }
    bool empty() const { return data_.empty(); }
    std::size_t size() const { return data_.size(); }
private:
    std::vector<int> data_;
};
// tests/test_stack.cpp
#include <gtest/gtest.h>
#include "stack.hpp"

TEST(StackTest, NewStackIsEmpty) {
    Stack s;
    EXPECT_TRUE(s.empty());
    EXPECT_EQ(s.size(), 0u);
}

TEST(StackTest, PopOnEmptyThrows) {
    Stack s;
    ASSERT_TRUE(s.empty());              // 前置条件用 ASSERT
    EXPECT_THROW(s.pop(), std::underflow_error);
}
```

**要点**：断言失败会打印文件、行号、期望值与实际值；`EXPECT_*` 失败只标记用例失败，`ASSERT_*` 失败还会从当前函数返回。凡是「后续代码依赖这一条件成立」的检查都必须用 `ASSERT_*`，否则可能拿着空容器继续跑，把一条清晰失败变成一堆连锁噪音。

### 示例 2：测试夹具 `TEST_F`

```cpp
#include <gtest/gtest.h>
#include "stack.hpp"
class StackFixture : public ::testing::Test {
protected:
    void SetUp() override { s_.push(1); s_.push(2); }   // 每个 TEST_F 执行前
    Stack s_;
};

TEST_F(StackFixture, PopsInLifoOrder) {
    EXPECT_EQ(s_.pop(), 2);
    EXPECT_EQ(s_.pop(), 1);
    EXPECT_TRUE(s_.empty());
}
TEST_F(StackFixture, EachTestGetsFreshFixture) {
    EXPECT_EQ(s_.size(), 2u);      // 上个用例弹空不影响这里
}
```

**要点**：夹具对象对每个用例都重新构造，`SetUp` 相当于用例的「前置条件」，RAII 成员不需要在 `TearDown` 里手动清理。共享资源（数据库连接、临时目录）放 `SetUpTestSuite` 并在 `TearDownTestSuite` 释放，可省掉重复初始化，但会牺牲用例间隔离，慎用。

### 示例 3：参数化测试 `TEST_P`

```cpp
#include <gtest/gtest.h>
#include <cmath>

struct PowCase { int base; int exp; int want; };
class PowTest : public ::testing::TestWithParam<PowCase> {};

TEST_P(PowTest, MatchesExpected) {
    const auto& c = GetParam();
    EXPECT_EQ(static_cast<int>(std::pow(c.base, c.exp)), c.want);
}

INSTANTIATE_TEST_SUITE_P(
    IntegerCases, PowTest,
    ::testing::Values(PowCase{2, 3, 8}, PowCase{3, 2, 9}, PowCase{5, 0, 1}));
```

**要点**：参数化把「同一逻辑、多组数据」的重复用例压成一份代码，用例名会自动带上参数下标（如 `IntegerCases/PowTest.MatchesExpected/2`），CI 里失败能直接定位到哪组数据。数据规模大时改用 `ValuesIn` 配合容器，或用 `testing::Range` / `Combine`。

### 示例 4：gmock 隔离外部依赖

```cpp
#include <gmock/gmock.h>
#include <cstdint>

class Clock {
public:
    virtual ~Clock() = default;
    virtual std::int64_t NowMs() const = 0;
};

class MockClock : public Clock {
public:
    MOCK_METHOD(std::int64_t, NowMs, (), (const, override));
};
// 被测逻辑只依赖接口，测试中可注入假时钟
std::int64_t Elapsed(const Clock& c, std::int64_t start) {
    return c.NowMs() - start;
}

TEST(ClockTest, ComputesElapsed) {
    MockClock clock;
    // 期望 NowMs 恰好被调用一次，返回 1500（EXPECT_CALL 默认 Times(1)）
    EXPECT_CALL(clock, NowMs()).WillOnce(::testing::Return(1500));
    EXPECT_EQ(Elapsed(clock, 1000), 500);
}
```

**要点**：mock 用来**验证交互**（是否按约定调用了依赖），stub 用来**提供返回值**。不要用 mock 替代所有依赖——对简单的数据对象用 fake（手写假实现）更省事；`EXPECT_CALL` 过度会让测试绑死在实现细节上。

### 示例 5：Catch2 的 `TEST_CASE` 与 `SECTION`

```cpp
// tests/test_stack_catch.cpp —— Catch2 v3，链接 Catch2::Catch2WithMain 提供 main
#include <catch2/catch_test_macros.hpp>
#include "stack.hpp"
TEST_CASE("Stack 的 LIFO 行为", "[stack]") {
    Stack s;
    REQUIRE(s.empty());              // 失败立即终止，后续不再执行
    SECTION("连续压栈后逆序弹出") {   // 每个 SECTION 从 TEST_CASE 开头重新执行
        s.push(1); s.push(2);
        REQUIRE(s.pop() == 2);
        REQUIRE(s.pop() == 1);
    }
    SECTION("空栈弹出抛异常") {
        REQUIRE_THROWS_AS(s.pop(), std::underflow_error);
    }
}
```

**要点**：`SECTION` 不是普通代码块，Catch2 会为每个叶子 `SECTION` 重新跑一遍 `TEST_CASE` 的前半段，因此准备代码天然复用而状态天然隔离——但这也意味着**每个 SECTION 内必须自己构造所需的初始状态**，不能依赖前一个 SECTION 的副作用。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 测试绑定实现细节 | 断言私有实现、调用顺序、内部计数 | 只测公开接口的「输入 → 可观察输出/交互」，允许内部重构 |
| 用 `EXPECT_*` 检查前置条件 | 条件不成立后继续跑，后续断言连锁崩溃 | 前置条件一律 `ASSERT_*`，把失败收敛到第一处 |
| 测试之间共享可变全局状态 | 单独跑通过、全集跑失败（顺序依赖） | 每个用例自建夹具；必要共享数据只读或按套件隔离 |
| 依赖真实时间/网络/文件系统/随机数 | 结果不确定，产生 flaky 测试 | 注入 `Clock` 等接口；固定随机种子；临时目录用 RAII 清理 |
| 浮点用 `==` 比较 | 二进制表示与运算误差 | gtest 用 `EXPECT_NEAR`/`EXPECT_FLOAT_EQ`，Catch2 用 `Approx` |
| 一个用例断言十几个点 | 首个失败掩盖后续，定位成本高 | 一个用例一个行为；相关断言用 fixture + 多个 `TEST_F` |
| 追求覆盖率数字 | 覆盖到了但没断言，测试形同虚设 | 用覆盖率找「完全没测的分支」，断言质量优先 |
| 测试里复制被测逻辑 | 两边同时写错则测试恒通过 | 预期值用字面量/手算，不要照抄实现公式 |

## 六、与其他主题的关系

- **前置**：[CMake、Makefile](../CMake、Makefile/README.md)——用 `add_executable` 建测试 target、`enable_testing`/`add_test` 接入 CTest。
- **前置**：[编译链接过程、头文件与源文件](../编译链接过程、头文件与源文件/README.md)——测试同样要过编译链接，头文件与定义缺失的报错一模一样。
- **延伸**：[内存检查：Valgrind、AddressSanitizer](../内存检查：Valgrind、AddressSanitizer/README.md)——用 ASan 构建跑测试，一次同时暴露内存错误与断言失败；死亡测试也依赖进程崩溃行为。
- **延伸**：[代码规范、版本控制 Git](../代码规范、版本控制%20Git/README.md)——测试是 CI 门禁的执行体，提交前的 `ctest` 是最低质量线。
- **跨章**：[第 4 章 标准库与 STL](../../4.%20标准库与%20STL/README.md)｜[第 7 章 异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——容器边界条件与异常路径是单元测试的高频素材。

## 七、自测与面试追问

1. `EXPECT_*` 与 `ASSERT_*` 的行为差异是什么？举一个「必须用 `ASSERT_*` 否则会崩溃」的场景。
2. 单元测试应该测「行为」还是「实现」？什么样的测试会在一次无害重构后大面积失败，如何避免？
3. `TEST_F` 中夹具对象的构造、`SetUp`、`TearDown`、析构的先后顺序是什么？`SetUpTestSuite` 与 `SetUp` 有何区别？
4. 参数化测试解决了什么问题？它与「在测试体里写 for 循环」相比，失败信息与用例隔离上有何优势？
5. mock 与 stub 的区别是什么？`EXPECT_CALL(...).Times(2)` 在调用次数为 0 或 3 时分别会发生什么？
6. Catch2 的 `SECTION` 为什么能让每个分支都获得干净的初始状态？这对 `TEST_CASE` 内的代码写法提出了什么要求？
7. 覆盖率 100% 是否等价于「没有 bug」？如何测试「会 abort / 段错误」的代码？死亡测试与 ASan 同时开启要注意什么？
