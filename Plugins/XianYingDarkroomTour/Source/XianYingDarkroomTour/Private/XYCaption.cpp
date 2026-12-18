#include "XYCaption.h"
#include "MemoryArrival.h"
#include "RHI.h"
#include "XYFinderMark.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "IXRTrackingSystem.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"

UProceduralMeshComponent* FXYCaption::Show(AActor* Owner,const TCHAR* Id,double Seconds,const FMinimalViewInfo& View,double Depth,UFinderRimLayer* Rim,float WidthCm,bool Prompt)
{
    auto* CaptionPlane=Plane.Get();
    if (!CaptionPlane) {
        if(Tried)return nullptr;
        Tried=true;
        TArray<uint8> Bytes;
        const FString File=FPaths::ProjectContentDir()/TEXT("Story45")/(FString(Id)+TEXT("_Cues.bin"));
        if (!FFileHelper::LoadFileToArray(Bytes,*File) || Bytes.Num()<8) return nullptr;
        FMemoryReader R(Bytes);
        int32 N=0; R<<N<<AtlasHeight;
        if (N<1 || N>128 || AtlasHeight<1 || AtlasHeight>4096 || Bytes.Num()!=8+20*N+3840*AtlasHeight) return nullptr;
        Captions.SetNum(N);
        for (auto& C:Captions) R<<C.Start<<C.Stop<<C.Top<<C.Bottom<<C.Width;
        for(const auto& C:Captions)
            if(!(C.Start<C.Stop) || C.Top<0 || C.Bottom>AtlasHeight || C.Top>=C.Bottom || C.Width<=0 || C.Width>960) return nullptr;
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/XianYing/Cinematics/VR45/M_Caption15.M_Caption15"));
        if (!Base) return nullptr;
        auto* Tex=UTexture2D::CreateTransient(960,AtlasHeight,PF_B8G8R8A8,NAME_None,TConstArrayView64<uint8>(Bytes.GetData()+R.Tell(),3840*AtlasHeight));
        Tex->SRGB=true;Tex->AddressX=TA_Clamp;Tex->AddressY=TA_Clamp;Tex->UpdateResource();
        CaptionPlane=NewObject<UProceduralMeshComponent>(Owner);
        CaptionPlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        CaptionPlane->SetTranslucentSortPriority(32760);CaptionPlane->SetCastShadow(false);CaptionPlane->RegisterComponent();
        auto* Mat=CaptionPlane->CreateDynamicMaterialInstance(0,Base);
        Mat->SetTextureParameterValue(TEXT("Picture"),Tex);
        Mat->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);

        Bytes.RemoveAt(0,8+20*N,EAllowShrinking::No);
        Pixels=MoveTemp(Bytes);
        Plane=CaptionPlane;
        UE_LOG(LogTemp,Display,TEXT("XY17 atlas %s %d"),Id,N);
    }
    const int32 Now=Captions.IndexOfByPredicate([Seconds](const FCue14& C){return Seconds>=C.Start && Seconds<C.Stop;});
    InXR=GEngine && GEngine->XRSystem.IsValid() && GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*Owner->GetWorld());
    bool Exercise=InXR;
#if WITH_EDITOR
    Exercise |= FParse::Param(FCommandLine::Get(),TEXT("XYFiveCheck"));
