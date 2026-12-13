// ============================================================================
// 第 11 章 应用方向进阶 —— 配套示例合集（example.cpp）
// 对应文档：本章 README.md 与 8 个子方向 README.md：
//   系统编程与 Linux API、网络编程、数据库访问、图形与游戏开发、
//   嵌入式与实时系统、高性能计算、音视频图像处理、分布式与后端服务。
// 构建（C++17，单文件、仅标准库）：
//   MSVC: cl /nologo /std:c++17 /EHsc /utf-8 example.cpp
//   GCC : g++ -std=c++17 -O2 -Wall -Wextra example.cpp -o example
// 运行：
//   example          运行全部安全示例（不联网、不需要管理员权限、不常驻）
//   example --list   列出全部示例名称与标题
//   example <名称>   只运行指定示例（名称见 --list）
// ============================================================================
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;

void print_section(const char* title) { std::cout << "\n=== " << title << " ===\n"; }

int current_pid() {
#ifdef _WIN32
    return ::_getpid();
#else
    return static_cast<int>(::getpid());
#endif
}

bool has_env(const char* name) {
#ifdef _WIN32
    char* value = nullptr; std::size_t len = 0;
    const bool found = (::_dupenv_s(&value, &len, name) == 0 && value != nullptr);
    std::free(value);
    return found;
#else
    return std::getenv(name) != nullptr;
#endif
}

// 1. 系统编程与 Linux API：文件/目录元数据 + 进程/环境信息；Windows 走 _getpid，POSIX 分支见 unistd.h。
int demo_system() {
    namespace fs = std::filesystem;
    print_section("1. 系统编程与 Linux API");
#ifdef _WIN32
    std::cout << "平台: Windows（_getpid + std::filesystem），系统调用式操作 CreateFile/WriteFile\n";
#else
    std::cout << "平台: POSIX（unistd.h getpid），系统调用操作 open/read/write/fstat/close\n";
#endif
    std::cout << "进程号有效: " << (current_pid() > 0 ? "是" : "否") << "，硬件并发数: " << std::thread::hardware_concurrency() << "，PATH 存在: " << (has_env("PATH") ? "是" : "否") << "\n";
    std::error_code ec;
    const fs::path dir = fs::temp_directory_path(ec) / ("kb_ch11_demo_" + std::to_string(current_pid()));
    if (ec) throw std::runtime_error("取临时目录失败: " + ec.message());
    const std::uintmax_t removed = fs::remove_all(dir, ec);
    (void)removed;
    if (!fs::create_directories(dir, ec) || ec) throw std::runtime_error("创建临时目录失败: " + ec.message());
    const std::string payload = "chapter-11 system demo";
    const fs::path file = dir / "hello.txt";
    { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << payload; }  // 析构即 close(fd)
    const std::uintmax_t size = fs::file_size(file, ec);
    std::cout << "写入文件字节数: " << size << "（字符串长度 " << payload.size() << "）\n";
    const auto mtime = fs::last_write_time(file, ec);
    (void)mtime;
    std::cout << "元数据: 存在=" << (fs::exists(file, ec) ? "是" : "否") << " 普通文件=" << (fs::is_regular_file(file, ec) ? "是" : "否") << " 修改时间可读=" << (ec ? "否" : "是") << "\n";
    std::size_t entries = 0;
    for (const auto& entry : fs::directory_iterator(dir, ec)) if (entry.is_regular_file(ec)) ++entries;
    std::cout << "目录项数: " << entries << "（目录也是文件，由 VFS/inode 统一抽象）\n";
    const std::uintmax_t missing = fs::file_size(dir / "not_exist.txt", ec);
    (void)missing;
    std::cout << "读不存在文件报错: " << (ec ? "是" : "否") << "（errno == ENOENT）\n";
    const std::uintmax_t cleaned = fs::remove_all(dir, ec);
    (void)cleaned;
    std::cout << "临时文件清理: " << (ec ? "失败" : "完成") << "；要点: fd 用 RAII 释放，短读写循环，EINTR 重试\n";
    return 0;
}

