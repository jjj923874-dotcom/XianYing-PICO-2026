#include "MemoryArrival.h"
#include "ProceduralMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraActor.h"
#include "TimerManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "IXRTrackingSystem.h"
#include "IXRCamera.h"
#include "UnrealClient.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"

namespace
{
const FName ViewfinderCameraTag(TEXT("OldHouseViewfinder"));
const FString LivingRoomShortName(TEXT("living_room"));
const FString GardenMap(TEXT("garden"));
}

AMemoryArrival::AMemoryArrival()
{
    Lens = CreateDefaultSubobject<UCameraComponent>(TEXT("MemoryLens"));
    RootComponent = Lens;
    static ConstructorHelpers::FObjectFinder<USoundBase> Bridge(
        TEXT("/Game/XianYing/Audio/B02Final/B01_Garden_Bridge.B01_Garden_Bridge"));
    GardenBridge = Bridge.Object;
}

void AMemoryArrival::Enter(UWorld* World)
{
    if (!World) return;
    auto* PC=World->GetFirstPlayerController();
    if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager) return;
    for (TActorIterator<AMemoryArrival> Existing(World); Existing; ++Existing)
        if (IsValid(*Existing)) return;

    const FString MapName = UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetOutermost()->GetName()));
    const bool bLivingRoom = MapName == LivingRoomShortName;
    ACameraActor* Source = nullptr;
    for (TActorIterator<ACameraActor> It(World); It; ++It)
    {
        if (!It->ActorHasTag(ViewfinderCameraTag) || It->GetOwner()) continue;
        if (Source)
        {
            UE_LOG(LogTemp, Warning, TEXT("Place a single OldHouseViewfinder camera in %s"), *MapName);
            return;
        }
        Source = *It;
    }

    // Older versions of the living room did not have an explicit camera tag.
    if (!Source && bLivingRoom)
    {
        Source = Cast<ACameraActor>(PC->GetViewTarget());
        if (!Source || Source->GetOwner())
        {
            Source = nullptr;
            for (TActorIterator<ACameraActor> It(World); It; ++It)
                if (!It->GetOwner()) { Source=*It; break; }
        }
    }
    if (!Source) return;
    auto* Shot=World->SpawnActor<AMemoryArrival>(Source->GetActorLocation(),Source->GetActorRotation());
    if (!Shot) return;
    Shot->StartSeconds=World->GetTimeSeconds();
    Shot->bPlayLivingRoomArrival = bLivingRoom;
    auto* C=Shot->Lens.Get();
    C->bLockToHmd=false;
    C->bConstrainAspectRatio=false;
    C->SetFieldOfView(Source->GetCameraComponent()->FieldOfView);
    C->PostProcessSettings=Source->GetCameraComponent()->PostProcessSettings;
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetViewTarget(Shot);
    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Shot,[PC,Shot](){
        if (IsValid(PC)) PC->SetViewTarget(Shot);
    }));
    if (bLivingRoom)
    {
        PC->PlayerCameraManager->StartCameraFade(1,0,1.2f,FLinearColor::Black,false,false);
        Shot->StartLivingRoomPerformance(PC);
    }
    else if (MapName == GardenMap)
    {
        Shot->StartGardenPerformance(PC);
    }
    UE_LOG(LogTemp,Display,TEXT("XYMemory arrived %s"),*Shot->GetActorLocation().ToString());
}

