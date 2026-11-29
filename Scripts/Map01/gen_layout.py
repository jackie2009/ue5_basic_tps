# -*- coding: utf-8 -*-
"""
Map01 第一关白模布局生成器（离线计算，输出 JSON 给 UE 编辑器脚本使用）。

坐标：设计用米，输出用厘米。X = 草图向右，Y = 草图向下（UE 顶视图里同样是 +X / +Y）。
地面 = 若干旋转矩形（区域 + 走廊）的并集；围墙 = 并集外轮廓逐边生成。
"""
import json, math, random
import numpy as np
import cv2

RES = 0.1  # 光栅分辨率 10cm

# ---------------------------------------------------------------- 区域设计
# rect: (cx, cy, sx, sy, yaw_deg)
AREAS = {
    "Area0_Entry": dict(kind="entry", label="入口", rects=[
        (0, 0, 16, 14, 0), (-5, 5, 10, 8, 20)], wall_h=3.0),
    "Area1_Side": dict(kind="normal", label="侧翼·狭长", rects=[
        (30, -13, 24, 14, -18), (40, -21, 9, 8, 10)], wall_h=3.0),
    "Area2_Hub": dict(kind="normal", label="枢纽·立柱", rects=[
        (18, 32, 26, 20, 10), (8, 41, 14, 12, -25)], wall_h=3.5),
    "Area3_Open": dict(kind="normal", label="开阔·大场", rects=[
        (53, 19, 32, 26, 5), (65, 9, 16, 12, 30)], wall_h=3.0),
    "Area4_Tight": dict(kind="normal", label="紧凑·小场", rects=[
        (46, 53, 18, 15, -10)], wall_h=3.0),
    "Area5_Boss": dict(kind="boss", label="Boss", rects=[
        (89, 48, 30, 28, 0), (89, 48, 25, 25, 45), (104, 50, 7, 12, 0)], wall_h=5.0),
}

# 走廊：两端点 + 宽度（只按草图连线：入口-侧翼、入口-枢纽、枢纽-开阔、枢纽-紧凑、紧凑-Boss）
CORRIDORS = [
    ("Corr_Entry_Side",  (6, -3),  (20, -9),  5.0),
    ("Corr_Entry_Hub",   (3, 6),   (13, 23),  6.0),
    ("Corr_Hub_Open",    (29, 30), (38, 25),  7.0),
    ("Corr_Hub_Tight",   (27, 39), (39, 48),  4.0),
    ("Corr_Tight_Boss",  (53, 51), (74, 49),  5.0),
]

# 区域内障碍（绿块）：(cx, cy, sx, sy, h, yaw)
OBSTACLES = {
    "Area0_Entry": [(-6, -4, 1.2, 1.2, 1.0, 15)],                      # 一块小石墩，纯装饰
    "Area1_Side": [(27, -10, 5, 0.8, 1.0, -18), (34, -15, 5, 0.8, 1.0, -18)],  # 两道矮掩体墙
    "Area2_Hub": [(13, 28, 1.6, 1.6, 4, 10), (23, 30, 1.6, 1.6, 4, 10),
                  (12, 37, 1.6, 1.6, 4, 10), (22, 39, 1.6, 1.6, 4, 10)],       # 四根立柱
    "Area3_Open": [(54, 20, 6, 4, 2.5, 5)],                              # 中央大石台
    "Area4_Tight": [(41, 48, 2, 2, 1.5, 20), (51, 57, 2, 2, 1.5, -10)],  # 两个箱子
    "Area5_Boss": [(81, 40, 2, 2, 5, 45), (97, 40, 2, 2, 5, 45),
                   (81, 56, 2, 2, 5, 45), (97, 56, 2, 2, 5, 45)],        # 四角石柱
}

# 每区怪物：(MonsterBaseID, 数量)；BaseID 进编辑器后按表核对
SPAWNS = {
    "Area1_Side":  [(31, 4)],
    "Area2_Hub":   [(31, 4), (302, 1)],
    "Area3_Open":  [(31, 5), (302, 1)],
    "Area4_Tight": [(31, 2), (302, 1)],
    "Area5_Boss":  [(301, 1)],
}
# 怪物朝向：看向区域入口
AREA_ENTRANCE = {
    "Area1_Side": (20, -9), "Area2_Hub": (13, 23), "Area3_Open": (38, 25),
    "Area4_Tight": (39, 48), "Area5_Boss": (74, 49),
}