// 2. 网络编程：长度前缀帧编解码，分块喂数据模拟 TCP 粘包/半包，并拒绝超限帧（不建真实 socket）。
std::uint32_t read_u32_be(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) | (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}
std::vector<std::uint8_t> encode_frame(const std::string& body) {
    const std::uint32_t len = static_cast<std::uint32_t>(body.size());
    std::vector<std::uint8_t> frame;
    frame.reserve(4 + body.size());
    frame.push_back(static_cast<std::uint8_t>((len >> 24) & 0xFFu));
    frame.push_back(static_cast<std::uint8_t>((len >> 16) & 0xFFu));
    frame.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFFu));
    frame.push_back(static_cast<std::uint8_t>(len & 0xFFu));
    frame.insert(frame.end(), body.begin(), body.end());
    return frame;
}
class FrameDecoder {
public:
    static constexpr std::size_t kMaxFrame = 1u << 20;  // 1 MiB 上限，防内存耗尽
    void feed(const std::uint8_t* data, std::size_t n, std::vector<std::string>& out) {
        buffer_.insert(buffer_.end(), data, data + n);
        std::size_t off = 0;
        while (buffer_.size() - off >= 4) {
            const std::uint32_t len = read_u32_be(buffer_.data() + off);
            if (len > kMaxFrame) throw std::runtime_error("帧长度 " + std::to_string(len) + " 超上限");
            if (buffer_.size() - off < 4 + len) break;  // 半包：等后续字节
            out.emplace_back(reinterpret_cast<const char*>(buffer_.data() + off + 4), len);
            off += 4 + len;
        }
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(off));
    }
    std::size_t buffered() const noexcept { return buffer_.size(); }
private:
    std::vector<std::uint8_t> buffer_;
};

int demo_network() {
    print_section("2. 网络编程：Socket、TCP、UDP、epoll");
    const std::vector<std::string> messages = {"hello", "world", "C++ demo"};
    std::vector<std::uint8_t> stream;
    for (const std::string& m : messages) { const auto f = encode_frame(m); stream.insert(stream.end(), f.begin(), f.end()); }
    std::cout << "编码 " << messages.size() << " 条消息，共 " << stream.size() << " 字节（每帧 = 4 字节大端长度 + 消息体）\n";
    FrameDecoder decoder;
    std::vector<std::string> received;
    const std::array<std::size_t, 4> chunks = {5, 3, 11, 7};
    for (std::size_t offset = 0, ci = 0; offset < stream.size(); ++ci) {
        const std::size_t n = std::min(chunks[ci % chunks.size()], stream.size() - offset);
        decoder.feed(stream.data() + offset, n, received);
        offset += n;
        std::cout << "  喂入 " << n << " 字节 -> 已解出 " << received.size() << " 帧，缓存 " << decoder.buffered() << " 字节\n";
    }
    std::cout << "解码结果:";
    for (const std::string& s : received) std::cout << " [" << s << "]";
    std::cout << "\n一次 read 可能含多帧（粘包），也可能只有半帧（半包）\n";
    try { std::vector<std::uint8_t> bad = {0x00, 0x20, 0x00, 0x00}; std::vector<std::string> sink; decoder.feed(bad.data(), bad.size(), sink); std::cout << "超限帧被拒绝: 否\n"; }
    catch (const std::exception& e) { std::cout << "超限帧被拒绝: 是（" << e.what() << "，先查长度再分配）\n"; }
    std::cout << "要点: TCP 是字节流须自行定界；UDP 保留报文边界但有丢包；epoll ET 必须循环读到 EAGAIN\n";
    return 0;
}

// 3. 数据库访问：字符串拼接 vs 参数化查询的注入对比、事务回滚、连接池（只构造 SQL，不连数据库）。
std::string escape_sql_literal(const std::string& text) {
    std::string out;
    for (const char c : text) { if (c == '\'') out += "''"; else out += c; }  // 单引号翻倍
    return out;
}

