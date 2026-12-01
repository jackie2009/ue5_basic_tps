# -*- coding: utf-8 -*-
"""
骷髅山谷（Map01）白模布局生成器：离线计算，输出 JSON 给 UE 编辑器脚本（build_stage.py）使用。

用法：python3 gen_layout.py 1      → Map01_Stage01_Layout.json / .png
      python3 gen_layout.py 2      → Map01_Stage02_Layout.json / .png

坐标：设计用米，输出用厘米。X = 草图向右，Y = 草图向下。
地面 = 区域矩形 + 走廊矩形的并集；围墙 = 并集的外轮廓 + 环路围出来的内洞轮廓。
"""
import json, math, random, sys
import numpy as np
import cv2

RES = 0.1          # 光栅分辨率 10cm
WALL_T = 0.5
FLOOR_T = 0.5

# 怪物 ID：1 + 系列(1=骷髅山谷) + 关卡 + 槽位(1 刀兵 A / 2 盾卫 B / 3 寒术士 C / 9 Boss)
def mid(stage, slot):
    return 1100 + stage * 10 + slot

A, B, C = 1, 2, 3
TYPE_SCALE = {A: 1.0, B: 1.12, C: 0.92}          # 体型区分（同一套骷髅资源）
BOSS_SCALE = {1: 1.5, 2: 1.65, 3: 1.8}

