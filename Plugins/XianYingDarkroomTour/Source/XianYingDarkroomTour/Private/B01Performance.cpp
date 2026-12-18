#include "MemoryArrival.h"
#include "ProceduralMeshComponent.h"
#include "XYFinderMark.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Engine/Engine.h"
#include "IXRTrackingSystem.h"
#include "HeadMountedDisplayTypes.h"
#include "Kismet/GameplayStatics.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MovieScene.h"
#include "UObject/UObjectGlobals.h"

namespace
{
const FString GardenLevel(TEXT("/Game/XianYing/Maps/Production/garden"));
}

double AMemoryArrival::SequenceCue(const ULevelSequence* Sequence, const TCHAR* Label)
{
    const UMovieScene* Scene = Sequence->GetMovieScene();
    const FMovieSceneMarkedFrame* Marker = Scene->GetMarkedFrames().FindByPredicate(
        [Label](const FMovieSceneMarkedFrame& Frame) { return Frame.Label == Label; });
    return Marker ? Scene->GetTickResolution().AsSeconds(FFrameTime(Marker->FrameNumber)) : 0.;
}

bool AMemoryArrival::ReadPhotoInput(APlayerController* Player)
{
    static const FKey PicoTrigger(TEXT("PICO_Right_Trigger_Click"));
    static const FKey PicoAxis(TEXT("PICO_Right_Trigger_Axis"));
    const float Analog=Player->GetInputAnalogKeyState(PicoAxis);
    const bool TriggerEdge=!TriggerHeld && Analog>.65f;
    if(Analog<.35f)TriggerHeld=false;
    if(TriggerEdge)TriggerHeld=true;
    bool PinchEdge=false;
    if(GEngine && GEngine->XRSystem.IsValid()){
        FXRHandTrackingState Hand;
        GEngine->XRSystem->GetHandTrackingState(Player,EXRSpaceType::UnrealWorldSpace,EControllerHand::Right,Hand);
        if(Hand.bValid && Hand.TrackingStatus==ETrackingStatus::Tracked && Hand.HandKeyLocations.Num()>=EHandKeypointCount){
            const double Gap=FVector::Dist(Hand.HandKeyLocations[int32(EHandKeypoint::IndexTip)],Hand.HandKeyLocations[int32(EHandKeypoint::ThumbTip)]);
            PinchEdge=!bPinchHeld && Gap<2.5;
            if(Gap>3.5)bPinchHeld=false;
            if(PinchEdge)bPinchHeld=true;
        }
    }
    return PinchEdge || Player->WasInputKeyJustPressed(EKeys::LeftMouseButton) ||
        Player->WasInputKeyJustPressed(EKeys::SpaceBar) ||
        Player->WasInputKeyJustPressed(PicoTrigger) ||
        TriggerEdge ||
        Player->WasInputKeyJustPressed(EKeys::OculusTouch_Right_Trigger_Click);
}

