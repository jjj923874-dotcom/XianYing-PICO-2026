#include "DarkroomTour.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "LevelSequence.h"
#include "EngineUtils.h"
#include "XYBoundedHead.h"
#include "XYAudioMix.h"
#include "AudioDevice.h"

#include "Camera/CameraComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpectatorPawn.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "IXRCamera.h"
#include "IXRTrackingSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "MemoryArrival.h"
#include "Modules/ModuleManager.h"
#include "NiagaraActor.h"
#include "NiagaraComponent.h"
#include "TimerManager.h"

class FXianYingDarkroomTourModule : public IModuleInterface
{
public:
    void StartupModule() override
    {
        WorldInitialized = FWorldDelegates::OnPostWorldInitialization.AddLambda(
            [](UWorld* World, const UWorld::InitializationValues)
            {
                if (!World->IsGameWorld()) return;
                XYAudioMix::Apply();
                World->OnWorldBeginPlay.AddWeakLambda(World, [World]
                {
                    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(World, [World]
                    {
                        if(auto Device=World->GetAudioDevice()){
                            Device->SetTransientPrimaryVolume(1.65f);
                            UE_LOG(LogTemp,Display,TEXT("XY11 primary gain 1.65 map=%s"),*World->GetMapName());
                        }
                        AMemoryArrival::Enter(World);
                    }));
                });
            });
    }

    void ShutdownModule() override
    {
        FWorldDelegates::OnPostWorldInitialization.Remove(WorldInitialized);
    }

private:
    FDelegateHandle WorldInitialized;
};

IMPLEMENT_MODULE(FXianYingDarkroomTourModule, XianYingDarkroomTour)

ADarkroomRoutePreviewGameMode::ADarkroomRoutePreviewGameMode()
{
    DefaultPawnClass = ASpectatorPawn::StaticClass();
}

ADarkroomTour::ADarkroomTour()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Route = CreateDefaultSubobject<USplineComponent>(TEXT("Route"));
    Route->SetupAttachment(RootComponent);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FixedEye"));
    Camera->SetupAttachment(RootComponent);
    Camera->bLockToHmd = false;
    Camera->bUsePawnControlRotation = false;
    TrayHint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrayHint"));
    TrayHint->SetupAttachment(RootComponent);
    TrayHint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TrayHint->SetCastShadow(false);
}

// The route supplies the base facing. Only memory scenes limit head angles.
static FQuat DarkroomPose(const FQuat& Raw, const FQuat& Previous)
{
    return !Raw.ContainsNaN() && Raw.IsNormalized() ? Raw : Previous;
}

void ADarkroomTour::BeginPlay()
{
    Super::BeginPlay();
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("XYFiveCheck"))){
        for(double Sign : {-1.,1.}){
            const FVector Eye(1,2,3);
            const FQuat Base = FRotator(0,37,0).Quaternion();
            FQuat Last = FQuat::Identity;
            for(int i=0;i<=360;++i){
                const FQuat Raw = FRotator(Sign*48,Sign*i,Sign*24).Quaternion();
                Last = DarkroomPose(Raw,Last);
                const FTransform V = MakeView(Eye,Base,FTransform(Last));
                checkf(V.GetRotation().Equals(Base*Raw,1.e-6) && V.GetLocation().Equals(Eye),TEXT("darkroom free look"));
            }
            checkf(DarkroomPose(FQuat(0,0,0,0),Last).Equals(Last),TEXT("invalid pose"));
            UE_LOG(LogTemp,Display,TEXT("XY16 darkroom sweep passed sign=%.0f"),Sign);
            FXYBoundedHead Probe;
            for(double Angle : {0.,10.,18.,40.,179.,182.,190.,180.,60.,19.,12.,0.}){
                const auto Pose=Probe.Update(FRotator(0,Sign*Angle,0).Quaternion(),true);
                checkf(FMath::IsNearlyEqual(Pose.Rotator().Yaw,Sign*FMath::Min(18.,Angle),.001),TEXT("yaw boundary"));
                checkf(Probe.Update(FQuat::Identity,false).Equals(Pose,.0001),TEXT("tracking dropout"));
            }
            for(double Angle : {0.,18.,30.,60.,80.,12.,0.}){
                const auto Pose=Probe.Update(FRotator(Sign*Angle,0,0).Quaternion(),true);
                checkf(FMath::IsNearlyEqual(Pose.Rotator().Pitch,Sign*FMath::Min(18.,Angle),.001),TEXT("pitch boundary"));
            }
        }
        UE_LOG(LogTemp,Display,TEXT("XY15 boundary tests passed"));
    }
