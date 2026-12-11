#include "Misc/AutomationTest.h"
#include "Rules/KeeperCombat.h"
#include "Rules/KeeperStalkerRules.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeeperStalkerRulesTest, "KeepersLight.Rules.Stalker",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKeeperStalkerRulesTest::RunTest(const FString& Parameters)
{
	using namespace KeeperStalkerRules;

	TestEqual(TEXT("The first night it comes half way through"), ArrivesAt(1), 0.5f);
	TestFalse(TEXT("And only once"), Returns(1));
	for (int32 Night = 2; Night <= 3; ++Night)
	{
		TestTrue(TEXT("Later it comes early, and again"), ArrivesAt(Night) < 0.2f && Returns(Night));
	}
	for (int32 Night = 1; Night <= 3; ++Night)
	{
		TestTrue(TEXT("It is far slower than a walking keeper"), Speed(Night) >= 170.f && Speed(Night) <= 220.f);
	}
	TestTrue(TEXT("Two blows never kill from full health"), 2.f * Blow(1) < 100.f);
	TestTrue(TEXT("Harder difficulties hit harder"), Blow(0) < Blow(1) && Blow(1) < Blow(2));
	TestTrue(TEXT("The held beam still costs"), KeeperCombatRules::BeamDrain >= 6.f);
	return true;
}

#endif
