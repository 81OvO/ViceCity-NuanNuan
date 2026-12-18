# 罪城暖暖工作台独立版 v1.0.2 源码

Windows x64 离线剧情工作台。五个页面分别用于 ID 抓取、换脸与回退、妆容调整、体型调整和肤色调整。支持定向与附近人物采集、抓取妆容、实时试妆、恢复、收藏、内置脸模和整体倍率微调。运行库中的防花妆逻辑可在工作台关闭后继续工作。

v1.0.2 的管理器、工作台和原生运行库均由配套源码构建，文件版本为 1.0.2.0。管理器按手选的两个目录校验 Xbox 1.0.2.1（1794606036）游戏主程序与九项工作台组件。使用者需另备兼容的 Windows 宿主，从 mods 加载 NuanNuanRuntime.dll。人物版本目录只保留同版校验副本。无需安装脚本框架或 ASI。管理器检查通过后，仍需确认宿主的加载能力及实际游戏表现。

本目录的 SHA256SUMS.txt 覆盖源码、测试、编译输入与许可，排除清单自身。Release-Studio.sha256 记录正式包 Studio 目录的九项文件，与 Manager/Manifest.cs 一致。完整包根目录的 SHA256SUMS.txt 另含管理器及配套文件。

## 管理器与采集

v1.0.2 调整了多层清理、延迟读回和显示来源确认。原生套妆在稳定窗口内只提交一次，未确认结果与明确拒绝分开处理。继续支持带目录提示的完整人物报告、抓取分件和整妆预览、原生套妆搜索及试妆确认保护。管理器保留[可选组件文件核验](Manager/VISE.md)。

[管理器重建与复验](Manager/维护说明.md)。管理器按所选目录维护原安装位置。原生模块保留对角色身份、读数有效性和场景归属的检查。附近与完整采集分别记录模型尺度 model_scale 和实例尺度 instance_scale，未知字段保留空值，旧记录不回填。两者均为相对倍率。NPC 采集只读。另增独立的倍率选择功能，只有用户显式保存倍率后，原生模块才会尝试应用到本机剧情玩家露西亚。

应用或撤回换脸配置前须先退出游戏。离线调色和换脸操作在事务期间独占本安装目录的运行库，只读校验文件，独占检查需要读写权限。在线调色须核对运行库、活动会话和进程创建时间。会话未就绪、记录失效或运行库被其他程序占用时，先退出游戏再重试。

## 倍率编辑与复原

工作台 UI/Source/ScaleSelector.cs 提供独立的倍率输入框（允许整数或一至三位小数，保存时统一为三位小数）和增减按钮，范围为 0.850 至 1.150，步进 0.001。可直接输入 0.973 等列表外数值。露西亚 0.942 和瓦伦蒂娜 1.000 是模型表参考值。附近与历史采集中的有效模型倍率仅供查看。展开、刷新和选择参考值均不改写输入。配置只在点击「应用倍率」或「恢复原始」后写入。

独立配置 mods/nuannuan-scale.cfg 为单行 ASCII，无 BOM，默认缺失。应用时写入 scale=1.000 形式的三位小数，恢复原始时写入 original，均以 LF 结尾。接收范围为 0.850 至 1.150，不承诺该区间的动作、衣鞋或场景兼容性。应用前核对路径和配置是否变化，拒绝无效内容及明显冲突。仅由本工作台显式保存，不跟随体型草稿、外观存档或实时预览。本版管理器将其作为本机个人配置保留，不在九件安装清单中。

原生模块 Native/runtime/source/lucia_instance_scale.h 只对当前可确认的本地露西亚实例生效。连续检查原始状态后，临时调整实例倍率，保留模型表、骨架层级和原预设。场景或归属变化时停止对旧对象写入。优先在同一角色和场景中显式恢复后再退出。应用和恢复结果看运行日志中 [StudioCore/scale] 的 verified、restored 或 partial。模型表倍率不能独立证明赤足身高。

## 构建与复测

以下步骤仅供开发者复核，使用发行包无需编译。将源码与 Zig 放在可写的短 ASCII 路径下。需要 Windows x64、.NET Framework 4.8 桌面编译器、PowerShell 7、Windows PowerShell 5.1 与 Zig 0.15.2。以下命令在 Source 内以 PowerShell 7 执行。请使用新的构建目录，保留已有的构建产物。测试使用临时资料与合成数据。渲染测试会显示临时工作台。

    $zig = (Get-Command zig.exe).Source
    .\Manager\build.ps1
    .\Manager\Test-Manager.ps1 -OutDir .\build\manager-tests
    .\Build-Studio.ps1 -Zig $zig -Test
    .\UI\build.ps1 -Test -Render
    .\Compare-Studio.ps1
    .\Test-StudioScripts.ps1
    .\Validation\Test-Imports.ps1 -Dll .\build\Studio\mods\NuanNuanRuntime.dll
    .\Validation\Test-ColdLoad.ps1
    .\Validation\Test-Guard.ps1 -Zig $zig

