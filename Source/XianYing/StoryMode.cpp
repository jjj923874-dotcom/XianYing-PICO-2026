#include "StoryMode.h"
#include "Engine/Engine.h"
#include "IXRTrackingSystem.h"
#include "Misc/ConfigCacheIni.h"
#include "XYFinderMark.h"
#include "XYCaption.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWaveProcedural.h"
#include "Kismet/GameplayStatics.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Engine/World.h"
#include "UnrealClient.h"

namespace {
using Mesh=UProceduralMeshComponent;
using MID=UMaterialInstanceDynamic;
float Ease(float x,double a,double b){float u=float(FMath::Clamp((x-a)/(b-a),0.,1.));return u*u*(3-2*u);}
TArray<uint8> Data(const FString& Name){
 TArray<uint8> Buf;
 if(!FFileHelper::LoadFileToArray(Buf,*(FPaths::ProjectContentDir()/TEXT("Story45")/Name)))
 UE_LOG(LogTemp,Fatal,TEXT("Missing Story45/%s"),*Name);
 return Buf;
}
struct Performer {
 Mesh* Part=nullptr;
 int32 N=0,Frames=0;float Start=0;
 TArray<int16> Positions;
 TArray<FVector> V;
 void Load(Mesh* Target,const TCHAR* Name){
  Part=Target;auto Bytes=Data(Name);FMemoryReader Ar(Bytes);
  int32 Indices=0;Ar<<N<<Indices<<Frames<<Start;
  if(N<=0||N>85000||Frames<1||Frames>1000||Indices<=0||Indices>510000||Bytes.Num()!=16+N*9+Indices*4+N*Frames*6)UE_LOG(LogTemp,Fatal,TEXT("Invalid 45 actor"));
  TArray<FVector2D> UV;TArray<int32> Tri;TArray<FColor> Colors;
  for(int i=0;i<N;i++){float x,y;Ar<<x<<y;UV.Emplace(x,y);}
  Tri.SetNumUninitialized(Indices);Ar.Serialize(Tri.GetData(),Indices*4);
  for(int i=0;i<N;i++){uint8 c;Ar<<c;Colors.Emplace(c,c,c,255);}
  Positions.SetNumUninitialized(N*Frames*3);Ar.Serialize(Positions.GetData(),Positions.Num()*2);
  V.SetNumUninitialized(N);Pose(Start,false);
  Part->CreateMeshSection(0,V,Tri,{},UV,Colors,{},false);
 }
 void Pose(float t,bool update=true){
  float f=FMath::Clamp((t-Start)*(Frames-1)/(30.5f-Start),0.f,float(Frames-1));
  int32 lo=int32(f);float k=f-lo;
  const int16* p=Positions.GetData()+lo*N*3;const int16* q=lo+1<Frames?p+N*3:p;
  for(auto& pt:V){
   pt=FVector(p[0]+k*(q[0]-p[0]),p[1]+k*(q[1]-p[1]),p[2]+k*(q[2]-p[2]))*.01;
   p+=3;q+=3;
  }
  if(update)Part->UpdateMeshSection(0,V,{},{},{},{});
 }
};
}
struct FStoryScene {
 AStoryViewer* Owner=nullptr;UMaterialInterface* Base=nullptr;
 TMap<FString,UTexture2D*> Textures;
 TArray<MID*> Dining,Living;
 TArray<Mesh*> First,Second;
 Mesh* MovingSeat=nullptr;
 TArray<Mesh*> Frame;
 TArray<MID*> Borders;
 TArray<Mesh*> Paper;
 TArray<MID*> PaperMat;
 TArray<FVector> PV[2];TArray<FVector2D> PU[2];
 Performer Grandpa,Boy;
 USoundWaveProcedural* Wave=nullptr;UAudioComponent* Audio=nullptr;
 float Time=-1,LastPose=-1;
 int Stage=-1;
 UCameraComponent* Eyes=nullptr;
 FXYCaption Words;
 Mesh* Finder=nullptr;
 TArray<AActor*> Kitchens,Walls;
 void ShowWall(bool visible){
  for(auto* K:Walls)if(IsValid(K)){
   K->SetActorHiddenInGame(!visible);
   K->GetRootComponent()->SetVisibility(visible,true);
  }
 }
 void ShowKitchen(bool visible){
  for(auto* K:Kitchens)if(IsValid(K)){
   K->SetActorHiddenInGame(!visible);
   K->GetRootComponent()->SetVisibility(visible,true);
  }
 }
 void BuildFinder(){
  Eyes=Owner->FindComponentByClass<UCameraComponent>();
  Finder=Make(TEXT("white"),FLinearColor::White);
  Finder->AttachToComponent(Eyes,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
  // Match the living-room opening while keeping the frame in front of the paper.
  constexpr double depth=70,half=depth*109/240*XYFinderMark::ApertureScale;
  TArray<FVector> points;TArray<int32> tri;TArray<FColor> colors;
  int rings=0;
  auto contour=[&](double offset,int shade){
   const int first=points.Num();
   for(int corner=0;corner<4;corner++){
    double cy=(corner==0||corner==3?1:-1)*(half-3.4);
    double cz=(corner<2?1:-1)*(half-3.4);
    for(int s=0;s<=16;s++){
     double angle=(corner+s/16.)*UE_HALF_PI;
     double r=3.4+offset;
     points.Emplace(depth,cy+r*FMath::Cos(angle),cz+r*FMath::Sin(angle));
     colors.Emplace(shade,shade,shade,255);
    }
   }
   if(rings++)for(int k=0;k<68;k++){
    int a=first+k,b=first+(k+1)%68;
    tri.Append({a-68,b-68,b,a-68,b,a});
   }
  };
  contour(0,13);contour(.23,39);contour(.52,6);contour(1.15,2);
  contour(2.5,3);contour(3.25,10);contour(3.8,3);contour(5,0);contour(800,0);
  for(int sy:{-1,1})for(int sz:{-1,1}){
   auto tab=[&](double y0,double z0,double y1,double z1){
    int a=points.Num();
    for(auto p:{FVector2D(y0,z0),FVector2D(y0,z1),FVector2D(y1,z1),FVector2D(y1,z0)}){
     points.Emplace(depth,sy*(half-p.X),sz*(half-p.Y));colors.Emplace(136,135,126,255);
    }
    tri.Append({a,a+1,a+2,a,a+2,a+3});
   };
   tab(3,3,7,3.22);tab(3,3.22,3.22,7);
  }
  XYFinderMark::Append(depth,half*2,points,tri,colors);
  Finder->CreateMeshSection(0,points,tri,{}, {},colors,{},false);
 }

 Mesh* Make(const FString& Key,FLinearColor Tint,TArray<MID*>* Group=nullptr){
  auto* M=NewObject<Mesh>(Owner);M->SetupAttachment(Owner->GetRootComponent());
  M->SetMobility(EComponentMobility::Movable);M->SetCollisionEnabled(ECollisionEnabled::NoCollision);M->SetCastShadow(false);M->RegisterComponent();
  if(!Textures.Contains(Key)){
   auto B=Data(Key+TEXT(".bin"));int32 W,H;FMemory::Memcpy(&W,B.GetData(),4);FMemory::Memcpy(&H,B.GetData()+4,4);
   if(W<1||H<1||W>4096||H>4096||B.Num()!=W*H*4+8)UE_LOG(LogTemp,Fatal,TEXT("Invalid texture"));
   if(Key==TEXT("living")&&W==2304){
    for(int y=40;y<349;y++)for(int x=1069;x<1293;x++){
     uint8* pixel=B.GetData()+8+(y*W+x)*4;
     if(pixel[2]>204&&pixel[1]<84&&pixel[0]<95)FMemory::Memcpy(pixel,pixel-246*4,4);
    }
   }
   auto* T=UTexture2D::CreateTransient(W,H,PF_B8G8R8A8,NAME_None,TConstArrayView64<uint8>(B.GetData()+8,B.Num()-8));
   T->AddressX=TA_Clamp;T->AddressY=TA_Clamp;T->SRGB=true;T->UpdateResource();Textures.Add(Key,T);
  }
  auto* D=M->CreateDynamicMaterialInstance(0,Base);
  D->SetTextureParameterValue(TEXT("Picture"),Textures[Key]);D->SetVectorParameterValue(TEXT("Tint"),Tint);
  if(Group)Group->Add(D);
  if(Group==&Dining)First.Add(M);
  if(Group==&Living){Second.Add(M);M->SetVisibility(false);}
  return M;
 }
 Mesh* Panel(const TCHAR* Key,FVector Center,double W,double H,TArray<MID*>& Group,float Yaw=0,float Pitch=0){
  auto* M=Make(Key,FLinearColor::White,&Group);
  M->CreateMeshSection(0,{{0,-W/2,H/2},{0,W/2,H/2},{0,W/2,-H/2},{0,-W/2,-H/2}},{0,1,2,0,2,3},{},{{0,0},{1,0},{1,1},{0,1}}, {},{},false);
  M->SetRelativeLocationAndRotation(Center,FRotator(Pitch,Yaw,0));return M;
 }
 Mesh* Box(FVector P,FVector Size,FColor Color,TArray<MID*>& Group){
  auto* M=Make(TEXT("white"),FLinearColor::White,&Group);
  TArray<FVector> V;TArray<FColor>C;
  for(int i=0;i<8;i++){V.Add(FVector((i&1)?.5:-.5,(i&2)?.5:-.5,(i&4)?.5:-.5));C.Add(Color);}
  M->CreateMeshSection(0,V,{0,2,3,0,3,1,4,5,7,4,7,6,0,1,5,0,5,4,2,6,7,2,7,3,0,4,6,0,6,2,1,3,7,1,7,5},{},{},C,{},false);
  M->SetRelativeLocation(P);M->SetRelativeScale3D(Size);return M;
 }
 void Seat(bool moving){
  Performer StaticSeat;
  Mesh* Part=Make(TEXT("Chair_Walnut"),FLinearColor::White,&Dining);
  StaticSeat.Load(Part,moving?TEXT("Chair_B.mesh"):TEXT("Chair_G.mesh"));
  Part->SetRelativeLocation(FVector(232,moving?55.6:-20.3,0));
  if(moving)MovingSeat=Part;
 }
 void Room(TArray<MID*>& G,bool live){
  // front at X=320, width 600. Side walls, beams and floor in world space
  Panel(live?TEXT("living"):TEXT("dine"),FVector(320,0,live?10:13),600,live?282:293,G);
  FColor plum(54,24,54),oak(88,39,21),warm(147,87,49);
  Box({0,0,-133},{650,604,4},oak,G);
  for(int i=-10;i<=10;i++)Box({i*30.,0,-131},{29.7,600,.6},FColor(99+(i%3)*6,45,31),G);
  Box({0,0,169},{650,610,4},plum,G);
  Box({-321,0,15},{4,600,310},plum,G);
  for(int s:{-1,1}){
   Box({0,s*302.,15},{644,4,310},plum,G);
   Box({0,s*298.,-124},{644,4,14},oak,G);
   Box({0,s*297.,145},{644,7,15},oak,G);
   for(int j=-2;j<=2;j++)Box({j*130.,s*297.,10},{8,7,295},oak,G);
   for(int j=0;j<4;j++){
    double x=-185+j*115;
    Box({x,s*294.,25},{88,5,133},warm,G);
    Box({x,s*290.,25},{81,4,125},FColor(192,119,68),G);
    for(int a=-1;a<=1;a++)Box({x+a*39.,s*286.,25},{3,4,126},oak,G);
    for(int a=-1;a<=1;a++)Box({x,s*286.,25+a*58.},{82,4,3},oak,G);
   }
   for(int j=0;j<3;j++)Box({-299,s*(65.+j*70),-55},{35,68,149},oak,G);
  }
  Box({0,0,155},{635,603,6},plum,G);
  for(int j=-2;j<=2;j++)Box({j*118.,0,148},{9,604,9},oak,G);
 }
 void Print(int j,float t,bool init){
  auto& V=PV[j];auto& UV=PU[j];V.Reset();UV.Reset();
  TArray<int32> Tr;
  float p=.39f*Ease(t,43.5,44.33)+.21f*Ease(t,44.41,44.92)+.4f*Ease(t,44.96,45.78);
  float gone=Ease(t,45.74,47.27),center=Ease(t,45.89,47.28),crop=Ease(t,47.28,49.22);
  float fly=Ease(t,50.9,56.55);
  float size=FMath::Lerp(46.f,86.f,Ease(t,30.5,40.6));
  float X=FMath::Lerp(162.f,106.f,Ease(t,30.5,33.4));
  int side=j?1:-1;
  for(int i=0;i<=256;i++){
   float y=i/256.f;
   float mid=.502f+.041f*FMath::Exp(-FMath::Square((y-.53f)*18))+.012f*FMath::Sin(i*.13f)+.005f*FMath::Sin(i*1.72f)+.003f*FMath::Cos(i*3.1f);
   float pull=FMath::Pow(FMath::Max(0.f,p*1.12f-y),1.14f);
   for(int a=0;a<3;a++){
    float u=a==0?(j?1.f:0.f):mid+(a==1?side*.003f:0);
    float fx=(u-.5f)*size+side*pull*8*(1-center)+(j?gone*27:center*21.5f);
    float fz=(.5f-y)*size*1.018f-(j?gone*22:0)+side*pull*2*(1-center);
    float depth=X-(a?pull*2:0)*(1-center);
    float axis=a==0?-.5f:(a==1?.493f:.5f);
    if(!j){
     fx=FMath::Lerp(fx,axis*47,crop);fz=FMath::Lerp(fz,(.5f-y)*64,crop);
     u=FMath::Lerp(u,(0.329f+axis*.335f),crop);
     y= i/256.f;
    }
    float vv=j?y:FMath::Lerp(y,(.275f+(y-.5f)*.456f),crop);
    V.Emplace(depth,fx,fz);UV.Emplace(u,vv);
    if(init&&i&&a){int b=V.Num()-1;Tr.Append({b-4,b-3,b,b-4,b,b-1});}
   }
  }
  if(init)Paper[j]->CreateMeshSection(0,V,Tr,{},UV,{}, {},false);
  else Paper[j]->UpdateMeshSection(0,V,{},UV,{},{});
  Paper[j]->SetVisibility(t>=30.5f&&(!j||gone<1));
  PaperMat[j]->SetScalarParameterValue(TEXT("Grey"),Ease(t,48.78,50.43));
  float val=(j?1-gone:1)*(1-Ease(t,85,87.45));
  PaperMat[j]->SetVectorParameterValue(TEXT("Tint"),FLinearColor(val,val,val));
  const double k=1-.38*fly;
  Paper[j]->SetRelativeScale3D(FVector(k));
  Paper[j]->SetRelativeLocation(FVector(106*(1-k)+62*fly,-5*fly,52.7*fly));
 }
 void Start(AStoryViewer* A){
  Owner=A;Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/XianYing/Cinematics/VR45/M_Story.M_Story"));
  if(!Base)UE_LOG(LogTemp,Fatal,TEXT("VR45 missing material"));
  BuildFinder();
  UGameplayStatics::GetAllActorsWithTag(A->GetWorld(),TEXT("XY12Kitchen"),Kitchens);
  UE_LOG(LogTemp,Display,TEXT("XY12 kitchen actors %d"),Kitchens.Num());
  if(Kitchens.IsEmpty()){Room(Dining,false);}
  else {Box(FVector(160,0,-143),FVector(640,840,1),FColor(52,9,44),Dining);}
  UGameplayStatics::GetAllActorsWithTag(A->GetWorld(),TEXT("XY13Wall"),Walls);
  UE_LOG(LogTemp,Display,TEXT("XY13 wall actors %d"),Walls.Num());
  if(Walls.IsEmpty()){Room(Living,true);}
  else {
   for(double side:{-1.,1.}){
    Box({0,side*990.,0},{2000,5,1600},FColor(200,113,85),Living);
    Box({side*990.,0,0},{5,2000,1600},FColor(200,113,85),Living);
   }
  }
  Seat(false);Seat(true);
  Grandpa.Load(Make(TEXT("g"),FLinearColor::White,&Dining),TEXT("g.mesh"));
  Boy.Load(Make(TEXT("b"),FLinearColor::White,&Dining),TEXT("b.mesh"));
  // Raise the whole dining set together, including the moving chair.
  for(auto* M:First)M->AddRelativeLocation(FVector(-57,0,46));
  for(int j=0;j<2;j++){Paper.Add(Make(TEXT("print"),FLinearColor::White,&PaperMat));Print(j,0,true);}
  Frame.Add(Box({106.35,0,0},{.45,53,70},FColor(202,193,178),Borders));
  Frame.Add(Box({107.5,0,0},{1.6,61,83},FColor(14,12,11),Borders));
  for(int j:{-1,1}){
   Frame.Add(Box({105.8,j*28.5,0},{2,4,83},FColor(9,8,8),Borders));
   Frame.Add(Box({105.8,0,j*38.25},{2,54,6.5},FColor(13,12,12),Borders));
  }
  for(auto* M:Frame)M->SetVisibility(false);
  Wave=NewObject<USoundWaveProcedural>(A);Wave->SetSampleRate(48000);Wave->NumChannels=2;Wave->Duration=87.5f;Wave->bLooping=false;
  auto Sound=Data(TEXT("dialog.pcm"));Wave->QueueAudio(Sound.GetData(),Sound.Num());
  Audio=NewObject<UAudioComponent>(A);Audio->bAutoActivate=false;Audio->bAllowSpatialization=false;Audio->SetSound(Wave);Audio->RegisterComponent();
  Update(0);
 }
 void Update(float dt){
  float prev=Time;Time+=dt;
#if !WITH_EDITOR
  if(prev>0.2f&&Time<87.48f&&Audio->IsPlaying()){
   float clock=87.50933f-Wave->GetAvailableAudioByteCount()/192000.f;
   if(clock>0.15f && clock<87.46f&&clock>prev)Time=clock;
  }
#endif
  if(prev<0&&Time>=0)Audio->Play();
  float t=FMath::Max(0.f,Time);
  int mark=t<18.4?0:t<30.5?1:t<43.5?2:t<50.9?3:t<56.55?4:t<85?5:6;
  if(mark!=Stage){
   Finder->SetVisibility(mark<3); ShowKitchen(mark<2);ShowWall(mark>=3);
   if(mark>=2){for(auto* M:First)M->SetVisibility(false);}
   if(mark>=3){for(auto* M:Second)M->SetVisibility(true);}
   UE_LOG(LogTemp,Display,TEXT("Viewfinder visible=%d time=%.3f"),int32(Finder->IsVisible()),t);
   Stage=mark;UE_LOG(LogTemp,Display,TEXT("VR45 stage %d at %.3f"),mark,t);}
  if(LastPose<30.5f && (t-LastPose>=.032f || t>=30.5f)){
   Grandpa.Pose(t);if(t>=18.4)Boy.Pose(t);LastPose=t;
   float pull=Ease(t,4.44,5.28),move=Ease(t,19.83,20.6);
   FRotator R(0,-15+9*pull+6*move,0);
   MovingSeat->SetRelativeLocationAndRotation(FVector(185.5-8*pull-8.2*move,55.6-10.1*pull-21.5*move,46),R);
  }
  Boy.Part->SetVisibility(t>=18.4&&t<30.5);
  if(prev<0||(t>=30.5&&prev<33.6)){
   float d=1-Ease(t,30.5,33.5);
   for(auto* M:Dining)M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(d,d,d));
  }
  if(t>=30.5&&prev<56.6){
   Print(0,t,false);Print(1,t,false);
   float fly=Ease(t,50.9,56.55);
   for(int i=0;i<Frame.Num();i++){
    auto* M=Frame[i];M->SetVisibility(t>=49.2);
    FVector P=i==0?FVector(106.35,0,0):i==1?FVector(107.5,0,0):i%2==0?FVector(105.8,i==2?-28.5:28.5,0):FVector(105.8,0,i==3?-38.25:38.25);
    const double k=1-.38*fly;
    const FVector dims=i==0?FVector(.45,53,70):i==1?FVector(1.6,61,83):i%2==0?FVector(2,4,83):FVector(2,54,6.5);
    M->SetRelativeScale3D(dims*k);
    M->SetRelativeLocation(P*k+FVector(106*(1-k)+62*fly,-5*fly,52.7*fly));
   }
  }
  if(t>=85&&prev<87.6)Print(0,t,false);
  float grey=1-Ease(t,56.55,72.7),end=1-Ease(t,85,87.45);
  float light=Ease(t,43.5,45)*end;
  if(Eyes){
   auto& PP=Eyes->PostProcessSettings;
   PP.bOverride_ColorSaturation=true;
   PP.ColorSaturation=FVector4(1,1,1,1-.75f*grey*Ease(t,49,55));
   PP.bOverride_AutoExposureBias=true;
   PP.AutoExposureBias=.15f-16.f*(1-end);
  }
  for(auto* M:Living){M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(light,light,light));M->SetScalarParameterValue(TEXT("Grey"),grey);}
  for(auto* M:Borders){M->SetVectorParameterValue(TEXT("Tint"),FLinearColor(end,end,end));M->SetScalarParameterValue(TEXT("Grey"),1);}
 }
};
static FRotator StoryLimit(FRotator Raw,double Limit){
 Raw.Normalize();
 return FRotator(FMath::Clamp(Raw.Pitch,-18.,18.),FMath::Clamp(Raw.Yaw,-Limit,Limit),FMath::Clamp(Raw.Roll,-18.,18.));
}
void UStoryLens::GetCameraView(float DeltaTime,FMinimalViewInfo& DesiredView){
 Super::GetCameraView(DeltaTime,DesiredView);
 // The camera owns the constrained pose. Never feed the clamped pose back as tracking input.
 const auto* Viewer=Cast<AStoryViewer>(GetOwner());
 const double Limit=Viewer && Viewer->Scene && Viewer->Scene->Time>=43.5f ? 90. : 18.;
 FRotator InputPose=HeldView;
 if(GEngine && GEngine->XRSystem.IsValid()){
  FQuat Q; FVector Position;
  if(GEngine->XRSystem->GetCurrentPose(IXRTrackingSystem::HMDDeviceId,Q,Position) && Q.IsNormalized()){
   FRotator Raw=Q.Rotator();
   if(!HavePose){PrevYaw=Raw.Yaw;HavePose=true;}
   ContinuousYaw+=FMath::FindDeltaAngleDegrees(PrevYaw,Raw.Yaw);
   PrevYaw=Raw.Yaw;
   Raw.Yaw=FMath::Clamp(ContinuousYaw,-Limit,Limit);
   HeldView=InputPose=StoryLimit(Raw,Limit);
  }
 }

#if WITH_EDITOR
 if(FParse::Param(FCommandLine::Get(),TEXT("StoryProof")))InputPose=Probe;
 if(FParse::Param(FCommandLine::Get(),TEXT("XYNoPress"))){
  if(auto* V=Cast<AStoryViewer>(GetOwner()); V && V->Scene){
   const float S=V->Scene->Time;
   if(S>=8&&S<11)InputPose=FRotator(0,32,0);
   else if(S>=11&&S<14)InputPose=FRotator(0,-32,0);
   else InputPose=FRotator::ZeroRotator;
  }
 }
#endif
 SetRelativeLocationAndRotation(FVector::ZeroVector,StoryLimit(InputPose,Limit));
 DesiredView.Location=GetComponentLocation();
 DesiredView.Rotation=GetComponentRotation();
 if(Viewer && Viewer->Scene)Viewer->Scene->Words.Show(GetOwner(),TEXT("Story"),Viewer->Scene->Time,DesiredView,70.);
}
AStoryMode::AStoryMode(){DefaultPawnClass=AStoryViewer::StaticClass();}
AStoryViewer::AStoryViewer(){
 PrimaryActorTick.bCanEverTick=true;RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Stand"));
 auto* Camera=CreateDefaultSubobject<UStoryLens>(TEXT("Eyes"));Camera->SetupAttachment(RootComponent);Camera->bLockToHmd=false;
 auto& PP=Camera->PostProcessSettings;
 PP.bOverride_AutoExposureMethod=true;PP.AutoExposureMethod=AEM_Manual;
 PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true;PP.AutoExposureApplyPhysicalCameraExposure=false;
 PP.bOverride_AutoExposureBias=true;PP.AutoExposureBias=.15f;
}
void AStoryViewer::BeginPlay(){
 Super::BeginPlay();
 UHeadMountedDisplayFunctionLibrary::SetTrackingOrigin(EHMDTrackingOrigin::Local);
 GConfig->GetBool(TEXT("XianYingPreview"),TEXT("PairPreview"),PairPreview,GGameIni);
 UE_LOG(LogTemp,Display,TEXT("XY12 PairPreview=%d ManualXR=1"),int32(PairPreview));
 Scene=new FStoryScene();Scene->Start(this);
}
void AStoryViewer::Tick(float Delta){Super::Tick(Delta);if(!Scene)return;
#if WITH_EDITOR
 if(FParse::Param(FCommandLine::Get(),TEXT("StoryProof"))){
  static bool Replayed=false;
  const float old=Scene->Time;
  Scene->Update(FMath::Min(Delta*5,.13f));
  auto* Lens=CastChecked<UStoryLens>(Scene->Eyes);
  float t=Scene->Time;
  if(t>30.15f && t<30.5f)Scene->Finder->SetVisibility(false);else if(t<43.5f)Scene->Finder->SetVisibility(true);
  if(old<30.24f && t>=30.24f)FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("portrait12.png"),false,false);
  float local=t>=60?t-60:t;
  Lens->Probe=FRotator(0,0,0);
  if(local>=5&&local<7)Lens->Probe.Yaw=20+50*(local-5);
  if(local>=7&&local<9)Lens->Probe.Yaw=-20-50*(local-7);
  if(local>=9&&local<11)Lens->Probe.Pitch=30;
  if(local>=11&&local<13)Lens->Probe.Pitch=-30;
  if(t>60)Lens->Probe=FRotator(0,t<63?115:t<66?45:t<69?-45:t<72?-115:0,0);
  for(int stop:{2,6,8,10,12,14,19,20,21,22,23,24,26,28,30,37,43,44,45,48,50,54,59,62,64,68,70,72,74,84,87}){
   if(old<stop&&Scene->Time>=stop){ UE_LOG(LogTemp,Display,TEXT("FinderProbe %d in=%s out=%s"),stop,*Lens->Probe.ToString(),*Lens->GetRelativeRotation().ToString()); FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("p%d.png"),Replayed?92:stop),false,false);}
  }
  if(Replayed&&t>3)FPlatformMisc::RequestExit(false);
  if(t<90.5f)return;
  Replayed=true;
 }
