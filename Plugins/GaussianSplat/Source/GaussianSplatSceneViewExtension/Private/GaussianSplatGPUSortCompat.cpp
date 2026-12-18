// UE5.8 port: backport of UE 5.9 SortGPUBuffersIndirect (Engine/Private/GPUSort.cpp) into the GaussianSplat plugin.
// Classes are renamed (FGS*) and wrapped in a namespace so they do not clash with the 5.8 engine radix sort.
#include "GPUSort.h"
#include "Math/RandomStream.h"
#include "RHIBreadcrumbs.h"
#include "RenderingThread.h"
#include "RHIContext.h"
#include "ShaderCompilerCore.h"
#include "ShaderParameterMacros.h"
#include "ShaderParameterUtils.h"
#include "GlobalShader.h"
#include "PipelineStateCache.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"

DEFINE_LOG_CATEGORY_STATIC(LogGSGPUSort, Log, All);
namespace GaussianSplatGPUSortCompat {

/*------------------------------------------------------------------------------
	Global settings.
------------------------------------------------------------------------------*/

static bool GbSortDebugOffsets = false;
static bool GbSortDebug = false;
static FAutoConsoleVariableRef CVarDebugOffsets(TEXT("GaussianSplat.GPUSort.DebugOffsets"), GbSortDebugOffsets, TEXT("Debug GPU sort offsets."));
static FAutoConsoleVariableRef CVarDebugSort(TEXT("GaussianSplat.GPUSort.DebugSort"), GbSortDebug, TEXT("Debug GPU sorting."));

#define GPUSORT_BITCOUNT 32
#define RADIX_BITS 4
#define DIGIT_COUNT (1 << RADIX_BITS)
#define KEYS_PER_LOOP 8
#define THREAD_COUNT 128
#define TILE_SIZE (THREAD_COUNT * KEYS_PER_LOOP)
#define MAX_GROUP_COUNT 64
#define MAX_PASS_COUNT (32 / RADIX_BITS)

/**
 * Setup radix sort shader compiler environment.
 * @param OutEnvironment - The environment to set.
 */
void SetRadixSortShaderCompilerEnvironment( FShaderCompilerEnvironment& OutEnvironment )
{
	OutEnvironment.SetDefine( TEXT("RADIX_BITS"), RADIX_BITS );
	OutEnvironment.SetDefine( TEXT("THREAD_COUNT"), THREAD_COUNT );
	OutEnvironment.SetDefine( TEXT("KEYS_PER_LOOP"), KEYS_PER_LOOP );
	OutEnvironment.SetDefine( TEXT("MAX_GROUP_COUNT"), MAX_GROUP_COUNT );
	OutEnvironment.CompilerFlags.Add( CFLAG_StandardOptimization );
}

/*------------------------------------------------------------------------------
	Uniform buffer for passing in radix sort parameters.
------------------------------------------------------------------------------*/

BEGIN_GLOBAL_SHADER_PARAMETER_STRUCT( FGSRadixSortParameters, )
	SHADER_PARAMETER( uint32, RadixShift )
	SHADER_PARAMETER( uint32, TilesPerGroup )
	SHADER_PARAMETER( uint32, ExtraTileCount )
	SHADER_PARAMETER( uint32, ExtraKeyCount )
	SHADER_PARAMETER( uint32, GroupCount )
END_GLOBAL_SHADER_PARAMETER_STRUCT()

IMPLEMENT_GLOBAL_SHADER_PARAMETER_STRUCT(FGSRadixSortParameters,"GSRadixSortUB");

typedef TUniformBufferRef<FGSRadixSortParameters> FGSRadixSortUniformBufferRef;

/*------------------------------------------------------------------------------
	Global resources.
------------------------------------------------------------------------------*/

/**
 * Global sort offset buffer resources.
 */
class FGSSortOffsetBuffers : public FRenderResource
{
public:

	/** Vertex buffer storage for the actual offsets. */
	FBufferRHIRef Buffers[2];
	/** Shader resource views for offset buffers. */
	FShaderResourceViewRHIRef BufferSRVs[2];
	/** Unordered access views for offset buffers. */
	FUnorderedAccessViewRHIRef BufferUAVs[2];

	/**
	 * Initialize RHI resources.
	 */
	virtual void InitRHI(FRHICommandListBase& RHICmdList) override
	{
		const int32 OffsetsCount = DIGIT_COUNT * MAX_GROUP_COUNT;
		const int32 OffsetsBufferSize = OffsetsCount * sizeof(uint32);

		const FRHIBufferCreateDesc CreateDesc =
			FRHIBufferCreateDesc::CreateVertex(TEXT("SortOffset"), OffsetsBufferSize)
			.AddUsage(EBufferUsageFlags::Static | EBufferUsageFlags::ShaderResource | EBufferUsageFlags::UnorderedAccess)
			.DetermineInitialState();

		for (int32 BufferIndex = 0; BufferIndex < 2; ++BufferIndex)
		{
			Buffers[BufferIndex] = RHICmdList.CreateBuffer(CreateDesc);
			BufferSRVs[BufferIndex] = RHICmdList.CreateShaderResourceView(
				Buffers[BufferIndex],
				FRHIViewDesc::CreateBufferSRV()
					.SetType(FRHIViewDesc::EBufferType::Typed)
					.SetFormat(PF_R32_UINT));
			BufferUAVs[BufferIndex] = RHICmdList.CreateUnorderedAccessView(
				Buffers[BufferIndex],
				FRHIViewDesc::CreateBufferUAV()
					.SetType(FRHIViewDesc::EBufferType::Typed)
					.SetFormat(PF_R32_UINT));
		}
	}

	/**
	 * Release RHI resources.
	 */
	virtual void ReleaseRHI() override
	{
		for ( int32 BufferIndex = 0; BufferIndex < 2; ++BufferIndex )
		{
			BufferUAVs[BufferIndex].SafeRelease();
			BufferSRVs[BufferIndex].SafeRelease();
			Buffers[BufferIndex].SafeRelease();
		}
	}

	/**
	 * Retrieve offsets from the buffer.
	 * @param OutOffsets - Array to hold the offsets.
	 * @param BufferIndex - Which buffer to retrieve.
	 */
	void GetOffsets(FRHICommandListBase& RHICmdList, TArray<uint32>& OutOffsets, int32 BufferIndex )
	{
		const int32 OffsetsCount = DIGIT_COUNT * MAX_GROUP_COUNT;
		const int32 OffsetsBufferSize = OffsetsCount * sizeof(uint32);

		OutOffsets.Empty( OffsetsCount );
		OutOffsets.AddUninitialized( OffsetsCount );
		uint32* MappedOffsets = (uint32*)RHICmdList.LockBuffer( Buffers[BufferIndex], 0, OffsetsBufferSize, RLM_ReadOnly );
		FMemory::Memcpy( OutOffsets.GetData(), MappedOffsets, OffsetsBufferSize );
		RHICmdList.UnlockBuffer( Buffers[BufferIndex] );
	}

