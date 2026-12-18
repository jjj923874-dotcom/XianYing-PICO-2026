#include "MemoryArrival.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "XYFinderMark.h"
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
constexpr float FinderDistance = 120.f;
const FName ViewfinderCameraTag(TEXT("OldHouseViewfinder"));
const FString LivingRoomMap(TEXT("living_room"));
const FString GardenMap(TEXT("garden"));
}

UFinderRimLayer::UFinderRimLayer()
{
    StereoLayerType = SLT_FaceLocked;
    // Caption pixels change in place, so OpenXR needs a reusable swapchain.
    bLiveTexture = true;
}

AMemoryArrival::AMemoryArrival()
{
    Lens=CreateDefaultSubobject<UCameraComponent>(TEXT("MemoryLens"));
    RootComponent=Lens;

    FinderRim = CreateDefaultSubobject<UFinderRimLayer>(TEXT("FinderRim"));
    FinderRim->SetupAttachment(Lens);
    FinderRim->SetVisibility(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glass(
        TEXT("/Game/XianYing/Interactions/Darkroom/Props/M_FinderGlass.M_FinderGlass"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Bridge(
        TEXT("/Game/XianYing/Audio/B02Final/B01_Garden_Bridge.B01_Garden_Bridge"));
    GardenBridge = Bridge.Object;
    FinderGlass = CreateDefaultSubobject<UFinderGlassPlane>(TEXT("FinderGlass"));
    FinderGlass->SetupAttachment(Lens);
    FinderGlass->SetStaticMesh(Plane.Object);
    FinderGlass->SetMaterial(0, Glass.Object);
    FinderGlass->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FinderGlass->SetCastShadow(false);
    FinderGlass->SetVisibility(false);
    FinderGlass->SetBoundsScale(2.f);
    FinderGlass->bNeverDistanceCull = true;
    FinderGlass->SetTranslucentSortPriority(22);
}

void AMemoryArrival::Enter(UWorld* World)
{
    if (!World) return;
    auto* PC=World->GetFirstPlayerController();
    if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager) return;
    for (TActorIterator<AMemoryArrival> Existing(World); Existing; ++Existing)
        if (IsValid(*Existing)) return;

    const FString MapName = UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetOutermost()->GetName()));
    const bool bLivingRoom = MapName == LivingRoomMap;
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
    if (UMaterialInstanceDynamic* Frame = Shot->FinderGlass->CreateDynamicMaterialInstance(0))
    {
        Frame->SetScalarParameterValue(TEXT("Show"), 1.f);
        Frame->SetScalarParameterValue(TEXT("Stage"), 3.f);
        Frame->SetScalarParameterValue(TEXT("Glow"), 0.f);
        Frame->SetScalarParameterValue(TEXT("Power"), 1.f);
        Frame->SetScalarParameterValue(TEXT("Pulse"), 0.f);
        Frame->SetScalarParameterValue(TEXT("ClockSec"), 0.f);
        Shot->FinderGlass->SetVisibility(true);
        UE_LOG(LogTemp, Display, TEXT("Old house viewfinder ready in %s"), *MapName);
    }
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
        FQuat Head=FQuat::Identity; FVector Ignored;
        const bool Valid=GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId,Head,Ignored);
        const FQuat Offset=Head15.Update(Head,Valid);
        View.Rotation=(View.Rotation.Quaternion()*Offset).Rotator();
        if (auto Stereo = GEngine->XRSystem->GetXRCamera()){
            Stereo->UseImplicitHMDPosition(true);
            Stereo->SetupLateUpdate(Lens->GetComponentTransform(),Lens,true);
        }
    }
    else if(Head15.Initialized) View.Rotation=(View.Rotation.Quaternion()*Head15.Held.Quaternion()).Rotator();
    UpdateViewfinder(View, bVR);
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

void AMemoryArrival::UpdateViewfinder(const FMinimalViewInfo& View, bool bVR)
{
    if (!FinderGlass->IsVisible()) return;

    const FVector Forward = View.Rotation.Vector();
    const FVector Right = View.Rotation.Quaternion().GetRightVector();
    const FQuat Facing = FRotationMatrix::MakeFromXZ(Right, -Forward).ToQuat();
    const float Side = bVR ? ViewfinderWidth() * .01f
        : 2.4f * FMath::Tan(FMath::DegreesToRadians(View.FOV * .5f)) * .454f * XYFinderMark::ApertureScale;

    FinderGlass->SetWorldTransform(FTransform(Facing, View.Location + Forward * FinderDistance,
        FVector(Side * 4.f, Side * 4.f, 1.f)));
    UpdateCaptions(View,Side);

    if (!FocusMark) InitFocusMark();
    if(FocusMark){
        FocusMark->SetVisibility(!(ShutterUnlock>0 && LastSequenceSeconds>=ShutterUnlock && !bPhotoTaken));
        const double Depth=111.;
        const double Width=Side*100.*Depth/FinderDistance;
        FocusMark->SetWorldTransform(FTransform(View.Rotation.Quaternion(),View.Location+Forward*Depth,FVector(1.,Width,Width)));
    }
}

