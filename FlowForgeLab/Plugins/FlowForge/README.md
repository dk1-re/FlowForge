# FlowForge 3.0 · 角色光照与世界空间薄雾

适用环境为 UE 5.6.1、Win64、桌面 SM5 延迟渲染。复制整个 `FlowForge` 目录到项目的 `Plugins` 下，在工程中启用插件。关闭编辑器后编译 Editor 目标。游戏模块的 Build.cs 需要依赖 `"FlowForge"`。插件在 PostConfigInit 注册全局着色器。角色和薄雾可以分别使用。

## 先接入一个角色

在项目设置中启用 **Custom Depth-Stencil Pass → Enabled with Stencil**，或设置 `r.CustomDepth=3`。对每个世界创建一个 `UFlowPortraitComponent`。普通 Actor 可直接添加该组件。设定主方向光，确认角色已经创建并注册，调用 Add Subject。返回非零编号表示注册成功。可在角色更换时调用 Remove Subject 再注册新对象。下面的代码在拥有渲染组件的 Actor 中执行。

```cpp
#include "FlowPortrait.h"
#include "Components/StaticMeshComponent.h"

// Mesh is a registered component with a CPU-readable LOD 0.
// Keep Ink in a UPROPERTY on the owner if you want to change it later.
auto* Ink = NewObject<UFlowPortraitComponent>(this);
Ink->KeyLight = Sun;
Ink->Quality = 1;
Ink->RegisterComponent();

FFlowPortraitStyle S;
S.AnchorOffset = FVector(0, 0, 45);
S.HalfSpan = 75.f;
S.bReceiveEnvironment = false;  // already shadowed by UE's lit material
const int32 Id = Ink->AddSubject(Mesh, S);
```

- 组件将本世界最多 4 个角色的模板编号映射到 4 个独立投影。Stencil 留 0 自动分配，或指定 1 至 255。请避开项目里其他系统正在使用的编号。相同网格、重复编号、无效三角形和超出上限的请求返回 0。移除时恢复原始模板状态。每次重新注册都会重置历史。
- 骨骼网格有两条导入路径。可预烘焙 `UFlowPortraitCaster`，其约定是绑定姿势无旋转。普通骨骼网格使用 LOD 0 顶点、Section 的骨骼映射和逆绑定矩阵，每点保留并归一化最强的四个权重。直接读取网格要求打包时保留顶点、索引和权重的 CPU 数据。静态网格按一个刚体处理。程序网格可用 Add Rigid Parts 传入每块的局部顶点、三角形和网格组件，一次注册一个角色。几何变动后需要重新注册。
- 默认 Tick 在 PostUpdateWork 提交当前姿态。外部负责更新动画时，可关闭 Automatic Submit，排好骨骼和灯光后每帧调用一次 Submit。程序化相机跳切使用 Cut History。Disable 停止角色通道，Enable 恢复。关卡退出或组件注销会清空绑定与渲染资源。
- Anchor Offset 为相对于第一个组件轴心的世界坐标偏移，单位厘米。Half Span 是正交投影半宽，需覆盖尾部、伸展的手臂和所有姿态。Extra Bounds 为屏幕裁剪留出材质位移余量。对使用不同骨骼名的网格设置 Left Eye、Right Eye、Head Bone。无眼骨时不会应用眼部减弱。
- 环境遮挡支持竖直圆柱、绕 Z 轴旋转的盒体和统一的 Floor Z。这里的 Occluders 使用**世界 XY 坐标**。雾区 Obstacles 使用**区域局部 XY 坐标**，共享两者时先转换坐标。每个接收者沿主光最多选择六个候选形体，模型范围外的复杂场景需要单独处理。
- 接收引擎阴影的 Lit 材质应关闭 Receive Environment，并按需要调整 Shadow Weight 和 Cast Across，避免重复压暗。自定义 Unlit 材质可以将向量参数接入已有 MID，开启 Drive Material，并设置方向、能量和面部参数名。实现 `Shaders/Public/FlowSolar.ush` 约定的材质再打开 Solar Material。此路径在材质中调制直射光，后处理对同一区域避免重复添加环境阴影。其他材质使用后处理近似。
- 投影匹配基础几何的三角形和骨骼。布料、变形目标、位置偏移、透明裁剪、渲染 LOD 差异与贴图遮罩不会自动重建在这张图里。建议先用固定 LOD 和简单的实心表面验证。投影以浮点世界坐标计算，超大世界远离原点时需再做相机相对坐标适配。
- Debug Mode 从 1 到 10 依次为自阴影、内描边、可见编号、环境、互投、三路合成、历史权重、当前采样、骨骼运动和重建结果。7 至 10 与 History Mode 联用。History Mode 为 0 时只有单帧空间滤波。1 至 6 为四次比较的对照实验，7 为 16 次比较参考。时域只累积自阴影。
- 详细实现可从 `Source/FlowForge/Private/PortraitRegistration.cpp`、`FlowPortrait.cpp` 和 `Shaders/Private/Portrait.usf` 开始。附带的 Clockwing 工程在 `ClockwingStage.cpp` 中演示多部件角色的创建、替换、姿态更新、地图切换和销毁。

