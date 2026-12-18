#include "DarkroomTour.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDarkroomTourMathTest, "XianYing.DarkroomTour.FixedPosition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDarkroomTourMathTest::RunTest(const FString& Parameters)
{
    const FVector Eye(300, -120, 163);
    const FQuat Facing = FRotator(0, 90, 0).Quaternion();
    const FQuat Head = FRotator(27, -40, 13).Quaternion();
    const FTransform NeutralPose(FQuat::Identity, FVector::ZeroVector);
    const FTransform CrouchingPose(Head, FVector(20, 30, -75));
    const FTransform First = ADarkroomTour::MakeView(Eye, Facing, NeutralPose);
    const FTransform Second = ADarkroomTour::MakeView(Eye, Facing, CrouchingPose);
    TestTrue(TEXT("Neutral eye is fixed"), First.GetLocation().Equals(Eye));
    TestTrue(TEXT("Lean and crouch do not shift eye position"), Second.GetLocation().Equals(Eye));
    TestTrue(TEXT("Head pitch, yaw and roll are applied"), Second.GetRotation().Equals(Facing * Head));
    TestEqual(TEXT("Route starts at zero"), ADarkroomTour::DistanceFraction(0, 30), 0.0f);
    TestEqual(TEXT("Route finishes at 30 seconds"), ADarkroomTour::DistanceFraction(30, 30), 1.0f);
    TestTrue(TEXT("Departure is eased"), ADarkroomTour::DistanceFraction(1, 30) < 1.0f / 30);
    TestTrue(TEXT("Arrival is eased"), ADarkroomTour::DistanceFraction(29, 30) > 29.0f / 30);
    return true;
}
#endif
