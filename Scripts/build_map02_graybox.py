"""Build Map 2 Graybox Level (/Game/Maps/Map02/Lvl_Map02_01) with 6 connected zones:
  - Zone S (Yellow): Safe Entry Courtyard (14m x 12m, 0 enemies, PlayerStart)
  - Zone A (Black):  Northeast Pillared Crypt (16m x 13m, 4 skeletons: 3 normal + 1 elite)
  - Zone B (Black):  Central Hub Courtyard (22m x 20m, 5 skeletons: 4 normal + 1 elite)
  - Zone C (Black):  East Grand Training Hall (28m x 24m, +1.2m elev, 6 skeletons: 4 normal + 2 elites)
  - Zone D (Black):  South Pre-Boss Bastion (14m x 12m, -0.8m elev, 3 skeletons: 2 normal + 1 elite)
  - Zone E (Blue):   Boss Arena - Skeleton King Throne (26m x 24m, Z=0, 1 Skeleton King Boss + 2 guards)

Uses ONLY UE5 built-in LevelPrototyping / ThirdPerson white-gray-green grid meshes & materials
and existing configured Skeleton Blueprints (BP_SkeletonLight, BP_SkeletonKing). No wolves, no extra art.
"""
import math
import unreal

MAP_PATH = "/Game/Maps/Map02/Lvl_Map02_01"

# Meshes (all built-in LevelPrototyping / Engine)
MESH_CUBE = "/Game/LevelPrototyping/Meshes/SM_Cube"
MESH_SKY = "/Engine/EngineSky/SM_SkySphere"

# Materials (white/gray/dark grid + green prototype colorway from Lvl_Skill)
MAT_FLOOR_LIGHT = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray"
MAT_FLOOR_CORR = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray_02"
MAT_WALL_DARK = "/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark"
MAT_ACCENT_GREEN = "/Game/ThirdPerson/MI_ThirdPersonColWay"
MAT_SKY = "/Engine/EngineSky/M_SimpleSkyDome"

# Gameplay Blueprints
GM_PATH = "/Game/ThirdPerson/Blueprints/BP_ThirdPersonGameMode"
BP_SKELETON_LIGHT = "/Game/Enemies/SkeletonLight/BP_SkeletonLight"
BP_SKELETON_KING = "/Game/Enemies/SkeletonLight/BP_SkeletonKing"

_ASSETS = {}
_ACTOR_COUNTER = {}


def load_asset(path):
    if path not in _ASSETS:
        obj = unreal.load_asset(path)
        assert obj is not None, f"Failed to load asset: {path}"
        _ASSETS[path] = obj
    return _ASSETS[path]


def next_label(prefix):
    n = _ACTOR_COUNTER.get(prefix, 0) + 1
    _ACTOR_COUNTER[prefix] = n
    return f"{prefix}_{n:02d}"


def get_actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def spawn_mesh(mesh_path, mat_path, loc, rot, scale, folder, label):
    actor = get_actor_sub().spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    smc = actor.static_mesh_component
    smc.set_mobility(unreal.ComponentMobility.STATIC)
    smc.set_static_mesh(load_asset(mesh_path))
    if mat_path:
        mat = load_asset(mat_path)
        num_mats = smc.get_num_materials()
        for idx in range(max(1, num_mats)):
            smc.set_material(idx, mat)
    actor.set_actor_scale3d(scale)
    return actor


def place_box(cx, cy, z_bottom, sx, sy, sz, yaw_deg=0.0, mat_path=MAT_FLOOR_LIGHT, folder="Geometry", label_prefix="Box"):
    """Place SM_Cube (native [0..100]^3 from corner origin) centered horizontally at (cx, cy) with bottom at z_bottom."""
    rad = math.radians(yaw_deg)
    c, s = math.cos(rad), math.sin(rad)
    ox, oy = -sx * 0.5, -sy * 0.5
    wx = cx + (ox * c - oy * s)
    wy = cy + (ox * s + oy * c)
    return spawn_mesh(
        MESH_CUBE,
        mat_path,
        unreal.Vector(wx, wy, z_bottom),
        unreal.Rotator(0.0, yaw_deg, 0.0),
        unreal.Vector(sx / 100.0, sy / 100.0, sz / 100.0),
        folder,
        next_label(label_prefix),
    )