	/**
	 * Dumps the contents of the offsets buffer via debugf.
	 * @param BufferIndex - Which buffer to dump.
	 */
	void DumpOffsets(FRHICommandListBase& RHICmdList, int32 BufferIndex)
	{
		TArray<uint32> Offsets;
		uint32 GrandTotal = 0;

		GetOffsets(RHICmdList, Offsets, BufferIndex);
		for (int32 GroupIndex = 0; GroupIndex < MAX_GROUP_COUNT; ++GroupIndex)
		{
			uint32 DigitTotal = 0;
			FString GroupOffsets;
			for (int32 DigitIndex = 0; DigitIndex < DIGIT_COUNT; ++DigitIndex)
			{
				const uint32 Value = Offsets[GroupIndex * DIGIT_COUNT + DigitIndex];
				GroupOffsets += FString::Printf(TEXT(" %04d"), Value);
				DigitTotal += Value;
				GrandTotal += Value;
			}
			UE_LOGF(LogGSGPUSort, Log, "%ls = %u", *GroupOffsets, DigitTotal);
		}
		UE_LOGF(LogGSGPUSort, Log, "Total: %u", GrandTotal);
	}
};

/** The global sort offset buffer resources. */
TGlobalResource<FGSSortOffsetBuffers> GGSSortOffsetBuffers;

/**
 * This buffer is used to workaround a constant buffer bug that appears to
 * manifest itself on NVIDIA GPUs.
 */
class FGSRadixSortParametersBuffer : public FRenderResource
{
public:

	/** The vertex buffer used for storage. */
	FBufferRHIRef SortParametersBufferRHI;
	/** Shader resource view in to the vertex buffer. */
	FShaderResourceViewRHIRef SortParametersBufferSRV;
	
	/**
	 * Initialize RHI resources.
	 */
	virtual void InitRHI(FRHICommandListBase& RHICmdList) override
	{
		const FRHIBufferCreateDesc CreateDesc =
			FRHIBufferCreateDesc::CreateVertex(TEXT("FGSRadixSortParametersBuffer"), sizeof(FGSRadixSortParameters))
			.AddUsage(EBufferUsageFlags::Volatile | EBufferUsageFlags::ShaderResource)
			.DetermineInitialState();

		SortParametersBufferRHI = RHICmdList.CreateBuffer(CreateDesc);
		SortParametersBufferSRV = RHICmdList.CreateShaderResourceView(
				SortParametersBufferRHI,
				FRHIViewDesc::CreateBufferSRV()
					.SetType(FRHIViewDesc::EBufferType::Typed)
					.SetFormat(PF_R32_UINT));
	}

	/**
	 * Release RHI resources.
	 */
	virtual void ReleaseRHI() override
	{
		SortParametersBufferSRV.SafeRelease();
		SortParametersBufferRHI.SafeRelease();
	}
};

/** The global resource for the radix sort parameters buffer. */
TGlobalResource<FGSRadixSortParametersBuffer> GRadixSortParametersBuffer;

/**
 * Global resource contains FGSRadixSortParameters and indirect args buffer
 * for invoking GPU sort with indirect dispatch
 *
 * Stride is hardcoded to 5 x uint32 to match FGSRadixSortParameters in
 * RadixSortShaders.usf
 */
class FGSRadixSortIndirectGlobals : public FRenderResource
{
public:
	FBufferRHIRef ParamsBuffer;
	FShaderResourceViewRHIRef ParamsBufferSRV;
	FUnorderedAccessViewRHIRef ParamsBufferUAV;

	FBufferRHIRef IndirectArgsBuffer;
	FUnorderedAccessViewRHIRef IndirectArgsBufferUAV;

	static constexpr uint32 ParamsStride = sizeof(uint32) * 5;
	static constexpr uint32 ParamsCount = MAX_PASS_COUNT;

	virtual void InitRHI(FRHICommandListBase& RHICmdList) override
	{
		// FGSRadixSortParameters
		{
			const FRHIBufferCreateDesc CreateDesc =
				FRHIBufferCreateDesc::CreateStructured(TEXT("RadixSortIndirect.Params"), ParamsCount * ParamsStride, ParamsStride)
				.AddUsage(EBufferUsageFlags::Static | EBufferUsageFlags::ShaderResource | EBufferUsageFlags::UnorderedAccess)
				.DetermineInitialState();

			ParamsBuffer = RHICmdList.CreateBuffer(CreateDesc);
			ParamsBufferSRV = RHICmdList.CreateShaderResourceView(
				ParamsBuffer,
				FRHIViewDesc::CreateBufferSRV()
					.SetType(FRHIViewDesc::EBufferType::Structured)
					.SetStride(ParamsStride)
					.SetNumElements(ParamsCount));
			ParamsBufferUAV = RHICmdList.CreateUnorderedAccessView(
				ParamsBuffer,
				FRHIViewDesc::CreateBufferUAV()
					.SetType(FRHIViewDesc::EBufferType::Structured)
					.SetStride(ParamsStride)
					.SetNumElements(ParamsCount));
		}

		// Indirect args
		{
			const uint32 ArgsSize = 3 * sizeof(FRHIDispatchIndirectParameters);
			const FRHIBufferCreateDesc CreateDesc =
				FRHIBufferCreateDesc::CreateVertex(TEXT("RadixSortIndirect.DispatchArgs"), ArgsSize)
				.AddUsage(EBufferUsageFlags::Static | EBufferUsageFlags::ShaderResource | EBufferUsageFlags::UnorderedAccess | EBufferUsageFlags::DrawIndirect)
				.DetermineInitialState();

			IndirectArgsBuffer = RHICmdList.CreateBuffer(CreateDesc);
			IndirectArgsBufferUAV = RHICmdList.CreateUnorderedAccessView(
				IndirectArgsBuffer,
				FRHIViewDesc::CreateBufferUAV()
					.SetType(FRHIViewDesc::EBufferType::Typed)
					.SetFormat(PF_R32_UINT));
		}
	}

