# 《显影》 / XianYing v1.9.1

**[下载 v1.9.1 APK（PICO Space Pro）](https://github.com/jjj923874-dotcom/XianYing-PICO-2026/releases/download/v1.9.1/XianYing_Five_PICO_ARM64_v1.9.1.apk)**

UE 5.8.4 · PICO Space Pro · Android ARM64 / ASTC / Vulkan

## 实机体验

包名 com.xianying.fivemerge，版本码 11，应用名 XianYing Five 1.9.1。
APK 内置资源。测试时连接已授权 USB 调试的头显，执行 adb install -r XianYing_Five_PICO_ARM64_v1.9.1.apk。覆盖安装需要同一签名。

## 五关路线

暗房显影后进入客厅。客厅、花园等待拍照提示后，按右手扳机或右手捏合。餐厅与遗照墙共用 L_VR45，演出后回到暗房。
v1.9.1 修复客厅字幕第一次更新时 OpenXR 静态交换链导致的退出。PICO Space Pro 已复测客厅对白、拍照及进入花园。

## 工程构建

仓库使用 Git LFS。克隆后运行 git lfs pull，再用 Unreal Engine 5.8.4 打开根目录的 XianYing.uproject。引擎需可用 OpenXR 和 PICOController。
Windows 开发机需 Visual Studio 2022、Windows SDK、JDK 21、Android SDK、NDK 27.2.12479018 和 Python 3。
把 UE_ROOT 设为包含 Engine 的 UE 目录后，在仓库根目录运行 .\Tools\UE.ps1 -Task Editor 编译编辑器模块，或 .\Tools\UE.ps1 -Task Android 打包 APK。APK 位于 Builds/Merge18/Android_ASTC。
打包脚本对客厅及指定的音频、动画使用 Donor14 的 85 项 Android 烘焙文件，通过 Docs/donor18.sha256 校验。新花园地图和环境来自本次 Cook。Donor14 的文件供 Cook 后覆盖使用。
Docs/Update_v1.8.txt 和 Docs/Update_v1.9.txt 记录场景、交互和混音改动。Tools/UE.ps1 另提供 Test、TestNoInput 和 Log。
