> 所属章节：[11. 应用方向进阶](../README.md)｜[返回知识库总目录](../../README.md)

# 分布式与后端服务

## 一、定位与解决的问题

分布式系统要解决的是「一台机器扛不住、不可靠」这两个现实：单机 CPU 与内存有上限，机器会宕机、网络会抖动、机房会断电。于是把系统拆成多个进程/服务部署到多台机器，通过 RPC、消息队列、共享存储协同工作。C++ 在这个领域的角色集中在**性能敏感的基础设施**：API 网关、RPC 框架、推荐/风控计算服务、存储与缓存代理、游戏服务器、行情与交易系统。

与单机程序相比，分布式带来的新问题不是「怎么写代码」，而是**部分失败**：一次调用可能成功、失败、超时、重复到达，而你无法区分「真的失败」与「成功但响应丢了」。因此后端的核心工程能力是超时、重试、幂等、熔断、可观测性这些「对抗不确定性」的手段，C++ 的语言特性只负责把这些机制以低开销的方式实现出来。前置知识：TCP/Socket 与 HTTP 基础（见「网络编程」）、数据库访问、多线程与线程池、Linux 部署与排错（见「系统编程与 Linux API」），建议先能独立写一个并发 TCP 服务，再进入服务化话题。

## 二、核心概念

| 概念 | 说明 | 关键要点 |
| --- | --- | --- |
| 服务化 / 微服务 | 按业务边界拆分独立部署的服务 | 拆分粒度决定运维成本，小团队别过早拆 |
| RPC | 远程过程调用，像调本地函数一样调远程 | 本质是「序列化 + 网络 + 反序列化 + 错误映射」 |
| IDL | 接口定义语言（`.proto`/`.thrift`） | 接口先定义、代码再生成，是跨语言契约 |
| protobuf | 二进制序列化格式 | 字段编号决定兼容性；体积小、解析快、可演进 |
| gRPC | 基于 HTTP/2 的 RPC 框架 | 支持流式、超时、元数据、拦截器；默认 protobuf |
| Thrift | 跨语言 RPC + 序列化框架 | 支持多种传输/协议组合，老系统常见 |
| 服务发现 | 服务实例地址的动态注册与查询 | 注册中心 + 客户端缓存 + 健康检查 |
| 负载均衡 | 把请求分到多个实例 | 轮询、最少连接、一致性哈希（缓存友好） |
| 消息队列 | 异步解耦与削峰（Kafka/RabbitMQ） | 至少一次投递 → 消费端必须幂等 |
| CAP | 一致性、可用性、分区容错不可兼得 | 网络分区必然发生，实际是在 C 与 A 间取舍 |
| 幂等 | 同一请求执行多次与一次效果相同 | 唯一键/去重表 + 状态机约束 |
| 超时 / 重试 / 熔断 / 限流 | 可靠性四件套 | 超时逐层收紧；重试要有上限与退避；熔断保护下游 |
| 可观测性 | 日志、指标、链路追踪 | 统一 trace id 贯穿调用链，否则排障靠猜 |
| 容器化 / 编排 | Docker + Kubernetes | 镜像不可变、健康检查、滚动发布、优雅下线 |

## 三、语法速查

```protobuf
// calc.proto：接口契约（字段编号一旦发布不可复用）
syntax = "proto3";
package calc.v1;

message AddRequest  { int64 a = 1; int64 b = 2; }
message AddResponse { int64 sum = 1; }

service CalcService {
  rpc Add (AddRequest) returns (AddResponse);
}
```