#endif
 if(PairPreview && !FParse::Param(FCommandLine::Get(),TEXT("StoryProof")) && Scene->Time+Delta>=90.5f){
  Scene->Audio->Stop();Scene->Wave->ResetAudio();
  auto Sound=Data(TEXT("dialog.pcm"));Scene->Wave->QueueAudio(Sound.GetData(),Sound.Num());
  Scene->Time=-1;Scene->LastPose=-1;Scene->Stage=-1;
  for(auto* M:Scene->Frame)M->SetVisibility(false);
  for(auto* M:Scene->Paper)M->SetVisibility(false);
  for(auto* M:Scene->First)M->SetVisibility(true);
  for(auto* M:Scene->Second)M->SetVisibility(false);
  Scene->Update(0);
  UE_LOG(LogTemp,Display,TEXT("XY13 pair restarted, paper=%d"),int32(Scene->Paper[0]->IsVisible()));
  return;
 }
 if(Scene->Time<90.5f){
#if WITH_EDITOR
  const float Before=Scene->Time;
#endif
  Scene->Update(Delta);
#if WITH_EDITOR
  if(FParse::Param(FCommandLine::Get(),TEXT("XYFiveCheck"))){
   for(int Sec:{2,9,12,26,31,41,49,56,59,70,84,88})if(Before<Sec&&Scene->Time>=Sec)
    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("full%d.png"),Sec),false,false);
  }
#endif
 }
 else {
  if(!FParse::Param(FCommandLine::Get(),TEXT("StoryProof"))){
   SetActorTickEnabled(false);
   UE_LOG(LogTemp,Display,TEXT("XY5 Wall to Darkroom"));
   UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/XianYing/Maps/Production/L_Darkroom")),true);
   return;
  }
  Scene->Time=-1;Scene->LastPose=-1;Scene->Stage=-1;
  Scene->Audio->Stop();Scene->Wave->ResetAudio();
  auto Sound=Data(TEXT("dialog.pcm"));Scene->Wave->QueueAudio(Sound.GetData(),Sound.Num());
  for(auto* M:Scene->First)M->SetVisibility(true);
  for(auto* M:Scene->Second)M->SetVisibility(false);
  for(auto* M:Scene->Frame)M->SetVisibility(false);
  for(auto* M:Scene->Paper)M->SetVisibility(false);
  Scene->Update(0);
 }}
void AStoryViewer::EndPlay(const EEndPlayReason::Type Reason){delete Scene;Scene=nullptr;Super::EndPlay(Reason);}



