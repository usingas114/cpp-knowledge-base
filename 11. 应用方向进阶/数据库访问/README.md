> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 数据库访问

## 一、定位与解决的问题

数据库访问解决的是「程序如何可靠地持久化与查询数据」。绝大多数 C++ 程序扮演的是**数据库客户端**：把事务、并发控制、崩溃恢复、查询优化交给数据库内核（PostgreSQL、MySQL、SQLite），应用侧只负责建立连接、发送 SQL、处理结果与错误。少数场景（存储引擎、时序数据库）会用 C++ 自己实现内核，但那是另一个层次的话题。

C++ 没有标准的数据库接口，这是与其他语言最大的区别：Java 有 JDBC，Go 有 `database/sql`，C++ 只有按厂商或社区分裂的库——原生 C API（`libpq`、`mysqlclient`、`sqlite3`）、ODBC、封装库（`libpqxx`、`soci`）、查询构建器（`sqlpp11`）与 ORM（ODB）。选型的核心不是「哪个语法好看」，而是**连接管理、事务边界、错误映射**这三件事谁帮你做对了。前置知识：SQL 基础、RAII（第 3 章）、并发（连接池必然多线程）、第 7 章的错误处理。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 关系模型与 SQL | 表、行、列、约束、索引 | 主键唯一标识行；索引加速查询但拖慢写入 |
| 连接 connection | 客户端与数据库的网络会话 | 有状态、开销大，不能每次查询新建 |
| 预处理语句 | 服务端编译好的参数化 SQL | `?`/`$1` 占位，一次编译多次执行 |
| 参数绑定 | 把值作为参数传入而非拼进 SQL 文本 | 防 SQL 注入的根本手段，还能复用执行计划 |
| 事务 | 一组操作的原子边界（ACID） | `BEGIN`/`COMMIT`/`ROLLBACK`，异常路径必须回滚 |
| 隔离级别 | 读已提交、可重复读、串行化等 | 级别越高并发越差，要按业务选择 |
| 死锁与重试 | 两个事务互相等待资源 | 检测到死锁应回滚后整体重试（带退避） |
| 连接池 | 复用固定数量的连接 | 池大小按「数据库上限 ÷ 实例数」倒推 |
| SQLite | 嵌入式单文件数据库 | 零配置、进程内；写并发弱，靠 WAL + `busy_timeout` |
| Redis | 内存键值库 | 缓存、计数、分布式锁；不是持久化真相源 |
| LevelDB / RocksDB | 嵌入式 LSM 存储引擎 | 高写入吞吐，无 SQL，需自己设计键空间 |
| ORM / 查询构建器 | 表映射成对象或类型安全表达式 | 提升效率，但可能隐藏 N+1 与 SQL 失控 |

## 三、语法速查

```sql
-- 建表、参数化、事务、分页
CREATE TABLE IF NOT EXISTS note (
    id    INTEGER PRIMARY KEY,
    body  TEXT NOT NULL,
    ctime INTEGER NOT NULL
);
INSERT INTO note(body, ctime) VALUES (?, ?);          -- 占位符由客户端绑定
SELECT id, body FROM note WHERE ctime > ? ORDER BY id LIMIT 100;
BEGIN IMMEDIATE;   -- 立即拿写锁，避免升级锁时死锁（SQLite 常用）
COMMIT;            -- 失败时要 ROLLBACK 或重试整个事务
ROLLBACK;
EXPLAIN QUERY PLAN SELECT * FROM note WHERE ctime > 0;  -- 检查是否走索引
```

```cpp
// 各库调用形状相似：打开 → prepare → bind → step → 取结果 → finalize
sqlite3* db = nullptr;
sqlite3_open("app.db", &db);                       // 失败也要 close
sqlite3_busy_timeout(db, 3000);                    // 写锁最多等 3s
sqlite3_exec(db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);

sqlite3_stmt* st = nullptr;
sqlite3_prepare_v2(db, "SELECT id FROM note WHERE ctime > ?", -1, &st, nullptr);
sqlite3_bind_int64(st, 1, 1700000000);
while (sqlite3_step(st) == SQLITE_ROW) { int id = sqlite3_column_int(st, 0); }
sqlite3_finalize(st);                              // 每条语句必须 finalize
sqlite3_close(db);

// PostgreSQL 原生 C API（libpq）：PQconnectdb → PQexecParams/PQprepare
// → PQexecPrepared → PQresultStatus → PQclear → PQfinish（结果与连接都要释放）
```

## 四、代码示例

### 示例 1：SQLite 嵌入式读写（完整可编译）

