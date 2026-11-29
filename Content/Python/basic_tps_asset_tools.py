"""Static mesh helpers for the basic_tps project.

The stock StaticMeshTools cannot add sockets. Weapon blueprints (BP_WeaponBase)
trace hits between the mesh sockets named by bladeStartSocket / bladeEndSocket,
so imported weapon meshes need those sockets.
"""
import unreal
import toolset_registry
from toolset_registry.registration import Registration


@unreal.uclass()
class BasicTpsAssetTools(unreal.ToolsetDefinition):
    """Adds or moves sockets on static mesh assets."""

    @toolset_registry.tool_call
    @staticmethod
    def set_static_mesh_socket(mesh: unreal.StaticMesh, socket_name: str, location: unreal.Vector) -> bool:
        """Adds a socket to a static mesh, or moves it if a socket with that name exists.

        Args:
            mesh: The static mesh asset to modify.
            socket_name: The socket name, e.g. BladeStart.
            location: The socket location in mesh local space (cm).

        Returns:
            True when the socket was added or moved. Save the mesh afterwards.
        """
        mesh.modify()
        socket = mesh.find_socket(socket_name)
        if socket is None:
            socket = unreal.StaticMeshSocket(mesh)
            socket.set_editor_property("socket_name", socket_name)
            mesh.add_socket(socket)
        socket.set_editor_property("relative_location", location)
        return True

    @toolset_registry.tool_call
    @staticmethod
    def list_static_mesh_sockets(mesh: unreal.StaticMesh) -> list[str]:
        """Lists the sockets of a static mesh as 'name: x, y, z'.

        Args:
            mesh: The static mesh asset to query.

        Returns:
            One entry per socket.
        """
        result = []
        for socket in mesh.get_editor_property("sockets") or []:
            loc = socket.get_editor_property("relative_location")
            result.append(f"{socket.get_editor_property('socket_name')}: {loc.x:.1f}, {loc.y:.1f}, {loc.z:.1f}")
        return result


_registration = Registration([BasicTpsAssetTools])


def register():
    _registration.register()
