<p align="center"><b>演示视频：</b><a href="https://youtu.be/LwQSCOnUaLA">https://youtu.be/LwQSCOnUaLA</a></p>

<p align="center"><a href="README.md">English</a> | <a href="README.fr.md">Français</a> | <b>简体中文</b> | <a href="README.zh-Hant.md">繁體中文</a> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a></p>

<p align="center"><img src="logos/01.svg" alt="Open Nvmen" width="200"></p>

# Open Nvmen 圣灵引擎

Open Nvmen（圣灵引擎）是一款通用的开源 2D/3D 游戏引擎，用 C++20 从零写成，macOS 上的宿主层使用 Swift。

## 演示及其测试内容

上面的视频是 **Resonance**（`samples/resonance`），这是对整个引擎的第一次长时间测试。视频由引擎自己录制，在一台 Apple M4 Mac 上用 Metal 实时运行，分辨率 2500 x 1406 像素，各分钟的帧率在每秒 22 到 48 帧之间。**请戴上耳机**：声音会在你四周移动。视频收录了整部作品，从开场到最后一个音符，共十一分半钟。

你站在一座被水淹没的古罗马神庙废墟里，周围是八面巨鼓；其间你会十四次离开神庙，前往外面的世界。除了徽标和系统自带的字体，没有任何图片、模型或声音是从文件加载的：一切都由计算生成。

| 测试内容 | 在哪里能看到或听到 |
|---|---|
| **空间音频** | 鼓、合唱、火焰和雷声在听者周围各有位置，距离越远到达越晚，掠过时音高会变化，转头时听感也随之改变；火焰绕着神庙一处接一处燃起，声音也跟着绕行 |
| **代码生成的音乐** | 一份写定的乐谱，八个完整乐章，约 12,000 个发声事件，由合成的鼓、钟、合唱、圆号和弦乐演奏，实时混音 |
| **水** | 神庙的水池倒映着鼓、火焰和天空，雨点、水滴和鼓击都会在水面激起波纹；还有黄昏、正午、月光、风暴和黎明时的开阔海面 |
| **天空与光照** | 从夜晚到正午的太阳、月亮和云，两次黎明，以及在 95 至 330 km 高空卷曲飘移的北极光 |
| **陆地** | 22 km 范围的晨光群山、沙漠和草甸，越远越简化，四级级联太阳阴影覆盖其上 |
| **森林** | 八种树木，由种子逐枝生长而成，高度、宽度、倾斜和树龄各不相同，清晨翠绿，秋天金黄 |
| **火焰、风暴与太空** | 火焰、雨和闪电，以及一个带着流星从天空坠落的星系 |
| **粒子** | 文字和标题由余烬聚成，燃烧，然后随风散去 |
| **录制** | 引擎一边播放，一边自己写出 MP4，画面和声音同步录下 |

| | |
|---|---|
| <img src="doc/screenshots/resonance-temple.jpg" width="400" alt="神庙与其中的鼓和火焰"> | <img src="doc/screenshots/resonance-northern-lights.jpg" width="400" alt="夜色群峰上空的北极光"> |
| <img src="doc/screenshots/resonance-forest.jpg" width="400" alt="翠绿清晨的森林"> | <img src="doc/screenshots/resonance-autumn.jpg" width="400" alt="秋天的同一座山谷"> |
| <img src="doc/screenshots/resonance-falling-galaxy.jpg" width="400" alt="雨中，星系和流星坠向神庙"> | <img src="doc/screenshots/resonance-storm.jpg" width="400" alt="风暴海面上的闪电"> |
| <img src="doc/screenshots/resonance-moonlit-sea.jpg" width="400" alt="月光下的大海"> | <img src="doc/screenshots/resonance-dawn.jpg" width="400" alt="群山上的黎明"> |

验证情况：`nvmen.sample.resonance.sound` 在没有音频设备的情况下渲染整部作品，检查响度、每个乐章是否完整，以及声音是否随转头而变化。画面在 Metal 上由人眼评判。这个演示尚未在 OpenGL 上检查过，它的程序测试 `nvmen.sample.resonance.metal` 和 `.opengl` 也还没有运行过。想自己播放，请先构建引擎，再打开 `build/unsigned/Resonance.app`。

## Starfarer：群星之间的一小时

**Starfarer**（`samples/starfarer`）跟随一艘星际飞船航行一个多小时，途经 73 个真实存在的地点：从地球出发，飞越全部八大行星，穿过小行星带、柯伊伯带和奥尔特云，飞向其他恒星、星云、黑洞、银河系中心和其他星系，最后回到家园，迎来新的黎明。每到一处，屏幕上都会显示地名，飞船日志则记录航行的天数、年数或光年数。飞船及其日志均为虚构。画面为电影效果而设计，并非按真实比例。

- **镜头**像拍电影一样运动：从远处的一个光点开始，飞越船身，贴着云层和光环掠过，环绕飞船，落在后方，再回头望去。
- **飞船**在 Metal 上使用光线追踪：抛光的船板映出船身自己、行星、恒星和星系。`nvmen rays off` 可以关闭光线追踪作对比。
- **音乐**《The Long Light》由 60 条音轨的管弦乐团演奏。每件乐器都在演奏的同时实时合成，并在您周围的空间里有自己的位置。
- **音效**根据运动计算：引擎、岩石和雷声随速度、距离和方向变化，掠过时音高随之滑动。真实的太空是寂静的，而这是一部电影。

