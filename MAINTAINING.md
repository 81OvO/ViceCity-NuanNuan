# 本地优先的预览发布流程

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载发布包](https://github.com/81OvO/ViceCity-NuanNuan/releases)

本文适用于 v1.0.0-preview.10。发布端使用 Windows x64、PowerShell 7、桌面 .NET Framework 4.8 和 Zig 0.15.2。普通用户不需要这些构建工具。GitHub Actions 只处理仓库提交，作者电脑上的定期检查由本地 Codex 执行。其他用户的电脑不会自动同步。

## 1. 检测本机变化

在最近已核验版本的干净副本执行下列命令。$root 是本机运行目录，包含人物工作台和人物版本。

~~~powershell
./tools/Compare-Local.ps1 -Root $root | Where-Object Status -ne Match
~~~

脚本只读固定的 12 个程序、脚本与角色清单文件。没有输出表示一致。缺失、正在写入、目录联接、切换到其他角色、来源不明的二进制都不能直接发布。不要将整个安装目录复制到仓库。私人预设、采集、配置、日志、游戏、第三方独立插件和凭据均不属于自动同步范围。

## 2. 先在本机验证

1. 核对上游 main 和最近成功发布的标签，逐项合并对应源码。先在独立目录构建、测试并确认本地正式版本，保留用户数据和回退副本。只有源码改动时由维护者主动发起构建。
2. 审核运行库和原生组件的接口与来源，必要时同步两个 DLL、roles.json、Palette.ps1。按[源码说明](src/README.md)更新 src/Release-Studio.sha256、界面规范化摘要、installer/Manifest.cs 和 src/SHA256SUMS.txt。保留源码原始编码和换行。不要从未知二进制直接生成信任清单。
3. 从标准 preview.9 升级时，核对三个 Runner 二进制，确认工作台文件和原生调用表保持一致。覆盖新装、已升级、旧版备份与撤销、未知框架、第二套框架和 HotCofVIe 定制核心确认。直接从 preview.8 升级时，另核对两份运行库、roles.json、Apply.ps1 和 Palette.ps1。修改工作台时还需覆盖配置匹配、配置已变及未完成事务的撤销。
4. 只在干净副本中运行测试。无框架变更时使用上一份已校验 ZIP 中的框架和对应源码。更换框架时，先验证上游发布物、对应源码与许可，更新 installer/Manifest.cs、tools/ScriptHookVI.sha256，使用已验收的候选 ZIP 作为框架输入。打包只提取固定清单并逐项核对。

~~~powershell
./src/Build-Studio.ps1 -Zig $zig -Test
./src/Test-StudioScripts.ps1
./installer/InstallTests.ps1
./installer/build.ps1
./tools/Test-Manager.ps1
./src/Compare-Studio.ps1 -ReleaseStudio $root
~~~

## 3. 打包与发布

先递增 release/version.txt 的预览版本，更新各份说明的适用版本和发布链接，保留功能首次引入的版本号。确认 ZIP 根目录包含使用说明.txt 和功能速查.md，且解压后可以直接打开速查中的在线截图链接。$frameworkZip 指向已核验的框架及源码输入 ZIP。

~~~powershell
./tools/New-Preview.ps1 -Root $root -BaseBundle $frameworkZip -BuiltStudio ./src/build/Studio
./verify.ps1
~~~

打包脚本会自动更新 AI-DEPLOY.md 的 ZIP 摘要，校验脚本会检查指南中固定的版本、链接与摘要。校验包内源码、敏感信息和许可，在全新目录实测安装、升级、撤销和工作台入口。不要提交 build、临时目录、测试输出或个人路径。保留旧版本。独立验收通过后，仅提交审核过的路径。上游发生变化时重新合并和验证，禁止强推。

推送到 main 后，Windows 验证任务检查清单、构建界面和管理器、使用包内管理器测试多选路径顺序和冲突，测试安装事务、肤色与换脸撤销。全部通过后发布任务才创建新的预发布标签和附件。拉取请求只验证。已经存在的标签不会重写。核对 Actions 结果、标签指向、重新下载的 ZIP 和摘要后，才更新本机成功基线。失败时保留上一版并检查原因。
