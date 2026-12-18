#include "DarkroomDreamAssetLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraphSchema_Niagara.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFloat.h"
#include "NiagaraEmitter.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeCustomHlsl.h"
#include "NiagaraNodeInput.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "UObject/UnrealType.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, XianYingDarkroomTourEditor)

namespace
{
constexpr int32 ParticleCount = 5000;
const FName PositionsName(TEXT("User.ScanPositions"));
const FName ColorsName(TEXT("User.ScanColors"));
const FName FadeName(TEXT("User.RouteVisibility"));

// Niagara's stack pin authoring functions are internal to NiagaraEditor.
// Use the graph node's virtual hook to set up its normal default pins.
class FDynamicPins : public UNiagaraNodeWithDynamicPins
{
public:
    static UEdGraphPin* Add(UEdGraphNode& Node, EEdGraphPinDirection Direction,
        const FNiagaraVariable& Variable)
    {
        UEdGraphPin* Pin = Node.FindPinChecked(TEXT("Add"), Direction);
        const FEdGraphPinType AddType = Pin->PinType;
        Pin->PinType = GetDefault<UEdGraphSchema_Niagara>()->TypeDefinitionToPinType(Variable.GetType());
        Pin->PinName = Variable.GetName();
        Node.CreatePin(Direction, AddType, TEXT("Add"));
        auto Notify = &FDynamicPins::OnNewTypedPinAdded;
        (static_cast<UNiagaraNodeWithDynamicPins&>(Node).*Notify)(Pin);
        return Pin;
    }
};

template <typename T>
T* AddNode(UNiagaraGraph& Graph, UClass* Class = T::StaticClass())
{
    T* Node = NewObject<T>(&Graph, Class, NAME_None, RF_Transactional);
    Graph.AddNode(Node);
    Node->CreateNewGuid();
    return Node;
}

UNiagaraScript* MakeDriftModule(UNiagaraSystem& System)
{
    const auto MapType = FNiagaraTypeDefinition::GetParameterMapDef();
    const auto PositionType = FNiagaraTypeDefinition::GetPositionDef();
    const auto ColorType = FNiagaraTypeDefinition::GetColorDef();
    const auto FloatType = FNiagaraTypeDefinition::GetFloatDef();
    const auto IntType = FNiagaraTypeDefinition::GetIntDef();
    const auto PointArrayType = FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayPosition::StaticClass());
    const auto ColorArrayType = FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayColor::StaticClass());

    const auto GetVariables = TArray<FNiagaraVariable>{
        {PointArrayType, PositionsName}, {ColorArrayType, ColorsName}, {FloatType, FadeName},
        {FloatType, TEXT("Engine.Time")}, {IntType, TEXT("Particles.UniqueID")}
    };
    const auto SetVariables = TArray<FNiagaraVariable>{
        {PositionType, TEXT("Particles.Position")}, {ColorType, TEXT("Particles.Color")},
        {FNiagaraTypeDefinition::GetVec2Def(), TEXT("Particles.SpriteSize")}
    };

    UNiagaraScript* Script = NewObject<UNiagaraScript>(&System, TEXT("DriftAlongDarkroom"));
    Script->SetUsage(ENiagaraScriptUsage::Module);
    Script->CheckVersionDataAvailable();
    Script->GetLatestScriptData()->ModuleUsageBitmask =
        (1 << static_cast<int32>(ENiagaraScriptUsage::ParticleSpawnScript))
        | (1 << static_cast<int32>(ENiagaraScriptUsage::ParticleUpdateScript));
    UNiagaraScriptSource* Source = NewObject<UNiagaraScriptSource>(Script);
    UNiagaraGraph* Graph = NewObject<UNiagaraGraph>(Source);
    Graph->Schema = UEdGraphSchema_Niagara::StaticClass();
    Source->NodeGraph = Graph;
    Script->SetLatestSource(Source);

    UNiagaraNodeInput* Input = AddNode<UNiagaraNodeInput>(*Graph);
    Input->Input = FNiagaraVariable(MapType, TEXT("InputMap"));
    Input->Usage = ENiagaraInputNodeUsage::Parameter;
    Input->AllocateDefaultPins();

    UNiagaraNodeOutput* Output = AddNode<UNiagaraNodeOutput>(*Graph);
    Output->Outputs.Add(FNiagaraVariable(MapType, TEXT("OutputMap")));
    Output->SetUsage(ENiagaraScriptUsage::Module);
    Output->AllocateDefaultPins();
    Output->NodePosX = 970;

    UClass* GetClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/NiagaraEditor.NiagaraNodeParameterMapGet"));
    UClass* SetClass = LoadClass<UEdGraphNode>(nullptr, TEXT("/Script/NiagaraEditor.NiagaraNodeParameterMapSet"));
    if (!GetClass || !SetClass)
    {
        return nullptr;
    }
    UEdGraphNode* Get = AddNode<UEdGraphNode>(*Graph, GetClass);
    UEdGraphNode* Set = AddNode<UEdGraphNode>(*Graph, SetClass);
    Get->AllocateDefaultPins();
    Set->AllocateDefaultPins();
    Get->NodePosX = 190;
    Get->NodePosY = 180;
    Set->NodePosX = 690;
    Input->Pins[0]->MakeLinkTo(Get->Pins[0]);
    Input->Pins[0]->MakeLinkTo(Set->Pins[0]);
    Set->Pins[1]->MakeLinkTo(Output->Pins[0]);

    UNiagaraNodeCustomHlsl* Drift = AddNode<UNiagaraNodeCustomHlsl>(*Graph);
    Drift->NodePosX = 420;
    Drift->NodePosY = 180;
    Drift->Signature.Inputs = {
        {PointArrayType, TEXT("PointArray")}, {ColorArrayType, TEXT("TintArray")},
        {FloatType, TEXT("Visibility")}, {FloatType, TEXT("TimeSeconds")}, {IntType, TEXT("PointIndex")}
    };
    Drift->Signature.Outputs = {
        {PositionType, TEXT("DriftedPosition")}, {ColorType, TEXT("FadedColor")},
        {FNiagaraTypeDefinition::GetVec2Def(), TEXT("DriftedSize")}
    };
    const FString Code = TEXT(R"HLSL(
float3 Anchor;
float4 Tint;
PointArray.Get(PointIndex, Anchor);
TintArray.Get(PointIndex, Tint);
float Seed = frac(float(PointIndex) * 0.618034);
float Phase = TimeSeconds * (0.42 + Seed * 0.24) + Seed * 117.0;
DriftedPosition = Anchor + float3(
    sin(Phase * 0.81) * 4.0,
    cos(Phase * 0.91) * 5.5,
    sin(Phase) * (4.0 + Seed * 5.0));
FadedColor = float4(Tint.rgb, Tint.a * Visibility * (0.87 + 0.13 * sin(Phase)));
DriftedSize = (2.1 + 2.3 * Seed) * float2(1.0, 1.0);
)HLSL");
    FindFProperty<FStrProperty>(Drift->GetClass(), TEXT("CustomHlsl"))->SetPropertyValue_InContainer(Drift, Code);
    Drift->AllocateDefaultPins();
    for (int32 Index = 0; Index < GetVariables.Num(); ++Index)
    {
        FDynamicPins::Add(*Get, EGPD_Output, GetVariables[Index])->MakeLinkTo(
            Drift->FindPinChecked(Drift->Signature.Inputs[Index].GetName(), EGPD_Input));
    }
    for (int32 Index = 0; Index < SetVariables.Num(); ++Index)
    {
        Drift->FindPinChecked(Drift->Signature.Outputs[Index].GetName(), EGPD_Output)->MakeLinkTo(
            FDynamicPins::Add(*Set, EGPD_Input, SetVariables[Index]));
    }
    Graph->NotifyGraphChanged();
    return Script;
}
}

