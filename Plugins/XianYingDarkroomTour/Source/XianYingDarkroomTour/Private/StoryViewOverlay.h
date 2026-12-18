#pragma once

#include "CoreMinimal.h"
#include "Components/StereoLayerComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Styling/SlateBrush.h"
#include "StoryViewOverlay.generated.h"

class UStaticMeshComponent;
class UStereoLayerComponent;
class UTexture2D;
class UTextureRenderTarget2D;
class UWidgetComponent;
class FWidgetRenderer;
class STextBlock;
class SWidget;

UCLASS()
class UStoryFinderGlass : public UStaticMeshComponent
{
    GENERATED_BODY()
public:
#if UE_WITH_PSO_PRECACHING
    virtual bool UsePSOPrecacheRenderProxyDelay() const override { return false; }
#endif
};

UCLASS()
class UStoryFinderRim : public UStereoLayerComponent
{
    GENERATED_BODY()
public:
    UStoryFinderRim() { StereoLayerType = SLT_FaceLocked; }
};

UCLASS()
class AStoryViewOverlay : public AActor
{
    GENERATED_BODY()

public:
    AStoryViewOverlay();
    static void Enter(UWorld* World);
    virtual void Tick(float DeltaSeconds) override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void InitStereoOverlay();
    void DrawStereoOverlay();
    void ShowSubtitle(const FText& Text);

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> Mask;
    UPROPERTY()
    TObjectPtr<UStereoLayerComponent> Rim;
    UPROPERTY()
    TObjectPtr<UTexture2D> RimTexture;
    UPROPERTY()
    TObjectPtr<UTextureRenderTarget2D> StereoTarget;
    UPROPERTY()
    TObjectPtr<UWidgetComponent> Caption;
    TSharedPtr<STextBlock> CaptionText;
    TSharedPtr<STextBlock> StereoCaptionText;
    TSharedPtr<SWidget> StereoCaptionPlate;
    TSharedPtr<SWidget> StereoWidget;
    FSlateBrush StereoRimBrush;
    FWidgetRenderer* StereoRenderer = nullptr;
    bool bStereoNeedsRedraw = true;
    FDelegateHandle CaptionHandle;
    FText LastCaption;
#if WITH_EDITOR
    bool bCapturedSubtitle = false;
#endif
};
