#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;

/** Short names for the imported art. Everything here is meant to be called from constructors. */
namespace KeeperArt
{
	/** One of the meshes made by the Blender scripts. */
	UStaticMesh* Mesh(const TCHAR* Name);

	/** A Poly Haven scan. Part is only needed when the scan is made of several meshes. */
	UStaticMesh* Scan(const TCHAR* Asset, const TCHAR* Part = nullptr);

	/** A mesh component on the owner's root. Offset is in centimetres. */
	UStaticMeshComponent* Add(AActor* Owner, FName Name, UStaticMesh* Mesh,
		const FVector& Offset = FVector::ZeroVector, USceneComponent* Parent = nullptr);

	/** Same, for pieces that are only seen: no collision and no shadow. */
	UStaticMeshComponent* AddEffect(AActor* Owner, FName Name, UStaticMesh* Mesh,
		const FVector& Offset = FVector::ZeroVector, USceneComponent* Parent = nullptr);
}