| | |
|---|---|
| <img src="doc/screenshots/starfarer-earth.jpg" width="400" alt="飞船掠过地球"> | <img src="doc/screenshots/starfarer-asteroids.jpg" width="400" alt="穿越小行星带"> |
| <img src="doc/screenshots/starfarer-saturn.jpg" width="400" alt="土星与土星环"> | <img src="doc/screenshots/starfarer-orion.jpg" width="400" alt="低飞掠过猎户座星云"> |
| <img src="doc/screenshots/starfarer-black-hole.jpg" width="400" alt="黑洞边缘"> | <img src="doc/screenshots/starfarer-galactic-centre.jpg" width="400" alt="银河系中心"> |
| <img src="doc/screenshots/starfarer-andromeda.jpg" width="400" alt="仙女座星系"> | <img src="doc/screenshots/starfarer-dawn.jpg" width="400" alt="新的黎明"> |

测试依据：`nvmen.sample.starfarer.metal` 和 `.opengl` 会运行程序，停在八个地点，检查画面、音乐的同步和镜头的运动；`nvmen.sample.starfarer.sound` 不经音频设备渲染音乐并进行测量。这些测试均已通过。目前还没有人用耳朵完整评判过这一小时的音乐。OpenGL 上不使用光线追踪。想自己播放，请先构建引擎，再打开 `build/unsigned/Starfarer.app`。

## Jurassic：一亿五千万年前的日出

**Jurassic**（`samples/jurassic`，新增：画面已逐张检查，但还没有人看过连续播放的效果）是一部三分半钟的自然影片。四种确实生活在同一时代、同一地区的恐龙，腕龙、剑龙、橡树龙和异特龙，穿行在河流平原上的针叶树、树蕨、苏铁和木贼之间。片中没有任何下载的模型或录音。

- **动物**全由代码生成：骨骼、肌肉、鳞状皮肤、牙齿和骨板。它们行走时每只脚都踏实地面，体型依据化石。
- **叫声**同样由计算得出，连螽斯的鸣声也依据一枚翅膀化石。片中没有鸟鸣：那时几乎还没有鸟。
- **音乐**《First Light》专为本片而写，由 Starfarer 所用的同一支 60 轨乐队实时演奏。猎手怒吼时，音乐归于寂静。

| | |
|---|---|
| <img src="doc/screenshots/jurassic-dawn.jpg" width="400" alt="日出时河上的薄雾"> | <img src="doc/screenshots/jurassic-brachiosaurus.jpg" width="400" alt="仰视腕龙"> |
| <img src="doc/screenshots/jurassic-stegosaurus.jpg" width="400" alt="剑龙和它的骨板"> | <img src="doc/screenshots/jurassic-herd.jpg" width="400" alt="水边的橡树龙"> |
| <img src="doc/screenshots/jurassic-eye.jpg" width="400" alt="异特龙的眼睛"> | <img src="doc/screenshots/jurassic-roar.jpg" width="400" alt="猎手怒吼"> |
| <img src="doc/screenshots/jurassic-flight.jpg" width="400" alt="兽群沿河奔逃"> | <img src="doc/screenshots/jurassic-morning.jpg" width="400" alt="巨兽走进晨光"> |

测试依据：`nvmen.sample.jurassic.valley` 检查动物的体型、落地的脚不滑动、动物之间互不穿过、镜头路线、叫声和音乐，已通过。检查画面的 `nvmen.sample.jurassic.metal` 和 `.opengl` 尚未运行。想自己播放，请先构建引擎，再打开 `build/unsigned/Jurassic.app`。

## 引擎包含什么

同一套代码库包含：

