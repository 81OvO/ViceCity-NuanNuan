## 罪城暖暖工作台 v1.0.1 · 独立正式版

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载 v1.0.1](https://github.com/81OvO/ViceCity-NuanNuan/releases/tag/v1.0.1) · [使用说明](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.1/使用说明.md) · [换版指南](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.1/换版指南.md) · [功能速查](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.1/功能速查.md)

**下载 [NuanNuan-v1.0.1.zip](https://github.com/81OvO/ViceCity-NuanNuan/releases/download/v1.0.1/NuanNuan-v1.0.1.zip) 和 [SHA-256 校验文件](https://github.com/81OvO/ViceCity-NuanNuan/releases/download/v1.0.1/NuanNuan-v1.0.1.zip.sha256)**，核对摘要后完整解压，运行根目录的 `NuanNuan.exe`。ZIP 内含工作台、管理器、对应源码和许可。GitHub 自动生成的 Source code 压缩包仅供查看源码。

- **脸模粘贴**　带部件目录提示的完整采集报告现在可以直接粘贴。仍会检查记录状态、字段和部件，拒绝拼接内容与孤立提示。
- **试妆**　抓取的妆容可逐条切换，分开预览勾选部位和整妆。原生套妆支持按名称或编号搜索。试妆与恢复共用确认流程，等待结果时会阻止重复提交。
- **管理器**　新增可选 VISE 与 Modmee 的文件配套校验。支持 VISE 0.5.2 配 Modmee 0.35.2，以及 VISE 0.6.2 配 Modmee 0.36.4。无需安装这些组件，发布包不含其程序。核验通过仅说明文件匹配。

**从 v1.0.0 升级**　先备份并用原包逐层撤销。旧管理器拒绝已有的 xinput1_4.dll 时，请先按第三方原维护方式安全移出冲突组件，再撤销旧版。不要直接覆盖或删除安装记录。

- 完整工作台仅限 Windows x64 离线剧情。需要 .NET Framework 4.8、Windows PowerShell 5.1、可从 `mods` 加载原生 DLL 的兼容宿主和 Xbox 1.0.2.1（1794606036）游戏。游戏与宿主需自备。
- 首装请手选宿主根目录和游戏目录或 `game_scarlett_master.exe`，检查九项组件后安装。旧版请先备份个人资料，用原管理器逐层撤销，并按换版指南核对旧框架、安装记录和资料归属。不要直接覆盖原安装。

安装就绪只表示组件和记录通过校验。游戏内加载、实际画面、场景切换、性能和存档影响仍待实机验证。
