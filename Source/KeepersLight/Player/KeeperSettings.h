#pragma once

#include "CoreMinimal.h"
#include "Rules/KeeperNight.h"

/** The player's own preferences, kept in GameUserSettings.ini. Video quality lives in UGameUserSettings. */
struct FKeeperSettings
{
	float Sensitivity = 1.f;
	float Volume = 0.8f;
	bool bInvertY = false;
	float FieldOfView = 90.f;
	/** Exposure added to the picture, in stops. */
	float Brightness = 0.f;
	/** Which of KeeperNightRules::Difficulty is being played. */
	int32 Difficulty = KeeperNightRules::NormalDifficulty;

	static FKeeperSettings& Get();

	void Save() const;
	/** The first time the game runs, picks graphics quality that suits the machine. */
	void FitQualityOnce() const;
	/** Sends the volume to the sound device of this world. */
	void ApplyVolume(const UWorld* World) const;
};
