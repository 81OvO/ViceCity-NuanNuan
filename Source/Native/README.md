# 独立工作台原生运行库

## 独立版 v1.0.0 采集与会话

本版保留倍率选择协议。参考 Modmee 和 Kerosene 对模型倍率与实例倍率的区分，在已有版本和人物身份校验范围内独立实现只读采集。读取前后复核身份，重复检查数值，两个通道分别验证，失败写入 JSON null。模型倍率接受有限值 0.8 至 1.25，实例的两个偏差必须有限、绝对值均小于 0.3 且相差小于 0.00001。实例倍率等于首个偏差加 1。边界用于数据校验，不代表调节许可或人体测量精度。旧版历史可以保留，本版不按模型名或其他记录补值。

2026-12-15。NuanNuanRuntime.dll 用 runtime\source\build-pricilla.ps1 -StudioCore 构建，文件版本 1.0.0.0 由 version.rc 提供。自研的会话检查和防花妆在 story_session.h、makeup_guard.h 中，直接复用工作台现有运行时、接入点和内存映射。生产版本无需 ScriptHook VI、ViceHook 或外部菜单插件。

会话判断保留上游授权。story_session.h 用 C 改写了 modpapi/scripthook-vi 0.7.0 中的剧情判断和布局信息，作者为 Copyright (C) 2026 the ScriptHook VI contributors，GPL-3.0-or-later。上游提交 5ec404df39eb7bc78063e69b4a8e23a517b22e52，具体路径和修改日期见文件头。完整许可见 COPYING。对应源码 https://github.com/modpapi/scripthook-vi/tree/v0.7.0

- runtime 为修改过的 MandyLarpRuntime，保留原 GPL-3.0-or-later 头标记。罪城暖暖版截至 2026-12-14 的改动包括独立宿主适配、面部与妆容、体型与肌肉、肤色、配置变更检测和实时试妆接口。2026-12-14 的 preview.4 加入模板发型保持，区分换装副本和真正的剪染预览，补充 Home 切换与资源可用性检查。preview.9 沿用原更新间隔，在过场、同伴视角和商店预览中尝试为露西亚保持体型与肌肉设置。无法确认角色归属或资源尚未就绪时跳过。健身数据只在非剧情镜头中从玩家控制的露西亚身上采集。实际画面和引擎时序尚未验证。构建使用的 [VIper](https://github.com/viper-community/viper/tree/e05638128b3624caecafd74a8b3d2145ba6bb59a/crates/viper-layout/src) 布局参考见 runtime/source/layout/game_layout.h。此处不含独立的 Everyone Is Mandy 原始插件。
- 运行库和防花妆模块使用 [MinHook](https://github.com/TsudaKageyu/minhook) 和 HDE，许可见 MINHOOK-LICENSE.txt。运行库中的 appearance/trampoline.c 为适配版本。
- Zig 和工具链运行库相关许可见 toolchain。编译器本身未包含在内。
体型控制的署名另见 runtime/source/LUCIA-MUSCLE-NOTICES.md。独立版仅保留对照构建所需的历史源码分支，历史文件中的插件引用不会作为本版运行时入口。
## 2026-12-15 独立抓取与实时试妆

本版将项目原有 NuanNuanNpcReader 与 NuanNuanLiveMakeup 中的读取、回执、候选妆层、事务和恢复逻辑改编为内部调用。生产编译只增加 live/story.cpp、live/reader/reader.cpp 和 live/makeup/NuanNuanLiveMakeup.cpp 三个 C++20 编译单元。与原有 C、汇编和 MinHook 一起链接，不引入框架 SDK、插件管理器、脚本纤程或通用原生调用接口。NuanNuanNativeMakeupV1 只在 DLL 内部链接，唯一公共标记为 NuanNuanStudioCoreV1。bcrypt.dll 提供随机会话号，C++ 运行库静态链接，其余导入为系统 KERNEL32、USER32 与 UCRT。

### 工作台会话

运行库持有本安装 DLL 的只读句柄，按卷和文件标识建立独立的共享会话。使用方复核文件身份、就绪状态、进程存活、创建时间和实际加载的工作台 DLL。重复发布、标识失配或未就绪时不得接管会话。运行环境更新后仍须独立确认游戏布局、回调和角色归属。

### 调用条件

1. 管理器按手动选择的目录核对游戏文件和九项工作台组件。运行库核对标题构建、映像布局、剧情标记与函数签名。输入回调只为已有功能和剧情许可采样。连续 30 个有效样本至少间隔 16 毫秒。进入不兼容内容或剧情状态读故障时停止，未知状态不授权。
2. 实时链路使用当前剧情程序最外层调用返回点。它核对程序、状态、操控角色、模型及带代次的实体标识，排除递归与并发，禁止在普通工作线程调用引擎。18 项固定读取入口限制编号和参数宽度。只对有效剧情和本地玩家派发。暂停、角色更换、加载、死亡、观察到的异常及过长回调中断会使旧请求或恢复点失效。没有通用调试入口。
3. 附近扫描按回调分批，最多检查 128 个槽位和 12 个已占用人物，每轮最多 768 个已占用人物。仅查已有脚本引用，不为路人分配引用。缺少引用时显示可能不完整。锁定要求已观察到单独按 Z，再按住右键，连续稳定约 150 毫秒。各来源冲突或复核失败则放弃。采集记录与单独采妆走不同回执。新请求需匹配本会话且在 15 秒内，每个令牌只消费一次。
4. 试妆使用有界 V2 通道。检查已受理请求、写方持锁、会话、目标、有效期及载荷。每次有请求的有效回调都核对角色和场景。失焦或时钟暂停可等待，只有前台、时间推进、无切换且角色衣柜可验证时才允许修改。12 个试妆原生入口与 9 处辅助签名独立校验。只处理目录或通过分类复核的妆层，复制当前穿戴构造候选和回退数据。核对资源、双次快照及写后读回。读取到其他操作接管时让权。
5. 连续预览保留第一次基准。仅能重建可验证的默认妆层状态。正常恢复会退役不再需要的资源。失去许可时不跨会话调用旧句柄，回收时机取决于引擎。无法确认时报告未确认，不保证自动还原。失焦时是否触发镜头限制、真实流送与渲染、帧开销、存档行为均待实机验证。

### 代码与许可

- live/story.cpp 与 live/read-list.inc 改编自上述 modpapi/scripthook-vi v0.7.0 的剧情脚本调度、实体引用、上下文结构和 NativeDB 中所需的固定读取条目。版权归 2026 年 ScriptHook VI 贡献者，按 GPL-3.0-or-later 使用。修改日期和参考文件见文件头。本包没有附带或加载该上游的运行库。
- live/reader/npc_models.h 沿用完整工作台的模型名表，由 [Kerosene](https://github.com/ACDevkit/Kerosene) 的 data/peds.txt 生成，MIT 声明见 KEROSENE-LICENSE.txt。原项目自研部分采用 GPL-3.0-only。除已列出的参考资料、第三方代码和工具链许可外，保留各文件自己的许可声明。
