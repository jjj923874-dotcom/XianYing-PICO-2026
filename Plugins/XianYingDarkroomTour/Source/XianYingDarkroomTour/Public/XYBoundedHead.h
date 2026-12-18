#pragma once
#include "CoreMinimal.h"
// Integrate only changes in the raw sensor yaw. Never feed the limited view back.
struct FXYBoundedHead
{
    bool Initialized=false;
    double LastYaw=0, Yaw=0;
    FRotator Held=FRotator::ZeroRotator;
    FQuat Update(const FQuat& Pose, bool Valid)
    {
        if(Valid && !Pose.ContainsNaN() && Pose.IsNormalized()){
            const FRotator Raw=Pose.Rotator();
            if(!Initialized){ LastYaw=Raw.Yaw; Yaw=Raw.Yaw; Initialized=true; }
            if(FMath::Abs(Raw.Pitch)<85.){
                Yaw+=FMath::FindDeltaAngleDegrees(LastYaw,Raw.Yaw);
                LastYaw=Raw.Yaw;
                Held.Yaw=FMath::Clamp(Yaw,-18.,18.);
                Held.Roll=FMath::Clamp(Raw.Roll,-18.,18.);
            }
            Held.Pitch=FMath::Clamp(Raw.Pitch,-18.,18.);
        }
        return Held.Quaternion();
    }
};