## 世界空间薄雾
1. 将 `FlowForgeVolume` 拖入关卡，或给普通 Actor 添加 `FlowForgeComponent`。用 Box Extent 指定半尺寸。默认半尺寸为 1600、900、115 厘米，地面位于 Z=0 时把体积中心设在 Z=115。支持绕 Z 轴旋转。俯仰和翻滚不参与求解。
2. 在 Details 的 FlowForge 分类指定 Key Light。将 Key Light Reference Lux 设为场景主光的常用亮度，默认 5。光照色与强度乘到 Look.Irradiance 上。没有绑定时使用 Look.Sun 给出的指向光源的方向。
3. 登记柱子和墙体。Obstacles 中 Center 相对区域的平面中心，以厘米计。Half Size 为半宽、半长。圆柱使用 X 作半径，盒体支持独立 Yaw。Height 从雾区底面起算。最多 48 个，优先登记视野内的主要遮挡物。
4. 给角色添加 `FlowForgeInteractor`，指定 Volume 和脚部插槽。默认 `foot_l` 和 `foot_r`。没有骨架时使用所属 Actor 的位置。Stir 和 Dye 分别控制运动和染料注入。角色瞬移或回到起点时调用 Reset Track。
5. 在 PIE 或独立游戏中测试。该插件只对有视图状态的游戏透视相机生效。编辑器静态视口中可看到体积边界。保持后处理开启。

## 蓝图和程序调用

| 入口 | 作用 |
| --- | --- |
| Burst | 在下一个模拟步消费一次。Velocity 单位是 cm/s，Density 是本次加入的量。负密度可以清除局部染料 |
| Emit | 每帧提交一个源，Velocity 解释为 cm/s²，Density 为每秒加入的量。多个源在相邻帧保持相同顺序 |
| Emitters | 始终存在的世界坐标连续源数组。和临时源一共最多 16 个输入，单次脉冲优先 |
| Apply Quality | 切换 Economy、Balanced、High、Reference。网格变更后重新建场 |
| Advance | 关闭 Automatic Step 后由应用手动驱动。每帧先提交输入，再调用一次。传 0 可仅提交视图参数 |
| Reset Flow / Cut History | 前者清空场和录制状态，后者仅让下一帧拒绝旧的屏幕重建数据 |
| Start Recording / End Recording | 从空状态录制固定步上的实际输入，结束时返回 CSV 字符串。由调用方选择保存位置 |
| Play Recording | 校验记录并从初始状态重放。需要相同的参数、区域、障碍与开始时间。退出重放调用 Reset Flow |
| Display | 切换密度、速度、占用、受光、阴影、透射率、历史与置信度等诊断。末四项直接查看场纹理 |

区域每秒推进 60 步，每个渲染帧最多补 4 步。长帧截断量由 Dropped Seconds 给出，超出容量的注入数见 Dropped Sources。移动区域时场会跟随区域局部坐标。移动摄像机不改变网格。给稳定场景做质量对比时应固定区域变换与障碍列表。

下面的示例在工程 Build.cs 的依赖中加入 `"FlowForge"`，并在调用文件中引入 `FlowForgeComponent.h`。把这段放在已经取得有效 Region 的事件回调中。

```cpp
FFlowForgeSource Kick;
Kick.Position = FootWorld;
Kick.Velocity = FVector2D(135, 20);
Kick.Radius = 74;
Kick.Spin = 260;
Kick.Expansion = 160;
Kick.Density = 0.75f;
Kick.Color = FLinearColor(0.08f, 0.65f, 1.0f);
Kick.Seed = 17;
Region->Burst(Kick);
```

## 代码入口

