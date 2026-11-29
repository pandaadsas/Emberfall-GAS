"""Create the built-in LAN profiles with the Unreal Python commandlet."""

import unreal


PROFILE_FOLDER = "/Game/Blueprints/Game/LanMatches"
SPEAR_ENEMY = "/Game/Blueprints/Character/Goblin_Spear/BP_GoblineSpear.BP_GoblineSpear_C"


def create_profile(map_name, display_name, match_id, capacity, encounter_players, offsets):
    asset_name = f"DA_Lan{map_name}"
    asset_path = f"{PROFILE_FOLDER}/{asset_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        unreal.log(f"LAN_PROFILE_EXISTS {asset_path}")
        return

    world = unreal.load_asset(f"/Game/Maps/{map_name}.{map_name}")
    enemy_class = unreal.load_class(None, SPEAR_ENEMY)
    if world is None or enemy_class is None:
        raise RuntimeError(f"Missing map or encounter class for {asset_name}")
    guid, valid_guid = unreal.GuidLibrary.parse_string_to_guid(match_id)
    if not valid_guid:
        raise RuntimeError(f"Invalid match GUID for {asset_name}")

    encounter = []
    for x, y, z in offsets:
        spawn = unreal.DuraLanEnemySpawn()
        spawn.set_editor_property("enemy_class", enemy_class)
        spawn.set_editor_property("offset", unreal.Vector(x, y, z))
        encounter.append(spawn)

    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.DuraLanMatchDefinition)
    profile = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        asset_name, PROFILE_FOLDER, unreal.DuraLanMatchDefinition, factory
    )
    if profile is None:
        raise RuntimeError(f"Could not create {asset_path}")

    profile.set_editor_property("map", world)
    profile.set_editor_property("display_name", display_name)
    profile.set_editor_property("match_id", guid)
    profile.set_editor_property("max_players", capacity)
    profile.set_editor_property("encounter_min_players", encounter_players)
    profile.set_editor_property("encounter", encounter)
    if not unreal.EditorAssetLibrary.save_loaded_asset(profile):
        raise RuntimeError(f"Could not save {asset_path}")
    unreal.log(f"LAN_PROFILE_CREATED {asset_path}")


create_profile("Dungeon1", "地牢一", "592E10DA3A4C4D01526D03C23C805B41", 2, 2,
               [(780, -100, 0), (940, 120, 0)])
create_profile("Dungeon2", "地牢二", "4A571FC97AF3451E3D21926F337A8840", 3, 2,
               [(350, -100, 0), (500, 120, 0)])