# ======================================================================= 关卡定义
# rect: (cx, cy, sx, sy, yaw_deg)  obstacle: (cx, cy, sx, sy, h, yaw)
# links: (区域a, 区域b, 宽度)  ——走廊从 a 中心连到 b 中心
# approach: 玩家从哪个区域进入本区（怪物朝向、入口留空用）
STAGES = {
    1: dict(
        player=(-3, -1), face="Area2_Hub",
        areas={
            "Area0_Entry": dict(kind="entry", label="入口", wall_h=3.0, rects=[(0, 0, 16, 14, 0), (-5, 5, 10, 8, 20)],
                                obstacles=[(-6, -4, 1.2, 1.2, 1.0, 15)]),
            "Area1_Side": dict(kind="normal", label="侧翼·狭长", wall_h=3.0, approach="Area0_Entry",
                               rects=[(30, -13, 24, 14, -18), (40, -21, 9, 8, 10)],
                               obstacles=[(27, -10, 5, 0.8, 1.0, -18), (34, -15, 5, 0.8, 1.0, -18)],
                               spawns={A: 2, B: 1, C: 1}),
            "Area2_Hub": dict(kind="normal", label="枢纽·立柱", wall_h=3.5, approach="Area0_Entry",
                              rects=[(18, 32, 26, 20, 10), (8, 41, 14, 12, -25)],
                              obstacles=[(13, 28, 1.6, 1.6, 4, 10), (23, 30, 1.6, 1.6, 4, 10),
                                         (12, 37, 1.6, 1.6, 4, 10), (22, 39, 1.6, 1.6, 4, 10)],
                              spawns={A: 2, B: 2, C: 1}),
            "Area3_Open": dict(kind="normal", label="开阔·大场", wall_h=3.0, approach="Area2_Hub",
                               rects=[(53, 19, 32, 26, 5), (65, 9, 16, 12, 30)],
                               obstacles=[(54, 20, 6, 4, 2.5, 5)],
                               spawns={A: 3, B: 2, C: 1}),
            "Area4_Tight": dict(kind="normal", label="紧凑·小场", wall_h=3.0, approach="Area2_Hub",
                                rects=[(46, 53, 18, 15, -10)],
                                obstacles=[(41, 48, 2, 2, 1.5, 20), (51, 57, 2, 2, 1.5, -10)],
                                spawns={A: 1, B: 2}),  # Boss 前厅偏 B（09 第 5 节第 5 条）
            "Area5_Boss": dict(kind="boss", label="Boss", wall_h=5.0, approach="Area4_Tight",
                               rects=[(89, 48, 30, 28, 0), (89, 48, 25, 25, 45), (104, 50, 7, 12, 0)],
                               obstacles=[(81, 40, 2, 2, 5, 45), (97, 40, 2, 2, 5, 45),
                                          (81, 56, 2, 2, 5, 45), (97, 56, 2, 2, 5, 45)],
                               boss_pos=(94, 48)),
        },
        # 第一关沿用当时手摆的走廊端点（已验收过的手感），格式 (名字, 起点, 终点, 宽, 连接的两区)
        corridors=[
            ("Corr_Entry_Side", (6, -3), (20, -9), 5.0, ("Area0_Entry", "Area1_Side")),
            ("Corr_Entry_Hub", (3, 6), (13, 23), 6.0, ("Area0_Entry", "Area2_Hub")),
            ("Corr_Hub_Open", (29, 30), (38, 25), 7.0, ("Area2_Hub", "Area3_Open")),
            ("Corr_Hub_Tight", (27, 39), (39, 48), 4.0, ("Area2_Hub", "Area4_Tight")),
            ("Corr_Tight_Boss", (53, 51), (74, 49), 5.0, ("Area4_Tight", "Area5_Boss")),
        ],
        seed=11,
    ),
    2: dict(
        player=(-3, 0), face="Area4_Cross",
        areas={
            "Area0_Entry": dict(kind="entry", label="入口·三岔", wall_h=3.0,
                                rects=[(0, 0, 16, 18, 0), (-4, 0, 12, 12, 45)],
                                obstacles=[(-7, -5, 1.2, 1.2, 1.0, 10), (-7, 5, 1.2, 1.2, 1.0, -10)]),
            "Area1_Post": dict(kind="normal", label="岗哨·小", wall_h=3.0, approach="Area0_Entry",
                               rects=[(26, -27, 16, 13, 35)],
                               obstacles=[(28, -29, 2.5, 2.5, 1.6, 35)],
                               spawns={A: 2, C: 1}),
            "Area2_Ruin": dict(kind="normal", label="断墙庭", wall_h=3.5, approach="Area1_Post",
                               rects=[(60, -33, 24, 18, -8), (52, -40, 10, 8, -8)],
                               obstacles=[(56, -36, 6, 0.8, 1.6, -8), (65, -29, 0.8, 6, 1.6, -8),
                                          (63, -38, 4, 0.8, 1.6, 30)],
                               spawns={A: 2, B: 2, C: 1}),
            "Area3_Ledge": dict(kind="normal", label="悬台·死角", wall_h=3.0, approach="Area2_Ruin",
                                rects=[(90, -41, 16, 20, 15), (97, -48, 10, 8, 15)],
                                obstacles=[(88, -38, 5, 0.8, 1.0, 15), (93, -45, 5, 0.8, 1.0, 15)],
                                spawns={B: 2, C: 2}),
            "Area4_Cross": dict(kind="normal", label="中央十字", wall_h=4.0, approach="Area0_Entry",
                                rects=[(48, 1, 31, 11, 0), (48, 1, 11, 31, 0), (48, 1, 17, 17, 45)],
                                obstacles=[(48, 1, 3, 3, 4, 45)],
                                spawns={A: 3, B: 2, C: 1}),
            "Area5_Colonnade": dict(kind="normal", label="柱廊", wall_h=4.0, approach="Area4_Cross",
                                    rects=[(83, 1, 24, 13, 0)],
                                    obstacles=[(76, -3.5, 1.2, 1.2, 4, 0), (83, -3.5, 1.2, 1.2, 4, 0), (90, -3.5, 1.2, 1.2, 4, 0),
                                               (76, 5.5, 1.2, 1.2, 4, 0), (83, 5.5, 1.2, 1.2, 4, 0), (90, 5.5, 1.2, 1.2, 4, 0)],
                                    spawns={A: 1, B: 2, C: 1}),  # Boss 前厅偏 B
            "Area6_Pit": dict(kind="normal", label="塌陷坑", wall_h=3.0, approach="Area0_Entry",
                              rects=[(24, 30, 19, 19, 20)],
                              obstacles=[(25, 31, 6, 6, 1.2, 20)],
                              spawns={A: 2, B: 1, C: 1}),
            "Area7_Camp": dict(kind="normal", label="尽头营地", wall_h=3.0, approach="Area6_Pit",
                               rects=[(66, 36, 22, 15, -12), (75, 42, 9, 9, -12)],
                               obstacles=[(62, 34, 1.5, 1.5, 1.2, 10), (70, 39, 1.5, 1.5, 1.2, -20), (66, 40, 2.5, 1.5, 1.2, 5)],
                               spawns={A: 2, B: 2, C: 1}),
            "Area8_Boss": dict(kind="boss", label="Boss·骨殿", wall_h=5.5, approach="Area5_Colonnade",
                               rects=[(124, 0, 38, 24, 0), (124, 0, 26, 34, 0), (145, 0, 6, 10, 0)],
                               obstacles=[(114, -8, 2, 2, 5.5, 0), (134, -8, 2, 2, 5.5, 0),
                                          (114, 8, 2, 2, 5.5, 0), (134, 8, 2, 2, 5.5, 0)],
                               boss_pos=(132, 0)),
        },
        links=[
            ("Area0_Entry", "Area1_Post", 5.0),
            ("Area1_Post", "Area2_Ruin", 4.5),
            ("Area2_Ruin", "Area3_Ledge", 4.0),
            ("Area2_Ruin", "Area4_Cross", 5.0),
            ("Area0_Entry", "Area4_Cross", 6.5),
            ("Area4_Cross", "Area5_Colonnade", 6.0),
            ("Area5_Colonnade", "Area8_Boss", 5.0),
            ("Area0_Entry", "Area6_Pit", 5.0),
            ("Area6_Pit", "Area4_Cross", 4.5),
            ("Area6_Pit", "Area7_Camp", 5.0),
        ],
        seed=5,
    ),
    3: dict(
        # 第三关（章节终关）：10 个战斗区，草图里没有死路，全是环路；主线 入口→(哨塔/塌墙巷)→白骨广场→祭坛→前厅→Boss
        player=(-3, 0), face="Area5_Plaza",
        areas={
            "Area0_Entry": dict(kind="entry", label="入口·双岔", wall_h=3.0,
                                rects=[(0, 0, 16, 16, 15), (-5, 2, 10, 12, -20)],
                                obstacles=[(-7, -4, 1.2, 1.2, 1.0, 0), (-6, 7, 1.2, 1.2, 1.0, 30)]),
            "Area1_Watch": dict(kind="normal", label="哨塔废墟", wall_h=3.5, approach="Area0_Entry",
                                rects=[(36, -25, 20, 14, -30), (41, -31, 8, 8, 15)],
                                obstacles=[(35, -24, 3, 3, 4, -30)],
                                spawns={A: 2, B: 1, C: 1}),
            "Area2_BoneHall": dict(kind="normal", label="骨堆长廊", wall_h=3.5, approach="Area1_Watch",
                                   rects=[(76, -37, 27, 11, -8)],
                                   obstacles=[(70, -36, 1.6, 1.6, 1.0, 20), (77, -37, 1.6, 1.6, 1.0, -10), (84, -38, 1.6, 1.6, 1.0, 35)],
                                   spawns={A: 2, B: 1, C: 1}),
            "Area3_Cliff": dict(kind="normal", label="崖顶", wall_h=3.0, approach="Area2_BoneHall",
                                rects=[(117, -33, 18, 18, 25), (123, -40, 8, 8, 25)],
                                obstacles=[(116, -31, 4, 3, 2, 25)],
                                spawns={A: 1, B: 2, C: 1}),
            "Area4_Rift": dict(kind="normal", label="裂隙·窄", wall_h=4.0, approach="Area3_Cliff",
                               rects=[(90, -12, 13, 13, 45)],
                               obstacles=[],
                               spawns={A: 1, B: 1, C: 1}),
            "Area5_Plaza": dict(kind="normal", label="白骨广场", wall_h=4.0, approach="Area0_Entry",
                                rects=[(58, 7, 30, 24, 0), (58, 7, 22, 32, 0)],
                                obstacles=[(50, 1, 1.6, 1.6, 4, 0), (66, 1, 1.6, 1.6, 4, 0), (50, 13, 1.6, 1.6, 4, 0),
                                           (66, 13, 1.6, 1.6, 4, 0), (58, 7, 3, 3, 1.0, 45)],
                                spawns={A: 3, B: 2, C: 1}),
            "Area6_Altar": dict(kind="normal", label="祭坛", wall_h=3.5, approach="Area5_Plaza",
                                rects=[(113, 9, 20, 16, 10)],
                                obstacles=[(114, 9, 4, 4, 1.2, 10)],
                                spawns={A: 2, B: 1, C: 2}),
            "Area7_Alley": dict(kind="normal", label="塌墙巷", wall_h=3.0, approach="Area0_Entry",
                                rects=[(26, 27, 14, 22, 15)],
                                obstacles=[(23, 24, 5, 0.8, 2.0, 15), (29, 31, 5, 0.8, 2.0, 15)],
                                spawns={A: 2, B: 1, C: 1}),
            "Area8_Hollow": dict(kind="normal", label="沉降谷", wall_h=3.5, approach="Area7_Alley",
                                 rects=[(65, 47, 24, 16, -5), (56, 53, 10, 8, -5)],
                                 obstacles=[(62, 46, 2.5, 2, 1.5, 15), (70, 50, 2, 2.5, 1.5, -20)],
                                 spawns={A: 2, B: 2, C: 1}),
            "Area9_Scree": dict(kind="normal", label="碎石坡", wall_h=3.0, approach="Area8_Hollow",
                                rects=[(103, 44, 18, 14, 20)],
                                obstacles=[(99, 42, 1.5, 1.5, 1.0, 10), (106, 46, 1.5, 1.5, 1.0, 40), (103, 48, 1.2, 1.2, 1.0, 0)],
                                spawns={A: 2, B: 1, C: 1}),
            "Area10_Antechamber": dict(kind="normal", label="前厅", wall_h=4.5, approach="Area6_Altar",
                                       rects=[(137, 31, 16, 16, 0)],
                                       obstacles=[(133, 27, 1.6, 1.6, 4.5, 0), (133, 35, 1.6, 1.6, 4.5, 0)],
                                       spawns={A: 1, B: 2, C: 1}),
            "Area11_Boss": dict(kind="boss", label="Boss·白骨王座", wall_h=6.0, approach="Area10_Antechamber",
                                rects=[(176, 28, 34, 34, 45), (176, 28, 28, 28, 0), (192, 28, 6, 10, 0)],
                                obstacles=[(168, 20, 2, 2, 6, 45), (184, 20, 2, 2, 6, 45),
                                           (168, 36, 2, 2, 6, 45), (184, 36, 2, 2, 6, 45)],
                                boss_pos=(183, 28)),
        },
        links=[
            ("Area0_Entry", "Area1_Watch", 5.0),
            ("Area0_Entry", "Area7_Alley", 5.5),
            ("Area1_Watch", "Area2_BoneHall", 4.5),
            ("Area1_Watch", "Area5_Plaza", 5.0),
            ("Area2_BoneHall", "Area3_Cliff", 4.5),
            ("Area3_Cliff", "Area4_Rift", 4.0),
            ("Area4_Rift", "Area5_Plaza", 4.5),
            ("Area5_Plaza", "Area6_Altar", 6.0),
            ("Area5_Plaza", "Area7_Alley", 5.0),
            ("Area5_Plaza", "Area8_Hollow", 5.0),
            ("Area7_Alley", "Area8_Hollow", 4.5),
            ("Area8_Hollow", "Area9_Scree", 5.0),
            ("Area9_Scree", "Area10_Antechamber", 4.5),
            ("Area6_Altar", "Area10_Antechamber", 5.0),
            ("Area10_Antechamber", "Area11_Boss", 6.0),
        ],
        seed=3,
    ),
}


