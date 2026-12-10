"""toll: transaction costs (stamp duty, commission, lots, impact)."""

from __future__ import annotations

import datetime as dt

import numpy as np
import polars as pl
import pytest

from toll.costs import CostModel, round_lots, square_root_impact, stamp_duty_for



def test_stamp_duty_halved_in_2023() -> None:
    assert stamp_duty_for("2023-08-27") == 0.0010
    assert stamp_duty_for("2023-08-28") == 0.0005


def test_stamp_duty_is_sell_side_only() -> None:
    model = CostModel(stamp_duty=0.001, commission=0.0, min_commission=0.0, transfer_fee=0.0)
    trades = pl.DataFrame(
        {
            "ts": [dt.datetime(2024, 1, 2)] * 2,
            "symbol": ["600000", "600001"],
            "shares": [1000.0, -1000.0],
            "price": [10.0, 10.0],
        }
    )
    out = model.apply(trades)
    assert out["stamp_duty"][0] == 0.0
    assert out["stamp_duty"][1] == pytest.approx(10_000 * 0.001)


def test_minimum_commission_dominates_small_tickets() -> None:
    model = CostModel(commission=0.00025, min_commission=5.0)
    trades = pl.DataFrame(
        {
            "ts": [dt.datetime(2024, 1, 2)],
            "symbol": ["600000"],
            "shares": [100.0],
            "price": [30.0],  # 3000 CNY notional
        }
    )
    out = model.apply(trades)
    assert out["commission"][0] == 5.0
    assert out["cost_bps"][0] > 16  # ~17bp, not 2.5bp


def test_round_lots_is_side_aware() -> None:
    """Buys round down to whole lots; sells must stay exitable."""
    got = round_lots(np.array([150.0, -150.0, 99.0, -99.0]), 100)
    assert got[0] == 100.0  # buy rounds down
    assert got[1] == -150.0  # sell untouched
    assert got[2] == 0.0  # sub-lot buy is dropped
    assert got[3] == -99.0  # odd-lot sell survives


def test_square_root_impact_scaling() -> None:
    """Quadrupling size doubles impact -- the defining property."""
    small = square_root_impact(np.array([1e4]), np.array([1e6]), np.array([0.02]))
    big = square_root_impact(np.array([4e4]), np.array([1e6]), np.array([0.02]))
    assert big[0] / small[0] == pytest.approx(2.0)


def test_impact_with_zero_volume_is_finite() -> None:
    out = square_root_impact(np.array([1000.0]), np.array([0.0]), np.array([0.02]))
    assert np.isfinite(out).all()
    assert out[0] == 0.0


def test_impact_participation_is_capped() -> None:
    out = square_root_impact(np.array([1e9]), np.array([1e3]), np.array([0.02]))
    assert out[0] == pytest.approx(0.5 * 0.02)


def test_deadband_is_derived_not_constant() -> None:
    """A liquid megacap and an illiquid small cap must get different deadbands."""
    model = CostModel()
    liquid = model.deadband_threshold(20.0, 10_000, adv=5e7, sigma=0.018)
    illiquid = model.deadband_threshold(20.0, 10_000, adv=1e5, sigma=0.040)
    assert illiquid > liquid * 2
    assert liquid > model.stamp_duty  # never cheaper than the tax alone


def test_cost_components_sum_to_total() -> None:
    model = CostModel()
    trades = pl.DataFrame(
        {
            "ts": [dt.datetime(2024, 1, 2)] * 3,
            "symbol": ["600000", "600001", "300001"],
            "shares": [10_000.0, -8_000.0, 5_000.0],
            "price": [12.0, 25.0, 40.0],
            "adv": [1e6, 2e6, 5e5],
            "sigma": [0.02, 0.018, 0.03],
        }
    )
    out = model.apply(trades)
    parts = (
        out["commission"]
        + out["stamp_duty"]
        + out["transfer_fee"]
        + out["impact_temporary"]
        + out["impact_permanent"]
    )
    assert parts.to_numpy() == pytest.approx(out["cost_total"].to_numpy())


def test_cost_model_validates_parameters() -> None:
    with pytest.raises(ValueError, match="permanent_fraction"):
        CostModel(permanent_fraction=1.5)
    with pytest.raises(ValueError, match="lot_size"):
        CostModel(lot_size=0)

