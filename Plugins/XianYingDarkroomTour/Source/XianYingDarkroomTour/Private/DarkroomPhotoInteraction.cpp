#include "DarkroomPhotoInteraction.h"

#include "DarkroomTour.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Sound/SoundWave.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HeadMountedDisplayTypes.h"
#include "InputCoreTypes.h"
#include "IXRTrackingSystem.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    constexpr float RayLength = 400.0f;
    constexpr float DropSeconds = 0.46f;
    constexpr float DropHeight = 32.0f;

    struct HandSample
    {
        FVector Start = FVector::ZeroVector;
        FVector Direction = FVector::ForwardVector;
        bool bTracked = false;
        bool bPointing = false;
        bool bPinched = false;
        FVector Pinch = FVector::ZeroVector;
        float PinchGap = 100.f;
    };

    constexpr float MaxGripLift = 6.0f;
    constexpr float RimGripDepthTolerance = 18.0f;
    constexpr float RimGripHeightAboveRim = 24.0f;
    constexpr float StrokeCm = 1.2f;

    HandSample ReadHand(IXRTrackingSystem& XR, UObject* WorldContext, EControllerHand Hand, bool bWasPinched,
        const FTransform* WorldToTour)
    {
        FXRHandTrackingState State;
        XR.GetHandTrackingState(WorldContext, EXRSpaceType::UnrealWorldSpace, Hand, State);
        if (!State.bValid || State.TrackingStatus != ETrackingStatus::Tracked
            || State.HandKeyLocations.Num() < EHandKeypointCount)
        {
            return {};
        }
        const auto Joint = [&State](EHandKeypoint Key) { return State.HandKeyLocations[static_cast<int32>(Key)]; };
        const FVector Tip = Joint(EHandKeypoint::IndexTip);
        const FVector Proximal = Joint(EHandKeypoint::IndexProximal);
        const FVector Finger = Tip - Proximal;
        const float Gap = FVector::Dist(Tip, Joint(EHandKeypoint::ThumbTip));
        const bool bPinched = Gap < (bWasPinched ? 3.5f : 2.5f);
        const FVector Start = WorldToTour ? WorldToTour->TransformPosition(Tip) : Tip;
        const FVector WorldFinger = WorldToTour ? WorldToTour->TransformVectorNoScale(Finger) : Finger;
        const FVector Pinch = (Tip + Joint(EHandKeypoint::ThumbTip)) * 0.5;
        return { Start, WorldFinger.GetSafeNormal(), true, Finger.SizeSquared() > FMath::Square(3.5f), bPinched,
            WorldToTour ? WorldToTour->TransformPosition(Pinch) : Pinch, Gap };
    }

    void DrawRayMesh(UStaticMeshComponent& Mesh, const FVector& Start, const FVector& End, bool bVisible)
    {
        Mesh.SetVisibility(bVisible);
        if (!bVisible)
        {
            return;
        }
        const FVector Span = End - Start;
        Mesh.SetWorldLocationAndRotation(Start + Span * 0.5f, FRotationMatrix::MakeFromZ(Span).Rotator());
        Mesh.SetWorldScale3D(FVector(0.004, 0.004, Span.Size() / 100.0));
    }
}

