// sdk/shm/shm_ring_reader.hpp
//
// MDGateway huge-page 环的**只读消费者**. 纯头, 零依赖.
//
// 不链任何厂商 blob (libshared_memory_queue*.a/.so / libjemalloc_pic.a): 这里自己 mmap,
// 自己按 ABI 解. 于是消费方只要一个 include 目录就能编. 需要写 *producer* 的才需要厂商
// 那套 -- 那不是这个文件的事.
//
// == 两层 API ==
//   shmq::ring<Record>    **常用这个**. 类型化, range-for. 记录类型只说一次.
//   shmq::ring_consumer   贴着 ABI 的那层, void*. 只有运行期才知道记录类型时才用它.
//
// C++17. **不要往上提**: 这份头会被好几个项目吃, 其中有还在老镜像上编的. 所以这里没有
// concepts / ranges / default_sentinel -- 那些要 C++20.
//
// == ABI 契约 ==
// 生产者写在每个数据文件开头的 128 字节环头, 之后是 2 的幂个定长槽:
//
//   offset  0  uint64  total_size   整个映射的字节数
//   offset  8  uint64  mask         ring_length - 1 (ring_length 是 2 的幂)
//   offset 16  uint64  each_size    槽的 stride, **以生产者为准**
//   offset 24  uint64  type         BufferType
//   offset 32  uint64  padding1[4]
//   offset 64  atomic<uint64> tail_index   生产者的发布游标 (独占一个 cache line)
//   offset 72  uint64  padding2[7]
//   offset 128 char    buffer[0]    槽数组从这里开始
//
// 读者自己维护游标, 一路读到追上 tail_index. 只读 (PROT_READ), 生产者是唯一写者.
// 命名空间用中性的 shmq, 不出现任何业务类型 -- 这样它能原样分发给别的项目.
#pragma once

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <type_traits>

namespace shmq {

/// start_index 等于它表示**挂在实时尾部** (只收从现在起发布的). 其他值是绝对下标,
/// 会被夹到环里还留着的最老一条.
inline constexpr uint64_t kDefaultConsumerStartIndex = ~uint64_t{0};

/// 生产者写的环头. 布局由生产者定死, 下面的 static_assert 钉住几个承重偏移.
struct ring_header {
  uint64_t total_size;
  uint64_t mask;
  uint64_t each_size;
  uint64_t type;
  std::array<uint64_t, 4> padding1;
  std::atomic<uint64_t> tail_index;
  std::array<uint64_t, 7> padding2;
  // 槽数组从 sizeof(ring_header) == 128 开始
};

static_assert(sizeof(ring_header) == 128, "环头必须是 128 字节");
static_assert(offsetof(ring_header, mask) == 8, "mask @8");
static_assert(offsetof(ring_header, each_size) == 16, "each_size @16");
static_assert(offsetof(ring_header, type) == 24, "type @24");
static_assert(offsetof(ring_header, tail_index) == 64, "tail_index @64 (独占 cache line)");

// ============================================================================
// 底层: 贴着 ABI 的 void* 消费者
// ============================================================================
//
// 一个物理环 == 一个数据文件. 两条环的 feed (L2 快照 + L3 逐笔) 各要一个实例.
// 不是线程安全的: 一个线程拥有它并轮询, 生产者在另一个进程. 移动-only (持有 mmap).
class ring_consumer {
 public:
  ring_consumer() = default;
  ring_consumer(const ring_consumer&) = delete;
  ring_consumer& operator=(const ring_consumer&) = delete;
  ring_consumer(ring_consumer&& o) noexcept { move_from(o); }
  ring_consumer& operator=(ring_consumer&& o) noexcept {
    if (this != &o) {
      close();
      move_from(o);
    }
    return *this;
  }
  ~ring_consumer() { close(); }

  /// @brief mmap @p data_file 并定位读游标.
  /// @param data_file        生产者写的数据文件 (如 /mnt/huge/ha_buffer), **不是 meta 路径**
  /// @param start_index      kDefaultConsumerStartIndex 挂尾部; 否则是绝对下标 (0 = 从头)
  /// @param expect_each_size 本地 sizeof; 0 跳过校验. 与生产者不符时 each_size_matches()
  ///                         为 false, 由调用方决定怎么办 (ring<> 那层直接算失败).
  bool init(const std::string& data_file, uint64_t start_index, uint64_t expect_each_size = 0) {
    close();

    const int fd = ::open(data_file.c_str(), O_RDONLY);
    if (fd < 0) return false;

    struct stat st{};
    if (::fstat(fd, &st) != 0 || st.st_size < static_cast<off_t>(sizeof(ring_header))) {
      ::close(fd);
      return false;
    }

    void* base = ::mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ, MAP_SHARED, fd, 0);
    ::close(fd);  // 映射自己持有页, fd 不用留
    if (base == MAP_FAILED) return false;

