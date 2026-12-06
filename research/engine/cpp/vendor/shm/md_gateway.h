// sdk/shm/md_gateway.h
//
// MDGateway 共享内存环里的**记录布局**. 生产者按这个写, 我们按这个读.
//
// == 这份文件的唯一职责是描述字节 ==
// 每一个字段的位置都由生产者决定, 我们改不了. 所以这里做的"现代化"全部是**不改布局**的:
//   - 定长数组用 std::array 而不是 T[N]   -- 标准保证布局相同, 但多了 .size() / begin()/end()
//   - 定长字符串给一个 string_view 访问器 -- 见下面 fixed_str()
//   - 关键偏移和整体大小用 static_assert 钉死
// 最后一条是重点: 生产者哪天动了结构, **编译期就炸**, 而不是运行期解出一堆错位的数字.
// 错位的表现极其隐蔽 -- 解出来的"价"是相邻字段的字节, 看着像个正常数, 会被一路当成
// 委托价用出去.
//
// == 字段语义的出处 ==
// 逐字段的注释抄自内网文档《内网实时行情接口说明》(王会靖, 2026-01-16 版) 第 3 节 "SHM数据结构":
//   3.1 快照及扩展 (MarketData / MarketDataExtra)
//   3.2 沪深L2逐笔委托 (OrderExtra)
//   3.3 沪深L2逐笔成交 (TransactionExtra)
// 文档说的是**生产者承诺的取值范围和格式**; 生产者实际写了什么以它为准去核对, 对不上的是生产者的 bug
// 或者文档过期, 两种都要报, 不要在消费端悄悄"兼容". 文档原话里的告警照抄:
//   - 各市场快照共用一个结构, 每个字段只在它标注的市场有意义 (open_interest 在股票上无定义)
//   - 量价字段的量纲以行情源 SDK 的实际行为为准, 生产者负责换算 (股: 股/元; 期货: 手/元)
//   - QTAPI 侧 (MarketDataField / L2OrderField / L2TransactionField) 的字段定义与行为与 SHM 一致,
//     QTAPI 只是 SHM 的下游 (文档 4.x + 5.1), 所以这份注释也就是 QTAPI 那几个结构的注释.
//
// 从前这里还 #include "shared_memory_queue.h" (厂商的 Consumer/Producer API 声明).
// 那个 include 是死的: 本文件一个符号都没用它的, SETTLE_LENTH 也是自己定义的.
// 那个头连同它背后的 blob 已经删了 -- 我们只消费, 不生产, shm_ring_reader.hpp 自己 mmap.
//
// C++17. **不要往上提**: 这份头会被好几个项目吃, 其中有还在 GCC 5.5/11.2 镜像上编的.
#ifndef MD_GATEWAY_MARKETDATA_H
#define MD_GATEWAY_MARKETDATA_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace MDGateway {

/// 环头 type 字段 / OrderTransaction union 的判别式. 一条环只装一种 type; 判别式认不出的槽
/// 不要按任何布局去解.
enum BufferType {
  TypeMarketData = 0,
  TypeOrder = 1,
  TypeTransaction = 2,
  TypeOrderTransaction = 10,
  TypeMarketDataExtra = 11,
  TypeOrderExtra = 12,
  TypeTransactionExtra = 13,
  TypeOrderTransactionExtra = 14,
  TypeMarketDataQTS = 20,
  TypeMarketDataDatayes = 30,
};

/// 定长字符字段. 用 std::array 而不是 char[N] 有两个好处, 布局完全相同:
///   1. **不会隐式退化成 const char\***. 这些字段不保证有终止符 -- 塞满 16 字节的代码
///      后面就没有 \0, 当 C 串读会越界读进下一个字段. 退化没了, 这个坑就没了.
///   2. 有 .size(), 不用到处写魔数
template <std::size_t N>
using fixed_chars = std::array<char, N>;

/// @brief 定长字符字段 -> string_view, 按 \0 截断 (没有 \0 就是整个字段).
/// 每个消费方各写一遍 strnlen 太容易漏, 所以在这里给一次.
template <std::size_t N>
inline std::string_view fixed_str(const fixed_chars<N>& a) noexcept {
  return std::string_view(a.data(), ::strnlen(a.data(), N));
}

