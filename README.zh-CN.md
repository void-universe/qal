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

策略每根 bar 被调用一次，返回该 bar 的**目标持仓**。最简单的有用规则：收盘价在
SMA(20) 之上做多、之下做空——`samples/` 里所有样例都是这个形状：

```cpp
#include "qal/qal.h"
#include "qal/ta.h"

class SmaStrategy : public Strategy {
public:
    void on_bar(Timestamp now, const std::vector<Series>& market, BookTarget* out) {
        (void)now;
        const Series& s = market[0];          // 单品种
        std::vector<double> sma;
        TA::sma(s, 20, sma);                  // SMA(20)，每根 bar 一个值
        const double last = sma.back();

        LegTarget leg;
        leg.id = 0;                           // 池子下标
        leg.weight = 1.0;                     // 用满风险预算
        if (last != last)                     // NaN：还在预热
            leg.dir = 0;
        else
            leg.dir = (s[s.size() - 1].close > last) ? +1 : -1;

        out->legs.assign(1, leg);
    }
};

int main() {
    Series series;
    if (!series.load("bars.csv")) return 1;

    StrategyCfg scfg = {20, 2.0, 0.3, 10.0, 0.12, 999999.0, 1, 0.0, 0};
    EngineCfg   ecfg = {100000.0, 0.00012, 0.00015, 21, 0.0};

    SmaStrategy strat;
    std::vector<double> eq(series.size() + 1);
    std::vector<int>    pos(series.size() + 1);
    BtResult res;

    Engine engine(&strat);
    engine.run(series, ecfg, scfg, &res, &eq[0], &pos[0]);

    printf("equity %.2f  sharpe %.3f  mdd %.2f%%\n",
           res.equity_final, res.sharpe, res.mdd * 100.0);
}
```

引擎按 `权益 × (lev / margin) × weight` 定手，方向变化在**下一根开盘 ± 滑点**成交。

## 最小截面示例

多品种组合用 `Portfolio`：同一个 `Strategy` 交给它，`on_bar` 里的 `market` 变成整个
universe，你返回每天每个品种的目标方向和权重；定手、撮合、手续费、汇总损益都由组合层处理：

```cpp
std::vector<Series> market;          // 按 universe id 排列的行情
std::vector<LegSpec> specs;          // 对应合约规格：乘数/保证金率/最小手数/上限

MomentumBook strat;                  // 一个普通 Strategy，见 samples/cross_section
Portfolio book(market, specs, ecfg);
PortfolioResult res;
book.run(&strat, 0.0, &res);         // 0 = 关闭波动率目标
```

`on_bar` 里用 `market[k]` 取第 k 个品种，返回多条 `LegTarget{id, dir, weight}`。
完整可运行版本（8 个虚构品种、确定性行情）见
[`samples/cross_section`](samples/cross_section)。

## API 一览

| 类型 | 用途 |
| ---- | ---- |
| `Bar` | 一根 OHLC bar |
| `Order` | 方向、手数、市价/限价 |
| `Strategy` | `init()` + 唯一的 `on_bar(now, market, out)` 钩子 |
| `Engine` | 驱动 bar、撮合订单、计成本、强平 |
| `Series` | RAII 行情容器，带 CSV 读取 |
| `TA` | 批量指标：SMA、EMA、ATR、RSI、通道、标准差、MACD、SuperTrend |
| `TA_SMA`、`TA_ATR` … | 流式指标 —— 策略应该用这些 |
| `PositionTracker` | 净持仓、加权入场价、已实现盈亏 |
| `Portfolio` | 多品种逐日再平衡的组合驱动（通用，不含任何策略逻辑） |
| `BtResult` | 权益、年化、最大回撤、夏普、手续费 |

策略只能看到当前 bar，返回的市价单在**下一根开盘 ± 滑点**成交 —— 这个顺序就是无前视的全部保证。

只撮合市价单（下一根开盘 ± 滑点）；`Order` 的限价字段预留给后续执行模型。`EngineCfg.warmup`
只跳过前 N 根的信号，策略仍需用 `ready()` 自己挡指标预热。

指标的**流式**与**批量**两套 API：策略请用流式（`on_bar` 里用 `seen_` 游标逐 bar `update`，同一调用里读 `value`），批量版留给离线研究。详见 [docs/TA.md](docs/TA.md)。

## 样例

通用教科书规则，不含任何专有逻辑：

| 程序 | 规则 |
| ---- | ---- |
| `qal_sample_ma` | SMA(20) / SMA(60) 交叉 |
| `qal_sample_breakout` | 55 根 Donchian 通道突破 |
| `qal_sample_rsi` | RSI(14) 超卖/超买反转 |
| `qal_sample_supertrend` | SuperTrend（ATR 10、×3.0，原版默认参数） |
| `qal_sample_cross_section` | 20 根动量：多最强 2 个 / 空最弱 2 个 |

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