void AMemoryArrival::InitFocusMark(){
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/XianYing/Cinematics/VR45/M_Story.M_Story"));
    if(!Base)return;
    FocusMark=NewObject<UProceduralMeshComponent>(this);
    FocusMark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FocusMark->SetCastShadow(false);
    FocusMark->RegisterComponent();
    TArray<FVector> V; TArray<int32> I; TArray<FColor> C;
    XYFinderMark::Append(0.,1.,V,I,C);
    FocusMark->CreateMeshSection(0,V,I,{}, {},C,{},false);
    auto* Mat=FocusMark->CreateDynamicMaterialInstance(0,Base);
    TArray<uint8> Data;Data.Init(255,64);
    auto* White=UTexture2D::CreateTransient(4,4,PF_B8G8R8A8,NAME_None,TConstArrayView64<uint8>(Data.GetData(),64));
    White->UpdateResource();
    Mat->SetTextureParameterValue(TEXT("Picture"),White);
    Mat->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);
}
void AMemoryArrival::EndPlay(const EEndPlayReason::Type Reason)
{
    if (DidDisable) UGameplayStatics::SetSubtitlesEnabled(bSavedSubtitles);
    Super::EndPlay(Reason);
}

void AMemoryArrival::UpdateCaptions(const FMinimalViewInfo& View,float Side)
{
    const bool Prompt=ShutterUnlock>0 && LastSequenceSeconds>=ShutterUnlock && !bPhotoTaken;
    auto* CaptionPlane=Words.Show(this,bGardenPerformance?TEXT("B02"):TEXT("B01"),LastSequenceSeconds,View,FinderDistance,FinderRim,ViewfinderWidth(),Prompt);
    if(!CaptionPlane)return;
    if(!DidDisable){
        DidDisable=true;
        bSavedSubtitles=UGameplayStatics::AreSubtitlesEnabled();
        UGameplayStatics::SetSubtitlesEnabled(false);
    }
    constexpr double Depth=FinderDistance;
    const double Width=Side*100.*Depth/FinderDistance;

    if(Prompt && !PhotoHint15){
        PhotoHint15=NewObject<UProceduralMeshComponent>(this);
        PhotoHint15->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        PhotoHint15->SetTranslucentSortPriority(32759);
        PhotoHint15->SetCastShadow(false);PhotoHint15->RegisterComponent();
        PhotoHint15->SetMaterial(0,CaptionPlane->GetMaterial(0));
        const auto& Cue=Words.Captions.Last();
        const double Half=Cue.Width/1920., Height=(Cue.Bottom-Cue.Top)/960.;
        const double Top=(Cue.Top+.5)/Words.AtlasHeight, Bottom=(Cue.Bottom-.5)/Words.AtlasHeight;
        TArray<FVector> Pos={{0,-Half,Height*.5},{0,Half,Height*.5},{0,Half,-Height*.5},{0,-Half,-Height*.5}};
        TArray<FVector2D> UVs={{.5-Half,Top},{.5+Half,Top},{.5+Half,Bottom},{.5-Half,Bottom}};
        PhotoHint15->CreateMeshSection(0,Pos,{0,1,2,0,2,3},{},UVs,{FColor::White,FColor::White,FColor::White,FColor::White},{},false);
        UE_LOG(LogTemp,Display,TEXT("XY15 photo hint"));
#if WITH_EDITOR
        if(FParse::Param(FCommandLine::Get(),TEXT("XYNoPress"))) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/(bGardenPerformance?TEXT("HintGarden.png"):TEXT("HintLiving.png")),false,false);
#endif
    }
    if(PhotoHint15){
        if(bPhotoTaken && PhotoHint15->IsVisible()) UE_LOG(LogTemp,Display,TEXT("XY18 prompt cleared on shutter"));
        PhotoHint15->SetVisibility(Prompt && !Words.InXR);
        PhotoHint15->SetWorldTransform(FTransform(View.Rotation.Quaternion(),View.Location+View.Rotation.RotateVector(FVector(Depth,0,0)),FVector(1,.72*Width,.72*Width)));
    }
}
