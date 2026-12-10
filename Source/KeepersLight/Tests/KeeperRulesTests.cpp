#include "Misc/AutomationTest.h"
#include "Rules/KeeperClock.h"
#include "Rules/KeeperCombat.h"
#include "Rules/KeeperCreatureRules.h"
#include "Rules/KeeperNight.h"
#include "Rules/KeeperUpgrades.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperClockTest, "KeepersLight.Rules.Clock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperClockTest::RunTest(const FString& Parameters)
{
	FKeeperClock Clock;
	Clock.DayLength = 10.f;
	Clock.NightLength = 5.f;
	Clock.NightsToSurvive = 3;

	TestFalse(TEXT("Time inside a phase changes nothing"), Clock.Advance(9.f));
	TestTrue(TEXT("Day ends"), Clock.Advance(1.f));
	TestTrue(TEXT("Night follows day"), Clock.Phase == EKeeperPhase::Night);
	TestTrue(TEXT("Night ends"), Clock.Advance(5.f));
	TestEqual(TEXT("Second day"), Clock.DayNumber, 2);

	Clock.HurryTo(3.f);
	TestEqual(TEXT("Resting leaves only the dusk"), Clock.PhaseRemaining(), 3.f);
	Clock.HurryTo(8.f);
	TestEqual(TEXT("Resting never turns the clock back"), Clock.PhaseRemaining(), 3.f);

	Clock.Advance(100.f);
	TestTrue(TEXT("A long frame does not skip the night"), Clock.Phase == EKeeperPhase::Night);

	Clock.Advance(5.f);
	Clock.Advance(10.f);
	TestFalse(TEXT("Not won before the last night ends"), Clock.bSurvived);
	Clock.Advance(5.f);
	TestTrue(TEXT("Won after the third night"), Clock.bSurvived);
	TestFalse(TEXT("A finished run stops"), Clock.Advance(100.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperCreatureRulesTest, "KeepersLight.Rules.Creature",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperCreatureRulesTest::RunTest(const FString& Parameters)
{
	using namespace KeeperCreatureRules;

	TestTrue(TEXT("Light drives it off even when close"), Decide(true, false, 50.f, 150.f) == EKeeperCreatureMood::Flee);
	TestTrue(TEXT("A lit player is only stalked"), Decide(false, true, 50.f, 150.f) == EKeeperCreatureMood::Stalk);
	TestTrue(TEXT("Hunts in the dark"), Decide(false, false, 500.f, 150.f) == EKeeperCreatureMood::Hunt);
	TestTrue(TEXT("Attacks in reach"), Decide(false, false, 100.f, 150.f) == EKeeperCreatureMood::Attack);

	const FVector Origin = FVector::ZeroVector;
	const FVector Forward = FVector::ForwardVector;
	TestTrue(TEXT("Lamp ignores height"), IsInLight(FVector(100, 0, 900), Origin, Forward, 200.f, 180.f));
	TestFalse(TEXT("Lamp has a reach"), IsInLight(FVector(300, 0, 0), Origin, Forward, 200.f, 180.f));
	TestTrue(TEXT("Cone lights what is ahead"), IsInLight(FVector(500, 50, 0), Origin, Forward, 1000.f, 25.f));
	TestFalse(TEXT("Cone misses what is beside"), IsInLight(FVector(100, 400, 0), Origin, Forward, 1000.f, 25.f));
	TestFalse(TEXT("Cone misses what is behind"), IsInLight(FVector(-500, 0, 0), Origin, Forward, 1000.f, 25.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperCombatRulesTest, "KeepersLight.Rules.Combat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperCombatRulesTest::RunTest(const FString& Parameters)
{
	using namespace KeeperCombatRules;

	// A body five metres ahead, 40 cm in the radius.
	const FVector Eye(0.f, 0.f, 160.f);
	const FVector Low(500.f, 0.f, 40.f);
	const FVector High(500.f, 0.f, 160.f);
	const auto Hits = [&](const FVector& Aim) { return BeamHits(Eye, Aim, Low, High, 40.f, BeamRange, BeamSpread); };
	TestTrue(TEXT("Burns what it points at"), Hits(FVector(1.f, 0.f, 0.f)));
	TestTrue(TEXT("Burns the legs too"), Hits(Low - Eye));
	TestTrue(TEXT("A near miss still singes"), Hits(FVector(500.f, 55.f, 0.f)));
	TestFalse(TEXT("A wide miss does nothing"), Hits(FVector(500.f, 150.f, 0.f)));
	TestFalse(TEXT("Nothing behind the keeper burns"), Hits(FVector(-1.f, 0.f, 0.f)));
	TestFalse(TEXT("The beam gives out with distance"),
		BeamHits(Eye, FVector::ForwardVector, FVector(2500.f, 0.f, 40.f), FVector(2500.f, 0.f, 160.f), 40.f, BeamRange, BeamSpread));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperNightRulesTest, "KeepersLight.Rules.Night",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperNightRulesTest::RunTest(const FString& Parameters)
{
	int32 Beats = 0;
	int32 Numbers = 0;
	for (int32 Night = 1; Night <= 3; ++Night)
	{
		int32 Total = 0;
		int32 Captains = 0;
		float Landed = 0.f;
		for (const FKeeperWave& Wave : KeeperNightRules::Waves(Night, KeeperNightRules::NormalDifficulty))
		{
			TestTrue(TEXT("Waves are in order and leave time to deal with the last"), Wave.At > Landed && Wave.At < 0.8f);
			Landed = Wave.At;
			Total += Wave.Drowned + Wave.Skitters + Wave.Brutes + (Wave.bCaptain ? 1 : 0);
			Captains += Wave.bCaptain ? 1 : 0;
			TestTrue(TEXT("The first night has only the common kinds"), Night > 1 || (Wave.Brutes == 0 && !Wave.bCaptain));
		}
		TestTrue(TEXT("More come ashore every night"), Total > Numbers);
		Numbers = Total;
		TestEqual(TEXT("The Captain comes on the last night only"), Captains, Night == 3 ? 1 : 0);
		const auto Size = [Night](int32 Level)
		{
			int32 Sum = 0;
			for (const FKeeperWave& Wave : KeeperNightRules::Waves(Night, Level))
			{
				Sum += Wave.Drowned + Wave.Skitters;
			}
			return Sum;
		};
		TestTrue(TEXT("Harder means more of them"), Size(0) < Size(1) && Size(1) < Size(2));
		TestTrue(TEXT("Running gets away even from the small ones"),
			KeeperNightRules::HuntSpeed(Night) * KeeperNightRules::Breed(EKeeperBreed::Skitter).Speed < 620.f);
		TestTrue(TEXT("They wait a while before rushing a light"), KeeperNightRules::PatienceSeconds(Night) >= 6.f);
		TestTrue(TEXT("A walking keeper can still get away"), KeeperNightRules::HuntSpeed(Night) < 400.f);

		TestTrue(TEXT("A frightened one stays off long enough to throw the breaker"), KeeperNightRules::FrightSeconds(Night) >= 2.f);

		const TArray<FKeeperStormBeat> Storm = KeeperNightRules::Storm(Night);
		TestTrue(TEXT("Each storm is at least as rough as the last"), Storm.Num() >= Beats);
		Beats = Storm.Num();
		float Previous = 0.f;
		for (const FKeeperStormBeat& Beat : Storm)
		{
			TestTrue(TEXT("Beats are in order and inside the night"), Beat.At > Previous && Beat.At < 0.9f);
			Previous = Beat.At;
		}

		for (int32 Level = 0; Level < KeeperNightRules::Difficulties; ++Level)
		{
			const FKeeperDifficulty& Chosen = KeeperNightRules::Difficulty(Level);
			TestTrue(TEXT("On every difficulty walking away works"), KeeperNightRules::HuntSpeed(Night) * Chosen.Speed < 400.f);
			TestTrue(TEXT("On every difficulty the breaker can be thrown"),
				KeeperNightRules::FrightSeconds(Night) + Chosen.Fright >= 1.5f);
		}
	}

	for (int32 Level = 1; Level < KeeperNightRules::Difficulties; ++Level)
	{
		const FKeeperDifficulty& Easier = KeeperNightRules::Difficulty(Level - 1);
		const FKeeperDifficulty& Harder = KeeperNightRules::Difficulty(Level);
		TestTrue(TEXT("Each difficulty hits harder and forgives less dark than the one before"),
			Harder.Blow > Easier.Blow && Harder.DarkAllowance < Easier.DarkAllowance);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperUpgradeTest, "KeepersLight.Rules.Upgrades",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperUpgradeTest::RunTest(const FString& Parameters)
{
	constexpr int32 All = static_cast<int32>(EKeeperUpgrade::Count);
	FRandomStream Random(7);
	for (int32 Round = 0; Round < 50; ++Round)
	{
		const uint32 Taken = 1u << (Round % All);
		const TArray<EKeeperUpgrade> Offer = KeeperUpgradeRules::Offer(Taken, Random);
		TestEqual(TEXT("Three are laid out"), Offer.Num(), KeeperUpgradeRules::Choices);
		TestEqual(TEXT("All different"), TSet<EKeeperUpgrade>(Offer).Num(), Offer.Num());
		for (const EKeeperUpgrade Upgrade : Offer)
		{
			TestFalse(TEXT("Never one already taken"), (Taken & (1u << static_cast<int32>(Upgrade))) != 0);
		}
	}
	TestEqual(TEXT("The last one left is offered alone"), KeeperUpgradeRules::Offer((1u << All) - 2, Random).Num(), 1);
	TestEqual(TEXT("Nothing left, nothing offered"), KeeperUpgradeRules::Offer((1u << All) - 1, Random).Num(), 0);
	return true;
}

#endif
