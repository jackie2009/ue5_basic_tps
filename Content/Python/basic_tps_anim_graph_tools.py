"""Animation Blueprint editing tools for the basic_tps project.

The stock BlueprintTools cannot create nodes inside state-machine state graphs,
and no stock toolset authors sync markers. These tools fill only those gaps;
wiring and node properties still go through BlueprintTools and ObjectTools.
"""
import unreal
import toolset_registry
from toolset_registry.registration import Registration

_SAMPLE_RATE = 120.0


@unreal.uclass()
class BasicTpsAnimGraphTools(unreal.ToolsetDefinition):
    """Edits Animation Blueprint graphs at any nesting depth (including state machine
    states) and authors foot-plant sync markers on locomotion sequences."""

    @toolset_registry.tool_call
    @staticmethod
    def find_anim_node_types(graph: unreal.EdGraph, type_id_filter: str) -> list[str]:
        """Lists node type ids that can be created in an animation graph.

        Args:
            graph: Any animation graph, including a state or transition graph.
            type_id_filter: Case-insensitive substring of the type id.

        Returns:
            Matching type ids, usable with create_anim_node.
        """
        editor = BasicTpsAnimGraphTools._editor(graph)
        needle = type_id_filter.lower()
        return [t for t in editor.list_available_nodes([]) if needle in t.lower()]

    @toolset_registry.tool_call
    @staticmethod
    def create_anim_node(graph: unreal.EdGraph, type_id: str, pos: unreal.IntPoint) -> unreal.EdGraphNode:
        """Creates a node in an animation graph, including state and transition graphs.

        Args:
            graph: The graph to add the node to.
            type_id: A type id returned by find_anim_node_types.
            pos: Node position in graph units.

        Returns:
            The created node.
        """
        editor = BasicTpsAnimGraphTools._editor(graph)
        node = editor.create_node_from_name(type_id, unreal.Vector2D(pos.x, pos.y), [], None)
        if not isinstance(node, unreal.EdGraphNode):
            raise RuntimeError(f"Could not create node '{type_id}' in {graph.get_path_name()}.")
        node.set_node_pos(pos)
        return node

    @toolset_registry.tool_call
    @staticmethod
    def add_foot_sync_markers(
            sequence: unreal.AnimSequence,
            left_foot_bone: str,
            right_foot_bone: str,
            track_name: str = "FootSync") -> dict[str, float]:
        """Replaces the 'L' and 'R' sync markers with one marker per foot at that foot's
        lowest height in the clip (the plant). The sequence is marked dirty, not saved.

        Args:
            sequence: A single-cycle looping locomotion sequence.
            left_foot_bone: Bone tracked for the 'L' marker, e.g. ik_foot_l.
            right_foot_bone: Bone tracked for the 'R' marker, e.g. ik_foot_r.
            track_name: Notify track that holds the markers; created if missing.

        Returns:
            Marker name mapped to its time in seconds.
        """
        lib = unreal.AnimationLibrary
        length = lib.get_sequence_length(sequence)
        if length <= 0.0:
            raise RuntimeError(f"{sequence.get_path_name()} has no length.")
        steps = max(2, int(length * _SAMPLE_RATE))
        times = [length * i / steps for i in range(steps)]
        result = {}
        for marker, bone in (("L", left_foot_bone), ("R", right_foot_bone)):
            heights = [lib.get_bone_pose_for_time(sequence, bone, t, False).translation.z for t in times]
            result[marker] = times[heights.index(min(heights))]
        sequence.modify()
        lib.remove_animation_sync_markers_by_name(sequence, "L")
        lib.remove_animation_sync_markers_by_name(sequence, "R")
        if not lib.is_valid_anim_notify_track_name(sequence, track_name):
            lib.add_animation_notify_track(sequence, track_name)
        for marker, time in result.items():
            lib.add_animation_sync_marker(sequence, marker, time, track_name)
        return result

    @staticmethod
    def _editor(graph: unreal.EdGraph) -> unreal.BlueprintGraphEditor:
        editor = unreal.BlueprintGraphEditor.get_graph_editor(graph)
        if not isinstance(editor, unreal.BlueprintGraphEditor):
            raise RuntimeError(f"No graph editor for {graph.get_path_name()}.")
        return editor


_registration = Registration([BasicTpsAnimGraphTools])


def register():
    _registration.register()
