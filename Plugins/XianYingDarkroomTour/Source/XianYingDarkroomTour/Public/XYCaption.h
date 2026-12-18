#pragma once
#include "CoreMinimal.h"
class UProceduralMeshComponent;
struct FMinimalViewInfo;
struct XIANYINGDARKROOMTOUR_API FXYCaption
{
    struct FCue14 { float Start, Stop; int32 Top, Bottom, Width; };
    TArray<FCue14> Captions;
    TWeakObjectPtr<UProceduralMeshComponent> Plane;
    int32 ActiveCaption=-1, AtlasHeight=0;
    int32 Logged=-1;
    bool Tried=false, InXR=false;
    TWeakObjectPtr<class UFinderRimLayer> Overlay;
    TWeakObjectPtr<class UTexture2D> Composite;
    TArray<uint8> Pixels;
    int32 PreviousLine=-2;
    bool PreviousPrompt=false;
    float PreviousWidth=0;
    void Compose(AActor* Owner,class UFinderRimLayer* Rim,float Width,int32 Now,bool Prompt,double Depth);
    UProceduralMeshComponent* Show(AActor* Owner,const TCHAR* Id,double Seconds,const FMinimalViewInfo& View,double Depth,class UFinderRimLayer* Rim=nullptr,float WidthCm=0,bool Prompt=false);
};