	virtual void ReleaseRHI() override
	{
		ParamsBufferUAV.SafeRelease();
		ParamsBufferSRV.SafeRelease();
		ParamsBuffer.SafeRelease();
		IndirectArgsBufferUAV.SafeRelease();
		IndirectArgsBuffer.SafeRelease();
	}
};

TGlobalResource<FGSRadixSortIndirectGlobals> GRadixSortIndirectGlobals;

/*------------------------------------------------------------------------------
	The offset clearing kernel. This kernel just zeroes out the offsets buffer.

	Note that MAX_GROUP_COUNT * DIGIT_COUNT must be a multiple of THREAD_COUNT.
------------------------------------------------------------------------------*/

class FGSRadixSortClearOffsetsCS : public FGlobalShader
{
	DECLARE_SHADER_TYPE(FGSRadixSortClearOffsetsCS,Global);
public:

	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FGlobalShader::ModifyCompilationEnvironment(Parameters, OutEnvironment);
		OutEnvironment.SetDefine(TEXT("RADIX_SORT_CLEAR_OFFSETS"), 1);
		SetRadixSortShaderCompilerEnvironment(OutEnvironment);
	}

	/** Default constructor. */
	FGSRadixSortClearOffsetsCS() = default;

	/** Initialization constructor. */
	explicit FGSRadixSortClearOffsetsCS( const ShaderMetaType::CompiledShaderInitializerType& Initializer )
		: FGlobalShader(Initializer)
	{
		OutOffsets.Bind( Initializer.ParameterMap, TEXT("OutOffsets") );
	}

	void SetParameters(FRHIBatchedShaderParameters& BatchedParameters, FRHIUnorderedAccessView* OutOffsetsUAV)
	{
		SetUAVParameter(BatchedParameters, OutOffsets, OutOffsetsUAV);
	}

	void UnsetParameters(FRHIBatchedShaderUnbinds& BatchedUnbinds)
	{
		UnsetUAVParameter(BatchedUnbinds, OutOffsets);
	}

private:

	/** The buffer to which offsets will be written. */
	LAYOUT_FIELD(FShaderResourceParameter, OutOffsets);
};
IMPLEMENT_SHADER_TYPE(,FGSRadixSortClearOffsetsCS,TEXT("/Plugin/GaussianSplat/Private/GaussianSplatRadixSort.usf"),TEXT("RadixSort_ClearOffsets"),SF_Compute);

/*------------------------------------------------------------------------------
	The upsweep sorting kernel. This kernel performs an upsweep scan on all
	tiles allocated to this group and computes per-digit totals. These totals
	are output to the offsets buffer.
------------------------------------------------------------------------------*/

class FGSRadixSortUpsweepCS : public FGlobalShader
{
	DECLARE_SHADER_TYPE(FGSRadixSortUpsweepCS,Global);

public:

	class FIndirect : SHADER_PERMUTATION_BOOL("INDIRECT_DISPATCH");
	using FPermutationDomain = TShaderPermutationDomain<FIndirect>;

	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FGlobalShader::ModifyCompilationEnvironment( Parameters, OutEnvironment );
		OutEnvironment.SetDefine( TEXT("RADIX_SORT_UPSWEEP"), 1 );
		SetRadixSortShaderCompilerEnvironment( OutEnvironment );
	}

	/** Default constructor. */
	FGSRadixSortUpsweepCS()
	{
	}

	/** Initialization constructor. */
	explicit FGSRadixSortUpsweepCS( const ShaderMetaType::CompiledShaderInitializerType& Initializer )
		: FGlobalShader(Initializer)
	{
		RadixSortParameterBuffer.Bind( Initializer.ParameterMap, TEXT("RadixSortParameterBuffer") );
		PassIndex.Bind( Initializer.ParameterMap, TEXT("PassIndex") );
		InKeys.Bind( Initializer.ParameterMap, TEXT("InKeys") );
		OutOffsets.Bind( Initializer.ParameterMap, TEXT("OutOffsets") );
	}

	/**
	 * Returns true if this shader was compiled to require the constant buffer
	 * workaround.
	 */
	bool RequiresConstantBufferWorkaround() const
	{
		return RadixSortParameterBuffer.IsBound();
	}

	/** Direct dispatch parameters */
	void SetParameters(FRHIBatchedShaderParameters& BatchedParameters, const FGSRadixSortUniformBufferRef& SortUniformBufferRef, FRHIUnorderedAccessView* OutOffsetsUAV, FRHIShaderResourceView* InKeysSRV, const FGSRadixSortUniformBufferRef& RadixSortUniformBuffer, FRHIShaderResourceView* RadixSortParameterBufferSRV)
	{
		SetUniformBufferParameter(BatchedParameters, GetUniformBufferParameter<FGSRadixSortParameters>(), SortUniformBufferRef);

		SetUAVParameter(BatchedParameters, OutOffsets, OutOffsetsUAV);
		SetSRVParameter(BatchedParameters, InKeys, InKeysSRV);
		SetSRVParameter(BatchedParameters, RadixSortParameterBuffer, RadixSortParameterBufferSRV);
	}

	/** Indirect dispatch parameters */
	void SetParameters(FRHIBatchedShaderParameters& BatchedParameters, FRHIUnorderedAccessView* OutOffsetsUAV, FRHIShaderResourceView* InKeysSRV, FRHIShaderResourceView* RadixSortParameterBufferSRV, uint32 InPassIndex)
	{
		SetUAVParameter(BatchedParameters, OutOffsets,               OutOffsetsUAV);
		SetSRVParameter(BatchedParameters, InKeys,                   InKeysSRV);
		SetSRVParameter(BatchedParameters, RadixSortParameterBuffer, RadixSortParameterBufferSRV);
		SetShaderValue (BatchedParameters, PassIndex,                InPassIndex);
	}

	void UnsetParameters(FRHIBatchedShaderUnbinds& BatchedUnbinds)
	{
		UnsetSRVParameter(BatchedUnbinds, RadixSortParameterBuffer);
		UnsetSRVParameter(BatchedUnbinds, InKeys);
		UnsetUAVParameter(BatchedUnbinds, OutOffsets);
	}