ADarkroomPhotoInteraction::ADarkroomPhotoInteraction()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    TrayFrame = CreateDefaultSubobject<USceneComponent>(TEXT("TrayFrame"));
    TrayFrame->SetupAttachment(RootComponent);
    TrayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrayMesh"));
    TrayMesh->SetupAttachment(TrayFrame);
    TrayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TrayMesh->SetCastShadow(false);
    Water = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TrayWater"));
    Water->SetupAttachment(TrayFrame);
    Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Water->SetCastShadow(false);
    Water->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(
        TEXT("/Game/XianYing/Interactions/Darkroom/Props/M_DarkroomDeveloper.M_DarkroomDeveloper"));
    Water->SetStaticMesh(Plane.Object);
    Water->SetMaterial(0, Surface.Object);
    Water->SetRelativeLocation(FVector(0,0,3.25));
    Water->SetRelativeScale3D(FVector(0.546,0.295,1));
    struct TrayBox
    {
        FName Name;
        FVector Center;
        FVector HalfExtent;
    };
    const TrayBox Geometry[] = {
        { TEXT("TrayFloor"), FVector(0, 0, 0.7), FVector(26.5, 37, 0.7) },
        { TEXT("TrayNear"), FVector(-25.5, 0, 3.5), FVector(1, 37, 3.5) },
        { TEXT("TrayFar"), FVector(25.5, 0, 3.5), FVector(1, 37, 3.5) },
        { TEXT("TrayLeft"), FVector(0, -36, 3.5), FVector(25.5, 1, 3.5) },
        { TEXT("TrayRight"), FVector(0, 36, 3.5), FVector(25.5, 1, 3.5) },
    };
    for (const TrayBox& Box : Geometry)
    {
        UBoxComponent* Collider = CreateDefaultSubobject<UBoxComponent>(Box.Name);
        Collider->SetupAttachment(TrayFrame);
        Collider->SetRelativeLocation(Box.Center);
        Collider->InitBoxExtent(Box.HalfExtent);
        Collider->SetCollisionProfileName(TEXT("BlockAll"));
        TrayColliders.Add(Collider);
    }
    DropPoint = CreateDefaultSubobject<USceneComponent>(TEXT("DropPoint"));
    DropPoint->SetupAttachment(TrayFrame);

    Photo = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Photo"));
    ScannedPhotoCover = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScannedPhotoCover"));
    PhotoHint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PhotoHint"));
    RightRay = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightRay"));
    LeftRay = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftRay"));
    for (UStaticMeshComponent* Mesh : { Photo.Get(), ScannedPhotoCover.Get(), PhotoHint.Get(), RightRay.Get(), LeftRay.Get() })
    {
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
    }
    PrintSurface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DevelopingPrint"));
    PrintSurface->SetupAttachment(Photo);
    PrintSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PrintSurface->SetCastShadow(false);
    PrintSurface->SetVisibility(false);
    PrintSurface->SetStaticMesh(Plane.Object);
    PrintSurface->SetRelativeLocation(FVector(0,0,0.79));
    PrintSurface->SetRelativeRotation(FRotator(0,180,0));
    PrintSurface->SetRelativeScale3D(FVector(0.202,0.253,1));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Print(
        TEXT("/Game/XianYing/Interactions/Darkroom/Props/M_MemoryPrint.M_MemoryPrint"));
    PrintSurface->SetMaterial(0, Print.Object);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Grain(TEXT("/Game/XianYing/Interactions/Darkroom/Props/M_MemorySilver.M_MemorySilver"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Sound(TEXT("/Game/XianYing/Interactions/Darkroom/Props/S_MemoryShutter.S_MemoryShutter"));
    Shutter=Sound.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> NightMat(TEXT("/Game/XianYing/Interactions/Darkroom/Props/M_MemoryNight.M_MemoryNight"));
    Night=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MemoryNight"));
    Night->SetupAttachment(RootComponent);
    Night->SetStaticMesh(Plane.Object);
    Night->SetMaterial(0,NightMat.Object);
    Night->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Night->SetCastShadow(false);
    Night->SetVisibility(false);
    Silver=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Silver"));
    Silver->SetupAttachment(RootComponent);
    Silver->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Silver->SetCastShadow(false);
    Silver->SetStaticMesh(Plane.Object);
    Silver->SetMaterial(0,Grain.Object);
    Silver->SetVisibility(false);
    PhotoTarget = CreateDefaultSubobject<UBoxComponent>(TEXT("PhotoTarget"));
    PhotoTarget->SetupAttachment(RootComponent);
    PhotoTarget->InitBoxExtent(FVector(13, 19, 2));
    PhotoTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PhotoTarget->SetCollisionResponseToAllChannels(ECR_Ignore);
    PhotoTarget->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> HintMaterial(
        TEXT("/Game/XianYing/Interactions/Darkroom/M_DarkroomTrayHint.M_DarkroomTrayHint"));
    GripHint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GripHint"));
    GripArrowUp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GripArrowUp"));
    GripArrowDown = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GripArrowDown"));
    for (UStaticMeshComponent* Mesh : { GripHint.Get(), GripArrowUp.Get(), GripArrowDown.Get() })
    {
        Mesh->SetupAttachment(TrayFrame);
        Mesh->SetStaticMesh(Mesh == GripHint ? Cube.Object : Cone.Object);
        Mesh->SetMaterial(0, HintMaterial.Object);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetVisibility(false);
    }
}

void ADarkroomPhotoInteraction::BeginPlay()
{
    Super::BeginPlay();
    Rest = TrayFrame->GetComponentTransform();
    UE_LOG(LogTemp,Display,TEXT("XYTray initial %s"),*Rest.ToString());
    // Production uses a separate, placed static mesh. Keep its original materials and transform.
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        UStaticMeshComponent* Red = It->GetStaticMeshComponent();
        if (!Red || !Red->GetStaticMesh() || Red->GetStaticMesh()->GetFName() != TEXT("SM_DevelopingTray_Red")
            || !Red->GetComponentLocation().Equals(Rest.GetLocation(), 2.0)) continue;
        Red->SetMobility(EComponentMobility::Movable);
        if (!Red->AttachToComponent(TrayFrame, FAttachmentTransformRules::KeepWorldTransform)) break;
        WaterMaterial = Water->CreateDynamicMaterialInstance(0);
        Water->SetVisibility(WaterMaterial != nullptr);
        bTrayReady = true;
        // Measure the real red tray in TrayFrame space; the rim, hinge and guide are placed from it.
        const FBox MeshBox = Red->GetStaticMesh()->GetBoundingBox();
        if (MeshBox.IsValid)
        {
            TrayBounds = MeshBox.TransformBy(Red->GetComponentTransform().GetRelativeTransform(TrayFrame->GetComponentTransform()));
        }
        UE_LOG(LogTemp, Display, TEXT("DarkroomTray bounds min=%s max=%s"), *TrayBounds.Min.ToCompactString(), *TrayBounds.Max.ToCompactString());
        UE_LOG(LogTemp, Display, TEXT("DarkroomTray bound water=%d"), int(WaterMaterial != nullptr));
        break;
    }
    ScannedPhotoCover->SetVisibility(false);
    PhotoHint->SetVisibility(false);
    RightRay->SetVisibility(false);
    LeftRay->SetVisibility(false);
    PhotoTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (IsValid(Tour))
    {
        Tour->OnTourArrived.AddUniqueDynamic(this, &ADarkroomPhotoInteraction::EnablePhotoInteraction);
    }
}

