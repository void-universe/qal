简体中文 | [English](README.md)

# QAL — 量化抽象层（Quant Abstract Layer）

一个零依赖的 C++ 期货回测内核。

QAL 把**策略想做什么**（订单）和**订单怎么成交**（成交价、滑点、手续费、持仓跟踪、保证金强平）分开，执行口径集中在一处，便于用可手算的模拟来验证。

- **仅 C++98** —— 无第三方依赖，除 `std::vector` 外不用其他 STL。
- **确定性** —— 同样的行情 + 同样的配置 ⇒ 同样的权益，精确到分。
- **快** —— 引擎约 5 ns / 根 bar（见 [docs/PERFORMANCE.md](docs/PERFORMANCE.md)）。
- **结构性无前视** —— 策略只能看到当前 bar，订单在**下一根开盘**成交。
- 单元测试 + 黄金测试钉死手算数值。

## 快速开始

```bash
git clone https://github.com/void-universe/qal.git
cd qal
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure     # 81 checks
```

用自带的测试数据跑一个样例策略：

```bash
./build/qal_sample_ma tests/data/simple.csv
```

Visual Studio：

```bash
cmake -S . -B build-vs -G "Visual Studio 17 2022" -A x64
# 打开 build-vs/qal.slnx，包含 qal / qal_tests / qal_bench /
# qal_sample_ma / qal_sample_breakout / qal_sample_rsi / qal_sample_supertrend
```

> CMake 在**配置阶段**生成工程文件。新增 target 后要重跑
> `cmake -S . -B build-vs ...`，只跑 `cmake --build` 不会出现新项目。

## 最小示例

```cpp
#include "qal/qal.h"

class MyStrategy : public Strategy {
public:
    void init(const StrategyCfg&) {}
    void warmup_bar(const Bar&) {}

    int on_bar(const Bar& bar, int position, double equity, Order* out, int max_orders) {
        if (position != 0 || max_orders < 1) return 0;
        out[0].side = SIDE_BUY;
        out[0].offset = OFFSET_OPEN;
        out[0].size = 1;
        out[0].type = TYPE_MARKET;
        out[0].price = 0.0;
        out[0].lever = 1.0;
        return 1;
    }
};

int main() {
    Series series;
    if (!series.load("bars.csv")) return 1;

    StrategyCfg scfg = {20, 2.0, 0.3, 10.0, 0.12, 999999.0, 1, 0.0, 0};
    EngineCfg   ecfg = {100000.0, 0.00012, 0.00015, 21, 0.0};

    MyStrategy strat;
    strat.init(scfg);

    std::vector<double> eq(series.size() + 1);
    std::vector<int>    pos(series.size() + 1);
    BtResult res;

    Engine engine(&strat);
    engine.run(series, ecfg, scfg, &res, &eq[0], &pos[0]);

    printf("equity %.2f  sharpe %.3f  mdd %.2f%%\n",
           res.equity_final, res.sharpe, res.mdd * 100.0);
}
```

## 最小截面示例

单品种策略用 `Engine`；多品种的组合用 `Portfolio`。你只需要给出**每天每个品种的目标方向和权重**，定手、撮合、手续费、汇总损益都由组合层处理：

```cpp
std::map<std::string, Series> market;          // "P0" .. "P7" -> 行情
std::map<std::string, LegSpec> specs;          // 乘数 / 保证金率 / 最小手数 / 上限
std::vector<BookTarget> books;

for (int d = 20; d < n; d++) {                 // 20 根动量
    std::vector<std::pair<double, std::string> > rank;
    for (int k = 0; k < prods; k++)
        rank.push_back(std::make_pair(
            market[names[k]][d].close / market[names[k]][d - 20].close - 1.0,
            names[k]));
    std::sort(rank.begin(), rank.end());

    BookTarget book;
    book.day = day[d];
    for (int k = 0; k < prods; k++) {
        LegTarget leg;
        leg.prod   = names[k];
        leg.dir    = 0;
        leg.weight = 0.0;
        book.legs.push_back(leg);
    }
    book.legs[index_of(rank.back().second)].dir    = +1;   // 多最强
    book.legs[index_of(rank.back().second)].weight = 1.0;
    book.legs[index_of(rank.front().second)].dir    = -1;  // 空最弱
    book.legs[index_of(rank.front().second)].weight = 1.0;
    books.push_back(book);
}

Portfolio book(books, market, specs, ecfg);
PortfolioResult res;
book.run(0.0, &res);        // 0 = 关闭波动率目标
```

完整可运行版本（8 个虚构品种、确定性行情）见
[`samples/cross_section`](samples/cross_section)。

## API 一览

| 类型 | 用途 |
| ---- | ---- |
| `Bar` | 一根 OHLC bar |
| `Order` | 方向、手数、市价/限价 |
| `Strategy` | `init()` / `warmup_bar()` / `on_bar()` |
| `Engine` | 驱动 bar、撮合订单、计成本、强平 |
| `Series` | RAII 行情容器，带 CSV 读取 |
| `TA` | 批量指标：SMA、EMA、ATR、RSI、通道、标准差、MACD、SuperTrend |
| `TA_SMA`、`TA_ATR` … | 流式指标 —— 策略应该用这些 |
| `PositionTracker` | 净持仓、加权入场价、已实现盈亏 |
| `Portfolio` | 多品种逐日再平衡的组合驱动（通用，不含任何策略逻辑） |
| `BtResult` | 权益、年化、最大回撤、夏普、手续费 |

策略只能看到当前 bar，返回的市价单在**下一根开盘 ± 滑点**成交 —— 这个顺序就是无前视的全部保证。

指标的**流式**与**批量**两套 API：策略请用流式（`warmup_bar` 里 `update`，`on_bar` 里 `value`），批量版留给离线研究。详见 [docs/TA.md](docs/TA.md)。

## 样例

通用教科书规则，不含任何专有逻辑：

| 程序 | 规则 |
| ---- | ---- |
| `qal_sample_ma` | SMA(20) / SMA(60) 交叉 |
| `qal_sample_breakout` | 55 根 Donchian 通道突破 |
| `qal_sample_rsi` | RSI(14) 超卖/超买反转 |
| `qal_sample_supertrend` | SuperTrend（ATR 10、×3.0，原版默认参数） |

```bash
./build/qal_sample_breakout tests/data/simple.csv
```

## 文档

- [docs/PERFORMANCE.md](docs/PERFORMANCE.md) —— 吞吐、缓存行为、性能剖析
- [docs/TA.md](docs/TA.md) —— 技术指标
- [docs/GOLDEN_TEST.md](docs/GOLDEN_TEST.md) —— 手算的黄金场景

代码全程使用 Doxygen 注释，可用 `doxygen Doxyfile` 生成 HTML 文档。

## 许可证

MIT，见 [LICENSE](LICENSE)。
