// Copyright Vaslabs LTD 2025 All Rights Reserved.

#include "SteamInputSimplePlugin.h"
#include "SteamInputSimpleInternal.h"
#include "SteamInputSubsystem.h"
#include "IInputDevice.h"
#include "Features/IModularFeatures.h"

DEFINE_LOG_CATEGORY(LogSteamInputSimplePlugin);

namespace SteamInputSimple
{
	/**
	 * Polled by the platform application every frame, alongside XInput/SDL: hands the message handler to the Steam
	 * Input subsystem, which reads the action pads and sends their keys. Pads that are emulated gamepads never pass
	 * through here.
	 */
	class FActionInputDevice : public IInputDevice
	{
	public:
		explicit FActionInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler)
			: MessageHandler(InMessageHandler)
		{
		}

		virtual void Tick(float DeltaTime) override {}

		virtual void SendControllerEvents() override
		{
			if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
			{
				Steam->SendActionInput(*MessageHandler);
			}
		}

		virtual void SetMessageHandler(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler) override
		{
			MessageHandler = InMessageHandler;
		}

		virtual bool Exec(UWorld* InWorld, const TCHAR* Cmd, FOutputDevice& Ar) override { return false; }

		virtual void SetChannelValue(int32 ControllerId, FForceFeedbackChannelType ChannelType, float Value) override
		{
			FForceFeedbackValues& Values = FeedbackValues.FindOrAdd(ControllerId);
			switch (ChannelType)
			{
			case FForceFeedbackChannelType::LEFT_LARGE: Values.LeftLarge = Value; break;
			case FForceFeedbackChannelType::LEFT_SMALL: Values.LeftSmall = Value; break;
			case FForceFeedbackChannelType::RIGHT_LARGE: Values.RightLarge = Value; break;
			case FForceFeedbackChannelType::RIGHT_SMALL: Values.RightSmall = Value; break;
			}
			SetChannelValues(ControllerId, Values);
		}

		virtual void SetChannelValues(int32 ControllerId, const FForceFeedbackValues& Values) override
		{
			FeedbackValues.Add(ControllerId, Values);
			if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
			{
				Steam->SetActionPadForceFeedback(ControllerId, Values);
			}
		}

		virtual bool IsGamepadAttached() const override
		{
			const USteamInputSubsystem* Steam = USteamInputSubsystem::Get();
			return Steam && Steam->HasActionPads();
		}

	private:
		TSharedRef<FGenericApplicationMessageHandler> MessageHandler;
		TMap<int32, FForceFeedbackValues> FeedbackValues;
	};
}

void FSteamInputSimplePluginModule::StartupModule()
{
	// Registers the input device module (the platform application creates the device, even when it loads late).
	IInputDeviceModule::StartupModule();
}

void FSteamInputSimplePluginModule::ShutdownModule()
{
	IModularFeatures::Get().UnregisterModularFeature(GetModularFeatureName(), this);
}

TSharedPtr<IInputDevice> FSteamInputSimplePluginModule::CreateInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler)
{
	return MakeShared<SteamInputSimple::FActionInputDevice>(InMessageHandler);
}

IMPLEMENT_MODULE(FSteamInputSimplePluginModule, SteamInputSimplePlugin)
