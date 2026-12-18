#include "StoryViewOverlay.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StereoLayerComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "IXRTrackingSystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RenderDeferredCleanup.h"
#include "Slate/WidgetRenderer.h"
#include "StereoRendering.h"
#include "SubtitleManager.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "UObject/ConstructorHelpers.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#if WITH_EDITOR
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#endif

namespace
{
constexpr double MaskDepth = 120.;
constexpr double VRWidth = 109.;
constexpr double CaptionDepth = 96.;
constexpr int32 StereoPixels = 2048;
constexpr double StereoOpening = StereoPixels / 3.;
const FVector2D CaptionPixels(880., 112.);

TSharedRef<SWidget> MakeCaption(TSharedPtr<STextBlock>& Text, float FontSize, float WrapWidth)
{
    const FSlateFontInfo Font(GEngine->GetSubtitleFont(), FontSize, NAME_None, FFontOutlineSettings(1, FLinearColor::Black));
    return SNew(SBox)
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
            .Padding(FMargin(15.f, 5.f))
            .BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, .78f))
            [
                SAssignNew(Text, STextBlock)
                .Font(Font)
                .ColorAndOpacity(FLinearColor::White)
                .Justification(ETextJustify::Center)
                .WrapTextAt(WrapWidth)
            ]
        ];
}
}

AStoryViewOverlay::AStoryViewOverlay()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glass(
        TEXT("/Game/XianYing/Interactions/Darkroom/Props/M_FinderGlass.M_FinderGlass"));
    Mask = CreateDefaultSubobject<UStoryFinderGlass>(TEXT("FinderGlass"));
    Mask->SetupAttachment(RootComponent);
    Mask->SetStaticMesh(Plane.Object);
    Mask->SetMaterial(0, Glass.Object);
    Mask->SetVisibility(false);
    Mask->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mask->SetCastShadow(false);
    Mask->SetBoundsScale(2.f);
    Mask->bNeverDistanceCull = true;
    Mask->SetTranslucentSortPriority(22);

    Rim = CreateDefaultSubobject<UStoryFinderRim>(TEXT("FinderRim"));
    Rim->SetupAttachment(RootComponent);
    Rim->SetRelativeLocation(FVector(MaskDepth, 0., 0.));
    Rim->SetQuadSize(FVector2D(VRWidth * 3.));
    Rim->SetPriority(60);
    Rim->bSupportsDepth = false;
    Rim->SetVisibility(false);

    Caption = CreateDefaultSubobject<UWidgetComponent>(TEXT("PlayerSubtitles"));
    Caption->SetupAttachment(RootComponent);
    Caption->SetWidgetSpace(EWidgetSpace::World);
    Caption->SetDrawSize(CaptionPixels);
    Caption->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Caption->SetBlendMode(EWidgetBlendMode::Transparent);
    Caption->SetTwoSided(true);
    Caption->SetManuallyRedraw(true);
    Caption->SetCastShadow(false);
    Caption->SetTranslucentSortPriority(30);
    Caption->SetVisibility(false);
}

void AStoryViewOverlay::Enter(UWorld* World)
{
    const FString Name = UWorld::RemovePIEPrefix(FPackageName::GetShortName(World->GetOutermost()->GetName()));
    if (Name != TEXT("L_Darkroom") && Name != TEXT("living_room") &&
        Name != TEXT("garden") && Name != TEXT("L_VR45") &&
        Name != TEXT("dining_room") && Name != TEXT("portrait_wall"))
        return;

    const TActorIterator<AStoryViewOverlay> Existing(World);
    if (Existing) return;
    World->SpawnActor<AStoryViewOverlay>();
}

void AStoryViewOverlay::BeginPlay()
{
    Super::BeginPlay();
    if (UMaterialInstanceDynamic* Frame = Mask->CreateDynamicMaterialInstance(0))
    {
        Frame->SetScalarParameterValue(TEXT("Show"), 1.f);
        Frame->SetScalarParameterValue(TEXT("Stage"), 3.f);
        Frame->SetScalarParameterValue(TEXT("Glow"), 0.f);
        Frame->SetScalarParameterValue(TEXT("Power"), 1.f);
        Frame->SetScalarParameterValue(TEXT("Pulse"), 0.f);
        Frame->SetScalarParameterValue(TEXT("ClockSec"), 0.f);
    }
    Caption->SetSlateWidget(MakeCaption(CaptionText, 37.f, 820.f));
    CaptionHandle = FSubtitleManager::GetSubtitleManager()->OnSetSubtitleText().AddUObject(this, &AStoryViewOverlay::ShowSubtitle);
    UE_LOG(LogTemp, Display, TEXT("XianYing story view overlay ready in %s"), *GetWorld()->GetMapName());
}