UNiagaraSystem* UDarkroomDreamAssetLibrary::CreateDreamSystem(const FString& PackagePath,
    UNiagaraEmitter* Template, UMaterialInterface* Material)
{
    if (!Template || !Material || !FPackageName::IsValidLongPackageName(PackagePath))
    {
        return nullptr;
    }
    UPackage* Package = CreatePackage(*PackagePath);
    UNiagaraSystem* System = NewObject<UNiagaraSystem>(Package,
        *FPackageName::GetLongPackageAssetName(PackagePath), RF_Public | RF_Standalone | RF_Transactional);
    UNiagaraSystemFactoryNew::InitializeSystem(System, true);
    FNiagaraEditorUtilities::AddEmitterToSystem(*System, *Template, Template->GetExposedVersion().VersionGuid);
    if (System->GetEmitterHandles().Num() != 1)
    {
        return nullptr;
    }
    const FVersionedNiagaraEmitter Instance = System->GetEmitterHandles()[0].GetInstance();
    FVersionedNiagaraEmitterData* Emitter = Instance.GetEmitterData();
    if (!Emitter || !Emitter->GraphSource)
    {
        return nullptr;
    }
    auto* Graph = CastChecked<UNiagaraScriptSource>(Emitter->GraphSource)->NodeGraph.Get();
    auto* Spawn = Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleSpawnScript);
    auto* Update = Graph->FindEquivalentOutputNode(ENiagaraScriptUsage::ParticleUpdateScript);
    if (!Spawn || !Update)
    {
        return nullptr;
    }

    auto& UserParameters = System->GetExposedParameters();
    UserParameters.AddParameter(FNiagaraVariable(
        FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayPosition::StaticClass()), PositionsName));
    UserParameters.AddParameter(FNiagaraVariable(
        FNiagaraTypeDefinition(UNiagaraDataInterfaceArrayColor::StaticClass()), ColorsName));
    FNiagaraVariable Fade(FNiagaraTypeDefinition::GetFloatDef(), FadeName);
    Fade.SetValue(1.0f);
    UserParameters.AddParameter(Fade);

    UNiagaraScript* EmitterUpdate = Emitter->EmitterUpdateScriptProps.Script;
    bool bFoundBurst = false;
    for (const FNiagaraVariableWithOffset& Parameter : EmitterUpdate->RapidIterationParameters.ReadParameterVariables())
    {
        if (Parameter.GetName().ToString().EndsWith(TEXT(".SpawnBurst_Instantaneous.Spawn Count")))
        {
            EmitterUpdate->RapidIterationParameters.SetParameterValue(ParticleCount, Parameter);
            bFoundBurst = true;
            break;
        }
    }
    if (!bFoundBurst)
    {
        UE_LOG(LogTemp, Error, TEXT("Dream effect template has no instantaneous burst"));
        return nullptr;
    }

    const TArray<UNiagaraRendererProperties*> Renderers(Emitter->GetRenderers());
    for (UNiagaraRendererProperties* Renderer : Renderers)
    {
        Instance.Emitter->RemoveRenderer(Renderer, Instance.Version);
    }
    auto* Sprites = NewObject<UNiagaraSpriteRendererProperties>(Instance.Emitter);
    Sprites->Material = Material;
    Sprites->SortMode = ENiagaraSortMode::None;
    Instance.Emitter->AddRenderer(Sprites, Instance.Version);

    UNiagaraScript* Drift = MakeDriftModule(*System);
    if (!Drift)
    {
        return nullptr;
    }
    FNiagaraStackGraphUtilities::AddScriptModuleToStack(Drift, *Spawn);
    FNiagaraStackGraphUtilities::AddScriptModuleToStack(Drift, *Update);
    System->RequestCompile(true);
    System->WaitForCompilationComplete(true, false);
    bool bSuccess = true;
    for (const UNiagaraScript* Script : {System->GetSystemSpawnScript(), System->GetSystemUpdateScript(),
        Emitter->SpawnScriptProps.Script.Get(), Emitter->UpdateScriptProps.Script.Get()})
    {
        const auto& Data = Script->GetVMExecutableData();
        if (Data.LastCompileStatus == ENiagaraScriptCompileStatus::NCS_Error)
        {
            UE_LOG(LogTemp, Error, TEXT("Dream Niagara %s: %s"), *Script->GetName(), *Data.ErrorMsg);
            for (const FNiagaraCompileEvent& Event : Data.LastCompileEvents)
            {
                UE_LOG(LogTemp, Display, TEXT("Dream Niagara compile event: %s"), *Event.Message);
            }
            bSuccess = false;
        }
    }
    if (!bSuccess)
    {
        return nullptr;
    }
    FAssetRegistryModule::AssetCreated(System);
    System->MarkPackageDirty();
    return System;
}


int32 UDarkroomDreamAssetLibrary::GetLiveParticleCount(UNiagaraComponent* Component)
{
    const auto Controller = Component ? Component->GetSystemInstanceController() : nullptr;
    const auto* Instance = Controller ? Controller->GetSystemInstance_Unsafe() : nullptr;
    if (!Instance)
    {
        return -1;
    }
    int32 Count = 0;
    for (const auto& Emitter : Instance->GetEmitters())
    {
        Count += Emitter->GetNumParticles();
    }
    return Count;
}
