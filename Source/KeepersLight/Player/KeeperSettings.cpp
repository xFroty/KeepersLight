#include "Player/KeeperSettings.h"

#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* Section = TEXT("KeepersLight");
}

FKeeperSettings& FKeeperSettings::Get()
{
	static FKeeperSettings Settings;
	static bool bLoaded = false;
	if (!bLoaded && GConfig)
	{
		bLoaded = true;
		GConfig->GetFloat(Section, TEXT("Sensitivity"), Settings.Sensitivity, GGameUserSettingsIni);
		GConfig->GetFloat(Section, TEXT("Volume"), Settings.Volume, GGameUserSettingsIni);
		GConfig->GetBool(Section, TEXT("InvertY"), Settings.bInvertY, GGameUserSettingsIni);
		GConfig->GetFloat(Section, TEXT("FieldOfView"), Settings.FieldOfView, GGameUserSettingsIni);
		GConfig->GetFloat(Section, TEXT("Brightness"), Settings.Brightness, GGameUserSettingsIni);
		GConfig->GetInt(Section, TEXT("Difficulty"), Settings.Difficulty, GGameUserSettingsIni);
		// -KeeperDifficulty=2 lets a test run choose without touching the saved choice.
		FParse::Value(FCommandLine::Get(), TEXT("KeeperDifficulty="), Settings.Difficulty);
	}
	return Settings;
}

void FKeeperSettings::Save() const
{
	GConfig->SetFloat(Section, TEXT("Sensitivity"), Sensitivity, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Volume"), Volume, GGameUserSettingsIni);
	GConfig->SetBool(Section, TEXT("InvertY"), bInvertY, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("FieldOfView"), FieldOfView, GGameUserSettingsIni);
	GConfig->SetFloat(Section, TEXT("Brightness"), Brightness, GGameUserSettingsIni);
	GConfig->SetInt(Section, TEXT("Difficulty"), Difficulty, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FKeeperSettings::FitQualityOnce() const
{
	bool bFitted = false;
	GConfig->GetBool(Section, TEXT("QualityFitted"), bFitted, GGameUserSettingsIni);
	// Test runs keep whatever the developer has chosen.
	if (bFitted || FApp::IsUnattended() || !GEngine || GIsEditor)
	{
		return;
	}
	UGameUserSettings* Video = GEngine->GetGameUserSettings();
	Video->RunHardwareBenchmark();
	// No tearing, and the card is not run flat out drawing frames nobody sees.
	Video->SetVSyncEnabled(true);
	Video->ApplyHardwareBenchmarkResults();
	Video->ApplyNonResolutionSettings();
	Video->SaveSettings();
	GConfig->SetBool(Section, TEXT("QualityFitted"), true, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FKeeperSettings::ApplyVolume(const UWorld* World) const
{
	if (World)
	{
		if (FAudioDeviceHandle Device = World->GetAudioDevice())
		{
			Device->SetTransientPrimaryVolume(Volume);
		}
	}
}
