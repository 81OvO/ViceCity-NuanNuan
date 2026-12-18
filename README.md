# 罪城暖暖工作台 · 独立版 v1.0.2

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载 v1.0.2](https://github.com/81OvO/ViceCity-NuanNuan/releases/tag/v1.0.2) · [ZIP 直链](https://github.com/81OvO/ViceCity-NuanNuan/releases/download/v1.0.2/NuanNuan-v1.0.2.zip) · [SHA-256](https://github.com/81OvO/ViceCity-NuanNuan/releases/download/v1.0.2/NuanNuan-v1.0.2.zip.sha256)

Windows x64 离线剧情人物外观工具。可以采集附近人物、分享脸模、试妆与收藏、调整发型、体型、整体倍率和肤色。

**本次更新**　原生套妆会等角色稳定后再发送，等待时可取消。试妆失败后，按提示选择手动重试或先恢复。体型「全部还原」先改草稿，确认保存才写入。详见[更新记录](CHANGELOG.md)。

本次验证覆盖离线编译、模拟请求、脚本和管理器策略。未实测本版在游戏内的画面、外部插件共存或实际安装与回退。

**第一次使用**请下载 `NuanNuan-v1.0.2.zip` 和 `NuanNuan-v1.0.2.zip.sha256` 校验文件。GitHub 自动生成的 Source code 压缩包用于阅读源码。**已经装过旧版**请先读[换版指南](换版指南.md)，保留原包、安装记录和个人资料，切勿直接叠装。

## 运行要求

准备可从 `mods` 加载原生 DLL 的兼容 Windows 宿主（如具备该能力的 VODKA 环境）和自己合法持有的 Xbox 1.0.2.1（1794606036）游戏。

独立版将工作台功能集成到一份运行库，无需另装 ScriptHook VI、ViceHook、ASI 插件或 Everyone Is Mandy。仍需 Windows 系统库、.NET Framework 4.8 和 Windows PowerShell 5.1。包内不含游戏、宿主、存档或私人素材。游戏 EXE 仅用于定位和校验，不能单独充当 Windows 宿主。

## 三步安装

1. 按[使用说明](使用说明.md)核对 ZIP 摘要，完整解压到游戏和宿主目录以外的可写文件夹。关闭工作台、游戏和启动器，运行解压根目录的 `NuanNuan.exe`。
2. 「运行目录」选宿主根目录，例如 `vodka.exe` 所在文件夹。「游戏目录」选含 `game_scarlett_master.exe` 的文件夹，也可直接拖入该游戏主程序。拖入文件夹只填运行目录。
3. 点「重新检查」，首次安装应列出九项。核对后点「安装 / 修复」，再次检查显示「已就绪」再点「打开工作台」。保留完整包供日后修复和撤销。管理器不会启动游戏。

窗口标题分别为「罪城暖暖工作台 · 独立版 v1.0.2 管理器」和「罪城暖暖工作台 · 独立版 v1.0.2」。管理器不自动寻找目录或认证宿主版本。「已就绪」只说明文件和安装记录通过检查。原生加载、剧情识别、实际画面、性能和存档影响仍需在相应环境中验证。

## 使用与维护

[功能速查与按键](功能速查.md) · [旧预览版截图（仅供参考）](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.2/docs/screenshots/README.md) · [使用说明](使用说明.md) · [迁移与回退](换版指南.md) · [自动化部署](AI-DEPLOY.md) · [更新记录](CHANGELOG.md)

**所有基于 LARP 的分支理论上都可以适配。** 其他分支仍须分别验证加载方式与运行时行为，见[分支适配指南](AI-DEPLOY.md#larp)。请保留版本和角色校验。反馈问题时，请附发布标签、宿主版本、操作步骤和脱敏后的提示。请勿上传游戏文件、存档、采集记录或完整日志。

## 源码与许可

仓库和发行 ZIP 的 [Source](Source/README.md) 均提供配套源码和构建说明。工作台自研部分采用 [GPL-3.0-only](LICENSE)。MandyLarpRuntime 和 ScriptHook VI 衍生代码保留各自 GPL-3.0-or-later 声明。第三方代码及资料分别遵循原许可，详见[原生模块与来源](Source/Native/README.md)、[MinHook 与 HDE](Source/Native/MINHOOK-LICENSE.txt)、[Kerosene](Source/Native/KEROSENE-LICENSE.txt)、[体型控制署名](Source/Native/runtime/source/LUCIA-MUSCLE-NOTICES.md)和 [工具链许可](Source/Native/toolchain)。
