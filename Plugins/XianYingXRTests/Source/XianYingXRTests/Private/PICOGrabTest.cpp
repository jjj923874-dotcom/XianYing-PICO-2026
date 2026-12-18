#include "PICOGrabTest.h"

#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Modules/ModuleManager.h"
#include "MotionControllerComponent.h"
#include "UObject/StructOnScope.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, XianYingXRTests)

DEFINE_LOG_CATEGORY_STATIC(LogPICOGrabTest, Log, All);

namespace
{
const FName TestBoxTag(TEXT("PICOGrabTestBox"));
const FName RayColorParameter(TEXT("RayColor"));
const FName AimSource[] = {TEXT("LeftAim"), TEXT("RightAim")};
const FName GripSource[] = {TEXT("LeftGrip"), TEXT("RightGrip")};
const FName HeldSlot[] = {TEXT("HeldComponentLeft"), TEXT("HeldComponentRight")};
const FLinearColor IdleColor(0.05f, 0.48f, 0.9f);
const FLinearColor HitColor(0.08f, 1.0f, 0.18f);
}

APICOGrabTest::APICOGrabTest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    LeftRay = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftRay"));
    RightRay = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightRay"));
    for (UStaticMeshComponent* Ray : {LeftRay.Get(), RightRay.Get()})
    {
        Ray->SetupAttachment(GetRootComponent());
        Ray->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Ray->SetGenerateOverlapEvents(false);
        Ray->SetCastShadow(false);
        Ray->SetVisibility(false);
    }
}

void APICOGrabTest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    UnbindPawn();
    Super::EndPlay(EndPlayReason);
}

void APICOGrabTest::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    APawn* Pawn = Player ? Player->GetPawn() : nullptr;
    if (Pawn != BoundPawn.Get() || (Pawn && !BoundInput.IsValid()))
    {
        UnbindPawn();
        if (Pawn)
        {
            BindPawn(Pawn);
        }
    }

    UpdateHand(0);
    UpdateHand(1);
}

void APICOGrabTest::BindPawn(APawn* Pawn)
{
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Pawn->InputComponent);
    if (!Input)
    {
        return;
    }

    BoundPawn = Pawn;
    BoundInput = Input;
    TInlineComponentArray<UMotionControllerComponent*> Controllers(Pawn);
    const UInputAction* Actions[] = {LeftGrabPressed, RightGrabPressed};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Hands); ++Index)
    {
        FHand& Hand = Hands[Index];
        for (UMotionControllerComponent* Controller : Controllers)
        {
            const FName Source = Controller->GetTrackingMotionSource();
            if (Source == AimSource[Index])
            {
                Hand.Aim = Controller;
            }
            if (Source == GripSource[Index])
            {
                Hand.Grip = Controller;
            }
        }

        if (Actions[Index])
        {
            Hand.BindingHandle = Input->BindAction(
                Actions[Index], ETriggerEvent::Triggered, this, &APICOGrabTest::OnGrabPressed, Index).GetHandle();
        }
    }

    UE_LOG(LogPICOGrabTest, Display, TEXT("Bound PICO grab test to %s"), *Pawn->GetName());
}

void APICOGrabTest::UnbindPawn()
{
    for (FHand& Hand : Hands)
    {
        if (BoundInput.IsValid() && Hand.BindingHandle)
        {
            BoundInput->RemoveBindingByHandle(Hand.BindingHandle);
        }
        Hand = {};
    }
    BoundInput.Reset();
    BoundPawn.Reset();
}

void APICOGrabTest::OnGrabPressed(int32 HandIndex)
{
    Hands[HandIndex].bGrabPressed = true;
}