void AStoryViewOverlay::EndPlay(const EEndPlayReason::Type Reason)
{
    FSubtitleManager::GetSubtitleManager()->OnSetSubtitleText().Remove(CaptionHandle);
    if (StereoRenderer)
        BeginCleanup(StereoRenderer);
    Super::EndPlay(Reason);
}

void AStoryViewOverlay::ShowSubtitle(const FText& Text)
{
    if (!LastCaption.EqualTo(Text))
    {
        LastCaption = Text;
        CaptionText->SetText(Text);
        if (StereoCaptionText)
        {
            StereoCaptionText->SetText(Text);
            StereoCaptionPlate->SetVisibility(Text.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
        }
        bStereoNeedsRedraw = true;
        if (!Text.IsEmpty()) Caption->RequestRedraw();
#if WITH_EDITOR
        if (FParse::Param(FCommandLine::Get(), TEXT("XYCheckSubtitles")) && !Text.IsEmpty())
        {
            UE_LOG(LogTemp, Display, TEXT("XianYing subtitle: %s"), *Text.ToString());
            if (!bCapturedSubtitle)
            {
                bCapturedSubtitle = true;
                FTimerHandle CaptureTimer;
                GetWorldTimerManager().SetTimer(CaptureTimer, FTimerDelegate::CreateWeakLambda(this, [this]
                {
                    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                        (UWorld::RemovePIEPrefix(GetWorld()->GetMapName()) + TEXT("_SubtitleCheck.png")), false, false);
                    if (StereoTarget && FParse::Param(FCommandLine::Get(), TEXT("XYCheckHeadsetLayer")))
                    {
                        const FString Path = FPaths::ProjectSavedDir() /
                            (UWorld::RemovePIEPrefix(GetWorld()->GetMapName()) + TEXT("_HeadsetLayer.png"));
                        TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*Path));
                        if (Output) FImageUtils::ExportRenderTarget2DAsPNG(StereoTarget, *Output);
                    }
                }), .25f, false);
            }
        }
#endif
    }
}

void AStoryViewOverlay::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* Player = GetWorld()->GetFirstPlayerController();
    if (!Player || !Player->PlayerCameraManager) return;
    const FMinimalViewInfo& View = Player->PlayerCameraManager->GetCameraCacheView();
    const FVector Forward = View.Rotation.Vector();
    const FQuat Pose = View.Rotation.Quaternion();
    const FQuat Facing = FRotationMatrix::MakeFromXZ(Pose.GetRightVector(), -Forward).ToQuat();
    const bool bVR = GEngine && GEngine->XRSystem.IsValid()
        && GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*GetWorld());
    const bool bCanPresentStereo = bVR && GEngine->StereoRenderingDevice.IsValid()
        && GEngine->StereoRenderingDevice->IsStereoEnabled()
        && GEngine->StereoRenderingDevice->GetStereoLayers();
    bool bDrawStereo = bCanPresentStereo;
#if WITH_EDITOR
    bDrawStereo |= FParse::Param(FCommandLine::Get(), TEXT("XYCheckHeadsetLayer"));
#endif
    if (bDrawStereo)
    {
        if (!StereoTarget) InitStereoOverlay();
        if (StereoTarget && bStereoNeedsRedraw) DrawStereoOverlay();
    }
    const bool bStereoActive = bCanPresentStereo && StereoTarget;
    Rim->SetVisibility(bStereoActive);
    Mask->SetVisibility(!bStereoActive);
    Caption->SetVisibility(!bStereoActive && !LastCaption.IsEmpty());
    if (bStereoActive) return;

    const double Opening = bVR ? VRWidth
        : MaskDepth * 2. * FMath::Tan(FMath::DegreesToRadians(View.FOV * .5)) * .454;
    Mask->SetWorldTransform(FTransform(Facing, View.Location + Forward * MaskDepth,
        FVector(Opening * .04, Opening * .04, 1.)));
    const double CaptionOpening = Opening * CaptionDepth / MaskDepth;
    const FVector CaptionCenter = View.Location + Pose.RotateVector(FVector(CaptionDepth, 0., -.32 * CaptionOpening));
    const FQuat TowardViewer = Pose * FRotator(0., 180., 0.).Quaternion();
    Caption->SetWorldTransform(FTransform(TowardViewer, CaptionCenter,
        FVector(CaptionOpening * .82 / CaptionPixels.X)));
}