void AMemoryArrival::StartLivingRoomPerformance(APlayerController* Player)
{
    for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
        if (It->ActorHasTag(TEXT("B01_WideView"))) WideCamera = *It;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        if (It->ActorHasTag(TEXT("B01_Television"))) TelevisionScreen = *It;
    for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("B01_Production"))) continue;
        ULevelSequencePlayer* PlayerSequence = It->GetSequencePlayer();
        const ULevelSequence* Sequence = It->GetSequence();
        if (!PlayerSequence || !Sequence || !WideCamera.IsValid() || !TelevisionScreen.IsValid())
            return;

        BlackIn = SequenceCue(Sequence, TEXT("B01_BLACK_IN"));
        WideReveal = SequenceCue(Sequence, TEXT("B01_WIDE_REVEAL"));
        TelevisionReveal = SequenceCue(Sequence, TEXT("B01_TV_ON"));
        if (TelevisionReveal == 0.)
            TelevisionReveal = WideReveal;
        ShutterUnlock = SequenceCue(Sequence, TEXT("B01_SHUTTER_UNLOCK"));
        ShutterGate = SequenceCue(Sequence, TEXT("B01_SHUTTER_GATE"));
        ShutterFrame = SequenceCue(Sequence, TEXT("B01_SHUTTER_FRAME"));
        PhotoOutro = SequenceCue(Sequence, TEXT("B01_PHOTO_OUTRO"));
        PerformanceEnd = SequenceCue(Sequence, TEXT("B01_END"));
        if (!(0 < BlackIn && BlackIn < WideReveal && WideReveal <= TelevisionReveal && TelevisionReveal < ShutterUnlock &&
              ShutterUnlock < ShutterGate && ShutterGate < ShutterFrame &&
              ShutterFrame < PhotoOutro && PhotoOutro < PerformanceEnd))
        {
            PerformanceEnd = 0.;
            UE_LOG(LogTemp, Error, TEXT("B01 sequence cues are incomplete or out of order"));
            return;
        }

        FilmCount = NewObject<UTextRenderComponent>(this);
        FilmCount->SetupAttachment(Lens);
        FilmCount->SetRelativeLocation(FVector(105, 75, -69));
        FilmCount->SetRelativeRotation(FRotator(0, 180, 0));
        FilmCount->SetHorizontalAlignment(EHTA_Center);
        FilmCount->SetWorldSize(5.0f);
        FilmCount->SetTextRenderColor(FColor(255, 235, 202));
        FilmCount->SetText(FText::FromString(TEXT("2")));
        FilmCount->SetVisibility(false);
        FilmCount->RegisterComponent();

        PerformanceController = Player;
        PerformancePlayer = PlayerSequence;
        TelevisionScreen->SetActorHiddenInGame(true);
        PlayerSequence->Play();
        UE_LOG(LogTemp, Display, TEXT("B01 production sequence started (%.3f seconds)"), PerformanceEnd);
        return;
    }
}

float AMemoryArrival::ViewfinderWidth() const
{
    return (bWideShot ? 204.f : 109.f)*XYFinderMark::ApertureScale;
}

void AMemoryArrival::UpdateLivingRoomPerformance()
{
    ULevelSequencePlayer* Sequence = PerformancePlayer.Get();
    APlayerController* Controller = PerformanceController.Get();
    if (!Sequence || !Controller || !Controller->PlayerCameraManager) return;

    const double RawSeconds = Sequence->GetCurrentTime().AsSeconds();
    const bool Ended = bPhotoTaken && LastSequenceSeconds >= PhotoOutro && !Sequence->IsPlaying() && !Sequence->IsPaused();
    const double Time = Ended ? PerformanceEnd : RawSeconds;
    LastSequenceSeconds = Time;
    const double Cut = WideReveal - .20;
    if (!bWideShot && Time >= Cut && WideCamera.IsValid())
    {
        bWideShot = true;
        Lens->SetWorldLocationAndRotation(WideCamera->GetActorLocation(), WideCamera->GetActorRotation());
        Lens->SetFieldOfView(WideCamera->GetCameraComponent()->FieldOfView);
        Lens->PostProcessSettings = WideCamera->GetCameraComponent()->PostProcessSettings;

        UE_LOG(LogTemp, Display, TEXT("B01 wide camera cut at %.3f"), Time);
    }
    const bool bTurnOnTelevision = Time >= TelevisionReveal;
    if (TelevisionScreen.IsValid() && bTelevisionOn != bTurnOnTelevision)
    {
        bTelevisionOn = bTurnOnTelevision;
        TelevisionScreen->SetActorHiddenInGame(!bTelevisionOn);
        if (bTelevisionOn)
            UE_LOG(LogTemp, Display, TEXT("B01 television turned on at %.3f"), Time);
    }

    if (Time >= ShutterUnlock && !bShutterQueued)
    {
        bShutterQueued = ReadPhotoInput(Controller);
#if WITH_EDITOR
        bShutterQueued |= (FParse::Param(FCommandLine::Get(), TEXT("XYFiveCheck")) && !FParse::Param(FCommandLine::Get(),TEXT("XYNoPress"))) || FParse::Param(FCommandLine::Get(), TEXT("XYB01FinalRender")) ||
            FParse::Param(FCommandLine::Get(), TEXT("XYB01FinalCheck")) ||
            FParse::Param(FCommandLine::Get(), TEXT("XYB01ToB02Check")) ||
            FParse::Param(FCommandLine::Get(), TEXT("XYOldHouseFinalRender"));
#endif
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(),TEXT("XYFiveCheck")) && FParse::Param(FCommandLine::Get(),TEXT("XYNoPress")) &&
            !bShutterQueued && bShutterPaused && GetWorld()->GetTimeSeconds()-WaitStart>=7.0){
            checkf(!bPhotoTaken && PhotoHint15 && PhotoHint15->IsVisible(),TEXT("Expected prompt during hold"));
            bShutterQueued=true;
            UE_LOG(LogTemp,Display,TEXT("XY18 simulated press after hold"));
        }
