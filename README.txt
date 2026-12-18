《显影》UE 5.8.4 团队交接版
2026-12-17

双击 XianYing.uproject，或在 Epic Games Launcher 用 UE 5.8.4 打开它。
工程内的 EngineAssociation 为 5.8。补丁版本请在引擎版本卡片或编辑器的
Help > About Unreal Editor 中确认。团队联调统一使用 UE 5.8.4。

接手方式

1. 解压整个交接包。用 UE 5.8.4 打开 XianYing_Blank/XianYing.uproject。
   Mac Apple Silicon 已附本次编译的编辑器模块。Windows 首次打开需要从源码编译，
   先安装 Visual Studio 的“使用 C++ 的游戏开发”工作负载和 Windows SDK。
   如果双击重编译失败，关掉编辑器，把下列两处路径换成你电脑的实际路径，再在 PowerShell 运行。
   & "UE安装目录\Engine\Build\BatchFiles\Build.bat" XianYingEditor Win64 Development "工程绝对路径\XianYing.uproject" -WaitMutex
2. 工程默认打开暗房。想单独调试负责的片段，在内容浏览器打开对应地图，再点 Play。
   living_room 第一张照片后的黑场会进入 garden。两段快门都支持鼠标左键、空格或 PICO 右手扳机。
3. garden 已接入 B02 花园演出。dining_room 有固定机位的起始地图，
   portrait_wall 已放入客厅扫描，供遗照上墙段继续制作。
   剧本与可重导入的客厅、人物、对白素材在交接包的“制作参考”目录。

正式地图与制作分工

  L_Darkroom      暗房入口，显影照片后已能进入 living_room。
  living_room     第一张照片的客厅，含 B01-01 到 B01-03、两段固定机位和第一张快门。
  garden          第二张照片的花园，含第 40–58 条台词、挪椅和第二次快门。
  dining_room     第三张照片的餐厅，已接入取景器，待放场景和演出。
  portrait_wall   遗照贴到客厅墙上，已放客厅扫描并接入取景器，待制作遗照动画。

老屋取景器与换场

四张老屋地图都用同一套固定取景器。选中关卡里已有的 CameraActor 调构图，
Actor > Tags 里保留 OldHouseViewfinder。每张地图只保留一个带这个标签的相机。
进入 Play 自动套取景框。镜头位置和角度固定，画面只有取景框。演员和道具动画
可放在各自的 Sequencer。手动选择机位时先调相机，再用 Play 检查方形裁切。

花园完成第二次快门后显示剩余 1 张胶片，并播完第 55–58 条对话进入黑场。
花园整段时间线在 Cinematics/LS_B02_Garden_Final。花园之后的地图跳转在后续关卡联调时接入。
本工程包含五张正式地图和打包清单。
各自交回负责的地图、独立 Sequencer、资产和新增依赖，交由一人合进总工程。

工程目录

XianYing.uproject              打开工程的入口。记录引擎系列、项目插件等。
Config/                       全队共用的项目设置。接入场景后在这里管理入口地图、
                              VR 渲染、Android 打包等设置。
Plugins/                      存放项目级插件。后续接入团队已验证的 PICO SDK
                              和高斯渲染插件，并记录版本与支持平台。
Content/XianYing/             《显影》的 UE 游戏资产目录。编辑器内对应 /Game/XianYing。
  Maps/Production/            暗房、客厅、花园、餐厅和遗照上墙的正式地图。
  Maps/Tests/                 单项测试地图，例如 L_Test_Grab、L_Test_Transition。
  Core/XR/                    全体验共用的 XR Pawn、头显、手部跟踪和 VR 出生逻辑。
  Core/Input/                 输入动作和映射，例如抓取、松手、确认与自拍。
  Core/Flow/                  游戏段落推进与黑场换场。接收动作完成事件并启动下一段。
  Interactions/Darkroom/      暗房道具蓝图，例如抓相纸、相纸入盘和抬盘显影。
  Interactions/OldHouse/      老屋交互蓝图，例如取景、自拍触发和照片定格。
  Environments/Darkroom/      暗房高斯背景、场景网格和碰撞代理。
  Environments/OldHouse/      老屋高斯背景、场景网格和碰撞代理。
  Characters/                 人物与手部模型、骨骼及动画资产。
  Cinematics/                 Sequencer 资产，例如爷爷入画、孙子入座和快门时间点。
  Audio/Dialogue/             旁白和人物对白。按脚本段落编号，方便对齐时序。
  Audio/SFX/                  离散音效，例如快门、相纸、餐具和脚步。
  Audio/Ambience/             持续环境声，例如暗房底噪和老屋室内声。
  UI/                         界面资产，例如取景框、手势提示和自拍倒计时显示。
  Shared/                     两个场景共用的材质、纹理和通用资产。

