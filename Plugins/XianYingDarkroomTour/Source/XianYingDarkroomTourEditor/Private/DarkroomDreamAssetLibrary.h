#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "DarkroomDreamAssetLibrary.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class UNiagaraEmitter;
class UNiagaraComponent;

UCLASS()
class UDarkroomDreamAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Darkroom Dream")
    static UNiagaraSystem* CreateDreamSystem(const FString& PackagePath, UNiagaraEmitter* Template,
        UMaterialInterface* Material);

    UFUNCTION(BlueprintCallable, Category="Darkroom Dream")
    static int32 GetLiveParticleCount(UNiagaraComponent* Component);
};
