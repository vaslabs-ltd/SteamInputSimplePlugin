// Copyright Vaslabs LTD 2026 All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "SteamInputActionSettings.generated.h"

class UInputMappingContext;

/** What kind of Steam In-Game Action this is (the section it sits in, in the action manifest). */
UENUM(BlueprintType)
enum class ESteamInputActionType : uint8
{
	/** "Button": on or off. Key may be any gamepad button, or a trigger axis (sent as fully pulled). */
	Button,
	/** "AnalogTrigger": 0..1. Key is Gamepad_LeftTriggerAxis or Gamepad_RightTriggerAxis. */
	Trigger,
	/** "StickPadGyro" with input_mode joystick_move: -1..1 on two axes. Key is Gamepad_Left2D or Gamepad_Right2D. */
	Stick
};

/** One Steam action and the Xbox control the game already reads for it. */
USTRUCT(BlueprintType)
struct FSteamInputActionKey
{
	GENERATED_BODY()

	/** The action's name in the action manifest. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	FName Action;

	/** The action's kind: its section in the manifest, which decides the keys it can send. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	ESteamInputActionType Type = ESteamInputActionType::Button;

	/** The gamepad key the game sees while the action is held. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	FKey Key;
};

/** One action set of the manifest, and when it is the active one. */
USTRUCT(BlueprintType)
struct FSteamInputActionSetKeys
{
	GENERATED_BODY()

	/** The action set's name in the action manifest. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	FName Name;

	/**
	 * The set is active for a player while one of these mapping contexts is on the player's Enhanced Input subsystem.
	 * With several, the context with the highest priority wins, then the earlier set.
	 */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	TArray<TSoftObjectPtr<UInputMappingContext>> MappingContexts;

	/** The set's actions and the key each one sends. Every action of the set in the manifest should be listed. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	TArray<FSteamInputActionKey> Actions;
};

/**
 * Project Settings > Plugins > Steam Input Actions.
 *
 * With an action manifest (Steam In-Game Actions), Steam stops presenting the pad as an emulated Xbox pad: the game
 * reads actions through the Steam Input API instead. This plugin reads them and sends the game the same Xbox key
 * events it would have got from the emulated pad (Action -> Key below), so input mappings, Blueprints and widgets
 * stay as they are, while players remap actions in Steam and prompts show the buttons they actually bound.
 *
 * Which set is active per player: an override (USteamInputSubsystem::SetActionSetOverride) if any, else the
 * Focused Widget Action Set while one of the player's widgets has keyboard focus, else the set of the player's
 * highest-priority listed mapping context, else the Default Action Set.
 *
 * Pads whose Steam configuration has no actions (a template, or Steam Input off) keep working as plain gamepads.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Steam Input Actions"))
class STEAMINPUTSIMPLEPLUGIN_API USteamInputActionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const USteamInputActionSettings& Get() { return *GetDefault<USteamInputActionSettings>(); }

	/** Read Steam actions at all. Off: every pad stays an emulated gamepad (as before action manifests). */
	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	bool bEnableActionInput = true;

	/**
	 * The action manifest, relative to the project folder (packaged: the <Project> folder next to the executable),
	 * e.g. Content/SteamInput/game_actions.vdf. When set and present, the game hands it to Steam at startup
	 * (SetInputActionManifestFilePath), so playtests and app ID 480 use it without the partner site setting.
	 * Stage its folder with DirectoriesToAlwaysStageAsNonUFS.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	FString ActionManifestPath;

	/** The manifest's action sets: when each is active and what its actions send. Order breaks priority ties. */
	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	TArray<FSteamInputActionSetKeys> ActionSets;

	/** Active while the player's Slate user has keyboard focus on a widget (not the game viewport). None: off. */
	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	FName FocusedWidgetActionSet;

	/** Active when nothing else matches (no local player for the pad yet, or no listed mapping context). */
	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	FName DefaultActionSet;

	const FSteamInputActionSetKeys* FindSet(FName SetName) const
	{
		return ActionSets.FindByPredicate([SetName](const FSteamInputActionSetKeys& Set) { return Set.Name == SetName; });
	}
};
