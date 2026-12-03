// Copyright Vaslabs LTD 2026 All Rights Reserved.

#include "SteamInputPromptSubsystem.h"
#include "SteamInputPromptSettings.h"
#include "SteamInputSubsystem.h"
#include "SteamInputSimpleInternal.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"

DEFINE_LOG_CATEGORY_STATIC(LogSteamInputPrompts, Log, All);

namespace
{
	ESteamInputGlyphFamily ToFamily(ESteamControllerType Type)
	{
		switch (Type)
		{
		case ESteamControllerType::PS3:
		case ESteamControllerType::PS4:
		case ESteamControllerType::PS5:
			return ESteamInputGlyphFamily::PlayStation;
		case ESteamControllerType::SwitchPro:
		case ESteamControllerType::SwitchJoyCon:
			return ESteamInputGlyphFamily::Switch;
		case ESteamControllerType::SwitchJoyConSingle:
			return ESteamInputGlyphFamily::SwitchJoyCon;
		case ESteamControllerType::SteamDeck:
			return ESteamInputGlyphFamily::SteamDeck;
		case ESteamControllerType::SteamController:
			return ESteamInputGlyphFamily::SteamController;
		default:
			return ESteamInputGlyphFamily::Xbox;
		}
	}

	using EFamily = ESteamInputGlyphFamily;
	using EButton = ESteamInputPromptButton;