# ======================================================================= 几何工具
def rect_poly(cx, cy, sx, sy, yaw):
    a = math.radians(yaw)
    c, s = math.cos(a), math.sin(a)
    return [(cx + dx * c - dy * s, cy + dx * s + dy * c)
            for dx, dy in [(-sx / 2, -sy / 2), (sx / 2, -sy / 2), (sx / 2, sy / 2), (-sx / 2, sy / 2)]]


def seg_rect(p0, p1, w, overlap=0.0):
    (x0, y0), (x1, y1) = p0, p1
    L = math.hypot(x1 - x0, y1 - y0) + overlap * 2
    return ((x0 + x1) / 2, (y0 + y1) / 2, L, w, math.degrees(math.atan2(y1 - y0, x1 - x0)))


def point_in_rect(x, y, r, pad=0.0):
    cx, cy, sx, sy, yaw = r
    a = math.radians(-yaw)
    dx, dy = x - cx, y - cy
    lx = dx * math.cos(a) - dy * math.sin(a)
    ly = dx * math.sin(a) + dy * math.cos(a)
    return abs(lx) <= sx / 2 + pad and abs(ly) <= sy / 2 + pad


class Grid:
    def __init__(self, rects, margin=8):
        pts = np.array([p for r in rects for p in rect_poly(*r)])
        self.mn = pts.min(0) - margin
        mx = pts.max(0) + margin
        self.W = int((mx[0] - self.mn[0]) / RES) + 1
        self.H = int((mx[1] - self.mn[1]) / RES) + 1

    def mask(self, rects):
        m = np.zeros((self.H, self.W), np.uint8)
        for r in rects:
            poly = np.array([[(x - self.mn[0]) / RES, (y - self.mn[1]) / RES] for x, y in rect_poly(*r)], np.int32)
            cv2.fillPoly(m, [poly], 255)
        return m

    def to_world(self, px, py):
        return (px * RES + self.mn[0], py * RES + self.mn[1])

    def inside(self, m, x, y):
        px, py = int((x - self.mn[0]) / RES), int((y - self.mn[1]) / RES)
        return 0 <= py < m.shape[0] and 0 <= px < m.shape[1] and m[py, px] > 0


