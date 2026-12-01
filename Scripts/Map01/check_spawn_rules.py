# -*- coding: utf-8 -*-
"""
按 游戏设计/09_章节地图与关卡怪物配置规则.md 检查骷髅山谷三关的布怪（离线，读 gen_layout.py + Map01_StageNN_Layout.json）。

用法：python3 check_spawn_rules.py        → 打印每条规则的结果（✅ 通过 / ⚠️ 偏离建议 / ❌ 违反）
"""
import json, math, os, sys, collections, heapq

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_layout as GL  # noqa: E402

A, B, C = 1, 2, 3
EXPECT = {  # 09 文档第 5 节
    1: dict(areas=4, minions=18, path_m=121, structure="tree"),
    2: dict(areas=7, minions=31, path_m=135, structure="mixed"),
    3: dict(areas=10, minions=43, path_m=199, structure="loop"),
}
TYPE_SCALE = {A: 1.0, B: 1.12, C: 0.92}
BOSS_SCALE = {1: 1.5, 2: 1.65, 3: 1.8}

OK, WARN, BAD = "✅", "⚠️", "❌"


def size_band(m2, n):
    """第 5 节第 2 条：≥600 m² → 5～6；300 左右 → 4；200 左右 → 3。中间值按相邻两档都算合理。"""
    if m2 >= 600:
        ok = n in (5, 6)
    elif m2 >= 450:
        ok = n in (4, 5)
    elif m2 >= 250:
        ok = n in (3, 4)   # 300 左右 → 4，偏小的放 3 也接受
    else:
        ok = n == 3
    return ok