def place_pillar(cx, cy, z_bottom, diameter, height, mat_path=MAT_WALL_DARK, folder="Geometry", label_prefix="Pillar", rotated=False):
    yaw = 45.0 if rotated else 0.0
    return place_box(cx, cy, z_bottom, diameter, diameter, height, yaw_deg=yaw, mat_path=mat_path, folder=folder, label_prefix=label_prefix)


def place_tilted_plank(p1, p2, width, thickness, mat_path, folder, label_prefix="Ramp"):
    """Place a tilted SM_Cube whose TOP face smoothly connects p1=(x1,y1,z1) to p2=(x2,y2,z2)."""
    v1 = unreal.Vector(p1[0], p1[1], p1[2])
    v2 = unreal.Vector(p2[0], p2[1], p2[2])
    length = (v2 - v1).length()
    rot = unreal.MathLibrary.find_look_at_rotation(v1, v2)
    right_vec = unreal.MathLibrary.get_right_vector(rot)
    up_vec = unreal.MathLibrary.get_up_vector(rot)
    origin = v1 - right_vec * (width * 0.5) - up_vec * thickness
    return spawn_mesh(
        MESH_CUBE,
        mat_path,
        origin,
        rot,
        unreal.Vector(length / 100.0, width / 100.0, thickness / 100.0),
        folder,
        next_label(label_prefix),
    )


def place_wall_segment_with_openings(p1, p2, z_bottom, wall_height, wall_thickness, openings, mat_path, folder, label_prefix="Wall"):
    dx = p2[0] - p1[0]
    dy = p2[1] - p1[1]
    seg_len = math.hypot(dx, dy)
    if seg_len < 10.0:
        return
    ux, uy = dx / seg_len, dy / seg_len
    yaw = math.degrees(math.atan2(dy, dx))

    intervals = []
    for (center_dist, gap_w) in openings:
        a = max(0.0, center_dist - gap_w * 0.5)
        b = min(seg_len, center_dist + gap_w * 0.5)
        if b > a:
            intervals.append((a, b))
    intervals.sort()

    merged = []
    for a, b in intervals:
        if merged and a <= merged[-1][1]:
            merged[-1] = (merged[-1][0], max(merged[-1][1], b))
        else:
            merged.append((a, b))

    cursor = 0.0
    solid_parts = []
    for a, b in merged:
        if a - cursor > 20.0:
            solid_parts.append((cursor, a))
        cursor = max(cursor, b)
    if seg_len - cursor > 20.0:
        solid_parts.append((cursor, seg_len))

    for s0, s1 in solid_parts:
        mid = (s0 + s1) * 0.5
        part_len = (s1 - s0) + 16.0
        cx = p1[0] + ux * mid
        cy = p1[1] + uy * mid
        place_box(cx, cy, z_bottom, part_len, wall_thickness, wall_height, yaw_deg=yaw, mat_path=mat_path, folder=folder, label_prefix=label_prefix)

    # Green doorway frame posts on both sides of each opening
    for (center_dist, gap_w) in openings:
        for side in (-1.0, 1.0):
            d = center_dist + side * (gap_w * 0.5 + 45.0)
            if 0.0 <= d <= seg_len:
                px = p1[0] + ux * d
                py = p1[1] + uy * d
                place_box(px, py, z_bottom, 95.0, wall_thickness + 45.0, wall_height + 65.0, yaw_deg=yaw, mat_path=MAT_ACCENT_GREEN, folder=folder, label_prefix="DoorPost")


def project_openings_onto_segment(p1, p2, doorway_points, max_perp_dist=140.0):
    dx = p2[0] - p1[0]
    dy = p2[1] - p1[1]
    seg_len = math.hypot(dx, dy)
    if seg_len < 1.0:
        return []
    ux, uy = dx / seg_len, dy / seg_len
    res = []
    for (qx, qy, gw) in doorway_points:
        vx, vy = qx - p1[0], qy - p1[1]
        proj = vx * ux + vy * uy
        perp = abs(vx * (-uy) + vy * ux)
        if -40.0 <= proj <= seg_len + 40.0 and perp <= max_perp_dist:
            res.append((proj, gw))
    return res


