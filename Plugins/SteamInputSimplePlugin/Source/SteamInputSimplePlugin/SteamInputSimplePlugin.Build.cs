// Copyright Vaslabs LTD 2025 All Rights Reserved.

using UnrealBuildTool;

public class SteamInputSimplePlugin : ModuleRules
{
	public SteamInputSimplePlugin(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
		// MSVC rejects names that shadow members or globals (C4456/C4458/C4459); make every compiler do the same so
		// Linux builds catch it before Windows does.
		CppCompileWarningSettings.ShadowVariableWarningLevel = WarningLevel.Error;
		
		PublicIncludePaths.AddRange(
			new string[] {
				// ... add public include paths required here ...
				
			}
			);
				
		
		PrivateIncludePaths.AddRange(
			new string[] {
				// ... add other private include paths required here ...
			}
			);
			
		
		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"CoreUObject",
				"Engine",
				"Projects",
				"DeveloperSettings",
				"UMG",
				"Slate",
				"SlateCore",
				"ApplicationCore",
				"InputCore",
				"InputDevice",
				"EnhancedInput",
				"SteamShared"
				// ... add other public dependencies that you statically link with here ...
			}
		);
			
		
		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				// ... add private dependencies that you statically link with here ...	
			}
			);
		
		
		DynamicallyLoadedModuleNames.AddRange(
			new string[]
			{
				// ... add any modules that your module loads dynamically here ...
			}
			);

		// Ensure Steamworks SDK headers and libraries are available
		AddEngineThirdPartyPrivateStaticDependencies(Target, "Steamworks");
	}
}