#endif
    SetTrayHintVisible(false);
    bPendingAutoStart = bAutoStart;
}

void ADarkroomTour::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleaseTour();
    Super::EndPlay(Reason);
}

bool ADarkroomTour::StartTour(APlayerController* Player)
{
    if (!IsValid(Player) || !Player->IsLocalController() || !Player->GetPawn()
        || Controller.IsValid() || Route->GetSplineLength() < 1.0f || TravelSeconds <= 0)
    {
        return false;
    }

    Controller = Player;
    PreviousView = Player->GetViewTarget();
    Facing = FRotator(0, Route->GetDirectionAtDistanceAlongSpline(0, ESplineCoordinateSpace::World).Rotation().Yaw, 0).Quaternion();
    Elapsed = 0;
    bMoving = false;
    bArrived = false;
    HeadOrientation = FQuat::Identity;
    DesktopLook = FRotator::ZeroRotator;
    const TInlineComponentArray<UChildActorComponent*> HandChildComponents(Player->GetPawn());
    for (UChildActorComponent* Child : HandChildComponents)
    {
        if (Child->GetFName() == FName(TEXT("PlayerHands")) && Child->GetChildActorClass())
        {
            TrackedHands = Child;
            PreviousHandsTransform = Child->GetRelativeTransform();
            break;
        }
    }
    SetTrayHintVisible(false);
    PlacePlayer(0);
    Player->SetIgnoreMoveInput(true);
    Player->SetIgnoreLookInput(true);
    FilterLocomotion();
    Player->SetViewTarget(this);
    UE_LOG(LogTemp, Display, TEXT("DarkroomTour start intro=%.2f travel=%.2f route_cm=%.1f"),
        IntroSeconds, TravelSeconds, Route->GetSplineLength());
    return true;
}

void ADarkroomTour::FilterLocomotion()
{
    UEnhancedInputLocalPlayerSubsystem* Input =
        ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer());
    if (!Input || !LocomotionContext || !Input->HasMappingContext(LocomotionContext, MappingPriority))
    {
        return;
    }
    FilteredContext = DuplicateObject<UInputMappingContext>(LocomotionContext, this);
    for (const UInputAction* Action : LocomotionActions)
    {
        if (Action)
        {
            FilteredContext->UnmapAllKeysFromAction(Action);
        }
    }
    Input->RemoveMappingContext(LocomotionContext);
    Input->AddMappingContext(FilteredContext, MappingPriority);
}

void ADarkroomTour::ReleaseTour()
{
    if (UChildActorComponent* Hands = TrackedHands.Get())
    {
        Hands->SetRelativeTransform(PreviousHandsTransform);
    }
    TrackedHands.Reset();

    if (APlayerController* Player = Controller.Get())
    {
        if (FilteredContext)
        {
            if (auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()))
            {
                Input->RemoveMappingContext(FilteredContext);
                Input->AddMappingContext(LocomotionContext, MappingPriority);
            }
        }
        Player->SetIgnoreMoveInput(false);
        Player->SetIgnoreLookInput(false);
        if (Player->GetViewTarget() == this)
        {
            Player->SetViewTarget(PreviousView.IsValid() ? PreviousView.Get() : Player->GetPawn());
        }
    }
    FilteredContext = nullptr;
    Controller.Reset();
    PreviousView.Reset();
    SetTrayHintVisible(false);
}

void ADarkroomTour::SetTrayHintVisible(bool bVisible)
{
    if (bVisible && IsValid(TrayAnchor))
    {
        TrayHint->SetWorldLocation(TrayAnchor->GetActorLocation() + TrayAnchorOffset);
    }
    TrayHint->SetVisibility(bVisible);
}

bool ADarkroomTour::HasAuthoredView() const
{
    return AuthoredViewRotations.Num() >= 2 && AuthoredViewRotations.Num() == Route->GetNumberOfSplinePoints();
}