在内容浏览器的 XianYing/Maps/Production 下可单独打开任一正式地图。
片头从暗房进入，显影后的照片会带玩家进入客厅。
living_room 进入 Play 后自动播放完整 B01。孙子是画外音，爷爷靠手势与视线回应。
第 22 条后用黑场切到广角。第 24 条独白说到“每次听见那句”时，电视画面和第 23 条同帧进入。快门定格后接第 35–39 条画外音。
完整时间线在 Cinematics/LS_B01_LivingRoom_Final，机位、快门和黑场的时间由序列标记控制。
场景更新时，把新 3DGS 导入对应的 Environments 子目录，在正式地图里选择高斯 Actor，
在 Details 的 Gaussian Splat Component 下替换 Asset，再核对位置、朝向和比例。
内容浏览器若隐藏了空目录，在 Settings 下打开 Show Folders 和 Show Empty Folders。

当前测试关卡与 PICO 配置

  XianYing/Maps/Tests/L_Test_Darkroom_GS
  暗房渲染验证。在 Mac 上打开地图后点 Play，用测试相机查看已转正的 3DGS。
  高斯资产在 XianYing/Environments/Darkroom/GS_Darkroom_Workbench_Test。
  原始 PLY 约 338 万点。发布前用目标头显测试可用点数和双眼渲染。

  XianYing/Maps/Tests/L_Test_PICO_Input
  APK 的当前测试入口。有 UE 自带的 XR Pawn、输入映射和可抓取方块。
  蓝色瞄准线变绿时，按住同侧 PICO 手柄握键可抓取方块，松开即放下。
  模拟器打开手柄按键模式后，左手握键是 E，右手握键是 O。
  射线只放在这张测试地图中，对应项目内的 Plugins/XianYingXRTests。
  OpenXRHandTracking 提供裸手关节追踪，
  可接给暗房的捏合蓝图。相纸、显影和自拍的业务逻辑在后续段落开发时接入。
  XR 模板蓝图和输入保留在 Content/XRFramework 与 Content/XRMannequins，
  方便保持原始资产引用。

  XianYing/Maps/Tests/L_Test_PlayerHand_XR
  PICO 裸手抓杯测试。选中大纲里的 XR_Player_Hands_Test，在 PlayerHands
  子 Actor 组件里查看 BP_PlayerHands。该组件挂在 BP_XRPawn 的 VROrigin 下，
  位置和旋转为零。测试地图中的 PICO_Hand_Tracking_Test 启动 OpenXR 的
  Live Link 手部关节数据源，带动 Content/XianYing/Characters/PlayerHand 中的手模。
  进入裸手模式后，把手掌靠近杯子，拇指和食指捏合，抬手再张开手指。
  独立测试 APK 在 Saved/PICO_TestBuild/HandXR，包名 com.xianying.vr.handtest。
  首次运行允许手部追踪。真机需在系统中开启手部追踪，确认双手朝向后再接入正式关卡。

项目使用 UE 5.8.4 内置的 OpenXR、OpenXRHandTracking 与 PICO Controller。
Android 使用 ARM64、Vulkan、OpenXR Immersive 与 ASTC。测试包名为
com.xianying.vr。本机工具链按 UE 安装的版本配置为编译 API 36、NDK r27c、
JDK 21。目标 API 35，最低 API 32。测试过的旧 APK 也使用最低 API 32。
项目保留高斯移动端所需的 Mobile HDR 与强制深度解析设置。双眼效果待真机验证。

打包入口为 Platforms > Android > Android (ASTC) > Package Project。
每台打包机需在 Epic Launcher 的 UE 5.8.4 安装选项中勾选 Android 目标平台，
并在 Project Settings > Android SDK 指向自己的 SDK、NDK 和 JDK 21。
本机绝对路径在 Config/UserEngine.ini，团队交接时由各自电脑配置。

导入与交接

1. 单个 FBX、贴图或音频从 UE 内容浏览器导入。原始扫描、分层美术和录音工程
   保留在团队素材目录。项目里按上面的路径保存 UE 已导入或生成的资产。
2. 来自其他 UE 测试工程的地图或蓝图用 Asset Actions > Migrate 迁到新工程的
   Content。迁移会沿用已有的资产相对路径，迁完再用内容浏览器移动并核对引用。
3. 文件名用英文及数字。比如地图 L_Darkroom，蓝图 BP_DevelopingTray，
   输入动作 IA_Grab，输入映射 IMC_XR，序列 LS_B04_SelfTimer。
   暗房和老屋的地图可以分别编辑。同一张地图或同一个蓝图由一人负责合并。
4. 暗房已设为 Game Default Map，五张正式地图已登记到 Packaging 清单。
   PICO 真机需要在合并后核对双眼取景器、裁切边界、音画和换场。
5. 整份工程交接包含 .uproject、Config、Content、Source 和项目所需的 Plugins。
   本包附 Mac 编辑器模块。Saved、Intermediate、DerivedDataCache 和本机 SDK
   配置由各电脑生成。合并时从内容浏览器迁移新增资产并核对引用。
