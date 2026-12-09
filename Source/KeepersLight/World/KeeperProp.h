#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;

/** Placeholder looks built from the engine's basic shapes, until real models arrive. */
namespace KeeperProp
{
	enum class EShape : uint8
	{
		Cube,
		Cylinder,
		Sphere,
		Cone
	};

	/** Call from a constructor. Offset and size are in centimetres. */
	UStaticMeshComponent* Add(AActor* Owner, FName Name, EShape Shape, const FVector& Offset, const FVector& Size);

	/** Call at runtime, after the component is registered. */
	void Tint(UStaticMeshComponent* Mesh, const FLinearColor& Color);
}
