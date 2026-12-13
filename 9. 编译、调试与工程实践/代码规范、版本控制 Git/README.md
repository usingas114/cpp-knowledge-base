> 所属章节：[9. 编译、调试与工程实践](../README.md)｜[返回知识库总目录](../../README.md)

# 代码规范、版本控制 Git

## 一、定位与解决的问题

工程实践里有两件看起来「不产出功能」却决定项目寿命的事：**代码规范**回答「这份代码怎么读、怎么改才不容易出错」，**版本控制**回答「这次改动改了什么、为什么改、能不能安全回退」。前者让多人写出的代码像一个人写的，后者让每一次变更都可追溯、可合并、可撤销。两者合在一起，才构成「团队能持续交付」的基础。

代码规范的价值不在审美。统一格式可以把 Code Review 的注意力从「空格几个、括号换不换行」转移到逻辑正确性上；几条硬性约束（`const` 正确性、RAII、禁止裸 `new`、明确 `noexcept`）则直接消灭一整类缺陷：资源泄漏、悬空指针、异常路径下状态不一致。规范要**可执行**才有意义：光写在文档里没人检查，必然退化。落地手段是 clang-format 管格式、clang-tidy 管语义告警、CI 与 pre-commit 做门禁。

Git 是分布式版本控制：每个克隆都是完整仓库，提交（commit）是内容寻址的不可变快照，分支只是指向提交的可移动指针。这个模型解释了 Git 绝大多数「反直觉」行为——为什么 `checkout` 能瞬间切分支（只改指针和文件）、为什么 `rebase` 会改写提交哈希（重新生成提交对象）、为什么 `reset --hard` 丢掉的提交还能用 `reflog` 找回（对象仍在，只是没有引用指向它）。

把两者放在同一主题，是因为它们共享同一套协作前提：**小步、可读、可回滚的变更**。规范让单次变更容易读懂，Git 工作流（短命特性分支、线性历史、清晰的提交信息）让单次变更容易审阅与回退。反过来，格式混乱 + 巨型提交，是 Review 质量崩塌最常见的组合。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 命名约定 | 类型 `PascalCase`、函数/变量 `snake_case`、成员 `name_`、常量 `kName` | 名字要表达意图；团队统一比选哪种风格更重要 |
| 头文件顺序 | 对应头文件 → C 系统头 → C++ 标准库 → 第三方 → 项目内 | 自身头文件放第一，能暴露「本文件漏包含依赖」 |
| `const` 正确性 | 不修改的成员函数、引用参数、局部变量都标 `const` | 让编译器帮你检查；`const` 成员函数可被 `const` 对象调用 |
| RAII 与所有权 | 资源生命周期绑定对象生命周期，析构自动释放 | 不写裸 `new`/`delete`/`fopen`；用 `vector`、`unique_ptr`、`lock_guard` |
| 异常规范 `noexcept` | 承诺不抛异常，用于移动构造/析构/简单访问器 | 谎报 `noexcept` 会直接 `std::terminate`；析构函数默认 `noexcept` |
| clang-format | 基于配置自动格式化，消除风格争论 | 配置入库 `.clang-format`；CI 用 `--dry-run --Werror` 卡住不合规提交 |
| clang-tidy | 基于 AST 的静态检查与现代化改写 | 需要 `compile_commands.json`；`bugprone-*`/`performance-*` 收益最高 |
| Code Review | 合并前的同行审查 | 关注正确性、边界、错误处理、测试、接口；格式交给工具 |
| Git 提交（commit） | 指向一棵文件树快照的不可变对象 | 哈希由内容决定；提交应原子、可独立回退 |
| 分支（branch）与引用 | 指向提交的可移动指针；`HEAD` 指向当前分支 | 分支几乎零成本，鼓励短命特性分支 |
| merge vs rebase | merge 生成合并提交保留分支拓扑；rebase 把提交逐个重放到新基底 | **不要 rebase 已共享的分支**，否则队友历史分叉 |
| remote 与 push/fetch | 远程仓库是另一个完整仓库；`push` 上传、`fetch` 下载不变更工作区 | `pull` = `fetch` + `merge`/`rebase`；推荐 `pull --rebase` |
| `.gitignore` | 声明不纳入版本控制的路径模式 | 只对**未跟踪**文件生效；已跟踪文件要先 `git rm --cached` |
| Git LFS | 把大文件存到独立存储，仓库里只留指针 | 二进制/设计稿/模型权重用 LFS，否则历史永久膨胀 |
| `reflog` 与恢复 | 本地记录 HEAD 与分支的移动历史（默认 90 天） | `reset --hard`、误删分支后用它找回提交；比任何「后悔药」都可靠 |

## 三、语法速查

```yaml
# .clang-format —— 可直接入库的最小落地模板
BasedOnStyle: Google
Language: Cpp
Standard: c++17
IndentWidth: 4
ColumnLimit: 100
PointerAlignment: Left          # int* p; 而不是 int *p;
SortIncludes: CaseSensitive
IncludeBlocks: Regroup          # 按类别空行分组
DerivePointerAlignment: false
```

