#include "UI/SKeeperLampHud.h"

#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "UI/KeeperStyle.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperLampWheel.h"
#include "World/KeeperVessel.h"
#include "World/KeeperVesselWatch.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float LampBarWidth = 260.f;

	TSharedRef<STextBlock> Words(const FSlateFontInfo& Font, const FLinearColor& Color, TFunction<FString()> Content)
	{
		return SNew(STextBlock)
			.Font(Font)
			.ColorAndOpacity(Color)
			.Justification(ETextJustify::Center)
			.ShadowOffset(FVector2D(1.5f, 1.5f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			.Text_Lambda([Content] { return FText::FromString(Content()); });
	}

	TSharedRef<SWidget> Gauge(TFunction<float()> Value, TFunction<FLinearColor()> Color)
	{
		return SNew(SBox).WidthOverride(LampBarWidth).HeightOverride(7.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[ SNew(SImage).Image(KeeperStyle::White()).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f)) ]
				+ SOverlay::Slot().HAlign(HAlign_Left)
				[
					SNew(SBox)
					.WidthOverride_Lambda([Value] { return FOptionalSize(LampBarWidth * FMath::Clamp(Value(), 0.f, 1.f)); })
					[
						SNew(SImage).Image(KeeperStyle::White())
						.ColorAndOpacity_Lambda([Color] { return FSlateColor(Color()); })
					]
				]
			];
	}
}

