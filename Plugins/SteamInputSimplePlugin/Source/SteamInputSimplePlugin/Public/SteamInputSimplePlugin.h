// Copyright Vaslabs LTD 2025 All Rights Reserved.

#pragma once

#include "IInputDeviceModule.h"

/** Also an input device module: its device sends the game the keys of pads read through Steam In-Game Actions. */
class FSteamInputSimplePluginModule : public IInputDeviceModule
{
public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	virtual TSharedPtr<class IInputDevice> CreateInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& InMessageHandler) override;
};
