#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "KeeperHUD.generated.h"

/** A plain text HUD for the prototype. It will be replaced by a designed one. */
UCLASS()
class AKeeperHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void Line(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale);
	void Centered(const FString& Text, float Y, const FLinearColor& Color, float Scale);
};
