#include "PICOHandTrackingTest.h"

#include "Components/ChildActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Features/IModularFeatures.h"
#include "GameFramework/Pawn.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "HeadMountedDisplayTypes.h"
#include "ILiveLinkClient.h"
#include "IOpenXRHandTrackingModule.h"
#include "Kismet/GameplayStatics.h"

#if PLATFORM_ANDROID
#include "AndroidPermissionFunctionLibrary.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPICOHandTrackingTest, Log, All);

namespace
{
const FName Palm(TEXT("Palm"));
const FName Wrist(TEXT("Wrist"));
const FName ThumbTip(TEXT("ThumbTip"));
const FName IndexTip(TEXT("IndexTip"));
}

APICOHandTrackingTest::APICOHandTrackingTest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void APICOHandTrackingTest::BeginPlay()
{
    Super::BeginPlay();

#if PLATFORM_ANDROID
    const FString HandTrackingPermission(TEXT("com.picovr.permission.HAND_TRACKING"));
    if (!UAndroidPermissionFunctionLibrary::CheckPermission(HandTrackingPermission))
    {
        UAndroidPermissionFunctionLibrary::AcquirePermissions({HandTrackingPermission});
    }
#endif

    IOpenXRHandTrackingModule& HandTracking = IOpenXRHandTrackingModule::Get();
    IModularFeatures& Features = IModularFeatures::Get();
    if (Features.IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
    {
        ILiveLinkClient& Client = Features.GetModularFeature<ILiveLinkClient>(ILiveLinkClient::ModularFeatureName);
        if (!Client.HasSourceBeenAdded(HandTracking.GetLiveLinkSource()))
        {
            HandTracking.AddLiveLinkSource();
            bOwnsLiveLinkSource = true;
        }
        UE_LOG(LogPICOHandTrackingTest, Display, TEXT("OpenXR hand Live Link source ready"));
    }
}

void APICOHandTrackingTest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (bOwnsLiveLinkSource && IOpenXRHandTrackingModule::IsAvailable())
    {
        IOpenXRHandTrackingModule::Get().RemoveLiveLinkSource();
    }
    Super::EndPlay(EndPlayReason);
}

void APICOHandTrackingTest::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
    const AActor* Hands = nullptr;
    if (Pawn)
    {
        const TInlineComponentArray<UChildActorComponent*> HandChildComponents(Pawn);
        for (const UChildActorComponent* Child : HandChildComponents)
        {
            if (Child->GetFName() == FName(TEXT("PlayerHands")))
            {
                Hands = Child->GetChildActor();
                break;
            }
        }
    }
    if (!Hands)
    {
        return;
    }

    TInlineComponentArray<USkeletalMeshComponent*> Meshes(Hands);
    for (USkeletalMeshComponent* Mesh : Meshes)
    {
        if (Mesh->GetFName() == FName(TEXT("HandLeft")))
        {
            UpdateHand(*Mesh, 0);
        }
        else if (Mesh->GetFName() == FName(TEXT("HandRight")))
        {
            UpdateHand(*Mesh, 1);
        }
    }
    ReportCup();
}

void APICOHandTrackingTest::UpdateHand(USkeletalMeshComponent& Mesh, int32 HandIndex)
{
    FXRHandTrackingState Tracking;
    UHeadMountedDisplayFunctionLibrary::GetHandTrackingState(this, EXRSpaceType::XRTrackingSpace,
        HandIndex == 0 ? EControllerHand::Left : EControllerHand::Right, Tracking);
    const bool bTracked = Tracking.bValid && Tracking.TrackingStatus == ETrackingStatus::Tracked;
    Mesh.SetVisibility(bTracked);

    FHandSample& Previous = Samples[HandIndex];
    if (bTracked && Tracking.HandKeyLocations.Num() == EHandKeypointCount)
    {
        const FVector PalmPosition = Mesh.GetSocketLocation(Palm);
        const FVector WristPosition = Mesh.GetSocketLocation(Wrist);
        const FVector LiveWrist = Tracking.HandKeyLocations[static_cast<int32>(EHandKeypoint::Wrist)];
        const double PinchDistance = FVector::Dist(Mesh.GetSocketLocation(ThumbTip), Mesh.GetSocketLocation(IndexTip));
        if (!Previous.bTracked || FVector::DistSquared(PalmPosition, Previous.LastPalm) > FMath::Square(4.0)
            || FMath::Abs(PinchDistance - Previous.LastPinchDistance) > 1.5)
        {
            UE_LOG(LogPICOHandTrackingTest, Display,
                TEXT("%s tracked %d joints, XR wrist %s, mesh wrist %s, mesh palm %s, pinch gap %.1f cm"),
                *Mesh.GetName(), Tracking.HandKeyLocations.Num(), *LiveWrist.ToCompactString(),
                *WristPosition.ToCompactString(), *PalmPosition.ToCompactString(), PinchDistance);
            Previous.LastPalm = PalmPosition;
            Previous.LastPinchDistance = PinchDistance;
        }
    }
    else if (Previous.bTracked)
    {
        UE_LOG(LogPICOHandTrackingTest, Display, TEXT("%s tracking lost"), *Mesh.GetName());
    }
    Previous.bTracked = bTracked;
}

void APICOHandTrackingTest::ReportCup()
{
    const auto* CupRoot = TestCup ? Cast<UPrimitiveComponent>(TestCup->GetRootComponent()) : nullptr;
    if (!CupRoot)
    {
        return;
    }

    const USceneComponent* Parent = CupRoot->GetAttachParent();
    const bool bHeld = Cast<USkeletalMeshComponent>(Parent) != nullptr;
    const double Height = TestCup->GetActorLocation().Z;
    if (bHeld && !bCupHeld)
    {
        GrabHeight = Height;
        UE_LOG(LogPICOHandTrackingTest, Display, TEXT("Cup grabbed by %s at Z=%.1f"), *Parent->GetName(), Height);
    }
    else if (!bHeld && bCupHeld)
    {
        UE_LOG(LogPICOHandTrackingTest, Display, TEXT("Cup released at Z=%.1f, lifted %.1f cm, physics=%d"),
            Height, Height - GrabHeight, CupRoot->IsSimulatingPhysics());
    }
    bCupHeld = bHeld;
}