    base_ = base;
    map_size_ = static_cast<size_t>(st.st_size);
    header_ = static_cast<const ring_header*>(base);
    data_ = static_cast<const char*>(base) + sizeof(ring_header);
    expect_each_size_ = expect_each_size;

    // 生产者的 tail 决定活动边界在哪. 回放时**绝不指向已被覆盖的槽**:
    // 还留着的最老一条是 tail - capacity.
    const uint64_t tail = header_->tail_index.load(std::memory_order_acquire);
    const uint64_t capacity = header_->mask + 1;
    const uint64_t oldest = (tail > capacity) ? (tail - capacity) : 0;

    uint64_t begin = (start_index == kDefaultConsumerStartIndex) ? tail : start_index;
    if (begin < oldest) begin = oldest;
    if (begin > tail) begin = tail;
    cursor_ = begin;
    return true;
  }

  /// @brief 下一条未读记录的地址; 追上生产者就返回 nullptr.
  /// **指针只在下次调用前有效** -- 要留就先拷出来.
  const void* next_no_block() {
    if (header_ == nullptr) return nullptr;
    const uint64_t tail = header_->tail_index.load(std::memory_order_acquire);
    if (cursor_ >= tail) return nullptr;
    const char* slot = data_ + (cursor_ & header_->mask) * header_->each_size;
    ++cursor_;
    return slot;
  }

  void close() {
    if (base_ != nullptr) {
      ::munmap(base_, map_size_);
      base_ = nullptr;
    }
    header_ = nullptr;
    data_ = nullptr;
    map_size_ = 0;
    cursor_ = 0;
  }

  // -- 诊断 ------------------------------------------------------------------
  bool mapped() const noexcept { return header_ != nullptr; }
  uint64_t producer_type() const noexcept { return header_ ? header_->type : 0; }
  uint64_t producer_each_size() const noexcept { return header_ ? header_->each_size : 0; }
  uint64_t producer_tail() const noexcept {
    return header_ ? header_->tail_index.load(std::memory_order_acquire) : 0;
  }
  /// 自己的读游标. 和 producer_tail() 一直拉开就是读不过来了.
  uint64_t cursor() const noexcept { return cursor_; }
  bool each_size_matches() const noexcept {
    return expect_each_size_ == 0 || (header_ && header_->each_size == expect_each_size_);
  }

 private:
  void move_from(ring_consumer& o) noexcept {
    base_ = o.base_;
    map_size_ = o.map_size_;
    header_ = o.header_;
    data_ = o.data_;
    cursor_ = o.cursor_;
    expect_each_size_ = o.expect_each_size_;
    o.base_ = nullptr;
    o.header_ = nullptr;
    o.data_ = nullptr;
    o.map_size_ = 0;
    o.cursor_ = 0;
  }

  void* base_ = nullptr;
  size_t map_size_ = 0;
  const ring_header* header_ = nullptr;
  const char* data_ = nullptr;
  uint64_t cursor_ = 0;
  uint64_t expect_each_size_ = 0;
};

// ============================================================================
// 上层: 类型化的 shmq::ring<Record>
// ============================================================================
//
// 底层那个必然是 void* 的 -- 环里放什么由生产者决定, 那一层无从知道.
// 但**消费方是知道的**, 而用底层 API 它要把这件事说三遍:
//
//     shmq::ring_consumer c;
//     c.init(path, start, sizeof(MDGateway::MarketData));            // 第一遍
//     for (const void* s = c.next_no_block(); s; s = c.next_no_block())
//       handle(*static_cast<const MDGateway::MarketData*>(s));       // 第二遍
//
// 说三遍就有说岔的时候, 而**说岔了不会报错**: cast 成另一个记录类型照样编得过, 解出来的
// "价"其实是相邻字段的字节 -- 看着像个正常数字, 会被一路当成委托价用出去.
//
// 这一层把类型只说一次:
//
//     std::string err;
//     auto ring = shmq::ring<MDGateway::MarketData>::open("/mnt/huge/ha_buffer", &err);
//     if (!ring) { /* err 里有原因 */ }
//     for (const auto& md : *ring) handle(md);      // md 就是 MarketData&, 不用 cast
//
// 三件因此不可能再发生的事:
//   1. cast 错记录类型   -- 没有 cast 了
//   2. sizeof 传错       -- open() 自己从 Record 取, 调用方给不了
//   3. 用未初始化的对象  -- 只能从 open() 拿到实例, 没有"构造完但没 init"的中间态
template <class Record>
class ring {
  static_assert(std::is_trivially_copyable<Record>::value,
                "Record 必须平凡可拷贝 -- 它是直接映射在共享内存上的字节");