#endif
    if(Exercise) Compose(Owner,Rim,WidthCm,Now,Prompt,Depth);
    if(!InXR && Overlay.IsValid())Overlay->SetVisibility(false);
    CaptionPlane->SetVisibility(Now>=0 && !InXR);
    if (Now<0) return CaptionPlane;
    if (Now!=ActiveCaption) {
        const auto& C=Captions[Now];
        const double x=C.Width/1920.,z=(C.Bottom-C.Top)/960.;
        const double a=(C.Top+.5)/AtlasHeight,b=(C.Bottom-.5)/AtlasHeight;
        TArray<FVector> V={{0,-x,z*.5},{0,x,z*.5},{0,x,-z*.5},{0,-x,-z*.5}};
        TArray<FVector2D> UV={{.5-x,a},{.5+x,a},{.5+x,b},{.5-x,b}};
        CaptionPlane->CreateMeshSection(0,V,{0,1,2,0,2,3},{},UV,{FColor::White,FColor::White,FColor::White,FColor::White},{},false);
        ActiveCaption=Now;
    }

    // Hold the standard aperture even during the wide reveal. The block centre
    // is one sixth of the aperture below the reticle regardless of line count.
    const bool VR=GEngine && GEngine->XRSystem.IsValid() && GEngine->XRSystem->IsHeadTrackingAllowedForWorld(*Owner->GetWorld());
    const double Width=Depth*(109./120.)*XYFinderMark::ApertureScale*(VR?1.:FMath::Tan(FMath::DegreesToRadians(View.FOV*.5)));
    CaptionPlane->SetWorldTransform(FTransform(View.Rotation.Quaternion(),View.Location+View.Rotation.RotateVector(FVector(Depth,0,-Width/6.)),FVector(1,.72*Width,.72*Width)));
#if WITH_EDITOR
    if(FParse::Param(FCommandLine::Get(),TEXT("XYFiveCheck"))){
        const FVector Local=View.Rotation.UnrotateVector(CaptionPlane->GetComponentLocation()-View.Location);
        checkf(FMath::IsNearlyEqual(Local.X,Depth,.001) && FMath::IsNearlyZero(Local.Y,.001) && FMath::IsNearlyEqual(Local.Z/Width,-1./6.,.0001),TEXT("Caption drift"));
        if(Now!=Logged){
            Logged=Now;
            UE_LOG(LogTemp,Display,TEXT("XY17 line %s %d t=%.2f"),Id,Now,Seconds);
            if(Now==1 || (Now==12 && FString(Id)==TEXT("Story")))
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("Cap%s%d.png"),Id,Now),false,false);
        }
    }
#endif
    return CaptionPlane;
}