def build_rect_room(cx, cy, z_floor, sx, sy, wall_h, folder, doorway_points, chamfer=0.0, floor_mat=MAT_FLOOR_LIGHT):
    hx, hy = sx * 0.5, sy * 0.5
    # Floor slab thickness 100cm, top exactly at z_floor
    place_box(cx, cy, z_floor - 100.0, sx + 160.0, sy + 160.0, 100.0, yaw_deg=0.0, mat_path=floor_mat, folder=folder, label_prefix="Floor")

    if chamfer > 50.0:
        c = min(chamfer, hx * 0.45, hy * 0.45)
        verts = [
            (cx - hx + c, cy - hy),
            (cx + hx - c, cy - hy),
            (cx + hx,     cy - hy + c),
            (cx + hx,     cy + hy - c),
            (cx + hx - c, cy + hy),
            (cx - hx + c, cy + hy),
            (cx - hx,     cy + hy - c),
            (cx - hx,     cy - hy + c),
        ]
    else:
        verts = [
            (cx - hx, cy - hy),
            (cx + hx, cy - hy),
            (cx + hx, cy + hy),
            (cx - hx, cy + hy),
        ]

    wall_t = 120.0
    for i in range(len(verts)):
        p1 = verts[i]
        p2 = verts[(i + 1) % len(verts)]
        openings = project_openings_onto_segment(p1, p2, doorway_points)
        place_wall_segment_with_openings(p1, p2, z_floor, wall_h, wall_t, openings, MAT_WALL_DARK, folder, label_prefix="Wall")


def doorway_width_for_corridor(p1, p2, corr_w, wall_is_horizontal):
    """Compute exact projected doorway gap width along a horizontal (Y=const) or vertical (X=const) wall."""
    dx = abs(p2[0] - p1[0])
    dy = abs(p2[1] - p1[1])
    horiz = math.hypot(dx, dy)
    cos_inc = (dy / horiz) if wall_is_horizontal else (dx / horiz)
    cos_inc = max(0.55, cos_inc)
    return (corr_w / cos_inc) + 70.0


def build_corridor(p1, p2, width, wall_h, folder, label_prefix="Corr"):
    dx = p2[0] - p1[0]
    dy = p2[1] - p1[1]
    dz = p2[2] - p1[2]
    horiz = math.hypot(dx, dy)
    ux, uy = dx / horiz, dy / horiz
    slope_per_cm = dz / horiz

    # Extend floor 180cm into both rooms so diagonal ramp edges never leave a gap
    ext = 180.0
    e1 = (p1[0] - ux * ext, p1[1] - uy * ext, p1[2] - slope_per_cm * ext)
    e2 = (p2[0] + ux * ext, p2[1] + uy * ext, p2[2] + slope_per_cm * ext)
    place_tilted_plank(e1, e2, width, 90.0, MAT_FLOOR_CORR, folder, label_prefix=f"{label_prefix}_Floor")

    # Side walls trimmed slightly inward at doorways so they meet room walls cleanly
    wall_t = 90.0
    nx, ny = -uy, ux
    trim = 20.0
    for sgn in (-1.0, 1.0):
        off = (width * 0.5 + wall_t * 0.5) * sgn
        w1 = (p1[0] + ux * trim + nx * off, p1[1] + uy * trim + ny * off, p1[2] + slope_per_cm * trim + wall_h)
        w2 = (p2[0] - ux * trim + nx * off, p2[1] - uy * trim + ny * off, p2[2] - slope_per_cm * trim + wall_h)
        place_tilted_plank(w1, w2, wall_t, wall_h + 90.0, MAT_WALL_DARK, folder, label_prefix=f"{label_prefix}_Wall")

    # Green center guide strip along corridor
    g1 = (p1[0], p1[1], p1[2] + 3.0)
    g2 = (p2[0], p2[1], p2[2] + 3.0)
    place_tilted_plank(g1, g2, 85.0, 4.0, MAT_ACCENT_GREEN, folder, label_prefix=f"{label_prefix}_Guide")


