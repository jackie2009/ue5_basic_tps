"""basic_tps editor startup: registers project toolsets with the ToolsetRegistry (unreal-mcp)."""
import unreal

_tick_handle = None


def _register_project_toolsets(_delta_seconds):
    global _tick_handle
    unreal.unregister_slate_post_tick_callback(_tick_handle)
    try:
        import basic_tps_anim_graph_tools
        basic_tps_anim_graph_tools.register()
        unreal.log("[basic_tps] AnimGraph toolset registered")
    except Exception as exc:  # noqa: BLE001
        unreal.log_warning(f"[basic_tps] AnimGraph toolset registration failed: {exc}")
    try:
        import basic_tps_asset_tools
        basic_tps_asset_tools.register()
        unreal.log("[basic_tps] Asset toolset registered")
    except Exception as exc:  # noqa: BLE001
        unreal.log_warning(f"[basic_tps] Asset toolset registration failed: {exc}")


# Deferred one tick so engine plugin packages such as toolset_registry are importable.
_tick_handle = unreal.register_slate_post_tick_callback(_register_project_toolsets)