	/** Which glyph shows a Steam origin. Origins without one (back grips, trackpads, gyro) aren't listed. */
	const TMap<int32, TPair<EFamily, EButton>>& OriginGlyphs()
	{
		static const TMap<int32, TPair<EFamily, EButton>> Table = []
		{
			TMap<int32, TPair<EFamily, EButton>> Map;
			auto Add = [&Map](EInputActionOrigin Origin, EFamily Family, EButton Button) { Map.Add(Origin, { Family, Button }); };
#define SIS_XBOX(Prefix, StartName, BackName) \
			Add(k_EInputActionOrigin_##Prefix##_A, EFamily::Xbox, EButton::A); \
			Add(k_EInputActionOrigin_##Prefix##_B, EFamily::Xbox, EButton::B); \
			Add(k_EInputActionOrigin_##Prefix##_X, EFamily::Xbox, EButton::X); \
			Add(k_EInputActionOrigin_##Prefix##_Y, EFamily::Xbox, EButton::Y); \
			Add(k_EInputActionOrigin_##Prefix##_LeftBumper, EFamily::Xbox, EButton::LB); \
			Add(k_EInputActionOrigin_##Prefix##_RightBumper, EFamily::Xbox, EButton::RB); \
			Add(k_EInputActionOrigin_##Prefix##_##StartName, EFamily::Xbox, EButton::Start); \
			Add(k_EInputActionOrigin_##Prefix##_##BackName, EFamily::Xbox, EButton::Back); \
			Add(k_EInputActionOrigin_##Prefix##_LeftTrigger_Pull, EFamily::Xbox, EButton::LT); \
			Add(k_EInputActionOrigin_##Prefix##_LeftTrigger_Click, EFamily::Xbox, EButton::LT); \
			Add(k_EInputActionOrigin_##Prefix##_RightTrigger_Pull, EFamily::Xbox, EButton::RT); \
			Add(k_EInputActionOrigin_##Prefix##_RightTrigger_Click, EFamily::Xbox, EButton::RT);
			SIS_XBOX(XBoxOne, Menu, View)
			SIS_XBOX(XBox360, Start, Back)
#undef SIS_XBOX
#define SIS_PS(Prefix, StartName, BackName) \
			Add(k_EInputActionOrigin_##Prefix##_X, EFamily::PlayStation, EButton::A); \
			Add(k_EInputActionOrigin_##Prefix##_Circle, EFamily::PlayStation, EButton::B); \
			Add(k_EInputActionOrigin_##Prefix##_Square, EFamily::PlayStation, EButton::X); \
			Add(k_EInputActionOrigin_##Prefix##_Triangle, EFamily::PlayStation, EButton::Y); \
			Add(k_EInputActionOrigin_##Prefix##_LeftBumper, EFamily::PlayStation, EButton::LB); \
			Add(k_EInputActionOrigin_##Prefix##_RightBumper, EFamily::PlayStation, EButton::RB); \
			Add(k_EInputActionOrigin_##Prefix##_##StartName, EFamily::PlayStation, EButton::Start); \
			Add(k_EInputActionOrigin_##Prefix##_##BackName, EFamily::PlayStation, EButton::Back); \
			Add(k_EInputActionOrigin_##Prefix##_LeftTrigger_Pull, EFamily::PlayStation, EButton::LT); \
			Add(k_EInputActionOrigin_##Prefix##_LeftTrigger_Click, EFamily::PlayStation, EButton::LT); \
			Add(k_EInputActionOrigin_##Prefix##_RightTrigger_Pull, EFamily::PlayStation, EButton::RT); \
			Add(k_EInputActionOrigin_##Prefix##_RightTrigger_Click, EFamily::PlayStation, EButton::RT);
			SIS_PS(PS4, Options, Share)
			SIS_PS(PS5, Option, Create)
#undef SIS_PS
			// Sticks and d-pad, the same names on every pad that has them.
#define SIS_STICKS(Prefix, Family) \
			Add(k_EInputActionOrigin_##Prefix##_LeftStick_Move, Family, EButton::LS); \
			Add(k_EInputActionOrigin_##Prefix##_LeftStick_DPadNorth, Family, EButton::LS); \
			Add(k_EInputActionOrigin_##Prefix##_LeftStick_DPadSouth, Family, EButton::LS); \
			Add(k_EInputActionOrigin_##Prefix##_LeftStick_DPadWest, Family, EButton::LS); \
			Add(k_EInputActionOrigin_##Prefix##_LeftStick_DPadEast, Family, EButton::LS); \
			Add(k_EInputActionOrigin_##Prefix##_RightStick_Move, Family, EButton::RS); \
			Add(k_EInputActionOrigin_##Prefix##_RightStick_DPadNorth, Family, EButton::RS); \
			Add(k_EInputActionOrigin_##Prefix##_RightStick_DPadSouth, Family, EButton::RS); \
			Add(k_EInputActionOrigin_##Prefix##_RightStick_DPadWest, Family, EButton::RS); \
			Add(k_EInputActionOrigin_##Prefix##_RightStick_DPadEast, Family, EButton::RS); \
			Add(k_EInputActionOrigin_##Prefix##_DPad_North, Family, EButton::DPadUp); \
			Add(k_EInputActionOrigin_##Prefix##_DPad_South, Family, EButton::DPadDown); \
			Add(k_EInputActionOrigin_##Prefix##_DPad_West, Family, EButton::DPadLeft); \
			Add(k_EInputActionOrigin_##Prefix##_DPad_East, Family, EButton::DPadRight); \
			Add(k_EInputActionOrigin_##Prefix##_DPad_Move, Family, EButton::DPad);
			SIS_STICKS(XBoxOne, EFamily::Xbox)
			SIS_STICKS(XBox360, EFamily::Xbox)
			SIS_STICKS(PS4, EFamily::PlayStation)
			SIS_STICKS(PS5, EFamily::PlayStation)
			SIS_STICKS(Switch, EFamily::Switch)
#undef SIS_STICKS
			for (EFamily Family : { EFamily::Xbox, EFamily::PlayStation })
			{
				const bool bXbox = Family == EFamily::Xbox;
				Add(bXbox ? k_EInputActionOrigin_XBoxOne_LeftStick_Click : k_EInputActionOrigin_PS5_LeftStick_Click, Family, EButton::L3);
				Add(bXbox ? k_EInputActionOrigin_XBoxOne_RightStick_Click : k_EInputActionOrigin_PS5_RightStick_Click, Family, EButton::R3);
				Add(bXbox ? k_EInputActionOrigin_XBox360_LeftStick_Click : k_EInputActionOrigin_PS4_LeftStick_Click, Family, EButton::L3);
				Add(bXbox ? k_EInputActionOrigin_XBox360_RightStick_Click : k_EInputActionOrigin_PS4_RightStick_Click, Family, EButton::R3);
			}

			// Steam Deck
			Add(k_EInputActionOrigin_SteamDeck_A, EFamily::SteamDeck, EButton::A);
			Add(k_EInputActionOrigin_SteamDeck_B, EFamily::SteamDeck, EButton::B);
			Add(k_EInputActionOrigin_SteamDeck_X, EFamily::SteamDeck, EButton::X);
			Add(k_EInputActionOrigin_SteamDeck_Y, EFamily::SteamDeck, EButton::Y);
			Add(k_EInputActionOrigin_SteamDeck_L1, EFamily::SteamDeck, EButton::LB);
			Add(k_EInputActionOrigin_SteamDeck_R1, EFamily::SteamDeck, EButton::RB);
			Add(k_EInputActionOrigin_SteamDeck_Menu, EFamily::SteamDeck, EButton::Start);
			Add(k_EInputActionOrigin_SteamDeck_View, EFamily::SteamDeck, EButton::Back);
			Add(k_EInputActionOrigin_SteamDeck_L2, EFamily::SteamDeck, EButton::LT);
			Add(k_EInputActionOrigin_SteamDeck_L2_SoftPull, EFamily::SteamDeck, EButton::LT);
			Add(k_EInputActionOrigin_SteamDeck_R2, EFamily::SteamDeck, EButton::RT);
			Add(k_EInputActionOrigin_SteamDeck_R2_SoftPull, EFamily::SteamDeck, EButton::RT);
			Add(k_EInputActionOrigin_SteamDeck_L3, EFamily::SteamDeck, EButton::L3);
			Add(k_EInputActionOrigin_SteamDeck_R3, EFamily::SteamDeck, EButton::R3);
			Add(k_EInputActionOrigin_SteamDeck_LeftStick_Move, EFamily::SteamDeck, EButton::LS);
			Add(k_EInputActionOrigin_SteamDeck_LeftStick_DPadNorth, EFamily::SteamDeck, EButton::LS);
			Add(k_EInputActionOrigin_SteamDeck_LeftStick_DPadSouth, EFamily::SteamDeck, EButton::LS);
			Add(k_EInputActionOrigin_SteamDeck_LeftStick_DPadWest, EFamily::SteamDeck, EButton::LS);
			Add(k_EInputActionOrigin_SteamDeck_LeftStick_DPadEast, EFamily::SteamDeck, EButton::LS);
			Add(k_EInputActionOrigin_SteamDeck_RightStick_Move, EFamily::SteamDeck, EButton::RS);
			Add(k_EInputActionOrigin_SteamDeck_RightStick_DPadNorth, EFamily::SteamDeck, EButton::RS);
			Add(k_EInputActionOrigin_SteamDeck_RightStick_DPadSouth, EFamily::SteamDeck, EButton::RS);
			Add(k_EInputActionOrigin_SteamDeck_RightStick_DPadWest, EFamily::SteamDeck, EButton::RS);
			Add(k_EInputActionOrigin_SteamDeck_RightStick_DPadEast, EFamily::SteamDeck, EButton::RS);
			Add(k_EInputActionOrigin_SteamDeck_DPad_North, EFamily::SteamDeck, EButton::DPadUp);
			Add(k_EInputActionOrigin_SteamDeck_DPad_South, EFamily::SteamDeck, EButton::DPadDown);
			Add(k_EInputActionOrigin_SteamDeck_DPad_West, EFamily::SteamDeck, EButton::DPadLeft);
			Add(k_EInputActionOrigin_SteamDeck_DPad_East, EFamily::SteamDeck, EButton::DPadRight);
			Add(k_EInputActionOrigin_SteamDeck_DPad_Move, EFamily::SteamDeck, EButton::DPad);

			// Steam Controller: one stick, the left pad as the d-pad, the right pad as the right stick.
			Add(k_EInputActionOrigin_SteamController_A, EFamily::SteamController, EButton::A);
			Add(k_EInputActionOrigin_SteamController_B, EFamily::SteamController, EButton::B);
			Add(k_EInputActionOrigin_SteamController_X, EFamily::SteamController, EButton::X);
			Add(k_EInputActionOrigin_SteamController_Y, EFamily::SteamController, EButton::Y);
			Add(k_EInputActionOrigin_SteamController_LeftBumper, EFamily::SteamController, EButton::LB);
			Add(k_EInputActionOrigin_SteamController_RightBumper, EFamily::SteamController, EButton::RB);
			Add(k_EInputActionOrigin_SteamController_Start, EFamily::SteamController, EButton::Start);
			Add(k_EInputActionOrigin_SteamController_Back, EFamily::SteamController, EButton::Back);
			Add(k_EInputActionOrigin_SteamController_LeftTrigger_Pull, EFamily::SteamController, EButton::LT);
			Add(k_EInputActionOrigin_SteamController_LeftTrigger_Click, EFamily::SteamController, EButton::LT);
			Add(k_EInputActionOrigin_SteamController_RightTrigger_Pull, EFamily::SteamController, EButton::RT);
			Add(k_EInputActionOrigin_SteamController_RightTrigger_Click, EFamily::SteamController, EButton::RT);
			Add(k_EInputActionOrigin_SteamController_LeftStick_Move, EFamily::SteamController, EButton::LS);
			Add(k_EInputActionOrigin_SteamController_LeftStick_Click, EFamily::SteamController, EButton::L3);
			Add(k_EInputActionOrigin_SteamController_LeftPad_DPadNorth, EFamily::SteamController, EButton::DPadUp);
			Add(k_EInputActionOrigin_SteamController_LeftPad_DPadSouth, EFamily::SteamController, EButton::DPadDown);
			Add(k_EInputActionOrigin_SteamController_LeftPad_DPadWest, EFamily::SteamController, EButton::DPadLeft);
			Add(k_EInputActionOrigin_SteamController_LeftPad_DPadEast, EFamily::SteamController, EButton::DPadRight);
			Add(k_EInputActionOrigin_SteamController_RightPad_Touch, EFamily::SteamController, EButton::RS);
			Add(k_EInputActionOrigin_SteamController_RightPad_Swipe, EFamily::SteamController, EButton::RS);
			Add(k_EInputActionOrigin_SteamController_RightPad_Click, EFamily::SteamController, EButton::R3);

			// Switch Pro / Joy-Con pair: origins name the physical button, so no face swap is needed.
			Add(k_EInputActionOrigin_Switch_A, EFamily::Switch, EButton::A);
			Add(k_EInputActionOrigin_Switch_B, EFamily::Switch, EButton::B);
			Add(k_EInputActionOrigin_Switch_X, EFamily::Switch, EButton::X);
			Add(k_EInputActionOrigin_Switch_Y, EFamily::Switch, EButton::Y);
			Add(k_EInputActionOrigin_Switch_LeftBumper, EFamily::Switch, EButton::LB);
			Add(k_EInputActionOrigin_Switch_RightBumper, EFamily::Switch, EButton::RB);
			Add(k_EInputActionOrigin_Switch_Plus, EFamily::Switch, EButton::Start);
			Add(k_EInputActionOrigin_Switch_Minus, EFamily::Switch, EButton::Back);
			Add(k_EInputActionOrigin_Switch_LeftTrigger_Pull, EFamily::Switch, EButton::LT);
			Add(k_EInputActionOrigin_Switch_LeftTrigger_Click, EFamily::Switch, EButton::LT);
			Add(k_EInputActionOrigin_Switch_RightTrigger_Pull, EFamily::Switch, EButton::RT);
			Add(k_EInputActionOrigin_Switch_RightTrigger_Click, EFamily::Switch, EButton::RT);
			Add(k_EInputActionOrigin_Switch_LeftStick_Click, EFamily::Switch, EButton::L3);
			Add(k_EInputActionOrigin_Switch_RightStick_Click, EFamily::Switch, EButton::R3);
			return Map;
		}();
		return Table;
	}

	/** The keys the game reads for a prompt button (several for the combined d-pad glyphs). */
	TArray<FKey> KeysForButton(EButton Button)
	{
		switch (Button)
		{
		case EButton::A: return { EKeys::Gamepad_FaceButton_Bottom };
		case EButton::B: return { EKeys::Gamepad_FaceButton_Right };
		case EButton::X: return { EKeys::Gamepad_FaceButton_Left };
		case EButton::Y: return { EKeys::Gamepad_FaceButton_Top };
		case EButton::LB: return { EKeys::Gamepad_LeftShoulder };
		case EButton::RB: return { EKeys::Gamepad_RightShoulder };
		case EButton::LT: return { EKeys::Gamepad_LeftTriggerAxis };
		case EButton::RT: return { EKeys::Gamepad_RightTriggerAxis };
		case EButton::Start: return { EKeys::Gamepad_Special_Right };
		case EButton::Back: return { EKeys::Gamepad_Special_Left };
		case EButton::DPadLR: return { EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right };
		case EButton::DPadUD: return { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down };
		case EButton::DPad: return { EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right };
		case EButton::DPadUp: return { EKeys::Gamepad_DPad_Up };
		case EButton::DPadDown: return { EKeys::Gamepad_DPad_Down };
		case EButton::DPadLeft: return { EKeys::Gamepad_DPad_Left };
		case EButton::DPadRight: return { EKeys::Gamepad_DPad_Right };
		case EButton::LS: return { EKeys::Gamepad_Left2D };
		case EButton::RS: return { EKeys::Gamepad_Right2D };
		case EButton::L3: return { EKeys::Gamepad_LeftThumbstick };
		case EButton::R3: return { EKeys::Gamepad_RightThumbstick };
		default: return {};
		}
	}

	/** The single d-pad direction each d-pad key stands for. */
	EButton DPadButtonForKey(const FKey& Key)
	{
		if (Key == EKeys::Gamepad_DPad_Up) { return EButton::DPadUp; }
		if (Key == EKeys::Gamepad_DPad_Down) { return EButton::DPadDown; }
		if (Key == EKeys::Gamepad_DPad_Left) { return EButton::DPadLeft; }
		return EButton::DPadRight;
	}

	FString GlyphMarkup(EFamily Family, EButton Button)
	{
		const USteamInputPromptSettings& Settings = USteamInputPromptSettings::Get();
		EFamily GlyphFamily = Family;
		const FSteamInputPromptGlyph* Glyph = Settings.FindGlyph(Family, Button, &GlyphFamily);
		return Glyph
			? FString::Printf(TEXT("<%s>%s</>"), *Settings.GetStyleRow(GlyphFamily, Button, *Glyph).ToString(), *Glyph->Text)
			: USteamInputPromptSettings::GetButtonToken(Button);
	}

	/**
	 * The markup for Button on an action pad: the glyph of whatever the player bound to the action that sends its
	 * key. False when Steam has no binding to report, so the caller falls back to the family's glyph.
	 */
	bool BoundMarkup(const USteamInputSubsystem& Steam, int32 ControllerId, EButton Button, FString& OutMarkup)
	{
		const TArray<FKey> Keys = KeysForButton(Button);
		TArray<FString> Parts;
		bool bSameDPad = Keys.Num() > 1;
		TOptional<EFamily> CommonFamily;
		for (const FKey& Key : Keys)
		{
			const int32 Origin = Steam.GetBoundOriginForKey(ControllerId, Key);
			if (!Origin)
			{
				return false;
			}
			FString Part;
			if (const TPair<EFamily, EButton>* Glyph = OriginGlyphs().Find(Origin))
			{
				Part = GlyphMarkup(Glyph->Key, Glyph->Value);
				bSameDPad &= Glyph->Value == DPadButtonForKey(Key) && (!CommonFamily || *CommonFamily == Glyph->Key);
				CommonFamily = Glyph->Key;
			}
			else
			{
				// No glyph in the fonts (a back grip, a trackpad, gyro): Steam's own name for it.
				Part = Steam.GetOriginDisplayName(Origin);
				bSameDPad = false;
			}
			Parts.AddUnique(Part);
		}
		// Still the d-pad directions it stands for: keep the combined glyph.
		OutMarkup = bSameDPad && CommonFamily ? GlyphMarkup(*CommonFamily, Button) : FString::Join(Parts, TEXT("/"));
		return !OutMarkup.IsEmpty();
	}

	FText ReplaceTokens(const FText& Template, TFunctionRef<FString(EButton)> MarkupFor)
	{
		// Plain token replacement rather than FText::Format: other {0}-style arguments must survive untouched.
		FString Result = Template.ToString();
		if (!Result.Contains(TEXT("{")))
		{
			return Template;
		}
		const UEnum* Buttons = StaticEnum<EButton>();
		for (int32 Index = 0; Index < Buttons->NumEnums() - 1; ++Index)
		{
			const EButton Button = static_cast<EButton>(Buttons->GetValueByIndex(Index));
			const FString Token = FString::Printf(TEXT("{%s}"), *USteamInputPromptSettings::GetButtonToken(Button));
			if (Result.Contains(Token, ESearchCase::CaseSensitive))
			{
				Result.ReplaceInline(*Token, *MarkupFor(Button), ESearchCase::CaseSensitive);
			}
		}
		return FText::FromString(MoveTemp(Result));
	}

	ESteamInputPromptButton SwapFace(ESteamInputPromptButton Button)
	{
		switch (Button)
		{
		case ESteamInputPromptButton::A: return ESteamInputPromptButton::B;
		case ESteamInputPromptButton::B: return ESteamInputPromptButton::A;
		case ESteamInputPromptButton::X: return ESteamInputPromptButton::Y;
		case ESteamInputPromptButton::Y: return ESteamInputPromptButton::X;
		default: return Button;
		}
	}
}

USteamInputPromptSubsystem* USteamInputPromptSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<USteamInputPromptSubsystem>() : nullptr;
}

void USteamInputPromptSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
	{
		SteamControllersHandle = Steam->OnControllersChangedNative.AddUObject(this, &USteamInputPromptSubsystem::HandleControllersChanged);
		SteamBindingsHandle = Steam->OnActionBindingsChangedNative.AddUObject(this, &USteamInputPromptSubsystem::HandleControllersChanged);
	}
	DeviceConnectionHandle = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(this, &USteamInputPromptSubsystem::HandleDeviceConnectionChange);
}

void USteamInputPromptSubsystem::Deinitialize()
{
	if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
	{
		Steam->OnControllersChangedNative.Remove(SteamControllersHandle);
		Steam->OnActionBindingsChangedNative.Remove(SteamBindingsHandle);
	}
	IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(DeviceConnectionHandle);
	if (DeferredBroadcastHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DeferredBroadcastHandle);
		DeferredBroadcastHandle.Reset();
	}
	Super::Deinitialize();
}

void USteamInputPromptSubsystem::HandleDeviceConnectionChange(EInputDeviceConnectionState NewState, FPlatformUserId UserId, FInputDeviceId DeviceId)
{
	HandleControllersChanged();
}

void USteamInputPromptSubsystem::HandleControllersChanged()
{
	// Steam and the platform report the same plug/unplug separately and Steam may assign the emulated gamepad index
	// a moment later, so broadcast once, shortly after.
	if (DeferredBroadcastHandle.IsValid())
	{
		return;
	}
	DeferredBroadcastHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		DeferredBroadcastHandle.Reset();
		LogFamilies();
		OnControllerFamiliesChangedNative.Broadcast();
		OnControllerFamiliesChanged.Broadcast();
		return false;
	}), 0.1f);
}

void USteamInputPromptSubsystem::LogFamilies() const
{
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		for (const ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
		{
			if (LocalPlayer)
			{
				UE_LOG(LogSteamInputPrompts, Log, TEXT("Local player %s (ControllerId %d): %s"), *LocalPlayer->GetName(), LocalPlayer->GetControllerId(),
					*UEnum::GetValueAsString(GetFamilyForLocalPlayer(LocalPlayer)));
			}
		}
	}
}

ESteamInputGlyphFamily USteamInputPromptSubsystem::GetFamilyForControllerId(int32 ControllerId) const
{
	const USteamInputSubsystem* Steam = USteamInputSubsystem::Get();
	return Steam ? ToFamily(Steam->GetControllerTypeForGamepadIndex(ControllerId)) : ESteamInputGlyphFamily::Xbox;
}

ESteamInputGlyphFamily USteamInputPromptSubsystem::GetFamilyForLocalPlayer(const ULocalPlayer* LocalPlayer) const
{
	return LocalPlayer ? GetFamilyForControllerId(LocalPlayer->GetControllerId()) : ESteamInputGlyphFamily::Xbox;
}

const ULocalPlayer* USteamInputPromptSubsystem::GetPromptPlayer(const APlayerController* Owner) const
{
	if (const ULocalPlayer* OwnerPlayer = Owner ? Owner->GetLocalPlayer() : nullptr)
	{
		return OwnerPlayer;
	}
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
}

ESteamInputGlyphFamily USteamInputPromptSubsystem::GetPromptFamily(const APlayerController* Owner) const
{
	return GetFamilyForLocalPlayer(GetPromptPlayer(Owner));
}

bool USteamInputPromptSubsystem::ShouldSwapFaceButtons(int32 ControllerId, ESteamInputGlyphFamily Family) const
{
	if (Family != ESteamInputGlyphFamily::Switch)
	{
		return false;
	}
	switch (USteamInputPromptSettings::Get().SwitchLayout)
	{
	case ESteamInputSwitchLayout::Labels: return false;
	case ESteamInputSwitchLayout::Positions: return true;
	default:
	{
		const USteamInputSubsystem* Steam = USteamInputSubsystem::Get();
		return Steam && !Steam->UsesNintendoButtonLabels(ControllerId);
	}
	}
}

FText USteamInputPromptSubsystem::FormatPrompt(const FText& Template, ESteamInputGlyphFamily Family, bool bSwapFaceButtons)
{
	return ReplaceTokens(Template, [Family, bSwapFaceButtons](EButton Button)
	{
		return GlyphMarkup(Family, bSwapFaceButtons ? SwapFace(Button) : Button);
	});
}

FText USteamInputPromptSubsystem::FormatPromptFor(const FText& Template, const APlayerController* Owner) const
{
	const ULocalPlayer* Player = GetPromptPlayer(Owner);
	const ESteamInputGlyphFamily Family = GetFamilyForLocalPlayer(Player);
	const int32 ControllerId = Player ? Player->GetControllerId() : INDEX_NONE;
	const USteamInputSubsystem* Steam = USteamInputSubsystem::Get();
	if (Steam && Steam->IsUsingActionInput(ControllerId))
	{
		// Read through Steam actions: show what the player actually bound (remaps included).
		return ReplaceTokens(Template, [Steam, ControllerId, Family](EButton Button)
		{
			FString Markup;
			return BoundMarkup(*Steam, ControllerId, Button, Markup) ? Markup : GlyphMarkup(Family, Button);
		});
	}
	return FormatPrompt(Template, Family, Player && ShouldSwapFaceButtons(ControllerId, Family));
}

UTexture2D* USteamInputPromptSubsystem::GetTextureForFamily(UTexture2D* XboxTexture, ESteamInputGlyphFamily Family)
{
	if (!XboxTexture || Family == ESteamInputGlyphFamily::Xbox)
	{
		return XboxTexture;
	}
	const FSteamInputImageVariants* Variants = USteamInputPromptSettings::Get().Images.Find(TSoftObjectPtr<UTexture2D>(XboxTexture));
	const TSoftObjectPtr<UTexture2D>* Variant = Variants ? Variants->Variants.Find(Family) : nullptr;
	UTexture2D* Loaded = Variant ? Variant->LoadSynchronous() : nullptr;
	return Loaded ? Loaded : XboxTexture;
}
