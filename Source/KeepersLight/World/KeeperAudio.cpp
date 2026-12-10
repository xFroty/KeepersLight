#include "World/KeeperAudio.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	/** Quiet enough to count as off; a loop below this is stopped so it costs nothing. */
	constexpr float Silent = 0.01f;

	USoundAttenuation* Falloff(float Reach)
	{
		static TMap<int32, TWeakObjectPtr<USoundAttenuation>> Made;
		TWeakObjectPtr<USoundAttenuation>& Entry = Made.FindOrAdd(FMath::RoundToInt(Reach));
		if (!Entry.IsValid())
		{
			USoundAttenuation* Attenuation = NewObject<USoundAttenuation>();
			Attenuation->Attenuation.bAttenuate = true;
			Attenuation->Attenuation.bSpatialize = true;
			Attenuation->Attenuation.AttenuationShapeExtents = FVector(Reach * 0.08f);
			Attenuation->Attenuation.FalloffDistance = Reach;
			Attenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
			Attenuation->AddToRoot();
			Entry = Attenuation;
		}
		return Entry.Get();
	}
}

USoundBase* KeeperAudio::Find(const TCHAR* Name)
{
	return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/KeepersLight/Audio/%s.%s"), Name, Name),
		nullptr, LOAD_NoWarn | LOAD_Quiet);
}

TArray<USoundBase*> KeeperAudio::LoadAll()
{
	TArray<USoundBase*> Sounds;
	for (const TCHAR* Name : { TEXT("amb_night"), TEXT("amb_rain"), TEXT("amb_sea"), TEXT("amb_wind"), TEXT("click"),
		TEXT("creature_attack"), TEXT("creature_flee"), TEXT("creature_idle_1"), TEXT("creature_idle_2"),
		TEXT("creature_idle_3"), TEXT("dawn"), TEXT("fire_loop"), TEXT("foghorn"), TEXT("gen_loop"), TEXT("heartbeat_loop"),
		TEXT("hurt"), TEXT("ignite"), TEXT("pour"), TEXT("repair"), TEXT("step_1"), TEXT("step_2"), TEXT("step_3"),
		TEXT("step_4"), TEXT("step_5"), TEXT("take"), TEXT("thunder_1"), TEXT("thunder_2"), TEXT("thunder_3"),
		TEXT("burn_loop"), TEXT("craft"), TEXT("creature_die"), TEXT("dry_fire"), TEXT("explosion"), TEXT("flare_loop"),
		TEXT("flare_shot"), TEXT("roar"), TEXT("screech"), TEXT("stomp"), TEXT("upgrade"), TEXT("wave_call") })
	{
		Sounds.Add(Find(Name));
	}
	return Sounds;
}

void KeeperAudio::Play(const UObject* Context, const TCHAR* Name, float Volume, float Pitch)
{
	if (USoundBase* Sound = Find(Name))
	{
		UGameplayStatics::PlaySound2D(Context, Sound, Volume, Pitch);
	}
}

void KeeperAudio::PlayAt(const UObject* Context, const TCHAR* Name, const FVector& Location,
	float Volume, float Pitch, float Reach)
{
	if (USoundBase* Sound = Find(Name))
	{
		UGameplayStatics::PlaySoundAtLocation(Context, Sound, Location, Volume, Pitch, 0.f, Falloff(Reach));
	}
}

UAudioComponent* KeeperAudio::Loop(USceneComponent* Parent, const TCHAR* Name, float Reach)
{
	USoundBase* Sound = Find(Name);
	if (!Sound || !Parent || !Parent->GetOwner())
	{
		return nullptr;
	}
	UAudioComponent* Component = NewObject<UAudioComponent>(Parent->GetOwner());
	Component->SetupAttachment(Parent);
	Component->SetSound(Sound);
	Component->bAutoActivate = false;
	Component->bAutoDestroy = false;
	Component->SetVolumeMultiplier(Silent);
	if (Reach > 0.f)
	{
		Component->AttenuationSettings = Falloff(Reach);
	}
	else
	{
		Component->bAllowSpatialization = false;
	}
	Component->RegisterComponent();
	return Component;
}

void KeeperAudio::Drive(UAudioComponent* Loop, float Volume, float DeltaSeconds, float Speed)
{
	if (!Loop)
	{
		return;
	}
	const float Current = Loop->IsPlaying() ? Loop->VolumeMultiplier : 0.f;
	const float Next = FMath::FInterpTo(Current, Volume, DeltaSeconds, Speed);
	if (Next <= Silent && Volume <= Silent)
	{
		Loop->Stop();
		return;
	}
	Loop->SetVolumeMultiplier(FMath::Max(Next, Silent));
	if (!Loop->IsPlaying())
	{
		Loop->Play();
	}
}