- **两个图形后端**：Metal 和 OpenGL 4.1，共用一套接口；另有一个 CPU 光线追踪器，每一张 GPU 画面都以它为基准进行核对。
- **实时渲染**：基于物理的着色，支持带纹理的表面（反照率、法线、ORM 和自发光贴图，mipmap 按 sRGB 正确生成，并使用各向异性过滤；贴图可用 ImageIO 加载，也可由代码计算，后者已有十二种材质）；由烘焙天空提供的基于图像的光照；点光源、聚光灯、矩形和圆盘光源，使用黑体色温，放入分簇光源网格；带 PCSS 柔和半影的四级级联太阳阴影；局部光源的聚光灯阴影和立方体阴影。Metal 与 OpenGL 上的结果一致（[doc/render.md](doc/render.md)）。
- **光线追踪**：光栅化、混合模式（追踪阴影、反射、折射和一次反弹的间接光）以及完整的路径追踪。引擎使用自己的层次包围盒（BVH），在 GPU 支持时使用 Metal 硬件光线追踪，并带有时空降噪器。任何 3D 场景都可以通过 `scene.tracing` 或 `light` 命令开启，Metal 和 OpenGL 均可：既可以得到太阳和灯具的软阴影、环境光遮蔽、带光照探针缓存的一次反弹间接光以及反射，全部在正常的一帧之内完成降噪；也可以得到整个场景的路径追踪画面。`nvmen.light.tracing` 以 CPU 结果为参考，检查追踪得到的阴影、遮蔽、渗色和反射，GPU 测试再拿两个后端与它对比；在最近一次运行中，CPU 测试和 OpenGL 测试通过，Metal 测试有两项检查失败（[doc/light.md](doc/light.md)）。
- **程序化世界与特效**：地形、风浪、水、云、大气和太空场景，还有熔岩、粒子、体积效果、闪电、热浪扭曲和星系合并，都由小型配方计算得出；此外还有北极光、坠落的星系、火焰、在水面打出圈圈涟漪的雨、由种子长成的八种树木，以及由余烬聚成的文字（[doc/effects.md](doc/effects.md)）。
- **粒子系统**：GPU 上的发射与回收；力场（吸引子、涡旋、旋度噪声、风体积、阻力）；随生命周期变化的颜色、大小和旋转；死亡和碰撞时触发的子发射器；与平面、球体、盒体、距离场和场景深度的碰撞；按深度排序、受光照并带自阴影的柔和烟雾；带运动模糊的火花；基于位置的流体与屏幕空间液面；N 体引力和群集行为。Metal 和 OpenGL 均支持。
- **物理**：带接触、摩擦和休眠的刚体；可由任意凸体组合的复合形状；带限位、驱动和摩擦的锥形扭转关节和六轴关节；可断裂并报告断裂力的关节；由动画骨架构建的布娃娃，既可瘫软，也可跟随动画；射线、形状投射和重叠查询，触发器以及胶囊体角色；在作业系统上并行求解物理岛，结果与单线程逐位一致；还可为刚体、接触点和关节绘制调试线（[doc/physics.md](doc/physics.md)）。
- **软体**：XPBD 布料，支持自碰撞、风和空气阻力；绳索；四面体果冻体。固定点和附着点与刚体双向耦合（[doc/physics.md](doc/physics.md)）。
- **2D 物理**：圆、胶囊和圆角多边形；可断裂的旋转、平移、焊接、距离和鼠标关节；休眠、传感器、射线投射和形状投射；以及能处理斜坡、台阶、平台和推动的 2D 角色（[doc/physics.md](doc/physics.md)）。
- **载具**：射线投射车轮，弹簧加阻尼悬架，防倾杆，带滑移和摩擦圆的魔术公式轮胎，制动与手刹，发动机扭矩曲线和自动变速箱。
- **动画**：骨架、动画片段、混合与分层、状态机、反向动力学和蒙皮（[doc/animation.md](doc/animation.md)）。
- **导航**：转向行为；由三角形和高度场构建的导航网格（体素化，按坡度、台阶和净空高度过滤，按代理半径腐蚀，划分单调区域，生成凸多边形），分块存储，可在运行时围绕障碍物重建分块，并有用于跳跃、梯子和门的网格外链接；网格上的路径查询：带区域代价的 A*、可穿过网格外链接的漏斗路径、射线投射、最近点以及沿墙滑动；人群代理，带路径走廊、互惠速度障碍避让、分离，以及网格外的跳跃、梯子和门；栅格寻路，包括 A*、跳点搜索、视线检测、平滑和流场，另有路点图（[doc/navigation.md](doc/navigation.md)）。
- **AI**：行为树（带记忆和响应式的序列与选择节点、并行节点、装饰节点、黑板）、带响应曲线的效用选择以及状态机，全部可从 JSON 加载（[doc/navigation.md](doc/navigation.md)）。
- **空间中的声音**：声音可跟随节点、实体、光源、粒子发射器或摄像机，无需编写游戏代码；按声速计算距离延迟，并由延迟产生多普勒效应；空气吸收、衰减曲线和声锥；面向耳机、经计算得到的双耳渲染；线、面和路径声源（河流、雨、闪电）；房间的早期反射，以及由物理射线得出的遮挡；雷声根据每道闪电的通道合成（[doc/audio.md](doc/audio.md)）。
- **合成式空间音频**：带总线和效果器的混音器、同时发声数限制、支持交叉淡变的流式音乐、3D 定位声音、遮挡和混响区。示例的声音都由代码计算。实测的演奏可以根据其立体声频谱离线重建（`src/audio/spectral.hpp`）（[doc/audio.md](doc/audio.md)）。
- **大型场景**：地形分块，越远越粗；成千上万的植物或石头以实例化方式绘制，远处使用更简单的形状；在 Metal 上，还会只绘制每个视图和每张阴影贴图看得到的那些组（[doc/effects.md](doc/effects.md)）。
- **录制**：任何程序都能把自己录成 MP4，HEVC 画面采用窗口自身的像素尺寸，并带有最终混音（[doc/control.md](doc/control.md)）。
- **场景与资源**：实体、组件、变换层级、预制体、关卡流式加载，以及一个自带 JSON 解析器的 glTF 2.0 读取器（[doc/scene.md](doc/scene.md)、[doc/assets.md](doc/assets.md)）。
- **通过本地套接字控制**：每个程序都可以用 `nvmen` 命令行工具驱动、查看状态和截图。测试正是这样操作每一个示例和游戏的（[doc/control.md](doc/control.md)）。

