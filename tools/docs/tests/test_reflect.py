from reflect import display_name, parse_doc, parse_header

SETTINGS = '''
#pragma once
#include "SteamInputActionSettings.generated.h"

/** What kind of action. */
UENUM(BlueprintType)
enum class ESteamInputActionType : uint8
{
	/** On or off. */
	Button,
	Trigger UMETA(DisplayName = "Analog Trigger"),
	// a line comment, not a doc
	Stick
};

/** One action. */
USTRUCT(BlueprintType)
struct FSteamInputActionKey
{
	GENERATED_BODY()

	/** The action's name. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Steam Input|Actions")
	FName Action;

	UPROPERTY(Config, EditAnywhere)
	ESteamInputActionType Type = ESteamInputActionType::Button;
};

/**
 * Project Settings > Plugins > Steam Input Actions.
 *
 * - first point
 * - second point
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Steam Input Actions"))
class STEAMINPUTSIMPLEPLUGIN_API USteamInputActionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** Read actions at all. */
	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	bool bEnableActionInput = true;

	UPROPERTY(Config, EditAnywhere, Category = "Steam Input|Actions")
	TMap<ESteamInputActionType, FSteamInputActionKey> Map;

	const FSteamInputActionKey* FindSet(FName SetName) const
	{
		return nullptr;
	}
};
'''

SUBSYSTEM = '''
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnPauseRequested, ESteamInputAutoPauseReason, Reason, int32, PlayerIndex);

/* Old style comment. */
UDELEGATE(BlueprintCallable)
DECLARE_DYNAMIC_DELEGATE_OneParam(FOnOverlay, bool, bActive);

/** The subsystem. */
UCLASS()
class STEAMINPUTSIMPLEPLUGIN_API USteamInputSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	USteamInputSubsystem();

	/** Convenience accessor. */
	static USteamInputSubsystem* Get();

	/**
	 * Sets the override.
	 * @param Owner  Who owns it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Actions", meta = (DefaultToSelf = "Owner"))
	void SetActionSetOverride(const UObject* Owner, FName ActionSet);

	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	int64 GetHandle(int32 GamepadIndex) const { return static_cast<int64>(Find(GamepadIndex)); }

	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Feedback")
	void TriggerVibration(int32 GamepadIndex, float LeftMotor, float RightTrigger = 0.f);

	/** Fired on pause. */
	UPROPERTY(BlueprintAssignable, Category = "Steam Input|Pause")
	FOnPauseRequested OnPauseRequested;

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

private:
	/** Private: never documented. */
	UFUNCTION()
	void HandleSomething();

	/** Private helper. */
	uint64 Find(int32 GamepadIndex) const;
};
'''


def test_enum_values_comments_and_display_names():
    header = parse_header(SETTINGS)
    (enum,) = header.enums
    assert enum.name == "ESteamInputActionType"
    assert enum.doc.text == "What kind of action."
    assert [v.name for v in enum.values] == ["Button", "Trigger", "Stick"]
    assert enum.values[0].doc.text == "On or off."
    assert enum.values[1].display_name == "Analog Trigger"
    assert not enum.values[2].doc


def test_structs_and_settings_classes():
    header = parse_header(SETTINGS)
    struct, settings = header.classes
    assert struct.kind == "struct" and struct.name == "FSteamInputActionKey"
    assert [p.name for p in struct.properties] == ["Action", "Type"]
    assert struct.properties[0].specifiers.category == "Steam Input|Actions"
    assert struct.properties[1].default == "ESteamInputActionType::Button"

    assert settings.is_settings and settings.config_file == "Game"
    assert settings.display_name == "Steam Input Actions"
    assert settings.script_name == "SteamInputActionSettings"
    assert settings.properties[0].display_name == "Enable Action Input"
    assert settings.properties[0].default == "true"
    assert settings.properties[1].type == "TMap<ESteamInputActionType, FSteamInputActionKey>"
    assert "- first point\n- second point" in settings.doc.text
    # Undocumented C++ helpers and overrides stay out.
    assert settings.cpp_functions == []


def test_functions_specifiers_and_access():
    header = parse_header(SUBSYSTEM)
    (cls,) = header.classes
    names = [f.name for f in cls.functions]
    assert names == ["SetActionSetOverride", "GetHandle", "TriggerVibration"]  # private UFUNCTION skipped

    override = cls.functions[0]
    assert override.specifiers.meta["DefaultToSelf"] == "Owner"
    assert override.doc.params == {"Owner": "Who owns it."}
    assert override.doc.text == "Sets the override."
    assert [(p.type, p.name) for p in override.params] == [("const UObject*", "Owner"), ("FName", "ActionSet")]

    handle = cls.functions[1]
    assert handle.is_pure and handle.is_const and handle.return_type == "int64"

    vibration = cls.functions[2]
    assert vibration.params[-1].default == "0.f"
    assert vibration.display_name == "Trigger Vibration"


def test_cpp_api_is_public_documented_and_not_overrides():
    (cls,) = parse_header(SUBSYSTEM).classes
    assert [f.name for f in cls.cpp_functions] == ["Get"]
    assert cls.cpp_functions[0].is_static


def test_events_and_delegates():
    header = parse_header(SUBSYSTEM)
    (cls,) = header.classes
    (event,) = [p for p in cls.properties if p.is_event]
    assert event.type == "FOnPauseRequested" and event.doc.text == "Fired on pause."

    pause, overlay = header.delegates
    assert pause.is_multicast
    assert [(p.type, p.name) for p in pause.params] == [("ESteamInputAutoPauseReason", "Reason"), ("int32", "PlayerIndex")]
    assert not overlay.is_multicast
    assert overlay.doc.text == "Old style comment."


def test_display_names():
    assert display_name("SetActionSetOverride") == "Set Action Set Override"
    assert display_name("bReleaseTriggersWhilePaused", is_bool=True) == "Release Triggers While Paused"
    assert display_name("GetGamepadIndexForHandle") == "Get Gamepad Index For Handle"
    assert display_name("XboxTexture") == "Xbox Texture"


def test_doc_comment_tags():
    doc = parse_doc("/**\n * Text line one\n * continues.\n * @param A first\n * @return the value\n */")
    assert doc.text == "Text line one continues."
    assert doc.params == {"A": "first"}
    assert doc.returns == "the value"
