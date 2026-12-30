"""Remove only the four unsaved assets created for this test after stopping PIE."""
import unreal as u
assert not u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
base='/Game/PWGSurface08Scratch/'
paths=[base+'DA_S08Six']+[base+'Generated/TA_DA_S08Six_'+k for k in ('BaseColor','Normal','PackedARH')]
a=u.EditorAssetLibrary
assert {str(x).split('.')[0] for x in a.list_assets(base)} == set(paths)
objects=[a.load_asset(x) for x in paths]
assert all(o and o.get_path_name().split('.')[0]==x for o,x in zip(objects,paths))
assert all(set(a.find_package_referencers_for_asset(x))<=set(paths) for x in paths)
assert a.delete_loaded_assets(objects)
if a.does_directory_exist(base) and not a.list_assets(base, True, False):
    a.delete_directory(base)