```cpp
#include <sqlite3.h>
#include <cstdio>

int main() {
    sqlite3* db = nullptr;
    if (sqlite3_open("notes.db", &db) != SQLITE_OK) {
        std::fprintf(stderr, "open: %s\n", sqlite3_errmsg(db));
        sqlite3_close(db);                       // 打开失败也要关闭句柄
        return 1;
    }
    sqlite3_busy_timeout(db, 3000);
    sqlite3_exec(db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(db, "CREATE TABLE IF NOT EXISTS note("
                     " id INTEGER PRIMARY KEY, body TEXT NOT NULL);",
                 nullptr, nullptr, nullptr);

    sqlite3_stmt* st = nullptr;
    sqlite3_prepare_v2(db, "INSERT INTO note(body) VALUES(?)", -1, &st, nullptr);
    sqlite3_bind_text(st, 1, "hello, sqlite", -1, SQLITE_TRANSIENT);
    if (sqlite3_step(st) != SQLITE_DONE)         // 写操作返回 SQLITE_DONE
        std::fprintf(stderr, "step: %s\n", sqlite3_errmsg(db));
    sqlite3_finalize(st);

    sqlite3_prepare_v2(db, "SELECT id, body FROM note ORDER BY id", -1, &st, nullptr);
    while (sqlite3_step(st) == SQLITE_ROW) {     // 读操作逐行返回 SQLITE_ROW
        std::printf("%d: %s\n", sqlite3_column_int(st, 0),
                    sqlite3_column_text(st, 1));
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
}
```

**要点**：SQLite 的流程是所有数据库的缩影——打开、准备语句、绑定参数、逐步取行、释放。三个易错点：`prepare` 失败也要 `finalize` 已创建的语句；`step` 用 `SQLITE_ROW`/`SQLITE_DONE` 区分读与写；`close` 在还有未 finalize 语句时返回 `SQLITE_BUSY`，连接不会真正关闭。

### 示例 2：参数化查询与 SQL 注入

```cpp
// 错误示范：拼接用户输入
std::string sql = "SELECT * FROM user WHERE name = '" + name + "'";
// 输入 "x' OR '1'='1" → 返回全表；"x'; DROP TABLE user; --" → 灾难

// 正确做法：值永远走参数绑定，SQL 文本保持常量
sqlite3_stmt* st = nullptr;
sqlite3_prepare_v2(db, "SELECT id, name FROM user WHERE name = ?", -1, &st, nullptr);
sqlite3_bind_text(st, 1, name.c_str(), -1, SQLITE_TRANSIENT);
while (sqlite3_step(st) == SQLITE_ROW) { /* 取列 */ }
sqlite3_finalize(st);
```

**要点**：参数化查询把「SQL 结构」与「数据值」在协议层分开，数据库只把绑定值当字面量，不参与语法解析，注入无从下手。它还能复用执行计划、减少解析开销。表名、列名、`ORDER BY` 方向无法用 `?` 绑定，必须用白名单枚举。

### 示例 3：事务 RAII 守卫

```cpp
#include <sqlite3.h>
#include <stdexcept>

class Transaction {
public:
    explicit Transaction(sqlite3* db) : db_(db) {
        if (sqlite3_exec(db_, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr)
            != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(db_));
    }
    ~Transaction() {
        if (!done_) sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit() {
        if (sqlite3_exec(db_, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK)
            throw std::runtime_error(sqlite3_errmsg(db_));  // 状态不确定
        done_ = true;
    }
private:
    sqlite3* db_;
    bool done_ = false;
};
```

**要点**：事务必须与作用域绑定——正常路径 `commit()`，异常路径析构回滚，否则一次失败就留下长事务锁住行/表。`COMMIT` 本身也可能失败（磁盘满、串行化冲突），此时事务状态不确定，应整体重试并记录日志。`BEGIN IMMEDIATE` 提前拿写锁，避免 SQLite 中「读事务升级写事务」导致的死锁。

### 示例 4：连接池骨架（示意，非完整可编译）

```cpp
template <class Conn>
class ConnectionPool {
public:
    class Lease {                              // RAII：离开作用域归还连接
    public:
        Lease(ConnectionPool& p) : pool_(p), conn_(p.acquire()) {}
        ~Lease() { pool_.release(std::move(conn_)); }
        Conn& operator*() const { return *conn_; }
    private:
        ConnectionPool& pool_;
        std::unique_ptr<Conn> conn_;
    };

private:
    std::unique_ptr<Conn> acquire() {
        std::unique_lock<std::mutex> lk(m_);
        cv_.wait(lk, [this] { return !idle_.empty() || total_ < max_; });
        if (!idle_.empty()) {
            auto c = std::move(idle_.back());
            idle_.pop_back();
            return c;
        }
        ++total_;                              // 慢路径：新建连接
        lk.unlock();
        return factory_();
    }
    void release(std::unique_ptr<Conn> c) {
        { std::lock_guard<std::mutex> lk(m_); idle_.push_back(std::move(c)); }
        cv_.notify_one();
    }
    std::mutex m_;
    std::condition_variable cv_;
    std::vector<std::unique_ptr<Conn>> idle_;
    std::function<std::unique_ptr<Conn>()> factory_;
    std::size_t total_ = 0, max_ = 8;
};
```

