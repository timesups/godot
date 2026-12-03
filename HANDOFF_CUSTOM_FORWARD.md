# 交接：Custom Forward 引擎

2026-12-03 AR05：OutlineReceiverRD.add_shared_surface 增加可选 hair=false，保留头发模板状态；匹配原生与 Debug/Release .NET 构建通过。Endfield 全部10规范部件共享，默认/逐视图88附件、删除33重复文件隔离、开关恢复/释放和双渲染器smoke通过。历史4/88与54回归仍待处理，详见项目 docs/ar/AR05_PROGRESS.md。

2026-12-03 AR04 衣服 A 共享实现及专项验收通过：默认/逐视图各88附件对同环境旧路径一致、八种开关恢复、普通样本、隔离与销毁计数归零。历史4/88哈希及54旧回归仍未通过，结项范围待用户明确，不提前进入AR05。见 docs/ar/AR04_PROGRESS.md 与 ar04-implementation-evidence.json。 项目文档位于 D:/ZCXCode/Endfield/docs/ar/；本仓新增四类生产pass的独立共享lease借用及失效防护。

2026-12-03 AR03基础接口验收完成：SharedGeometryRD复用MeshStorage，版本失效、输入视图、区域上传/引用/销毁统计与在途释放专项通过；最终build-4、匹配GodotSharp、双渲染管线共享几何/C#/smoke通过。项目记录 docs/ar/AR03_PROGRESS.md。54旧回归因外部e669-postvs-vertex.bin已删除而在prepare停止，未记通过；正式角色通道仍待AR04/05迁移。

2026-11-27 EI04已完成：完整原生渲染链已在真实编辑器3D双视口连续运行，逐视图参数/材质绑定、自由相机、灯光/角色/材质编辑与恢复、641×359 resize、视口销毁回收和保存重开通过。实际编辑器参考88附件零差、原严格验收/独立传播复算、运行时一致、生产隔离、EI03专项及54旧回归通过。打开 examples/editor_frame.tscn；说明 docs/editor/EI04_USAGE.md，证据 docs/editor/ei04-completion.json。EI05真实第二角色与多角色/更广生命周期尚未完成。

2026-11-27 信号清理修复：EditableCharacter改用具名Godot方法连接，在EnterTree按需连接、ExitTree检查连接后断开，修复frame_pre_draw重复断开报错和重新入树漏订阅。运行时/编辑器各32轮、各96次真实头部材质自动更新、EI03专项、完整编辑器/保存重开及88附件零差通过。证据 docs/editor/ei04-signal-fix.json；渲染算法/资产/原生引擎不变。

2026-11-27 倒置修复：实时视口改用未翻转的Grade颜色，原抓帧展示Y翻转和88附件保持原值；正式场景Camera作为正常Y向上的F6预览相机并支持保存。实际编辑器/运行时红上绿下与相机滚转方向专项、正常朝向连续导航、预览相机保存重开、88零差/原严格验收/独立传播、隔离、旧GPU显示入口及54旧回归通过。见 docs/editor/ei04-upright-fix.json；本次引擎代码/二进制不变。 RenderData显示纹理接口直接复制，不额外翻Y；实时视口传入FinalColor Grade输出0，捕获展示输出1仅保留附件/固定帧约定。

2026-11-27 导航修复：用户反馈的旋转时角色/地面黑块已修复。实际编辑器相机与接入相机各80帧、4个非零旋转角度角色完整着色与地面无黑块、参考88附件零差、原严格验收/独立传播、运行时/隔离及54旧回归通过。初版EI04自由视图验收遗漏由此次专项纠正。证据 docs/editor/ei04-navigation-fix.json；更新原生引擎后须重启Godot。 当前实际EXE SHA256 daea4f2c9d9beb78f8c3810015f5fc503502d945c625f2a354fe25cf0d546b8e。set_draw_view接收RenderSceneData只即时复制原生矩阵，不持有帧对象；背景control3为无颜色写入的平面深度预通道。

