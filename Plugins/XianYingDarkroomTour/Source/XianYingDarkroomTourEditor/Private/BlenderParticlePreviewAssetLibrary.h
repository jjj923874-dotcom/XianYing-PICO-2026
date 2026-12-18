#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "BlenderParticlePreviewAssetLibrary.generated.h"

class UMaterialInterface;
class UStaticMesh;

UCLASS()
class UBlenderParticlePreviewAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Blender Particle Preview")
    static UStaticMesh* CreateParticleTile(const FString& Filename, const FString& PackagePath,
        UMaterialInterface* Material);
};