void ADarkroomPhotoInteraction::EnablePhotoInteraction()
{
    if (bEnabled)
    {
        return;
    }
    bEnabled = true;
    PhotoHint->SetVisibility(true);
    PhotoTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto ready"));
}

void ADarkroomPhotoInteraction::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    APlayerController* Player = UGameplayStatics::GetPlayerController(this, 0);
#if PLATFORM_ANDROID
    // This actor owns the VR interaction in this scene. Other maps keep their touch settings.
    if (Player && Player->IsLocalController() && PlayerWithoutTouchControls.Get() != Player)
    {
        Player->ActivateTouchInterface(nullptr);
        Player->SetVirtualJoystickVisibility(false);
        PlayerWithoutTouchControls = Player;
        UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto touch controls disabled"));
    }
#endif
    if (!bEnabled)
    {
        return;
    }
    if (MemoryTime>=0)
    {
        if (Player && Player->PlayerCameraManager) TickMemory(Player,DeltaSeconds);
        return;
    }
    if (DropTime >= 0)
    {
        DropTime += DeltaSeconds;
        const float Alpha = FMath::Clamp(DropTime / DropSeconds, 0.0f, 1.0f);
        Photo->SetWorldLocation(DropPoint->GetComponentLocation() + FVector::UpVector * DropHeight * (1 - Alpha * Alpha));
        if (Alpha >= 1)
        {
            DropTime = -1;
            UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto landed at %s"), *Photo->GetComponentLocation().ToCompactString());
            if (bTrayReady)
            {
                // Grip the rim that faces the player, judged in tray space against each half extent.
                if (Player && Player->PlayerCameraManager)
                {
                    const FVector Eye = Rest.InverseTransformPosition(Player->PlayerCameraManager->GetCameraLocation());
                    const FVector Rel = (Eye - TrayBounds.GetCenter()) / TrayBounds.GetExtent().ComponentMax(FVector(1));
                    GripAxis = FMath::Abs(Rel.X) >= FMath::Abs(Rel.Y) ? 0 : 1;
                    GripSign = Rel[GripAxis] >= 0 ? 1.f : -1.f;
                }
                UE_LOG(LogTemp, Display, TEXT("DarkroomTray grip edge axis=%d sign=%.0f"), GripAxis, GripSign);
                Photo->AttachToComponent(TrayFrame, FAttachmentTransformRules::KeepWorldTransform);
                PrintMaterial = PrintSurface->CreateDynamicMaterialInstance(0);
                if (PrintMaterial) PrintMaterial->SetScalarParameterValue(TEXT("LightGain"),1.f);
                PrintSurface->SetVisibility(PrintMaterial != nullptr);
                SloshSpeed = 8;
                Motion = 1;
            }
            OnPhotoLanded.Broadcast();
        }
        return;
    }
    if (Flow.Finished && !bTrayReady) return;

    HandSample Hands[2];
    if (GEngine && GEngine->XRSystem.IsValid() && GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*GetWorld()))
    {
        IXRTrackingSystem& XR = *GEngine->XRSystem;
        FTransform TourTrackingToWorld;
        FTransform WorldToTour;
        const FTransform* HandAlignment = nullptr;
        if (IsValid(Tour) && Tour->TryGetHandTrackingToWorld(TourTrackingToWorld))
        {
            // OpenXR returns world-space joints. Rebase them from Unreal's XR origin to the tour's hand rig.
            WorldToTour = XR.GetTrackingToWorldTransform().Inverse() * TourTrackingToWorld;
            HandAlignment = &WorldToTour;
        }
        Hands[0] = ReadHand(XR, this, EControllerHand::Right, bPinched[0], HandAlignment);
        Hands[1] = ReadHand(XR, this, EControllerHand::Left, bPinched[1], HandAlignment);
        if (!bReportedWaitingForHands && !Hands[0].bTracked && !Hands[1].bTracked)
        {
            UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto waiting for valid OpenXR hand joints"));
            bReportedWaitingForHands = true;
        }
        for (int32 Index = 0; Index < 2; ++Index)
        {
            if (bHadHandTracking[Index] != Hands[Index].bTracked)
            {
                bHadHandTracking[Index] = Hands[Index].bTracked;
                UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto %s hand tracking %s"),
                    Index == 0 ? TEXT("right") : TEXT("left"),
                    Hands[Index].bTracked ? TEXT("active") : TEXT("lost"));
            }
        }
    }
    else if ((bDesktopMousePreview || FParse::Param(FCommandLine::Get(),TEXT("XYTrayDesktop"))) && Player && Player->PlayerCameraManager)
    {
        Hands[0] = { Player->PlayerCameraManager->GetCameraLocation(),
            Player->PlayerCameraManager->GetCameraRotation().Vector(), true, true, Player->IsInputKeyDown(EKeys::LeftMouseButton) };
    }

