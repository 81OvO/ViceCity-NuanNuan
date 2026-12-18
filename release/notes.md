## 罪城暖暖工作台 v1.0.2 · 独立正式版

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载 v1.0.2](https://github.com/81OvO/ViceCity-NuanNuan/releases/tag/v1.0.2) · [使用说明](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.2/使用说明.md) · [换版指南](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.2/换版指南.md) · [功能速查](https://github.com/81OvO/ViceCity-NuanNuan/blob/v1.0.2/功能速查.md)

**下载 [NuanNuan-v1.0.2.zip](https://github.com/81OvO/ViceCity-NuanNuan/releases/download/v1.0.2/NuanNuan-v1.0.2.zip) 和 [SHA-256 校验文件](https://github.com/81OvO/ViceCity-NuanNuan/releases/download/v1.0.2/NuanNuan-v1.0.2.zip.sha256)**，核对摘要后完整解压，运行根目录的 `NuanNuan.exe`。ZIP 内含工作台、管理器、对应源码和许可。GitHub 自动生成的 Source code 压缩包仅供查看源码。

- **试妆与恢复**　修复多层卸妆时可能遗漏部位、读回延迟导致重复写入，以及妆层相同但显示来源切换时确认不准确的问题。收到应用回执后仍需在画面中确认。
- **原生套妆**　等待角色持续可操控约 1.1 秒后再提交。等待期间可以取消，离开妆容页会取消尚未发送的套妆。角色或会话变化后需重新确认。
- **失败后重试**　区分明确拒绝、未接收且已撤回、已接收但结果不明。符合条件时可手动重试。若有恢复点且结果未确认，请优先恢复。
- **保护草稿**　体型「全部还原」默认取消。确认后先还原草稿并关闭实时预览，点击「应用并保存」才写入配置。误粘贴模型 ID 时保留换脸草稿，调色请求进行中暂时锁定选项。

**升级**　从 v1.0.1 升级前请保留原包，先备份资料，使用原管理器在原路径逐层撤销。不要直接覆盖。

仅限 Windows x64 离线剧情。需自备可从 mods 加载原生 DLL 的兼容宿主及 Xbox 1.0.2.1（1794606036）游戏。

本次验证覆盖离线编译、模拟请求、脚本和管理器策略。未实测本版在游戏内的画面、外部插件共存或实际安装与回退。