| 文件 | 重点 |
| --- | --- |
| `Source/FlowForge/Public/FlowForgeComponent.h` | 蓝图、参数、质量、调试和交互接口 |
| `Private/FlowForgeComponent.cpp` | 时间积分、脉冲消费、摄取脚部轨迹、数值快照和消息入队 |
| `Private/FlowForgeView.cpp` | 绑定世界的视图扩展、场景深度、按视图管理历史、同步诊断读回 |
| `Private/FlowForgeFields.cpp`、`Shaders/Private/Fields.usf` | 交错网格、障碍、压力投影、共享内存及受限 MacCormack |
| `Private/FlowForgeOptics.cpp`、`Shaders/Private/Optics.usf` | 高度图投影、自遮蔽、相机射线、时域重投影和 HDR 合成 |
| `Private/FlowPassTimer.h` | 非阻塞时间戳环形队列，延迟至少 8 帧查询 |

`Private` 表示 `Source/FlowForge/Private`。在相机切换、关卡重载和更换渲染分辨率时应检查历史拒绝。控制台设置 `r.FlowForge.TraceViews 1` 可以看到每个渲染帧的视图键、模拟步数和历史尺寸。诊断后设回 0。

## 质量与约束

- Balanced 以 320 像素宽的场为起点，高度按区域长宽比计算。12 轮压力、半分辨率、16 个视线采样、40 个光线采样，默认空间重建。Profile 可以输出 GPU 各段微秒值。Adaptive Budget Ms 大于零时根据延迟计时和滞回阈值切换 1 至 4 倍下采样。正式 A/B 关闭自适应预算。
- 视图使用 UE 的场景深度和预曝光，依赖 UE 5.6 的 Renderer 头文件。升级引擎时优先核查 PrePostProcessPass_RenderThread、FViewInfo 和蓝噪声绑定。安装后首次编译着色器需要等待。
- 目标为 Windows、桌面 D3D11 或 D3D12、SM5、单采样延迟渲染。跳过正交、场景捕获、立体视图、反射与多重采样。其他 RHI 和移动设备需要单独验证。
- 高度方向使用解析分布。障碍的水平投影参与二维流动，即使是矮墙也会阻挡整个平面。照明按障碍高度判断。主光的体积遮挡沿光方向最多追踪 19 米，另接收最多十六盏局部聚光灯的单次散射。没有读取 VSM。半透明表面通常不写入该场景深度。
- 同一世界中的区域分别合成。重叠区域的介质没有联合排序。建议避免重叠。历史是屏幕空间近似，快速遮挡、细薄亮边以及大幅相机运动时可能需要禁用时域重建。
- `ReadBackNextStep` 会同步取回 GPU 纹理，单独用于数值验证。Profile 和正式性能测试不使用它。
## 仅在已知光照条件下选用的双补光

`IFlowPairedFill::TryCreate` 接收当前世界和两盏方向光。返回有效句柄后由调用者隐藏这两盏灯，并在结束场景或恢复原生灯光时释放句柄。初始化时复制方向、颜色、强度与光源角度。灯具改变后需要重新构建。句柄的生命周期独立于角色数量，服从世界的视图扩展规则。主方向光不参与合并。

此项仅供本例使用的桌面 SM5 延迟管线、各向同性 Default Lit 不透明材质、无阴影的静态方向补光、无额外 AO 和默认灯光通道。两盏灯的直接光在后处理前累加，调用 UE 5.6 内部 BRDF。带半透明、漫反射覆盖、静态烘焙、场景捕获或需要完整材质模型时应保留原生灯具。只有显式创建句柄才会使用这条路径。角色组件本身不会关闭任何场景灯光。


## 3.0 接入局部灯

一个世界注册一个角色管理组件，按需为同一世界的介质区域提供局部光。示例将前述 `Ink` 设为手动提交，避免自动 Tick 与手动提交重叠。更新顺序为姿态、灯、遮挡物变换、`Submit()`、雾区 `Advance(Dt)`。

```cpp
Ink->bAutomaticSubmit = false;
Ink->Stage = 30;
Ink->Lamps.SetNum(1);
FFlowLamp& Spot = Ink->Lamps[0];
Spot.Position = FVector(110, -135, 300);
Spot.Direction = (FVector(0, 0, 100) - Spot.Position).GetSafeNormal();
Spot.Radiance = FLinearColor(2.8f, 1.35f, 0.48f);
Spot.Range = 645.f;
Spot.InnerDegrees = 14.f;
Spot.OuterDegrees = 29.f;
Spot.bShadows = true;
Ink->LampLists = 0;
Ink->LampMedium = 0;
Ink->ShadowPolicy = 0;
Ink->Submit();
```