// ---------------------------------------------------------------------------
// 共用的取值约定 (文档 3.1 / 3.2 / 3.3 多处引用)
// ---------------------------------------------------------------------------
//
// instrument_id  股票/指数: 万得编码  \d{6}\.S[HZ]   如 "600000.SH" / "000001.SH"(上证指数) / "399001.SZ"
//                期货:      CTP 命名   [a-zA-Z]{1,2}\d{3,4}[F]?  如 "IF2603"
//                个股和指数快照在同一条 L2 环里, 只能靠代码段区分 (上交所 000xxx / 深交所 399xxx 是指数).
// trading_day    "YYYYMMDD"
// exchange_id    SHFE | CZCE | DCE | CFFEX | INE | GFEX | SHSE | SZSE   (股票只会是 SHSE / SZSE)
// exchange_time  交易所时戳的整数表示 hhmmssxxx, 如 132118320 = 13:21:18.324. **没有日期**, 日期看
//                trading_day. 三种记录 (快照/委托/成交) 都是这个格式.
// localtime /    本地时间. 快照拆成 timestamp_s (秒) + timestamp_ns (纳秒部分); 逐笔是一个 uint64 纳秒.
// timestamp_*    股票路径来自 clock_gettime (UTC epoch).

// ---------------------------------------------------------------------------
// L2 快照  (文档 3.1 快照及扩展)
// ---------------------------------------------------------------------------
struct MarketData {
  unsigned long record_circle;  ///< CPU 时戳计数器 (TSC, rdtsc). 开发内部测执行周期用, 业务上无意义
  long exchange_time;           ///< 交易所时戳 hhmmssxxx (见文件头); 初始 0
  long timestamp_s;             ///< 本地时间, 秒 (UTC epoch); 初始 0
  long timestamp_ns;            ///< 本地时间, 纳秒部分; 初始 0

  fixed_chars<16> instrument_id;  ///< 标的代码 (见文件头的格式约定); 初始 ""
  double last_price;              ///< 最新成交价, 元; 初始 0
  fixed_chars<12> trading_day;    ///< 交易日 YYYYMMDD; 初始 ""
  fixed_chars<8> exchange_id;     ///< 交易所代码 (见文件头); 初始 "". 文档表里写 char[18], 实际布局是 8 字节

  double open_price;       ///< 开盘价, 元
  double highest_price;    ///< 最高价, 元
  double lowest_price;     ///< 最低价, 元
  double pre_close_price;  ///< 前收盘价, 元
  double volume;           ///< 成交量 (累计). 股/指数: 股; 期货: 手
  double amount;           ///< 成交金额 (累计), 元

  double close_price;           ///< 收盘价, 元
  double settlement_price;      ///< 结算价, 元 (**仅期货有效**)
  double pre_settlement_price;  ///< 前结算价, 元 (**仅期货有效**)
  double open_interest;         ///< 持仓量, 手 (**仅期货有效**; 股票上无定义)
  double average_price;         ///< 成交均价, 元 (文档: **不建议使用**)

  // 十档. std::array 与 double[10] 布局相同, 但可以 range-for 和 .size().
  std::array<double, 10> ask_price;   ///< 卖方报盘价, 元
  std::array<double, 10> ask_volume;  ///< 卖方报盘量. 股: 股; 期货: 手
  std::array<double, 10> bid_price;   ///< 买方报盘价, 元
  std::array<double, 10> bid_volume;  ///< 买方报盘量. 股: 股; 期货: 手
  double average_ask_price;           ///< 卖方报盘加权平均价, 元 (可用性取决于行情 API)
  double average_bid_price;           ///< 买方报盘加权平均价, 元 (可用性取决于行情 API)
  double total_ask_volume;            ///< 卖方报盘总量 (累计), 股 (可用性取决于行情 API)
  double total_bid_volume;            ///< 买方报盘总量 (累计), 股 (可用性取决于行情 API)

  fixed_chars<10> update_time;  ///< 交易所时戳 (秒) "hh:mm:ss"; 初始 ""
  int milli_seconds;            ///< 交易所时戳 (毫秒部分); 初始 0
  double upper_limit_price;     ///< 涨停价, 元
  double lower_limit_price;     ///< 跌停价, 元

  double iopv;      ///< 文档标 WORKAROUND: 这里装的是**前持仓量** (借用无效字段, **仅期货有效**), 不是 IOPV
  double turn_num;  ///< 成交笔数 (**仅股票**)

  // -- 访问器. 都是非虚成员函数, 不影响布局 --------------------------------
  std::string_view symbol() const noexcept { return fixed_str(instrument_id); }
  std::string_view trade_date() const noexcept { return fixed_str(trading_day); }
  std::string_view exchange() const noexcept { return fixed_str(exchange_id); }