int demo_database() {
    print_section("3. 数据库访问");
    const std::string user_input = "Alice' OR '1'='1";
    std::cout << "用户输入: " << user_input << "\n";
    std::cout << "危险拼接: SELECT id, name FROM users WHERE name = '" << user_input << "'\n  -> 条件恒真，返回整表（SQL 注入 injection）\n";
    std::cout << "参数化查询: SELECT id, name FROM users WHERE name = ? 绑定 = '" << user_input << "'\n  -> 占位符让值只当数据，不参与语法解析\n";
    std::cout << "手工转义: SELECT id, name FROM users WHERE name = '" << escape_sql_literal(user_input) << "'\n  -> 易漏（编码/注释），生产用绑定参数\n";
    long long balance_a = 10000, balance_b = 0;  // 单位：分
    const long long total_before = balance_a + balance_b;
    auto transfer = [&](long long amount) { if (balance_a < amount) throw std::runtime_error("余额不足，事务回滚 ROLLBACK"); balance_a -= amount; balance_b += amount; };
    try { transfer(20000); } catch (const std::exception& e) { std::cout << "事务1: " << e.what() << "，余额未变\n"; }
    transfer(5000);
    std::cout << "事务2: 提交 COMMIT，A=" << balance_a << " B=" << balance_b << " 总额守恒=" << ((balance_a + balance_b == total_before) ? "是" : "否") << "\n";
    int in_use = 0, acquired = 0;
    auto pool_acquire = [&]() { if (in_use >= 2) return false; ++in_use; ++acquired; return true; };
    auto pool_release = [&]() { if (in_use > 0) --in_use; };
    std::cout << "连接池(上限2): 借出1=" << (pool_acquire() ? "成功" : "失败") << " 借出2=" << (pool_acquire() ? "成功" : "失败") << " 借出3=" << (pool_acquire() ? "成功" : "失败") << "\n";
    pool_release(); pool_release();
    std::cout << "归还后占用=" << in_use << "，累计借出=" << acquired << "（复用连接，避免每次握手）\n";
    return 0;
}

// 4. 图形与游戏开发：CPU 帧缓冲清屏、矩形、Bresenham 直线、Alpha 混合，再映射成 ASCII 观察管线。
constexpr int kWidth = 32;
constexpr int kHeight = 14;
using Frame = std::array<std::uint32_t, static_cast<std::size_t>(kWidth * kHeight)>;
constexpr std::uint32_t kBg = 0x08081Au;  // 0xRRGGBB

constexpr std::uint32_t rgb(int r, int g, int b) { return (static_cast<std::uint32_t>(r) << 16) | (static_cast<std::uint32_t>(g) << 8) | static_cast<std::uint32_t>(b); }
void set_pixel(Frame& fb, int x, int y, std::uint32_t color) { if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return; fb[static_cast<std::size_t>(y * kWidth + x)] = color; }  // 越界裁剪=scissor
void fill_rect(Frame& fb, int x0, int y0, int x1, int y1, std::uint32_t color) { for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) set_pixel(fb, x, y, color); }

std::uint32_t blend(std::uint32_t dst, std::uint32_t src, int alpha) {
    const int a = std::clamp(alpha, 0, 255);
    auto ch = [a](std::uint32_t d, std::uint32_t s, int sh) { return static_cast<int>(((((s >> sh) & 0xFFu) * static_cast<std::uint32_t>(a)) + (((d >> sh) & 0xFFu) * static_cast<std::uint32_t>(255 - a))) / 255u); };
    return rgb(ch(dst, src, 16), ch(dst, src, 8), ch(dst, src, 0));
}