```cpp
// protobuf 序列化：生成代码由 protoc 产生
// protoc --cpp_out=. calc.proto → calc.pb.h / calc.pb.cc
#include "calc.pb.h"
std::string wire;
calc::v1::AddRequest req;
req.set_a(3);
req.set_b(4);
req.SerializeToString(&wire);              // 二进制，紧凑且向前兼容

calc::v1::AddRequest parsed;
parsed.ParseFromString(wire);              // 未知字段会被保留，不破坏旧版本

// gRPC 服务端注册（骨架）
// grpc::ServerBuilder builder;
// builder.AddListeningPort("0.0.0.0:50051", grpc::InsecureServerCredentials());
// builder.RegisterService(&service);
// auto server = builder.BuildAndStart();  server->Wait();
```

```bash
grpcurl -plaintext -d '{"a":1,"b":2}' localhost:50051 calc.v1.CalcService/Add
docker build -t calc:1.0 . && docker run --rm -p 50051:50051 calc:1.0
kubectl get pods -l app=calc          # 查看实例与服务发现状态
```

## 四、代码示例

### 示例 1：protobuf 序列化与向后兼容

```cpp
// 完整片段（需链接 protobuf）：定义见上方 calc.proto
#include "calc.pb.h"
#include <cstdio>
#include <string>

int main() {
    calc::v1::AddRequest req;
    req.set_a(3);
    req.set_b(4);

    std::string wire;
    if (!req.SerializeToString(&wire)) return 1;   // 失败通常是必填字段缺失
    std::printf("wire size = %zu\n", wire.size()); // 远小于等价 JSON

    calc::v1::AddRequest parsed;
    if (!parsed.ParseFromString(wire)) return 1;   // 截断/损坏返回 false
    std::printf("%lld + %lld\n", static_cast<long long>(parsed.a()),
                static_cast<long long>(parsed.b()));
}
```

**要点**：protobuf 的兼容性规则是「字段编号只增不减、不复用、不改类型」：新增字段用新编号，删除字段要 `reserved` 掉编号，旧客户端遇到未知编号会跳过并保留。序列化体积通常是 JSON 的 1/3 到 1/10，解析无需构建 DOM，适合高频 RPC；代价是可读性差，排查需要 `protoc --decode` 或专用工具。

### 示例 2：gRPC 服务实现骨架（示意，非完整可编译）

```cpp
#include <grpcpp/grpcpp.h>
#include "calc.grpc.pb.h"                       // protoc 生成

class CalcServiceImpl final : public calc::v1::CalcService::Service {
public:
    grpc::Status Add(grpc::ServerContext* ctx,
                     const calc::v1::AddRequest* req,
                     calc::v1::AddResponse* resp) override {
        // 优先尊重客户端 deadline，避免为已放弃的请求白干活
        if (ctx->IsCancelled()) return grpc::Status::CANCELLED;

        // 业务失败用非 OK 状态码 + 消息，不要抛异常穿过 RPC 边界
        if (req->a() < 0) {
            return grpc::Status(grpc::StatusCode::INVALID_ARGUMENT, "a 必须非负");
        }
        resp->set_sum(req->a() + req->b());
        return grpc::Status::OK;
    }
};
```

**要点**：gRPC 把「超时」编码在 HTTP/2 的 deadline 里，服务端应主动检查并放弃已过期请求。错误必须映射成 `StatusCode`（`INVALID_ARGUMENT`、`NOT_FOUND`、`DEADLINE_EXCEEDED`、`RESOURCE_EXHAUSTED`），因为客户端只能看到状态码。真实服务还要加拦截器统一做日志、trace id 注入、鉴权与限流。

### 示例 3：熔断器状态机（完整可编译的纯 C++ 核心）

