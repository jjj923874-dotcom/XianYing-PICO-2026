from pathlib import Path
root=Path(__file__).resolve().parents[2]
p=root/'Source/XianYing/StoryMode.cpp'
s=p.read_text()
if 'XY12Kitchen' not in s:
 s=s.replace('Mesh* Finder=nullptr;', '''Mesh* Finder=nullptr;
 TArray<AActor*> Kitchens;
 void ShowKitchen(bool visible){
  for(auto* K:Kitchens)if(IsValid(K)){
   K->SetActorHiddenInGame(!visible);
   K->GetRootComponent()->SetVisibility(visible,true);
  }
 }''').replace('BuildFinder();Room(Dining,false);','''BuildFinder();
  UGameplayStatics::GetAllActorsWithTag(A->GetWorld(),TEXT("XY12Kitchen"),Kitchens);
  UE_LOG(LogTemp,Display,TEXT("XY12 kitchen actors %d"),Kitchens.Num());
  if(Kitchens.IsEmpty()){Room(Dining,false);}
  ''').replace('Finder->SetVisibility(mark<3);','Finder->SetVisibility(mark<3); ShowKitchen(mark<3);')
 s=s.replace('FVector(0,0,29)','FVector(-57,0,46)').replace('242.5-8','185.5-8').replace('20.7*move,29','20.7*move,46')
 s=s.replace('Frames>400','Frames>1000').replace('(t-Start)*10.f','(t-Start)*(Frames-1)/(30.5f-Start)')
 s=s.replace('if(t<=30.55f&&t-LastPose>=.033f)','if(LastPose<30.5f && (t-LastPose>=.032f || t>=30.5f))')
 s=s.replace('for(int stop:{2,6,8,10,12,14,19,24,30','for(int stop:{2,6,8,10,12,14,19,20,21,22,23,24,26,28,30')
 s=s.replace('float local=t>=60?t-60:t;', '''if(old<30.24f && t>=30.24f)FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("portrait12.png"),false,false);
  float local=t>=60?t-60:t;''')
 p.write_text(s)
p=root/'Config/DefaultEngine.ini'
p.write_text(p.read_text().replace('StoreVersion=2\n','StoreVersion=3\n').replace('VersionDisplayName=1.1\n','VersionDisplayName=1.2\n'))
