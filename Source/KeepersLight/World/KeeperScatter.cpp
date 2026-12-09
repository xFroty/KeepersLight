#include "World/KeeperScatter.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AKeeperScatter::AKeeperScatter()
{
	Instances = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Instances"));
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetMobility(EComponentMobility::Static);
	RootComponent = Instances;
}

void AKeeperScatter::Fill(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, float CullDistance, bool bCastShadow)
{
	Modify();
	Instances->Modify();
	Instances->ClearInstances();
	Instances->SetStaticMesh(Mesh);
	Instances->SetCastShadow(bCastShadow);
	Instances->SetCullDistances(FMath::RoundToInt(CullDistance * 0.75f), FMath::RoundToInt(CullDistance));
	// Wind in the grass is only worth drawing nearby, and never worth redrawing shadows for.
	Instances->SetWorldPositionOffsetDisableDistance(2500);
	Instances->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
	Instances->AddInstances(Transforms, false, true);
}