```cpp
#include <chrono>
#include <mutex>

class CircuitBreaker {
public:
    enum class State { Closed, Open, HalfOpen };

    explicit CircuitBreaker(int failure_threshold = 5,
                            std::chrono::seconds cooldown = std::chrono::seconds(10))
        : threshold_(failure_threshold), cooldown_(cooldown) {}

    bool allow() {
        std::lock_guard<std::mutex> lk(m_);
        auto now = std::chrono::steady_clock::now();
        if (state_ == State::Open) {
            if (now < open_until_) return false;      // 冷却期内直接拒绝（快速失败）
            state_ = State::HalfOpen;                 // 冷却结束，放一个探针
        }
        return true;
    }

    void onSuccess() {
        std::lock_guard<std::mutex> lk(m_);
        state_ = State::Closed;
        failures_ = 0;
    }

    void onFailure() {
        std::lock_guard<std::mutex> lk(m_);
        if (++failures_ >= threshold_) {
            state_ = State::Open;
            open_until_ = std::chrono::steady_clock::now() + cooldown_;
        }
    }

private:
    std::mutex m_;
    State state_ = State::Closed;
    int failures_ = 0;
    int threshold_;
    std::chrono::seconds cooldown_;
    std::chrono::steady_clock::time_point open_until_;
};
```

**要点**：熔断器本质是「下游持续失败时快速失败，避免线程和连接被拖死」。`Closed` 正常放行，失败计数达阈值转 `Open`；`Open` 冷却期内直接拒绝，冷却结束转 `HalfOpen` 只放少量探针，成功恢复 `Closed`。阈值、冷却时间必须按下游 SLA 实测调参，否则要么误熔断，要么形同虚设。

### 示例 4：幂等消费（示意，非完整可编译）

```cpp
// 消息至少一次投递，因此消费端必须去重。核心是「唯一键 + 原子插入」
// 1) 客户端/生产者为每个请求生成全局唯一 request_id（UUID 或 业务唯一键）
// 2) 消费时先尝试插入去重表；插入成功才执行业务，业务与去重同事务提交
// 3) 重复消息插入冲突 → 直接返回上次结果，不重复扣款/发货

// SQL 形状（PostgreSQL）：
// INSERT INTO idempotency(key, resp) VALUES($1, NULL)
//   ON CONFLICT (key) DO NOTHING;          -- 影响 0 行 = 已处理
// 若影响 1 行：执行业务 → UPDATE idempotency SET resp = $2 WHERE key = $1 → COMMIT
```

**要点**：幂等不是「加个 if 判断」那么简单，难点在并发与失败窗口。正确做法是把「去重键」放进与业务同一个事务，用数据库唯一约束做原子仲裁；否则两个线程同时查到「未处理」就会重复执行。HTTP 场景通常用 `Idempotency-Key` 头承载这个键，并设置过期时间控制去重表大小。

## 五、常见陷阱与最佳实践

| 陷阱 | 原因 | 正确做法 |
| --- | --- | --- |
| 调用没有超时 | 下游卡住会耗尽线程与连接 | 每层都设 deadline，且逐层收紧（上游 < 下游） |
| 重试无上限、无退避 | 故障时流量成倍放大，形成重试风暴 | 指数退避 + 抖动，限制重试次数，区分可重试错误 |
| 对非幂等接口重试 | 重复扣款、重复下单 | 先做幂等（唯一键/去重表），再允许重试 |
| 同步调用链过长 | 延迟叠加，可用性相乘（0.99³ ≈ 0.97） | 能异步就异步，缩短关键路径 |
| 服务发现结果永久缓存 | 实例扩缩容后仍打旧地址 | 定期刷新 + 失败摘除 + 客户端负载均衡 |
| 滥用分布式事务 | 两阶段提交阻塞、协调者单点 | 用本地事务 + 消息/补偿（Saga）实现最终一致 |
| 日志无 trace id | 跨服务排障无法串联 | 请求入口生成 trace id，透传并写入所有日志 |
| 只做 liveness 不做 readiness | 容器启动未就绪就被打流量 | 分别暴露存活与就绪探针，配合优雅下线 |
| 重试打满线程池 | 故障时同步等待占满工作线程 | 熔断/限流前置，隔离舱（bulkhead）按依赖分池 |

## 六、与其他主题的关系