  /// 买一 / 卖一. 空一侧是 0 -- **单边盘口是常态**(涨跌停、集合竞价), 调用方要判.
  double best_bid() const noexcept { return bid_price[0]; }
  double best_ask() const noexcept { return ask_price[0]; }
  bool two_sided() const noexcept { return best_bid() > 0.0 && best_ask() > 0.0; }
};

// 布局钉死. 这几个偏移是 Python 侧手写解包 (chrono_wire 的发端) 依赖的同一组数字 --
// 那边没有编译器把关, 这里炸掉是它唯一的护栏.
static_assert(sizeof(MarketData) == 568, "MarketData 必须是 568 字节 (生产者的 stride)");
static_assert(offsetof(MarketData, instrument_id) == 32, "instrument_id @32");
static_assert(offsetof(MarketData, last_price) == 48, "last_price @48");
static_assert(offsetof(MarketData, ask_price) == 168, "ask_price @168");
static_assert(offsetof(MarketData, ask_volume) == 248, "ask_volume @248");
static_assert(offsetof(MarketData, bid_price) == 328, "bid_price @328");
static_assert(offsetof(MarketData, bid_volume) == 408, "bid_volume @408");
static_assert(offsetof(MarketData, upper_limit_price) == 536, "upper_limit_price @536");
static_assert(sizeof(std::array<double, 10>) == sizeof(double[10]),
              "std::array 必须与裸数组等布局, 否则整个结构就错位了");

/// 基础快照 + 逐笔统计量扩展 (文档 3.1【扩展字段】): 基于逐笔数据的累计统计量 --
/// 主动单 (active) / 委托单 (order) / 撤销单 (cancel) 各自的累计量 (股) / 额 (元) / 笔.
/// 文档标注 **可用性取决于实现** -- 全 0 不代表没有成交, 只代表这条源没算.
struct MarketDataExtra : MarketData {
  double sum_bid_active_volume;
  double sum_bid_active_amount;
  double sum_bid_active_count;
  double sum_ask_active_volume;
  double sum_ask_active_amount;
  double sum_ask_active_count;
  double sum_bid_order_volume;
  double sum_bid_order_amount;
  double sum_bid_order_count;
  double sum_ask_order_volume;
  double sum_ask_order_amount;
  double sum_ask_order_count;
  double sum_bid_cancel_volume;
  double sum_bid_cancel_amount;
  double sum_bid_cancel_count;
  double sum_ask_cancel_volume;
  double sum_ask_cancel_amount;
  double sum_ask_cancel_count;
};

/// 基础快照 + QTS 股指 L2 扩展 (期货).
struct MarketDataQTS : MarketData {
  static constexpr std::size_t settle_len = 10;  ///< 结算组代码长度

  long long pre_total_position;             ///< 昨持仓量
  double pre_delta;                         ///< 昨虚实度, 前一日对冲值
  double delta;                             ///< 今虚实度, 期权价格变化/期货价格变化
  fixed_chars<settle_len> settle_group_id;  ///< 结算组代码
  unsigned int settle_id;                   ///< 结算编号
  std::array<uint8_t, 128> unused;          ///< 预留给以后扩展

  std::string_view settle_group() const noexcept { return fixed_str(settle_group_id); }
};

/// 基础快照 + DATAYES 商品 L2 扩展 (期货).
struct MarketDataDatayes : MarketData {
  int64_t sell_volume;
  int64_t buy_volume;
  double avg_sell_price;
  double avg_buy_price;
  std::array<int64_t, 5> bid_num;
  std::array<int64_t, 5> ask_num;
};

// ---------------------------------------------------------------------------
// L3 逐笔  (文档 3.2 逐笔委托 / 3.3 逐笔成交). 仅限沪深个股.
// ---------------------------------------------------------------------------
//
// 撤单在两个市场落在**不同的流**里 (文档 3.3 NOTE 2):
//   上交所: 逐笔委托 order_kind == 'D'         (成交流里没有撤单, function_code 恒 'F')
//   深交所: 逐笔成交 function_code == 'C'      (委托流里没有撤单, order_kind 只有 1/2/U)
// 沪深两市对 order_kind / function_code **各自独立定义**, 必须先看市场再解码 (3.2 NOTE 1).