初版EI04原生接口：RenderDataRD.custom_forward_set_material_textures 只在透明前收集阶段替换该视图的材质纹理/布尔参数，覆盖集及参数缓冲随RenderData销毁；普通Forward+路径不变。EnvironmentDeferredPassRD.update_view更新视图/灯光常量；DOF支持正交深度重建；失效借用图像释放防护保留。初版实际EXE SHA256 `0ab4d3893392f510664bebc50c0b0ea0020ec864034493cb2aa44fdcf4e44950`，完整指纹/命令/结果在 `D:/ZCXCode/Endfield/docs/editor/ei04-completion.json`。

更新：2026-11-16。引擎仓库 `E:/ZcxCode/godot`；角色项目已分离到独立仓库
`E:/ZcxCode/Endfield`。项目工作请先读其 `HANDOFF_CUSTOM_FORWARD.md`、AGENTS.md 和 README.md。

## 当前状态

### 2026-11-27 B09 固定帧整帧完成

EnvironmentGeometryBufferRD 支持 configure_with_depth 借用视口D32/S8、独立材质法线目标及 resolve_color_handoff 同格式颜色交接。CharacterReceiverRD 新增可选 material_normals 参数，默认阴影覆盖模式不变；共享scene buffer被外部先释放后跳过失效绑定，避免重复释放。GPU生产/绘制/后处理留引擎，项目负责标准资产装配与参数。

最终构建EXE SHA256 f35bbcd39e18b66ea77a95d3c79436e5390acdb29717317ac8e0f5b9b2ddda7e。项目B09的88附件隔离/严格验收、54项旧回归、A23/95附件、标准角色149文件、B06–B08专项及借用资源/无导出退出生命周期全部通过；证据在项目 docs/b09/completion-evidence.json。完整E869维持原有9像素差异，最终原始参照19像素最大2码，独立传播复算精确一致。无UI、无TAA、固定姿态；动画/模拟与多帧暂缓，193/249原基线不变。

以下为历史阶段记录。

### B08时域接口与旁路完成

B08原生TemporalBypassRD已完成时域描述与reset接口、E949当前RGB复制/alpha零旁路。最终54项旧回归、B06的7+17附件、B07双参照、A23/95附件、45附件隔离和旁路生命周期通过。索引docs/b08/completion-evidence.json。D32导出仅保存有效深度，S8独立读回；未定义尾部差异和首次测试失败保留，未增加像素容差。TAA算法、自更新历史、多帧等价暂缓；B09完整角色/环境合成仍未完成。scene_demo只是提前预览。

接口约定见项目docs/RESTORATION_B08.md；辅助/历史RID仅保存借用描述，不校验或绑定，history_valid恒false、history_output为空，当前RGBA16F输出不是自动历史。引擎通用D32/S8读回不改，项目导出独立检查实际深度与模板。


### 2026-11-26 B07 最终颜色完成

新增FinalColorRD，借用HDR/Bloom/线性RGBA16F strip LUT，原生全屏三角形实现锐化/曝光/Bloom/暗角/LogC-LUT/sRGB/抖动，拥有graded/display两个RGBA8附件，显示Y翻转且alpha零。输入alpha沿E949恒等契约置零。EnvironmentTextureAssetRD新增DXGI10精确上传；项目tools/embed_b07_shaders.py校验内嵌语义shader。

标准--final-color入口接自产输入，44隔离附件一致，控制/尺寸/释放重建和DDS截断负控通过。两个输出对原生GLSL往返参照逐位一致；原始SPIR-V与同源GLSL重编译存在相同9个单码值差异，具体像素和双门槛见项目docs/b07/completion-evidence.json。最终v2构建、54项旧回归、B06的7+17附件和A23/前版95附件通过，独立复核无已确认阻塞项。B08接口、B09完整场景未完成，不修改旧回归和193/249门槛。


### 2026-11-26 B06 空间景深/Bloom完成

新增SpatialDofRD与SpatialBloomRD，分别拥有7和17个空间附件，借用HDR/深度输入，无历史资源。固定帧近场关闭，仅旁路已证明的零贡献。Bloom拥有9级down、8级up，half采样缓存/奇数尺寸/0.77混合与原生逐位一致；曝光关闭和scatter扰动/恢复、尺寸变化/释放重建通过。项目tools/embed_b06_shaders.py可核对内嵌shader；运行只需兼容引擎二进制与项目资产。

