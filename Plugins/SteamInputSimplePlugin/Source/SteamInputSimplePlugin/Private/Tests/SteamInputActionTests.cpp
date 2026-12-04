// Copyright Vaslabs LTD 2026 All Rights Reserved.

#include "SteamInputActionRouter.h"
#include "SteamInputActionSettings.h"
#include "Misc/AutomationTest.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SteamInputActionTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;
	using SteamInputSimple::FVirtualPad;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteamInputActionTargetsTest, "SteamInputSimplePlugin.Actions.PadTargets", SteamInputActionTests::Flags)

bool FSteamInputActionTargetsTest::RunTest(const FString& Parameters)
{
	using namespace SteamInputActionTests;
	using SteamInputSimple::FindPadTarget;

	TestEqual(TEXT("A"), FindPadTarget(EKeys::Gamepad_FaceButton_Bottom).Button, static_cast<int32>(FVirtualPad::A));
	TestEqual(TEXT("Start"), FindPadTarget(EKeys::Gamepad_Special_Right).Button, static_cast<int32>(FVirtualPad::Start));
	TestEqual(TEXT("R3"), FindPadTarget(EKeys::Gamepad_RightThumbstick).Button, static_cast<int32>(FVirtualPad::R3));
	TestEqual(TEXT("D-pad left"), FindPadTarget(EKeys::Gamepad_DPad_Left).Button, static_cast<int32>(FVirtualPad::DPadLeft));
	TestEqual(TEXT("LT threshold button"), FindPadTarget(EKeys::Gamepad_LeftTrigger).Button, static_cast<int32>(FVirtualPad::LTThreshold));
	TestEqual(TEXT("RT axis"), FindPadTarget(EKeys::Gamepad_RightTriggerAxis).Axis, static_cast<int32>(FVirtualPad::RT));
	TestFalse(TEXT("RT axis is no stick"), FindPadTarget(EKeys::Gamepad_RightTriggerAxis).bStick);
	TestEqual(TEXT("Left stick"), FindPadTarget(EKeys::Gamepad_Left2D).Axis, static_cast<int32>(FVirtualPad::LX));
	TestTrue(TEXT("Left stick is a stick"), FindPadTarget(EKeys::Gamepad_Left2D).bStick);
	TestEqual(TEXT("Right stick"), FindPadTarget(EKeys::Gamepad_Right2D).Axis, static_cast<int32>(FVirtualPad::RX));
	TestFalse(TEXT("Keyboard keys have no target"), FindPadTarget(EKeys::SpaceBar).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteamInputActionThresholdsTest, "SteamInputSimplePlugin.Actions.Thresholds", SteamInputActionTests::Flags)

bool FSteamInputActionThresholdsTest::RunTest(const FString& Parameters)
{
	using namespace SteamInputActionTests;

	FVirtualPad Pad;
	Pad.Axes[FVirtualPad::LX] = 0.2f;   // inside XInput's left dead zone (0.24)
	Pad.Axes[FVirtualPad::LY] = -0.9f;
	Pad.Axes[FVirtualPad::RX] = 0.3f;   // outside the right dead zone (0.265)
	Pad.Axes[FVirtualPad::LT] = 0.1f;   // under the trigger threshold (30/255)
	Pad.Axes[FVirtualPad::RT] = 0.5f;
	SteamInputSimple::UpdateDerivedButtons(Pad);
	TestFalse(TEXT("Small left X: no stick-right button"), Pad.Buttons[FVirtualPad::LSRight]);
	TestTrue(TEXT("Left Y down"), Pad.Buttons[FVirtualPad::LSDown]);
	TestFalse(TEXT("Left Y not up"), Pad.Buttons[FVirtualPad::LSUp]);
	TestTrue(TEXT("Right X right"), Pad.Buttons[FVirtualPad::RSRight]);
	TestFalse(TEXT("Light LT"), Pad.Buttons[FVirtualPad::LTThreshold]);
	TestTrue(TEXT("Half RT"), Pad.Buttons[FVirtualPad::RTThreshold]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteamInputActionSettingsTest, "SteamInputSimplePlugin.Actions.SettingsKeys", SteamInputActionTests::Flags)

bool FSteamInputActionSettingsTest::RunTest(const FString& Parameters)
{
	// The project's Steam Input Actions settings: every action must send a key the virtual pad has, of its type.
	const USteamInputActionSettings& Settings = USteamInputActionSettings::Get();
	for (const FSteamInputActionSetKeys& Set : Settings.ActionSets)
	{
		AddInfo(FString::Printf(TEXT("Set %s: %d actions, %d mapping contexts"), *Set.Name.ToString(), Set.Actions.Num(), Set.MappingContexts.Num()));
		TestFalse(*FString::Printf(TEXT("Set %s has a name"), *Set.Name.ToString()), Set.Name.IsNone());
		TSet<FName> Names;
		for (const FSteamInputActionKey& Action : Set.Actions)
		{
			const FString What = FString::Printf(TEXT("%s.%s (%s)"), *Set.Name.ToString(), *Action.Action.ToString(), *Action.Key.ToString());
			bool bDuplicate = false;
			Names.Add(Action.Action, &bDuplicate);
			TestFalse(*(What + TEXT(" is listed once")), bDuplicate);
			const SteamInputSimple::FPadTarget Target = SteamInputSimple::FindPadTarget(Action.Key);
			TestTrue(*(What + TEXT(" sends a gamepad key")), Target.IsValid());
			switch (Action.Type)
			{
			case ESteamInputActionType::Stick: TestTrue(*(What + TEXT(" is a stick")), Target.bStick); break;
			case ESteamInputActionType::Trigger: TestTrue(*(What + TEXT(" is a trigger")), Target.Axis != INDEX_NONE && !Target.bStick); break;
			default: TestFalse(*(What + TEXT(" is no stick")), Target.bStick); break;
			}
		}
	}
	for (const FName SetName : { Settings.FocusedWidgetActionSet, Settings.DefaultActionSet })
	{
		TestTrue(*FString::Printf(TEXT("%s is a listed set"), *SetName.ToString()), SetName.IsNone() || Settings.FindSet(SetName) != nullptr);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteamInputActionOverrideOwnerTest, "SteamInputSimplePlugin.Actions.OverrideOwners", SteamInputActionTests::Flags)

bool FSteamInputActionOverrideOwnerTest::RunTest(const FString& Parameters)
{
	TestFalse(TEXT("No owner: no override"), FSteamInputActionRouter::IsOverrideInEffect(nullptr));
	TestTrue(TEXT("An owner that isn't a widget counts while alive"), FSteamInputActionRouter::IsOverrideInEffect(GetTransientPackage()));

	UTextBlock* Screen = NewObject<UTextBlock>(GetTransientPackage());
	TestFalse(TEXT("A widget never built isn't on screen"), FSteamInputActionRouter::IsOverrideInEffect(Screen));
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped the on-screen cases."));
		return true;
	}

	TSharedPtr<SBox> Parent;
	const TSharedRef<SWindow> Window = SNew(SWindow)[SAssignNew(Parent, SBox)[Screen->TakeWidget()]];
	TestTrue(TEXT("Visible up to its window: on screen"), FSteamInputActionRouter::IsOverrideInEffect(Screen));

	Screen->SetVisibility(ESlateVisibility::Collapsed);
	TestFalse(TEXT("Collapsed: not on screen"), FSteamInputActionRouter::IsOverrideInEffect(Screen));
	Screen->SetVisibility(ESlateVisibility::Hidden);
	TestFalse(TEXT("Hidden: not on screen"), FSteamInputActionRouter::IsOverrideInEffect(Screen));
	Screen->SetVisibility(ESlateVisibility::HitTestInvisible);
	TestTrue(TEXT("Hit-test invisible still shows"), FSteamInputActionRouter::IsOverrideInEffect(Screen));

	Parent->SetVisibility(EVisibility::Collapsed);
	TestFalse(TEXT("A collapsed parent hides it"), FSteamInputActionRouter::IsOverrideInEffect(Screen));
	Parent->SetVisibility(EVisibility::Visible);

	Parent->SetContent(SNullWidget::NullWidget);
	TestFalse(TEXT("Taken out of its window: not on screen"), FSteamInputActionRouter::IsOverrideInEffect(Screen));
	return true;
}

#endif
