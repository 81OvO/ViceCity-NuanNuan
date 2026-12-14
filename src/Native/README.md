# 罪城暖暖工作台 · 原生模块源代码

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载发布包](https://github.com/81OvO/ViceCity-NuanNuan/releases)

本目录随 v1.0.0-preview.10 分发，供查阅、修改和重新编译。使用工作台无需安装编译器，也无需把本目录复制到游戏或运行环境中。请随二进制分发包保留对应源代码和许可。

## 构建

Windows x64 下准备 [Zig 0.15.2](https://ziglang.org/download/)，把本目录复制到可写的短英文路径，Zig 所在路径也使用英文。将 zig.exe 所在目录加入当前进程 PATH 后，在此目录打开 PowerShell 执行以下命令。

    $zig = (Get-Command zig.exe -CommandType Application).Source
    .\runtime\source\build-pricilla.ps1 -Zig $zig -VodkaFace
    .\reader\build.ps1 -Zig $zig
    .\makeup\build.ps1 -Zig $zig
    .\guard\build.ps1 -Zig $zig

首条构建指令输出运行库路径。工作台使用同一份 MandyLarpRuntime.dll 的两个独立副本，分别位于 mods 和 人物版本\Studio。后三条把 NpcTargetReader.asi、VodkaLiveMakeup.asi 和 VodkaMakeupGuard.asi 分别输出到各自目录的 out。需要离线测试时将首条构建指令的 -VodkaFace 改为 -Test，另三条追加 -Test。源码随附 SDK 头文件，离线测试不需启动游戏。正式安装包和人物清单会校验文件散列，修改代码后需同步更新相关清单和脚本，避免混用其他构建的二进制。

## 许可和修改记录

运行库和这三个原生插件随附 GPL 第 3 版许可全文，见 COPYING。源文件标注 GPL-3.0-or-later 的部分也可按后续版本使用。各第三方部分保留原许可。软件按原样提供，不附带担保。本说明只适用于这里列出的模块，不授予对游戏文件、商标或外部独立组件的权利。

- runtime 为修改过的 MandyLarpRuntime，保留原 GPL-3.0-or-later 头标记。罪城暖暖版截至 2026-12-14 的改动包括独立宿主适配、面部与妆容、体型与肌肉、肤色、配置变更检测和实时试妆接口。2026-12-14 的 preview.4 加入模板发型保持，区分换装副本和真正的剪染预览，补充 Home 切换与资源可用性检查。preview.9 沿用原更新间隔，在过场、同伴视角和商店预览中尝试为露西亚保持体型与肌肉设置。无法确认角色归属或资源尚未就绪时跳过。健身数据只在非剧情镜头中从玩家控制的露西亚身上采集。实际画面和引擎时序尚未验证。构建使用的 [VIper](https://github.com/viper-community/viper/tree/e05638128b3624caecafd74a8b3d2145ba6bb59a/crates/viper-layout/src) 布局参考见 runtime/source/layout/game_layout.h。此处不含独立的 Everyone Is Mandy 原始插件。
- reader、makeup、guard 分别实现先按 Z 再按右键的目标采集、实时试妆及恢复、防花妆。2026-12-14 将三个构建脚本中的开发机路径改为显式传入 Zig 和相对 SDK 路径。各测试文件仅用于离线验证。
- sdk/include/shvi/shvi.h 来自 [ScriptHook VI v0.1.0](https://github.com/modpapi/scripthook-vi/tree/v0.1.0)，Copyright (C) 2026 the ScriptHook VI contributors，GPL-3.0-or-later。2026-12-14 按本次插件的编译接口保留 ABI 1.7，移除版本头依赖、较新的接口和附加注释，使用 CRLF 换行。头文件 SHA-256 为 62742696FB624BD9FDCF95D5B8C548DF1192D6E5A2D99BCF47B492C5BFD532B4。此头文件只用于编译，实际加载还需 ScriptHook VI 宿主。
- 运行库和防花妆模块使用 [MinHook](https://github.com/TsudaKageyu/minhook) 和 HDE，许可见 MINHOOK-LICENSE.txt。运行库中的 appearance/trampoline.c 为适配版本。
- 采集插件的模型名称表由 [Kerosene](https://github.com/ACDevkit/Kerosene) 的 data/peds.txt 生成。MIT 声明见 KEROSENE-LICENSE.txt。关于体型控制和相关研究的署名另见 runtime/source/LUCIA-MUSCLE-NOTICES.md。
- Zig 和工具链运行库相关许可见 toolchain。编译器本身未包含在内。
