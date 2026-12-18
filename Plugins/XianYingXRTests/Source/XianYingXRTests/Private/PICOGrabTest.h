#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PICOGrabTest.generated.h"

class APawn;
class UEnhancedInputComponent;
class UInputAction;
class UMaterialInstanceDynamic;
class UMotionControllerComponent;
class USceneComponent;
class UStaticMeshComponent;

UCLASS()
class APICOGrabTest : public AActor
{
    GENERATED_BODY()

public:
    APICOGrabTest();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    struct FHand
    {
        TWeakObjectPtr<UMotionControllerComponent> Aim;
        TWeakObjectPtr<UMotionControllerComponent> Grip;
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        uint32 BindingHandle = 0;
        bool bGrabPressed = false;
    };

    void BindPawn(APawn* Pawn);
    void UnbindPawn();
    void OnGrabPressed(int32 HandIndex);
    void UpdateHand(int32 HandIndex);

    UPROPERTY(VisibleAnywhere, Category = "PICO Grab Test")
    TObjectPtr<UStaticMeshComponent> LeftRay;

    UPROPERTY(VisibleAnywhere, Category = "PICO Grab Test")
    TObjectPtr<UStaticMeshComponent> RightRay;

    UPROPERTY(EditInstanceOnly, Category = "PICO Grab Test")
    TObjectPtr<UInputAction> LeftGrabPressed;

    UPROPERTY(EditInstanceOnly, Category = "PICO Grab Test")
    TObjectPtr<UInputAction> RightGrabPressed;

    UPROPERTY(EditInstanceOnly, Category = "PICO Grab Test")
    TSubclassOf<USceneComponent> GrabComponentClass;

    UPROPERTY(EditInstanceOnly, Category = "PICO Grab Test", meta = (ClampMin = "10", Units = "cm"))
    float Reach = 250.0f;

    TWeakObjectPtr<APawn> BoundPawn;
    TWeakObjectPtr<UEnhancedInputComponent> BoundInput;
    FHand Hands[2];
};