// Render text and the surround into one compositor texture. Only the clear
// centre changes with dialogue. No scene depth, no second HUD in the eye buffer.
void FXYCaption::Compose(AActor* Owner,UFinderRimLayer* Rim,float WidthCm,int32 Now,bool Prompt,double Depth)
{
    const int32 Size=Rim?2048:1200, Patch=608;
    const double Aperture=109.*XYFinderMark::ApertureScale;
    const float Width=Rim?WidthCm:float(Aperture);
    auto* Layer=Overlay.Get();
    if(!Layer){
        Layer=Rim?Rim:NewObject<UFinderRimLayer>(Owner);
        if(!Rim){
            Layer->SetupAttachment(Owner->GetRootComponent());
            Layer->RegisterComponent();
        }
        Layer->bSupportsDepth=false;
        Layer->bNoAlphaChannel=false;
        Layer->SetPriority(22);
        Layer->SetRelativeLocation(FVector(Rim?Depth:120.,0,0));
        Overlay=Layer;
    }
    Layer->SetVisibility(InXR && (Rim || Now>=0 || Prompt));
    if(Now==PreviousLine && PreviousPrompt==Prompt && Width==PreviousWidth && Composite.IsValid())return;
    const bool Rebuild=PreviousWidth!=Width || !Composite.IsValid();
    PreviousLine=Now;PreviousPrompt=Prompt;PreviousWidth=Width;
    const double Span=Rim?Width*3.:Aperture*1.2;
    const double Unit=Size*Aperture/Span;
    const int32 Centre=Size/2;
    // Keep the text at a constant angular size including the wide cut.
    const int32 Region=Rim?Patch:Size;
    const int32 Offset=(Size-Region)/2;
    TArray<FColor> Panel;
    Panel.SetNumZeroed(Region*Region);
    auto Paint=[&](const FCue14& Cue,int32 Cy,bool IsPrompt){
        const double Scale=Unit*(IsPrompt?.82:.72)/960.;
        const int32 W=FMath::RoundToInt(Cue.Width*Scale), H=FMath::RoundToInt((Cue.Bottom-Cue.Top)*Scale);
        const int32 X0=Region/2-W/2,Y0=Cy-H/2;
        for(int32 Y=-3;Y<H+3;++Y)for(int32 X=-4;X<W+4;++X){
            const int32 I=X0+X,J=Y0+Y;
            if(I<0||J<0||I>=Region||J>=Region)continue;
            FColor C(0,0,0,0);
            if(X>=0 && X<W && Y>=0 && Y<H){
                const int32 U=FMath::Clamp(FMath::FloorToInt(480+(X+.5-W*.5)/Scale),0,959);
                const int32 V=FMath::Clamp(Cue.Top+FMath::FloorToInt((Y+.5)/Scale),Cue.Top,Cue.Bottom-1);
                FMemory::Memcpy(&C,Pixels.GetData()+(V*960+U)*4,4);
            }
            const int32 A=C.A;
            C.R=uint8(C.R*A/255); C.G=uint8(C.G*A/255); C.B=uint8(C.B*A/255);
            C.A=uint8(A+(255-A)*(IsPrompt?190:105)/255);
            Panel[J*Region+I]=C;
        }
    };
    if(Now>=0) Paint(Captions[Now],Region/2+FMath::RoundToInt(Unit/6.),false);
    if(Prompt)Paint(Captions.Last(),Region/2,true);
    if(Rebuild){
        TArray<FColor> Full; Full.SetNumZeroed(Size*Size);
        if(Rim)for(int32 Y=0;Y<Size;++Y)for(int32 X=0;X<Size;++X){
            const float Edge=FMath::Max(FMath::Abs(X+.5f-Centre),FMath::Abs(Y+.5f-Centre))*3.f/Size;
            const uint8 A=uint8(255.f*FMath::SmoothStep(0.f,.033f,Edge-.49f));
            const uint8 L=uint8((6.f+32.f*FMath::Max(0.f,1.f-FMath::Abs(Edge-.541f)*62.f))*A/255.f);
            Full[Y*Size+X]=FColor(L,L,L,A);
        }
        for(int32 Y=0;Y<Region;++Y)FMemory::Memcpy(Full.GetData()+(Y+Offset)*Size+Offset,Panel.GetData()+Y*Region,Region*4);
        auto* T=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8,NAME_None,TConstArrayView64<uint8>((const uint8*)Full.GetData(),Size*Size*4));
        T->NeverStream=true;T->SRGB=true;T->UpdateResource();
        Composite=T;
        Layer->SetTexture(T);
        Layer->SetQuadSize(FVector2D(Span,Span));
    }else{
        auto* Area=new FUpdateTextureRegion2D(Offset,Offset,0,0,Region,Region);
        auto* Bytes=(uint8*)FMemory::Malloc(Region*Region*4);
        FMemory::Memcpy(Bytes,Panel.GetData(),Region*Region*4);
        Composite->UpdateTextureRegions(0,1,Area,Region*4,4,Bytes,[](uint8* Data,const FUpdateTextureRegion2D* Rect){FMemory::Free(Data);delete Rect;});
    }
#if WITH_EDITOR
    if(Prompt || Now==1){
        const FString File=FString::Printf(TEXT("Layer_%s_%d_%d.bmp"),Prompt?TEXT("Prompt"):TEXT("Speech"),int32(Width),Captions.Num());
        FFileHelper::CreateBitmap(*(FPaths::ProjectSavedDir()/File),Region,Region,Panel.GetData());
    }
    if(Prompt)checkf(Panel[Region/2*Region+Region/2].A>0,TEXT("Prompt not centered"));
    if(!Prompt && Now<0)checkf(Panel[Region/2*Region+Region/2].A==0,TEXT("Prompt stale"));
    UE_LOG(LogTemp,Display,TEXT("XY18 panel %d cue %d prompt %d"),Captions.Num(),Now,int(Prompt));
#endif
}
