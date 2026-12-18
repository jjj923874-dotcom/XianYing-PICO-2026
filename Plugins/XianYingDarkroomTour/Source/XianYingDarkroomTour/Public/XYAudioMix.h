#pragma once
// v1.9 音量平衡：背景音乐 / 环境声调低，台词调高。
// 第二、三关的声音资产来自 Donor14 旧烘焙文件，改不了源资产，
// 所以在运行时、每张地图开始前统一乘一个系数（对第一关同样生效）。
// 要再调整，只改下面表里的系数即可。系数是乘在资产原有 Volume 上的。
#include "CoreMinimal.h"
#include "Sound/SoundWave.h"
#include "UObject/UObjectGlobals.h"

namespace XYAudioMix
{
struct FEntry { const TCHAR* Path; float Scale; };

inline const FEntry* Table(int32& Num)
{
    static const FEntry Entries[] = {
        // 实测（v1.8 源文件 + 序列音量曲线）：
        //   第一关 旁白比音乐还低约 4 dB（音乐太吵）→ 音乐 -14 dB，旁白 +3 dB，旁白高出音乐约 13 dB
        //   第二、三关 台词本来就比音乐高 15~16 dB → 音乐再 -4.4 dB，台词 +1.6 dB
        // 游戏里还有全局增益 1.65（DarkroomTour.cpp），台词峰值已接近满刻度，
        // 峰值高的两段（B01_Dialogue_34、B01_Monologue_24）少提或不提，避免破音。
        // ---- 背景音乐 / 环境声：调低 ----
        { TEXT("/Game/XianYing/Audio/Music/MUS_Darkroom_SquareBox_Loop.MUS_Darkroom_SquareBox_Loop"), 0.2f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Music_OldHouse.B01_Music_OldHouse"), 0.6f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Final_Roomtone.B01_Final_Roomtone"), 0.6f },
        { TEXT("/Game/XianYing/Audio/B02Final/B02_Score.B02_Score"), 0.6f },
        { TEXT("/Game/XianYing/Audio/B02Final/B02_Ambience.B02_Ambience"), 0.6f },
        // ---- 台词 / 旁白：调高 ----
        { TEXT("/Game/XianYing/Audio/Dialogue/Darkroom/S_Darkroom_Narration15.S_Darkroom_Narration15"), 1.4f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Dialogue_11_21.B01_Dialogue_11_21"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Dialogue_22.B01_Dialogue_22"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Dialogue_25_33.B01_Dialogue_25_33"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Dialogue_34.B01_Dialogue_34"), 1.0f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Monologue_24.B01_Monologue_24"), 1.1f },
        { TEXT("/Game/XianYing/Audio/B01Final/B01_Voiceover_35_39.B01_Voiceover_35_39"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B02Final/B02_40_44.B02_40_44"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B02Final/B02_45.B02_45"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B02Final/B02_46_54.B02_46_54"), 1.2f },
        { TEXT("/Game/XianYing/Audio/B02Final/B02_55_58.B02_55_58"), 1.2f },
    };
    Num = UE_ARRAY_COUNT(Entries);
    return Entries;
}

// 每个资产对象只乘一次（地图切换后同一对象仍在内存里时不会重复叠加）。
inline void Apply()
{
    // 编辑器里（关卡编辑 / PIE）不改，避免把改过的音量误存进资产；打包后的游戏和 -game 模式才生效。
    if (GIsEditor) return;
    static TMap<FString, TWeakObjectPtr<USoundWave>> Done;
    int32 Num = 0;
    const FEntry* Entries = Table(Num);
    for (int32 i = 0; i < Num; ++i)
    {
        const FString Path(Entries[i].Path);
        if (const TWeakObjectPtr<USoundWave>* Prev = Done.Find(Path); Prev && Prev->IsValid()) continue;
        USoundWave* Sound = LoadObject<USoundWave>(nullptr, Entries[i].Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (!Sound) continue;
        Sound->Volume *= Entries[i].Scale;
        Done.Add(Path, Sound);
        UE_LOG(LogTemp, Display, TEXT("XY19 mix %s x%.2f -> %.3f"), *Sound->GetName(), Entries[i].Scale, Sound->Volume);
    }
}
}