#if WITH_EDITOR
    const bool Check = FParse::Param(FCommandLine::Get(), TEXT("XYTrayCheck"));
    if (Check && Player && Player->PlayerCameraManager)
    {
        PreviewTime += DeltaSeconds;
        const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
        const int32 TestHand = FParse::Param(FCommandLine::Get(), TEXT("XYLeft")) ? 1 : 0;
        Hands[0] = {};
        Hands[1] = {};
        // Reproduce a PICO 4 pinch near the upper arrow that missed the original grip volume.
        FVector Rim = TrayBounds.GetCenter();
        Rim[GripAxis] = RimOffset(GripAxis, GripSign) + GripSign * 14.f;
        Rim.Z = TrayBounds.Max.Z + 17.f + FMath::Clamp((PreviewTime - 1.6f) / 0.6f, 0.f, 1.f) * 3.f
            + 2.5f * FMath::Sin(FMath::Max(0.f, PreviewTime - 2.6f) * 4.5f);
        Hands[TestHand] = { Eye, (PhotoTarget->GetComponentLocation()-Eye).GetSafeNormal(), true, true,
            (PreviewTime > 0.3f && PreviewTime < 0.65f) || (PreviewTime > 1.35f && PreviewTime < 8.0f),
            Rest.TransformPosition(Rim), PreviewTime > 1.35f && PreviewTime < 8.0f ? 1.f : 100.f };
        if (TestHand == 1 && ((PreviewTime > 2.2f && PreviewTime < 2.3f) || PreviewTime > 8.f))
            Hands[TestHand] = {};
        if (PreviewTime >= .2f && PreviewTime-DeltaSeconds < .2f)
        {
            UE_LOG(LogTemp,Display,TEXT("XYTray eye %s"), *Eye.ToString());
            FScreenshotRequest::RequestScreenshot(false);
        }
        if (PreviewTime > 9.7f && (!FParse::Param(FCommandLine::Get(),TEXT("XYMemoryCheck")) || PreviewTime>14.f))
        {
            UE_LOG(LogTemp, Display, TEXT("DarkroomTray final landed=%d rest=%d hand=%d development=%.3f"),
                int(Flow.Finished),int(TrayFrame->GetComponentTransform().Equals(Rest,0.02)),Support,Development);
            UE_LOG(LogTemp,Display,TEXT("XYTray restored %s"),*TrayFrame->GetComponentTransform().ToString());
            FPlatformMisc::RequestExit(false);
        }
    }