def spawn_point_light(x, y, z, color, intensity, radius, folder, label):
    actor = get_actor_sub().spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    plc = actor.point_light_component
    plc.set_intensity(intensity)
    plc.set_light_color(color)
    plc.set_attenuation_radius(radius)
    plc.set_cast_shadows(False)
    return actor


def spawn_skeleton(bp_path, x, y, z_floor, yaw_deg, monster_base_id, loot_profile, scale, folder, label):
    bp = load_asset(bp_path)
    gen_cls = bp.generated_class()
    actor = get_actor_sub().spawn_actor_from_class(gen_cls, unreal.Vector(x, y, z_floor + 94.0 * scale), unreal.Rotator(0.0, yaw_deg, 0.0))
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    actor.set_editor_property("monster_base_id", monster_base_id)

    loot = actor.get_editor_property("loot_drop_comp")
    if loot:
        loot.set_editor_property("loot_profile_id", unreal.Name(loot_profile))
        loot.set_editor_property("enable_drop", True)
    return actor


def setup_lighting_and_nav(world):
    folder = "00_Lighting_And_Nav"
    sub = get_actor_sub()

    ws = world.get_world_settings()
    gm_bp = load_asset(GM_PATH)
    ws.set_editor_property("default_game_mode", gm_bp.generated_class())

    sun = sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(3000, 1800, 2200), unreal.Rotator(-52, -35, 0))
    sun.set_actor_label("DirectionalLight_Sun")
    sun.set_folder_path(folder)
    sun.light_component.set_intensity(6.5)
    sun.light_component.set_atmosphere_sun_light(True)

    sky_light = sub.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(3000, 1800, 1900), unreal.Rotator(0, 0, 0))
    sky_light.set_actor_label("SkyLight")
    sky_light.set_folder_path(folder)
    sky_light.light_component.set_editor_property("real_time_capture", True)

    atmo = sub.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(3000, 1800, 1700), unreal.Rotator(0, 0, 0))
    atmo.set_actor_label("SkyAtmosphere")
    atmo.set_folder_path(folder)

    fog = sub.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(3000, 1800, 1500), unreal.Rotator(0, 0, 0))
    fog.set_actor_label("ExponentialHeightFog")
    fog.set_folder_path(folder)
    fog.component.set_fog_density(0.004)

    spawn_mesh(MESH_SKY, MAT_SKY, unreal.Vector(3000, 1800, 0), unreal.Rotator(0, 0, 0), unreal.Vector(400, 400, 400), folder, "SM_SkySphere")

    ppv = sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(3000, 1800, 500), unreal.Rotator(0, 0, 0))
    ppv.set_actor_label("PostProcessVolume_Global")
    ppv.set_folder_path(folder)
    ppv.set_editor_property("unbound", True)

    # NavMeshBoundsVolume covering entire Map02: X:[-1200..7500], Y:[-2200..6200], Z:[-400..800]
    nav = sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(3150, 2000, 200), unreal.Rotator(0, 0, 0))
    nav.set_actor_label("NavMeshBoundsVolume_Map02")
    nav.set_folder_path(folder)
    nav.set_actor_scale3d(unreal.Vector(46.0, 45.0, 8.0))