没有一样是借来的。Open Nvmen 只使用标准 C++20、平台自带的系统框架，以及为本项目编写的代码。多媒体解码由 nxmpeg 提供，它是本项目的配套框架，以 git 子模块的形式包含在内。所有示例都不存放网格、纹理或声音文件：每个形状、每张图、每个声音都在程序启动时计算出来。

## 构建

Open Nvmen 只用 CMake 即可构建。需要 CMake 3.25 和支持 C++20 的编译器，在 macOS 上还需要带 Swift 5.9 或更高版本的 Xcode。macOS 是首个支持的平台；Windows 和 Linux 之后将遵循同一套接口。克隆时请加上 `--recursive`，或在已有的克隆中运行 `git submodule update --init`，以确保 `submodules/nxmpeg` 存在。然后执行：

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

| 预设 | 作用 |
|---|---|
| `cmake --preset default` | 在 `build/artifacts` 中配置 Xcode 构建 |
| `cmake --build --preset default` | 构建 Release 配置 |
| `cmake --build --preset debug` | 构建 Debug 配置 |
| `ctest --preset default` | 运行 Release 构建的全部单元测试、画面测试和程序测试 |

示例和 `nvmen` 工具放在 `build/unsigned` 中（可用缓存变量 `NVMEN_RUNNABLE_DIRECTORY` 更改位置）。Open Nvmen 也可以通过 `add_subdirectory` 在其他项目中构建。

程序测试会打开真实的窗口。每个示例都会在 Metal 和 OpenGL 上分别启动，并通过其控制套接字进行驱动和检查。

## 示例

每个示例都是实时运行的窗口程序：每一帧都重新模拟、重新绘制。默认使用 Metal 启动，加上 `--graphics opengl` 则使用 OpenGL。下面的图片是程序测试用 `nvmen screenshot` 截取的，左边是 Metal，右边是 OpenGL，两个后端的场景都暂停在同一时刻；Resonance 的图片在本页顶部。

每个示例播放的声音都在启动时计算，没有任何录音。环境声是无尽延续的，而不是循环播放：随机片段在缓慢的随机起伏中交叉淡变，每种鸣叫都有 8 到 12 个变体。在 3D 示例（ocean、lake、mountains、volcano、alien-star、battle-station、machine-world 和 star-battle）中，按住左键拖动可让摄像机环绕其注视的目标，同时继续沿原路径前进。滚动或双指捏合可缩放，点击右键重置视角。`nvmen view` 报告当前转角，`nvmen view reset` 将其重置。声音有自己的测试，均已通过。