PLAYER_START = (-3, -1, 0)  # 位置 + 朝向（之后自动对准入口-枢纽走廊）
WALL_T = 0.5
FLOOR_T = 0.5


def rect_poly(cx, cy, sx, sy, yaw):
    a = math.radians(yaw)
    c, s = math.cos(a), math.sin(a)
    pts = []
    for dx, dy in [(-sx/2, -sy/2), (sx/2, -sy/2), (sx/2, sy/2), (-sx/2, sy/2)]:
        pts.append((cx + dx*c - dy*s, cy + dx*s + dy*c))
    return pts


def corridor_rect(p0, p1, w, overlap=1.5):
    (x0, y0), (x1, y1) = p0, p1
    L = math.hypot(x1-x0, y1-y0) + overlap*2
    return ((x0+x1)/2, (y0+y1)/2, L, w, math.degrees(math.atan2(y1-y0, x1-x0)))


def all_rects():
    out = []
    for name, a in AREAS.items():
        for i, r in enumerate(a["rects"]):
            out.append((name, f"{name}_Floor{i}", r))
    for name, p0, p1, w in CORRIDORS:
        out.append((name, f"{name}_Floor", corridor_rect(p0, p1, w)))
    return out


def build_mask(rects):
    pts = np.array([p for _, _, r in rects for p in rect_poly(*r)])
    mn = pts.min(0) - 5
    mx = pts.max(0) + 5
    W = int((mx[0]-mn[0])/RES)+1
    H = int((mx[1]-mn[1])/RES)+1
    mask = np.zeros((H, W), np.uint8)
    for _, _, r in rects:
        poly = np.array([[(x-mn[0])/RES, (y-mn[1])/RES] for x, y in rect_poly(*r)], np.int32)
        cv2.fillPoly(mask, [poly], 255)
    return mask, mn


def to_world(px, py, mn):
    return (px*RES + mn[0], py*RES + mn[1])


def walls_from_mask(mask, mn, rects_by_area):
    cnts, _ = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
    assert len(cnts) == 1, f"地面不连通: {len(cnts)} 块"
    approx = cv2.approxPolyDP(cnts[0], 2.5, True)[:, 0, :]  # 25cm 容差
    walls = []
    n = len(approx)
    for i in range(n):
        a = to_world(*approx[i], mn)
        b = to_world(*approx[(i+1) % n], mn)
        L = math.hypot(b[0]-a[0], b[1]-a[1])
        if L < 0.3:
            continue
        mx_, my_ = (a[0]+b[0])/2, (a[1]+b[1])/2
        nx, ny = -(b[1]-a[1])/L, (b[0]-a[0])/L
        # 判断法线朝外：法线方向 0.5m 处不在地面里
        tx, ty = mx_ + nx*0.5, my_ + ny*0.5
        px, py = int((tx-mn[0])/RES), int((ty-mn[1])/RES)
        inside = 0 <= py < mask.shape[0] and 0 <= px < mask.shape[1] and mask[py, px] > 0
        if inside:
            nx, ny = -nx, -ny
        cx, cy = mx_ + nx*WALL_T/2, my_ + ny*WALL_T/2
        # 墙高取最近区域的设定
        best, bd = None, 1e9
        for an, a_ in AREAS.items():
            for r in a_["rects"]:
                d = math.hypot(r[0]-mx_, r[1]-my_)
                if d < bd:
                    bd, best = d, an
        h = AREAS[best]["wall_h"]
        # 走廊段墙矮一点
        for cn, p0, p1, w in CORRIDORS:
            cr = corridor_rect(p0, p1, w)
            if point_in_rect(mx_, my_, cr, pad=0.6) and not any(point_in_rect(mx_, my_, r, pad=-0.3) for a_ in AREAS.values() for r in a_["rects"]):
                h = 2.5
        walls.append(dict(cx=cx, cy=cy, length=L + WALL_T, h=h,
                          yaw=math.degrees(math.atan2(b[1]-a[1], b[0]-a[0])), near=best))
    return walls, approx


