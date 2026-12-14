## 罪城暖暖工作台 · v1.0.0-preview.10

[GitHub 仓库](https://github.com/81OvO/ViceCity-NuanNuan) · [下载发布包](https://github.com/81OvO/ViceCity-NuanNuan/releases)

Windows Runner 框架更新至官方 **ScriptHook VI 0.7.0**。继续使用 6829 项完整原生调用表和 preview.9 的工作台组件。体型保持仍按 Page Up 开关，发型保持仍按 Home 切换模板与原生发型。[ScriptHook VI 0.7.0](https://github.com/modpapi/scripthook-vi/releases/tag/v0.7.0)

已在一套 Windows VODKA Runner 环境中实测新版框架，并在独立目录验证新装、升级、重复安装与撤销。当前支持指定构建的 VODKA 0.7.0 与 Xbox 1.0.2.1，仅供离线剧情模式使用。

### 安装与升级

1. 下载 NuanNuan 开头的 ZIP 和同名 .sha256，核对摘要后完整解压到新文件夹。首次安装请看《使用说明.txt》，常用按键见《功能速查.md》，也可[在线查看 12 张功能截图](https://github.com/81OvO/ViceCity-NuanNuan/blob/main/docs/screenshots/README.md)。
2. 退出游戏。如有未完成的换脸或肤色操作，先用当前版本恢复，勿删除记录。关闭启动器和工作台，再运行新版 NuanNuan.exe，选择原运行目录，点「安装 / 升级」。
3. 从标准 preview.9 升级时，核对加载器 `xinput1_4.dll`、核心 `shvi\ScriptHookVI.dll` 和崩溃报告助手 `shvi\shvi_crash.exe`，确认后备份替换。相同文件会跳过。保留运行目录中的 `.jinghui-backups`。
4. 如果管理器提示旧核心内嵌 HotCofVIe 菜单，可取消并继续使用旧框架，或确认升级到官方核心。升级后可用「撤销 / 卸载」恢复旧核心。管理器遇到未知同名框架或第二套框架会停止。

### 撤销外观与回退版本

- 已完成的旧版 Studio 换脸和肤色记录，在版本兼容、记录有效且当前配置仍与记录一致时可继续撤销。
- preview.9 和 preview.10 使用相同的工作台撤销记录格式。回退到 preview.8 或更早版本前，请先在当前工作台处理需要撤销的换脸或调色。
- 要回退工作台版本，请关闭游戏、启动器和工作台，在管理器点一次「撤销 / 卸载」，撤销最近一轮安装或升级。