| 示例 | Metal | OpenGL |
|---|---|---|
| **ocean**（`samples/ocean`，Ocean.app）：一支文艺复兴时期的船队（两艘盖伦帆船、一艘克拉克帆船和一艘卡拉维尔帆船，全部由代码构建）航行在多种尺度的风浪上。船只随涌浪俯仰、横摇，海面有生成又消散的泡沫、粼粼日光、飘动的云和移动的太阳<br>*声音*：海浪和风；每艘船都带着自己的船首破浪声和船体吱嘎声一同移动；摄像机上方有海鸥 | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl.png" width="400"> |
| **mountains**（`samples/mountains`，Mountains.app）：绵延 22 km 的雪山，太阳走过一整天，云朵飘动，云影随之移动，还有薄雾，镜头缓缓飞过山谷<br>*声音*：两层风声按海拔混合，山脊上有阵风；接近地面时能听到山谷溪流；远处有猛禽的鸣叫 | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl.png" width="400"> |
| **lake**（`samples/lake`，Lake.app）：山间湖泊倒映着群峰和云，水面有涟漪、阵风和打出圈圈波纹的阵雨，一艘系泊的划艇随水漂荡<br>*声音*：轻拍的湖水、鸟鸣和微风，永远不会以同样的方式重复两次；阵雨经过时，计算生成的雨声渐强，鸟儿安静下来；小艇在水面上拍打、磕碰，声音随它漂移 | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl.png" width="400"> |
| **volcano**（`samples/volcano`，Volcano.app）：黄昏中的火山岛。熔岩沿五条沟道流入大海，与海水相遇处蒸汽升腾。3,500 颗火花组成的喷泉、熔岩弹和 5,000 粒飘散的余烬升入被照亮的火山灰柱，灰柱内部电光闪动，火山口和熔岩流上方热浪扭曲，镜头缓慢环绕这一切<br>*声音*：低沉的轰鸣和风声；火山口熔岩翻泡，熔岩流沿途噼啪作响；雷声从每道闪电的位置传来，按 343 m/s 的声速随距离延迟；火山口传出喷发的爆响 | <img src="doc/screenshots/volcano-metal.png" width="400"> | <img src="doc/screenshots/volcano-opengl.png" width="400"> |
| **storm**（`samples/storm`，Storm.app）：一场雷暴掠过下雨的平原，听者位于池塘岸边。每次闪击都从内部照亮雷雨云；雷声由那道闪电的通道生成，经过声音传播所需的时间后，先从闪电离听者最近的一点传来，再沿着闪电滚滚而过。它的测试已通过，会对照每道闪电检查雷声的延迟、方位和移动 | *截图待补* | *截图待补* |
| **particles**（`samples/particles`，Particles.app，开发中：可以运行，部分检查仍未通过）：带持久状态的 GPU 粒子系统。砂轮火花从钢墙上弹开，撞击时溅出更小的火花；受光照并带自阴影的烟雾和余烬从火桶中升起；溃坝的水在水槽中归于平静，并绘制成有折射的液面；由 200,000 粒尘埃组成的沙尘暴随风旋卷而过 | *截图待补* | *截图待补* |
| **alien-star**（`samples/alien-star`，AlienStar.app）：一颗表面脉动的橙色恒星，带有日冕和七道等离子体日珥；一颗带条纹和光环的气态巨行星及其岩质卫星；由十二部分组成的小行星带；以及带泛光和镜头光晕的星云与星空<br>*声音*：低沉的嗡鸣；靠近恒星时增强的等离子体轰鸣；带环巨行星移动时发出的低吟；宁静的太空音乐 | <img src="doc/screenshots/alien-star-metal.png" width="400"> | <img src="doc/screenshots/alien-star-opengl.png" width="400"> |
| **battle-station**（`samples/battle-station`，BattleStation.app）：一座月球大小、外壳布满机械结构的空间站，有赤道沟槽、经线肋梁和数千个表面方块，极冠上的透镜、核心和等离子光束在充能时脉动。巡逻舰环绕着它飞行，背后是一颗带大气层的行星。摄像机俯冲进沟槽，沿一条肋梁疾驰，再翻越极点<br>*声音*：太空低鸣；随光束 30 秒充能过程升高的反应堆啸叫；十艘巡逻舰的引擎声；宁静的太空音乐 | <img src="doc/screenshots/battle-station-metal.png" width="400"> | <img src="doc/screenshots/battle-station-opengl.png" width="400"> |
| **machine-world**（`samples/machine-world`，MachineWorld.app）：一颗由机械构成、包裹着大气层的行星，两分钟自转一昼夜。上面有塔楼林立的城市、发光的接缝、转动的齿轮、滑动的板块和活塞、管道和信标灯，还有一颗环绕它的卫星。飞行从轨道开始，下降到塔楼之间，再爬升离去，细节随高度变化逐渐显现<br>*声音*：工厂般的嗡鸣随高度上升而减弱，高空的气流声随之增强；巨轮在原地碾磨；宁静的太空音乐 | <img src="doc/screenshots/machine-world-metal.png" width="400"> | <img src="doc/screenshots/machine-world-opengl.png" width="400"> |
| **star-battle**（`samples/star-battle`，StarBattle.app）：两支舰队各有 16 架战斗机和带护盾的主力舰，在一颗行星上空交战。战斗机先编队飞行，再按转向行为追击、规避和穿插，瞄准时计算提前量。能量弹用射线检测判定命中，护盾在被击中处泛起涟漪，战斗机炸成碎片后会再次出击。镜头在追逐、越肩、环绕和主力舰视角之间切换<br>*声音*：战斗机的射击声和炮塔的轰响从开火位置传来；爆炸声位于爆炸处；最近四架战斗机的引擎音高随速度变化；主力舰低声轰鸣；动作音乐 | <img src="doc/screenshots/star-battle-metal.png" width="400"> | <img src="doc/screenshots/star-battle-opengl.png" width="400"> |
| **collision**（`samples/collision`，Collision.app，开发中：可以运行，部分检查仍未通过）：两个旋涡星系彼此掠过，甩出潮汐尾和星桥，最终合并。它们的 150 万颗恒星作为测试粒子在 GPU 上模拟，受彼此的暗晕、核球和星系盘作用。年老的黄色恒星和年轻的蓝色恒星、粉色的恒星形成区、尘埃带，以及带泛光的 HDR 核球，衬着布满遥远星系的星空。用鼠标拖动一个星系可以移动它，其中的恒星按动力学跟随；在空白处拖动可环绕视角，滚动可缩放，按 R 重新开始。它响应 `merger` 和 `audio` 命令<br>*声音*：星系之下是低沉的嗡鸣和隆隆声，另有一层带音高的声浪，音量和音高随合并的潮汐应力上升，因此星系相互撕扯时声音逐渐增强，残余星系趋于稳定时声音随之平复 | <img src="doc/screenshots/collision-metal.png" width="400"> | <img src="doc/screenshots/collision-opengl.png" width="400"> |
| **palace**（`samples/palace`，Palace.app）：光线追踪的古罗马中庭，有带凹槽的科林斯柱、屋顶开口下水波荡漾的雨水池、湿壁画墙面、大理石地面、火光摇曳的青铜火盆，拱门外是柏树。摄像机行走时，太阳划过天空。用 `light mode` 可在光栅化、混合模式和路径追踪之间切换；图片为混合模式<br>*声音*：雨水池的水声、花园里的鸟鸣、噼啪作响的火盆、微风和一段平静的主题音乐 | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="400"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="400"> |
| **pharaoh**（`samples/pharaoh`，Pharaoh.app）：光线追踪的古埃及神庙。室外，午后的斜阳中立着带浮雕饰带的塔门、巨像和方尖碑，还有摇曳的棕榈和行走的人物。随后摄像机上行进入多柱厅，里面有纸莎草柱、星空天花板、莲花池和镀金王座，由油灯和屋顶缝隙射入的光柱照亮。图片为光栅化模式下的神庙外景<br>*声音*：沙漠的风、油灯、莲花池，以及一段弗里吉亚属调式的主题音乐 | <img src="doc/screenshots/pharaoh-metal.png" width="400"> | <img src="doc/screenshots/pharaoh-opengl.png" width="400"> |
| **resonance**（`samples/resonance`，Resonance.app）：以十一分钟组曲呈现的空间音频，专为耳机制作。听者站在一座被水淹没的圆形神庙废墟中，四面都向天空敞开，周围是八面巨鼓、悬挂的火焰灯、一圈火焰和楼廊上的合唱团；其间十四次离开神庙：走到北极光下，掠过黄昏的大海，穿过翠绿的清晨，沿着晨光温暖的山脊，飞越沙漠，顺着烽火山谷而下，掠过正午的海和月下的海，穿过秋日傍晚，经过初阳下的赤褐群峰，穿越海上风暴，进入黎明，掠过清晨的海，最后在日出的霞光中越过平静的水面。风暴中，一个星系在神庙残破的穹顶后方从天空坠落。开场文字和乐章标题由余烬聚成，随后又被吹散。八个乐章分别是 Fire（火）、Drums（鼓）、Beacons（烽火）、Oath（誓言）、Bells（钟）、Storm（风暴）、Dawn（黎明）和 Grace（恩典），每个乐章都会推向高潮，并在下一乐章开始前结束。全曲只有两段下雨，终段则归于平静：风暴已过，曙光泛起，合唱团把作品唱到终点。拖动鼠标转头时，声音也随之转动。开场以罗马大写体显示引擎的名字，提示戴上耳机，然后倒计时。每次从头运行都会录制成 MP4，存入“下载”文件夹，采用窗口自身的像素尺寸并带有声音；`--record off` 可关闭录制<br>*声音*：全部为合成：鼓、钟、合唱、圆号、弦乐、火、水、风和雷，通过延迟、多普勒、头部相关滤波和厅堂混响置于空间之中 | <img src="doc/screenshots/resonance-temple.jpg" width="400"> | *尚未检查* |
| **starfarer**（`samples/starfarer`，Starfarer.app）：一艘星际飞船一个多小时的航程，途经 73 个地点，从地球到仙女座星系再返回，由运动的镜头拍摄；详见上文。可用 `voyage` 和 `rays` 命令控制<br>*声音：* 实时合成的 60 轨管弦乐团，以及根据速度、距离和方向计算的引擎、岩石和雷声 | <img src="doc/screenshots/starfarer-andromeda.jpg" width="400"> | <img src="doc/screenshots/starfarer-opengl.jpg" width="400"> |
| **jurassic**（`samples/jurassic`，Jurassic.app，新增：尚未观看连续播放的效果）：日出时分的河流平原上，四种共十六只恐龙，由十五个镜头拍成；详见上文。可用 `valley` 命令控制<br>*声音：*实时合成的 60 轨配乐、计算生成的动物叫声、随体重变化的脚步声、螽斯和河水 | <img src="doc/screenshots/jurassic-herd.jpg" width="400"> | *截图待补* |
| **soundscape**（`samples/soundscape`，Soundscape.app）：空间音频。一个合成的持续音带着多普勒效应环绕听者，经过墙后时被遮挡；在混响区中，风铃每四秒响一次，衬着计算生成的风声和音乐总线上计算生成的主题音乐；电平表显示每条总线。它响应 `audio` 和 `scene` 命令，其测试会检查每条总线的电平表 | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello**（`samples/hello`，Hello.app）：最小的程序，一幅由两个三角形组成的 2D 画面<br>*声音*：一段平静的主题音乐和一声铃响 | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