项目标准--bloom入口消费自产环境HDR/深度并执行景深→Bloom；7+17原生附件零差、42隔离附件一致，自产输入17附件独立复验一致。最终构建含glue和Debug/Release包成功，54项旧回归及A23/前版95附件通过，独立复核无阻塞项。指纹、命令和验收索引见项目docs/b06/completion-evidence.json。B07最终叠加/颜色、B08接口、B09完整场景仍未完成；不改旧后处理及193/249门槛。

### 2026-11-26 B03 贴花/乘法覆盖接口

新增 `CapsuleOcclusionRD`：借用全尺寸深度/法线和静态 LUT，原生生成半尺寸 min-gather 深度与胶囊 log-SH 系数，拥有屏幕附件和尺寸/释放生命周期。新增 `MultiplicativeOverlayRD`：借用 HDR/运动/深度 framebuffer 与材质贴图、阴影/系数输入，原生执行四种固定帧覆盖实例的乘法混合及模板谓词，保持深度/模板/运动。参数布局见对应内嵌语义 GLSL；不读取项目文件、事件号或捕获资源 ID。`EnvironmentTextureAssetRD` 新增 DX10 BC7 线性/sRGB 完整 mip 上传。

项目标准 GLB/DDS/JSON 与运行适配器在独立 Endfield 仓库。原生四事件逐附件零差、自产阴影/胶囊消费零差、胶囊 resize/recreate、无 config/tests 的隔离运行已验证。引擎 shader 生成/一致性检查为项目 `tools/embed_b03_shaders.py --engine-source <本仓库>`，正常运行只需要二进制。最终验收、源码/实际EXE指纹和已保留的失败记录见项目 `docs/b03/completion-evidence.json`。

范围是本帧固定姿态与参考投影：恒等雾、全局阴影 bypass 按原帧审计，不代表通用天气/全局R。B04透明、空间后处理及B09正式完整场景连接继续推进；历史 Forward+ 与193/249门槛不变。

- 项目从引擎 `54b0358b8e` 迁出，材质、角色、抓帧导出/回放、完整集成回归和
  捕获文档由 Endfield 管理。引擎不再保存这些项目文件的第二份。
- 引擎 C++、内部 GLSL、shader 内建接口及构建规则没有修改。
  近接触修复 `e53eb25730` 和斜面 PCSS 修复 `7b8ce796b2` 保持不变；原始 Forward+ 不变。
- `tests/rendering/custom_forward` 保留独立最小 smoke 项目，构建引擎不依赖 Endfield。
  原完整测试全部迁入 Endfield，测试逻辑、阈值和历史基线保留。
- 2026-11-20：证据实体已移至独立 `D:/ZCXCode/EndfieldData`。旧 `.renderdoc-analysis` 仅为兼容历史配置的目录联接；不要删除其目标或清理素材与历史基线。
- `debug_custom_forward.bat` 默认不依赖捕获素材；可显式传 `--post-lut=<绝对路径>` 验证后处理。
- 项目本机配置在 Endfield 的忽略文件 `config.local.json`，指定引擎可执行文件、证据根目录；
  只有生产后处理 GLSL 回放额外需要显式引擎源码路径。

## 验证与提交

迁移验证：`.renderdoc-analysis/project-separation/full/run.json`，全部通过。
包括九项材质、后处理、E641过滤、默认/live、AO/阴影独立性、双管线 smoke、
双管线新采集329组与160组/36跨界，以及历史193/249比较。
`project-separation/relocated-run/run.json` 验证不同层级/含空格目录及任意工作目录运行。
`project-separation/migration-audit.json` 记录77个材质/回放/比较文件的逻辑保留检查。
独立项目本地提交 `39574c9106`（Endfield，分支 `codex/project-separation`）。
引擎迁移提交号见本仓库 git log；两仓库均未 push。

移除旧文件后的兼容启动器、双管线最小 smoke再次通过；执行器负向控制通过。
独立复查无可操作发现。已核对底层 C++/内部 GLSL/构建规则无变更；无需重编引擎。

