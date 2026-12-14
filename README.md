# 罪城暖暖工作台

![粉紫色海岸主题和五个工作台页面](preview.png)

为 Windows 版 VODKA 运行环境准备的非官方人物外观工具，仅供离线剧情模式使用。支持换脸、体型、肤色、实时试妆、收藏、抓妆和防花妆。按住 Z 后再按鼠标右键采集目标。

**[功能速查与游戏快捷键](功能速查.md)**

## 安装

1. 先准备独立的 [VODKA 运行目录](https://git.gtahub.st/skuza/vodka) 和自己合法持有的游戏。首版适配 VODKA 0.7.0 指定构建及 Xbox 1.0.2.1。
2. 从 [Releases](https://github.com/81OvO/ViceCity-NuanNuan/releases) 获取通过校验的预览包及 SHA-256，完整解压到可写目录。请下载以 NuanNuan 开头的 ZIP。详细步骤和支持的文件摘要见[使用说明](使用说明.txt)。
3. 运行 NuanNuan.exe，拖入 vodka.exe、vodka-launcher.exe、game_scarlett_master.exe 或其目录。分开存放时可分别选择。游戏原件只读。
4. 包中提供 ScriptHook VI 框架、工作台、原生模块、对应的原生源码和许可。另需 [MandyWave 的 Everyone Is Mandy 0.1.0](https://viper-mods.com/mods/everyone-is-mandy) 原始插件。已有兼容插件会自动识别。从 preview.2 开始，缺少插件时点「官网下载」，管理器将从 VIper 官网获取原版 DLL 并校验。离线时点「选 DLL」导入。
5. 退出游戏、启动器和工作台，点「安装 / 升级」后打开工作台。首次使用先选内置模板并应用。请保留便携管理工具，便于升级或逐次撤销。

不包含游戏文件、宿主、个人配置或存档。安装成功仅表示文件和构建校验通过。游戏内效果仍需在对应环境验证。

## 维护与反馈

[管理器源码和安装测试](installer)位于 installer 目录，主界面以编译版交付。要更新版本，请参阅[维护步骤](MAINTAINING.md)。发布流水线会核对压缩包和内部文件校验表，校验通过才会发布预览版。源码与第三方组件的许可分别见包内说明。

反馈请注明版本、识别到的 EXE 名称和错误提示。请勿上传游戏、存档、个人目录、收藏或未脱敏的日志。



