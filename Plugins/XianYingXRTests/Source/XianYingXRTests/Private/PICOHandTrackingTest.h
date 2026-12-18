#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PICOHandTrackingTest.generated.h"

class USkeletalMeshComponent;

UCLASS()
class APICOHandTrackingTest : public AActor
{
    GENERATED_BODY()

public:
    APICOHandTrackingTest();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    struct FHandSample
    {
        bool bTracked = false;
        FVector LastPalm = FVector::ZeroVector;
        double LastPinchDistance = 0.0;
    };

    void UpdateHand(USkeletalMeshComponent& Mesh, int32 HandIndex);
    void ReportCup();

    UPROPERTY(EditInstanceOnly, Category = "PICO Hand Tracking Test")
    TObjectPtr<AActor> TestCup;

    FHandSample Samples[2];
    bool bOwnsLiveLinkSource = false;
    bool bCupHeld = false;
    double GrabHeight = 0.0;
};