**要点**：连接池的核心是「上限 + 阻塞等待 + RAII 归还」。池大小不是越大越好：数据库连接是全局资源，`池大小 × 实例数` 超过数据库 `max_connections` 会直接拒绝连接。归还前应做健康检查（连接是否已被服务端断开），否则会把坏连接放回池中。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 拼接 SQL 字符串 | 用户输入参与语法解析，SQL 注入 | 一律参数绑定；表名列名用白名单 |
| 异常路径不回滚 | 事务未结束，锁持续占用 | RAII 事务守卫，析构回滚 |
| 长事务里做网络/文件 I/O | 锁与快照长期不释放，拖垮并发 | 事务只包数据库操作，远程调用放事务外 |
| 每次请求新建连接 | 握手、认证、TLS 开销大 | 连接池复用，设置获取超时 |
| 一次性加载大结果集 | 百万行全进内存，OOM | 流式游标、分页、`LIMIT`，或分批导出 |
| 忽略 `SQLITE_BUSY` | 并发写时直接失败 | `busy_timeout` + WAL + 写操作串行化 |
| ORM 隐藏 N+1 查询 | 遍历对象时每行触发一次查询 | 开启 SQL 日志，批量预取或手写查询 |

## 六、与其他主题的关系

- **前置**：[异常处理与错误管理](../../7.%20异常处理与错误管理/README.md)——数据库错误要映射成明确异常或错误码，回滚依赖作用域退出。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——连接池、多线程读写与事务隔离建立在锁与条件变量之上。
- **前置**：[内存管理与资源管理](../../3.%20内存管理与资源管理/README.md)——连接、语句、结果集都是必须 RAII 释放的资源。
- **同章**：[分布式与后端服务](../分布式与后端服务/README.md)——后端存储层、缓存与分库分表策略以数据库访问为基础。
- **同章**：[系统编程与 Linux API](../系统编程与%20Linux%20API/README.md)——SQLite 的锁与 WAL 是文件系统行为。
- **延伸**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——索引结构、B+ 树、页缓存决定查询延迟。

## 七、自测与面试追问

1. C++ 访问数据库有哪些方式（原生 C API、ODBC、封装库、ORM）？各自适合什么场景？
2. 参数化查询为什么能防 SQL 注入？它和「手动转义」有什么本质区别？
3. 事务的 ACID 分别指什么？四种隔离级别分别解决哪类异常（脏读、不可重复读、幻读）？
4. 什么是连接池？池大小应该怎么定？获取连接超时应该怎么处理？
5. SQLite 适合哪些场景？WAL 模式解决了什么、又带来了什么限制？
6. 什么是死锁？数据库检测到死锁后通常怎么处理，应用层应如何配合重试？
7. 大结果集查询如何避免内存耗尽？游标、分页、流式读取各有什么取舍？
8. C++ 生态里 ORM 不如 Java/Python 流行的原因是什么？查询构建器能弥补哪些问题？

## 八、入门路线与练手项目

### 学习路径

1. **补 SQL**：把 SELECT/JOIN/GROUP BY/索引/事务过一遍，能在命令行完成增删改查与执行计划分析。
2. **打通嵌入式**：用 SQLite C API 写最小 CRUD，理解 prepare/bind/step/finalize 的生命周期。
3. **补齐正确性**：加入事务守卫、错误处理、`busy_timeout`，故意制造冲突验证回滚。
4. **走向服务化**：换成 PostgreSQL/MySQL 客户端（`libpq` 或 `libpqxx`），实现连接池与重试。
5. **引入缓存**：用 Redis 实现 cache-aside，理解一致性、TTL 与穿透保护。

### 必读 / 必会

- 《SQL 必知必会》或 PostgreSQL 官方教程——SQL 是所有数据库访问的共同语言。
- SQLite 官方文档中 WAL、`busy_timeout`、`PRAGMA` 与线程模式章节——嵌入式场景必读。
- 《数据库系统概念》事务与并发控制章节——理解隔离级别与死锁的底层机制。
- OWASP SQL Injection 指南与目标数据库连接池/超时参数文档——安全与容量底线。

### 练手项目

1. **命令行记账本（易）**：SQLite 存储账目，支持增删改查、按月统计。验收标准：全部 SQL 参数化；导入用事务，中途异常可完整回滚；两个进程同时写不报未处理错误；`EXPLAIN QUERY PLAN` 显示统计查询走索引。
2. **百万行数据导入与查询工具（中）**：CSV → SQLite/PostgreSQL，支持条件查询与聚合。验收标准：分批事务提交且可断点续跑；导入 100 万行耗时与内存可报告；查询走索引并给出 `EXPLAIN` 证据；失败不留下半截数据。
3. **Redis + 数据库缓存层（难）**：读路径 cache-aside，写路径失效缓存，带 TTL 与降级。验收标准：命中率可观测；Redis 宕机时自动回退数据库且不雪崩；缓存与数据库最终一致；压测报告含 P99 延迟对比。
