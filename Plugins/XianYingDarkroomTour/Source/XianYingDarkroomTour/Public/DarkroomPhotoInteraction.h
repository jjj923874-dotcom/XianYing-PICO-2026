#pragma once

#include "CoreMinimal.h"
#include "DarkroomPhotoFlow.h"
#include "GameFramework/Actor.h"
#include "DarkroomPhotoInteraction.generated.h"

class ADarkroomTour;
class APlayerController;
class UBoxComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDarkroomPhotoLanded);

UCLASS(Blueprintable)
class XIANYINGDARKROOMTOUR_API ADarkroomPhotoInteraction : public AActor
{
    GENERATED_BODY()

public:
    ADarkroomPhotoInteraction();
    virtual void Tick(float DeltaSeconds) override;

    UFUNCTION(BlueprintCallable, Category="Darkroom Photo")
    void EnablePhotoInteraction();

    UPROPERTY(BlueprintAssignable, Category="Darkroom Photo")
    FDarkroomPhotoLanded OnPhotoLanded;

    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Darkroom Photo")
    TObjectPtr<ADarkroomTour> Tour;

    UPROPERTY(EditAnywhere, Category="Darkroom Photo")
    bool bDesktopMousePreview = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Photo")
    TObjectPtr<UStaticMeshComponent> Photo;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Photo")
    TObjectPtr<UStaticMeshComponent> ScannedPhotoCover;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Photo")
    TObjectPtr<UStaticMeshComponent> TrayMesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Photo")
    TObjectPtr<USceneComponent> TrayFrame;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Photo")
    TObjectPtr<USceneComponent> DropPoint;

    UPROPERTY(VisibleAnywhere, Category="Darkroom Photo")
    TObjectPtr<UBoxComponent> PhotoTarget;

    UPROPERTY(VisibleAnywhere, Category="Darkroom Photo")
    TObjectPtr<UStaticMeshComponent> PhotoHint;

    UPROPERTY(VisibleAnywhere, Category="Darkroom Photo")
    TObjectPtr<UStaticMeshComponent> RightRay;

    UPROPERTY(VisibleAnywhere, Category="Darkroom Photo")
    TObjectPtr<UStaticMeshComponent> LeftRay;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(VisibleAnywhere, Category="Darkroom Photo")
    TArray<TObjectPtr<UBoxComponent>> TrayColliders;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Water;
    UPROPERTY()
    TObjectPtr<class UMaterialInstanceDynamic> WaterMaterial;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> PrintSurface;
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> PrintMaterial;
    UPROPERTY()
    TObjectPtr<class UInstancedStaticMeshComponent> Silver;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Night;
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> NightMID;
    UPROPERTY()
    TObjectPtr<UMaterialInstanceDynamic> SilverMID;
    UPROPERTY()
    TObjectPtr<class USoundBase> Shutter;
    float MemoryTime = -1;
    float RestTime = 0;
    bool bTravelRequested = false;
    bool bMemoryUnavailable = false;
    FTransform PaperStart;
    FTransform PaperEnd;
    void BeginMemory(APlayerController* PC);
    void TickMemory(APlayerController* PC,float Dt);
    float Development = 0;
    float DevelopedTarget = 0;
    int32 StrokeDirection = 0;
    float StrokeEdge = 0;
    FTransform Rest;
    // Pinch grip on the tray rim nearest the player; the opposite bottom edge stays on the table as a hinge.
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> GripHint;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> GripArrowUp;
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> GripArrowDown;
    FBox TrayBounds = FBox(FVector(-26.5f, -37.f, 0.f), FVector(26.5f, 37.f, 7.f));
    float RimOffset(int32 Axis, float Sign) const { return Sign > 0 ? TrayBounds.Max[Axis] : TrayBounds.Min[Axis]; }
    int32 GripAxis = 0;
    float GripSign = -1;
    float GripStartZ = 0;
    float HintTime = 0;
    int32 Support = -1;
    float GripSeconds[2] = {};
    float LostSeconds = 0;
    float Lift = 0;
    float Slosh = 0;
    float SloshSpeed = 0;
    float Motion = 0;
    float PreviewTime = 0;
    bool bTrayReady = false;
    DarkroomPhotoFlow Flow;
    bool bEnabled = false;
    bool bPinched[2] = {};
    bool bHadHandTracking[2] = {};
    bool bReportedWaitingForHands = false;
#if PLATFORM_ANDROID
    TWeakObjectPtr<APlayerController> PlayerWithoutTouchControls;
#endif
    float AimMemory[2] = {};
    float DropTime = -1.0f;
};