void SKeeperLampHud::Construct(const FArguments& Args, AKeeperHUD* InOwner)
{
	Owner = InOwner;
	SetVisibility(EVisibility::HitTestInvisible);

	ChildSlot
	[
		SNew(SOverlay)
		.Visibility_Lambda([this] { return IsPlaying() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(44.f, 34.f)
		[ MakeCall() ]
		// A centred slot moves by the whole of its padding.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 120.f, 0.f, 0.f)
		[ MakeChoice() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 0.f, 0.f, 170.f)
		[ MakeWarning() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 282.f)
		[ MakeLamp() ]
	];
}

bool SKeeperLampHud::IsPlaying() const
{
	const AKeeperGameState* Game = Owner.IsValid() ? Owner->GetWorld()->GetGameState<AKeeperGameState>() : nullptr;
	return Game && Game->IsPlaying() && !Owner->IsMenuOpen();
}

const AKeeperCharacter* SKeeperLampHud::Player() const
{
	return Owner.IsValid() ? Cast<AKeeperCharacter>(Owner->GetOwningPawn()) : nullptr;
}

const AKeeperLampWheel* SKeeperLampHud::Wheel() const
{
	if (Owner.IsValid())
	{
		for (TActorIterator<AKeeperLampWheel> It(Owner->GetWorld()); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

const AKeeperLampWheel* SKeeperLampHud::Held() const
{
	const AKeeperLampWheel* Lamp = Wheel();
	return Lamp && Lamp->IsHeld() ? Lamp : nullptr;
}

const AKeeperVessel* SKeeperLampHud::Calling() const
{
	const AKeeperVessel* Soonest = nullptr;
	if (Owner.IsValid())
	{
		for (TActorIterator<AKeeperVessel> It(Owner->GetWorld()); It; ++It)
		{
			if (It->IsWaiting() && (!Soonest || It->GetTimeLeft() < Soonest->GetTimeLeft()))
			{
				Soonest = *It;
			}
		}
	}
	return Soonest;
}

const AKeeperVessel* SKeeperLampHud::Lit() const
{
	const AKeeperLampWheel* Lamp = Held();
	if (Lamp)
	{
		for (TActorIterator<AKeeperVessel> It(Owner->GetWorld()); It; ++It)
		{
			if (It->IsWaiting() && Lamp->Shines(It->GetMiddle(), AKeeperVessel::Girth))
			{
				return *It;
			}
		}
	}
	return nullptr;
}

bool SKeeperLampHud::IsThreatened() const
{
	const AKeeperCharacter* Keeper = Player();
	const AKeeperGameMode* Mode = Owner.IsValid() ? Owner->GetWorld()->GetAuthGameMode<AKeeperGameMode>() : nullptr;
	if (!Held() || !Keeper || !Mode)
	{
		return false;
	}
	for (const AKeeperCreature* Creature : Mode->GetCreatures())
	{
		if (IsValid(Creature)
			&& FVector::Dist2D(Creature->GetActorLocation(), Keeper->GetActorLocation()) < (Creature->IsCharging() ? 1100.f : 650.f))
		{
			return true;
		}
	}
	return false;
}

float SKeeperLampHud::Swing() const
{
	const AKeeperLampWheel* Lamp = Held();
	const AKeeperVessel* Vessel = Calling();
	if (!Lamp || !Vessel)
	{
		return 0.f;
	}
	// The gallery eye goes round the tower with the lamp, so the line from the middle is near enough.
	const float Off = FRotator::NormalizeAxis(Vessel->GetMiddle().Rotation().Yaw - Lamp->GetAim().Yaw);
	return FMath::Abs(Off) > 24.f ? Off : 0.f;
}

TSharedRef<SWidget> SKeeperLampHud::MakeCall()
{
	using namespace KeeperStyle;
	const auto Teaching = [this]
	{
		if (!Owner.IsValid())
		{
			return false;
		}
		for (TActorIterator<AKeeperVesselWatch> It(Owner->GetWorld()); It; ++It)
		{
			return It->IsTeaching();
		}
		return false;
	};
	return SNew(SBorder)
		.BorderImage(White())
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.5f))
		.Padding(FMargin(22.f, 14.f))
		.Visibility_Lambda([this] { return Calling() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[
				Words(Title(18.f, 300), Amber, [] { return FString(TEXT("VESSEL CALLING")); })
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 3.f)
			[
				Words(Body(21.f), Ivory, [this]
				{
					const AKeeperVessel* Vessel = Calling();
					if (!Vessel)
					{
						return FString();
					}
					const int32 Left = FMath::CeilToInt(Vessel->GetTimeLeft());
					return FString::Printf(TEXT("%s, off the %s    %d:%02d"), *Vessel->GetCallName(),
						KeeperVesselRules::Compass(Vessel->GetBearing()), Left / 60, Left % 60);
				})
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[
				Words(Body(18.f), Dim, [this]
				{
					return FString(Held() ? TEXT("Put the light on her") : TEXT("Take the lamp at the tower door"));
				})
			]
			// The rule, in writing, for the first one of all.
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 8.f, 0.f, 0.f)
			[
				SNew(SBox)
				.Visibility_Lambda([Teaching] { return Teaching() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					Words(Voice(19.f), Ivory, []
					{
						return FString(TEXT("A true boat has a hull that takes the light,\nand someone aboard waving a lantern.\n")
							TEXT("A false one's lamps hang over empty water.\nGuide the true. Burn the rest."));
					})
				]
			]
		];
}

TSharedRef<SWidget> SKeeperLampHud::MakeChoice()
{
	using namespace KeeperStyle;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			Words(Title(20.f, 200), Ivory, [this]
			{
				const AKeeperVessel* Vessel = Lit();
				if (!Vessel)
				{
					const float Off = Swing();
					return FString(Off == 0.f ? TEXT("") : Off > 0.f ? TEXT("SHE CALLS FROM YOUR RIGHT  >>") : TEXT("<<  SHE CALLS FROM YOUR LEFT"));
				}
				// Never which it is: that is for the keeper's own eyes.
				return FString(Vessel->IsIdentified() ? TEXT("[G]  GUIDE HER IN          HOLD RIGHT MOUSE  BURN HER")
					: TEXT("HOLD THE LIGHT ON HER"));
			})
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 9.f)
		[
			SNew(SBox)
			.Visibility_Lambda([this]
			{
				const AKeeperVessel* Vessel = Lit();
				return Vessel && (!Vessel->IsIdentified() || Vessel->GetScorched() > 0.f)
					? EVisibility::HitTestInvisible : EVisibility::Hidden;
			})
			[
				Gauge([this]
				{
					const AKeeperVessel* Vessel = Lit();
					return Vessel ? (Vessel->IsIdentified() ? Vessel->GetScorched() : Vessel->GetSeen()) : 0.f;
				},
				[this] { return Lit() && Lit()->IsIdentified() ? Blood : Ivory; })
			]
		];
}

TSharedRef<SWidget> SKeeperLampHud::MakeWarning()
{
	return SNew(STextBlock)
		.Font(KeeperStyle::Title(24.f, 200))
		.ShadowOffset(FVector2D(2.f, 2.f))
		.ShadowColorAndOpacity(FLinearColor::Black)
		.ColorAndOpacity_Lambda([]
		{
			const float Pulse = 0.65f + 0.35f * FMath::Sin(FPlatformTime::Seconds() * 9.0);
			return FSlateColor(FLinearColor(1.f, 0.14f, 0.08f, Pulse));
		})
		.Visibility_Lambda([this] { return IsThreatened() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		.Text(INVTEXT("SOMETHING IS NEAR YOU AT THE DOOR"));
}

TSharedRef<SWidget> SKeeperLampHud::MakeLamp()
{
	using namespace KeeperStyle;
	const auto Burnt = [this] { return Wheel() && Wheel()->GetHeat().bBurntOut; };
	return SNew(SVerticalBox)
		// Dark because it ran hot: it counts against her like any other dark.
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			Words(Title(24.f, 200), FLinearColor(1.f, 0.24f, 0.12f), [this, Burnt]
			{
				const AKeeperGameState* Game = Owner.IsValid() ? Owner->GetWorld()->GetGameState<AKeeperGameState>() : nullptr;
				// Without power the main HUD already counts it down.
				if (!Burnt() || !Game || !Game->IsNight() || Owner->IsLampDark())
				{
					return FString();
				}
				return FString::Printf(TEXT("THE LAMP IS COOLING  %d"),
					FMath::Max(0, FMath::CeilToInt(Game->GetDarkAllowance() - Game->GetDarkness())));
			})
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 7.f)
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([this, Burnt]
			{
				return Held() || Burnt() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Words(Title(14.f, 250), Ivory, [this, Burnt]
				{
					return Burnt() ? FString::Printf(TEXT("BURNT OUT  %d"), FMath::CeilToInt(Wheel()->GetHeat().DarkLeft()))
						: FString(TEXT("HEAT"));
				})
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 5.f)
			[
				Gauge([this] { return Wheel() ? Wheel()->GetHeat().Heat : 0.f; },
					[this, Burnt] { return Burnt() ? Blood : FMath::Lerp(Ivory, Amber, FMath::Min(1.f, Wheel() ? Wheel()->GetHeat().Heat * 1.4f : 0.f)); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			Words(Title(15.f, 150), Ivory.CopyWithNewOpacity(0.8f), [this]
			{
				return FString(Held() ? TEXT("HOLD RIGHT MOUSE  BURN          E  LEAVE THE LAMP") : TEXT(""));
			})
		];
}