#endif
    if (Flow.Finished)
    {
        const float Dt = FMath::Min(DeltaSeconds, 0.05f);
        const int32 Other = 1 - GripAxis;
        const float RimPos = RimOffset(GripAxis, GripSign);
        const float HingePos = RimOffset(GripAxis, -GripSign);
        const float Span = FMath::Max(1.f, FMath::Abs(RimPos - HingePos));
        const float AlongCenter = TrayBounds.GetCenter()[Other];
        const float Along = TrayBounds.GetExtent()[Other];
        const float RimTop = TrayBounds.Max.Z - TrayBounds.Min.Z;
        // X: outward distance from the grip rim, Y: position along the rim, Z: height above the tray base.
        const auto ToRim = [&](const FVector& World)
        {
            const FVector L = Rest.InverseTransformPosition(World);
            return FVector((L[GripAxis] - RimPos) * GripSign, L[Other] - AlongCenter, L.Z - TrayBounds.Min.Z);
        };
        const bool bPhotoInTray = PrintMaterial != nullptr && DropTime < 0;
        for (int32 I = 0; I < 2; ++I)
        {
            bPinched[I] = Hands[I].bPinched;
            const FVector E = ToRim(Hands[I].Pinch);
            // Pinching a rim in mid-air leaves a gap for its thickness, so the grip is looser than the photo pinch.
            // The grip volume covers the guide arrows and a small margin around them.
            const bool Near = Hands[I].bTracked && Hands[I].PinchGap < 4.f
                && FMath::Abs(E.X) < RimGripDepthTolerance && FMath::Abs(E.Y) < Along + 8.f
                && E.Z > -8.f && E.Z < RimTop + RimGripHeightAboveRim;
            GripSeconds[I] = bPhotoInTray && Support < 0 && Near ? GripSeconds[I] + Dt : 0;
            if (GripSeconds[I] >= 0.08f)
            {
                Support = I;
                GripStartZ = Hands[I].Pinch.Z - Lift;
                LostSeconds = 0;
                UE_LOG(LogTemp, Display, TEXT("DarkroomTray gripped hand=%d"), I);
            }
        }
        float TargetLift = 0;
        if (Support >= 0)
        {
            const HandSample& H = Hands[Support];
            const FVector E = ToRim(H.Pinch);
            const bool Held = H.bTracked && H.PinchGap < 6.f
                && FMath::Abs(E.X) < RimGripDepthTolerance + 6.f && FMath::Abs(E.Y) < Along + 12.f;
            LostSeconds = Held ? 0 : LostSeconds+Dt;
            if (LostSeconds > (H.bTracked ? 0.15f : 0.36f))
            {
                Support = -1;
                UE_LOG(LogTemp, Display, TEXT("DarkroomTray released"));
            }
            else
            {
                TargetLift = Held ? FMath::Clamp(float(H.Pinch.Z - GripStartZ), 0.f, MaxGripLift) : Lift;
            }
        }
        bool bGripping = Support >= 0 && LostSeconds == 0;
#if WITH_EDITOR
        if (!Check && Player && Player->IsInputKeyDown(EKeys::RightMouseButton))
        {
            bGripping = true;
            TargetLift = Player->IsInputKeyDown(EKeys::Up) ? MaxGripLift : (Player->IsInputKeyDown(EKeys::Down) ? 0.f : 3.f);
        }
#endif
        const float Old = Lift;
        Lift = FMath::FInterpTo(Lift,TargetLift,Dt,14);
        // Require alternating strokes of the gripped rim. A still hand, release or re-grab cannot advance the print.
        if (!bGripping)
        {
            StrokeDirection = 0;
            StrokeEdge = Lift;
        }
        else
        {
            if (StrokeDirection > 0) StrokeEdge = FMath::Max(StrokeEdge, Lift);
            if (StrokeDirection < 0) StrokeEdge = FMath::Min(StrokeEdge, Lift);
            if (FMath::Abs(Lift-StrokeEdge) >= StrokeCm)
            {
                const int32 Direction = Lift > StrokeEdge ? 1 : -1;
                if (StrokeDirection && Direction != StrokeDirection && DevelopedTarget < 1.f)
                {
                    DevelopedTarget = FMath::Min(1.f, DevelopedTarget + 0.166667f);
                    UE_LOG(LogTemp, Display, TEXT("DarkroomDeveloper stroke target=%.3f"), DevelopedTarget);
                }
                StrokeEdge = Lift;
                StrokeDirection = Direction;
            }
        }
        if (PrintMaterial && Development < DevelopedTarget && bGripping)
        {
            Development = FMath::FInterpConstantTo(Development,DevelopedTarget,Dt,0.34f);
            PrintMaterial->SetScalarParameterValue(TEXT("Development"),Development);
        }
        // Hinge on the opposite bottom edge: only the gripped rim rises, the far rim stays on the table.
        FVector RimLocal(0, 0, TrayBounds.Min.Z);
        RimLocal[GripAxis] = RimPos;
        RimLocal[Other] = AlongCenter;
        FVector HingeLocal = RimLocal;
        HingeLocal[GripAxis] = HingePos;
        FVector OutLocal = FVector::ZeroVector;
        OutLocal[GripAxis] = GripSign;
        const float Angle = FMath::Asin(FMath::Clamp(Lift / Span, 0.f, 1.f));
        const FVector Hinge = Rest.TransformPosition(HingeLocal);
        const FVector Out = Rest.TransformVectorNoScale(OutLocal);
        const FQuat Tilt(FVector::CrossProduct(Out, FVector::UpVector).GetSafeNormal(), Angle);
        TrayFrame->SetWorldLocationAndRotation(Hinge + Tilt.RotateVector(Rest.GetLocation() - Hinge),
            Tilt * Rest.GetRotation());
        SloshSpeed += (Lift-Old)*4;
        SloshSpeed -= (95*Slosh + 6*SloshSpeed)*Dt;
        Slosh = FMath::Clamp(Slosh+SloshSpeed*Dt,-1.f,1.f);
        Motion = FMath::Max(FMath::Abs(Slosh), Motion*FMath::Exp(-3.f*Dt));
        // The liquid stays roughly level while the tray tilts under it.
        const FQuat LocalTilt(FVector::CrossProduct(OutLocal, FVector::UpVector), -Angle * 0.85f);
        Water->SetRelativeRotation(LocalTilt * FRotator(Slosh*0.9f,0,0).Quaternion());
        if (WaterMaterial) WaterMaterial->SetScalarParameterValue(TEXT("Ripple"),Motion);

        // Guide: a pulsing strip on the grip rim with bobbing up/down arrows, until the print is done.
        const bool bShowHint = bPhotoInTray && !bGripping && Development < 0.999f;
        if (bShowHint && int32(HintTime) != int32(HintTime + Dt))
        {
            // Once a second while waiting for a grip: where each tracked hand is relative to the grip rim.
            for (int32 I = 0; I < 2; ++I)
            {
                if (!Hands[I].bTracked) continue;
                const FVector E = ToRim(Hands[I].Pinch);
                UE_LOG(LogTemp, Display, TEXT("DarkroomTray probe hand=%d out=%.1f along=%.1f/%.1f up=%.1f gap=%.1f"),
                    I, E.X, E.Y, Along, E.Z, Hands[I].PinchGap);
            }
        }
        HintTime = bShowHint ? HintTime + Dt : 0;
        for (UStaticMeshComponent* Mesh : { GripHint.Get(), GripArrowUp.Get(), GripArrowDown.Get() })
        {
            Mesh->SetVisibility(bShowHint);
        }
        if (bShowHint)
        {
            const float Pulse = 1.f + 0.35f * FMath::Sin(HintTime * 5.f);
            FVector StripScale(0.012f * Pulse, 0.012f * Pulse, 0.006f * Pulse);
            StripScale[Other] = Along * 1.7f / 100.f;
            GripHint->SetRelativeLocationAndRotation(RimLocal + FVector(0, 0, RimTop + 0.6f), FRotator::ZeroRotator);
            GripHint->SetRelativeScale3D(StripScale);
            const FVector ArrowBase = RimLocal + OutLocal * 4.f;
            const float Bob = 1.5f * FMath::Sin(HintTime * 4.f);
            GripArrowUp->SetRelativeLocationAndRotation(ArrowBase + FVector(0, 0, RimTop + 17.f + Bob), FRotator::ZeroRotator);
            GripArrowDown->SetRelativeLocationAndRotation(ArrowBase + FVector(0, 0, RimTop + 9.f + Bob), FRotator(0, 0, 180));
            GripArrowUp->SetRelativeScale3D(FVector(0.04f, 0.04f, 0.04f));
            GripArrowDown->SetRelativeScale3D(FVector(0.04f, 0.04f, 0.04f));
        }
#if WITH_EDITOR
        if (Check && (int32(PreviewTime*4)!=int32((PreviewTime-DeltaSeconds)*4)))
        {
            UE_LOG(LogTemp,Display,TEXT("XYTray t=%.2f lift=%.2f angle=%.2f far=%.2f near=%.2f stage=%.3f hint=%d"),PreviewTime,Lift,
                FMath::RadiansToDegrees(Angle),TrayFrame->GetComponentTransform().TransformPosition(HingeLocal).Z-Hinge.Z,
                TrayFrame->GetComponentTransform().TransformPosition(RimLocal).Z-Rest.TransformPosition(RimLocal).Z,
                Development,int(bShowHint));
            if (int32(PreviewTime*4)==5 || int32(PreviewTime*4)==19 || int32(PreviewTime*4)==31 || int32(PreviewTime*4)==37)
                FScreenshotRequest::RequestScreenshot(false);
        }
#endif
        const bool Settled = bPhotoInTray && Development >= .9999f && !bGripping && Support<0 && Lift<.02f
            && TrayFrame->GetComponentTransform().Equals(Rest,.025);
        RestTime = Settled ? RestTime+Dt : 0.f;
        bool AllowMemory = true;
#if WITH_EDITOR
        AllowMemory = !Check || FParse::Param(FCommandLine::Get(),TEXT("XYMemoryCheck"));
#endif
        if (AllowMemory && !bMemoryUnavailable && RestTime>.45f && Player && Player->PlayerCameraManager)
            BeginMemory(Player);
        return;
    }

    bool Aimed[2] = {};
    UStaticMeshComponent* Rays[] = { RightRay, LeftRay };
    FCollisionQueryParams Query;
    if (Player && Player->GetPawn())
    {
        Query.AddIgnoredActor(Player->GetPawn());
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const HandSample& Hand = Hands[Index];
        const bool bCanAim = Hand.bTracked && Hand.bPointing;
        FVector End = Hand.Start + Hand.Direction * RayLength;
        FHitResult Hit;
        const bool bHit = bCanAim && GetWorld()->LineTraceSingleByChannel(Hit, Hand.Start, End, ECC_Visibility, Query);
        if (bHit)
        {
            End = Hit.ImpactPoint;
        }
        // Preserve a recent hit briefly as the index finger curls into a pinch.
        AimMemory[Index] = !Hand.bTracked ? 0.0f
            : (bHit && Hit.GetComponent() == PhotoTarget ? 0.14f : FMath::Max(0.0f, AimMemory[Index] - DeltaSeconds));
        Aimed[Index] = AimMemory[Index] > 0;
        bPinched[Index] = Hand.bPinched;
        DrawRayMesh(*Rays[Index], Hand.Start, End, bCanAim && !Flow.Finished && Flow.Holder < 0 && !Hand.bPinched);
    }

    switch (Flow.Update(Hands[0].bTracked, Aimed[0], Hands[0].bPinched,
        Hands[1].bTracked, Aimed[1], Hands[1].bPinched))
    {
    case PhotoAction::Hide:
        Photo->SetVisibility(false);
        ScannedPhotoCover->SetVisibility(ScannedPhotoCover->GetStaticMesh() != nullptr);
        PhotoHint->SetVisibility(false);
        PhotoTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        LeftRay->SetVisibility(false);
        RightRay->SetVisibility(false);
        if (IsValid(Tour))
        {
            Tour->SetTrayHintVisible(false);
        }
        UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto pinched"));
        break;
    case PhotoAction::Drop:
        Photo->SetWorldLocationAndRotation(DropPoint->GetComponentLocation() + FVector::UpVector * DropHeight,
            DropPoint->GetComponentRotation());
        Photo->SetVisibility(true);
        DropTime = 0;
        UE_LOG(LogTemp, Display, TEXT("DarkroomPhoto released"));
        break;
    default:
        break;
    }
}