void ADarkroomTour::PlacePlayer(float Fraction)
{
    const float Distance = Route->GetSplineLength() * Fraction;
    FVector Floor = Route->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
    if (HasAuthoredView())
    {
        const int32 Last = AuthoredViewRotations.Num() - 1;
        const float Key = Fraction * Last;
        const int32 First = FMath::Min(FMath::FloorToInt(Key), Last - 1);
        Floor = Route->GetLocationAtSplineInputKey(Key, ESplineCoordinateSpace::World);
        Facing = FQuat::Slerp(AuthoredViewRotations[First].Quaternion(),
            AuthoredViewRotations[First + 1].Quaternion(), Key - First);
    }
    const FVector Eye = Floor + FVector::UpVector * EyeHeight;
    Camera->SetWorldLocation(Eye);
    if (AuthoredViewParameters)
    {
        GetWorld()->GetParameterCollectionInstance(AuthoredViewParameters)->SetVectorParameterValue(
            TEXT("PreviewCamera"), FLinearColor(Eye.X, Eye.Y, Eye.Z, 1));
    }
    if (APawn* Pawn = Controller->GetPawn())
    {
        Pawn->SetActorLocationAndRotation(Floor, Facing, false, nullptr, ETeleportType::TeleportPhysics);
    }
    UpdateDreamParticles(Route->GetSplineLength() - Distance);
}

void ADarkroomTour::UpdateDreamParticles(float RemainingDistance)
{
    if (!IsValid(DreamParticles))
    {
        return;
    }

    constexpr float FadeStartCm = 320;
    constexpr float FadeEndCm = 35;
    const float Visibility = FMath::SmoothStep(FadeEndCm, FadeStartCm, RemainingDistance);
    UNiagaraComponent* Particles = DreamParticles->GetNiagaraComponent();
    const bool bVisible = Visibility > 0;
    if (Particles->IsVisible() != bVisible)
    {
        UE_LOG(LogTemp, Display, TEXT("DarkroomDream particles %s, %.1f cm remaining"),
            bVisible ? TEXT("visible") : TEXT("faded out"), RemainingDistance);
        Particles->SetVisibility(bVisible);
        Particles->SetPaused(!bVisible);
    }
    Particles->SetVariableFloat(TEXT("User.RouteVisibility"), Visibility);
}

void ADarkroomTour::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bPendingAutoStart)
    {
        if (APlayerController* Player = UGameplayStatics::GetPlayerController(this, 0))
        {
            if (Player->GetPawn())
            {
                bPendingAutoStart = false;
                StartTour(Player);
            }
        }
    }
    if (!Controller.IsValid())
    {
        return;
    }
    if ((bDesktopPreviewLook || FParse::Param(FCommandLine::Get(), TEXT("XYTrayDesktop"))) && (!GEngine || !GEngine->XRSystem.IsValid()
        || !GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*GetWorld())))
    {
        float MouseX = 0;
        float MouseY = 0;
        Controller->GetInputMouseDelta(MouseX, MouseY);
        DesktopLook.Yaw = FRotator::NormalizeAxis(DesktopLook.Yaw + 0.24 * MouseX);
        DesktopLook.Pitch = FMath::Clamp(DesktopLook.Pitch - 0.24 * MouseY, -89.0, 89.0);
        HeadOrientation = DarkroomPose(DesktopLook.Quaternion(), HeadOrientation);
    }
    if (bArrived)
    {
        return;
    }
    Elapsed += DeltaSeconds;
    const float TravelElapsed = Elapsed - IntroSeconds;
    if (TravelElapsed < 0)
    {
        return;
    }
    if (!bMoving)
    {
        bMoving = true;
        UE_LOG(LogTemp, Display, TEXT("DarkroomTour move started"));
        OnTourMoveStarted.Broadcast();
        if (!Controller.IsValid())
        {
            return;
        }
    }
    const float Fraction = HasAuthoredView() ? FMath::Clamp(TravelElapsed / TravelSeconds, 0.0f, 1.0f)
        : DistanceFraction(TravelElapsed, TravelSeconds);
    PlacePlayer(Fraction);
    if (TravelElapsed >= FMath::Max(0.0f, TravelSeconds - HintLeadSeconds) && !TrayHint->IsVisible())
    {
        SetTrayHintVisible(true);
        UE_LOG(LogTemp, Display, TEXT("DarkroomTour tray hint on"));
    }
    if (TravelElapsed >= TravelSeconds)
    {
        bArrived = true;
        UE_LOG(LogTemp, Display, TEXT("DarkroomTour arrived elapsed=%.3f"), TravelElapsed);
        OnTourArrived.Broadcast();
    }
}