void AMemoryArrival::CalcCamera(float Dt,FMinimalViewInfo& View)
{
    if (bGardenPerformance)
        UpdateGardenPerformance();
    else
        UpdateLivingRoomPerformance();
    Lens->GetCameraView(Dt,View);
    const bool bVR = GEngine && GEngine->XRSystem.IsValid()
        && GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*GetWorld());
    if (bVR)
    {
        // Apply rotation relative to the authored shot, never add head translation.
        FQuat Head; FVector Ignored;
        if(GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId,Head,Ignored)){
            const FRotator Raw=Head.Rotator().GetNormalized();
            const FRotator Offset(FMath::Clamp(Raw.Pitch,-18.,18.),FMath::Clamp(Raw.Yaw,-18.,18.),FMath::Clamp(Raw.Roll,-18.,18.));
            View.Rotation=(View.Rotation.Quaternion()*Offset.Quaternion()).Rotator();
        }
        if (auto Stereo = GEngine->XRSystem->GetXRCamera())
            Stereo->UseImplicitHMDPosition(true);
    }
    if(FilmCount && bVR){
        const double Side=ViewfinderWidth()*.37;
        FilmCount->SetWorldLocationAndRotation(View.Location+View.Rotation.RotateVector(FVector(105,Side,-Side)),View.Rotation.Quaternion()*FRotator(0,180,0).Quaternion());
    }
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("XYNoPress")) && PerformanceCaptureIndex==0 && LastSequenceSeconds>5.){
        PerformanceCaptureIndex++;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / (bGardenPerformance?TEXT("Garden11.png"):TEXT("Living11.png")),false,false);
    }
#endif

    const float T=GetWorld()->GetTimeSeconds()-StartSeconds;
    if (bPlayLivingRoomArrival && T<3.4f)
    {
        auto& PP=View.PostProcessSettings;
        PP.bOverride_ColorSaturation=true;
        PP.ColorSaturation=FVector4(1,1,1,FMath::SmoothStep(.95f,3.4f,T));
        View.PostProcessBlendWeight=1;
    }
    else if (!bFinished)
    {
        bFinished=true;
        UE_LOG(LogTemp,Display,TEXT("XYMemory complete"));
    }