void draw_line(Frame& fb, int x0, int y0, int x1, int y1, std::uint32_t color) {
    int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
    const int sx = (x0 < x1) ? 1 : -1, sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        set_pixel(fb, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int demo_graphics() {
    print_section("4. 图形与游戏开发");
    Frame fb{};
    std::fill(fb.begin(), fb.end(), kBg);
    fill_rect(fb, 3, 2, 12, 7, blend(kBg, rgb(200, 60, 40), 160));
    fill_rect(fb, 20, 8, 28, 12, rgb(40, 160, 90));
    draw_line(fb, 0, 0, 31, 13, rgb(250, 220, 80));
    draw_line(fb, 31, 0, 0, 13, rgb(80, 160, 250));
    const std::string shades = " .:-=+*#%@";
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const std::uint32_t c = fb[static_cast<std::size_t>(y * kWidth + x)];
            const int lum = (static_cast<int>((c >> 16) & 0xFFu) * 299 + static_cast<int>((c >> 8) & 0xFFu) * 587 + static_cast<int>(c & 0xFFu) * 114) / 1000;
            std::cout << shades[static_cast<std::size_t>(lum) * (shades.size() - 1) / 255];
        }
        std::cout << '\n';
    }
    std::size_t lit = 0;
    for (const std::uint32_t c : fb) if (c != kBg) ++lit;
    std::cout << "帧缓冲 " << kWidth << "x" << kHeight << "=" << fb.size() << " 像素，非背景 " << lit << " 个\n";
    std::cout << "管线: 顶点缓冲 -> 图元装配 -> 光栅化 -> 片元着色(Alpha) -> 写帧缓冲 -> 显示\n";
    return 0;
}

// 5. 嵌入式与实时系统：零动态分配的定长环形缓冲区，模拟「中断采样 + 主循环消费」。
template <typename T, std::size_t Capacity>
class FixedRingBuffer {
    static_assert(Capacity > 0, "容量必须大于 0");
public:
    bool push(const T& value) noexcept {
        if (size_ == Capacity) { ++dropped_; return false; }  // 实时系统宁可丢样本也不阻塞
        data_[(head_ + size_) % Capacity] = value;
        ++size_;
        return true;
    }
    bool pop(T& out) noexcept {
        if (size_ == 0) return false;
        out = data_[head_];
        head_ = (head_ + 1) % Capacity;
        --size_;
        return true;
    }
    std::size_t size() const noexcept { return size_; }
    std::size_t dropped() const noexcept { return dropped_; }
    static constexpr std::size_t capacity() noexcept { return Capacity; }
private:
    std::array<T, Capacity> data_{};
    std::size_t head_ = 0;
    std::size_t size_ = 0;
    std::size_t dropped_ = 0;
};

int demo_embedded() {
    print_section("5. 嵌入式与实时系统");
    FixedRingBuffer<std::uint16_t, 8> fifo;
    std::cout << "环形缓冲区容量: " << fifo.capacity() << "，sizeof(对象)=" << sizeof(fifo) << " 字节（无堆分配）\n";
    std::uint32_t sample_sum = 0; std::uint16_t last = 0; std::size_t popped = 0;
    for (int i = 0; i < 20; ++i) {
        const std::uint16_t sample = static_cast<std::uint16_t>(300 + (i * 97) % 400);  // 模拟 ADC 采样
        if (!fifo.push(sample)) std::cout << "  第 " << i + 1 << " 次采样时队列已满，丢弃（ISR 不阻塞）\n";
        if (i % 9 == 8) while (fifo.pop(last)) { sample_sum += last; ++popped; }  // 主循环偶尔才消费，制造溢出
    }
    while (fifo.pop(last)) { sample_sum += last; ++popped; }
    std::cout << "推入 20 条，弹出 " << popped << " 条，丢弃 " << fifo.dropped() << " 条，剩余 " << fifo.size() << " 条，样本和=" << sample_sum << "\n";
    std::cout << "中断式采样: ISR 只 push + 置标志（等价 std::atomic<bool>），不做 new/锁/日志\n";
    std::cout << "实时性: 截止时间优先于吞吐，抖动(jitter)比平均延迟更重要\n";
    std::cout << "优先级反转: 低优先级持锁 -> 高优先级等锁 -> 中优先级抢占；对策为优先级继承或关中断\n";
    return 0;
}

