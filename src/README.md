# 罪城暖暖工作台源码

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载发布包](https://github.com/81OvO/ViceCity-NuanNuan/releases)

这里提供 v1.0.0-preview.10 随包分发的工作台、支持体型与发型保持的运行库、三个插件、图标绘制程序和离线测试。安装和识别运行目录的代码见 [仓库 installer](https://github.com/81OvO/ViceCity-NuanNuan/tree/main/installer) 或解压后的 Source/Manager。开发者可在没有游戏、VODKA 或个人存档的电脑上构建并测试。

## 快速验证界面

在 Windows x64 的本目录中打开 PowerShell。需要 .NET Framework 4.8 桌面环境、系统自带的 C# 编译器和 Windows PowerShell 5.1。可以用 PowerShell 7 调用构建脚本。

    .\UI\build.ps1 -Test
    .\Compare-Studio.ps1 -UiOnly

第一条命令生成 UI\人物工作台\VodkaStudio.exe 并测试工作台。测试在 UI\tests 下新建独立目录，使用程序生成的模拟采集数据和内存通信，不读取个人采集库。第二条用于同工具链复核，比较方法见下文。只做界面开发时无需安装 Zig。

## 完整构建

将源码放在简短、可写、只含 ASCII 字符的路径下。此限制来自原生模块构建脚本，已编译的工作台可安装到中文目录。将 [Zig 0.15.2 Windows x64](https://ziglang.org/download/) 解压到英文路径，将 zig.exe 所在目录加入 PATH，或在第一条命令中通过 -Zig 指定 zig.exe 路径。

    .\Build-Studio.ps1 -Test
    .\Test-StudioScripts.ps1
    .\Compare-Studio.ps1

构建产物位于 build\Studio，共 12 个文件。再次构建前请移走上一份 build\Studio。去掉 -Test 可跳过编译阶段的离线测试。Test-StudioScripts.ps1 另在 build 下生成独立测试目录，用不会执行的占位文件检查肤色和面部配置的应用及撤回。

| 路径 | 内容 |
| --- | --- |
| UI/Source | Windows Forms、内置模板、体型预设、妆容目录及图标 |
| UI/icon-source | 用 System.Drawing 绘制图标。执行其 build.ps1 会在原目录中生成图标和预览 |
| UI/tests | 界面、模板和收藏、IPC、预览、同名个人预设的离线测试 |
| Studio | 工作台依赖的五个 PowerShell 脚本及角色哈希清单 |
| Native/runtime | 体型与发型保持、外观、肤色、配置监听和实时试妆接口 |
| Native/reader、Native/makeup、Native/guard | 目标采集、实时试妆及防花妆插件 |
| Native/sdk | 编译相关插件需要的 ScriptHook VI 接口头 |

build\Studio 仅包含工作台组件。运行时还需要适配的 VODKA 宿主、相应游戏构建、ScriptHook VI 0.7.0 Windows Runner 和独立的 Everyone Is Mandy 组件。框架及对应源码的分发说明见[项目首页](https://github.com/81OvO/ViceCity-NuanNuan)和发布包。不要把构建产物直接写进游戏原件目录。离线测试通过不能保证特定游戏场景的实际呈现。

## 与发布版核对

Release-Studio.sha256 列出 preview.9 与 preview.10 压缩包中 Studio 目录的原始 SHA-256，两个版本的该目录字节相同。可指定任一版本解压后的 Studio 目录进行核对，例如在当前目录下将包解压至 release 后执行：

    .\Compare-Studio.ps1 -ReleaseStudio .\release\Studio

脚本先对给出的发行版逐文件做完整哈希校验，再检查新构建。运行库、插件、脚本和角色清单按原字节比较。桌面 C# 编译器每次会产生不同的 PE 时间戳和模块标识。比较新编工作台时，脚本仅在内存中将时间戳、MVID 及其对应的 GUID 字符串清零，再核对 SHA-256。不同版本的编译器或资源换行变化也可能导致差异。此检查用于确定源码与指定发布构建的关系，不代替发布包校验。

SHA256SUMS.txt 是本目录的源码清单，使用 UTF-8 和正斜杠相对路径，清单自身除外。源码有不同的换行约定，检出时请保留 .gitattributes。自行修改运行库后，请先审核、测试新接口，再同步更新 Studio/人物版本/roles.json、肤色和换脸脚本对相应构建的校验及管理器的文件清单。Apply.ps1 和 Palette.ps1 分别校验换脸与肤色撤销记录。仅当记录属于已知兼容版本且当前配置仍匹配时，才能沿用已完成操作的记录。不要批量替换历史哈希，也不要将这项兼容处理用于未完成的事务。构建脚本会拒绝与角色清单不符的运行库。

## 许可

本项目自研部分按 GNU General Public License 第 3 版（GPL-3.0-only）发布，许可全文见 [COPYING](COPYING)。已有独立授权或文件头声明的代码保留原许可，包括标明 GPL-3.0-or-later 的上游部分。第三方署名、SDK 头文件修改记录、MinHook、HDE、Kerosene 和工具链相关许可见 [Native/README.md](Native/README.md) 及其所列文件。项目不授予对游戏本体、游戏资源或第三方商标的权利。软件按原样提供，不附带担保。