 public:
  using value_type = Record;

  ring(const ring&) = delete;
  ring& operator=(const ring&) = delete;
  ring(ring&&) noexcept = default;
  ring& operator=(ring&&) noexcept = default;

  /// @brief 打开并定位读游标.
  /// @param data_file   生产者写的数据文件, **不是 meta 路径**
  /// @param err         失败原因, 可为 nullptr
  /// @param start_index kDefaultConsumerStartIndex 挂实时尾部; 0 从头回放
  /// @return 打不开或 stride 对不上时是 nullopt
  ///
  /// **stride 对不上直接算失败**, 不是留个标志位让调用方自己查 -- 那是结构体版本漂了,
  /// 继续读出来的每个字段都是错位的. "能跑但数据是错的"比直接起不来危险得多.
  static std::optional<ring> open(const std::string& data_file, std::string* err = nullptr,
                                  uint64_t start_index = kDefaultConsumerStartIndex) {
    ring r;
    if (!r.c_.init(data_file, start_index, sizeof(Record))) {
      if (err) *err = "打不开 '" + data_file + "' (文件不存在? 生产者还没建环?)";
      return std::nullopt;
    }
    if (!r.c_.each_size_matches()) {
      if (err)
        *err = "stride 对不上: 生产者 " + std::to_string(r.c_.producer_each_size()) + ", 本地 " +
               std::to_string(sizeof(Record)) + " -- 结构体版本漂了, 拒绝按错的布局解";
      return std::nullopt;
    }
    return std::optional<ring>(std::move(r));
  }

  /// 输入迭代器: ++ 取下一条, 取空即到达 end.
  class iterator {
   public:
    using iterator_category = std::input_iterator_tag;
    using value_type = Record;
    using difference_type = std::ptrdiff_t;
    using pointer = const Record*;
    using reference = const Record&;

    iterator() = default;  // 默认构造即 end
    explicit iterator(ring_consumer* c) : c_(c) { advance(); }

    reference operator*() const { return *p_; }
    pointer operator->() const { return p_; }
    iterator& operator++() {
      advance();
      return *this;
    }
    /// 后置 ++ 返回的副本里那个指针**必须马上解引用** -- 底层槽在下一次取时就可能被
    /// 生产者覆盖. 这是 input iterator 本来就有的约束, 这里只是照实说明.
    iterator operator++(int) {
      iterator prev = *this;
      advance();
      return prev;
    }
    friend bool operator==(const iterator& a, const iterator& b) noexcept { return a.p_ == b.p_; }
    friend bool operator!=(const iterator& a, const iterator& b) noexcept { return !(a == b); }

   private:
    void advance() { p_ = c_ ? static_cast<const Record*>(c_->next_no_block()) : nullptr; }
    ring_consumer* c_ = nullptr;
    const Record* p_ = nullptr;
  };

  /// 从当前游标遍历到追上生产者为止. **可以反复调** -- 轮询循环里每轮 for 一次,
  /// 拿到的就是这一轮新发布的那些.
  iterator begin() { return iterator(&c_); }
  iterator end() const noexcept { return iterator(); }

  uint64_t producer_tail() const noexcept { return c_.producer_tail(); }
  uint64_t cursor() const noexcept { return c_.cursor(); }
  uint64_t producer_type() const noexcept { return c_.producer_type(); }

 private:
  ring() = default;  // 只能从 open() 来
  ring_consumer c_;
};

namespace detail {
using probe_it = ring<char>::iterator;
static_assert(std::is_same<std::iterator_traits<probe_it>::iterator_category, std::input_iterator_tag>::value,
              "ring<>::iterator 要是一个 input iterator, 否则标准算法用不了");
static_assert(std::is_same<std::iterator_traits<probe_it>::value_type, char>::value,
              "iterator_traits 要能问出记录类型");
}  // namespace detail

}  // namespace shmq