FTransform ADarkroomTour::MakeView(const FVector& Eye, const FQuat& Facing, const FTransform& TrackedPose)
{
    return FTransform(Facing * TrackedPose.GetRotation(), Eye);
}

float ADarkroomTour::DistanceFraction(float ElapsedSeconds, float Duration)
{
    const float Time = FMath::Clamp(ElapsedSeconds, 0.0f, Duration);
    const float Ease = FMath::Min(2.0f, Duration / 2.0f);
    const float Total = Duration - Ease;
    if (Time < Ease)
    {
        return Time * Time / (2 * Ease * Total);
    }
    if (Time > Duration - Ease)
    {
        const float Remaining = Duration - Time;
        return 1 - Remaining * Remaining / (2 * Ease * Total);
    }
    return (Time - Ease / 2) / Total;
}

bool ADarkroomTour::TryGetHandTrackingToWorld(FTransform& OutTransform) const
{
    if (const UChildActorComponent* Hands = TrackedHands.Get())
    {
        OutTransform = Hands->GetComponentTransform();
        return true;
    }
    return false;
}

void ADarkroomTour::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Camera->GetCameraView(DeltaTime, OutResult);
    if (GEngine && GEngine->XRSystem.IsValid()
        && GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*GetWorld()))
    {
        IXRTrackingSystem& XR = *GEngine->XRSystem;
        FVector TrackedPosition;
        FQuat TrackedRotation;
        if (XR.GetCurrentPose(IXRTrackingSystem::HMDDeviceId, TrackedRotation, TrackedPosition))
        {
            HeadOrientation = DarkroomPose(TrackedRotation, HeadOrientation);
            if (UChildActorComponent* Hands = TrackedHands.Get())
            {
                // Live Link places the wrists in tracking space. Offset its origin by the same
                // head translation that the tour camera removes, without rotating it with the head.
                const FVector TrackingOrigin = Camera->GetComponentLocation() - Facing.RotateVector(TrackedPosition);
                Hands->SetWorldLocationAndRotation(TrackingOrigin, Facing);
            }
        }
        if (auto XRCamera = XR.GetXRCamera())
        {
            // The view already supplies the head center. Apply only the per-eye stereo separation.
            XRCamera->UseImplicitHMDPosition(true);
            XRCamera->SetupLateUpdate(Camera->GetComponentTransform(), Camera, true);
        }
    }
    const FTransform View = MakeView(Camera->GetComponentLocation(), Facing, FTransform(HeadOrientation));
    OutResult.Location = View.GetLocation();
    OutResult.Rotation = View.Rotator();
#if WITH_EDITOR
    if (bArrived && TrayAnchor && FParse::Param(FCommandLine::Get(),TEXT("XYTrayCheck")))
    {
        OutResult.Rotation = (TrayAnchor->GetActorLocation()-OutResult.Location).Rotation();
        OutResult.FOV = 54;
        if (FParse::Param(FCommandLine::Get(), TEXT("XYLeft")))
        {
            OutResult.Rotation = (TrayAnchor->GetActorLocation()+FVector(31,-31,3)-OutResult.Location).Rotation();
            OutResult.FOV = 100;
        }
    }
#endif
    if(!VoicePlayer.IsValid()){
        for(TActorIterator<ALevelSequenceActor> It(GetWorld());It;++It){
            if(It->GetSequence() && It->GetSequence()->GetName()==TEXT("LS_A_Darkroom_Voice")){
                VoicePlayer=It->GetSequencePlayer();
                break;
            }
        }
    }
    if(auto* Voice=VoicePlayer.Get()){
        const double T=Voice->GetCurrentTime().AsSeconds()-1.5;
        Words.Show(this,TEXT("Darkroom"),Voice->IsPlaying() || Voice->IsPaused()?T:-1.,OutResult,111.);
    }
}