def point_in_rect(x, y, r, pad=0.0):
    cx, cy, sx, sy, yaw = r
    a = math.radians(-yaw)
    dx, dy = x-cx, y-cy
    lx = dx*math.cos(a) - dy*math.sin(a)
    ly = dx*math.sin(a) + dy*math.cos(a)
    return abs(lx) <= sx/2 + pad and abs(ly) <= sy/2 + pad


def place_monsters(seed=11):
    rng = random.Random(seed)
    out = []
    for area, groups in SPAWNS.items():
        rects = AREAS[area]["rects"]
        obs = OBSTACLES.get(area, [])
        ex, ey = AREA_ENTRANCE[area]
        placed = []
        if area == "Area5_Boss":
            cx, cy = rects[0][0] + 5, rects[0][1]  # 场地中心略偏里
            yaw = math.degrees(math.atan2(ey-cy, ex-cx))
            out.append(dict(area=area, base_id=301, x=cx, y=cy, yaw=yaw, boss=True))
            continue
        for bid, cnt in groups:
            for _ in range(cnt):
                for _try in range(2000):
                    r = rng.choice(rects)
                    lx = rng.uniform(-r[2]/2+2.0, r[2]/2-2.0)
                    ly = rng.uniform(-r[3]/2+2.0, r[3]/2-2.0)
                    a = math.radians(r[4])
                    x = r[0] + lx*math.cos(a) - ly*math.sin(a)
                    y = r[1] + lx*math.sin(a) + ly*math.cos(a)
                    if math.hypot(x-ex, y-ey) < 7:  # 不贴着入口刷
                        continue
                    if any(point_in_rect(x, y, (o[0], o[1], o[2], o[3], o[5]), pad=1.2) for o in obs):
                        continue
                    if any(math.hypot(x-p[0], y-p[1]) < 3.0 for p in placed):
                        continue
                    break
                placed.append((x, y))
                yaw = math.degrees(math.atan2(ey-y, ex-x)) + rng.uniform(-25, 25)
                out.append(dict(area=area, base_id=bid, x=x, y=y, yaw=yaw, boss=False))
    return out


def area_stats(rects_all):
    stats = {}
    for name, a in AREAS.items():
        m, mn = build_mask([(name, "", r) for r in a["rects"]])
        area_m2 = (m > 0).sum() * RES * RES
        pts = np.array([p for r in a["rects"] for p in rect_poly(*r)])
        span = pts.max(0) - pts.min(0)
        stats[name] = dict(area_m2=round(float(area_m2)), span_m=[round(float(span[0]), 1), round(float(span[1]), 1)])
    return stats


def main():
    rects = all_rects()
    mask, mn = build_mask(rects)
    walls, outline = walls_from_mask(mask, mn, None)
    monsters = place_monsters()

    # 出生点朝向：看向入口-枢纽走廊口
    px, py, _ = PLAYER_START
    pyaw = math.degrees(math.atan2(6 - py, 3 - px))

    cm = lambda v: round(v*100, 1)
    data = dict(
        units="cm",
        floor_thickness=cm(FLOOR_T),
        wall_thickness=cm(WALL_T),
        floors=[dict(group=g, name=n, cx=cm(r[0]), cy=cm(r[1]), sx=cm(r[2]), sy=cm(r[3]), yaw=round(r[4], 2),
                     z_offset=(-0.5 if g.startswith("Corr") else 0.0)) for g, n, r in rects],
        walls=[dict(name=f"Wall_{i:03d}", group=w["near"], cx=cm(w["cx"]), cy=cm(w["cy"]), sx=cm(w["length"]),
                    sy=cm(WALL_T), h=cm(w["h"]), yaw=round(w["yaw"], 2)) for i, w in enumerate(walls)],
        obstacles=[dict(name=f"{a}_Block{i}", group=a, cx=cm(o[0]), cy=cm(o[1]), sx=cm(o[2]), sy=cm(o[3]), h=cm(o[4]), yaw=o[5])
                   for a, lst in OBSTACLES.items() for i, o in enumerate(lst)],
        monsters=[dict(name=f"{m['area']}_{'Boss' if m['boss'] else 'Skel'}{i:02d}", group=m["area"], base_id=m["base_id"],
                       x=cm(m["x"]), y=cm(m["y"]), yaw=round(m["yaw"], 1), boss=m["boss"]) for i, m in enumerate(monsters)],
        player_start=dict(x=cm(px), y=cm(py), yaw=round(pyaw, 1)),
        bounds=dict(min=[cm(mn[0]), cm(mn[1])], max=[cm(mn[0] + mask.shape[1]*RES), cm(mn[1] + mask.shape[0]*RES)]),
        area_stats=area_stats(rects),
    )
    json.dump(data, open("/home/claude/map01/Map01_Stage01_Layout.json", "w"), ensure_ascii=False, indent=1)
    print("floors", len(data["floors"]), "walls", len(data["walls"]), "obstacles", len(data["obstacles"]), "monsters", len(data["monsters"]))
    print(json.dumps(data["area_stats"], ensure_ascii=False, indent=1))
    render(data, mask, mn)


