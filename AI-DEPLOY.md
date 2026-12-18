# 部署指南 · 独立版 v1.0.2

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载 v1.0.2](https://github.com/81OvO/ViceCity-NuanNuan/releases/tag/v1.0.2) · [使用说明](使用说明.md) · [换版与回退](换版指南.md)

## 确认范围和目录

仅限 Windows x64 离线剧情，需 .NET Framework 4.8 与 Windows PowerShell 5.1。使用普通账户的可写位置。

1. 确认用户授权的运行目录和游戏位置。宿主 EXE（如 `vodka.exe`）只用于判断所在文件夹。宿主必须能从 `mods` 加载原生 DLL。不要把游戏原件、宿主的 `mods` 或任意空目录当作运行目录。
2. 游戏参数为含 `game_scarlett_master.exe` 的目录或该 EXE。仅支持 Xbox 1.0.2.1（1794606036），具体摘要见使用说明。管理器不自动搜索目录，也不核验宿主构建。两个参数均用带盘符的本地绝对路径，勿用联接或共享路径。
3. 核对是否存在旧工作台、旧框架及其记录。若存在，先按换版指南保留资料、核验归属和撤销，切勿自动删改其他组件。无需下载额外的 ScriptHook VI、ViceHook、ASI 或 Everyone Is Mandy。不要启动游戏、强制结束进程、改动游戏原件或代替用户应用外观。

勿替用户发送试妆、切换角色或撤销尚未确认的操作。等待用户处理排队、回执与恢复后，再退出程序。升级前按[换版指南](换版指南.md)备份并用原管理器逐层撤销。v1.0.0 被 xinput1_4.dll 拦截时停止自动操作，先确认第三方组件归属和可恢复性，按其原维护方式完整移出冲突组件。勿代删 DLL、清空安装记录或跨包撤销。v1.0.2 只核验[指定的可选组合](Source/Manager/VISE.md)，不自动安装或更新外部组件。

## 校验并检查

从上述发布页取得同版 ZIP 与 `.zip.sha256`。在下载目录使用 PowerShell 执行以下示例。输入一个**尚不存在**的工具目录，放在运行目录和游戏源之外。已有同版、已核实的完整包可直接复用。

```powershell
$ErrorActionPreference = 'Stop'
$zip = 'NuanNuan-v1.0.2.zip'
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
$expected = ((Get-Content -Raw -LiteralPath "$zip.sha256").Trim() -split '\s+')[0]
if ($expected -notmatch '^[A-Fa-f0-9]{64}$' -or $hash -ne $expected) { throw 'ZIP 摘要不匹配' }
$kit = Read-Host '新工具目录的完整路径'
if (Test-Path -LiteralPath $kit) { throw '请勿覆盖原目录' }
Expand-Archive -LiteralPath $zip -DestinationPath $kit
$tool = Join-Path $kit 'NuanNuan.exe'
```

在同一会话中执行只读检查。图形管理器通过管道输出 UTF-8 诊断信息。输出包含路径，请勿公开原始记录。

```powershell
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$runtime = Read-Host '运行目录的完整路径'
$game = Read-Host '游戏目录或游戏主程序的完整路径'
$report = & $tool /check $runtime $game | Out-String
$code = $LASTEXITCODE
$report
if ($code -ne 0) { throw '检查失败，请先核对提示' }
```

| 输出 | 操作 |
| --- | --- |
| `[MISSING]`、`[UNKNOWN]`、退出码 2、文件或记录冲突 | 停止，核对路径、原包及版本，勿强行覆盖。 |
| `[BUSY]` | 即使退出码为 0，也不得安装、修复或撤销。已有九项均就绪时仍可打开工作台。 |
| 上次操作中断 | 保留记录，按换版指南恢复并重新检查。 |
| 工作台已就绪 | 无需再次安装。 |
| 仅待安装或修复 | 首装核对九项，修复核对同版缺件。先备份并确认占用已解除。 |

## 执行和验收

仅在用户授权且核对完上述清单、保存个人资料、关闭工作台、游戏及启动器后执行。以下示例只接受明确的待安装报告，检查通过本身不等于可以写入。

```powershell
if ($code -ne 0 -or $report -match '\[BUSY\]' -or
    $report -notmatch '待安装或修复 [1-9] 项') { throw '请复核检查结果' }
& $tool /install $runtime $game | Out-String
if ($LASTEXITCODE -ne 0) { throw '安装失败，请保留原始现场' }
$after = & $tool /check $runtime $game | Out-String
$after
if ($LASTEXITCODE -ne 0 -or $after -match '\[BUSY\]' -or
    $after -notmatch '工作台已就绪') { throw '安装后需复查' }
```

需要打开工作台时使用 `& $tool /open $runtime $game | Out-String`。需要撤销时先备份最新资料，再使用原包和原路径执行 `& $tool /undo $runtime $game | Out-String`。一次只撤销一层，遇到中断可能只完成恢复，每次均应复查。报告包版本、检查结果、写入项和可回退位置，区分组件就绪、窗口打开、游戏内生效这三个结果。

<a id="larp"></a>
## LARP 分支适配

所有基于 LARP 的分支理论上都可以适配。按分支分别确认原生模组搜索目录、加载约定、游戏映像和离线剧情会话。保留游戏摘要、运行库、角色和资料归属校验，不要靠改名或放宽校验实现兼容。先核对[源码说明](Source/README.md)和[原生模块说明](Source/Native/README.md)，再分别验证安装、修复、撤销以及实际加载和画面。未验证的分支请明确标注。