```yaml
# .clang-tidy —— 先开高收益组，再按团队情况逐条豁免
Checks: >
  bugprone-*,
  performance-*,
  modernize-*,
  readability-*,
  -modernize-use-trailing-return-type,
  -readability-identifier-length
WarningsAsErrors: 'bugprone-*,performance-*'
HeaderFilterRegex: 'src/.*'
FormatStyle: file
```

```bash
# ===== 格式化与静态检查 =====
clang-format -i src/*.cpp include/*.hpp        # 就地格式化
clang-format --dry-run --Werror src/*.cpp      # CI 检查：不合规即失败
cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
clang-tidy -p build src/main.cpp               # 需要 compile_commands.json

# ===== 日常 Git =====
git init
git clone <url> && cd <repo>
git status -sb                                 # 简洁状态 + 分支
git add -p                                     # 分块暂存，提交粒度更干净
git commit -m "feat(api): 增加按 ID 查询用户"
git switch -c feature/user-api                 # 新建并切换分支（等价 checkout -b）
git fetch --prune && git pull --rebase         # 拉取并变基，保持线性历史
git merge --no-ff feature/user-api             # 合并特性分支，保留合并点
git log --oneline --graph --decorate -20
git push -u origin feature/user-api
```

```gitignore
# 构建产物
build/  out/  cmake-build-*/  *.o  *.obj  *.a  *.lib  *.so  *.dll  *.exe
# IDE 与本机配置
.vs/  .vscode/  .idea/  *.user  compile_commands.json
# 日志、密钥、本地环境
*.log  .env  *.local
```

## 四、代码示例

### 示例 1：规范前后对比（const / explicit / RAII / noexcept）

```cpp
#include <cstddef>
#include <vector>

// 反例：裸 new 与 new[]/delete 不配对、无 const、隐式转换、异常不安全
class BadBuffer {
public:
    BadBuffer(int size) { data_ = new char[size]; }  // size <= 0 怎么办？
    ~BadBuffer() { delete data_; }                   // 应为 delete[]，且拷贝会双重释放
    char* get() { return data_; }                    // 暴露内部指针，调用者可越界
private:
    char* data_;
};

// 正例：RAII 持有 + explicit 阻断隐式转换 + const 正确 + noexcept 访问器
class Buffer {
public:
    explicit Buffer(std::size_t size) : data_(size) {}
    std::size_t size() const noexcept { return data_.size(); }
    char& operator[](std::size_t i) { return data_.at(i); }        // 带边界检查
    const char& operator[](std::size_t i) const { return data_.at(i); }
private:
    std::vector<char> data_;   // 不写析构、拷贝、移动：编译器生成的都对
};
```

**要点**：`const` 正确性让「只读对象」能在更多地方使用，也让误修改在编译期暴露；`explicit` 挡住 `Buffer b = 10;` 这类隐式转换；RAII 之后，析构、拷贝、移动由成员自动正确生成，这正是「零规则」（Rule of Zero）。

### 示例 2：把规范检查接进构建与提交

```cmake
# CMakeLists.txt：导出编译数据库供 clang-tidy 使用
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(CLANG_FORMAT NAMES clang-format)
if(CLANG_FORMAT)
  file(GLOB_RECURSE FMT_SOURCES CONFIGURE_DEPENDS src/*.cpp include/*.hpp)
  add_custom_target(format
    COMMAND ${CLANG_FORMAT} -i ${FMT_SOURCES}
    COMMENT "clang-format: 格式化源文件")
endif()
```

```bash
# .git/hooks/pre-commit（chmod +x）——只检查暂存区的 C++ 文件
#!/bin/sh
files=$(git diff --cached --name-only --diff-filter=ACM | grep -E '\.(cpp|hpp|h|cc)$')
[ -z "$files" ] && exit 0
echo "$files" | xargs clang-format --dry-run --Werror || {
  echo "格式检查失败：请运行 clang-format -i 后重新 git add"; exit 1; }
```

**要点**：格式检查必须放在「提交前 + CI」两个位置——钩子可以被 `--no-verify` 绕过，CI 才是最终防线。团队统一版本（写进 `README` 或容器镜像）很重要，不同 clang-format 版本对同一配置可能产生不同结果。

### 示例 3：特性分支 + rebase + 冲突解决

```bash
git switch -c feature/user-api
git add -p                                   # 只暂存本次相关的改动
git commit -m "feat(api): 增加按 ID 查询用户"

git fetch origin
git rebase origin/main                       # 把本地提交重放到最新 main 上
# 冲突时：编辑冲突文件中的 <<<<<<< / ======= / >>>>>>> 标记，保留正确结果
git add src/user.cpp
git rebase --continue                        # 继续；git rebase --abort 可整体放弃

git push -u origin feature/user-api          # 首次推送建立跟踪关系
git push --force-with-lease                  # rebase 改写了历史，需强推（仅个人分支）
# 审阅通过后在 main 上合并
git switch main && git pull --ff-only
git merge --no-ff feature/user-api
git branch -d feature/user-api && git push origin --delete feature/user-api
```

