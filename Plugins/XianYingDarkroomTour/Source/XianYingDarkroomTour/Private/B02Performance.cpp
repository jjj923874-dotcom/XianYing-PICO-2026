#include "MemoryArrival.h"
#include "ProceduralMeshComponent.h"
#include "Kismet/GameplayStatics.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void AMemoryArrival::StartGardenPerformance(APlayerController* Player)
{
    for (TActorIterator<ALevelSequenceActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("B02_Production"))) continue;
        ULevelSequencePlayer* SequencePlayer = It->GetSequencePlayer();
        const ULevelSequence* Sequence = It->GetSequence();
        if (!SequencePlayer || !Sequence) return;

        const double CameraLower = SequenceCue(Sequence, TEXT("B02_CAMERA_DOWN"));
        const double CameraRaise = SequenceCue(Sequence, TEXT("B02_CAMERA_UP"));
        ShutterUnlock = SequenceCue(Sequence, TEXT("B02_SHUTTER_UNLOCK"));
        ShutterGate = SequenceCue(Sequence, TEXT("B02_SHUTTER_GATE"));
        ShutterFrame = SequenceCue(Sequence, TEXT("B02_SHUTTER_FRAME"));
        PhotoOutro = SequenceCue(Sequence, TEXT("B02_PHOTO_OUTRO"));
        PerformanceEnd = SequenceCue(Sequence, TEXT("B02_END"));
        if (!(0 < CameraLower && CameraLower < CameraRaise && CameraRaise < ShutterUnlock &&
              ShutterUnlock < ShutterGate && ShutterGate < ShutterFrame &&
              ShutterFrame < PhotoOutro && PhotoOutro < PerformanceEnd))
        {
            PerformanceEnd = 0.;
            UE_LOG(LogTemp, Error, TEXT("B02 sequence cues are incomplete or out of order"));
            return;
        }

        FilmCount = NewObject<UTextRenderComponent>(this);
        FilmCount->SetupAttachment(Lens);
        FilmCount->SetRelativeLocation(FVector(106, 48, -45));
        FilmCount->SetRelativeRotation(FRotator(0, 180, 0));
        FilmCount->SetHorizontalAlignment(EHTA_Center);
        FilmCount->SetWorldSize(4.3f);
        FilmCount->SetTextRenderColor(FColor(255, 240, 211));
        FilmCount->SetText(FText::FromString(TEXT("1")));
        FilmCount->SetVisibility(false);
        FilmCount->RegisterComponent();

        bGardenPerformance = true;
        PerformanceController = Player;
        PerformancePlayer = SequencePlayer;
        SequencePlayer->Play();
        UE_LOG(LogTemp, Display, TEXT("B02 production sequence started (%.3f seconds)"), PerformanceEnd);
        return;
    }
}

void AMemoryArrival::UpdateGardenPerformance()
{
    ULevelSequencePlayer* Playback = PerformancePlayer.Get();
    APlayerController* Player = PerformanceController.Get();
    if (!Playback || !Player || !Player->PlayerCameraManager) return;
    const double RawSeconds = Playback->GetCurrentTime().AsSeconds();
    const bool Ended = bPhotoTaken && LastSequenceSeconds >= PhotoOutro && !Playback->IsPlaying() && !Playback->IsPaused();
    const double Time = Ended ? PerformanceEnd : RawSeconds;
    LastSequenceSeconds = Time;

    if (!bTravelToDining && bPhotoTaken && PerformanceEnd > 0 && Time >= PerformanceEnd - .12)
    {
        bTravelToDining = true;
        UE_LOG(LogTemp,Display,TEXT("XY5 Garden to Dining at %.3f"),Time);
        UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/XianYing/Maps/Tests/L_VR45")),true,TEXT("game=/Script/XianYing.StoryMode"));
        return;
    }
    if (Time >= ShutterUnlock && !bShutterQueued)
    {
        bShutterQueued = ReadPhotoInput(Player);
#if WITH_EDITOR
        bShutterQueued |= (FParse::Param(FCommandLine::Get(), TEXT("XYFiveCheck")) && !FParse::Param(FCommandLine::Get(),TEXT("XYNoPress"))) || FParse::Param(FCommandLine::Get(), TEXT("XYB02FinalRender")) ||
            FParse::Param(FCommandLine::Get(), TEXT("XYB02FinalCheck")) ||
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
            Playback->Play();
            bShutterPaused = false;
        }
    }
    if (Time >= ShutterGate && !bShutterQueued && !bShutterPaused)
    {
        Playback->Pause();
        bShutterPaused = true;
        WaitStart = GetWorld()->GetTimeSeconds();
        UE_LOG(LogTemp,Display,TEXT("XY11 B02 waiting at %.3f"),Time);
    }

    APlayerCameraManager* CameraManager = Player->PlayerCameraManager;
    if (Time >= ShutterFrame)
    {
        if (!bPhotoTaken)
        {
            bPhotoTaken = true;
            UE_LOG(LogTemp, Display, TEXT("B02 second photo taken at %.3f, 1 frame remaining"), Time);
        }
        FilmCount->SetVisibility(Time < ShutterFrame + 2.1);
        const float Flash = 1.f - FMath::SmoothStep(ShutterFrame, ShutterFrame + .18, Time);
        const float Fade = FMath::SmoothStep(PhotoOutro, PerformanceEnd - .12, Time);
        CameraManager->SetManualCameraFade(FMath::Max(Flash, Fade), Fade > 0 ? FLinearColor::Black : FLinearColor::White, false);
    }
    else
    {
        const float FadeIn = 1.f - FMath::SmoothStep(0., .85, Time);
        CameraManager->SetManualCameraFade(FadeIn, FLinearColor::Black, false);
    }
}
