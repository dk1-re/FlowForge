# 上游和开发范围

引用 [Rainidle/UEFluid2DSample](https://github.com/Rainidle/UEFluid2DSample/tree/7da7ad0e4acf38dc2a0190ff25022ce8879a7945)，固定于提交 `7da7ad0e4acf38dc2a0190ff25022ce8879a7945`。版权与许可原文位于 [Plugins/UEFluid2DSample/LICENSE](../Plugins/UEFluid2DSample/LICENSE)。1.1 到 1.6 表示本地实验里程碑。上游未发布这些本地版本。

## 可以分别验证的部分

| 来源 | 文件与功能 |
| --- | --- |
| 上游 | 屏幕流体求解器、RDG、全局着色器、Compute 与 Pixel 路径、运动与自定义深度注入、折射和调色。插件的 17 个非内容文件中有 12 个逐字节保留 |
| 此前 UE 5.6 预览 | 引擎头文件适配、角色与场景还原、六组预览场景、固定步进和截图。原项目的关卡不随本工程降级。旧镜头记录在 `Showcase.json`，保留作来源说明 |
| 屏幕路径增量 | 五个文件修改及新增 `ScreenPassTimer.h`，详见 [ScreenChanges.diff](ScreenChanges.diff)。包含引擎兼容、可选 60 Hz、Stencil 分组、染料限幅、清空、分段时间戳。关闭新增开关可在同一宿主中比较原有算法 |
| FlowForge | [独立插件](../Plugins/FlowForge/README.md) 从区域和输入接口、网格求解到体积积分与合成，使用自己的组件、渲染扩展和 HLSL。无 UEFluid2DSample 模块依赖 |
| 本次示例 | 长廊与日晷的程序几何、新镜头及参数、渲染诊断、脚部交互、性能实验和关卡生成器。模板人物、动画和引擎资源来自本机安装的 UE，由 Epic 及其许可方提供 |

`manifest.json` 列出原始版本 59 个文件的哈希。上游 Content 使用的引擎版本不同，源码只带插件的非内容文件及独立示例。可用同级旧输出里的 `UEFluid2DSample-7da7ad0-Upstream.zip` 校验。脚本默认只检查当前源码和原始包的文件哈希以及文本差异，不会改动文件。

```text
python Tools/AuditBase.py
python Tools/AuditBase.py <UEFluid2DSample-7da7ad0-Upstream.zip>
```

`Build.cs.5.6.txt` 保留之前预览的兼容配置。当前构建使用插件 Source 下的 Build.cs。原始 MIT 文本只说明上游部分的授权情况，工程中新写的部分没有自动追加新的发布许可。