// 6. 高性能计算：小矩阵乘法（朴素 vs 分块）、结果校验与计时；计时值随机器变化，只作相对参考。
constexpr int kMatN = 32;

struct Matrix { std::array<std::array<double, static_cast<std::size_t>(kMatN)>, kMatN> v{}; };
double& at(Matrix& m, int i, int j) { return m.v[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)]; }
double at(const Matrix& m, int i, int j) { return m.v[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)]; }

Matrix make_matrix(int seed) {
    Matrix m;
    for (int i = 0; i < kMatN; ++i) for (int j = 0; j < kMatN; ++j) at(m, i, j) = static_cast<double>(((i * 31 + j * 17 + seed) % 23) - 11) / 7.0;
    return m;
}

void multiply_naive(const Matrix& a, const Matrix& b, Matrix& c) {
    c = Matrix{};
    for (int i = 0; i < kMatN; ++i) for (int k = 0; k < kMatN; ++k) { const double aik = at(a, i, k); for (int j = 0; j < kMatN; ++j) at(c, i, j) += aik * at(b, k, j); }
}

void multiply_tiled(const Matrix& a, const Matrix& b, Matrix& c, int tile) {
    c = Matrix{};
    for (int ii = 0; ii < kMatN; ii += tile) for (int kk = 0; kk < kMatN; kk += tile) for (int jj = 0; jj < kMatN; jj += tile) {
        const int i_end = std::min(ii + tile, kMatN), k_end = std::min(kk + tile, kMatN), j_end = std::min(jj + tile, kMatN);
        for (int i = ii; i < i_end; ++i) for (int k = kk; k < k_end; ++k) { const double aik = at(a, i, k); for (int j = jj; j < j_end; ++j) at(c, i, j) += aik * at(b, k, j); }
    }
}

double checksum(const Matrix& m) {
    double sum = 0.0;
    for (int i = 0; i < kMatN; ++i) for (int j = 0; j < kMatN; ++j) sum += at(m, i, j);
    return sum;
}

int demo_hpc() {
    print_section("6. 高性能计算");
    std::cout << "矩阵 " << kMatN << "x" << kMatN << " double，每轮 " << (kMatN * kMatN * kMatN) << " 次乘加\n";
    const Matrix a = make_matrix(1), b = make_matrix(2);
    Matrix c_naive, c_tiled;
    constexpr int kRepeats = 150;
    const auto t0 = std::chrono::steady_clock::now();
    for (int r = 0; r < kRepeats; ++r) multiply_naive(a, b, c_naive);
    const auto t1 = std::chrono::steady_clock::now();
    for (int r = 0; r < kRepeats; ++r) multiply_tiled(a, b, c_tiled, 8);
    const auto t2 = std::chrono::steady_clock::now();
    const double us_naive = std::chrono::duration<double, std::micro>(t1 - t0).count() / kRepeats;
    const double us_tiled = std::chrono::duration<double, std::micro>(t2 - t1).count() / kRepeats;
    const double sum_naive = checksum(c_naive), sum_tiled = checksum(c_tiled);
    std::cout << std::fixed << std::setprecision(6) << "朴素校验和: " << sum_naive << "，分块校验和: " << sum_tiled << "，一致: " << (sum_naive == sum_tiled ? "是" : "否") << "\n";
    std::cout << std::setprecision(2) << "耗时（微秒/轮，随机器与编译选项变化）: 朴素 " << us_naive << "，分块 " << us_tiled << "，比值 " << (us_naive > 0.0 ? us_tiled / us_naive : 0.0) << "\n";
    std::cout << "结论: " << (us_tiled < us_naive ? "本例分块更快" : "本例朴素更快（小矩阵分块开销占比高）") << "；规模变大后缓存友好分块通常占优；SIMD 一次算多个 double；并行可用 OpenMP/线程池/GPU\n";
    return 0;
}