struct Transaction {
  uint64_t code;           ///< 标的代码的整数形式 (instrument_id 的 6 位数字)
  uint64_t localtime;      ///< 本地时戳, 纳秒
  uint64_t exchange_time;  ///< 交易所时戳 hhmmssxxx (见文件头)
  int64_t ask_order;       ///< 卖方委托编号
  int64_t bid_order;       ///< 买方委托编号
  double price;            ///< 成交价格, 元
  uint64_t amount;         ///< 成交金额, 元
  uint32_t volumn;         ///< 成交数量, 股
  int32_t channel_no;      ///< 交易所通道号
  int32_t index;           ///< 成交编号
  char bs_flag;            ///< 买卖方向: 'B' 买成交 / 'S' 卖成交 / 'N' 未知 (集合竞价成交没有主动方)
  char function_code;      ///< 成交代码. 上交所: 只有 'F' 成交; 深交所: 'F' 成交 / 'C' 撤单
  bool is_szse;            ///< 深交所标识 (false = 上交所; 这条流只有沪深个股)
  fixed_chars<16> instrument_id;  ///< 标的代码, 同 MarketData::instrument_id
  fixed_chars<12> trading_day;    ///< 交易日, 同 MarketData::trading_day
  char order_kind;                ///< 委托类别 -- 文档标 **无效字段**, 不要读

  std::string_view symbol() const noexcept { return fixed_str(instrument_id); }
  std::string_view trade_date() const noexcept { return fixed_str(trading_day); }
  bool buyer_initiated() const noexcept { return bs_flag == 'B'; }
  bool is_cancel() const noexcept { return function_code == 'C'; }
};

struct TransactionExtra : Transaction {
  int64_t biz_index;  ///< 业务编号 (**仅上交所有效**; 深交所恒 0)
};

struct Order {
  uint64_t code;           ///< 标的代码的整数形式
  uint64_t localtime;      ///< 本地时戳, 纳秒
  uint64_t exchange_time;  ///< 交易所时戳 hhmmssxxx (见文件头)
  int64_t order;           ///< 委托编号
  double price;            ///< 委托价格, 元
  uint32_t volumn;         ///< 委托数量, 股
  int32_t channel_no;      ///< 交易所通道号
  /// 委托类别, **沪深独立定义**:
  ///   上交所: 'A' ADD 新增委托(报单) / 'D' DEL 删除委托(撤单) / 'S' STATUS 标的状态通知
  ///           -- 文档 3.2 NOTE 3: **SHM 服务不向下游发布 order_kind=='S' 的记录**, 环里不会有状态行
  ///   深交所: '1' 市价单 / '2' 限价单 / 'U' 本方最优
  char order_kind;
  /// 委托代码, **沪深独立定义, 联合 order_kind 使用**:
  ///   上交所 order_kind in {'A','D'}: 'B' 买单 / 'S' 卖单
  ///   上交所 order_kind == 'S':       'I' 进入开市竞价 / 'O' 进入连续竞价 / 'J' 进入收市竞价 / 'C' 收市 /
  ///                                   'V' 交易结束   (不发布, 见上)
  ///   深交所:                         'B' 买单 / 'S' 卖单
  /// 注意: 撤单**不**用这个字段表达 -- 上交所撤单是 order_kind=='D', 深交所撤单在成交流.
  char function_code;
  fixed_chars<16> instrument_id;  ///< 标的代码, 同 MarketData::instrument_id
  fixed_chars<12> trading_day;    ///< 交易日, 同 MarketData::trading_day

  std::string_view symbol() const noexcept { return fixed_str(instrument_id); }
  std::string_view trade_date() const noexcept { return fixed_str(trading_day); }
};

/// 上交所用 order_no + biz_index 做键 (两个都非零); 深交所用基础的 order 字段
/// (appl_seq_num), order_no / biz_index 恒为 0.
struct OrderExtra : Order {
  int64_t order_no;   ///< 原始委托号 (**仅上交所有效**)
  int64_t biz_index;  ///< 业务编号 (**仅上交所有效**)
};

struct OrderTransaction {
  BufferType type;
  union {
    Order order;
    Transaction transaction;
  };
};

/// L3 环的槽: order / transaction 混排, 前 4 字节 type 是判别式 (TypeOrderExtra / TypeTransactionExtra).
struct OrderTransactionExtra {
  BufferType type;
  union {
    OrderExtra order;
    TransactionExtra transaction;
  };
};

static_assert(sizeof(OrderTransactionExtra) == 120,
              "OrderTransactionExtra 必须是 120 字节 (L3 环的 stride)");

}  // namespace MDGateway

#endif  // MD_GATEWAY_MARKETDATA_H
