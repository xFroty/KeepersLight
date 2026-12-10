#include "World/KeeperLightSource.h"

#include "Engine/World.h"
#include "Rules/KeeperCreatureRules.h"

void UKeeperLightSource::OnRegister()
{
	Super::OnRegister();
	if (UKeeperLightSubsystem* Lights = UWorld::GetSubsystem<UKeeperLightSubsystem>(GetWorld()))
	{
		Lights->Add(this);
	}
}

void UKeeperLightSource::OnUnregister()
{
	if (UKeeperLightSubsystem* Lights = UWorld::GetSubsystem<UKeeperLightSubsystem>(GetWorld()))
	{
		Lights->Remove(this);
	}
	Super::OnUnregister();
}

bool UKeeperLightSource::Covers(const FVector& Point) const
{
	return bLit && KeeperCreatureRules::IsInLight(Point, GetComponentLocation(), GetForwardVector(), Radius, HalfAngle);
}

bool UKeeperLightSubsystem::IsLitBy(const FVector& Point, const UClass* OwnerClass) const
{
	for (const UKeeperLightSource* Source : Sources)
	{
		if (Source && Source->GetOwner() && Source->GetOwner()->IsA(OwnerClass) && Source->Covers(Point))
		{
			return true;
		}
	}
	return false;
}

const UKeeperLightSource* UKeeperLightSubsystem::FindCovering(const FVector& Point, const AActor* Without) const
{
	for (const UKeeperLightSource* Source : Sources)
	{
		if (Source && (!Without || Source->GetOwner() != Without) && Source->Covers(Point))
		{
			return Source;
		}
	}
	return nullptr;
}