#if WITH_EDITOR
    const TCHAR* CommandLine = FCommandLine::Get();
    const bool bOldHouseRender = FParse::Param(CommandLine, TEXT("XYOldHouseFinalRender"));
    const bool bGardenRender = bGardenPerformance && FParse::Param(CommandLine, TEXT("XYB02FinalRender"));
    const bool bLivingRoomRender = !bGardenPerformance && FParse::Param(CommandLine, TEXT("XYB01FinalRender"));
    if (PerformanceEnd > 0 && (bOldHouseRender || bGardenRender || bLivingRoomRender))
    {
        static const int32 FirstRenderFrame = []
        {
            int32 Frame = 0;
            FParse::Value(FCommandLine::Get(), TEXT("XYB01FirstFrame="), Frame);
            return FMath::Clamp(Frame, 0, TNumericLimits<int32>::Max() - 2);
        }();
        static const int32 StopRenderFrame = []
        {
            int32 Frame = TNumericLimits<int32>::Max();
            FParse::Value(FCommandLine::Get(), TEXT("XYB01StopFrame="), Frame);
            return FMath::Max(Frame, FirstRenderFrame + 1);
        }();
        const int32 RenderFrame = FirstRenderFrame + PerformanceCaptureIndex;
        const double RenderEnd = FMath::Min(PerformanceEnd, StopRenderFrame / 24.);
        if (T + .002f >= RenderFrame / 24. && RenderFrame / 24. < RenderEnd)
        {
            const TCHAR* Chapter = bGardenPerformance ? TEXT("B02") : TEXT("B01");
            const FString Name = bOldHouseRender
                ? FString::Printf(TEXT("OldHouse_FinalFrames/%s/Frame_%05d.png"), Chapter, RenderFrame)
                : FString::Printf(TEXT("%s_FinalFrames/Frame_%05d.png"), Chapter, RenderFrame);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
            ++PerformanceCaptureIndex;
        }
        if (T > RenderEnd + .15f && (!bOldHouseRender || bGardenPerformance))
            FPlatformMisc::RequestExit(false);
    }
    else if (PerformanceEnd > 0 && FParse::Param(CommandLine, TEXT("XYB01ToB02Check")))
    {
        if (!bGardenPerformance)
        {
            const double CaptureStart = PhotoOutro - 2.85;
            if (T + .002f >= CaptureStart + PerformanceCaptureIndex / 24.)
            {
                const FString Name = FString::Printf(TEXT("B01ToB02_Frames/Frame_%05d.png"), PerformanceCaptureIndex++);
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
            }
        }
        else
        {
            if (!bFinderCaptured && T >= 2.25f)
            {
                bFinderCaptured = true;
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("B01ToB02_Garden.png"), false, false);
            }
            if (T > 4.f) FPlatformMisc::RequestExit(false);
        }
    }
    else if (bGardenPerformance && FParse::Param(CommandLine, TEXT("XYB02FinalCheck")))
    {
        static constexpr float Shots[] = { 2.25f, 3.05f, 7.1f, 10.6f, 23.f, 43.f, 46.1f, 51.1f, 53.8f,
            57.35f, 58.f, 58.8f, 69.6f };
        if (PerformanceCaptureIndex < UE_ARRAY_COUNT(Shots) && T >= Shots[PerformanceCaptureIndex])
        {
            const FString Name = FString::Printf(TEXT("B02_FinalCheck_%02d.png"), PerformanceCaptureIndex++);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
        }
        if (T > PerformanceEnd + .15f) FPlatformMisc::RequestExit(false);
    }
    else if (PerformanceEnd > 0 && FParse::Param(CommandLine, TEXT("XYB01FinalCheck")))
    {
        static constexpr float Shots[] = { 3.6f, 6.3f, 35.55f, 36.30f, 36.95f, 37.7f, 38.25f, 39.8f, 41.f,
            44.78f, 45.15f, 53.8f, 81.15f, 89.45f, 100.99f, 107.55f, 108.94f };
        if (PerformanceCaptureIndex < UE_ARRAY_COUNT(Shots) && T >= Shots[PerformanceCaptureIndex])
        {
            const FString Name = FString::Printf(TEXT("B01_FinalCheck_%02d.png"), PerformanceCaptureIndex++);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
        }
        if (T > 110.f) FPlatformMisc::RequestExit(false);
    }
    else if (FParse::Param(CommandLine, TEXT("XYB01Check")))
    {
        static constexpr float Shots[] = { 2.f, 6.1f, 10.8f, 19.2f, 26.f, 36.8f, 39.5f, 43.1f };
        if (PerformanceCaptureIndex < UE_ARRAY_COUNT(Shots) && T >= Shots[PerformanceCaptureIndex])
        {
            const FString Name = FString::Printf(TEXT("B01_01_Check_%02d.png"), PerformanceCaptureIndex++);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
        }
        if (T > 43.5f) FPlatformMisc::RequestExit(false);
    }
    else if (FParse::Param(CommandLine, TEXT("XYB01Render")))
    {
        // Run with a fixed 30 Hz game step. Capture at 15 Hz for the review movie.
        if (PerformanceCaptureIndex < 649 && T + .001f >= PerformanceCaptureIndex / 15.f)
        {
            const FString Name = FString::Printf(TEXT("B01_01_Frames/Frame_%04d.png"), PerformanceCaptureIndex++);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, false, false);
        }
        if (PerformanceCaptureIndex == 649 && T > 43.28f) FPlatformMisc::RequestExit(false);
    }
    else if (FParse::Param(CommandLine,TEXT("XYMemoryCheck")) && !FParse::Param(CommandLine,TEXT("XYFiveCheck")))
    {
        if (!bCaptured && T>1.22f && T<3.4f) { bCaptured=true; FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ArrivalBW.png"),false,false); }
        if (bCaptured && T>3.6f) { bCaptured=false; FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("ArrivalColor.png"),false,false); }
        if (!bFinderCaptured && T > 3.72f)
        {
            bFinderCaptured = true;
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("LivingRoomFinder.png"), false, false);
        }
        if (T > 4.2f) FPlatformMisc::RequestExit(false);
    }
#endif
}
