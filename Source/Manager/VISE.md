# 可选的 VISE 文件检查

没有安装 VISE 时可以继续使用暖暖。以下 Windows x64 组合仅通过文件核验，不代表游戏内运行、快捷键、肤色调整或捏脸效果已通过验证。

| VISE Runner | 对应的可选 Modmee 原版 | 资料 |
| --- | --- | --- |
| 0.5.2 | 0.35.2 | [VISE](https://github.com/letilav0/VISE/releases/tag/v0.5.2) · [Modmee](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.35.2) |
| 0.6.2 | 0.36.4 | [VISE](https://github.com/letilav0/VISE/releases/tag/v0.6.2) · [Modmee](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.36.4) |

管理器离线核对 xinput1_4.dll、vise_core.dll、vise-bundle.json 及 profiles 里的两份 1.0.2.1 档案。可选 ViceHook 和相关插件也要与该版文件匹配。上表的 Modmee 只识别带同版 vise-menu.asi、modmee.asi、modmee_core.dll 及 character.bin 的完整组合。菜单与完整三件属于本次管理器核验范围，并不表示编辑器的每个功能都依赖它们。自编插件、其他版本和缺少凭证的组件会被拒绝。配置和个人设置不能作为程序的身份证明。核对失败时请保留原有文件和提示，向相应组件的维护者核实。

上述外部组件不属于暖暖的安装载荷。管理器只核验，不安装、启动、覆盖或删除这些文件。外部程序占用时不得安装、修复或撤销。安装记录仍只绑定暖暖九件和原路径。v1.0.0 与 NN-006 管理器会拒绝已有的 xinput1_4.dll 等文件。先退出相关程序，备份工作台、第三方组件与个人资料。按第三方组件的说明将冲突组件完整移到运行目录之外，保留配置，再用原管理器按原路径完成恢复和逐层撤销。用 v1.0.2 重新检查并安装。还原受支持的外部组合后重新检查。回退到 v1.0.0 或 NN-006 时也需在使用旧管理器前移出冲突组件。v1.0.1 与 v1.0.2 采用相同的 VISE 校验规则，互相换版时，已通过核验的组合可留在原位，仍需用原包完成恢复和逐层撤销。不要改名绕过检查。

第三方功能可能在同一处调整肤色，快捷键也可能冲突。本次没有验证运行时共存。请勿把文件检查通过理解为已加载游戏插件。

本版另核对原版中文表。VISE 0.6.2 和原版 Modmee 0.36.4 配套齐全时，允许 plugins/modmee_core/live_数字.dll，数字限 1 到 20 位，且内容必须与同目录已验证的原版核心完全相同。
