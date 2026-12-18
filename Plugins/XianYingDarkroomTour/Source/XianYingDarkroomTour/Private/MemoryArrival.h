#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Components/StereoLayerComponent.h"
#include "GameFramework/Actor.h"
#include "XYBoundedHead.h"
#include "XYCaption.h"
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
class UFinderGlassPlane : public UStaticMeshComponent
{
    GENERATED_BODY()
public:
#if UE_WITH_PSO_PRECACHING
    virtual bool UsePSOPrecacheRenderProxyDelay() const override { return false; }
#endif
};

UCLASS()
class UFinderRimLayer : public UStereoLayerComponent
{
    GENERATED_BODY()
public:
    UFinderRimLayer();
};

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
    void UpdateViewfinder(const FMinimalViewInfo& View, bool bVR);
    FXYBoundedHead Head15;
    bool TriggerHeld=false;
    UPROPERTY()
    TObjectPtr<class UProceduralMeshComponent> FocusMark;
    void InitFocusMark();
    FXYCaption Words;
    UPROPERTY(Transient)
    TObjectPtr<class UProceduralMeshComponent> PhotoHint15;
    bool DidDisable=false;
    bool bSavedSubtitles=false;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void UpdateCaptions(const FMinimalViewInfo& View,float Side);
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

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> FinderGlass;
    UPROPERTY()
    TObjectPtr<UFinderRimLayer> FinderRim;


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