### 光线追踪

palace 和 pharaoh 示例用三种方式绘制同一场景，通过 `nvmen light mode` 选择：raster（光栅化，只取首次命中，无阴影）、hybrid（混合模式，追踪阴影、反射和一次反弹，经过降噪）和 path（完整的路径追踪，逐帧收敛）。

| | 光栅化 | 混合 | 路径追踪 |
|---|---|---|---|
| palace，Metal | <img src="doc/screenshots/light-palace-raster-metal.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-palace-path-metal.png" width="260"> |
| palace，OpenGL | <img src="doc/screenshots/light-palace-raster-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-path-opengl.png" width="260"> |
| pharaoh 大厅，Metal | <img src="doc/screenshots/light-pharaoh-hall-raster-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-path-metal.png" width="260"> |
| pharaoh 室外，Metal | <img src="doc/screenshots/pharaoh-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-path-metal.png" width="260"> |

每个窗口的左上角都会显示帧率。`nvmen overlay off` 可将其隐藏，截图中则从不出现。

以下是 60 Hz 显示器上的实时帧率，由 `nvmen status` 读取（`fps` 和 `gpu_ms`），测试机为一台同时还在运行其他任务的 Apple M4 Mac。Resonance 于 2026 年 12 月 24 日在 1250x703 点（2500x1406 像素）下测得，Starfarer 于 2026 年 12 月 29 日在 960x540 点（1920x1080 像素）下测得，当时另有两个程序在使用同一块图形芯片，其余于 2026 年 12 月 23 日在 1280x720 点下测得：

