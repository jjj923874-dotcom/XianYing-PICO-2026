from pathlib import Path
root=Path(__file__).resolve().parents[2]
p=root/'Source/XianYing/StoryMode.h'
s=p.read_text().replace(' virtual void GetCameraView',''' bool HavePose=false;
 double NeutralYaw=0, PrevYaw=0, ContinuousYaw=0;
 FRotator HeldView=FRotator::ZeroRotator;
 virtual void GetCameraView''').replace(' FStoryScene* Scene=', ' bool DiningOnly=false;\n FStoryScene* Scene=')
p.write_text(s)
p=p.with_suffix('.cpp')
s=p.read_text().replace('#include "StoryMode.h"','''#include "StoryMode.h"
#include "Engine/Engine.h"
#include "IXRTrackingSystem.h"
#include "Misc/ConfigCacheIni.h"''').replace('Camera->bLockToHmd=true','Camera->bLockToHmd=false').replace(' FRotator InputPose=GetRelativeRotation();',''' // The camera owns the constrained pose. Never feed the clamped pose back as tracking input.
 FRotator InputPose=HeldView;
 if(GEngine && GEngine->XRSystem.IsValid()){
  FQuat Q; FVector Position;
  if(GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId,Q,Position) && Q.IsNormalized()){
   FRotator Raw=Q.Rotator();
   if(!HavePose){NeutralYaw=PrevYaw=Raw.Yaw;HavePose=true;}
   ContinuousYaw+=FMath::FindDeltaAngleDegrees(PrevYaw,Raw.Yaw);
   PrevYaw=Raw.Yaw;
   Raw.Yaw=FMath::Clamp(ContinuousYaw,-18.,18.);
   HeldView=InputPose=StoryLimit(Raw);
  }
 }''').replace('NeutralYaw=PrevYaw','PrevYaw').replace(' Scene=new FStoryScene();',''' GConfig->GetBool(TEXT("XianYingPreview"),TEXT("DiningOnly"),DiningOnly,GGameIni);
 UE_LOG(LogTemp,Display,TEXT("XY12 DiningOnly=%d ManualXR=1"),int32(DiningOnly));
 Scene=new FStoryScene();''').replace(' if(Scene->Time<90.5f){',''' if(DiningOnly && !FParse::Param(FCommandLine::Get(),TEXT("StoryProof")) && Scene->Time+Delta>=43.5f){
  Scene->Audio->Stop();Scene->Wave->ResetAudio();
  auto Sound=Data(TEXT("dialog.pcm"));Scene->Wave->QueueAudio(Sound.GetData(),Sound.Num());
  Scene->Time=-1;Scene->LastPose=-1;Scene->Stage=-1;
  Scene->Update(0);
  UE_LOG(LogTemp,Display,TEXT("XY12 fourth chapter restarted"));
  return;
 }
 if(Scene->Time<90.5f){''').replace('N>50000','N>85000').replace('Indices>400000','Indices>510000')
s=s.replace('if(local>=5&&local<7)Lens->Probe.Yaw=35;', 'if(local>=5&&local<7)Lens->Probe.Yaw=20+50*(local-5);').replace('if(local>=7&&local<9)Lens->Probe.Yaw=-35;', 'if(local>=7&&local<9)Lens->Probe.Yaw=-20-50*(local-7);')
p.write_text(s)
p=p.with_suffix('.h');p.write_text(p.read_text().replace('NeutralYaw=0, ',''))
p=root/'Config/DefaultEngine.ini'
p.write_text(p.read_text().replace('GameDefaultMap=/Game/XianYing/Maps/Production/L_Darkroom.L_Darkroom','GameDefaultMap=/Game/XianYing/Maps/Tests/L_VR45.L_VR45').replace('GlobalDefaultGameMode=/Game/XRFramework/Blueprints/BP_XRGameMode.BP_XRGameMode_C','GlobalDefaultGameMode=/Script/XianYing.StoryMode').replace('com.xianying.five','com.xianying.diningpreview').replace('ApplicationDisplayName=XianYing Five','ApplicationDisplayName=XianYing 04'))
p=root/'Config/DefaultGame.ini'
p.write_text(p.read_text()+'\n[XianYingPreview]\nDiningOnly=True\n')
