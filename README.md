# FlowForge · MistRun 雾中夜跑

**Unreal Engine 5.6.1 · C++ · HLSL · RDG · D3D11 / D3D12**

两名角色沿长廊转弯时，脚步会拨开底雾，身后留下蓝色和橙色的尾流。转弯后，旧的尾流仍在原处随速度场卷动。穿过窄光束时，色料的亮度和遮挡随空间位置变化。

![UE5 实机输出，蓝橙两路尾流在光束下交汇](MistRun.png)

[读渲染代码](FlowForgeLab/README.md) · [接入插件](FlowForgeLab/Plugins/FlowForge/README.md) · [交互性能原始数据](Review/Live.json) · [相对 3.0 的代码改动](Review/Changes.diff)

## 一次落脚怎样影响体积雾

| 步骤 | 实现 |
| --- | --- |
| 从骨骼取样 | [MistRun.cpp](FlowForgeLab/Source/FlowForgeLab/MistRun.cpp) 根据脚跟和脚尖的高度、速度判断着地与抬脚。每人保持六个注入点，以 1/60 秒为步长积分，避免输入随帧率改变。 |
| 水平速度与压力 | [FlowForgeFields.cpp](FlowForgeLab/Plugins/FlowForge/Source/FlowForge/Private/FlowForgeFields.cpp) 在二维交错网格中处理障碍边界和压力投影。角色前方以负密度推开底雾。 |
| 三维尾流输运 | [Wake.usf](FlowForgeLab/Plugins/FlowForge/Shaders/Private/Wake.usf) 在三维纹理中输运两路色料、上升速度与热量。按 8 × 4 × 4 体素分块，只对活跃块、邻块和新增输入覆盖区计算完整轨迹。标准档使用八邻点限幅的 MacCormack 校正。 |
| 六灯照明 | [GalleryLamps.cpp](FlowForgeLab/Source/FlowForgeLab/GalleryLamps.cpp) 控制两盏跟随灯、两盏固定灯和两束窄角逆光。角色、地面和雾共用聚光灯阴影图。[三维灯光缓存](FlowForgeLab/Plugins/FlowForge/Shaders/Private/LampMedium.usf)减少沿视线重复查询。 |
| 逐段合成 | [RDG 调度](FlowForgeLab/Plugins/FlowForge/Source/FlowForge/Private/FlowForgeOptics.cpp)组织[体积积分](FlowForgeLab/Plugins/FlowForge/Shaders/Private/RunLight.ush)。沿视线累计底雾与色料的消光，在场景深度处停止，再用深度引导上采样合成。 |

## 同一模拟步下的对照

下面四张图来自同一组 UE5 相机参数和模拟步。为单独观察雾场，采集时隐藏了角色网格并关闭角色互投和聚光灯阴影。角色运动仍驱动注入点。点击图片可查看原帧。

| 彩色尾流、光照和底雾 | 关闭彩色尾流 |
| --- | --- |
| ![雾中双路尾流](MistRun.png) | ![关闭尾流](Review/NoWake.png) |
| **关闭灯光对雾的照明** | **关闭底雾** |
| ![关闭雾中照明](Review/NoFogLighting.png) | ![关闭底雾](Review/NoMist.png) |

[弯道俯视](Review/Turn.png) · [侧面交叉光](Review/Beams.png) · [灯光测试](Review/CheckLamps.json) · [脚步测试](Review/CheckFootfall.json)

## 实际游戏循环

Intel UHD Graphics 770，Windows x64，SM5。下表为原双人场景的离屏交互测试，保留角色和阴影。关闭垂直同步和截图，通过 UE CSV Profiler 记录帧间隔，剔除启动帧。平均 FPS 用 1000 除以平均帧间隔（毫秒）计算。

| 配置 | 输出尺寸 | 尾流网格 | 帧数 | 平均 FPS | 帧时 P95 |
| --- | --- | --- | ---: | ---: | ---: |
| D3D11 标准 | 1280 × 720 | 240 × 96 × 28 | 540 | **34.96** | **31.65 ms** |
| D3D12 标准 | 1280 × 720 | 240 × 96 × 28 | 210 | 36.37 | 31.88 ms |
| D3D11 经济 | 1024 × 576 | 160 × 64 × 20 | 540 | 62.05 | 17.83 ms |
| D3D11 高画质 | 1280 × 720 | 336 × 136 × 40 | 255 | 23.70 | 47.73 ms |

经济档同时改变分辨率、网格与平流方式。不同档位的结果反映整体取舍。使用 Python 3.10 以上版本运行 `python verify_results.py`，可核对原始帧时间，以及新增或改动的 16 份源文件的哈希。无需安装 UE。

## 源码与运行条件

- **复用插件**　将 [FlowForge](FlowForgeLab/Plugins/FlowForge) 复制到自有 UE 5.6.1 项目的 Plugins 目录，启用插件后重新编译 Editor 目标。使用桌面 SM5 延迟渲染路径，具体设置见[插件说明](FlowForgeLab/Plugins/FlowForge/README.md)。
- **研究样例**　[工程源码](FlowForgeLab)包含场景逻辑、材质片段、着色器与[测量工具](FlowForgeLab/Tools/MistRun)。公开版不分发第三方人物、模板资产、引擎或打包程序。运行完整双人关卡需要自行准备有权使用的角色，适配骨骼、材质与资产路径。根目录启动脚本记录本次测试所用参数，依赖本地 Win64 包。
- **实现边界**　压力投影在二维网格上完成，体积示踪在三维网格上完成。垂直运动采用浮升和旋流近似。近地面色光使用浓度查表近似漫反射补光。
- **来源**　早期屏幕流体基于 Rainidle 的 [UEFluid2DSample](https://github.com/Rainidle/UEFluid2DSample/tree/7da7ad0e4acf38dc2a0190ff25022ce8879a7945)。项目保留[上游说明](FlowForgeLab/Upstream/README.md)及对应的 [MIT 许可](FlowForgeLab/Plugins/UEFluid2DSample/LICENSE)。
