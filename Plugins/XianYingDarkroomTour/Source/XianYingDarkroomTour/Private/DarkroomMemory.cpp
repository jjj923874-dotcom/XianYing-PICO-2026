#include "DarkroomPhotoInteraction.h"
#include "MemoryArrival.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"
#include "UnrealClient.h"

static const TCHAR* LivingRoomMap=TEXT("/Game/XianYing/Maps/Production/living_room");

void ADarkroomPhotoInteraction::BeginMemory(APlayerController* PC)
{
    if (!FPackageName::DoesPackageExist(LivingRoomMap))
    {
        UE_LOG(LogTemp,Warning,TEXT("XYMemory living_room missing; retaining developed photo"));
        bMemoryUnavailable=true;
        return;
    }
    MemoryTime=0;
    PaperStart=PrintSurface->GetComponentTransform();
    PrintSurface->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    Photo->SetVisibility(false);
    PhotoTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const auto* Cam=PC->PlayerCameraManager.Get();
    const FVector Eye=Cam->GetCameraLocation();
    FRotator Look=Cam->GetCameraRotation();


    const FVector Right=FRotationMatrix(Look).GetUnitAxis(EAxis::Y);
    PaperEnd=FTransform(FRotationMatrix::MakeFromXZ(Right,-Look.Vector()).ToQuat(),
        Eye+Look.Vector()*65.,FVector(.31,.3875,1));
    Night->SetWorldLocationAndRotation(Eye+Look.Vector()*76.,PaperEnd.GetRotation());
    Night->SetWorldScale3D(FVector(12));
    Night->SetTranslucentSortPriority(-5);
    NightMID=Night->CreateDynamicMaterialInstance(0);
    Silver->SetWorldTransform(FTransform::Identity);
    Silver->SetVisibility(true);
    SilverMID=Silver->CreateDynamicMaterialInstance(0);
    for (int32 I=0;I<48;++I) Silver->AddInstance(FTransform(FQuat::Identity,PaperStart.GetLocation(),FVector::ZeroVector));
    UE_LOG(LogTemp,Display,TEXT("XYMemory begin development=%.3f support=%d lift=%.3f"),Development,Support,Lift);
}

void ADarkroomPhotoInteraction::TickMemory(APlayerController* PC,float Dt)
{
    if (bTravelRequested) return;
    const float Prev=MemoryTime;
    const float T=MemoryTime+=FMath::Min(Dt,.1f);
    auto Ramp=[T](float A,float B){ return FMath::SmoothStep(A,B,T); };
    auto* Cam=PC->PlayerCameraManager.Get();
    const float Float=Ramp(0.f,2.35f);
    const FQuat Look=Cam->GetCameraRotation().Quaternion();
    const FVector Eye=Cam->GetCameraLocation();
    PaperEnd.SetLocation(Eye+Look.GetForwardVector()*65.);
    PaperEnd.SetRotation(FRotationMatrix::MakeFromXZ(Look.GetRightVector(),-Look.GetForwardVector()).ToQuat());
    Night->SetWorldLocationAndRotation(Eye+Look.GetForwardVector()*76.,PaperEnd.GetRotation());
    const float Expand=Ramp(1.25f,10.55f);
    const float Fade=Ramp(5.7f,7.1f);
    if (NightMID && T>=5.7f)
    {
        Night->SetVisibility(true);
        NightMID->SetScalarParameterValue(TEXT("Night"),Fade);
    }
    if (Prev<7.1f && T>=7.1f)
    {
        // Stop drawing the outgoing set after the backdrop closes.
        for (TActorIterator<AActor> It(GetWorld());It;++It)
        {
            if (It->IsA<AStaticMeshActor>() || It->GetClass()->GetName().Contains(TEXT("GaussianSplatActor")))
                It->SetActorHiddenInGame(true);
        }
        TrayFrame->SetVisibility(false,true);
        UE_LOG(LogTemp,Display,TEXT("XYMemory backdrop closed"));
    }
    const float Shine=Ramp(9.9f,10.95f);
    {
        FTransform Pose;
        Pose.Blend(PaperStart,PaperEnd,Float);
        Pose.AddToTranslation(FVector::UpVector*(9*FMath::Sin(Float*PI)+Float*.6*FMath::Sin(T*2.5f)));
        const double Width=FMath::Clamp(1.35*FMath::Tan(FMath::DegreesToRadians(Cam->GetFOVAngle()*.5)),.7,2.6);
        Pose.SetScale3D(FMath::Lerp(Pose.GetScale3D(),FVector(Width,Width*.75,1),Expand));
        PrintSurface->SetWorldTransform(Pose);
        const float Dust=Ramp(0.f,2.1f)*(1-Ramp(7.7f,9.8f));
        if (SilverMID) SilverMID->SetScalarParameterValue(TEXT("LightGain"),Dust);
        for (int32 I=0;I<48;++I)
        {
            const float Seed=I*2.39996f;
            const float Age=FMath::Frac(T*.33f+FMath::Abs(FMath::Sin(I*13.7f)*121.f));
            const float Size=.012f*Dust*FMath::Sin(PI*Age)*(.65f+.35f*FMath::Sin(Seed+T*4));
            const FVector Offset(17*FMath::Cos(Seed)+Age*8*FMath::Sin(T+Seed),-19+Age*53,2+8*FMath::Sin(Seed));
            Silver->UpdateInstanceTransform(I,FTransform(PaperEnd.GetRotation(),Pose.GetLocation()+PaperEnd.GetRotation().RotateVector(Offset),FVector(Size)),false,I==47,true);
        }
    }
    PrintMaterial->SetScalarParameterValue(TEXT("Glow"),Ramp(.8f,5.8f));
    PrintMaterial->SetScalarParameterValue(TEXT("Expand"),Expand);
    PrintMaterial->SetScalarParameterValue(TEXT("LightGain"),1.f-.28f*Float);
    if (Shine>0) Cam->SetManualCameraFade(Shine,FLinearColor(1,.72f,.39f),false);
    if (Prev<10.15f && T>=10.15f && Shutter) UGameplayStatics::PlaySound2D(this,Shutter);
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("XYMemoryCheck")))
        for (float Mark : {.5f,2.35f,4.8f,6.4f,6.95f,7.3f,9.4f,10.6f})
            if (Prev<Mark && T>=Mark) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Memory%03d.png"),FMath::RoundToInt(Mark*10)),false,false);
#endif
    if (T>=11.15f)
    {
        bTravelRequested=true;
        auto* GI=GetGameInstance();
        auto Handle=MakeShared<FDelegateHandle>();
        *Handle=FCoreUObjectDelegates::PostLoadMapWithWorld.AddWeakLambda(GI,[GI,Handle](UWorld* World){
            if (World && World->GetGameInstance()!=GI) return;
            FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(*Handle);
            AMemoryArrival::Enter(World);
        });
        UE_LOG(LogTemp,Display,TEXT("XYMemory travel"));
        UGameplayStatics::OpenLevel(this,FName(LivingRoomMap));
    }
}
