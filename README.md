# 罪城暖暖工作台

[查看五个功能区的 12 张高清截图](docs/screenshots/README.md)

![粉紫色海岸主题和五个工作台页面](preview.png)

为 Windows 版 VODKA 运行环境准备的非官方人物外观工具，仅供离线剧情模式使用。支持换脸、体型、肤色、实时试妆、收藏、抓妆和防花妆。按住 Z 后再按鼠标右键采集目标。

**[功能速查与游戏快捷键](功能速查.md)**　·　**[给 AI 助手的部署指南](AI-DEPLOY.md)**

## 安装

1. 先准备独立的 [VODKA 运行目录](https://git.gtahub.st/skuza/vodka) 和自己合法持有的游戏。首版适配 VODKA 0.7.0 指定构建及 Xbox 1.0.2.1。
2. 从 [Releases](https://github.com/81OvO/ViceCity-NuanNuan/releases) 获取通过校验的预览包及 SHA-256，完整解压到可写目录。请下载以 NuanNuan 开头的 ZIP。详细步骤和支持的文件摘要见[使用说明](使用说明.txt)。
3. 运行 NuanNuan.exe，拖入 vodka.exe、vodka-launcher.exe、game_scarlett_master.exe 或其目录。分开存放时，可同时拖入宿主和游戏 EXE，顺序不限。若与启动器配置不一致，管理器会保留选择并提示核对。游戏原件只读。
4. 包中提供 ScriptHook VI 框架、工作台、原生模块、完整自研源码和许可。另需 [MandyWave 的 Everyone Is Mandy 0.1.0](https://viper-mods.com/mods/everyone-is-mandy) 原始插件。已有兼容插件会自动识别。从 preview.2 开始，缺少插件时点「官网下载」，管理器将从 VIper 官网获取原版 DLL 并校验。离线时点「选 DLL」导入。
5. 退出游戏、启动器和工作台，点「安装 / 升级」后打开工作台。首次使用先选内置模板并应用。请保留便携管理工具，便于升级或逐次撤销。

不包含游戏文件、宿主、个人配置或存档。安装成功仅表示文件和构建校验通过。游戏内效果仍需在对应环境验证。

## 发型保持

从 preview.4 开始，使用带发型的模板时，换装和剧情切换会优先保留模板发型。按 **Home** 切回原生发型。理发店仍可预览剪发和染色。已有单独发型补丁的用户无需重复安装该补丁。

## 作者预设

在「体型调整」的「外观存档」中选「作者预设 · 暖白短发」，点「载入草稿」再「应用并保存」。配合「短发造型师」脸模和「暖白」肤色即可复现整套搭配。三项可单独使用，升级不会替你切换。

## 其他 LARP 分支

**所有基于 LARP 的分支理论上都可以适配。** 当前发布包只对使用说明列出的 VODKA 0.7.0 和 Xbox 1.0.2.1 构建做过离线验证。其他分支请把[分支适配指南](AI-DEPLOY.md#larp)交给自己的 AI，在独立副本里完成适配和验证。请勿直接改名套用或关闭版本校验。

## 开源与维护

本项目作者拥有版权的部分按 [GNU GPL v3.0](LICENSE)（GPL-3.0-only）开源，包括[工作台界面与图标生成代码](src/UI)、[脚本和内置模板](src/Studio)、[原生模块](src/Native)中的自研代码、[管理器](installer)、测试和发布工具。文件已有更宽授权的，保留原授权，包括 GPL-3.0-or-later。第三方组件、数据、商标和游戏内容的权利归各自权利人。第三方许可见[源码说明](src/README.md)和包内 Source 目录。

[从源码构建](src/README.md) · [维护和自动发布](MAINTAINING.md) · [反馈问题](https://github.com/81OvO/ViceCity-NuanNuan/issues)

本地先验证，再同步到仓库。GitHub Actions 通过 Windows 构建、功能测试和整包校验后才发布新预览版。preview.6 更新了安装管理器。已安装 preview.4 或 preview.5 的用户可直接使用新管理器，无需重装工作台。请保留旧管理器以便回退。