#endif
        if (bShutterQueued && bShutterPaused)
        {
            Sequence->Play();
            bShutterPaused = false;
        }
    }
    if (Time >= ShutterGate && !bShutterQueued && !bShutterPaused)
    {
        Sequence->Pause();
        bShutterPaused = true;
        WaitStart = GetWorld()->GetTimeSeconds();
        UE_LOG(LogTemp,Display,TEXT("XY11 B01 waiting at %.3f"),Time);
    }

    APlayerCameraManager* CameraManager = Controller->PlayerCameraManager;
    if (Time >= ShutterFrame)
    {
        bool bCapturePreview = false;
#if WITH_EDITOR
        bCapturePreview = FParse::Param(FCommandLine::Get(), TEXT("XYB01FinalRender")) ||
            FParse::Param(FCommandLine::Get(), TEXT("XYB01FinalCheck"));
#endif
        if (!bPhotoTaken)
        {
            bPhotoTaken = true;
            UE_LOG(LogTemp, Display, TEXT("B01 first photo taken at %.3f, 2 frames remaining"), Time);
            if (!bCapturePreview)
                LoadPackageAsync(GardenLevel, FLoadPackageAsyncDelegate::CreateWeakLambda(this,
                    [this](const FName&, UPackage* Package, EAsyncLoadingResult::Type Result)
                    {
                        if (Result == EAsyncLoadingResult::Succeeded)
                        {
                            PreloadedGarden = Package;
                            UE_LOG(LogTemp, Display, TEXT("B01 next scene loaded before the photo fades"));
                        }
                    }));
        }
        FilmCount->SetVisibility(Time < ShutterFrame + 2.2);
        const float Flash = 1.f - FMath::SmoothStep(ShutterFrame, ShutterFrame + .19, Time);
        const float PhotoSaturation = 1.f - FMath::SmoothStep(ShutterFrame + .4, ShutterFrame + 3.6, Time);
        const float Fade = FMath::SmoothStep(PhotoOutro, PerformanceEnd - .19, Time);
        const float PhotoScale = FMath::SmoothStep(PhotoOutro - 2.2, PerformanceEnd - .19, Time);
        Lens->PostProcessSettings.bOverride_ColorSaturation = true;
        Lens->PostProcessSettings.ColorSaturation = FVector4(1., 1., 1., PhotoSaturation);
        Lens->SetFieldOfView(FMath::Lerp(128.f, 111.f, PhotoScale));
        CameraManager->SetManualCameraFade(FMath::Max(Fade, Flash), Fade > 0 ? FLinearColor::Black : FLinearColor::White, false);
        if (!bCapturePreview && !bGardenBridgeStarted && Time >= PhotoOutro - 1.35 && GardenBridge)
        {
            bGardenBridgeStarted = true;
            UGameplayStatics::SpawnSound2D(this, GardenBridge, 1.f, 1.f, 0.f, nullptr, true);
            UE_LOG(LogTemp, Display, TEXT("B01 garden ambience bridge started at %.3f"), Time);
        }
        if (!bCapturePreview && !bTravelToGarden && Time >= PerformanceEnd - .18)
        {
            bTravelToGarden = true;
            UGameplayStatics::OpenLevel(this, FName(*GardenLevel));
        }
    }
    else if (Time >= BlackIn)
    {
        const float Alpha = Time < Cut ? FMath::SmoothStep(BlackIn, Cut, Time)
                                         : (Time < WideReveal ? 1.f : 0.f);
        CameraManager->SetManualCameraFade(Alpha, FLinearColor::Black, false);
    }
}