private:
	/** Uniform parameters stored in a vertex buffer, used to workaround an NVIDIA driver bug. */
	/** Repurposed for indirect dispatch if invoked. */
	LAYOUT_FIELD(FShaderResourceParameter, RadixSortParameterBuffer);
	/** The active index of RadixSortParameterBuffer when using indirect dispatch. */
	LAYOUT_FIELD(FShaderParameter, PassIndex);
	/** The buffer containing input keys. */
	LAYOUT_FIELD(FShaderResourceParameter, InKeys);
	/** The buffer to which offsets will be written. */
	LAYOUT_FIELD(FShaderResourceParameter, OutOffsets);
};
IMPLEMENT_SHADER_TYPE(,FGSRadixSortUpsweepCS,TEXT("/Plugin/GaussianSplat/Private/GaussianSplatRadixSort.usf"),TEXT("RadixSort_Upsweep"),SF_Compute);

/*------------------------------------------------------------------------------
	The spine sorting kernel. This kernel performs a parallel prefix sum on
	the offsets computed by each work group in upsweep. The outputs will be used
	by individual work groups in downsweep to compute the final location of keys.
------------------------------------------------------------------------------*/

class FGSRadixSortSpineCS : public FGlobalShader
{
	DECLARE_SHADER_TYPE(FGSRadixSortSpineCS,Global);

public:

	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FGlobalShader::ModifyCompilationEnvironment( Parameters, OutEnvironment );
		OutEnvironment.SetDefine( TEXT("RADIX_SORT_SPINE"), 1 );
		SetRadixSortShaderCompilerEnvironment( OutEnvironment );
	}

	/** Default constructor. */
	FGSRadixSortSpineCS()
	{
	}

	/** Initialization constructor. */
	explicit FGSRadixSortSpineCS( const ShaderMetaType::CompiledShaderInitializerType& Initializer )
		: FGlobalShader(Initializer)
	{
		InOffsets.Bind( Initializer.ParameterMap, TEXT("InOffsets") );
		OutOffsets.Bind( Initializer.ParameterMap, TEXT("OutOffsets") );
	}

	void SetParameters(FRHIBatchedShaderParameters& BatchedParameters, FRHIUnorderedAccessView* OutOffsetsUAV, FRHIShaderResourceView* InOffsetsSRV)
	{
		SetUAVParameter(BatchedParameters, OutOffsets, OutOffsetsUAV);
		SetSRVParameter(BatchedParameters, InOffsets, InOffsetsSRV);
	}

	void UnsetParameters(FRHIBatchedShaderUnbinds& BatchedUnbinds)
	{
		UnsetSRVParameter(BatchedUnbinds, InOffsets);
		UnsetUAVParameter(BatchedUnbinds, OutOffsets);
	}

private:

	/** The buffer containing input offsets. */
	LAYOUT_FIELD(FShaderResourceParameter, InOffsets);
	/** The buffer to which offsets will be written. */
	LAYOUT_FIELD(FShaderResourceParameter, OutOffsets);
};
IMPLEMENT_SHADER_TYPE(,FGSRadixSortSpineCS,TEXT("/Plugin/GaussianSplat/Private/GaussianSplatRadixSort.usf"),TEXT("RadixSort_Spine"),SF_Compute);

/*------------------------------------------------------------------------------
	The downsweep sorting kernel. This kernel reads the per-work group partial
	sums in to LocalTotals. The kernel then recomputes much of the work done
	upsweep, this time computing a full set of prefix sums so that keys can be
	scattered in to global memory.
------------------------------------------------------------------------------*/

class FGSRadixSortDownsweepCS : public FGlobalShader
{
	DECLARE_SHADER_TYPE(FGSRadixSortDownsweepCS,Global);

public:

	class FIndirect : SHADER_PERMUTATION_BOOL("INDIRECT_DISPATCH");
	using FPermutationDomain = TShaderPermutationDomain<FIndirect>;

	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FGlobalShader::ModifyCompilationEnvironment( Parameters, OutEnvironment );
		OutEnvironment.SetDefine( TEXT("RADIX_SORT_DOWNSWEEP"), 1 );
		OutEnvironment.CompilerFlags.Add(CFLAG_StandardOptimization);
		SetRadixSortShaderCompilerEnvironment( OutEnvironment );
	}

	/** Default constructor. */
	FGSRadixSortDownsweepCS()
	{
	}

	/** Initialization constructor. */
	explicit FGSRadixSortDownsweepCS( const ShaderMetaType::CompiledShaderInitializerType& Initializer )
		: FGlobalShader(Initializer)
	{
		RadixSortParameterBuffer.Bind( Initializer.ParameterMap, TEXT("RadixSortParameterBuffer") );
		PassIndex.Bind( Initializer.ParameterMap, TEXT("PassIndex") );
		InKeys.Bind( Initializer.ParameterMap, TEXT("InKeys") );
		InValues.Bind( Initializer.ParameterMap, TEXT("InValues") );
		InOffsets.Bind( Initializer.ParameterMap, TEXT("InOffsets") );
		OutKeys.Bind( Initializer.ParameterMap, TEXT("OutKeys") );
		OutValues.Bind( Initializer.ParameterMap, TEXT("OutValues") );
	}

	/**
	 * Returns true if this shader was compiled to require the constant buffer
	 * workaround.
	 */
	bool RequiresConstantBufferWorkaround() const
	{
		return RadixSortParameterBuffer.IsBound();
	}

	/** Direct dispatch parameters */
	void SetParameters(
		FRHIBatchedShaderParameters& BatchedParameters,
		const FGSRadixSortUniformBufferRef& SortUniformBufferRef,
		FRHIUnorderedAccessView* OutKeysUAV,
		FRHIUnorderedAccessView* OutValuesUAV,
		FRHIShaderResourceView* InKeysSRV,
		FRHIShaderResourceView* InValuesSRV,
		FRHIShaderResourceView* InOffsetsSRV,
		FRHIShaderResourceView* RadixSortParameterBufferSRV )
	{
		SetUniformBufferParameter(BatchedParameters, GetUniformBufferParameter<FGSRadixSortParameters>(), SortUniformBufferRef);

		SetUAVParameter(BatchedParameters, OutKeys, OutKeysUAV);
		SetUAVParameter(BatchedParameters, OutValues, OutValuesUAV);

		SetSRVParameter(BatchedParameters, RadixSortParameterBuffer, RadixSortParameterBufferSRV);
		SetSRVParameter(BatchedParameters, InKeys, InKeysSRV);
		SetSRVParameter(BatchedParameters, InValues, InValuesSRV);
		SetSRVParameter(BatchedParameters, InOffsets, InOffsetsSRV);
	}

	/** Indirect dispatch parameters */
	void SetParameters(
		FRHIBatchedShaderParameters& BatchedParameters,
		FRHIUnorderedAccessView* OutKeysUAV,
		FRHIUnorderedAccessView* OutValuesUAV,
		FRHIShaderResourceView* InKeysSRV,
		FRHIShaderResourceView* InValuesSRV,
		FRHIShaderResourceView* InOffsetsSRV,
		FRHIShaderResourceView* RadixSortParameterBufferSRV,
		uint32 InPassIndex)
	{
		SetSRVParameter(BatchedParameters, RadixSortParameterBuffer, RadixSortParameterBufferSRV);

		SetUAVParameter(BatchedParameters, OutKeys, OutKeysUAV);
		SetUAVParameter(BatchedParameters, OutValues, OutValuesUAV);

		SetSRVParameter(BatchedParameters, InKeys, InKeysSRV);
		SetSRVParameter(BatchedParameters, InValues, InValuesSRV);
		SetSRVParameter(BatchedParameters, InOffsets, InOffsetsSRV);

		SetShaderValue (BatchedParameters, PassIndex, InPassIndex);
	}

	void UnsetParameters(FRHIBatchedShaderUnbinds& BatchedUnbinds)
	{
		UnsetSRVParameter(BatchedUnbinds, RadixSortParameterBuffer);
		UnsetSRVParameter(BatchedUnbinds, InKeys);
		UnsetSRVParameter(BatchedUnbinds, InValues);
		UnsetSRVParameter(BatchedUnbinds, InOffsets);
		UnsetUAVParameter(BatchedUnbinds, OutKeys);
		UnsetUAVParameter(BatchedUnbinds, OutValues);
	}

