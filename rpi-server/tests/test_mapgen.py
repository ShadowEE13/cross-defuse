import random
import time

import pytest

from crossdefuse.mapgen import (
    CLUE_CHARS, EMPTY, EXIT, TRAP, GameMap, MapGenError, bfs, check, generate, move, safe_path,
)

SEEDS = range(1000)


@pytest.fixture(scope="module")
def maps():
    return [generate(seed) for seed in SEEDS]


def test_1000_seeds_all_valid(maps):
    for seed, m in zip(SEEDS, maps):
        assert check(m) == [], f"seed {seed}:\n{m.render()}"


def test_shape_and_counts(maps):
    for m in maps:
        assert (m.width, m.height) == (8, 8)
        assert len(m.cells) == 64
        assert set(m.cells) <= set(EMPTY + TRAP + EXIT + CLUE_CHARS)
        assert m.cells.count(EXIT) == 1
        assert len(m.traps) == 12
        assert sorted(m.clues) == [1, 2]
        assert m.start[1] == 7 and m.exit[1] == 0
        assert m.cell(m.start) == EMPTY       # v0.4：起點一定是空格


def test_safe_path_to_exit_and_clues(maps):
    for m in maps:
        for target in [m.exit, *m.clues.values()]:
            path = safe_path(m, m.start, target)
            assert path is not None
            assert path[0] == m.start and path[-1] == target
            assert not any(m.is_trap(p) for p in path)
            # 每一步只走一格
            for a, b in zip(path, path[1:]):
                assert abs(a[0] - b[0]) + abs(a[1] - b[1]) == 1


def test_traps_block_the_straight_route(maps):
    for m in maps:
        free = bfs(m, m.start, avoid_traps=False)[m.exit]
        safe = bfs(m, m.start)[m.exit]
        assert safe > free


def test_clues_not_next_to_start(maps):
    for m in maps:
        for p in m.clues.values():
            assert abs(p[0] - m.start[0]) + abs(p[1] - m.start[1]) >= 3


def test_same_seed_same_map():
    assert generate(42) == generate(42)
    assert generate(random.Random(7)) == generate(random.Random(7))
    assert len({generate(s).cells for s in range(50)}) > 45


def test_map_line_fits_protocol(maps):
    for m in maps:
        line = m.to_map_line()
        assert line.startswith("MAP,8,8,")
        assert len(line) <= 95
    assert maps[0].to_pos_line() == f"POS,{maps[0].start[0]},{maps[0].start[1]}"


def test_round_trip(maps):
    for m in maps[:50]:
        assert GameMap.from_field(m.width, m.height, m.to_field(), m.start) == m


def test_from_field_rejects_bad_input():
    with pytest.raises(ValueError):
        GameMap.from_field(3, 3, "..E", (0, 2))
    with pytest.raises(ValueError):
        GameMap.from_field(3, 3, "..E...X..", (0, 2))
    with pytest.raises(ValueError):
        GameMap.from_field(3, 3, ".........", (0, 2))


def test_other_sizes_and_settings():
    m = generate(1, width=8, height=5, n_traps=8, n_clues=3)
    assert (m.width, m.height) == (8, 5) and sorted(m.clues) == [1, 2, 3]
    assert check(m) == []
    m = generate(1, n_traps=0, require_detour=False)
    assert m.traps == []
    # 只剩按鈕線索（摩斯碼被砍）
    assert sorted(generate(3, n_clues=1).clues) == [1]


def test_impossible_settings_raise():
    with pytest.raises(MapGenError):
        generate(0, n_traps=40)
    with pytest.raises(MapGenError):
        generate(0, n_clues=0)
    with pytest.raises(MapGenError):
        generate(0, width=2, height=2)
    with pytest.raises(MapGenError):
        generate(0, n_traps=0, require_detour=True, max_tries=20)   # 沒陷阱就不可能要繞路


def test_fast_enough():
    t = time.perf_counter()
    for s in range(200):
        generate(s)
    assert time.perf_counter() - t < 2.0


# ---------- 平台移動 ----------
FIELD = (
    "E......."
    "........"
    "........"
    "........"
    "........"
    "........"
    ".T......"
    "........"
)
M = GameMap.from_field(8, 8, FIELD, (1, 7))


def test_move_normal():
    r = move(M, (1, 7), "RIGHT")
    assert r.pos == (2, 7) and r.moved


def test_move_into_spike_ball_is_a_normal_move():
    # v0.4：尖刺球格跟一般格子一樣，沒有挑戰、不鎖住、不退回
    r = move(M, (1, 7), "UP")          # (1,6) 是尖刺球
    assert r.pos == (1, 6) and r.moved
    r = move(M, (1, 6), "UP")          # 從尖刺球格走出去也一樣
    assert r.pos == (1, 5) and r.moved


def test_move_result_has_no_challenge_fields():
    r = move(M, (1, 7), "UP")
    assert not hasattr(r, "challenge") and not hasattr(r, "prev")


def test_move_into_wall_does_nothing():
    r = move(M, (1, 7), "DOWN")
    assert r.pos == (1, 7) and not r.moved
    r = move(M, (0, 0), "LEFT")
    assert r.pos == (0, 0) and not r.moved


def test_move_onto_exit_and_clue():
    m = GameMap.from_field(3, 3, "E1.......", (0, 2))
    assert move(m, (0, 1), "UP").pos == (0, 0)   # 出口可以進去
    assert move(m, (1, 1), "UP").pos == (1, 0)   # 線索格也可以


def test_move_accepts_lowercase_and_rejects_unknown():
    assert move(M, (1, 7), "right").pos == (2, 7)
    with pytest.raises(ValueError):
        move(M, (1, 7), "X")
    with pytest.raises(ValueError):
        move(M, (1, 7), "R")          # 只用完整單字


def test_check_rejects_bad_start_or_exit():
    # 起點在尖刺球上、在線索上、在出口上都不合格（起點一定是空格）
    assert check(GameMap(3, 3, "E....T...", (2, 1)), require_detour=False) == ["起點不是空格"]
    assert check(GameMap(3, 3, "E...1....", (1, 1)), require_detour=False) == ["起點不是空格"]
    assert check(GameMap(3, 3, "E........", (0, 0)), require_detour=False) == ["起點不是空格"]
    # 出口要剛好一個
    assert check(GameMap(3, 3, "EE.......", (0, 2)), require_detour=False) == ["出口 E 不是剛好一個"]
    assert check(GameMap(3, 3, ".........", (0, 2)), require_detour=False) == ["出口 E 不是剛好一個"]
