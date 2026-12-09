#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "KeeperInteractable.generated.h"

class AKeeperCharacter;

UINTERFACE()
class UKeeperInteractable : public UInterface
{
	GENERATED_BODY()
};

/** Something the player can look at and use with the interact key. */
class IKeeperInteractable
{
	GENERATED_BODY()

public:
	/** Text shown while the player looks at it. Empty hides it. */
	virtual FString GetPrompt(const AKeeperCharacter& Player) const = 0;

	virtual void Interact(AKeeperCharacter& Player) = 0;
};