void AStoryViewOverlay::InitStereoOverlay()
{
    constexpr int32 Size = 1024;
    RimTexture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
    if (!RimTexture) return;
    RimTexture->NeverStream = true;
    auto& Bulk = RimTexture->GetPlatformData()->Mips[0].BulkData;
    auto* Pixels = static_cast<FColor*>(Bulk.Lock(LOCK_READ_WRITE));
    for (int32 Y = 0; Y < Size; ++Y)
    {
        for (int32 X = 0; X < Size; ++X)
        {
            const float U = FMath::Abs((X + .5f) / Size - .5f) * 3.f;
            const float V = FMath::Abs((Y + .5f) / Size - .5f) * 3.f;
            constexpr float Radius = .034f;
            const float A = U - (.5f - Radius);
            const float B = V - (.5f - Radius);
            const FVector2f Corner(FMath::Max(0.f, A), FMath::Max(0.f, B));
            const float Edge = Corner.Size() + FMath::Min(FMath::Max(A, B), 0.f) - Radius;
            const float Opacity = FMath::SmoothStep(-.019f, .018f, Edge);
            const float Lip = 1.f - FMath::SmoothStep(.002f, .026f, FMath::Abs(Edge - .041f));

            const float Along = FMath::Max(U, V);
            const float Across = FMath::Min(U, V);
            const float Mark = FMath::SmoothStep(.151f, .154f, Along) *
                (1.f - FMath::SmoothStep(.241f, .244f, Along)) *
                (1.f - FMath::SmoothStep(.00125f, .0025f, Across));
            const uint8 Alpha = uint8(255.f * FMath::Max(Opacity, .9f * Mark));
            Pixels[Y * Size + X] = FColor(uint8(42.f * Lip), uint8(47.f * Lip), uint8(51.f * Lip), Alpha);
        }
    }
    Bulk.Unlock();
    RimTexture->UpdateResource();

    StereoRimBrush.DrawAs = ESlateBrushDrawType::Image;
    StereoRimBrush.SetResourceObject(RimTexture);
    StereoRimBrush.SetImageSize(FVector2D(StereoPixels));
    StereoCaptionPlate = MakeCaption(StereoCaptionText, 27.f, StereoOpening * .82f);
    StereoCaptionText->SetText(LastCaption);
    StereoCaptionPlate->SetVisibility(LastCaption.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
    StereoWidget = SNew(SConstraintCanvas)
        + SConstraintCanvas::Slot()
            .Anchors(FAnchors(0.f, 0.f, 1.f, 1.f))
            .Offset(FMargin(0.f))
            [
                SNew(SImage).Image(&StereoRimBrush)
            ]
        + SConstraintCanvas::Slot()
            .Anchors(FAnchors(.5f, .5f))
            .Alignment(FVector2D(.5))
            .Offset(FMargin(0.f, StereoOpening * .32f, StereoOpening * .88f, 90.f))
            .ZOrder(1)
            [
                StereoCaptionPlate.ToSharedRef()
            ];
    StereoRenderer = new FWidgetRenderer(false, true);
    StereoTarget = FWidgetRenderer::CreateTargetFor(FVector2D(StereoPixels), TF_Bilinear, false);
    Rim->SetTexture(StereoTarget);
    bStereoNeedsRedraw = true;
}

void AStoryViewOverlay::DrawStereoOverlay()
{
    StereoRenderer->DrawWidget(StereoTarget, StereoWidget.ToSharedRef(), FVector2D(StereoPixels), 0.f);
    bStereoNeedsRedraw = false;
    Rim->MarkTextureForUpdate();
}