- **灯具**用固定的数组下标标识。保持顺序，熄灯将 RGB 设为零。距离采用厘米，内外半角采用度数，输入为线性 RGB。平滑锥形、有限范围衰减与单灯可见率在 [FlowLantern.ush](Shaders/Public/FlowLantern.ush) 实现。此灯不额外生成 UE 的 SpotLightComponent。
- **角色**要在材质中显式接收局部灯光。已有的刚性或蒙皮注册提供投影几何。在角色动态材质上设置 `bDriveMaterial` 与 `bSolarMaterial` 对应的样式开关。给材质自定义表达式增加纹理对象参数 FFAtlas 和 FFTable，以及向量参数 FFAim、FFPlate、FFEmit。在 Include File Paths 加入 `/Plugin/FlowForge/Public/FlowLantern.ush`。FFEmit.x 为此角色通过包围球检查的候选灯掩码。按 `FFPopLamp` 和 `FFQuery` 逐灯累加，只将本灯的可见率乘入本灯的直接反射。可见性通过本帧光空间图计算。眼睛的自发光与环境补光单独保留。按角色将 `bCastSpotShadows` 设为 false 可独立停止投影。
- **环境**通过 `SetOccluder(Handle,Part,bKey,bSpots)` 传入唯一正整数、组件与其局部空间三角形。每帧同步变换。重新生成几何后重新注册。仅对需要真实孔洞的局部主光遮挡物启用 `bKey` 与 `bLocalKey`。相同几何在主光的解析遮挡列表中排除，流体边界另行设置。局部投影是以 KeyCenter 为中心、边长为 KeyHalfWidth 两倍的正方形，范围以外按可见处理。地面的主光使用引擎原生阴影。聚光灯只给不透明 Default Lit 添加直射，其他着色模型需要单独适配。
- **介质**默认在每个采样点重新计算局部光。可用 LampMedium 1、2 在每个视图、每帧计算世界坐标对齐的照明场，近地面使用更密的高度层。3、4 同时缓存镂空结构的主光可见率。四档都会柔化细小投影。透明度、密度扰动和射线位置仍由散射通道计算。
- **调度**发生在 [FlowLantern.cpp](Source/FlowForge/Private/FlowLantern.cpp) 的基础通道之前。ShadowPolicy 0 全更新，1 轮换，2 估算屏幕贡献，3 优先角色并保留前一帧的优势。ShadowLimit 限制含动态角色的全分辨率重画数量。独立记录额外的纯环境重画。低分辨率替代只包含当帧环境，阴影没有覆盖的部分仍有直接光。若处理快速切灯或镜头特写时无法接受投影缺失，可切回 0。
- **光源列表**在不透明表面深度就绪后生成。LampLists 0 全遍历，1 CPU 投影，2 GPU 8×8，3 GPU 16×16，4 自动，5 使用 GPU 16×16 仅加速不透明环境。自动模式按启用灯数以及灯锥中段截面中心的离散度选择路径。灯数小于四时直接遍历，密集重叠时雾保持完整遍历。每块用一个 uint2 存表面与空气两份位集、筛选数量和溢出标记。列表超出 ListCapacity 时回到已启用灯具的完整集合。材质对角色使用独立的候选集。开启体积照明场时该场直接读取全部启用灯具。
- **调试**用 LightingDebug 切换通道。1 为角色的主光几何可见率，2 为投影图，3 为角色放行镂空主光，4 和 5 分别为局部直射和不带投影的直射，6、7、8 为表面候选、落在锥内、空气候选，洋红表示溢出。9 由宿主的 HUD 显示策略。bProfile 开启延迟 GPU 时间戳。屏幕上的计数来自渲染线程最近一次发布的快照，GPU 结果另有查询延迟。LightProbeFile 和 AuditFile 仅在验证帧填写。同步读回不参与计时。

插件使用 UE 渲染图、Shader 编译与 RHI 层。自定义资源由图中显式读写关系维护。基础通道使用非 RDG 材质纹理，写完外部图集后显式切回 SRV。这里依赖 UE 5.6 的渲染器私有类型，切换引擎版本要复查调度位置、纹理绑定与深度约定。
