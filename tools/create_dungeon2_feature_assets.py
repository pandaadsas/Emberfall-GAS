"""Create or regenerate the Dungeon 2 Game Feature assets with the Unreal Python commandlet."""

import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from create_lan_match_assets import create_profile
from create_startup_ability_set import ABILITY_ROOT, startup_entry


ROOT = "/DuraDungeon2"


def data_asset(name, cls, folder=ROOT):
    path = f"{folder}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)
    if asset is None:
        raise RuntimeError(f"Could not create {path}")
    return asset


def create_feature():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([ROOT], force_rescan=True)
    match = create_profile("Dungeon2", "地牢二", "4A571FC97AF3451E3D21926F337A8840", 3, 2,
                           [(350, -100, 0), (500, 120, 0)], folder=f"{ROOT}/LanMatches")
    abilities = data_asset("DA_Dungeon2MatchAbilities", unreal.DuraAbilitySet, f"{ROOT}/Abilities")
    abilities.set_editor_property("abilities", [
        startup_entry(f"{ABILITY_ROOT}/PassiveSpells/GA_HaloOfProtection.GA_HaloOfProtection_C", "InputTag.Passive.1"),
    ])

    feature = data_asset("GameFeatureData", unreal.GameFeatureData)
    action_class = unreal.load_class(None, "/Script/Dura.DuraLanMatchFeatureAction")
    if action_class is None:
        raise RuntimeError("Could not load the Dura LAN match feature action")
    actions = feature.get_editor_property("actions")
    action = next((action for action in actions if action and action.get_class() == action_class), None)
    if action is None:
        action = unreal.new_object(action_class, outer=feature, name="AddLanMatch")
    action.set_editor_property("match", match)
    action.set_editor_property("PlayerAbilities", abilities)
    feature.set_editor_property("actions", [action])

    match_scan = unreal.PrimaryAssetTypeInfo()
    if not match_scan.import_text(
        '(PrimaryAssetType="DuraLanMatchDefinition",AssetBaseClass="/Script/Dura.DuraLanMatchDefinition",'
        'bHasBlueprintClasses=False,bIsEditorOnly=False,Directories=((Path="LanMatches")),Rules=(CookRule=AlwaysCook))'
    ):
        raise RuntimeError("Could not configure the Dungeon 2 match scan")
    feature.set_editor_property("primary_asset_types_to_scan", [match_scan])

    for asset in (abilities, feature):
        if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {asset.get_path_name()}")
    unreal.log("DURA_DUNGEON2_FEATURE_CREATED")


if __name__ == "__main__":
    create_feature()
