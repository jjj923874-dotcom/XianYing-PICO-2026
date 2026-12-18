#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "Camera/CameraComponent.h"
#include "StoryMode.generated.h"
UCLASS()
class UStoryLens : public UCameraComponent
{
 GENERATED_BODY()
public:
 bool HavePose=false;
 double PrevYaw=0, ContinuousYaw=0;
 FRotator HeldView=FRotator::ZeroRotator;
 virtual void GetCameraView(float DeltaTime,FMinimalViewInfo& DesiredView) override;
#if WITH_EDITOR
 FRotator Probe=FRotator::ZeroRotator;
#endif
};

struct FStoryScene;
UCLASS()
class AStoryViewer : public APawn
{
 GENERATED_BODY()
public:
 AStoryViewer();
 virtual void BeginPlay() override;
 virtual void Tick(float Delta) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 bool PairPreview=false;
 FStoryScene* Scene=nullptr;
};
UCLASS()
class AStoryMode : public AGameModeBase
{
 GENERATED_BODY()
public:
 AStoryMode();
};