| 示例 | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps，GPU 7.5 至 11.5 ms | 58 至 60 fps，GPU 11 至 13 ms |
| mountains | 60 fps，GPU 7 至 10 ms | 59 至 60 fps，GPU 10 至 11.5 ms |
| lake | 60 fps，GPU 3.5 至 13 ms | 60 fps，GPU 10.5 至 12.5 ms |
| hello | 60 fps，GPU 0.3 ms | 60 fps，GPU 0.2 ms |
| resonance，海面上 | 60 fps，GPU 14 至 15 ms | 未测量 |
| resonance，陆地上 | 26 至 47 fps，GPU 14 至 36 ms | 未测量 |
| resonance，神庙内 | 24 至 32 fps，GPU 26 至 49 ms | 未测量 |
| starfarer | 26 至 60 fps，GPU 14 至 40 ms | 未测量 |

## 游戏

这些演示游戏展示引擎在一个完整游戏中能做到什么：玩法、物理、特效和合成声音融为一体。与示例一样，它们显示和播放的一切都由计算生成。

| 游戏 | 操作 | Metal | OpenGL |
|---|---|---|---|
| <img src="games/saltmere/icon.svg" width="48" align="left"> **Saltmere**（`games/saltmere`，Saltmere.app，开发中：最新版本尚未运行过）：第三人称海岛游戏。主角是一名徒步者（蒙皮角色，带脚部反向动力学和物理角色控制器），在 700 m 的程序化岛屿上漫游，要在日落前收集十个玻璃渔浮，并点亮山顶的烽火。岛屿四周是带岸边泡沫的风浪海面，太阳从午后移向黄昏，入夜后有星星，还有火焰、烟雾和余烬粒子。海岸有带纹理的沙地、草皮和开裂、长满地衣的岩石，点缀着草丛和海滩卵石；徒步者穿着有褶皱的防撕裂布料。所有声音都由计算生成：最近海岸的浪声，随海拔增强的风，白天的鸟和黄昏的蟋蟀，踩在沙、草、岩石或水上的脚步声，玻璃的叮当声和自适应音乐。它响应 `game`、`game start` 以及 `game demo on` 或 `off` | W、A、S、D 移动；Shift 奔跑；空格跳跃；回车开始；方向键转动和俯仰摄像机；P 暂停。拖动可环绕摄像机，滚动或双指捏合可缩放 | <img src="doc/screenshots/saltmere-metal.png" width="300"> | <img src="doc/screenshots/saltmere-opengl.png" width="300"> |
| <img src="games/dustline/icon.svg" width="48" align="left"> **Dustline**（`games/dustline`，Dustline.app，开发中：可以运行，部分检查仍未通过）：砂石路拉力赛段。驾驶一辆四驱掀背车，在六分钟倒计时内绕旧石灰石采石场跑两圈，车辆基于射线投射载具（悬架、轮胎滑移、六速变速箱）。草捆、油桶、托盘和木栅栏都是由可断裂关节连接的刚体，撞倒它们可以得分。尘土、飞溅的砂石、火花和木屑是 GPU 粒子。引擎声、变速箱啸叫、砂石声和撞击声均为合成 | W 踩油门；S 刹车和倒车；A 和 D 转向；空格为手刹；R 复位车辆；C 切换摄像机；回车开始；P 暂停。拖动可环绕摄像机，滚动可缩放 | *截图待补* | *截图待补* |
| <img src="games/farlight/icon.svg" width="48" align="left"> **Farlight**（`games/farlight`，Farlight.app，开发中：可以运行，部分检查仍未通过）：太空战斗。你要守卫海洋行星上空一座旋转的环形空间站，抵御五波敌人，其中有突袭小艇（skiff）和发射导弹的长矛机（lancer）。敌机的飞行由导航模块的转向行为驱动；残骸碎裂成刚体，在零重力中从环形站上弹开；爆炸由 GPU 火焰、烟雾和火花构成，每次爆炸带一个点光源。所有声音都是合成的，并置于空间之中。阴影为光栅化，不是光线追踪 | 方向键控制俯仰和偏航；A 和 D 横滚；W 和 S 调节油门；空格发射机炮；X 发射导弹；Z 选择下一个目标；C 切换视角；回车开始；P 暂停。拖动可环绕摄像机，滚动可缩放 | *截图待补* | *截图待补* |
| <img src="games/tidewick/icon.svg" width="48" align="left"> **Tidewick**（`games/tidewick`，Tidewick.app，开发中：可以运行，部分检查仍未通过）：风雨之夜，一名点灯人穿行于被雨水浸透的港口小镇，历经五个夜晚：The Quay（码头）、The Slate Roofs（石板屋顶）、The Cannery（罐头厂）、The Cliff Stair（悬崖阶梯）和 The Lighthouse（灯塔）。他有滑翔外套、抓钩绳和能照出隐藏之物的提灯。煤气灯是检查点，油瓶用来得分（每 100 个奖励一条命），一路上有滨蟹、会跃起的水沟鳗、铁制的潜水钟步行者和灯蛾拦路，最后是 Boss Dredgemaw，要踩踏它卡住的爪子四次。所有美术、音乐和声音都由代码计算；唯一的文件是它的图标。它的测试是 `nvmen.game.tidewick.metal` 和 `.opengl` | 方向键或 A 和 D 移动；空格或 Z 跳跃，在空中按住可滑翔；Shift 奔跑；X 或 C 抛出抓钩，上方向键或 W 收绳，下方向键或 S 放绳，跳跃则松开；P 或 Esc 暂停；回车确认；也可用手柄摇杆移动。游戏中点击左键朝指针方向抛出抓钩，或松开抓钩；菜单中悬停为选中，点击为确定 | *截图待补* | *截图待补* |
| <img src="games/platformer/icon.svg" width="48" align="left"> **Sorrel**（`games/platformer`，Platformer.app，开发中：可以运行，部分检查仍未通过）：一只红狐狸的回家之旅，共四关，穿过黄昏的森林、水晶洞穴、山间溪流和火把照亮的遗迹，尽头有一头野猪；有路线地图、检查点、结局和制作人员名单。所有画面和声音都由代码生成 | 左右方向键或 A 和 D 移动；Shift 或 X 奔跑；空格、上方向键、W 或 Z 跳跃；Esc 或 P 暂停；R 重新开始。可用鼠标点击标题、地图、暂停和制作人员名单界面上的按钮 | *截图待补* | *截图待补* |