# ======================================================================= 生成
def build(stage_no):
    S = STAGES[stage_no]
    areas = S["areas"]
    centers = {n: (np.mean([r[0] for r in a["rects"]]), np.mean([r[1] for r in a["rects"]])) for n, a in areas.items()}
    # 走廊
    corridors = []  # (name, rect, (a, b))
    if "corridors" in S:
        for name, p0, p1, w, ab in S["corridors"]:
            corridors.append((name, seg_rect(p0, p1, w, overlap=1.5), ab))
    for a, b, w in S.get("links", []):
        name = "Corr_%s_%s" % (a.split("_", 1)[1], b.split("_", 1)[1])
        corridors.append((name, seg_rect(centers[a], centers[b], w), (a, b)))

    floor_rects = [(n, f"{n}_Floor{i}", r) for n, a in areas.items() for i, r in enumerate(a["rects"])]
    floor_rects += [(n, f"{n}_Floor", r) for n, r, _ in corridors]
    G = Grid([r for _, _, r in floor_rects])
    mask = G.mask([r for _, _, r in floor_rects])

    # ---- 检查：不该相连的东西没有意外贴在一起
    area_masks = {n: G.mask(a["rects"]) for n, a in areas.items()}
    k = np.ones((int(3.0 / RES), int(3.0 / RES)), np.uint8)  # 3m 安全距离
    problems = []
    names = list(areas)
    linked = {frozenset(ab) for _, _, ab in corridors}
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            a, b = names[i], names[j]
            if frozenset((a, b)) in linked:
                continue
            if (cv2.dilate(area_masks[a], k) & area_masks[b]).any():
                problems.append(f"区域 {a} 与 {b} 距离 < 3m")
    for cn, r, (a, b) in corridors:
        cm = G.mask([r])
        for n in names:
            if n in (a, b):
                continue
            if (cv2.dilate(cm, k) & area_masks[n]).any():
                problems.append(f"走廊 {cn} 擦到了区域 {n}")
    for i in range(len(corridors)):
        for j in range(i + 1, len(corridors)):
            (n1, r1, ab1), (n2, r2, ab2) = corridors[i], corridors[j]
            if set(ab1) & set(ab2):
                continue  # 共用端点区域，允许在区域里相交
            if (G.mask([r1]) & G.mask([r2])).any():
                problems.append(f"走廊 {n1} 与 {n2} 相交")

    # ---- 围墙：外轮廓 + 内洞
    cnts, hier = cv2.findContours(mask, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
    outer = [i for i in range(len(cnts)) if hier[0][i][3] < 0]
    if len(outer) != 1:
        problems.append(f"地面不连通：{len(outer)} 块")
    holes = [i for i in range(len(cnts)) if hier[0][i][3] >= 0 and cv2.contourArea(cnts[i]) * RES * RES > 4]
    walls = []
    for ci in outer + holes:
        approx = cv2.approxPolyDP(cnts[ci], 2.5, True)[:, 0, :]
        n = len(approx)
        for i in range(n):
            a = G.to_world(*approx[i])
            b = G.to_world(*approx[(i + 1) % n])
            L = math.hypot(b[0] - a[0], b[1] - a[1])
            if L < 0.3:
                continue
            mx_, my_ = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2
            nx, ny = -(b[1] - a[1]) / L, (b[0] - a[0]) / L
            if G.inside(mask, mx_ + nx * 0.5, my_ + ny * 0.5):
                nx, ny = -nx, -ny  # 法线朝向地面外侧
            cx, cy = mx_ + nx * WALL_T / 2, my_ + ny * WALL_T / 2
            near = min(areas, key=lambda an: min(math.hypot(r[0] - mx_, r[1] - my_) for r in areas[an]["rects"]))
            h = areas[near]["wall_h"]
            in_area = any(point_in_rect(mx_, my_, r, pad=-0.3) for a_ in areas.values() for r in a_["rects"])
            in_corr = any(point_in_rect(mx_, my_, r, pad=0.6) for _, r, _ in corridors)
            if in_corr and not in_area:
                h = 2.5
            walls.append(dict(cx=cx, cy=cy, length=L + WALL_T, h=h, yaw=math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])),
                              near=near, hole=ci in holes))

    # ---- 怪物
    rng = random.Random(S["seed"])
    monsters = []

    def doorway(area, toward):
        """从区域中心朝 toward 走，走出区域矩形的那一点 = 入口。"""
        cx, cy = centers[area]
        tx, ty = toward
        L = math.hypot(tx - cx, ty - cy)
        ux, uy = (tx - cx) / L, (ty - cy) / L
        d = 0.0
        while d < L and any(point_in_rect(cx + ux * d, cy + uy * d, r) for r in areas[area]["rects"]):
            d += 0.25
        return (cx + ux * d, cy + uy * d)

    for an, a in areas.items():
        if a["kind"] == "entry":
            continue
        door = doorway(an, centers[a["approach"]])
        obs = a.get("obstacles", [])
        if a["kind"] == "boss":
            bx, by = a["boss_pos"]
            monsters.append(dict(area=an, slot=9, base_id=mid(stage_no, 9), x=bx, y=by,
                                 yaw=math.degrees(math.atan2(door[1] - by, door[0] - bx)), scale=BOSS_SCALE[stage_no], boss=True))
            continue
        placed = []
        # 其它区域的走廊入口也别贴着刷怪
        other_doors = [doorway(an, centers[o if o != an else p]) for _, _, (p, o) in corridors if an in (p, o)]
        for slot, cnt in sorted(a["spawns"].items()):
            for _ in range(cnt):
                for _try in range(4000):
                    r = rng.choice(a["rects"])
                    lx = rng.uniform(-r[2] / 2 + 1.8, r[2] / 2 - 1.8)
                    ly = rng.uniform(-r[3] / 2 + 1.8, r[3] / 2 - 1.8)
                    ang = math.radians(r[4])
                    x = r[0] + lx * math.cos(ang) - ly * math.sin(ang)
                    y = r[1] + lx * math.sin(ang) + ly * math.cos(ang)
                    if math.hypot(x - door[0], y - door[1]) < 7:
                        continue
                    if any(math.hypot(x - d[0], y - d[1]) < 3.5 for d in other_doors):
                        continue
                    if any(point_in_rect(x, y, (o[0], o[1], o[2], o[3], o[5]), pad=1.2) for o in obs):
                        continue
                    if any(math.hypot(x - p[0], y - p[1]) < 3.0 for p in placed):
                        continue
                    if not G.inside(mask, x, y):
                        continue
                    break
                else:
                    problems.append(f"{an} 放不下第 {len(placed) + 1} 只怪")
                placed.append((x, y))
                yaw = math.degrees(math.atan2(door[1] - y, door[0] - x)) + rng.uniform(-25, 25)
                monsters.append(dict(area=an, slot=slot, base_id=mid(stage_no, slot), x=x, y=y, yaw=yaw,
                                     scale=TYPE_SCALE[slot], boss=False))

    px, py = S["player"]
    fx, fy = centers[S["face"]]
    pyaw = math.degrees(math.atan2(fy - py, fx - px))

    stats = {}
    for n, a in areas.items():
        st = dict(area_m2=round(float((area_masks[n] > 0).sum() * RES * RES)))
        st["monsters"] = sum(1 for m in monsters if m["area"] == n)
        stats[n] = st
    # 主线寻路长度估计：入口→Boss 走廊中心线（BFS 最短）
    cm = lambda v: round(v * 100, 1)
    data = dict(
        stage=stage_no, units="cm", floor_thickness=cm(FLOOR_T), wall_thickness=cm(WALL_T),
        floors=[dict(group=g, name=n, cx=cm(r[0]), cy=cm(r[1]), sx=cm(r[2]), sy=cm(r[3]), yaw=round(r[4], 2),
                     z_offset=(-0.5 if g.startswith("Corr") else 0.0)) for g, n, r in floor_rects],
        walls=[dict(name=f"Wall_{i:03d}", group=w["near"], cx=cm(w["cx"]), cy=cm(w["cy"]), sx=cm(w["length"]),
                    sy=cm(WALL_T), h=cm(w["h"]), yaw=round(w["yaw"], 2)) for i, w in enumerate(walls)],
        obstacles=[dict(name=f"{an}_Block{i}", group=an, cx=cm(o[0]), cy=cm(o[1]), sx=cm(o[2]), sy=cm(o[3]), h=cm(o[4]), yaw=o[5])
                   for an, a in areas.items() for i, o in enumerate(a.get("obstacles", []))],
        monsters=[dict(name=f"{m['area']}_{'Boss' if m['boss'] else 'ABC'[m['slot'] - 1]}{i:02d}", group=m["area"],
                       base_id=m["base_id"], x=cm(m["x"]), y=cm(m["y"]), yaw=round(m["yaw"], 1), scale=m["scale"], boss=m["boss"])
                  for i, m in enumerate(monsters)],
        player_start=dict(x=cm(px), y=cm(py), yaw=round(pyaw, 1)),
        bounds=dict(min=[cm(G.mn[0]), cm(G.mn[1])], max=[cm(G.mn[0] + G.W * RES), cm(G.mn[1] + G.H * RES)]),
        area_stats=stats,
        problems=problems,
    )
    return data, areas, corridors


