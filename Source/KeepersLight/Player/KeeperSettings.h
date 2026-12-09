#pragma once

#include "CoreMinimal.h"

/** The player's own preferences, kept in GameUserSettings.ini. Video quality lives in UGameUserSettings. */
struct FKeeperSettings
{
	float Sensitivity = 1.f;
	float Volume = 0.8f;
	bool bInvertY = false;
	float FieldOfView = 90.f;
	/** Exposure added to the picture, in stops. */
	float Brightness = 0.f;

	static FKeeperSettings& Get();

	void Save() const;
	/** The first time the game runs, picks graphics quality that suits the machine. */
	void FitQualityOnce() const;
	/** Sends the volume to the sound device of this world. */
	void ApplyVolume(const UWorld* World) const;
};
