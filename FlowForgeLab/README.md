# MistRun · 渲染路径与控制参数

公开版保留角色运动输入、渲染插件和关卡逻辑。下文参数用于已配置本地资产的实验工程。自有项目接入可直接使用 [FlowForge 插件](Plugins/FlowForge/README.md)。[返回项目](../README.md)

## 一次脚步怎样到达屏幕

1. [FlowGallery.cpp](Source/FlowForgeLab/FlowGallery.cpp) 先计算本帧姿态，再交给 [MistRun.cpp](Source/FlowForgeLab/MistRun.cpp)。后者从左右脚的实际骨骼变换求脚跟和脚尖，再用离地高度、落下速度、抬起速度和前进速度控制流体。每人有六个稳定的输入位置，分别负责推开底雾、身体后的主流、左右脚两处着地扰动和两股升起的细流。输入速率在固定的 1/60 秒区间里积分。原有走廊两侧的喷口在这套模式里停用，角色停止时不再向体积注入颜色。
2. [FlowForgeFields.cpp](Plugins/FlowForge/Source/FlowForge/Private/FlowForgeFields.cpp) 继续使用 1.6 的交错速度网格、障碍边界和压力投影。负密度在角色前方扰开底雾。彩色正密度写到独立三维纹理，避免两种色料永久混进整片背景。
3. [Wake.usf](Plugins/FlowForge/Shaders/Private/Wake.usf) 在同一世界坐标下取水平速度，输运两种浓度、上升速度与短时热量。每块 8 × 4 × 4 个体素。只有活跃块、它们的邻块和新输入触及的块需要计算完整轨迹。经济档采用单次半拉格朗日平流，其余默认档带八邻点限幅的 MacCormack 校正。速度投影发生在二维网格，垂直方向使用浮升与旋流模型。这是耦合的三维示踪体积，未求解全三维压力。
4. [GalleryLamps.cpp](Source/FlowForgeLab/GalleryLamps.cpp) 控制两盏随人移动的交叉灯、两处固定灯位和两束掠过尾流的窄角逆光。转弯时，两人的平均纵向速度方向控制后两盏灯的位置。3.0 的聚光灯阴影图同时为人物材质、地面和雾中入射光提供可见性。雾内可逐点查询，也可以经 [LampMedium.usf](Plugins/FlowForge/Shaders/Private/LampMedium.usf) 按帧构建三维光照缓存。
5. [FlowForgeOptics.cpp](Plugins/FlowForge/Source/FlowForge/Private/FlowForgeOptics.cpp) 调度 [RunLight.ush](Plugins/FlowForge/Shaders/Private/RunLight.ush)。视线在场景深度处终止，相邻视线复用相同的步长序列，仅在遇到几何表面时缩短末段。近处分配更多采样。每一段把底雾与两路色料的消光相加，用实际步长计算透射率。新注入的色料带有风格化的自发光，另有一部分亮度来自灯光。关掉灯光照雾后仍能看见颜色。地板的彩色反光来自近地面浓度的五次查表，随视线透射率衰减，属于近似的漫反射补光。最后使用引导深度上采样并合成到场景颜色。

## 调整效果

| 参数 | 用途 |
| --- | --- |
| `-MistRun -FlowMode=7 -Night` | 双人持续跑，启用融合管线 |
| `-FlowMode=6` | 含起跑、加速、转身和减速的表演 |
| `-ForgeTake=28` | 自动运镜。按角色的跑道位置切换镜头，连续两圈为一个周期。切镜时清空屏幕历史，保留世界空间场和输入 |
| `-ForgeTake=0`、`21` 至 `27` | 双人跟拍、后跟拍、俯拍、侧拍、人物近景、反向跟拍、雾面低机位、广角后跟拍 |
| `-NoWake`、`-LampNoFog`、`-NoMist` | 与游戏内 A、S、D 对应的初始对照状态 |
| `-ForgeMist`、`-ForgeExtinction`、`-ForgeFalloff` | 以等号传入初始雾量、每厘米消光系数、垂直衰减 |
| `-WakeSource`、`-WakeDecay`、`-WakeCurl`、`-WakeLift` | 注入倍率、每秒衰减率、卷曲强度、浮升强度 |
| `-WakeGain`、`-WakeOpacity`、`-WakeDetail` | 自发光、消光强度、局部细节 |
| `-ShaftGain`、`-RunRim`、`-LampPower` | 雾内灯光增益、两盏逆光的倍率、整组灯具的辐射强度 |
| `-ForgeSamples=38` | 以相机前 550 厘米为采样密度的基准。远处逐渐增大间距，超过 68 的设置进一步加密近处。总步数随可见距离调整 |
| `-ForgeQuality=0..3` | 依次提高平流和积分精度，编号 3 为参考档，适合逐帧录制 |
| `-LampFog=0`、`3` 或 `4` | 逐点计算、标准缓存或精细缓存 |

在 RenderDoc 或 GPU Visualizer 中可按顺序查找 `FlowForge.SplatCS`、`FlowForge.ProjectCS`、`FlowForge.WakePredict`、`FlowForge.WakeLimitAndEmit`、`Lantern.Medium`、`FlowForge.LitWakeCS` 与 `FlowForge.JointBilateralPS`。单次平流显示为 `FlowForge.WakeTransport`。用 `-ForgeRecord` 核对每个模拟步的输入，用 `-LampAudit` 单独读取线性空间的雾层和不透明层。读回会阻塞，做性能测试时请关闭这些参数。