def render(data, areas, path, title):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.patches import Polygon
    plt.rcParams["font.sans-serif"] = ["Noto Sans CJK SC", "Noto Sans CJK JP", "PingFang SC", "DejaVu Sans"]
    fig, ax = plt.subplots(figsize=(14, 9))
    colors = {"entry": "#f5c242", "normal": "#cfcfcf", "boss": "#4a7cff"}
    for f in data["floors"]:
        g = f["group"]
        col = colors[areas[g]["kind"]] if g in areas else "#e6e6e6"
        ax.add_patch(Polygon(rect_poly(f["cx"] / 100, f["cy"] / 100, f["sx"] / 100, f["sy"] / 100, f["yaw"]), fc=col, ec="none", alpha=0.9))
    for w in data["walls"]:
        ax.add_patch(Polygon(rect_poly(w["cx"] / 100, w["cy"] / 100, w["sx"] / 100, w["sy"] / 100, w["yaw"]), fc="#2fa84f", ec="none"))
    for o in data["obstacles"]:
        ax.add_patch(Polygon(rect_poly(o["cx"] / 100, o["cy"] / 100, o["sx"] / 100, o["sy"] / 100, o["yaw"]), fc="#3cc464", ec="#1d6b34"))
    col = {1: "#222222", 2: "#8a5a00", 3: "#00a2c7"}
    for m in data["monsters"]:
        x, y = m["x"] / 100, m["y"] / 100
        if m["boss"]:
            ax.plot(x, y, "o", ms=17, mfc="#1b2fa8", mec="k")
        else:
            ax.plot(x, y, "o", ms=7.5, mfc=col[m["base_id"] % 10], mec="w")
        a = math.radians(m["yaw"])
        ax.arrow(x, y, math.cos(a) * 1.5, math.sin(a) * 1.5, head_width=0.5, color="r")
    ps = data["player_start"]
    ax.plot(ps["x"] / 100, ps["y"] / 100, "*", ms=18, color="#ff8800", mec="k")
    for n, a in areas.items():
        cx = np.mean([r[0] for r in a["rects"]]); cy = np.mean([r[1] for r in a["rects"]])
        st = data["area_stats"][n]
        ax.text(cx, cy - 5, f"{a['label']}\n~{st['area_m2']}m²  怪×{st['monsters']}", ha="center", fontsize=9.5,
                bbox=dict(fc="white", alpha=0.75, ec="none"))
    ax.set_aspect("equal"); ax.autoscale_view(); ax.invert_yaxis(); ax.grid(alpha=0.3)
    ax.xaxis.set_major_locator(plt.MultipleLocator(10)); ax.yaxis.set_major_locator(plt.MultipleLocator(10))
    ax.set_xlabel("X (m)"); ax.set_ylabel("Y (m)")
    ax.set_title(title, fontsize=11)
    fig.tight_layout()
    fig.savefig(path, dpi=105)


if __name__ == "__main__":
    st = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    data, areas, corridors = build(st)
    out = f"Map01_Stage{st:02d}_Layout"
    json.dump(data, open(out + ".json", "w"), ensure_ascii=False, indent=1)
    names = {1: "骷髅山谷 第一关", 2: "骷髅山谷 第二关", 3: "骷髅山谷 第三关"}[st]
    render(data, areas, out + ".png",
           f"{names} 白模布局（俯视，网格10m）  ●黑=刀兵A ●棕=盾卫B ●青=寒术士C  大蓝=Boss  ★=出生点")
    print("floors", len(data["floors"]), "walls", len(data["walls"]), "obstacles", len(data["obstacles"]),
          "monsters", len(data["monsters"]))
    print(json.dumps(data["area_stats"], ensure_ascii=False))
    print("PROBLEMS:", data["problems"] or "无")