def build_map02():
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    assert lvl_sub.new_level(MAP_PATH), f"Failed to create new level at {MAP_PATH}"

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    setup_lighting_and_nav(world)

    # =========================================================================
    # VERIFIED NON-OVERLAPPING TOPOLOGY (matches sketch 1:1, East=+X, South=+Y)
    #   S: (   0,     0,   0)  14m x 12m  Yellow Safe Entry
    #   A: (2400, -1000,   0)  16m x 13m  Black Dead-End Crypt
    #   B: ( 950,  2600,   0)  22m x 20m  Black Central Hub
    #   C: (4550,  1250,+120)  28m x 24m  Large Black East Hall (+1.2m ramp)
    #   D: (2350,  5100, -80)  14m x 12m  Compact Black Pre-Boss (-0.8m ramp)
    #   E: (5600,  4200,   0)  26m x 24m  Blue Skeleton King Boss Arena (+0.8m bridge)
    # =========================================================================
    CORR_W = 540.0

    # Corridor anchors (all incidence angles <= 34 deg!)
    d_S_to_A   = ( 700.0,  -150.0,   0.0)  # S East wall
    d_A_from_S = (1600.0,  -720.0,   0.0)  # A West wall

    d_S_to_B   = ( 150.0,   600.0,   0.0)  # S South wall
    d_B_from_S = ( 600.0,  1600.0,   0.0)  # B North wall

    d_B_to_C   = (2050.0,  2300.0,   0.0)  # B East wall
    d_C_from_B = (3150.0,  1650.0, 120.0)  # C West wall

    d_B_to_D   = (1400.0,  3600.0,   0.0)  # B South wall
    d_D_from_B = (2050.0,  4500.0, -80.0)  # D North wall

    d_D_to_E   = (3050.0,  5000.0, -80.0)  # D East wall
    d_E_from_D = (4300.0,  4350.0,   0.0)  # E West wall

    w_SA = doorway_width_for_corridor(d_S_to_A, d_A_from_S, CORR_W, wall_is_horizontal=False)
    w_SB = doorway_width_for_corridor(d_S_to_B, d_B_from_S, CORR_W, wall_is_horizontal=True)
    w_BC = doorway_width_for_corridor(d_B_to_C, d_C_from_B, CORR_W + 40.0, wall_is_horizontal=False)
    w_BD = doorway_width_for_corridor(d_B_to_D, d_D_from_B, CORR_W, wall_is_horizontal=True)
    w_DE = doorway_width_for_corridor(d_D_to_E, d_E_from_D, CORR_W + 60.0, wall_is_horizontal=False)

    # =========================================================================
    # 1. ZONE S: SAFE ENTRY COURTYARD (Yellow, 0 Enemies)
    # =========================================================================
    f_s = "01_Zone_S_Entry"
    build_rect_room(
        cx=0.0, cy=0.0, z_floor=0.0, sx=1400.0, sy=1200.0, wall_h=300.0,
        folder=f_s,
        doorway_points=[(d_S_to_A[0], d_S_to_A[1], w_SA), (d_S_to_B[0], d_S_to_B[1], w_SB)],
        chamfer=180.0, floor_mat=MAT_FLOOR_LIGHT,
    )
    place_box(-220.0, 0.0, 0.0, 440.0, 440.0, 14.0, mat_path=MAT_ACCENT_GREEN, folder=f_s, label_prefix="EntryPad")
    ps = get_actor_sub().spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-220.0, 0.0, 116.0), unreal.Rotator(0.0, 22.0, 0.0))
    ps.set_actor_label("PlayerStart_Map02")
    ps.set_folder_path(f_s)
    spawn_point_light(0.0, 0.0, 420.0, unreal.LinearColor(1.0, 0.82, 0.28, 1.0), 12000.0, 1400.0, f_s, "Light_ZoneS_YellowEntry")

    # =========================================================================
    # 2. ZONE A: NORTHEAST PILLARED CRYPT (Black A - 16m x 13m, 4 Skeletons)
    # =========================================================================
    f_a = "02_Zone_A_NorthCrypt"
    build_rect_room(
        cx=2400.0, cy=-1000.0, z_floor=0.0, sx=1600.0, sy=1300.0, wall_h=340.0,
        folder=f_a,
        doorway_points=[(d_A_from_S[0], d_A_from_S[1], w_SA)],
        chamfer=0.0, floor_mat=MAT_FLOOR_LIGHT,
    )
    place_pillar(2120.0, -880.0, 0.0, 150.0, 380.0, MAT_ACCENT_GREEN, f_a, "CryptPillar")
    place_pillar(2620.0, -1180.0, 0.0, 150.0, 380.0, MAT_ACCENT_GREEN, f_a, "CryptPillar")
    place_box(1950.0, -1350.0, 0.0, 300.0, 90.0, 110.0, yaw_deg=14.0, mat_path=MAT_WALL_DARK, folder=f_a, label_prefix="LowCover")
    place_box(2930.0, -1000.0, 0.0, 420.0, 680.0, 40.0, mat_path=MAT_ACCENT_GREEN, folder=f_a, label_prefix="AltarDais")
    place_tilted_plank((2560.0, -1000.0, 0.0), (2730.0, -1000.0, 40.0), 320.0, 40.0, MAT_FLOOR_CORR, f_a, "AltarRamp")

    # =========================================================================
    # 3. ZONE B: CENTRAL HUB COURTYARD (Black B - 22m x 20m, 5 Skeletons)
    # =========================================================================
    f_b = "03_Zone_B_CentralHub"
    build_rect_room(
        cx=950.0, cy=2600.0, z_floor=0.0, sx=2200.0, sy=2000.0, wall_h=360.0,
        folder=f_b,
        doorway_points=[
            (d_B_from_S[0], d_B_from_S[1], w_SB),
            (d_B_to_C[0],   d_B_to_C[1],   w_BC),
            (d_B_to_D[0],   d_B_to_D[1],   w_BD),
        ],
        chamfer=320.0, floor_mat=MAT_FLOOR_LIGHT,
    )
    place_box(920.0, 2600.0, 0.0, 300.0, 300.0, 260.0, yaw_deg=45.0, mat_path=MAT_ACCENT_GREEN, folder=f_b, label_prefix="HubObelisk")
    place_box(380.0, 2940.0, 0.0, 420.0, 110.0, 130.0, yaw_deg=-25.0, mat_path=MAT_WALL_DARK, folder=f_b, label_prefix="HubCover")
    place_box(1440.0, 2080.0, 0.0, 380.0, 110.0, 130.0, yaw_deg=20.0, mat_path=MAT_WALL_DARK, folder=f_b, label_prefix="HubCover")
    place_pillar(1480.0, 3060.0, 0.0, 160.0, 380.0, MAT_WALL_DARK, f_b, "HubPillar")

    # =========================================================================
    # 4. ZONE C: EAST GRAND TRAINING HALL (Large Black C - 28m x 24m, Z=+120, 6 Skeletons)
    # =========================================================================
    f_c = "04_Zone_C_EastHall"
    build_rect_room(
        cx=4550.0, cy=1250.0, z_floor=120.0, sx=2800.0, sy=2400.0, wall_h=420.0,
        folder=f_c,
        doorway_points=[(d_C_from_B[0], d_C_from_B[1], w_BC)],
        chamfer=380.0, floor_mat=MAT_FLOOR_LIGHT,
    )
    for px in (3950.0, 5100.0):
        for py in (670.0, 1830.0):
            place_pillar(px, py, 120.0, 180.0, 460.0, MAT_ACCENT_GREEN, f_c, "HallColumn")
    place_box(4400.0, 1250.0, 120.0, 130.0, 520.0, 115.0, yaw_deg=12.0, mat_path=MAT_WALL_DARK, folder=f_c, label_prefix="HallBarricade")
    place_box(5630.0, 1250.0, 120.0, 480.0, 1100.0, 50.0, mat_path=MAT_ACCENT_GREEN, folder=f_c, label_prefix="HallDais")
    place_tilted_plank((5170.0, 1250.0, 120.0), (5400.0, 1250.0, 170.0), 460.0, 50.0, MAT_FLOOR_CORR, f_c, "HallDaisRamp")

    # =========================================================================
    # 5. ZONE D: SOUTH PRE-BOSS BASTION (Small Black D - 14m x 12m, Z=-80, 3 Skeletons)
    # =========================================================================
    f_d = "05_Zone_D_PreBoss"
    build_rect_room(
        cx=2350.0, cy=5100.0, z_floor=-80.0, sx=1400.0, sy=1200.0, wall_h=340.0,
        folder=f_d,
        doorway_points=[
            (d_D_from_B[0], d_D_from_B[1], w_BD),
            (d_D_to_E[0],   d_D_to_E[1],   w_DE),
        ],
        chamfer=200.0, floor_mat=MAT_FLOOR_LIGHT,
    )
    place_pillar(2350.0, 5080.0, -80.0, 170.0, 360.0, MAT_ACCENT_GREEN, f_d, "BastionPillar", rotated=True)
    place_box(2350.0, 5580.0, -80.0, 460.0, 110.0, 120.0, mat_path=MAT_WALL_DARK, folder=f_d, label_prefix="BastionCurb")

    # =========================================================================
    # 6. ZONE E: BOSS ARENA - SKELETON KING THRONE (Blue E - 26m x 24m, Z=0)
    # =========================================================================
    f_e = "06_Zone_E_BossArena"
    build_rect_room(
        cx=5600.0, cy=4200.0, z_floor=0.0, sx=2600.0, sy=2400.0, wall_h=480.0,
        folder=f_e,
        doorway_points=[(d_E_from_D[0], d_E_from_D[1], w_DE)],
        chamfer=520.0, floor_mat=MAT_FLOOR_LIGHT,
    )
    for px in (4940.0, 6160.0):
        for py in (3480.0, 4920.0):
            place_pillar(px, py, 0.0, 200.0, 520.0, MAT_WALL_DARK, f_e, "BossPillar", rotated=True)
    place_box(5500.0, 4200.0, 0.0, 1100.0, 1100.0, 6.0, yaw_deg=45.0, mat_path=MAT_ACCENT_GREEN, folder=f_e, label_prefix="BossArenaRing")
    place_box(6540.0, 4200.0, 0.0, 520.0, 1050.0, 60.0, mat_path=MAT_ACCENT_GREEN, folder=f_e, label_prefix="BossThroneDais")
    place_tilted_plank((6020.0, 4200.0, 0.0), (6290.0, 4200.0, 60.0), 500.0, 60.0, MAT_FLOOR_CORR, f_e, "BossThroneRamp")
    spawn_point_light(5600.0, 4200.0, 520.0, unreal.LinearColor(0.22, 0.52, 1.0, 1.0), 18000.0, 2000.0, f_e, "Light_ZoneE_BlueBossCenter")
    spawn_point_light(6450.0, 4200.0, 380.0, unreal.LinearColor(0.30, 0.65, 1.0, 1.0), 14000.0, 1500.0, f_e, "Light_ZoneE_BlueThrone")

    # =========================================================================
    # 7. FIVE CONNECTING CORRIDORS (Red links on diagram)
    # =========================================================================
    f_corr = "07_Corridors"
    build_corridor(d_S_to_A, d_A_from_S, CORR_W,        240.0, f_corr, "Corr_S_to_A")
    build_corridor(d_S_to_B, d_B_from_S, CORR_W,        240.0, f_corr, "Corr_S_to_B")
    build_corridor(d_B_to_C, d_C_from_B, CORR_W + 40.0, 260.0, f_corr, "Corr_B_to_C_Ramp")
    build_corridor(d_B_to_D, d_D_from_B, CORR_W,        240.0, f_corr, "Corr_B_to_D_Ramp")
    build_corridor(d_D_to_E, d_E_from_D, CORR_W + 60.0, 280.0, f_corr, "Corr_D_to_E_Bridge")

    # =========================================================================
    # 8. SKELETON ENEMIES ONLY (NO WOLVES!)
    #    - Normal Skeleton: BP_SkeletonLight, MonsterBaseID=31 (Lv7), Default_Normal
    #    - Elite Skeleton:  BP_SkeletonLight, MonsterBaseID=302 (Lv8), Default_Elite, scale=1.14
    #    - Boss:            BP_SkeletonKing,  MonsterBaseID=301 (Lv10, bIsBoss), Boss_SkeletonKing, scale=1.35
    # =========================================================================
    f_en = "08_Enemies"

    # Zone A (4 skeletons: 3 normal + 1 elite)
    spawn_skeleton(BP_SKELETON_LIGHT, 2180.0,  -660.0,   0.0,  150.0, 31,  "Default_Normal", 1.00, f_en, "ZoneA_Skel_01")
    spawn_skeleton(BP_SKELETON_LIGHT, 2480.0,  -780.0,   0.0,  165.0, 31,  "Default_Normal", 1.00, f_en, "ZoneA_Skel_02")
    spawn_skeleton(BP_SKELETON_LIGHT, 2320.0, -1300.0,   0.0,  120.0, 31,  "Default_Normal", 1.00, f_en, "ZoneA_Skel_03")
    spawn_skeleton(BP_SKELETON_LIGHT, 2890.0, -1000.0,  40.0,  180.0, 302, "Default_Elite",  1.14, f_en, "ZoneA_SkelElite_01")

    # Zone B (5 skeletons: 4 normal + 1 elite)
    spawn_skeleton(BP_SKELETON_LIGHT,  600.0,  2240.0,   0.0, -105.0, 31,  "Default_Normal", 1.00, f_en, "ZoneB_Skel_01")
    spawn_skeleton(BP_SKELETON_LIGHT, 1180.0,  2220.0,   0.0, -140.0, 31,  "Default_Normal", 1.00, f_en, "ZoneB_Skel_02")
    spawn_skeleton(BP_SKELETON_LIGHT,  560.0,  2760.0,   0.0,  -45.0, 31,  "Default_Normal", 1.00, f_en, "ZoneB_Skel_03")
    spawn_skeleton(BP_SKELETON_LIGHT, 1160.0,  3080.0,   0.0, -135.0, 31,  "Default_Normal", 1.00, f_en, "ZoneB_Skel_04")
    spawn_skeleton(BP_SKELETON_LIGHT, 1580.0,  2600.0,   0.0,  180.0, 302, "Default_Elite",  1.14, f_en, "ZoneB_SkelElite_01")

    # Zone C (6 skeletons: 4 normal + 2 elites — large arena)
    spawn_skeleton(BP_SKELETON_LIGHT, 3810.0,  1410.0, 120.0,  160.0, 31,  "Default_Normal", 1.00, f_en, "ZoneC_Skel_01")
    spawn_skeleton(BP_SKELETON_LIGHT, 4070.0,   910.0, 120.0,  140.0, 31,  "Default_Normal", 1.00, f_en, "ZoneC_Skel_02")
    spawn_skeleton(BP_SKELETON_LIGHT, 4730.0,  1690.0, 120.0,  170.0, 31,  "Default_Normal", 1.00, f_en, "ZoneC_Skel_03")
    spawn_skeleton(BP_SKELETON_LIGHT, 4790.0,   830.0, 120.0,  165.0, 31,  "Default_Normal", 1.00, f_en, "ZoneC_Skel_04")
    spawn_skeleton(BP_SKELETON_LIGHT, 5530.0,  1030.0, 170.0,  180.0, 302, "Default_Elite",  1.16, f_en, "ZoneC_SkelElite_01")
    spawn_skeleton(BP_SKELETON_LIGHT, 5530.0,  1470.0, 170.0,  180.0, 302, "Default_Elite",  1.16, f_en, "ZoneC_SkelElite_02")

    # Zone D (3 skeletons: 2 normal + 1 elite — compact pre-boss bastion)
    spawn_skeleton(BP_SKELETON_LIGHT, 2060.0,  4960.0, -80.0,  -80.0, 31,  "Default_Normal", 1.00, f_en, "ZoneD_Skel_01")
    spawn_skeleton(BP_SKELETON_LIGHT, 2240.0,  5360.0, -80.0, -110.0, 31,  "Default_Normal", 1.00, f_en, "ZoneD_Skel_02")
    spawn_skeleton(BP_SKELETON_LIGHT, 2680.0,  5100.0, -80.0,  180.0, 302, "Default_Elite",  1.14, f_en, "ZoneD_SkelElite_01")

    # Zone E (Boss Arena: 1 Skeleton King Boss on Throne Dais + 2 flanking guards)
    spawn_skeleton(BP_SKELETON_KING,  6480.0,  4200.0,  60.0,  180.0, 301, "Boss_SkeletonKing", 1.35, f_en, "ZoneE_Boss_SkeletonKing")
    spawn_skeleton(BP_SKELETON_LIGHT, 5700.0,  3660.0,   0.0,  155.0, 31,  "Default_Normal",    1.00, f_en, "ZoneE_BossGuard_01")
    spawn_skeleton(BP_SKELETON_LIGHT, 5700.0,  4740.0,   0.0, -155.0, 31,  "Default_Normal",    1.00, f_en, "ZoneE_BossGuard_02")

    try:
        unreal.NavigationSystemV1.build(world)
    except Exception as exc:
        unreal.log_warning(f"NavMesh build note: {exc}")

    saved = lvl_sub.save_current_level()
    assert saved, f"Failed to save {MAP_PATH}"
    unreal.log_warning(f"MAP02_GRAYBOX_BUILD_SUCCESS: {MAP_PATH} (actors={len(get_actor_sub().get_all_level_actors())})")


build_map02()