## C# / .NET 编辑器（2026-11-16）

已从 `5a924a3d67` 的引擎源码启用 `module_mono_enabled=yes`，生成绑定、
Debug/Release GodotSharp、编辑器工具及 `4.7.3-rc` 本地 NuGet 包。
复现入口：`.\.venv\Scripts\python.exe misc/build_custom_dotnet.py --jobs 12`；
环境与分发说明见 `misc/CUSTOM_DOTNET.md`。
二进制为 `bin/godot.windows.editor.x86_64.mono.console.exe`，配套目录为
`bin/GodotSharp` 和 `bin/nupkgs`。原非 .NET 二进制 SHA256 保持不变。

验证证据在 `.renderdoc-analysis/csharp-enablement/`：
- `build-dotnet.log`：原生构建、绑定生成、程序集及包构建成功。
- `full/run.json`：Endfield 完整 38 项通过（原 35 项加 C# 构建及双管线 GPU 场景）。
- `editor-and-engine-final/run.json`：C# 双管线、解决方案、编辑器构建、引擎独立双管线 smoke 共7项通过。
- `preservation-check.json`：888个历史基线文件哈希及原非 .NET 二进制保持不变。

初次 C# probe 的 `mono` 特性标签不适用于本分支，改用真实 `CSharpScript` 类型；
首次编辑器扫描把验证目录 `.obj` 当模型，项目通过 `artifacts/.gdignore` 排除产物。
失败日志保留，最终检查全部通过。绑定生成器的重名方法警告和包 README 提示
未阻断构建；该轮没有修改引擎渲染算法或绑定生成器。

## Windows x64 .NET 导出模板（2026-11-16）

已构建 `bin/godot.windows.template_debug.x86_64.mono.exe`、
`bin/godot.windows.template_release.x86_64.mono.exe` 及两种 console wrapper。
构建入口支持 `--target templates`（仅模板）和 `--target all`（编辑器、绑定、包与模板）。
模板源码基于 `b2a21c0746`；相对已验证编辑器的 `5a924a3d67` 仅有构建入口和文档变化，
渲染/API 源码一致。本轮也未修改 C++/GLSL 或绑定接口。

证据目录 `.renderdoc-analysis/csharp-export/`：
- `build-templates.log`：两套模板成功，首次构建分别约16分22秒和16分47秒。
- `full/run.json`：Endfield 原有38项完整回归全部通过。
- `final/run.json`：C# 构建、编辑器双管线、导入、Debug/Release 导出及搬迁后四组合运行，共10项通过。
- `preservation-check.json`：888个历史基线文件及现有 .NET 编辑器哈希未变。

实际导出程序通过模板类型、随包 .NET 运行时位置、真实 GPU 像素检查；
复现方式见 Endfield `tools/export_csharp.py` 与 README。验证内容是现有 C# smoke 场景，
没有分发外部角色素材。Windows x64 / Vulkan 之外的平台与完整角色内容打包尚未验证。
导出工具直接等待 editor EXE，并禁用持久化构建服务器，避免 console wrapper
等待 Roslyn 子进程不退出；修正后 Debug 和最终双版本流程均无需人工干预。

## 后续项目工作

角色 atlas重建、E321/E301裁剪和项目材质组合在 Endfield 中继续；详见
`E:/ZcxCode/Endfield/docs/CAPTURE_MAIN_SHADOW.md`。不要在引擎树恢复重复项目源码。
需要增加渲染能力时才修改本仓库接口，并运行 Endfield 全部集成回归。
引擎接口文档：`servers/rendering/renderer_rd/custom_forward/ENGINE_CHARACTER_SHADOWS.md`。
完整历史交接已迁到 Endfield 的 `docs/HANDOFF_HISTORY.md`。

```powershell
# 引擎最小 smoke（另一管线改为 forward_plus）：
.\bin\godot.windows.editor.x86_64.console.exe --path tests/rendering/custom_forward --rendering-method custom_forward --rendering-driver vulkan --script res://smoke.gd
# 外部完整回归，从任意目录运行：
& E:/ZcxCode/Endfield/.venv/Scripts/python.exe E:/ZcxCode/Endfield/tools/run.py regressions
```

