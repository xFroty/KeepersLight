#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperScatter.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;

/** Many copies of one small mesh, such as tufts of grass. Filled by the level script. */
UCLASS()
class AKeeperScatter : public AActor
{
	GENERATED_BODY()

public:
	AKeeperScatter();

	/** Replaces the copies. Transforms are in world space; nothing here blocks the way. */
	UFUNCTION(BlueprintCallable, Category = "Keeper")
	void Fill(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, float CullDistance, bool bCastShadow);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Instances;
};
