#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Components/StereoLayerComponent.h"
#include "GameFramework/Actor.h"
#include "MemoryArrival.generated.h"

class UTexture2D;
class ULevelSequencePlayer;
class ULevelSequence;
class UTextRenderComponent;
class USoundBase;
class UPackage;
class ACameraActor;
class APlayerController;

UCLASS()
class AMemoryArrival : public AActor
{
    GENERATED_BODY()

public:
    AMemoryArrival();
    UPROPERTY()
    TObjectPtr<class UCameraComponent> Lens;
    static void Enter(UWorld* World);
    virtual void CalcCamera(float Dt, FMinimalViewInfo& View) override;

private:
    void StartLivingRoomPerformance(APlayerController* Player);
    void UpdateLivingRoomPerformance();
    void StartGardenPerformance(APlayerController* Player);
    void UpdateGardenPerformance();
    static double SequenceCue(const ULevelSequence* Sequence, const TCHAR* Label);
    double WaitStart = -1;
    double LastSequenceSeconds = 0;
    bool bPinchHeld = true;
    bool ReadPhotoInput(APlayerController* Player);
    float ViewfinderWidth() const;


    float StartSeconds = 0;
    bool bPlayLivingRoomArrival = false;
    bool bFinished = false;
    bool bCaptured = false;
    bool bFinderCaptured = false;
    TWeakObjectPtr<ULevelSequencePlayer> PerformancePlayer;
    TWeakObjectPtr<APlayerController> PerformanceController;
    TWeakObjectPtr<ACameraActor> WideCamera;
    TWeakObjectPtr<AActor> TelevisionScreen;
    UPROPERTY()
    TObjectPtr<UTextRenderComponent> FilmCount;
    UPROPERTY()
    TObjectPtr<USoundBase> GardenBridge;
    UPROPERTY()
    TObjectPtr<UPackage> PreloadedGarden;
    double BlackIn = 0;
    double WideReveal = 0;
    double TelevisionReveal = 0;
    double ShutterUnlock = 0;
    double ShutterGate = 0;
    double ShutterFrame = 0;
    double PhotoOutro = 0;
    double PerformanceEnd = 0;
    bool bGardenPerformance = false;
    bool bTravelToGarden = false;
    bool bTravelToDining = false;
    bool bGardenBridgeStarted = false;
    bool bWideShot = false;
    bool bTelevisionOn = false;
    bool bShutterQueued = false;
    bool bShutterPaused = false;
    bool bPhotoTaken = false;
#if WITH_EDITOR
    int32 PerformanceCaptureIndex = 0;
#endif
};