def check(stage):
    S = GL.STAGES[stage]
    data, areas, corridors = GL.build(stage)
    lay = json.load(open(os.path.join(HERE, "Map01_Stage%02d_Layout.json" % stage), encoding="utf-8"))
    res = []
    add = lambda lvl, msg: res.append((lvl, msg))

    # 布局文件是否就是 gen_layout 当前定义生成的
    same = [(m["group"], m["base_id"]) for m in lay["monsters"]] == [(m["group"], m["base_id"]) for m in data["monsters"]]
    add(OK if same else BAD, "布局 JSON 与 gen_layout.py 当前定义一致" if same else "布局 JSON 与 gen_layout.py 不一致，需要重新生成")
    if lay.get("problems"):
        add(BAD, "生成器报告的问题：%s" % lay["problems"])

    combat = [n for n, a in areas.items() if a["kind"] == "normal"]
    boss_area = [n for n, a in areas.items() if a["kind"] == "boss"][0]
    entry = [n for n, a in areas.items() if a["kind"] == "entry"][0]
    by_area = collections.defaultdict(collections.Counter)
    for m in lay["monsters"]:
        by_area[m["group"]][9 if m["boss"] else m["base_id"] % 10] += 1
    E = EXPECT[stage]

    # 数量
    add(OK if len(combat) == E["areas"] else BAD, "战斗区数量 %d（要求 %d）" % (len(combat), E["areas"]))
    total = sum(c[A] + c[B] + c[C] for c in by_area.values())
    add(OK if total == E["minions"] else BAD, "小怪总数 %d（文档 %d）" % (total, E["minions"]))

    # 第 5 节第 1 条：入口无怪、Boss 区只有 Boss
    add(OK if not by_area[entry] else BAD, "入口区无怪" if not by_area[entry] else "入口区有怪 %s" % dict(by_area[entry]))
    bc = by_area[boss_area]
    add(OK if bc == collections.Counter({9: 1}) else BAD, "Boss 区只有 1 个 Boss" if bc == collections.Counter({9: 1}) else "Boss 区内容 %s" % dict(bc))

    # ID / 体型
    bad_id = [m["name"] for m in lay["monsters"] if m["base_id"] // 10 != 110 + stage]
    add(OK if not bad_id else BAD, "怪物 ID 都属于第 1 章第 %d 关（11%d1/2/3/9）" % (stage, stage) if not bad_id else "ID 不属于本关：%s" % bad_id)
    bad_sc = [m["name"] for m in lay["monsters"]
              if abs(m["scale"] - (BOSS_SCALE[stage] if m["boss"] else TYPE_SCALE[m["base_id"] % 10])) > 1e-3]
    add(OK if not bad_sc else BAD, "体型 A1.0 / B1.12 / C0.92 / Boss %.2f" % BOSS_SCALE[stage] if not bad_sc else "体型不对：%s" % bad_sc)

    # 每区 3～6、面积匹配
    for n in combat:
        c = by_area[n]
        k = c[A] + c[B] + c[C]
        m2 = lay["area_stats"][n]["area_m2"]
        lbl = "%s（%s，%d m²）A/B/C=%d/%d/%d" % (areas[n]["label"], n, m2, c[A], c[B], c[C])
        if not 3 <= k <= 6:
            add(BAD, "%s：%d 只，超出 3～6" % (lbl, k))
        elif not size_band(m2, k):
            add(WARN, "%s：%d 只，和面积档位不太匹配" % (lbl, k))
    # C 规则
    c2 = [n for n in combat if by_area[n][C] == 2]
    c_over = [n for n in combat if by_area[n][C] > 2]
    c_only = [n for n in combat if by_area[n][C] and not (by_area[n][A] or by_area[n][B])]
    c_none = [n for n in combat if by_area[n][C] == 0]
    add(OK if not c_over else BAD, "C 每区 ≤ 2" if not c_over else "C 超过 2 只：%s" % c_over)
    add(OK if len(c2) * 2 <= len(combat) else WARN, "C=2 的区 %d / %d（绝大多数区 1 只）" % (len(c2), len(combat)))
    add(OK if not c_only else BAD, "没有只放 C 的区" if not c_only else "只放 C 的区：%s" % c_only)
    if c_none:
        add(OK, "没有 C 的区：%s（规则不要求每区都有 C）" % c_none)

    # 图结构
    adj = collections.defaultdict(set)
    for _, _, (a, b) in corridors:
        adj[a].add(b); adj[b].add(a)
    nodes = list(areas)
    loops = len(corridors) - len(nodes) + 1
    dead = [n for n in combat if len(adj[n]) == 1]
    centers = {n: (sum(r[0] for r in a["rects"]) / len(a["rects"]), sum(r[1] for r in a["rects"]) / len(a["rects"])) for n, a in areas.items()}

    # 主线：入口 → Boss 最短路（区域中心距离）
    dist = {entry: 0.0}; prev = {}; pq = [(0.0, entry)]
    while pq:
        d, u = heapq.heappop(pq)
        if d > dist.get(u, 1e18):
            continue
        for v in adj[u]:
            nd = d + math.dist(centers[u], centers[v])
            if nd < dist.get(v, 1e18):
                dist[v] = nd; prev[v] = u; heapq.heappush(pq, (nd, v))
    path = [boss_area]
    while path[-1] != entry:
        path.append(prev[path[-1]])
    path.reverse()
    main = set(path)
    st = E["structure"]
    if st == "tree":
        ok = loops == 0 and dead
        add(OK if ok else BAD, "结构：树状、有支线死路（环 %d，死路 %s）" % (loops, [areas[d]["label"] for d in dead]))
    elif st == "mixed":
        ok = loops >= 1 and 0 < len(dead) <= 2
        add(OK if ok else WARN, "结构：有环路、少量支线（环 %d，死路 %s）" % (loops, [areas[d]["label"] for d in dead]))
    else:
        ok = loops >= 3 and len(dead) <= 1
        add(OK if ok else WARN, "结构：以环路为主、几乎无死路（环 %d，死路 %s）" % (loops, [areas[d]["label"] for d in dead]))
    add(OK, "主线（区域中心连线估算）：%s，约 %.0f m；文档实测寻路 %d m"
        % (" → ".join(areas[p]["label"] for p in path), dist[boss_area] + math.dist(centers[boss_area], areas[boss_area]["boss_pos"]) * 0, E["path_m"]))

    # 第 4 条：全 B+C 的“硬骨头”区最多 1 个，而且在支线上
    hard = [n for n in combat if by_area[n][A] == 0]
    for n in hard:
        on_side = n not in main
        add(OK if on_side else BAD, "硬骨头区（无 A）%s：%s" % (areas[n]["label"], "在支线上" if on_side else "在主线上"))
    if len(hard) > 1:
        add(BAD, "硬骨头区超过 1 个：%s" % hard)
    # A、B 是主体
    weak = [n for n in combat if by_area[n][A] + by_area[n][B] < by_area[n][C] * 2]
    add(OK if not weak else WARN, "每区 A+B 是主体（≥ C 的 2 倍）" if not weak else "A+B 不够主体：%s" % weak)

    # 第 5 条：Boss 前厅偏 B
    ante = [n for n in adj[boss_area]]
    for n in ante:
        c = by_area[n]
        add(OK if c[B] > c[A] else BAD, "Boss 前厅 %s A/B/C=%d/%d/%d：%s" % (areas[n]["label"], c[A], c[B], c[C], "偏 B" if c[B] > c[A] else "不偏 B"))

    # 第 6 条：距离与朝向
    def doorway(area, toward):
        cx, cy = centers[area]; tx, ty = toward
        L = math.hypot(tx - cx, ty - cy); ux, uy = (tx - cx) / L, (ty - cy) / L
        d = 0.0
        while d < L and any(GL.point_in_rect(cx + ux * d, cy + uy * d, r) for r in areas[area]["rects"]):
            d += 0.25
        return (cx + ux * d, cy + uy * d)
    near_in, near_other, face_bad = [], [], []
    for n in combat:
        door = doorway(n, centers[areas[n]["approach"]])
        others = [doorway(n, centers[o]) for o in adj[n] if o != areas[n]["approach"]]
        for m in lay["monsters"]:
            if m["group"] != n:
                continue
            x, y = m["x"] / 100, m["y"] / 100
            if math.hypot(x - door[0], y - door[1]) < 7 - 1e-6:
                near_in.append(m["name"])
            if any(math.hypot(x - d[0], y - d[1]) < 3.5 - 1e-6 for d in others):
                near_other.append(m["name"])
            want = math.degrees(math.atan2(door[1] - y, door[0] - x))
            diff = abs((m["yaw"] - want + 180) % 360 - 180)
            if diff > 30:
                face_bad.append("%s(%.0f°)" % (m["name"], diff))
    add(OK if not near_in else BAD, "离玩家入口 ≥ 7 m" if not near_in else "离入口不足 7 m：%s" % near_in)
    add(OK if not near_other else BAD, "离其它通道口 ≥ 3.5 m" if not near_other else "离通道口不足 3.5 m：%s" % near_other)
    add(OK if not face_bad else BAD, "全部面朝玩家进来的方向（±25° 随机内）" if not face_bad else "朝向偏差大：%s" % face_bad)

    # 第 7 条：形状互不相同（矩形组合签名）
    sig = collections.Counter(tuple(sorted((round(r[2]), round(r[3])) for r in areas[n]["rects"])) for n in combat)
    dup = [s for s, k in sig.items() if k > 1]
    add(OK if not dup else WARN, "战斗区形状互不相同" if not dup else "有形状重复：%s" % dup)
    return res


if __name__ == "__main__":
    for st in (1, 2, 3):
        print("\n==== 第 1 章 第 %d 关 ====" % st)
        for lvl, msg in check(st):
            print(lvl, msg)
