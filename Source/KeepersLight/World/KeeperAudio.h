#pragma once

#include "CoreMinimal.h"

class UAudioComponent;
class USceneComponent;
class USoundBase;

/** The sounds in Content/KeepersLight/Audio, named after the files that Tools/make_sounds.py writes. */
namespace KeeperAudio
{
	USoundBase* Find(const TCHAR* Name);

	/** Loads every sound now, so none of them stalls a frame the first time it plays. */
	TArray<USoundBase*> LoadAll();

	/** A sound in the keeper's own ears: interface, voice, weather. */
	void Play(const UObject* Context, const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);

	/** A sound out in the world that fades with distance. */
	void PlayAt(const UObject* Context, const TCHAR* Name, const FVector& Location,
		float Volume = 1.f, float Pitch = 1.f, float Reach = 2500.f);

	/**
	 * A looping sound that starts silent; set its volume to hear it.
	 * With a reach it sits at Parent in the world, without one it surrounds the keeper.
	 */
	UAudioComponent* Loop(USceneComponent* Parent, const TCHAR* Name, float Reach = 0.f);

	/** Fades a loop made by Loop towards a volume; call it every frame. */
	void Drive(UAudioComponent* Loop, float Volume, float DeltaSeconds, float Speed = 3.f);
}