`games/` 下每增加一款新游戏，都会在这里列出操作方式和截图。

## 从命令行驱动程序

每个用 Open Nvmen 构建的程序都会监听一个以其会话命名的本地 Unix 套接字，`nvmen` 工具通过它与程序通信。请求是一行文本，应答是一行 JSON。所有程序都响应 `status`、`screenshot`、`pixel`、`resize`、`key` 和 `quit`。场景程序还响应 `pause`、`resume`、`time`、`step`、`camera`、`sun` 和 `features`，画布程序响应 `pause`、`resume`、`time` 和 `step`，光线追踪示例响应 `light`。

```
build/unsigned/Ocean.app/Contents/MacOS/Ocean --session demo --graphics opengl &
build/unsigned/nvmen --session demo status
build/unsigned/nvmen --session demo pause
build/unsigned/nvmen --session demo screenshot ocean.png
build/unsigned/nvmen --session demo quit
```

程序接受 `--session NAME`、`--graphics metal|opengl`、`--size WIDTHxHEIGHT`、`--resolution points|retina` 和 `--render-scale full|adaptive`。命令、选项和应答的说明见 [doc/control.md](doc/control.md)。

## 目录结构

```
CMakeLists.txt      构建定义（独立构建或通过 add_subdirectory）
CMakePresets.json   配置、构建和测试的预设
src/                引擎本体，每个模块一个文件夹
samples/            展示并测试引擎的小程序
games/              演示游戏，各有自己的图标
tests/              单元测试、画面测试和程序测试
doc/                设计文档、指南和截图
logos/              引擎徽标，单独存放；罗马碑刻大写体的引擎名称是另一个文件
scripts/macos/      deploy.sh，为构建好的应用签名并打包（cmake 目标 nvmen_sign 和 nvmen_deploy）
submodules/nxmpeg   音频解码所用的多媒体框架
```

## 文档（英文）

| 文档 | 内容 |
|---|---|
| [architecture.md](doc/architecture.md) | 整体设计：模块、依赖、规则、测试和构建顺序 |
| [core.md](doc/core.md) | 内存、作业、容器、名称、数值、日志、反射、序列化、文件和时间 |
| [scene.md](doc/scene.md) | 实体、组件、变换、摄像机、光源、预制体、流式加载和场景格式 |
| [render.md](doc/render.md) | 实时着色、纹理、光源、光源网格和阴影 |
| [text.md](doc/text.md) | 矢量字体：读取轮廓、任意大小的文字、文本行 |
| [assets.md](doc/assets.md) | glTF 2.0 读取器和网格预处理 |
| [animation.md](doc/animation.md) | 动画片段、姿势、混合、状态机、反向动力学和蒙皮 |
| [physics.md](doc/physics.md) | 刚体、碰撞、关节、查询、触发器、角色、布娃娃和载具 |
| [navigation.md](doc/navigation.md) | 转向、导航网格、路径查询、人群、栅格搜索和决策 |
| [light.md](doc/light.md) | 光线追踪、路径追踪、降噪器，以及 palace 和 pharaoh 示例 |
| [effects.md](doc/effects.md) | 由配方计算的自然现象、文字、树木和粒子系统 |
| [audio.md](doc/audio.md) | 混音器、声音、音乐、空间与双耳声音、混响，以及 Resonance 的乐谱 |
| [control.md](doc/control.md) | 会话、控制套接字、全部命令、录制和 `nvmen` 工具 |

## 许可证

MIT。见 [LICENSE](LICENSE)。
