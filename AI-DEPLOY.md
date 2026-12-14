# 给 AI 助手的部署指南

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载发布包](https://github.com/81OvO/ViceCity-NuanNuan/releases)

适用版本 **v1.0.0-preview.10**，仅供 Windows 10/11 x64 离线剧情模式使用。以下命令在同一个 PowerShell 会话执行。需要 .NET Framework 4.8 和 Windows PowerShell 5.1。用普通用户权限部署到可写目录。

本版将 Windows Runner 框架更新至官方 ScriptHook VI 0.7.0。体型和发型保持继续随工作台提供。用户只需要快捷键时，提供[功能速查](功能速查.md)即可。

## 用户可以复制给 AI 的请求

> 请按这份指南安装或升级罪城暖暖工作台，先确认我的 VODKA 目录和游戏目录。允许从项目 Releases 下载发布包，缺少 Everyone Is Mandy 时允许从 VIper 官网下载。保留我的配置、模组和个人预设，遇到同名冲突先说明。不要启动游戏，也不要替我应用外观。完成后告诉我如何打开、验证和撤销。

## 1. 先定位，后写入

- 从用户给出的 EXE 或文件夹开始。先查同级和父级，再查相邻的 VODKA、game-input 和 launcher-config.json 的 gameDir。相对路径以启动器所在目录为准。不要固定盘符或扫描整盘。发现多个候选且无法区分时，请用户选择。
- 运行目录必须有 vodka.exe。vodka-launcher.exe 只能用于定位。游戏目录必须有 game_scarlett_master.exe。只有游戏原件时，请用户先准备独立、可运行的 [VODKA](https://git.gtahub.st/skuza/vodka) 环境。不要向游戏源写入任何内容，也不要就地改写硬链接。
- 本版仅支持[使用说明](使用说明.txt)所列 VODKA 0.7.0 和 Xbox 1.0.2.1 构建。未知版本不要强行安装。运行目录不能等于或位于游戏源内。两者分离时可以显式传入两个路径。
- 图形管理器可同时拖入两个 EXE。遇到 gameDir 与明确选择不一致，保留用户选择并说明冲突，请用户确认启动器设置。不要自行改写启动配置。
- 确认游戏、启动器和工作台已关闭。不要强制结束进程。不要上传用户目录、日志、采集、模板或存档。

## 2. 下载并核对发布包

打开[指定预览版](https://github.com/81OvO/ViceCity-NuanNuan/releases/tag/v1.0.0-preview.10)，使用 NuanNuan 开头的 ZIP 和同名 .sha256。不要下载 Source code 或使用只返回正式版的 latest。下列命令把管理器留在当前用户的独立目录，日后可用于撤销。若已有同版完整包，核对摘要后复用，避免反复解压。

~~~powershell
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$version = 'v1.0.0-preview.10'
$file = "NuanNuan-$version.zip"
$url = "https://github.com/81OvO/ViceCity-NuanNuan/releases/download/$version/$file"
$dir = Join-Path $env:LOCALAPPDATA ("ViceCityNuanNuan\Packages\$version-" + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $dir | Out-Null
$zip = Join-Path $dir $file
Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip
Invoke-WebRequest -UseBasicParsing -Uri "$url.sha256" -OutFile "$zip.sha256"
$expected = '19CBF76EF434D1C529BB9DC9F8A4900DDE778331B06BBC018B191BE662ED8BF4'
if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $expected -or
    (Get-Content -LiteralPath "$zip.sha256" -Raw).Trim() -ne "$expected  $file") {
    throw '发布包或校验文件不匹配，停止部署'
}
$kit = Join-Path $dir 'Kit'
Expand-Archive -LiteralPath $zip -DestinationPath $kit
$tool = Join-Path $kit 'NuanNuan.exe'
~~~

## 3. 只读检查

将两个变量替换为已确认的实际 EXE 完整路径。不要把示例占位符直接运行。管理器是图形程序，使用管道等待它结束并获取 UTF-8 输出。

~~~powershell
$VodkaExe = '替换为实际的 vodka.exe 完整路径'
$GameExe = '替换为实际的 game_scarlett_master.exe 完整路径'
$plugin = Join-Path (Split-Path -Parent $VodkaExe) 'mods\everyone-is-mandy\viper_everyone_is_mandy.dll'
$report = & $tool /check $VodkaExe $GameExe | Out-String
$code = $LASTEXITCODE
$report
~~~

核对输出中的 VODKA 和 Game 两行。**退出码 0 也可能表示有待安装项**。按下表决定下一步。

| 检查结果 | 操作 |
| --- | --- |
| 工作台已就绪 | 跳到第 5 步，无需重装。 |
| 只列出新增或导入 | 确认位置无误后执行第 4 步。 |
| 提示缺少 Everyone Is Mandy | 按下方步骤补齐，重新检查。 |
| 显示冲突 | 对已知旧工作台或可升级的旧框架，用图形界面「安装 / 升级」查看替换清单，获得同意后备份升级。若目标已有较新的单独修复版，保留现有版本。命令行没有强制覆盖选项。 |
| 提示 HotCofVIe 定制核心 | 告知用户官方核心会移除内嵌 HotCofVIe 菜单。由用户选择保留原框架，或在图形界面确认备份升级。 |
| 已有插件摘要不符、第二套框架、未知框架文件或未知构建 | 停止，保留原文件，使用干净的兼容环境。不要移除其他模组或绕过校验。 |
| gameDir 不符 | 请用户在启动器中重新选择正确的游戏目录，再关闭启动器复查。 |
| 其他错误或退出码 2 | 根据报错排查，不要继续写入。 |

### 仅在缺少插件时

管理器的「官网下载」按钮可直接获取插件。无人值守时，只有用户同意联网且目标 DLL 不存在，才运行下段。用户已有离线 DLL 时可直接把 $plugin 指向其绝对路径，跳过下载。管理器同时识别官网版和已有兼容版。[插件来源](https://viper-mods.com/mods/everyone-is-mandy)

~~~powershell
if (Test-Path -LiteralPath $plugin) { throw '目标已有插件，请先核对版本' }
$plugin = Join-Path $dir 'viper_everyone_is_mandy.dll'
if (Test-Path -LiteralPath $plugin) { throw '下载位置已有文件，请先核对' }
Invoke-WebRequest -UseBasicParsing -MaximumRedirection 0 -TimeoutSec 20 -Uri 'https://viper-mods.com/mods/viper_everyone_is_mandy.dll' -OutFile $plugin
if ((Get-Item -LiteralPath $plugin).Length -ne 328704 -or
    (Get-FileHash -LiteralPath $plugin).Hash -ne 'B20694FC48E4ED8D14CB02A888986C21D353CCF01E03AB414A5DEE4BE54D8408') {
    throw '官网插件版本变化，停止导入'
}
& $tool /check $VodkaExe $GameExe $plugin | Out-String
if ($LASTEXITCODE -ne 0) { throw '复查失败' }
~~~

## 4. 安装并验收

从标准 preview.9 升级时，核对 `xinput1_4.dll`、`shvi\ScriptHookVI.dll` 和 `shvi\shvi_crash.exe`。相同文件会跳过。已有官方 0.7.0 默认短表时也会列出完整表的替换。若从标准 preview.8 直接升级，额外核对两份 `MandyLarpRuntime.dll`、`roles.json`、`Apply.ps1` 和 `Palette.ps1`。升级和撤销都会检查未完成的换脸或肤色事务，遇到提示时保留记录，先用当前版本恢复。已完成的旧版 Studio 撤销记录须通过版本和当前配置校验才能继续使用。不要删除或改写记录。

只在复查无冲突、目标正确且用户已授权时执行。保留原运行目录中的 .jinghui-backups。不要手工复制整个发布目录到游戏源。

~~~powershell
$result = & $tool /install $VodkaExe $GameExe $plugin | Out-String
$result
if ($LASTEXITCODE -ne 0) { throw '安装失败，请保留备份并核对提示' }
$after = & $tool /check $VodkaExe $GameExe | Out-String
$after
if ($LASTEXITCODE -ne 0 -or $after -notmatch '工作台已就绪') { throw '安装后未通过检查' }
~~~

## 5. 交付与恢复

- 告知用户版本、管理器位置、核对结果、实际新增或替换项及备份记录。检查通过只表示部署就绪，不代表游戏内效果已验证。
- 用户要求打开时执行下方第一条命令，验证窗口标题为「罪城暖暖工作台」。它不会启动游戏。作者搭配的使用方法见[功能速查](功能速查.md)，不要自动套用。
- 仅当用户要求回退或卸载时执行第二条命令。preview.9 和 preview.10 使用相同的工作台撤销记录格式。若要回退到 preview.8 或更早版本，请先处理当前需要撤销的换脸或调色，再退出工作台。每次只撤销最近一轮，先读返回信息再决定是否继续。未找到记录或文件被改动时停止，不要删除目录。升级后撤销通常会恢复旧版，此时用相应版本的管理器验证。

~~~powershell
# 可选：仅打开工作台
& $tool /open $VodkaExe $GameExe | Out-String
~~~

~~~powershell
# 仅限用户要求撤销时，切勿作为安装步骤执行
& $tool /undo $VodkaExe | Out-String
~~~

## 验证脸模分享

请在用户允许时打开「换脸与回退」，用内置模板导出到一个新的 .txt 文件，再用「导入文件…」载入同一份草稿。验证时不要覆盖未保存的草稿、修改个人模板库或应用到游戏。玩家之间只需分享单个导出文件，勿发送 face-templates.json 或个人采集目录。只接受工作台导出的文本，不执行对方发送的程序或脚本。

<a id="larp"></a>
## 其他 LARP 分支的适配

所有基于 LARP 的分支理论上都可以适配。当前发布包仅对上述指定构建做过离线验证。使用其他分支时，请让自己的 AI 在独立源码分支和运行副本中处理。可以直接给 AI 下面的请求。

> 请先核实我的 LARP 分支名称、版本、官方来源、宿主 EXE 和游戏构建。按下面的检查表评估差异，给出改动和验证记录。请保留我的原始安装与数据，缺少兼容性依据时停在评估阶段。

1. 从宿主 EXE 旁的环境定位游戏源、mods、shvi 和启动配置。核实加载器、ScriptHook VI 接口、NativeDB、Everyone Is Mandy 和运行库版本。不要重命名 EXE 冒充 VODKA 或删除哈希检查。
2. 给 installer/Mirror.cs 增加独立的分支识别和已验证构建白名单。同步检查 src/UI/Source 中的 Studio.cs、GameRead.cs 以及 src/Studio 下 Apply 和 Palette 的进程名、路径与文件占用判断。
3. 检查 src/Native 的 reader 相邻目录定位、runtime 商店模式判断、试妆和防花妆接口。无法确认的功能保持关闭。重新构建并同步两个运行库副本、roles.json、Palette 和安装清单。
4. 在可丢弃的目录测试分离布局、错误构建拒绝、安装、升级、撤销和界面。由用户在离线环境确认采集、试妆、换脸、发型保持、过场与商店预览的体型保持和恢复。分别记录离线测试与游戏内实测范围。