## frame80538 附加绘制状态（2026-11-17）

Endfield 的透明头发必须使用严格 Greater；默认 GreaterEqual 会重复覆盖已有不透明头发。
头发轮廓还要求模板位16比较。新增 opt-in spatial render modes：
`custom_depth_greater`、`custom_depth_equal`、`custom_stencil_mask16`。
仅 Custom Forward 在颜色阶段使用这些状态，深度预通道、默认状态、原始 Forward+ 实现保持。
模板 mask16 同时用于 read/write/write_depth_fail，其他位保持。

构建：`.venv/Scripts/python.exe -m SCons platform=windows target=editor arch=x86_64 module_mono_enabled=yes -j12`。
项目测试 `tests/integration/additional_render_states.gd` 已验证严格深度、Equal、
模板36/52读取、默认对照、masked write和depth-fail保留其他位。
证据在 `.renderdoc-analysis/endfield-frame80538/stencil-transparent-20261117-121418/render-states-v2`。
渲染状态独立复核未发现缺陷；同一证据根下 `regressions/run.json` 的54项旧回归全部通过，
包含双管线、近接触/PCSS及历史193/249比较。888个历史证据文件哈希不变。
项目集成说明见 Endfield 交接文档。

## A06c3 材质模板掩码（2026-11-18）

空间 shader 的 `stencil_mode` 接受 `custom_read_mask(n)` 和 `custom_write_mask(n)`，参数为 0–255 的整数字面量。Custom Forward 颜色通道对前后两面应用相同状态。两侧默认 255，旧 `render_mode custom_stencil_mask16` 将两侧默认设为 16，显式掩码覆盖对应的一侧。`read` 启用比较掩码，`write` 和 `write_depth_fail` 的 Replace 操作使用写掩码。原始 Forward+ 继续使用其全字节掩码。

```glsl
stencil_mode read, write, compare_greater_or_equal, custom_read_mask(16), custom_write_mask(239), 36;
```

Endfield 项目的 `examples/stencil_masks80538.tscn` 展示上述 E542 材质与 E763 写掩码 32 的串联。专项复验使用项目的 `tools/check_stencil_masks80538.py`；项目 A06c3 报告记录二进制指纹、两条管线的实际验证和历史基线核验。

Custom Forward 支持在 PRE_TRANSPARENT 合成回调中调用 RenderDataRD.custom_forward_after_transparent_priority，在当前帧指定材质优先级绘制完毕后访问视口附件。Endfield A23 在优先级 0、6、8 之后执行环境绘制，并验证随后的角色混合。证据位于项目 docs/RESTORATION_A23.md 和 docs/a23/viewport-pixels.json。

A23 的捕获视口在 PRE_TRANSPARENT 使用 RenderDataRD.custom_forward_set_transparent_framebuffer 选取同尺寸的 R11G11B10 颜色附件并复用视口深度模板。环境桥和实时角色按优先级在该附件混合，最后一个回调将结果写回视口。28 个角色域 HDR 检查点与 A22 连续链相同。原 Forward+ 继续由双管线 smoke 覆盖。数值范围及 A24 入口见 Endfield 项目 docs/RESTORATION_A23.md、docs/RESTORATION_ROADMAP.md。

A23 回归中的 37917 展示在完成验证后挂于 WorkerThreadPool::exit_languages_threads 的第一道等待。16 个工作线程都在等新任务，未在排队任务排空后重新确认空闲。线程池在语言关闭准备阶段处理完任务、两个队列均空时唤醒尚未确认的线程。修正后同一展示连续两次通过并正常退出，详见项目 A23 专项。

分离验证：项目双管线 smoke（`Endfield/artifacts/20261120-141510-500696`）及新数据路径的 19 部件展示、C# 构建、素材校验（`Endfield/artifacts/20261120-141550-690258`）通过。引擎调试 BAT 退出码 0 且有 RENDER_SMOKE_OK，但 --debug 日志报告系统 RenderDoc 注册的 capturef.json 不存在，故不记为无 ERROR 的完整通过。此次未重跑完整 54 项或重建历史阴影基线。
