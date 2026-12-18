#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"

#include "XYCaption.h"
#include "DarkroomTour.generated.h"

class UCameraComponent;
class UChildActorComponent;
class UInputAction;
class UInputMappingContext;
class USplineComponent;
class UStaticMeshComponent;
class ANiagaraActor;
class UMaterialParameterCollection;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDarkroomTourEvent);

UCLASS()
class XIANYINGDARKROOMTOUR_API ADarkroomRoutePreviewGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ADarkroomRoutePreviewGameMode();
};

UCLASS(Blueprintable)
class XIANYINGDARKROOMTOUR_API ADarkroomTour : public AActor
{
    GENERATED_BODY()

public:
    ADarkroomTour();
    virtual void Tick(float DeltaSeconds) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

    UFUNCTION(BlueprintCallable, Category="Darkroom Tour")
    bool StartTour(APlayerController* Player);

    UFUNCTION(BlueprintCallable, Category="Darkroom Tour")
    void ReleaseTour();

    UFUNCTION(BlueprintCallable, Category="Darkroom Tour")
    void SetTrayHintVisible(bool bVisible);

    UPROPERTY(BlueprintAssignable, Category="Darkroom Tour")
    FDarkroomTourEvent OnTourMoveStarted;

    UPROPERTY(BlueprintAssignable, Category="Darkroom Tour")
    FDarkroomTourEvent OnTourArrived;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Tour")
    TObjectPtr<USplineComponent> Route;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Darkroom Tour")
    TObjectPtr<UStaticMeshComponent> TrayHint;

    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Darkroom Tour")
    TObjectPtr<AActor> TrayAnchor;

    UPROPERTY(EditInstanceOnly, Category="Darkroom Tour|Dream Prototype")
    TObjectPtr<ANiagaraActor> DreamParticles;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour")
    FVector TrayAnchorOffset = FVector(0, 0, 18);

    UPROPERTY(EditAnywhere, Category="Darkroom Tour", meta=(ClampMin="0"))
    float IntroSeconds = 5;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour", meta=(ClampMin="0.1"))
    float TravelSeconds = 30;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour", meta=(ClampMin="0"))
    float HintLeadSeconds = 0;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour")
    float EyeHeight = 163;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour")
    bool bAutoStart = false;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour")
    bool bDesktopPreviewLook = false;

    // With one view rotation per spline point, points are samples at uniform time intervals.
    UPROPERTY(EditInstanceOnly, Category="Darkroom Tour|Authored Preview")
    TArray<FRotator> AuthoredViewRotations;

    UPROPERTY(EditInstanceOnly, Category="Darkroom Tour|Authored Preview")
    TObjectPtr<UMaterialParameterCollection> AuthoredViewParameters;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour")
    TObjectPtr<UInputMappingContext> LocomotionContext;

    UPROPERTY(EditAnywhere, Category="Darkroom Tour")
    TArray<TObjectPtr<UInputAction>> LocomotionActions;

    bool TryGetHandTrackingToWorld(FTransform& OutTransform) const;

    static FTransform MakeView(const FVector& Eye, const FQuat& Facing, const FTransform& TrackedPose);
    static float DistanceFraction(float Elapsed, float Duration);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    bool HasAuthoredView() const;
    void PlacePlayer(float Fraction);
    void UpdateDreamParticles(float RemainingDistance);
    void FilterLocomotion();

    UPROPERTY(VisibleAnywhere, Category="Darkroom Tour")
    TObjectPtr<UCameraComponent> Camera;

    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> FilteredContext;

    TWeakObjectPtr<APlayerController> Controller;
    TWeakObjectPtr<AActor> PreviousView;
    TWeakObjectPtr<UChildActorComponent> TrackedHands;
    FTransform PreviousHandsTransform = FTransform::Identity;
    FQuat Facing = FQuat::Identity;

    FQuat HeadOrientation = FQuat::Identity;
    FRotator DesktopLook = FRotator::ZeroRotator;
    FXYCaption Words;
    TWeakObjectPtr<class ULevelSequencePlayer> VoicePlayer;
    float Elapsed = 0;
    int32 MappingPriority = 0;
    bool bPendingAutoStart = false;
    bool bMoving = false;
    bool bArrived = false;
};
