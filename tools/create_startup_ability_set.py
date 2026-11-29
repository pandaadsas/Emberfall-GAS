"""Migrate the original Dura player defaults using the Unreal Python commandlet."""

import unreal


BLUEPRINTS = "/Game/Blueprints"
DATA = f"{BLUEPRINTS}/AbilitySystem/Data"
PLAYER = f"{BLUEPRINTS}/Character/Dura/BP_DuraCharacter"
GAME_INSTANCE = f"{BLUEPRINTS}/Game/BP_DuraGameInstance"
ABILITY_ROOT = f"{BLUEPRINTS}/AbilitySystem/Dura/Abilities"


def save_blueprint(path, property_name=None, value=None):
    blueprint = unreal.load_asset(path)
    if property_name:
        default = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
        default.set_editor_property(property_name, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    if not unreal.EditorAssetLibrary.save_loaded_asset(blueprint, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {path}")


def startup_entry(path, slot=None):
    ability = unreal.load_class(None, path)
    if ability is None:
        raise RuntimeError(f"Could not load {path}")
    entry = unreal.DuraAbilitySetEntry()
    entry.set_editor_property("ability", ability)
    entry.set_editor_property("level", 1)
    if slot:
        tag = unreal.GameplayTag()
        tag.import_text(f'(TagName="{slot}")')
        entry.set_editor_property("default_slot", tag)
    return entry


def create_startup_set():
    asset_name = "DA_DuraStartupAbilities"
    asset = unreal.load_asset(f"{DATA}/{asset_name}") if unreal.EditorAssetLibrary.does_asset_exist(
        f"{DATA}/{asset_name}"
    ) else None
    if asset is None:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.DuraAbilitySet)
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(asset_name, DATA, unreal.DuraAbilitySet, factory)
    if asset is None:
        raise RuntimeError(f"Could not create {DATA}/{asset_name}")
    asset.set_editor_property("abilities", [
        startup_entry(f"{ABILITY_ROOT}/Fire/FireBolt/GA_FireBolt.GA_FireBolt_C", "InputTag.LMB"),
        startup_entry(f"{ABILITY_ROOT}/Passive_Startup/GA_ListenForEvent.GA_ListenForEvent_C"),
    ])
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {DATA}/{asset_name}")

    catalog = unreal.load_asset(f"{DATA}/DA_AbilityInfo")
    if catalog is None:
        raise RuntimeError("Could not load the shared ability catalog")
    save_blueprint(GAME_INSTANCE, "ability_catalog", catalog)
    save_blueprint(PLAYER, "startup_ability_set", asset)
    for relative_path in (
        "Game/BP_DuraGameMode",
        "UI/Controller/BP_OverlayWidgetController",
        "UI/Controller/BP_SpellMenuWidgetController",
        "UI/Controller/BP_AttributeMenuWidgetController",
    ):
        save_blueprint(f"{BLUEPRINTS}/{relative_path}")

    for path, property_name, expected in (
        (GAME_INSTANCE, "ability_catalog", catalog),
        (PLAYER, "startup_ability_set", asset),
    ):
        default = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
        if default.get_editor_property(property_name) != expected:
            raise RuntimeError(f"{path} did not retain {property_name} after compilation")
    unreal.log("DURA_STARTUP_ABILITIES_MIGRATED")


if __name__ == "__main__":
    create_startup_set()
