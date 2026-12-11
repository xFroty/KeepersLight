#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AKeeperCharacter;
class AKeeperHUD;
class AKeeperLampWheel;
class AKeeperVessel;

/** What the vessels and the great lamp add to the screen: the call, the choice and the heat. */
class SKeeperLampHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKeeperLampHud) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, AKeeperHUD* InOwner);

private:
	bool IsPlaying() const;
	const AKeeperCharacter* Player() const;
	/** The wheel of the great lamp, only while it is held. */
	const AKeeperLampWheel* Held() const;
	const AKeeperLampWheel* Wheel() const;
	/** The vessel waiting for an answer, and the one the held lamp is on. */
	const AKeeperVessel* Calling() const;
	const AKeeperVessel* Lit() const;
	/** Something has got close to the body at the tower door. */
	bool IsThreatened() const;
	/** Degrees the lamp must swing to face a calling vessel, 0 when it is as good as in view. */
	float Swing() const;

	TSharedRef<SWidget> MakeCall();
	TSharedRef<SWidget> MakeChoice();
	/** Someone is at the keeper's back. */
	TSharedRef<SWidget> MakeWarning();
	TSharedRef<SWidget> MakeLamp();

	TWeakObjectPtr<AKeeperHUD> Owner;
};