private:
	/** Uniform parameters stored in a vertex buffer, used to workaround an NVIDIA driver bug. */
	/** Repurposed for indirect dispatch if invoked. */
	LAYOUT_FIELD(FShaderResourceParameter, RadixSortParameterBuffer);
	/** The active index of RadixSortParameterBuffer when using indirect dispatch. */
	LAYOUT_FIELD(FShaderParameter, PassIndex);
	/** The buffer containing input keys. */
	LAYOUT_FIELD(FShaderResourceParameter, InKeys);
	/** The buffer containing input values. */
	LAYOUT_FIELD(FShaderResourceParameter, InValues);
	/** The buffer from which offsets will be read. */
	LAYOUT_FIELD(FShaderResourceParameter, InOffsets);
	/** The buffer to which sorted keys will be written. */
	LAYOUT_FIELD(FShaderResourceParameter, OutKeys);
	/** The buffer to which sorted values will be written. */
	LAYOUT_FIELD(FShaderResourceParameter, OutValues);
};
IMPLEMENT_SHADER_TYPE(,FGSRadixSortDownsweepCS,TEXT("/Plugin/GaussianSplat/Private/GaussianSplatRadixSort.usf"),TEXT("RadixSort_Downsweep"),SF_Compute);

/*------------------------------------------------------------------------------
	Public interface.
------------------------------------------------------------------------------*/

/**
 * Get the number of passes we will need to make in order to sort
 */
int32 GetGPUSortPassCount(uint32 KeyMask)
{
	const int32 BitCount = GPUSORT_BITCOUNT;
	const int32 PassCount = BitCount / RADIX_BITS;

	int32 PassesRequired = 0;

	uint32 PassBits = DIGIT_COUNT - 1;
	for (int32 PassIndex = 0; PassIndex < PassCount; ++PassIndex)
	{
		// Check to see if these key bits matter.
		if ((PassBits & KeyMask) != 0)
		{
			++PassesRequired;
		}
		PassBits <<= RADIX_BITS;
	}
	return PassesRequired;
}

/**
 * Sort a buffer on the GPU.
 * @param SortBuffers - The buffer to sort including required views and a ping-
 *			pong location of appropriate size.
 * @param BufferIndex - Index of the buffer containing keys.
 * @param KeyMask - Bitmask indicating which key bits contain useful information.
 * @param Count - How many items in the buffer need to be sorted.
 * @returns The index of the buffer containing sorted results.
 */
