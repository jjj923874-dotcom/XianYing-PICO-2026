# GaussianSplat 插件：UE 5.9 → UE 5.8 移植（2026-12-08）

把 UE 5.9 官方实验性插件 `GaussianSplat` 移植到 UE 5.8，用来在《显影》中同时满足两点：
- PICO SDK 6.3.1（包含手势功能）只支持 UE 5.7 / 5.8；
- 官方 3DGS 插件只在 UE 5.9 里有。

## 目录

| 路径 | 内容 |
|---|---|
| `GaussianSplat/` | **移植后的插件源码**（以后改插件就改这里，比如视锥遮罩） |
| `Package_Win64/` | 用 RunUAT BuildPlugin 编译出的 Win64 版插件（带编辑器 DLL） |
| `Package_Android/` | Android arm64 编译验证的产物 |
| `GS58Test/` | 最小的 5.8 测试工程：插件、一个 136 万点的 PLY、`L_GSTest` 关卡 |
| `Shots/` | 5.8 编辑器里的渲染截图 |
| `gs58_import.py` / `gs58_capture.py` | 导入 PLY 建关卡的脚本 / 自动截图脚本 |
| `build_*.log`、`cook_android.log` | 编译和 cook 日志 |

## 改了什么（源码中都标了 `UE5.8 port`）

1. **去掉 zstd**（`GaussianSplatEditor.Build.cs`）
   - 原因：5.8 没有 zstd 模块。
   - 影响：**不能导入 SPZ v4**。PLY 和旧版 SPZ 不受影响。如果 World Labs 导出的是 SPZ v4，先转成 PLY。
2. **`AxisDisplayInfo::FormatSpatialExtent` 改成 `FString::Printf`**（`GaussianSplat.cpp`）
   - 只影响资产标签里尺寸的显示格式。
3. **`VET_UInt2` 改成 `VET_UShort4`**（`GaussianSplatRenderPipeline.cpp`）
   - 着色器 `GaussianSplatHardwareRasterize.usf` 里用 `uint4` 接收，再拼回 `uint2`：`x = c.x | c.y<<16`，`y = c.z | c.w<<16`。
   - 这条只走 vertex attribute fetch 路径，也就是不支持 VS SRV 的平台。
4. **反向移植 `SortGPUBuffersIndirect`**
   - 5.8 引擎没有这个函数，它是 GPU-driven、cluster 剔除和 LOD 依赖的间接排序。
   - 新增 `GaussianSplatSceneViewExtension/Private/GaussianSplatGPUSortCompat.cpp`，内容是 5.9 的 `Engine/Private/GPUSort.cpp` 第 1–1065 行。类名都改成 `FGS*` 并放进 `namespace GaussianSplatGPUSortCompat`，uniform buffer 改名 `GSRadixSortUB`，cvar 改名 `GaussianSplat.GPUSort.*`。
   - 新增着色器 `Shaders/Private/GaussianSplatRadixSort.usf`：5.9 的 `RadixSortShaders.usf`，`RadixSortUB` 改成 `GSRadixSortUB`，include 改用绝对路径 `/Engine/Private/Common.ush`。
5. **删除 `Content/LUTs`**
   - 原因：这两个是 5.9 保存的 VolumeTexture，5.8 读不了，cook 会报错。
   - 影响：只有可选的 "Invert UE Tone Curve" 功能不可用（默认关闭，代码里缺 LUT 时会安全跳过）。
   - 要恢复的话，需要在 5.8 里重新生成这两张 3D LUT。

## 已验证

- ✅ Win64 编辑器编译通过（BuildPlugin，0 警告）。
- ✅ Android arm64 编译通过。
- ✅ 5.8 编辑器里导入 136 万点 PLY 约 3 秒，能正常渲染（见 `Shots/`）。
- ✅ Android_ASTC cook 成功，0 错误 0 警告。cook 时生成了 Vulkan ES3.1 全局着色器，插件着色器（含移植的排序）没有被移动端排除。设置：`r.MobileHDR=True`、MultiView。

## 还没验证

- ❌ **还没上 PICO 真机或模拟器**：画面是否正确、帧率多少、MultiView 下是否正常。
- ❌ 排序在 Vulkan 上是否正确（是否有闪烁）。
- ❌ 还没装进主项目 `PICO_261207test 5.8`。主项目的编辑器当时开着，没有动它。

## 装进主项目的方法

1. 关闭主项目的编辑器。
2. 把 `Package_Win64/` 的内容（不要 `HostProject`）复制到 `PICO_261207test 5.8/Plugins/GaussianSplat/`。也可以直接复制 `GaussianSplat/` 源码，让项目自己编译，主项目本来就是 C++ 项目。
3. 在 `.uproject` 里加上 `{ "Name": "GaussianSplat", "Enabled": true }` 和 `Niagara`。
4. **PICO 上必须改成 `r.MobileHDR=True`**：插件在后处理阶段绘制，MobileHDR 关闭时移动端会跳过后处理。改完后 NPR 材质需要重新调色。

## 重新编译

```powershell
foreach($k in 'HTTP_PROXY','HTTPS_PROXY','ALL_PROXY'){ Remove-Item "env:$k" -ErrorAction SilentlyContinue }
foreach($k in 'ANDROID_HOME','ANDROID_SDK_ROOT','NDKROOT','NDK_ROOT','JAVA_HOME'){ Set-Item "env:$k" ([Environment]::GetEnvironmentVariable($k,'User')) }
& "D:\Epic\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin "-Plugin=D:\wzj244906115\GaussianSplat_UE58_port\GaussianSplat\GaussianSplat.uplugin" "-Package=D:\wzj244906115\GaussianSplat_UE58_port\Package_Win64" -TargetPlatforms=Win64 -Rocket
```

把 `-TargetPlatforms` 改成 `Android`，再加上 `-NoHostPlatform`，就是 Android 版。
