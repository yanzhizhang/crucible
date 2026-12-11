# ZZCB (cte::TermZZCB)

Source: slots 3 / 5 at 0xd2760 / 0xd3a00, slot 7 0xd22d0.
Engine: zzcb.r in families/decoded.hpp, output zzcb_out in runner.hpp. Config key: the Ema's half-life.

## State
- [+0xf8] = summed level-1 ASK size, [+0x100] = that level's price, [+0x108] = summed sell amount.
- Ema zzcb.r (weight [0x120], sum [0x128]); carried from yesterday's .jz (zzcb.r.sum / .wgt / .t, PM_QUIRKS 12).

## Slot 3 (trade; session, price > 0)
Side byte 0xff: [+0x108] += price * qty.

## Slot 5 (snapshot; session windows, clk > 0)
When the snapshot has an ask-1 size q: if q > 0, [+0xf8] += q and [+0x100] = ask-1 price.
If [+0x108] != 0: Ema.push(clk, [+0xf8] * [+0x100] / [+0x108]).

## Slot 7 (one output)
out = [0x128] / [0x120] (Ema mean), 0 when the weight [0x120] is 0.

## Open
None.