**要点**：`--force-with-lease` 比 `--force` 安全：远端若在你 fetch 后又被别人更新，会拒绝覆盖。公共分支（`main`/`develop`）永远不要 rebase 后强推，用 `merge` 或 `revert`。

### 示例 4：误删与误操作恢复

```bash
# 丢弃工作区未暂存的修改（不可恢复，慎用）
git restore src/main.cpp
# 从 HEAD 恢复被误删的文件
git restore --source=HEAD -- src/foo.cpp
# 撤销最近一次本地提交，但保留改动在暂存区
git reset --soft HEAD~1
# reset --hard 丢掉的提交：reflog 里还在
git reflog
git switch -c rescue a1b2c3d
# 已推送的坏提交不能用 reset，用 revert 生成反向提交
git revert <bad-sha>
# .gitignore 对已跟踪文件无效：先停止跟踪再提交
git rm -r --cached build/ && git commit -m "chore: 停止跟踪构建目录"
```

**要点**：`reset` 只动本地引用，`revert` 走正常提交路径（对共享分支安全）。Git 的对象在被垃圾回收前一直存在，`reflog` 是找回误操作的第一入口。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 在公共分支 rebase 后强推 | 提交哈希变化，队友本地历史与远端分叉 | 只在个人特性分支 rebase；共享分支用 `merge`/`revert` |
| 把 `build/`、二进制提交进仓库 | 每次构建产生巨大 diff，历史永久膨胀 | `.gitignore` 先行；已提交则 `git rm -r --cached` |
| 以为加了 `.gitignore` 文件就会从仓库消失 | 忽略规则只作用于未跟踪文件 | 对已跟踪文件执行 `git rm --cached` 并提交 |
| 提交信息写 `fix`、`update` | 无法审计、无法生成变更日志 | 用 Conventional Commits：`type(scope): subject`，正文说明 why |
| 直接向 `main` push | 绕过审阅与 CI，主干随时可能坏 | 特性分支 + Pull Request + 必需检查 |
| 大文件、设计稿直接 `commit` | 历史无法瘦身，`clone` 越来越慢 | Git LFS 管理；密钥/临时文件永不入库 |
| 用 `reset --hard` 处理已共享分支 | 他人随后 `push` 会把旧状态带回，或覆盖别人提交 | 已推送的提交用 `revert` |
| CRLF/LF 不统一 | 只改一个换行符却整文件显示为改动 | `.gitattributes` 配 `* text=auto eol=lf` |
| 规范只写在文档里 | 没有工具与门禁，规范必然退化 | clang-format 入 CI、clang-tidy 卡告警、pre-commit 检查 |
| 一次提交混合多种改动 | Review 与回滚都困难 | `git add -p` 拆成原子提交，一个提交只做一件事 |

## 六、与其他主题的关系

- **前置**：[CMake、Makefile](../CMake、Makefile/README.md)——编译选项、`CMAKE_EXPORT_COMPILE_COMMANDS` 与 format/tidy 的接入方式。
- **前置**：[编译链接过程、头文件与源文件](../编译链接过程、头文件与源文件/README.md)——头文件顺序、include guard 与规范中的头文件纪律直接相关。
- **延伸**：[单元测试：GoogleTest、Catch2](../单元测试：GoogleTest、Catch2/README.md)——测试是 CI 门禁的执行体，提交规范与测试门禁一起保证主干可用。
- **延伸**：[ABI、符号、链接错误排查](../ABI、符号、链接错误排查/README.md)——库接口的版本化、可见性与 `extern "C"` 约定属于「接口规范」的一部分。
- **跨章**：[第 2 章 面向对象编程](../../2.%20面向对象编程/README.md)——RAII、封装与 `const` 成员函数是规范条款的语言基础。
- **跨章**：[第 3 章 内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——「禁止裸 `new`」的完整理由与所有权模型。

## 七、自测与面试追问

1. 为什么说代码规范应该「可执行」？clang-format 与 clang-tidy 各自覆盖规范的哪一部分，边界在哪？
2. `const` 正确性的具体收益有哪些？为什么 `const` 成员函数不能修改成员，`mutable` 又是做什么的？
3. Rule of Zero 与 Rule of Five 分别适用于什么场景？为什么「不用裸 `new`」能同时改善异常安全？
4. Git 的提交为什么是「不可变快照」而不是「差异列表」？这如何解释分支切换的廉价与 rebase 的哈希变化？
5. `git merge` 与 `git rebase` 的取舍标准是什么？为什么「不要 rebase 已推送的公共分支」？
6. `git reset`、`git revert`、`git restore` 三者的作用对象与适用场景分别是什么？
7. 误执行 `git reset --hard` 之后如何找回提交？`reflog` 能保留多久，什么情况下会失效？
8. 一个 30 行的特性改动，如何把它拆成多个可独立回退的提交？`git add -p` 在什么时机使用？
