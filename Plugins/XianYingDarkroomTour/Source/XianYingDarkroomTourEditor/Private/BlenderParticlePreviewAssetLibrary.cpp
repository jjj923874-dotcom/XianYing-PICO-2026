#include "BlenderParticlePreviewAssetLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"

namespace
{
constexpr uint32 TileMagic = 0x31505958; // XYP1
constexpr int64 BytesPerQuad = 15 * sizeof(float) + 16 * sizeof(uint8);
constexpr float DriftPaddingCm = 14.0f;
constexpr int32 CornersPerQuad = 4;

FVector3f ReadBlenderPoint(FMemoryReader& Reader)
{
    float X, Y, Z;
    Reader << X << Y << Z;
    return FVector3f(Y, X, Z);
}
}

UStaticMesh* UBlenderParticlePreviewAssetLibrary::CreateParticleTile(const FString& Filename,
    const FString& PackagePath, UMaterialInterface* Material)
{
    if (!Material || !FPackageName::IsValidLongPackageName(PackagePath))
    {
        return nullptr;
    }

    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Filename) || Bytes.Num() < 2 * sizeof(uint32))
    {
        return nullptr;
    }
    FMemoryReader Reader(Bytes);
    uint32 Magic, QuadCount;
    Reader << Magic << QuadCount;
    if (Magic != TileMagic || QuadCount == 0 || QuadCount > 500000
        || Reader.TotalSize() - Reader.Tell() != QuadCount * BytesPerQuad)
    {
        return nullptr;
    }

    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    auto Positions = Attributes.GetVertexPositions();
    auto Normals = Attributes.GetVertexInstanceNormals();
    auto Tangents = Attributes.GetVertexInstanceTangents();
    auto Signs = Attributes.GetVertexInstanceBinormalSigns();
    auto Colors = Attributes.GetVertexInstanceColors();
    auto UVs = Attributes.GetVertexInstanceUVs();
    UVs.SetNumChannels(2);

    const FPolygonGroupID Group = Description.CreatePolygonGroup();
    const FName SlotName(TEXT("ParticleFaces"));
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = SlotName;
    Description.ReserveNewVertices(QuadCount * CornersPerQuad);
    Description.ReserveNewVertexInstances(QuadCount * CornersPerQuad);
    Description.ReserveNewTriangles(QuadCount * 2);

    for (uint32 QuadIndex = 0; QuadIndex < QuadCount; ++QuadIndex)
    {
        const FVector3f Center = ReadBlenderPoint(Reader);
        FVector3f Points[CornersPerQuad];
        for (FVector3f& Point : Points)
        {
            Point = ReadBlenderPoint(Reader) * 100.0f;
        }
        FVector3f FaceNormal = FVector3f::CrossProduct(Points[2] - Points[0], Points[1] - Points[0]).GetSafeNormal();
        FVector3f FaceTangent = (Points[1] - Points[0]).GetSafeNormal();
        FVertexInstanceID Instances[CornersPerQuad];
        for (int32 Corner = 0; Corner < CornersPerQuad; ++Corner)
        {
            uint8 R, G, B, A;
            Reader << R << G << B << A;
            const FVertexID Vertex = Description.CreateVertex();
            Positions[Vertex] = Points[Corner];
            const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertex);
            Instances[Corner] = Instance;
            Normals[Instance] = FaceNormal;
            Tangents[Instance] = FaceTangent;
            Signs[Instance] = 1.0f;
            const FLinearColor Color = FLinearColor::FromSRGBColor(FColor(R, G, B, A));
            Colors[Instance] = FVector4f(Color.R, Color.G, Color.B, Color.A);
            UVs.Set(Instance, 0, FVector2f(Center.X, Center.Y));
            UVs.Set(Instance, 1, FVector2f(Center.Z, 0));
        }
        const FVertexInstanceID TriangleA[] = {Instances[0], Instances[2], Instances[1]};
        const FVertexInstanceID TriangleB[] = {Instances[0], Instances[3], Instances[2]};
        Description.CreateTriangle(Group, TriangleA);
        Description.CreateTriangle(Group, TriangleB);
    }

    UPackage* Package = CreatePackage(*PackagePath);
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, *FPackageName::GetLongPackageAssetName(PackagePath),
        RF_Public | RF_Standalone);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, SlotName, SlotName));
    Mesh->SetPositiveBoundsExtension(FVector(DriftPaddingCm));
    Mesh->SetNegativeBoundsExtension(FVector(DriftPaddingCm));
    FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
    Nanite.bEnabled = false;
    Mesh->SetNaniteSettings(Nanite);
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bFastBuild = true;
    Build.bUseHashAsGuid = true;
    Build.PerLODOverrides.SetNum(1);
    Build.PerLODOverrides[0].bUseFullPrecisionUVs = true;
    if (!Mesh->BuildFromMeshDescriptions({&Description}, Build))
    {
        return nullptr;
    }
    FAssetRegistryModule::AssetCreated(Mesh);
    Mesh->MarkPackageDirty();
    return Mesh;
}