int32 SortGPUBuffers(FRHICommandList& RHICmdList, FGPUSortBuffers SortBuffers, int32 BufferIndex, uint32 KeyMask, int32 Count, ERHIFeatureLevel::Type FeatureLevel)
{
	FGSRadixSortParameters SortParameters;
	FGSRadixSortUniformBufferRef SortUniformBufferRef;
	const bool bDebugOffsets = GbSortDebugOffsets;
	const bool bDebugSort = GbSortDebug;

	SCOPED_DRAW_EVENTF(RHICmdList, SortGPU, TEXT("Sort(%d)"), Count);

	// Determine how many tiles need to be sorted.
	const int32 TileCount = Count / TILE_SIZE;

	// Determine how many groups will be needed.
	int32 GroupCount = TileCount;
	if ( GroupCount > MAX_GROUP_COUNT )
	{
		GroupCount = MAX_GROUP_COUNT;
	}
	else if ( GroupCount == 0 )
	{
		GroupCount = 1;
	}

	// The number of tiles processed by each group.
	const int32 TilesPerGroup = TileCount / GroupCount;

	// The number of additional tiles that need to be processed.
	const int32 ExtraTileCount = TileCount % GroupCount;

	// The number of additional keys that need to be processed.
	const int32 ExtraKeyCount = Count % TILE_SIZE;

	// Determine how many passes are required.
	const int32 BitCount = GPUSORT_BITCOUNT;
	const int32 PassCount = BitCount / RADIX_BITS;

	// Setup sort parameters.
	SortParameters.RadixShift = 0;
	SortParameters.TilesPerGroup = TilesPerGroup;
	SortParameters.ExtraTileCount = ExtraTileCount;
	SortParameters.ExtraKeyCount = ExtraKeyCount;
	SortParameters.GroupCount = GroupCount;

	// Grab shaders.
	//ue-todo: Refactor to use EShaderPlatform directly instead of converting from FeatureLevel
	auto ShaderMap = GetGlobalShaderMap(GShaderPlatformForFeatureLevel[FeatureLevel]);
	TShaderMapRef<FGSRadixSortClearOffsetsCS> ClearOffsetsCS(ShaderMap);
	TShaderMapRef<FGSRadixSortSpineCS> SpineCS(ShaderMap);

	FGSRadixSortUpsweepCS::FPermutationDomain UpsweepPerm;
	UpsweepPerm.Set<FGSRadixSortUpsweepCS::FIndirect>(false);
	TShaderMapRef<FGSRadixSortUpsweepCS> UpsweepCS(ShaderMap, UpsweepPerm);

	FGSRadixSortDownsweepCS::FPermutationDomain DownsweepPerm;
	DownsweepPerm.Set<FGSRadixSortDownsweepCS::FIndirect>(false);
	TShaderMapRef<FGSRadixSortDownsweepCS> DownsweepCS(ShaderMap, DownsweepPerm);

	// Constant buffer workaround. Both shaders must use either the constant buffer or vertex buffer.
	check( UpsweepCS->RequiresConstantBufferWorkaround() == DownsweepCS->RequiresConstantBufferWorkaround() );
	const bool bUseConstantBufferWorkaround = UpsweepCS->RequiresConstantBufferWorkaround();


	
	// Execute each pass as needed.
	uint32 PassBits = DIGIT_COUNT - 1;
	for ( int32 PassIndex = 0; PassIndex < PassCount; ++PassIndex )
	{
		// Check to see if these key bits matter.
		if ( (PassBits & KeyMask) != 0 )
		{
			// Update uniform buffer.
			if ( bUseConstantBufferWorkaround )
			{
				void* ParameterBuffer = RHICmdList.LockBuffer( GRadixSortParametersBuffer.SortParametersBufferRHI, 0, sizeof(FGSRadixSortParameters), RLM_WriteOnly );
				FMemory::Memcpy( ParameterBuffer, &SortParameters, sizeof(FGSRadixSortParameters) );
				RHICmdList.UnlockBuffer( GRadixSortParametersBuffer.SortParametersBufferRHI );
			}
			else
			{
				SortUniformBufferRef = FGSRadixSortUniformBufferRef::CreateUniformBufferImmediate( SortParameters, UniformBuffer_SingleDraw );
			}

			//make UAV safe for clear
			RHICmdList.Transition({
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[0], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});
			
			// Clear the offsets buffer.
			SetComputePipelineState(RHICmdList, ClearOffsetsCS.GetComputeShader());
			SetShaderParametersLegacyCS(RHICmdList, ClearOffsetsCS, GGSSortOffsetBuffers.BufferUAVs[0]);

			DispatchComputeShader(RHICmdList, ClearOffsetsCS.GetShader(), 1, 1 ,1 );

			UnsetShaderParametersLegacyCS(RHICmdList, ClearOffsetsCS);

			RHICmdList.Transition({
				FRHITransitionInfo(SortBuffers.RemoteKeyUAVs[BufferIndex], ERHIAccess::Unknown, ERHIAccess::SRVCompute),
				FRHITransitionInfo(SortBuffers.RemoteValueUAVs[BufferIndex], ERHIAccess::Unknown, ERHIAccess::SRVCompute),
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[0], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			// Phase 1: Scan upsweep to compute per-digit totals.
			SetComputePipelineState(RHICmdList, UpsweepCS.GetComputeShader());

			SetShaderParametersLegacyCS(RHICmdList, UpsweepCS, SortUniformBufferRef, GGSSortOffsetBuffers.BufferUAVs[0], SortBuffers.RemoteKeySRVs[BufferIndex], SortUniformBufferRef, GRadixSortParametersBuffer.SortParametersBufferSRV);

			DispatchComputeShader(RHICmdList, UpsweepCS.GetShader(), GroupCount, 1, 1);

			UnsetShaderParametersLegacyCS(RHICmdList, UpsweepCS);

			//barrier both UAVS since for next step.
			RHICmdList.Transition({
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[0], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[1], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			if (bDebugOffsets)
			{
				UE_LOGF(LogGSGPUSort, Log, "\n========== UPSWEEP ==========");
				GGSSortOffsetBuffers.DumpOffsets(RHICmdList, 0);
			}

			// Phase 2: Parallel prefix scan on the offsets buffer.
			SetComputePipelineState(RHICmdList, SpineCS.GetComputeShader());
			SetShaderParametersLegacyCS(RHICmdList, SpineCS, GGSSortOffsetBuffers.BufferUAVs[1], GGSSortOffsetBuffers.BufferSRVs[0]);

			DispatchComputeShader(RHICmdList, SpineCS.GetShader(), 1, 1, 1 );

			UnsetShaderParametersLegacyCS(RHICmdList, SpineCS);

			if (bDebugOffsets)
			{
				UE_LOGF(LogGSGPUSort, Log, "\n========== SPINE ==========");
				GGSSortOffsetBuffers.DumpOffsets(RHICmdList, 1);
			}

			RHICmdList.Transition({
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[1], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
				FRHITransitionInfo(SortBuffers.RemoteKeyUAVs[BufferIndex ^ 0x1], ERHIAccess::Unknown, ERHIAccess::UAVCompute),
				FRHITransitionInfo(SortBuffers.RemoteValueUAVs[BufferIndex ^ 0x1], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			const bool bIsLastPass = ((PassBits << RADIX_BITS) & KeyMask) == 0;
			// Phase 3: Downsweep to compute final offsets and scatter keys.
			SetComputePipelineState(RHICmdList, DownsweepCS.GetComputeShader());

			{
				FRHIUnorderedAccessView* ValuesUAV = nullptr;
				if (bIsLastPass && SortBuffers.FinalValuesUAV)
				{
					ValuesUAV = SortBuffers.FinalValuesUAV;
					// Transition resource since FinalValuesUAV can also be SortBuffers.FirstValuesSRV.
					RHICmdList.Transition(FRHITransitionInfo(ValuesUAV, ERHIAccess::Unknown, ERHIAccess::UAVCompute));
				}
				else
				{
					ValuesUAV = SortBuffers.RemoteValueUAVs[BufferIndex ^ 0x1];
				}

				FRHIShaderResourceView* ValuesSRV = (PassIndex == 0 && SortBuffers.FirstValuesSRV) ? SortBuffers.FirstValuesSRV : SortBuffers.RemoteValueSRVs[BufferIndex];

				SetShaderParametersLegacyCS(RHICmdList, DownsweepCS, SortUniformBufferRef, SortBuffers.RemoteKeyUAVs[BufferIndex ^ 0x1], ValuesUAV, SortBuffers.RemoteKeySRVs[BufferIndex], ValuesSRV, GGSSortOffsetBuffers.BufferSRVs[1], GRadixSortParametersBuffer.SortParametersBufferSRV);
			}
			DispatchComputeShader(RHICmdList, DownsweepCS.GetShader(), GroupCount, 1, 1 );
			UnsetShaderParametersLegacyCS(RHICmdList, DownsweepCS);


			RHICmdList.Transition({
				FRHITransitionInfo(SortBuffers.RemoteKeyUAVs[BufferIndex ^ 0x1], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
				FRHITransitionInfo(SortBuffers.RemoteValueUAVs[BufferIndex ^ 0x1], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute)
			});

			// Flip buffers.
			BufferIndex ^= 0x1;

			if (bDebugSort || bDebugOffsets)
			{
				return BufferIndex;
			}
		}

		// Update the radix shift for the next pass and flip buffers.
		SortParameters.RadixShift += RADIX_BITS;
		PassBits <<= RADIX_BITS;
	}

	return BufferIndex;
}

/**
* Reads the element count from the supplied SRV to create indirect dispatch args. Also
* builds per-pass FGSRadixSortParameters.
**/
class FGSRadixSortIndirectArgsCS : public FGlobalShader
{
	DECLARE_SHADER_TYPE(FGSRadixSortIndirectArgsCS, Global);
public:
	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& OutEnvironment)
	{
		FGlobalShader::ModifyCompilationEnvironment(Parameters, OutEnvironment);
		OutEnvironment.SetDefine(TEXT("RADIX_SORT_INDIRECT_ARGS"), 1);
		SetRadixSortShaderCompilerEnvironment(OutEnvironment);
	}

	FGSRadixSortIndirectArgsCS() = default;

	explicit FGSRadixSortIndirectArgsCS(const ShaderMetaType::CompiledShaderInitializerType& Initializer)
		: FGlobalShader(Initializer)
	{
		ElementCount.Bind(Initializer.ParameterMap, TEXT("ElementCount"));
		RWSortParameters.Bind(Initializer.ParameterMap, TEXT("RWSortParameters"));
		RWIndirectArgs.Bind(Initializer.ParameterMap, TEXT("RWIndirectArgs"));
	}

	void SetParameters(
		FRHIBatchedShaderParameters& BatchedParameters,
		FRHIShaderResourceView* ElementCountSRV,
		FRHIUnorderedAccessView* RWSortParametersUAV,
		FRHIUnorderedAccessView* RWIndirectArgsUAV)
	{
		SetSRVParameter(BatchedParameters, ElementCount, ElementCountSRV);
		SetUAVParameter(BatchedParameters, RWSortParameters, RWSortParametersUAV);
		SetUAVParameter(BatchedParameters, RWIndirectArgs, RWIndirectArgsUAV);
	}

	void UnsetParameters(FRHIBatchedShaderUnbinds& BatchedUnbinds)
	{
		UnsetSRVParameter(BatchedUnbinds, ElementCount);
		UnsetUAVParameter(BatchedUnbinds, RWSortParameters);
		UnsetUAVParameter(BatchedUnbinds, RWIndirectArgs);
	}

private:
	LAYOUT_FIELD(FShaderResourceParameter, ElementCount);
	LAYOUT_FIELD(FShaderResourceParameter, RWSortParameters);
	LAYOUT_FIELD(FShaderResourceParameter, RWIndirectArgs);
};
IMPLEMENT_SHADER_TYPE(, FGSRadixSortIndirectArgsCS, TEXT("/Plugin/GaussianSplat/Private/GaussianSplatRadixSort.usf"), TEXT("RadixSort_IndirectArgs"), SF_Compute);

/**
 * Sort a buffer on the GPU, taking the element count from a GPU SRV.
 */
int32 SortGPUBuffersIndirect(FRHICommandList& RHICmdList, FGPUSortBuffers SortBuffers, int32 BufferIndex, uint32 KeyMask, FRHIShaderResourceView* CountSRV, ERHIFeatureLevel::Type FeatureLevel)
{
	check(CountSRV);
	const bool bDebugOffsets = GbSortDebugOffsets;
	const bool bDebugSort = GbSortDebug;

	SCOPED_DRAW_EVENT(RHICmdList, SortGPUIndirect);

	// Determine how many passes are required.
	const int32 BitCount = GPUSORT_BITCOUNT;
	const int32 PassCount = BitCount / RADIX_BITS;

	// Grab shaders.
	//ue-todo: Refactor to use EShaderPlatform directly instead of converting from FeatureLevel
	auto ShaderMap = GetGlobalShaderMap(GShaderPlatformForFeatureLevel[FeatureLevel]);
	TShaderMapRef<FGSRadixSortIndirectArgsCS> SetupCS(ShaderMap);
	TShaderMapRef<FGSRadixSortClearOffsetsCS> ClearOffsetsCS(ShaderMap);
	TShaderMapRef<FGSRadixSortSpineCS> SpineCS(ShaderMap);

	// Upsweep / Downsweep: pick the INDIRECT_DISPATCH=1 permutation of the
	// unified shader classes. The direct-path callers in SortGPUBuffers pick
	// the false permutation. Both permutations share the same .usf entry
	// point; the define switches RadixSortUB between cbuffer and SRV access.
	FGSRadixSortUpsweepCS::FPermutationDomain UpsweepPerm;
	UpsweepPerm.Set<FGSRadixSortUpsweepCS::FIndirect>(true);
	TShaderMapRef<FGSRadixSortUpsweepCS> UpsweepCS(ShaderMap, UpsweepPerm);

	FGSRadixSortDownsweepCS::FPermutationDomain DownsweepPerm;
	DownsweepPerm.Set<FGSRadixSortDownsweepCS::FIndirect>(true);
	TShaderMapRef<FGSRadixSortDownsweepCS> DownsweepCS(ShaderMap, DownsweepPerm);

	FRHIBuffer* IndirectArgsBuffer = GRadixSortIndirectGlobals.IndirectArgsBuffer;

	// Phase -1: setup. Args-gen CS reads the count and writes the per-pass params
	// table + dispatch-indirect args. After this, the params SRV and indirect
	// args buffer stay valid for every Upsweep/Downsweep in this call.
	{
		RHICmdList.Transition({
			FRHITransitionInfo(GRadixSortIndirectGlobals.ParamsBufferUAV, ERHIAccess::Unknown, ERHIAccess::UAVCompute),
			FRHITransitionInfo(GRadixSortIndirectGlobals.IndirectArgsBufferUAV, ERHIAccess::Unknown, ERHIAccess::UAVCompute)
		});

		SetComputePipelineState(RHICmdList, SetupCS.GetComputeShader());
		SetShaderParametersLegacyCS(
			RHICmdList,
			SetupCS,
			CountSRV,
			GRadixSortIndirectGlobals.ParamsBufferUAV,
			GRadixSortIndirectGlobals.IndirectArgsBufferUAV);

		DispatchComputeShader(RHICmdList, SetupCS.GetShader(), 1, 1, 1);

		UnsetShaderParametersLegacyCS(RHICmdList, SetupCS);

		// Params -> SRV for Upsweep/Downsweep, IndirectArgs -> IndirectArgs for the indirect dispatches.
		RHICmdList.Transition({
			FRHITransitionInfo(GRadixSortIndirectGlobals.ParamsBufferUAV, ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
			FRHITransitionInfo(GRadixSortIndirectGlobals.IndirectArgsBufferUAV, ERHIAccess::UAVCompute, ERHIAccess::IndirectArgs)
		});
	}

	// Execute each pass as needed.
	uint32 PassBits = DIGIT_COUNT - 1;
	for ( int32 PassIndex = 0; PassIndex < PassCount; ++PassIndex )
	{
		// Check to see if these key bits matter.
		if ( (PassBits & KeyMask) != 0 )
		{
			//make UAV safe for clear
			RHICmdList.Transition({
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[0], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			// Clear the offsets buffer.
			SetComputePipelineState(RHICmdList, ClearOffsetsCS.GetComputeShader());
			SetShaderParametersLegacyCS(RHICmdList, ClearOffsetsCS, GGSSortOffsetBuffers.BufferUAVs[0]);

			DispatchComputeShader(RHICmdList, ClearOffsetsCS.GetShader(), 1, 1, 1);

			UnsetShaderParametersLegacyCS(RHICmdList, ClearOffsetsCS);

			RHICmdList.Transition({
				FRHITransitionInfo(SortBuffers.RemoteKeyUAVs[BufferIndex], ERHIAccess::Unknown, ERHIAccess::SRVCompute),
				FRHITransitionInfo(SortBuffers.RemoteValueUAVs[BufferIndex], ERHIAccess::Unknown, ERHIAccess::SRVCompute),
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[0], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			// Phase 1: Scan upsweep to compute per-digit totals.
			SetComputePipelineState(RHICmdList, UpsweepCS.GetComputeShader());

			SetShaderParametersLegacyCS(
				RHICmdList,
				UpsweepCS,
				GGSSortOffsetBuffers.BufferUAVs[0],
				SortBuffers.RemoteKeySRVs[BufferIndex],
				GRadixSortIndirectGlobals.ParamsBufferSRV,
				static_cast<uint32>(PassIndex));

			RHICmdList.DispatchIndirectComputeShader(IndirectArgsBuffer, 0);

			UnsetShaderParametersLegacyCS(RHICmdList, UpsweepCS);

			//barrier both UAVS since for next step.
			RHICmdList.Transition({
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[0], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[1], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			if (bDebugOffsets)
			{
				UE_LOGF(LogGSGPUSort, Log, "\n========== UPSWEEP ==========");
				GGSSortOffsetBuffers.DumpOffsets(RHICmdList, 0);
			}

			// Phase 2: Parallel prefix scan on the offsets buffer.
			SetComputePipelineState(RHICmdList, SpineCS.GetComputeShader());
			SetShaderParametersLegacyCS(RHICmdList, SpineCS, GGSSortOffsetBuffers.BufferUAVs[1], GGSSortOffsetBuffers.BufferSRVs[0]);

			DispatchComputeShader(RHICmdList, SpineCS.GetShader(), 1, 1, 1);

			UnsetShaderParametersLegacyCS(RHICmdList, SpineCS);

			if (bDebugOffsets)
			{
				UE_LOGF(LogGSGPUSort, Log, "\n========== SPINE ==========");
				GGSSortOffsetBuffers.DumpOffsets(RHICmdList, 1);
			}

			RHICmdList.Transition({
				FRHITransitionInfo(GGSSortOffsetBuffers.BufferUAVs[1], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
				FRHITransitionInfo(SortBuffers.RemoteKeyUAVs[BufferIndex ^ 0x1], ERHIAccess::Unknown, ERHIAccess::UAVCompute),
				FRHITransitionInfo(SortBuffers.RemoteValueUAVs[BufferIndex ^ 0x1], ERHIAccess::Unknown, ERHIAccess::UAVCompute)
			});

			const bool bIsLastPass = ((PassBits << RADIX_BITS) & KeyMask) == 0;
			// Phase 3: Downsweep to compute final offsets and scatter keys.
			SetComputePipelineState(RHICmdList, DownsweepCS.GetComputeShader());

			{
				FRHIUnorderedAccessView* ValuesUAV = nullptr;
				if (bIsLastPass && SortBuffers.FinalValuesUAV)
				{
					ValuesUAV = SortBuffers.FinalValuesUAV;
					// Transition resource since FinalValuesUAV can also be SortBuffers.FirstValuesSRV.
					RHICmdList.Transition(FRHITransitionInfo(ValuesUAV, ERHIAccess::Unknown, ERHIAccess::UAVCompute));
				}
				else
				{
					ValuesUAV = SortBuffers.RemoteValueUAVs[BufferIndex ^ 0x1];
				}

				FRHIShaderResourceView* ValuesSRV = (PassIndex == 0 && SortBuffers.FirstValuesSRV) ? SortBuffers.FirstValuesSRV : SortBuffers.RemoteValueSRVs[BufferIndex];

				SetShaderParametersLegacyCS(
					RHICmdList,
					DownsweepCS,
					SortBuffers.RemoteKeyUAVs[BufferIndex ^ 0x1],
					ValuesUAV,
					SortBuffers.RemoteKeySRVs[BufferIndex],
					ValuesSRV,
					GGSSortOffsetBuffers.BufferSRVs[1],
					GRadixSortIndirectGlobals.ParamsBufferSRV,
					static_cast<uint32>(PassIndex));
			}
			RHICmdList.DispatchIndirectComputeShader(IndirectArgsBuffer, 0);
			UnsetShaderParametersLegacyCS(RHICmdList, DownsweepCS);

			RHICmdList.Transition({
				FRHITransitionInfo(SortBuffers.RemoteKeyUAVs[BufferIndex ^ 0x1], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute),
				FRHITransitionInfo(SortBuffers.RemoteValueUAVs[BufferIndex ^ 0x1], ERHIAccess::UAVCompute, ERHIAccess::SRVCompute)
			});

			// Flip buffers.
			BufferIndex ^= 0x1;

			if (bDebugSort || bDebugOffsets)
			{
				return BufferIndex;
			}
		}

		// Advance the pass bits for the next pass. (RadixShift is GPU-resident
		// in RadixSortParameterBuffer, so no CPU-side update is needed here.)
		PassBits <<= RADIX_BITS;
	}

	return BufferIndex;
}
} // namespace GaussianSplatGPUSortCompat