管理器输出在 Manager\NuanNuan.exe，默认校验的是正式发行的九项文件。重建工作台 EXE 的时间戳和模块 GUID 可能变化。自行组合重建产物时，需要按[管理器源码说明](Manager/源码集成说明.md)更新九项清单后再编译管理器。测试入口 Test-Manager.ps1 只验证策略，不执行安装或撤销。完整包的 Source 与 Studio 同级时，可额外核对发行文件。

    .\Compare-Studio.ps1 -ReleaseStudio ..\Studio

Build-Studio.ps1 在生成文件前校验运行库散列与导入导出。加 -Test 会复测脚本回调、采集、试妆、退出、资源与会话保护。它还会执行 UI\tests\LivePeer\Test-LivePeer.ps1，使用新编译的 reader-test.exe 和 live-test.exe 两个合成端点，核对 C# 客户端和原生端的文件与 V2 共享内存通信。可另用以下命令单独复测。测试用进程与条件分支不进入安装载荷。

    .\UI\tests\LivePeer\Test-LivePeer.ps1 -Zig $zig

解压包还可执行下面的独立验收脚本。它核对发行工作台散列，重新编译合成端点，加载发行 EXE 的实际窗体，在临时目录内点击「只抓妆容」「预览抓取整妆」「恢复试妆前妆容」「采集所选外观」「带入换脸」。脚本把连接定向至本次编译的测试进程，不验证运行库会话发现、真实人物或渲染。

    .\Validation\Test-LiveRelease.ps1 -Zig $zig

Test-ColdLoad.ps1 只在隔离的空进程加载散列与角色清单相符的本版 DLL，检查运行模块、唯一标记、无标题时的等待和无实时会话。Test-Imports.ps1 只解析 PE。若已有匹配的游戏文件，可额外执行以下只读静态校验。$title 为本地游戏 EXE 路径。两项检查都不会加载或执行游戏。

    .\Validation\Test-StoryLayout.ps1 -Title $title
    .\Native\live\makeup\Test-MakeupLayout.ps1 -Image $title

## 组件边界

- Native\live\story.cpp 仅在匹配的最外层剧情脚本调用返回后分派。输入回调提供剧情采样和暂停状态，不执行脚本原生调用。原生读写约束、历史记录和资源边界见 [Native/README.md](Native/README.md)。
- UI\Source\NpcViewer.cs 和 NpcLook.cs 读取运行目录下 NuanNuanNpcReader 的 JSON、历史与只抓妆容回执。工作台对照会话、编号、模型和请求标识，过期列表不可操作。LiveMakeup.cs 和 LiveMakeupPanel.cs 使用 V2 映射，保持现有 69 项目录及整套、分项语义。命名互斥量和随机会话用于防并发、误操作和重放，无法鉴别同一 Windows 用户下的恶意程序。

- Manager/Mirror.cs 提供检查、安装、打开、修复和撤销。2026-12-18 更新了管理器、工作台标题、运行库版本资源和文件绑定。版本检查与迁移见 [管理器使用与回退](Manager/维护说明.md)。升级前必须用原管理器处理未完成的事务，逐层撤销旧安装。旧版清单仅供验证 v1.0.1、v1.0.0 和 NN-006 的 retained 资料归属记录。安装与恢复流程拒绝用旧签名接管活动层。
- Manager/Test-Manager.ps1 在内存中测试 NN2 与 NN3 记录、路径绑定、保留资料、错误版本、文件缺失与篡改拒绝。测试使用虚构路径。旧九件摘要和旧 NN2 样本摘要有独立固定断言。验收结论仅适用于策略与解析，不代表实际文件部署和故障恢复。
- Build-Studio.ps1 在 build/Studio 生成九项文件。Compare-Studio.ps1 对发行包逐项核验完整散列。对本地重建的工作台 EXE，仅归一化编译时间戳及模块 GUID 后再比较。自定义构建需要复核角色表、Apply.ps1、Palette.ps1、Manager/Manifest.cs 和比较脚本的散列，避免改写历史回退清单。

## 源码与许可

工作台自研部分采用 [GPL-3.0-only](COPYING)。修改过的 MandyLarpRuntime、ScriptHook VI 衍生代码及引用的布局保留原 GPL-3.0-or-later 声明。原生组件和第三方来源见 [Native/README.md](Native/README.md) 与各文件头。保留 [MinHook 与 HDE](Native/MINHOOK-LICENSE.txt)、[Kerosene](Native/KEROSENE-LICENSE.txt)、[体型控制署名](Native/runtime/source/LUCIA-MUSCLE-NOTICES.md)、[工具链许可](Native/toolchain) 与 [LGPL 2.1](Native/LGPL-2.1.txt)。图标生成源码位于 UI/icon-source。发行内容不含游戏、宿主或个人资料。