// 7. 音视频、图像处理：生成 16-bit PCM 正弦波，做音量与淡入淡出包络，统计峰值/RMS 并输出波形。
int demo_av() {
    print_section("7. 音视频、图像处理");
    constexpr double kSampleRate = 8000.0;  // 采样率
    constexpr double kFrequency = 440.0;    // 音高 A4
    constexpr std::size_t kSamples = 160;   // 20 ms
    constexpr std::size_t kFade = 20;       // 淡入淡出样本数
    std::array<std::int16_t, kSamples> pcm{};
    for (std::size_t i = 0; i < kSamples; ++i) {
        const std::size_t edge = std::min(i, kSamples - 1 - i);
        const double env = std::min(1.0, static_cast<double>(edge) / static_cast<double>(kFade));
        pcm[i] = static_cast<std::int16_t>(std::lround(0.8 * env * std::sin(2.0 * kPi * kFrequency * static_cast<double>(i) / kSampleRate) * 32767.0));
    }
    int peak = 0; double sum_squares = 0.0;
    for (const std::int16_t s : pcm) { peak = std::max(peak, std::abs(static_cast<int>(s))); sum_squares += static_cast<double>(s) * static_cast<double>(s); }
    const double rms = std::sqrt(sum_squares / static_cast<double>(kSamples));
    std::cout << "参数: 8000 Hz、16 bit、单声道、160 样本（20 ms），数据 " << pcm.size() * sizeof(std::int16_t) << " 字节，裸 PCM 码率 16000 B/s\n";
    std::cout << std::fixed << std::setprecision(1) << "峰值: " << peak << " / 32767，RMS: " << rms << "（包络使幅度按淡入淡出变化）\n波形降采样(48 列):\n";
    for (int col = 0; col < 48; ++col) {
        const std::size_t begin = static_cast<std::size_t>(col) * kSamples / 48, end = std::min(static_cast<std::size_t>(col + 1) * kSamples / 48, kSamples);
        int local_peak = 0;
        for (std::size_t i = begin; i < end; ++i) local_peak = std::max(local_peak, std::abs(static_cast<int>(pcm[i])));
        std::cout << (col % 8 == 0 ? '|' : ' ') << std::string(static_cast<std::size_t>(local_peak * 10 / 32767), '*') << '\n';
    }
    std::cout << "概念: 采样率决定最高可表示频率(奈奎斯特)；位深决定量化噪声；帧率 fps 决定流畅度；注意削波(clipping)\n";
    return 0;
}

// 8. 分布式与后端服务：本地函数模拟远程调用，含超时、重试、指数退避与幂等键（不建连接、不 sleep）。
int demo_backend() {
    print_section("8. 分布式与后端服务");
    std::cout << "场景: 下单服务调用库存服务，超时 100ms，最多 4 次，退避 20/40/80ms，幂等键 order-1001\n";
    int remote_attempts = 0;
    const auto remote_call = [&remote_attempts](const std::string&) { return ++remote_attempts > 2; };  // 前两次超时
    std::vector<std::string> trace; std::uint64_t clock_ms = 0;
    bool succeeded = false; int used_attempts = 0;
    for (int attempt = 1; attempt <= 4; ++attempt) {
        used_attempts = attempt;
        trace.push_back("t=" + std::to_string(clock_ms) + "ms 发起第 " + std::to_string(attempt) + " 次调用");
        clock_ms += 100;  // 等待满超时时间
        if (remote_call("reserve:item-42:1")) { trace.push_back("t=" + std::to_string(clock_ms) + "ms 收到响应成功"); succeeded = true; break; }
        const std::uint64_t backoff = std::min<std::uint64_t>(20ull << (attempt - 1), 200ull);
        trace.push_back("t=" + std::to_string(clock_ms) + "ms 超时，退避 " + std::to_string(backoff) + "ms 后重试");
        clock_ms += backoff;
    }
    for (const std::string& line : trace) std::cout << "  " << line << "\n";
    std::cout << "调用结果: " << (succeeded ? "成功" : "失败") << "，尝试 " << used_attempts << " 次，总逻辑耗时 " << clock_ms << "ms\n";
    std::string cached_order;
    auto place_order = [&cached_order](const std::string& key, const std::string& payload) {
        if (!cached_order.empty()) return std::string("命中幂等缓存，未重复执行: ") + cached_order;
        cached_order = key + " -> " + payload + "，库存已扣减一次";
        return cached_order;
    };
    std::cout << "首次请求: " << place_order("order-1001", "item-42 x1") << "\n";
    std::cout << "重试请求: " << place_order("order-1001", "item-42 x1") << "\n";
    std::cout << "服务端要点: 幂等键防重复扣款；超时上限；重试加 jitter 防惊群；trace id + metrics 是可观测性基础\n";
    return 0;
}

