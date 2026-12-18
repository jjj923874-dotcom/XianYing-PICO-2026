#pragma once
#include "CoreMinimal.h"
namespace XYFinderMark {
inline constexpr float ApertureScale=1.12f;
inline void Append(double Depth,double Width,TArray<FVector>& Vertices,TArray<int32>& Indices,TArray<FColor>& Colors){
    // All distances are fractions of the clear aperture. Use adjoining faces to avoid z-fighting.
    for(int Axis=0;Axis<2;++Axis)for(int Sign:{-1,1}){
        auto Rect=[&](double Start,double End,double L,double H,uint8 Shade){
            const int32 First=Vertices.Num();
            for(const auto& Q:{FVector2D(Start,L),FVector2D(End,L),FVector2D(End,H),FVector2D(Start,H)}){
                Vertices.Emplace(Depth,Width*(Axis?Q.Y:Sign*Q.X),Width*(Axis?Sign*Q.X:Q.Y));
                Colors.Emplace(Shade,Shade,Shade,255);
            }
            Indices.Append({First,First+1,First+2,First,First+2,First+3});
        };
        Rect(.006,.008,-.005,.005,7);
        Rect(.008,.034,-.005,-.0028,7);
        Rect(.008,.034,-.0028,.0028,255);
        Rect(.008,.034,.0028,.005,7);
        Rect(.034,.036,-.005,.005,7);
    }
}
}