- **前置**：[网络编程：Socket、TCP、UDP、epoll](../网络编程：Socket、TCP、UDP、epoll/README.md)——RPC 与网关最终落到 TCP/HTTP 连接与事件循环上。
- **前置**：[数据库访问](../数据库访问/README.md)——存储层、事务与幂等去重表都依赖数据库能力。
- **前置**：[并发与多线程](../../8.%20并发与多线程/README.md)——线程池、异步任务与超时控制是服务端的基本盘。
- **同章**：[系统编程与 Linux API](../系统编程与%20Linux%20API/README.md)——进程模型、socket 选项、systemd 与容器部署。
- **延伸**：[编译、调试与工程实践](../../9.%20编译、调试与工程实践/README.md)——测试、日志、CI/CD 与线上排障规范。
- **延伸**：[性能优化与底层知识](../../10.%20性能优化与底层知识/README.md)——网关与计算服务的尾延迟、内存分配与零拷贝优化。

## 七、自测与面试追问

1. RPC 与 HTTP 调用是什么关系？一次 gRPC 调用在网络上经历了什么？
2. protobuf 为什么比 JSON 快？字段编号变更时如何保证新旧版本兼容？
3. 服务发现与负载均衡各解决什么问题？一致性哈希适合什么场景？
4. CAP 的准确含义是什么？为什么「三选二」的说法容易误导？
5. 什么是幂等？为什么「至少一次投递」要求消费端必须幂等？如何去重？
6. 什么是惊群/重试风暴？如何用退避、抖动与熔断抑制？
7. 如何设计一个可观测的后端服务？trace id、指标、日志各承担什么职责？
8. 服务优雅下线要经过哪些步骤？为什么直接 `kill -9` 会造成请求失败？

## 八、入门路线与练手项目

### 学习路径

1. **先懂网络**：能写并发 TCP/HTTP 服务，理解连接、超时、半关闭与错误码。
2. **定义接口**：用 protobuf 定义 IDL，生成客户端/服务端代码，跑通一次 gRPC 调用。
3. **补可靠性**：给客户端加 deadline、重试（含退避）、熔断与幂等去重键。
4. **加可观测性**：结构化日志 + trace id 透传，暴露 QPS/延迟/错误率指标。
5. **上部署**：容器化、健康检查、优雅下线，用 Kubernetes 或 Compose 跑多实例。
6. **做压测与容量规划**：测出单实例极限，按目标 QPS 计算实例数与池大小。

### 必读 / 必会

- gRPC 官方文档（C++ 快速上手、deadline、状态码、拦截器）——RPC 实践的第一站。
- 《Designing Data-Intensive Applications》（DDIA）——分布式数据系统概念的权威参考。
- Google SRE Book 中「处理连锁故障」「超时与重试」章节——可靠性设计的实战经验。
- protobuf Language Guide——字段编号、兼容性与 `reserved` 规则。
- 至少一种消息队列的投递语义文档（Kafka 的 at-least-once 与消费者位移提交）。

### 练手项目

1. **gRPC 计算服务（易）**：一个 `CalcService` + 命令行客户端。验收标准：客户端设置 100ms deadline，服务端能观察到取消；错误用正确状态码返回；用 `grpcurl` 可直接调用；压测下 QPS 与 P99 延迟有报告。
2. **三服务微服务小系统（中）**：网关 + 用户服务 + 订单服务，服务发现 + 客户端负载均衡。验收标准：任意 kill 掉一个实例，客户端自动摘除且请求不失败（重试生效）；网关统一注入 trace id，日志可按 trace 串联；滚动重启期间零 5xx。
3. **高并发短链 / 计数器服务（难）**：Redis 存储 + 限流 + 熔断 + 优雅下线。验收标准：单实例压测报告（QPS、P99、内存）；限流触发时返回 429 且不拖垮下游；Redis 故障时熔断降级不雪崩；支持幂等创建（同一长链重复提交返回同一短码）；容器化部署并有健康/就绪探针。