// 示例注册表与入口
struct Demo { const char* name; const char* title; int (*fn)(); };

const Demo kDemos[] = {
    {"system", "系统编程与 Linux API：文件/进程/环境信息", &demo_system},
    {"network", "网络编程：长度前缀协议帧的粘包/半包拆解", &demo_network},
    {"database", "数据库访问：参数化查询、事务、连接池", &demo_database},
    {"graphics", "图形与游戏开发：CPU 帧缓冲光栅化演示", &demo_graphics},
    {"embedded", "嵌入式与实时系统：定长环形缓冲与中断采样", &demo_embedded},
    {"hpc", "高性能计算：矩阵乘法朴素/分块对比", &demo_hpc},
    {"media", "音视频、图像处理：PCM 正弦波与包络处理", &demo_av},
    {"backend", "分布式与后端服务：超时/重试/退避/幂等", &demo_backend},
};

constexpr std::size_t kDemoCount = sizeof(kDemos) / sizeof(kDemos[0]);

void list_demos() {
    std::cout << "可用示例（共 " << kDemoCount << " 个）:\n";
    for (std::size_t i = 0; i < kDemoCount; ++i) std::cout << "  " << std::left << std::setw(10) << kDemos[i].name << "  " << kDemos[i].title << "\n";
    std::cout << "用法: example --list | example <名称> | example（运行全部）\n";
}

int run_one(const Demo& demo) {
    try { return demo.fn(); }
    catch (const std::exception& e) { std::cout << "[异常] 示例 " << demo.name << " 失败: " << e.what() << "\n"; return 1; }
    catch (...) { std::cout << "[异常] 示例 " << demo.name << " 失败: 未知异常\n"; return 1; }
}

const Demo* find_demo(const std::string& name) {
    for (std::size_t i = 0; i < kDemoCount; ++i) if (name == kDemos[i].name) return &kDemos[i];
    return nullptr;
}

}  // namespace
int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    if (argc > 2) { std::cout << "参数过多。用法: example --list | example <名称> | example\n"; return 2; }
    if (argc == 2) {
        const std::string arg = argv[1];
        if (arg == "--list") { list_demos(); return 0; }
        const Demo* demo = find_demo(arg);
        if (demo == nullptr) { std::cout << "未知示例: " << arg << "\n"; list_demos(); return 2; }
        std::cout << "----- 运行示例: " << demo->name << "（" << demo->title << "）-----\n";
        return run_one(*demo) == 0 ? 0 : 1;
    }
    int failed = 0;
    std::cout << "第 11 章 应用方向进阶 · 配套示例合集（共 " << kDemoCount << " 个演示，用 --list 查看名称）\n";
    for (std::size_t i = 0; i < kDemoCount; ++i) {
        std::cout << "\n----- 运行示例: " << kDemos[i].name << "（" << kDemos[i].title << "）-----\n";
        if (run_one(kDemos[i]) != 0) ++failed;
    }
    std::cout << "\n===== 运行结束: " << (kDemoCount - static_cast<std::size_t>(failed)) << "/" << kDemoCount << " 个示例通过 =====\n";
    return failed == 0 ? 0 : 1;
}