void APICOGrabTest::UpdateHand(int32 HandIndex)
{
    FHand& Hand = Hands[HandIndex];
    const bool bPressed = Hand.bGrabPressed;
    Hand.bGrabPressed = false;

    UStaticMeshComponent* Ray = HandIndex == 0 ? LeftRay : RightRay;
    UMotionControllerComponent* Aim = Hand.Aim.Get();
    UMotionControllerComponent* Grip = Hand.Grip.Get();
    APawn* Pawn = BoundPawn.Get();

    if (!Pawn || !Aim || !Grip || !Aim->IsTracked() || !Grip->IsTracked() || !GrabComponentClass)
    {
        Ray->SetVisibility(false);
        if (bPressed)
        {
            UE_LOG(LogPICOGrabTest, Display, TEXT("%s pressed without tracked aim and grip"), *GripSource[HandIndex].ToString());
        }
        return;
    }

    // Read the template's held slot after the pawn has processed its normal near-grab input.
    const auto* Held = FindFProperty<FObjectPropertyBase>(Pawn->GetClass(), HeldSlot[HandIndex]);
    const bool bHolding = Held && Held->GetObjectPropertyValue_InContainer(Pawn);
    if (bHolding)
    {
        Ray->SetVisibility(false);
        return;
    }

    const FVector Origin = Aim->GetComponentLocation();
    const FVector Direction = Aim->GetForwardVector();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PICOGrabTest), false, Pawn);
    FHitResult Hit;
    GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * Reach, ECC_Visibility, Query);

    AActor* HitActor = Hit.GetActor();
    USceneComponent* Target = HitActor && HitActor->ActorHasTag(TestBoxTag)
        ? Cast<USceneComponent>(HitActor->GetComponentByClass(GrabComponentClass))
        : nullptr;
    const auto* IsHeld = Target ? FindFProperty<FBoolProperty>(Target->GetClass(), TEXT("bIsHeld")) : nullptr;
    UFunction* TryGrab = Target ? Target->FindFunction(TEXT("TryGrab")) : nullptr;
    const auto* MotionController = TryGrab ? FindFProperty<FObjectPropertyBase>(TryGrab, TEXT("MotionController")) : nullptr;
    const bool bCanGrab = Held && IsHeld && MotionController && !IsHeld->GetPropertyValue_InContainer(Target);

    if (bPressed)
    {
        UE_LOG(LogPICOGrabTest, Display, TEXT("%s pressed, ray hit %s, grabbable=%d"),
            *GripSource[HandIndex].ToString(), *GetNameSafe(HitActor), bCanGrab);
    }
    if (bPressed && bCanGrab)
    {
        FStructOnScope Params(TryGrab);
        MotionController->SetObjectPropertyValue_InContainer(Params.GetStructMemory(), Grip);
        Target->ProcessEvent(TryGrab, Params.GetStructMemory());
        if (IsHeld->GetPropertyValue_InContainer(Target))
        {
            // Store through the same slot so the template's existing release action drops the box.
            Held->SetObjectPropertyValue_InContainer(Pawn, Target);
            if (USceneComponent* BoxMesh = Target->GetAttachParent())
            {
                BoxMesh->SetWorldLocation(Origin + Direction * 12.0f);
            }
            Ray->SetVisibility(false);
            UE_LOG(LogPICOGrabTest, Display, TEXT("%s grabbed %s"), *GripSource[HandIndex].ToString(), *HitActor->GetName());
            return;
        }
    }

    const float Length = Hit.bBlockingHit ? Hit.Distance : Reach;
    const float StartOffset = 4.0f;
    if (Length <= StartOffset)
    {
        Ray->SetVisibility(false);
        return;
    }
    if (!Hand.Material.IsValid())
    {
        Hand.Material = Ray->CreateDynamicMaterialInstance(0);
    }
    if (Hand.Material.IsValid())
    {
        Hand.Material->SetVectorParameterValue(RayColorParameter, bCanGrab ? HitColor : IdleColor);
    }

    // Engine BasicShapes/Cylinder is 100 cm long along its local Z axis.
    Ray->SetWorldLocationAndRotation(Origin + Direction * ((Length + StartOffset) * 0.5f),
        FRotationMatrix::MakeFromZ(Direction).Rotator());
    Ray->SetWorldScale3D(FVector(0.006f, 0.006f, (Length - StartOffset) / 100.0f));
    Ray->SetVisibility(true);
}