def render(data, mask, mn):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import Polygon
    plt.rcParams["font.sans-serif"] = ["Noto Sans CJK SC", "WenQuanYi Zen Hei", "DejaVu Sans"]
    fig, ax = plt.subplots(figsize=(13, 9))
    colors = {"entry": "#f5c242", "normal": "#cfcfcf", "boss": "#4a7cff"}
    for f in data["floors"]:
        g = f["group"]
        col = colors[AREAS[g]["kind"]] if g in AREAS else "#e6e6e6"
        ax.add_patch(Polygon(rect_poly(f["cx"]/100, f["cy"]/100, f["sx"]/100, f["sy"]/100, f["yaw"]), closed=True,
                             fc=col, ec="none", alpha=0.9))
    for w in data["walls"]:
        ax.add_patch(Polygon(rect_poly(w["cx"]/100, w["cy"]/100, w["sx"]/100, w["sy"]/100, w["yaw"]), fc="#2fa84f", ec="none"))
    for o in data["obstacles"]:
        ax.add_patch(Polygon(rect_poly(o["cx"]/100, o["cy"]/100, o["sx"]/100, o["sy"]/100, o["yaw"]), fc="#3cc464", ec="#1d6b34"))
    for m in data["monsters"]:
        x, y = m["x"]/100, m["y"]/100
        if m["boss"]:
            ax.plot(x, y, "o", ms=16, mfc="#1b2fa8", mec="k")
        else:
            ax.plot(x, y, "o", ms=7, mfc={31: "#222", 302: "#0070dd"}.get(m["base_id"], "#222"), mec="w")
        a = math.radians(m["yaw"])
        ax.arrow(x, y, math.cos(a)*1.5, math.sin(a)*1.5, head_width=0.5, color="r")
    ps = data["player_start"]
    ax.plot(ps["x"]/100, ps["y"]/100, "*", ms=18, color="#ff8800", mec="k")
    for name, a in AREAS.items():
        cx = np.mean([r[0] for r in a["rects"]]); cy = np.mean([r[1] for r in a["rects"]])
        st = data["area_stats"][name]
        n = sum(1 for m in data["monsters"] if m["group"] == name)
        ax.text(cx, cy - 4, f"{a['label']}\n~{st['area_m2']}m²  怪×{n}", ha="center", fontsize=10,
                bbox=dict(fc="white", alpha=0.7, ec="none"))
    ax.set_aspect("equal"); ax.invert_yaxis(); ax.grid(alpha=0.3)
    ax.set_xlabel("X (m)"); ax.set_ylabel("Y (m)")
    ax.set_title("Map01 第一关 白模布局（俯视，1格=10m 网格）  ●黑=骷髅战士31 ●蓝=骷髅精兵302 大蓝=腐朽骷髅王301 ★=出生点")
    ax.xaxis.set_major_locator(plt.MultipleLocator(10)); ax.yaxis.set_major_locator(plt.MultipleLocator(10))
    fig.tight_layout()
    fig.savefig("/home/claude/map01/Map01_Stage01_Layout.png", dpi=110)


if __name__ == "__main__":
    main()
