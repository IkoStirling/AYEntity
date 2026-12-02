# AYEntity Design

## Generic 3D world interaction (2026-10-27)

`WorldInteraction3D` is an optional PhysicsIntegration protocol over a borrowed
World and `IPhysicsQuery`. The game supplies a fresh actor ray and reach, maps
the hit body to a Spatial Entity with a matching RigidBody, and returns up to
16 unique nonzero authored action IDs. The nearest non-offering solid blocks
objects behind it. Activation requeries focus and offers, compares versioned
Entity and persistent object identity plus body/collider, then calls permission
and failure-atomic commit. A nonzero request ID is passed through; the host
must deduplicate it durably if commands may be retried. Neither focus nor a
success receipt is a savegame or event record. The host owns callback lifetimes
and invokes this protocol on the World/Sim owner thread.

## Managed rigid puppet layer assembly (2026-10-27)

`ParametricSpriteAssembly2D` is an optional World-facing owner for a validated
rigid-only AY2D Rig; mesh layers are rejected. It creates one root plus a stable Sprite/Transform Entity per layer,
sets root ownership independently of Spatial KeepLocal parentage, and applies
poses only after validating the complete live topology. It stores versioned
Entity handles, so a destroyed/reused World ID does not become an unrelated
avatar layer. The host keeps the Rig and GPU texture leases and calls explicit
destroy before World shutdown; this class does not own Renderer resources or
deforming mesh presentation.

## Scene decal extraction (2026-10-27)

`SceneDecalComponent` lives in the optional RenderIntegration module and is
Scene-serializable. Numeric ranges and portable relative texture paths are
validated at serialization; direct invalid writes are skipped by extraction.
The owned extraction snapshot selects at most 16 valid projectors by priority
then persistent Entity identity, after connected-space region filtering. It
rejects nonorthogonal, mirrored or singular world matrices because the
Renderer's tangent-space projection assumes a positive orthogonal basis.

RenderSystem resolves optional sRGB albedo and linear normal maps in the
current Renderer resource context, then owns the main Deferred decal state
while Scene decals exist. It clears that state after removal and when its
matching Renderer context is destroyed. Camera viewport batches currently
use Forward rendering, so their scene extraction does not publish projectors
to the global Deferred state. Texture failure skips that projector. The host
must not concurrently write the Renderer advanced decal state while Scene
decals own it.

## Parametric Sprite presentation adapter (2026-10-26)

`presentParametricSpriteLayer2D` is an optional boundary from AY2D's owned
parameter pose to the standard Sprite Entity render path. It validates the
layer index and finite positive pose before mutation, then writes immediate
local Transform pose/scale and Sprite texture, UV, alpha and order. Z position,
RGB tint and the Entity hierarchy are retained. The game/host owns one Entity
per layer and links their parents; no separate rendering lane or GPU mesh
resource is introduced. The presenter does not create a native tracking source.
It validates an optional rig-selected texture variant before any Transform or
Sprite mutation, then changes the texture and UV together with the local pose.

## 2026-10-26 — 座位租约与驾驶归属

`SeatRegistry` 借用单个 World，仅接受当前代次的 Spatial EntityHandle。
最多 512 个槽位，同一载具只允许一个 Driver 槽。成功 `board` 分配单调租约
序号；`move` 在同车两槽间直接转移并使旧序号失效；`leave` 验证完整租约，
因此同 ID 槽位的旧操作不能撤销新乘员。每个乘员在本 Registry 内只能占一席。
`driver` 和 `controlTarget` 总是复核当前 World 代次，实体销毁后立即返回
空驾驶归属或角色自身。`pruneStale` 移除失效载具及乘员记录，并把载具销毁
时仍存活的乘员租约返回给游戏处理物理脱离。

座位定义和状态不进入 Scene 组件序列化；`capturePersistent` 使用宿主稳定
对象 ID 记录座位角色、局部锚点和占用，并按 ID/槽位规范排序。恢复时宿主
先恢复 World 实体，再让 `restorePersistent` 解析新句柄；整表检查代次、
重复座位/驾驶者/乘员、锚点和 ID 映射，成功后一次替换并为占用分配新租约序号。
载具和乘员使用同一套双向身份映射。失败保留原座位表，即使在同一 World 重建注册表，
恢复后也不会重新分配旧租约。存档容器与网络复制仍
由宿主提供。实体层级、刚体、角色控制器和输入动作的实际切换属于
宿主固定步边界，不由 Registry 在 World 中隐式修改。

锚点是随座位定义存在的载具局部位置和旋转，空座时才可改，验证有限值并
归一化旋转。`seatWorldPose` 先验租约再采样载具完整世界矩阵：位置保留载具
非均匀缩放，朝向由无缩放世界旋转与局部锚点旋转组合。`applyPresentationPose`
仅为表现层写入，通过 Entity 的 `setWorldPose` 转换已有父节点坐标；动态刚体
及 Sim/DetSim 权威角色拒绝写入。游戏控制调用时机、物理接管与离座姿态。

## 2026-10-23 — 连接空间图与传送门

World 持有 `ConnectedSpaces`，区域与有方向门均用稳定非零 ID。门的入口/出口是单位四元数
与位置定义的刚体框架，矩形半宽/半高限定穿越；空间映射为
`exit * yaw(π) * inverse(entrance)`。移动、相机与射线共享 `mapPose/mapVector`，
避免为不同系统分别写一套门变换。图在 World 静止边界修改，返回的门指针不跨修改保留。
跨门移动与射线以最近门、稳定 ID 打破同深度平局，并有显式 hop 预算。

Spatial Entity 的区域是固有属性；零表示旧版未分区世界，子节点可继承空间父区域。
跨区域父子挂接不作为可支持的拓扑关系；区域设置与层级编辑应在静止边界协调。
World 的图在区域仍被 Spatial Entity 直接引用或继承时拒绝 `removeRegion`，区域和门户均保留。
复制出的独立拓扑按它自己的区域和门户处理删除。
`moveSpatialEntityAcrossSpaces` 只允许根实体和非物理权威运动，拒绝物理权威刚体；
实体与速度仅在成功时变更。物理适配器用每区域 `IPhysicsQuery` 和层掩码隔离命中，
不假定所有区域可由一个未过滤的 Jolt World 正确表达。
物理权威根实体迁移以最新完成的 `BodyTransform` 为起点，`travel` 计算全部 hop；
旋转差同样映射角速度。区域路由解析器给出目标 Jolt object layer 和 collide mask，
`transferRigidbody` 单次入队后才更新 Entity 归属/展示位姿。调用应位于固定步边界，
且该身体在提交前不能排队销毁。共享世界最多32个独立物理层；跨门路径是传送，
不对入口连续扫掠碰撞。
未配置区域路由的旧零区域继续使用 layer0/全掩码；非零区域必须先提供路由表。

2026-10-23 区域物理路由闭环：`SpacePhysicsRoutes` 在共享世界中把非零区域映射到
唯一的 16..31 层与单 bit 掩码，0..15 层保留给普通物理用途。桥借用路由表，在新身体描述符写入
来源层/掩码；已绑定身体改变有效区域时，以 `SetRigidbodyRoute3D` 单命令改绑静态、
运动学或动态身体。缺少路由时拒绝新建分区身体；删除或重配仍在用的路由前，Host
必须先迁移/移除相关物理对象，避免既有物体继续保留旧过滤状态。实体、迁移、区域
查询使用同一张表的解析器；表的生命周期由 Host 管理。
游戏拥有的 3D 胶囊角色由桥按来源区域创建。角色迁移以最新快照和计划位移调用
`travel`，在一条队列命令里改脚点、线速度、上方向与两侧过滤；入队成功后才更新
Entity。Jolt 先设置用户层数据及过滤，再改姿态/速度并刷新角色接触。迁移后的
水平输入基线采用映射速度，上方向暂由零重力保持；游戏在下一步提交目标区域的
移动/重力，并继续把角色快照同步到 Entity。跨门仍是传送，不扫掠入口。
`nearestCrossing` 接受从门面极窄容差带继续向里运动的固定步：一次更新恰好停在门面时，
下一步仍可迁移，避免控制器物理位置穿过去而逻辑区域停在原处。出口方向背离门面，
因此该规则不会立刻触发反向门。

Scene schema7 在实体前保存区域/门，随后保存每个空间实体的区域归属；读取旧 schema
继续使用零区域。失败由既有 Scene 加载回滚处理。移除仍被实体引用的区域会使其归属失效，
调用方须先迁移或清空相关实体。

Portal Render Integration 从实时来源相机沿同一映射生成子视图，出口门面向内偏移
1毫米作为 LH、0..1 深度的斜近裁剪面。入口四边形从同一门尺寸/姿态生成。
计划函数只做一个门 hop；`SpacePortalViewScheduler` 将门四边形做齐次裁剪，按投影面积
排序，先按当前视角到入口矩形最近点的可选距离上限过滤，再在深度和最多16视图预算内
递归，并按后序把子视图排在父视图前。距离上限逐层作用于当前子视角，默认无限制；
它只调度渲染，不影响穿门或物理查询。每个节点复制
自己区域的场景，加入直接子门表面，因此不会采样自己的输出。输出和材质按门路径缓存，
尺寸变化、不可见或 Renderer 上下文重建时释放或失效。调度保守地忽略场景遮挡；
预算边缘的未展开门由游戏场景几何提供回退画面。
斜裁剪从输入投影直接求远角点，允许上一级已有斜裁剪的子视图继续规划下一扇门。
普通视图的直接灯光在八灯优先级选择前按当前相机区域过滤，避免重叠房间互相照亮；
零区域保持既有全局选择。显式 Forward 门内视图仍只有基础方向光。

## 2026-10-22 — 网格提交缓存与GPU版本

静态/蒙皮提取使用Renderer的不可变MeshSubmissionInfo；L2对象变化不再直接解释L3的索引范围。
派生中心/slot/palette只在GPU快照变化时重建，GPU拒绝后沿用旧快照。OwnedCpu包复制必要remap/pose值，
已有包副本不会随新快照被改写；包内plain GPU句柄仍不获得租约。

静态资源缓存收归RenderSystem实例，不再使用跨World的函数静态map。
Renderer上下文或挂载roots改变后清除派生缓存；单次提取内去重路径、材质及失败结果。
蒙皮保留重用的派生缓存，以上下文+当前GPU快照确认版本；绝对路径命中后可查询该上下文的GPU快照，
相对路径继续按当前roots解析。材质驻留查询只验证当前表项，不能替代上下文身份或shader准备。
资源更新必须位于提取边界之间；未引入独立提交线程或自动GPU驱逐。

性能验证使用同一Debug/Noop框架的实际旧提取源码与当前源码；旧实现及配套声明只做namespace/include机械隔离。
`PrepareRenderSubmissionBaseline.py`从本地Git导出并保存原始blob及SHA256；不下载代码、不覆盖已有输出。
`AYEntity_RenderSubmissionBenchmark`不计冷加载/编译/上传和render，报告提取中位/P95；不作FPS保证。
功能层由模块Noop用例及真实D3D11/12手动目标分别验证，具体阶段结果在根任务证据中记录。

## 2026-10-21 — Scene Light 组件与渲染提取

LightComponent 的反射 finalizer 只在 RenderIntegration TU 注册一次，不让 Core 静态注册依赖
Renderer。descriptor 要求 Spatial 并提供完整值校验的 codec；字段是 Scene schema5 的普通组件
payload，无新 Scene 格式版本。Core-only 注册表未安装该组件时仍拒绝未知类型。

collectSceneLighting 在 World owner 线程按同一 alpha 求 worldPose，固定8项插入选择不保留
组件/World 指针。父级位置与 scale-free 朝向分别沿用实体空间契约；Directional 把强度折入颜色，
Point/Spot 保留 Renderer 对应强度，锥半角转换为余弦。场景删除之后已有包仍持有自己的值快照。
RenderSystem 仅在 authored>0 时安装快照，明确区分没有作者灯光与作者灯光全部关闭。
Noop 生产桥测试覆盖注册系统、更新、旧包持有、删除和清理 builder，GPU 测试不替代此桥测试。

## 空间实体与数据实体（2026-10-14）

`World::createSpatialEntity()` 创建空间实体：固有一个不可移除的局部 Transform，
可以参与空间父子树，拥有位置、旋转和缩放。`World::createDataEntity()` 创建数据实体：
承载组件、逻辑和状态，没有 Transform，不能挂接空间父节点或装配空间组件。
两者都可保存在 Scene、拥有其他实体；数据实体不等于“不可运行的纯数据”。

`Entity::transform()` 是空间属性入口。旧 `getComponent/addComponent<Transform>`、
查询和反射保留一个 reserved intrinsic adapter，指向同一对象，不存在两份姿态。
`IComponent` 基类仅为旧接口兼容保留；该属性不能用任何组件删除入口移除。
新代码显式创建实体类型；无参 `createEntity()` 是兼容入口，初次空间获取可升级，
不得用它表达严格的数据实体。转换使用 `convertKind`，有空间依赖或挂接时拒绝转为数据。

空间父子关系 `setSpatialParent` 与生命周期归属 `setOwner` 独立且限定同一 World，
禁止循环。`KeepLocal` 保留局部 TRS；`KeepWorld` 保持世界矩阵并校验局部 TRS 可表示性。
`worldMatrix(alpha)` 按同一插值 alpha 组合祖先，保留非均匀缩放引起的 affine shear；
`worldPose` 提供世界位置及忽略缩放的组合朝向。需要逆变换的操作拒绝奇异或剪切 TRS，
失败不改变关系和姿态。动态刚体与权威 Sim 实体必须为空间根节点；层级本身不是确定性 Sim。

销毁拥有者会级联销毁 owned 实体；仅空间挂接的子实体保留并解除挂接，保持世界姿态。
`canDestroyEntity` 预检无法无损脱离的剪切/奇异情况；普通删除拒绝这类操作。
`clearEntities` 用于整体替换 Scene，不保留外部节点。名称不是关系键：运行期同 World
句柄校验版本，Scene schema5 保存独立 persistentId、kind、owner、spatialParent 与 spatial 对象。
旧 schema1..4 的显式/迁移 Transform 升级为空间属性；其余实体为数据。
加载先创建全部实体，再恢复关系；重复身份、未知类型、悬空或循环关系失败并走既有回滚。

摄像机、网格、蒙皮、Sprite、Tilemap、粒子和物理桥已读取组合后的世界姿态/矩阵。
新增边界证据见 `unittest/AYTest_SpatialEntity.cpp`；原有身份、Actor 和摄像机测试保留。
`EntityPhysicsBridgeTest.cpp` 验证运动学挂接的世界创建姿态与父节点移动命令。
两种关系深度均限制为256。现有 .act 格式仍表示空间 Actor；数据实体可使用可序列化逻辑组件。
没有新增骨骼挂点、自动跟随约束或父子/owner 网络复制协议。

## 2026-10-14 — 相机控制、查询与视口

Core 新增 CameraFrame/CameraRuntime/CameraControllerComponent，无 Renderer/Physics 链接依赖。
priority399 的 World-owned Present system 生成跟随/环绕/自由姿态；目标逐帧解析并采样
World presentation alpha，目标身份、代次或空间区域变化清除预测历史。零时长更新保留
仍有效的遮挡锚点。震屏仅施加到快照。
镜头过渡按 viewportId/domain 隔离，单表现 tick 单次推进；中断以当前呈现姿态继续，
3D 电影镜头租约由 World-owned CameraRuntimeSystem 以 viewport 和非零 owner 保存。
选镜先尝试租约中的代际实体句柄，再回退常规 active/priority 排序；租用镜头
可保持作者组件 inactive，组件本身不被改写。呈现过渡使用租约时长，释放后
再次使用普通组件时长；World 销毁会清理租约。不同 owner 不可抢占或清除。
CameraCut 和投影类型变化硬切。3D 镜头补局部姿态/正交/layerMask，2D/3D 补 viewportId
与 blendDuration/teleport；层级整合后的 Scene writer 使用 schema5，并兼容旧字段缺省值。
查询使用左上像素/视口偏移/LH深度[0,1]，double带主元求解检测失败；不依赖快速透视逆路径。
透视拾取方向在视图基底中求解，避免远离世界原点时的浮点消减。
Sprite/Tilemap 按实际 Overlay packet 矩阵裁剪，避免过渡/震屏/多视口误剔除。
Renderer provider 在提取前采样当前 viewport；Host覆盖仍限主视口，World teardown撤销回调。
详见 [相机系统与验收入口](../../AYDocs/CAMERA-SYSTEM.md)。

## 2026-10-05 — 生产 shader 清单闭包

SkinnedMeshRenderSystem 的三段 rigid fallback 源仅机械迁移到 Renderer 的共享源码头，
运行时与离线工具均引用同一份常量；不复制测试 shader，也不更改场景提交/骨骼算法。
Renderer 63项内置清单新增ParticleUnlit与rigid_skin_fallback，避免严格游戏模式首次使用失效。
源头是内部实现支持，不提升为游戏侧推荐 API；EntityRenderIntegration 编译及既有蒙皮用例验证。
SkinnedAnimationTests 21用例/99断言通过；迁移三段raw字节与原常量逐字相同，API/骨骼算法未变。

> **2026-10-03 — PerspectiveCamera3D**：Core 拥有可序列化的 Multiple 相机组件和
> renderer-independent selection/evaluation，RenderIntegration 拥有 World-scoped provider。
> Renderer 在几何提取前调用 provider；Edit/Host 覆盖优先，不改原 Scene 组件。
> active/priority/Entity id/component id 选主，Transform 插值驱动姿态、scale 忽略。
> 非有限/零 quaternion pose 不选，非法镜头参数安全修正；Scene 在显式字段完成后
> 补建缺失 Transform。相机 identity 纳入 World/Entity generation/组件 id，切换与
> requestCameraCut 失效 TAA、Motion 和 AutoExposure 历史。World teardown 在系统销毁前
> 撤销 provider；调用在 owner thread，不是 ECS 并发读取接口。测试见
> unittest/AYTest_PerspectiveCamera.cpp；尚未验收 split-screen、层过滤或真实 GPU 镜头切换。

> **2026-10-02 — 组件身份与装载顺序**：组件 ID 恢复先检查实体全部槽位的冲突，
> 再修改目标，失败不消耗恢复机会。Scene 在每个实体显式组件读取完成后按文件
> 顺序执行 `afterSceneDeserialize`，避免 Sprite/Camera 补建 Transform 遮蔽后续
> 显式数据；真正重复的 Single 组件仍拒绝。Actor 优先初始化资产声明的 Transform
> 和槽位 ID，只有未声明时使用旧版确定性 ID；快照按实际组件类型确认根 Transform，
> 同一 ID 贯穿继承、字段覆盖与 Scene 往返。根 Transform 不允许通过继承删除。

> **2026-09-29 — 外部骨骼姿势控制权**：`SkeletonComponent::externalPoseOwner`
> 是主线程、非序列化的独占 lease，非空时 AnimationSystem、BlendSpaceSystem 和
> StateMachineSystem 在加载、参数同步、tick、Notify 与姿势写入之前跳过对象。
> AYSequence 使用独立采样器，不替换或重置原 player；原状态机、BlendSpace 与
> 播放时间冻结，释放后从原状态继续。该字段不是 setter/线程锁，其他 writer
> 也必须遵守 lease。所有者负责在 World teardown 前释放；组件 ABI magic 为 SKC4。

> **2026-09-09 — WorldLit2D 第四刀（Shadow authoring）**：
> `SpriteComponent` 与 `TilemapComponent` 新增可序列化 `castShadow`，
> 默认开启以保持 WorldLit 的直觉行为。RenderSystem 显式生成
> `ShadowFlags`：WorldLit 始终接收现有 Deferred shadow，是否投射
> 由组件开关决定；SceneOverlay 固定为 `None`，不会进入世界阴影。
> Tilemap chunk 的实际网格边界由 AYRenderer 上传阶段记录，因此大块
> 地图不再被当成一个以原点为中心的单位立方体。

> **2026-09-09 — WorldLit2D Tilemap 第三刀（Perspective visibility）**：
> WorldLit Tilemap 不再全图 fail-open 提交。每个 chunk 使用主相机的未抖动
> view/projection、Tilemap 完整 world transform 与引擎 LH `[0,1]` 六个齐次
> 裁剪面做保守相交测试；prefetch margin 会扩张待测 chunk。屏外、相机后方及
> far-plane 外的 chunk 不创建 mesh、不提交 DrawItem，并继续由既有 LRU 管理
> 已驻留网格。相机尚未设置、矩阵/边界非有限时仍安全 fail-open。当前实现会
> 线性扫描有限 chunk 网格；若超大地图需要更低 CPU 成本，可在此契约上追加
> quadtree/row-range broad phase，无需再改材质或 Pass 路由。

> **2026-09-09 — WorldLit2D Tilemap authoring 第二刀**：`TilemapComponent`
> 现可显式选择 WorldLit，并序列化 normal/roughness/emissive 路径与
> metallic/roughness/AO/emissive/alpha-cutoff 参数。Tilemap 保留 chunk mesh
> 的 baked atlas UV，并把 Nearest/Linear/4-tap/9-tap 质量传给 GBuffer；材质
> 缓存与 chunk 几何缓存分离，Inspector 标量修改不会复制常驻网格。颜色贴图
> 以 sRGB、数据贴图以 linear 加载，可选贴图失败时 fail-close；异常 atlas
> filter 会钳制到 Linear，避免越界。WorldLit 不再套用 Ortho overlay 的层掩码
> 与可见块剔除；该第二刀遗留的 3D chunk 可见性已由上方第三刀关闭。

> **2026-09-09 — WorldLit2D Sprite authoring 第一刀**：`SpriteComponent`
> 追加可序列化的 `renderDomain`、normal/roughness/emissive 路径与
> metallic/roughness/AO/emissive/alpha-cutoff 参数。默认值仍为 Overlay；
> `renderDomain=1` 时 `SpriteRenderSystem` 用 3D 世界变换提交 WorldLit payload，
> 按颜色/数据语义加载 sRGB/linear 贴图并创建共享 `Material2D`。WorldLit
> 不再被 OrthoCamera overlay 范围错误剔除；无效域值安全退回 Overlay。
> 当前仅覆盖 Sprite cutout，Tilemap 与 blend 在后续阶段扩展。

> **2026-09-02 — Core / Integration split**: `AYEntityCore` no longer links
> Renderer, Animation, Physics, Script, Network, Resource or EventSystem.
> Feature components, systems and the physics bridge live in explicit
> `AYEntity*Integration` targets. `AYEntity` remains a full compatibility
> facade only; new composition roots must select integrations individually.

> **2026-09-01 — AY2D production ECS path**: `AYEntity` is the sole
> production owner of engine-scene 2D placement. The priority chain is camera
> 405 → visibility streaming 430 → tile animation 460 → tile/sprite render 510.
> Tilemaps submit visible indexed chunk meshes, and `TilemapRenderStats` exposes
> draw reduction and residency. `ayt::ay2d::World2D` remains a standalone
> CPU/tool path; a logical tilemap must not be live in both ownership paths.

> **2026-09-01 — DET-04 shipped**: code-level `SystemLane` metadata now splits
> fixed Sim, interpolation Bridge and variable-rate Present execution.
> `SimTransformComponent` plus `SimToPresentBridgeSystem` closes the fixed
> translation → float presentation path and is driven by `EntitySubSystem`.

> **变更记录（2026-07）**：引擎集成、`bootstrapModule`、`SparseSet` 指针语义 — 见 [§15](#15-引擎集成与模块引导2026-07)。  
> **变更记录（2026-07-09）**：Simulation / Presentation 分轨（`SystemLane`）— 见 [§14](#14-simulation-vs-presentation-systemlane)；总览见 [`ENGINE-DETERMINISM-ARCHITECTURE.md`](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md)。

## 1. 概述

AYEntity 是 AY Engine 的**实体组件系统（Entity-Component-System, ECS）**，负责：
- 游戏对象（Entity）的创建、销毁、管理
- 组件（Component）的数据存储与查询
- 系统（System）的自动发现与调度
- 与其他模块（网络、脚本、渲染）的集成

### 1.1 设计目标

- **Hybrid 架构**：Entity 是对象，组件是数据，System 是逻辑
- **数据/行为分离**：数据组件纯结构体，行为组件实现接口
- **高性能查询**：Sparse Set 存储，支持 O(1) 组件访问
- **自动系统调度**：通过宏自动注册，无需手动添加
- **可扩展**：支持脚本组件、网络复制组件等扩展
- **与引擎集成**：作为子系统集成到 AYGameLoop

### 1.2 在引擎中的位置

```
┌─────────────────────────────────────────────────────────────────┐
│                      Engine Modules                             │
├─────────────────────────────────────────────────────────────────┤
│                                                                  │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                    AYGameLoop                             │   │
│  │              (主循环，驱动系统更新)                        │   │
│  └────────────────────────┬────────────────────────────────┘   │
│                           │                                      │
│                           ▼                                      │
│  ┌──────────────────────────────────────────────────────────┐   │
│  │                    AYEntity                               │   │
│  │               (实体组件系统中枢)                           │   │
│  │  ┌──────────┐  ┌──────────┐  ┌──────────┐               │   │
│  │  │  World   │  │  Entity  │  │  System   │               │   │
│  │  │ (管理器)  │  │ (对象)   │  │ (系统)   │               │   │
│  │  └──────────┘  └──────────┘  └──────────┘               │   │
│  └────────────────────────┬────────────────────────────────┘   │
│                           │                                      │
│       ┌───────────────────┼───────────────────┐                 │
│       │                   │                   │                 │
│       ▼                   ▼                   ▼                 │
│  ┌───────────┐      ┌───────────┐      ┌───────────┐        │
│  │  Render   │      │  Physics  │      │  Script   │        │
│  │  System   │      │  System   │      │  System   │        │
│  └───────────┘      └───────────┘      └───────────┘        │
│                                                                  │
└─────────────────────────────────────────────────────────────────┘
```

### 1.3 与其他模块的关系

| 模块 | 关系 | 集成方式 |
|------|------|----------|
| **AYGameLoop** | 驱动方 | EntitySubSystem 在 GameLoop 中 update |
| **AYScript** | 独立运行时 | `AYEntityScriptIntegration` 注册 ScriptComponent；Core 不链接 AYScript |
| **AYNetwork** | 独立运行时 | `AYEntityNetworkIntegration` 注册 NetworkComponent；Core 不链接 AYNetwork |
| **AYResource** | Integration 依赖 | Animation/Render/2D integration 持有资产引用；Core 不链接 AYResource |
| **AYRenderer** | Integration 依赖 | `AYEntityRenderIntegration` / `AYEntity2DIntegration` 提交表现数据 |
| **AYPhysics** | Integration 依赖 | `AYEntityPhysicsIntegration` 持有固定步 ECS ↔ Physics 桥 |
| **Determinism** | 架构约束 | `SystemLane` 分轨；DET-04 落地 `SimTransformComponent` — 见 [§14](#14-simulation-vs-presentation-systemlane) |

### 1.4 编译目标边界

`AYEntityCore` 是所有场景与 headless Host 的最小依赖，只包含 World、Entity、
Core component registry、序列化、Entity SubSystem 和确定性 Sim/Bridge。
动画、渲染、2D、物理、脚本、网络分别由独立 integration target 追加组件类型、
System 或 SubSystem。`AYEntity` 目标仅聚合当前启用的全部 integration，供旧代码
兼容；它不能作为新底层模块的默认依赖。

World 销毁前的跨模块清理通过 `WorldLifecycle` 回调扩展点完成。Core 只保存函数
回调，不包含 Renderer 头文件；Render/2D integration 自行释放对应 World 的
scene builder。

---

## 2. 核心概念

### 2.1 Entity（实体）

```
Entity = ID + Name + 组件容器
```

- **ID**: 唯一标识符，用于快速索引
- **Name**: 名称（可选，用于调试/查找）
- **Components**: 附加的组件集合

### 2.2 Component（组件）

两种类型的组件：

| 类型 | 说明 | 示例 |
|------|------|------|
| **Data Component** | 纯数据，无逻辑 | `Transform`, `Health`, `Mesh` |
| **Behavior Component** | 有逻辑，实现 `IComponent` 接口 | `HealthComponent`, `AIController` |

### 2.3 System（系统）

```
System = 查询条件 + 更新逻辑
```

- 系统声明自己需要的组件类型
- 系统在每一帧被调用，处理匹配的实体

### 2.4 World（世界）

```
World = Entity 容器 + Component 存储 + System 管理
```

- 管理所有活跃实体
- 提供查询接口
- 调度系统更新

---

## 3. 核心接口

### 3.1 IComponent - 组件基类（行为组件用）

```cpp
class IComponent {
public:
    virtual ~IComponent() = default;
    
    // 组件名称
    virtual const char* getName() const = 0;
    
    // 生命周期
    virtual void onAttach(Entity* entity) {}
    virtual void onDetach() {}
    virtual void onUpdate(float dt) {}
    virtual void onStart() {}
};
```

### 3.2 Entity - 实体对象

```cpp
class Entity {
public:
    // 创建/销毁（工厂方法）
    static Entity* create();
    static void destroy(Entity* e);
    
    // 基础属性
    uint32_t getId() const { return _id; }
    const char* getName() const { return _name.c_str(); }
    void setName(const char* name) { _name = name; }
    
    // 组件操作
    template<typename T, typename... Args>
    T* addComponent(Args&&... args);
    
    template<typename T>
    T* getComponent();
    
    template<typename T>
    bool hasComponent() const;
    
    template<typename T>
    void removeComponent();
    
    // 字符串接口（用于脚本/编辑器）
    IComponent* addComponentByName(const char* typeName);
    IComponent* getComponentByName(const char* typeName);
    bool hasComponentByName(const char* typeName) const;
    void removeComponentByName(const char* typeName);
    
    // 查询
    std::vector<IComponent*> getComponents() const;
    bool isValid() const { return _id != INVALID_ID; }
    
    // 世界引用
    World* getWorld() const { return _world; }

private:
    uint32_t _id = INVALID_ID;
    std::string _name;
    World* _world = nullptr;
};
```

### 3.3 World - 世界管理器

```cpp
class World {
public:
    static World& instance();
    
    // ===== 生命周期 =====
    bool initialize();
    void shutdown();
    void update(float dt);
    
    // ===== 实体操作 =====
    Entity* createEntity();
    void destroyEntity(Entity* e);
    Entity* findEntity(const char* name) const;
    Entity* findEntity(uint32_t id) const;
    
    // 获取所有实体（用于调试/编辑器）
    std::vector<Entity*> getAllEntities() const;
    
    // ===== 查询 =====
    // 编译时模板查询
    template<typename... T>
    auto query();
    
    // 运行时字符串查询（用于编辑器/工具）
    std::vector<Entity*> queryByNames(const std::vector<const char*>& componentNames);
    
    // ===== 系统调度 =====
    template<typename T>
    void registerSystem(int32_t priority = 0);
    
    // ===== 组件注册（内部使用）=====
    template<typename T>
    static void registerComponentType(const char* name);
    
private:
    std::vector<EntityHandle> _entityPool;
    std::vector<std::unique_ptr<ISystem>> _systems;
    
    // 组件存储
    std::unordered_map<size_t, std::unique_ptr<IComponentStorage>> _componentStorages;
};
```

### 3.4 ISystem - 系统接口

```cpp
class ISystem {
public:
    virtual ~ISystem() = default;
    
    virtual const char* getName() const = 0;
    virtual void onUpdate(float dt) = 0;
    virtual void onStart() {}
    
    // 优先级（决定更新顺序）
    int32_t getPriority() const { return _priority; }
    
protected:
    int32_t _priority = 0;
};
```

### 3.5 IComponentStorage - 组件存储接口

```cpp
class IComponentStorage {
public:
    virtual ~IComponentStorage() = default;
    
    virtual void* get(uint32_t entityId) = 0;
    virtual bool has(uint32_t entityId) const = 0;
    virtual void add(uint32_t entityId, void* component) = 0;
    virtual void remove(uint32_t entityId) = 0;
    virtual size_t size() const = 0;
    virtual void clear() = 0;
    
    // 遍历（用于系统更新）
    virtual void forEach(std::function<void(uint32_t entityId, void* component)> callback) = 0;
};
```

---

## 4. Sparse Set 实现

### 4.1 核心数据结构（2026-07：指针存储）

组件在 `Entity::addComponent` 中 **heap 分配**，`SparseSet` 存储 **`T*` 非拥有指针**，
与 `Entity::_components` 指向**同一实例**。`getComponent<T>()` 与 `addComponent` 返回值一致。

```cpp
template<typename T>
class SparseSet : public IComponentStorage {
private:
    std::vector<T*> _dense;                   // 组件指针（非拥有）
    std::vector<uint32_t> _sparse;            // Entity ID → Dense Index
    std::vector<uint32_t> _inverse;           // Dense Index → Entity ID
    
public:
    static constexpr uint32_t INVALID_INDEX = UINT32_MAX;
    
    void* get(uint32_t entityId) override {
        if (entityId >= _sparse.size()) return nullptr;
        uint32_t index = _sparse[entityId];
        return (index != INVALID_INDEX) ? static_cast<void*>(_dense[index]) : nullptr;
    }
    
    void add(uint32_t entityId, void* component) override {
        if (entityId >= _sparse.size()) {
            _sparse.resize(entityId + 1, INVALID_INDEX);
        }
        if (_sparse[entityId] != INVALID_INDEX) return;
        
        _sparse[entityId] = static_cast<uint32_t>(_dense.size());
        _inverse.push_back(entityId);
        _dense.push_back(static_cast<T*>(component));  // 存指针，不拷贝
    }
    
    void remove(uint32_t entityId) override {
        // swap-remove；不 delete（Entity 拥有生命周期）
        // ...
    }
};
```

> **历史问题（已修复）**：早期按值 `_dense.push_back(std::move(*ptr))` 导致
> `addComponent` 返回的指针与 `getComponent` 不一致；Demo 中修改 `meshPath` 后
> `RenderSystem` 查询到空路径。2026-07 改为指针语义。

### 4.2 访问模式

```
Entity ID:     0    1    2    3    4    5
Sparse:      [ 0 ] [ 1 ] [ - ] [ 2 ] [ - ] [ 3 ]
              │     │          │          │
              ▼     ▼          ▼          ▼
Dense:      [Comp0][Comp1][Comp3][Comp5]  (实际数据紧凑存储)
Inverse:    [ 0 ] [ 1 ] [ 3 ] [ 5 ]     (稠密索引 → Entity ID)

访问 Entity 2 的组件：
1. 检查 Sparse[2] = -1 (INVALID_INDEX)
2. 无组件

访问 Entity 3 的组件：
1. Sparse[3] = 2
2. Dense[2] = Comp3
```

### 4.3 批量遍历

```cpp
// 系统更新时高效遍历所有组件
void MovementSystem::onUpdate(float dt) {
    auto& storage = World::instance().getStorage<Transform>();
    
    storage.forEach([dt](uint32_t entityId, void* comp) {
        auto* transform = static_cast<Transform*>(comp);
        transform->position += transform->velocity * dt;
    });
}
```

---

## 5. 查询系统

### 5.1 编译时模板查询（最小稀疏集驱动）

```cpp
template<typename... Components>
class Query {
public:
    explicit Query(World* world) : _world(world) {
        // Cache all requested component storages and choose the smallest
        // dense entity-id array as the candidate set.
        initialize();
    }

    // Iterator walks _candidateIds and advances past ids for which
    // matches(entityId) is false.

private:
    void initialize();

    bool matches(uint32_t entityId) const {
        if (_world->findEntity(entityId) == nullptr) return false;
        for (const IComponentStorage* storage : _storages) {
            if (storage == nullptr || !storage->has(entityId)) return false;
        }
        return true;
    }

    World* _world = nullptr;
    std::array<IComponentStorage*, sizeof...(Components)> _storages{};
    const std::vector<uint32_t>* _candidateIds = nullptr;
};
```

**特点**：
- 不再扫描 `1..MAX_ENTITIES`；遍历成本由最稀有的请求组件数量决定
- 查询构造时缓存组件存储，迭代时通过 `SparseSet::has()` 做 O(1) 交集判断
- `World::findEntity(id)` 使用稳定 ID 槽位 O(1) 定位；销毁实体留下空槽，ID 不复用
- 迭代期间不得直接增删查询涉及的组件；结构变更应延迟到迭代结束后执行

### 5.2 使用示例

```cpp
// 注册系统时声明需要的组件
class MovementSystem : public ISystem {
public:
    const char* getName() const override { return "Movement"; }
    void onUpdate(float dt) override;
    
private:
    Query<Transform, Velocity> _query;  // 匹配同时有 Transform 和 Velocity 的实体
};

void MovementSystem::onUpdate(float dt) {
    for (auto* entity : _query) {
        auto* transform = entity->getComponent<Transform>();
        auto* velocity = entity->getComponent<Velocity>();
        transform->position += velocity->value * dt;
    }
}
```

### 5.3 运行时字符串查询（编辑器用）

```cpp
// 编辑器属性面板查询
std::vector<Entity*> World::queryByNames(const std::vector<const char*>& componentNames) {
    std::vector<Entity*> result;
    
    for (auto* entity : getAllEntities()) {
        bool match = true;
        for (auto* name : componentNames) {
            if (!entity->hasComponentByName(name)) {
                match = false;
                break;
            }
        }
        if (match) {
            result.push_back(entity);
        }
    }
    
    return result;
}

// 使用
auto entities = world->queryByNames({"Transform", "Health"});
```

### 5.4 固定步物理同步

`EntitySubSystem` 在固定步两侧维护持久绑定缓存，避免每个 tick 重建临时散列表：

- `FixedPrePhysics` 查询 `Transform + RigidBodyComponent`，刷新 `entityId -> binding` 与 `(dimension, bodyHandle) -> entityId`；过期条目通过 epoch 清理。
- `EntityToPhysics` 只在位置或旋转相对上次成功提交发生变化时写入物理命令队列。队列拒绝不会更新提交缓存，因此下一 tick 会重试，并按 tick 聚合告警。
- `FixedPhysics` 仍由 AYPhysics 的 `stepAndWait` 完成固定步屏障，保证随后读取的是本 tick 已发布的快照。
- `FixedPostPhysics` 直接用带 2D/3D 维度的 body key 查找绑定，并将快照姿态、速度写回组件，不再往返查询所有实体。

2D 与 3D 的 `BodyHandle` 数值空间彼此独立，因此快照中的 `PhysicsDimension` 必须参与绑定键，不能只用 handle 数值匹配。

---

## 6. 宏与自动注册

### 6.1 组件声明宏

```cpp
// 数据组件（纯结构体）
struct Transform {
    Vector3 position{0, 0, 0};
    Quaternion rotation{1, 0, 0, 0};
    Vector3 scale{1, 1, 1};
};

// 行为组件声明（在命名空间内使用）
#define AY_COMPONENT(T) \
    static_assert(std::is_base_of_v<ayt::entity::IComponent, T>, #T " must inherit IComponent"); \
    namespace { \
        struct T##_Registrar { \
            T##_Registrar() { \
                ayt::entity::World::registerComponentType<T>(#T); \
            } \
        }; \
        static T##_Registrar g_registrar; \
    }

// 使用（在 ayt::entity 命名空间内）
class HealthComponent : public IComponent {
public:
    const char* getName() const override { return "Health"; }
    int hp = 100;
    int maxHp = 100;
};
AY_COMPONENT(HealthComponent);
```

### 6.2 系统声明宏

```cpp
#define AY_SYSTEM(T, priority) \
    static_assert(std::is_base_of_v<ayt::entity::ISystem, T>, #T " must inherit ISystem"); \
    namespace { \
        struct T##_Registrar { \
            T##_Registrar() { \
                ayt::entity::World::registerSystem<T>(priority); \
            } \
        }; \
        static T##_Registrar g_registrar; \
    }
```

### 6.3 使用示例

```cpp
// ===== 组件 =====

struct Transform {
    Vector3 position{0, 0, 0};
    Quaternion rotation{1, 0, 0, 0};
    Vector3 scale{1, 1, 1};
};

struct Velocity {
    Vector3 value{0, 0, 0};
};

class HealthComponent : public IComponent {
public:
    const char* getName() const override { return "Health"; }
    int hp = 100;
    int maxHp = 100;
};
AY_COMPONENT(HealthComponent);

// ===== 系统 =====

class MovementSystem : public ISystem {
public:
    const char* getName() const override { return "Movement"; }
    void onUpdate(float dt) override {
        for (auto* entity : _query) {
            auto* transform = entity->getComponent<Transform>();
            auto* velocity = entity->getComponent<Velocity>();
            transform->position += velocity->value * dt;
        }
    }
    
private:
    Query<Transform, Velocity> _query;
};
AY_SYSTEM(MovementSystem, 100);

class HealthSystem : public ISystem {
public:
    const char* getName() const override { return "Health"; }
    void onUpdate(float dt) override {
        for (auto* entity : _query) {
            auto* health = entity->getComponent<HealthComponent>();
            if (health->hp <= 0) {
                entity->destroy();
            }
        }
    }
    
private:
    Query<HealthComponent> _query;
};
AY_SYSTEM(HealthSystem, 200);
```

---

## 7. 与 AYGameLoop 集成

### 7.1 EntitySubSystem

```cpp
class EntitySubSystem : public ISubSystem {
public:
    const char* getName() const override { return "Entity"; }
    
    bool initialize() override {
        World::instance().initialize();
        return true;
    }
    
    void shutdown() override {
        World::instance().shutdown();
    }
    
    void update(float dt) override {
        World::instance().update(dt);
    }
    
private:
    // World 已经在 EntitySubSystem 构造时创建
};
```

### 7.2 自动注册

```cpp
// AYGameLoop 初始化时自动注册
REGISTER_SUBSYSTEM(EntitySubSystem, {}, 0);
```

---

## 8. 脚本组件集成

> **⚠️ 预占位说明**：ScriptComponent 当前仅为接口定义，`IScriptBridge` 为空接口。
> 后续需根据 AYScript 模块的实际实现进行重构，补充真实的脚本桥接逻辑。

### 8.1 ScriptComponent

```cpp
class ScriptComponent : public IComponent {
public:
    const char* getName() const override { return _scriptName.c_str(); }
    
    void onAttach(Entity* entity) override {
        _entity = entity;
        // 调用脚本的 onStart
        if (_bridge) {
            _bridge->call(_scriptName + ".onStart", entity);
        }
    }
    
    void onUpdate(float dt) override {
        if (_bridge) {
            _bridge->call(_scriptName + ".onUpdate", dt);
        }
    }
    
    void onDetach() override {
        if (_bridge) {
            _bridge->call(_scriptName + ".onDestroy");
        }
        _entity = nullptr;
    }
    
    void setScript(const char* name) { _scriptName = name; }
    
private:
    std::string _scriptName;
    Entity* _entity = nullptr;
    IAYScriptBridge* _bridge = nullptr;  // 从 ScriptSubSystem 获取
};
```

### 8.2 脚本中定义组件

```lua
-- PlayerAI.lua
PlayerAI = {
    target = nil,
    speed = 5.0,
    
    onStart = function(self, entity)
        self.entity = entity
        self.transform = entity:getComponent("Transform")
    end,
    
    onUpdate = function(self, dt)
        if self.target then
            local pos = self.transform.position
            pos.x = pos.x + self.target.x * self.speed * dt
            self.transform.position = pos
        end
    end,
    
    onDestroy = function(self)
        print("PlayerAI destroyed")
    end
}
```

### 8.3 使用

```cpp
// 游戏代码
Entity* player = Entity::create();
player->setName("Player");

// 添加脚本组件
auto* script = player->addComponent<ScriptComponent>();
script->setScript("PlayerAI");

// 或通过字符串
player->addComponentByName("PlayerAI");
```

---

## 9. 网络复制集成

> **⚠️ 预占位说明**：NetworkComponent 当前仅为接口定义，未真正集成 `IReplicable`。
> 后续需根据 AYNetwork 模块的 ReplicationManager 实现进行重构，补充真实的网络复制逻辑。

### 9.1 可网络复制组件

```cpp
// 组件实现 IReplicable 接口
class NetworkedComponent : public IComponent, public IReplicable {
public:
    uint32_t getNetId() const override { return _netId; }
    void setNetId(uint32_t id) override { _netId = id; }
    
    void replicate(BitStream& stream) override {
        // 序列化
    }
    
    void onReplicate(const BitStream& stream) override {
        // 反序列化
    }
    
private:
    uint32_t _netId = INVALID_NET_ID;
};

// 或通过宏自动实现
AY_COMPONENT_WITH_REPLICATION(Transform)
```

### 9.2 ReplicationManager 集成

```cpp
// 在 NetworkSubSystem 中
class NetworkSubSystem : public ISubSystem {
    void registerNetworkedComponent(const char* componentName) {
        // 注册到 ReplicationManager
        _replicationManager->registerType(componentName);
    }
};
```

---

## 10. 目录结构

```
AYEntity/
├── design.md
├── CMakeLists.txt
│
├── interface/
│   ├── AYEntity/IEntity.h              # 主接口
│   ├── IComponent.h             # 组件接口
│   ├── AYEntity/IEntity.h                # 实体接口
│   ├── AYEntity/World.h                 # 世界管理器接口
│   ├── ISystem.h                # 系统接口
│   └── IComponentStorage.h      # 组件存储接口
│
├── include/
│   ├── AYEntity.h               # 主入口
│   ├── ComponentStorage.h       # SparseSet 实现
│   ├── Entity.h                 # 实体实现
│   ├── AYEntity/World.h                  # 世界管理器实现
│   ├── AYEntity/EntityHandle.h           # 实体句柄
│   │
│   └── components/               # 常用组件
│       ├── Transform.h
│       ├── Health.h
│       ├── AYResource/assetsImpl/Mesh.h
│       ├── RigidBody.h
│       └── ...
│
└── src/
    ├── AYEntitySubSystem.cpp     # 子系统实现
    ├── World.cpp
    ├── Entity.cpp
    └── ComponentStorage.cpp
```

---

## 11. 构建系统集成

### 11.1 CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.20)

project(AYEntity)

add_library(${PROJECT_NAME} SUBSYSTEM)

target_sources(${PROJECT_NAME} PRIVATE
    src/AYEntitySubSystem.cpp
    src/World.cpp
    src/Entity.cpp
    src/ComponentStorage.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    AYCore
    AYGameLoop
)

# 组件预编译选项
option(AY_ENTITY_PRECOMPILE_COMPONENTS "Precompile common components" ON)

if(AY_ENTITY_PRECOMPILE_COMPONENTS)
    target_sources(${PROJECT_NAME} PRIVATE
        include/components/Transform.h
        include/components/Health.h
        include/components/AYResource/assetsImpl/Mesh.h
    )
endif()
```

---

## 12. 实现优先级

### Phase 1: 核心框架
- [x] IComponent / IEntity / IWorld / ISystem 接口
- [x] SparseSet 组件存储
- [x] Entity 创建/销毁/查询
- [x] World 管理器
- [x] 自动注册宏

### Phase 2: 常用组件
- [x] Transform 组件
- [x] Health 组件（行为组件）
- [x] Mesh 组件
- [x] RigidBody 组件

### Phase 3: 系统调度
- [x] Query 查询系统
- [x] 编译时模板查询
- [x] 系统自动注册（`AY_SYSTEM` 宏；静态库场景见 §15 显式 bootstrap）
- [x] 优先级调度
- [x] `RenderSystem` + AYRenderer 集成（2026-07）

### Phase 3.5: 渲染集成（2026-07）
- [x] `RenderSystem`：`Transform` + `MeshComponent` → `RenderScene`
- [x] `EntitySubSystem` 注册到 GameLoop
- [x] `bootstrapModule()` 显式注册（MSVC 静态库）
- [x] 组件反射：`AY_PROPERTY` + `AY_FINALIZE_REGISTRATION_METADATA`

### Phase 4: 脚本集成
- [x] ScriptComponent（**预占位** - 当前接口定义，待 AYScript 实现后重构）
- [ ] 与 AYScript 桥接

### Phase 5: 网络集成
- [x] NetworkComponent（**预占位** - 当前接口定义，待 AYNetwork 实现后重构）
- [ ] 与 AYNetwork ReplicationManager 配合

### Phase 6: 确定性 Sim 轨（按需，DET-04）
- [x] `SystemLane` 元数据（Present / Sim / Bridge）
- [x] `SimTransformComponent` + `SimToPresentBridgeSystem`
- [x] Sim 系统稳定遍历顺序文档化（使用 `getAllEntities()` / 显式 ID 排序）

> DET-04 于 2026-09-01 完成。第六阶段已完成注册状态本地 Sim session、checkpoint/replay；后续网络输入、通用 rollback 协议与确定性碰撞仍分别属于 DET-05–07。工作包见 [`ENGINE-DETERMINISM-ARCHITECTURE.md`](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md) §7–§9。

---

## 13. 与工业级引擎对比

| 功能 | AYEntity | Unity | Unreal | O3DE |
|------|----------|-------|--------|------|
| ECS 架构 | ✅ Hybrid | ✅ Hybrid | ✅ Hybrid | ✅ Hybrid |
| Sparse Set | ✅ 已实现 | ✅ | ❌ | ❌ |
| 自动系统注册 | ✅ 已实现 | ❌ | ❌ | ❌ |
| 脚本组件 | 规划 | ✅ | ❌ | ✅ (Lua) |
| 网络复制 | 规划 | ✅ | ✅ | ✅ |
| 查询方式 | ✅ 模板+字符串 | 模板 | 模板 | 模板 |
| Fold Expression | ✅ C++23 | ❌ | ❌ | ❌ |

---

## 14. Simulation vs Presentation (`SystemLane`)

> **权威文档**：[`ENGINE-DETERMINISM-ARCHITECTURE.md`](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md)
> 本节定义 ECS 侧已经落地的**分轨契约**；公开枚举位于
> `interface/AYEntity/IEntity.h`，调度入口位于 `World.h`。

### 14.1 动机

引擎 presentation 层（渲染、蒙皮动画、Editor）继续使用 native `Float32`。
可选的**确定性仿真**（帧同步、输入回放、rollback）在独立的 **Sim 轨**运行，通过 Bridge 向 presentation 提供插值后的 `TransformComponent`。

两套世界共用 `World` 与实体 ID，但 **System 所属轨道**与**可写组件**必须分离，避免日后把 Jolt / GPU / 无序遍历引入 lockstep 路径。

### 14.2 轨道定义

```cpp
enum class SystemLane : uint8_t {
    Present,  // 表现：float，可变 dt，允许 Job 并行
    Sim,      // 仿真：未来 Fixed；fixedUpdate / simFrame；单线程或确定性有序阶段
    Bridge,   // Sim → Present：读 Sim 状态 + alpha，写 float Transform
};
```

| 轨道 | 现有 System 示例 | 时间源 | 可写组件（当前 / 未来） |
|------|------------------|--------|-------------------------|
| **Present** | `AnimationSystem`, `RenderSystem`, `SkinnedMeshRenderSystem` | `update(dt)` | `TransformComponent` (float), `MeshComponent`, … |
| **Sim** | movement、det 碰撞、Gameplay `System` host | `fixedUpdate(fixedDt)` + GameLoop `simTick` | `SimTransformComponent`, 玩法状态 |
| **Bridge** | `SimToPresentBridgeSystem` | 每 presentation 帧的 `interpolationAlpha` | 只写 float `TransformComponent` |

**调度**：`EntitySubSystem` 在 `FixedPrePhysics` 调用 `World::fixedUpdate`，只串行执行 Sim；在 `World` 阶段调用 `World::updatePresentation(dt, alpha)`，先执行 Bridge、再执行 Present。旧 `World::update(dt)` 保留并等价于 `updatePresentation(dt, 1)`。

### 14.3 新增 System 时的审查清单

新增 System 必须在 `registerSystem<T>(priority, lane)` 或
`AY_SYSTEM_IN_LANE` 中声明 `SystemLane`；省略时为兼容旧系统默认 Present：

1. 该逻辑是否参与**跨端一致的仿真**？→ **Sim**
2. 是否只影响画面 / 编辑器 / 音频？→ **Present**
3. 是否把 Sim 状态映射到渲染？→ **Bridge**（且仅此一类应写 float `Transform`）

### 14.4 Sim 轨禁止项（DET-01 之前即生效）

即使尚未引入 `Fixed32`，Sim 轨代码也不得：

- 用 `std::unordered_map` / `unordered_set` 的迭代顺序驱动玩法分支
- 使用未 seed 的 `rand()`、`random_device`、墙钟 `time()` 影响结果
- 从 `AYTask` 并行写同一实体的 Sim 组件
- 调用 **Jolt**（`AYPhysics`）或 GPU readback 作为玩法依据

Sim 系统由 `World` 串行执行。同一 lane 内按 priority 排序，同优先级保持
注册顺序。需要遍历实体时使用按单调实体 ID 返回的 `getAllEntities()`，或先
显式按 ID 排序；不得以 SparseSet swap-remove 后的 `Query` 顺序决定玩法结果。

### 14.5 组件与 Bridge 契约

| 组件 | 数值空间 | 消费者 |
|------|----------|--------|
| `TransformComponent` | `Float32` | Render、Editor、非 lockstep 网络复制 |
| `SimTransformComponent` | Q16.16 `FixedVec3` 平移 | Sim 系统、lockstep checksum |
| `DetSimTransformComponent` | 软件 binary32 `DetVec3` 平移（新逻辑推荐） | Sim 系统、按字段 bits 的 checkpoint/checksum |
| 玩法 hitbox / 受击判定 | Sim 代理体 | **不要**在 lockstep 中采样蒙皮后的骨骼矩阵 |

`World::fixedUpdate` 在每个固定步执行 Sim 系统前保存所有 SimTransform 的
`previousPosition`。Bridge 对前后位置按表现帧 alpha 插值，并保留
legacy `Transform` 的 rotation/scale；下述 Det 路线可显式接管旋转，缩放仍属表现层。

2026-10-07 DET-04F：Core 注册独立 `DetSimTransformComponent`（运行时、
非 sceneSerializable/editorAddable）；旧类型与格式不变。两类状态都在
Sim 开始前统一 snapshot。`World::fixedUpdate(DetFloat32)` 验证正且有限，
失败在任何 snapshot/onStart 前抛 invalid_argument；对 `IDeterministicSystem`
直接 typed dispatch，同 priority 保留注册顺序，其他 Sim 系统用 native adapter。
旧 `fixedUpdate(float)` 继续可用；IDeterministicSystem 的 final onUpdate 仅
位复制 dt。2026-10-07 后续接入：标准 GameLoop 提供 FixedTimestep 比率
输入，Entity adapter 优先使用 FrameContext.fixedStep 的 DetFloat32；只有
手工 legacy context 为空时回退 float。Host 墙钟预算仍只决定 tick 数量。

新组件的 setter/translate 对非有限输入/结果失败且无 mutation/revision；
restore 按下述 v2 schema 校验全部 profile、位置/旋转字段与标记后一起更新，保留历史。
Snapshot 是字段数据，不是新增文件格式；外部保存约定字节序和输入/RNG
schema。`importFixed` 软件 nearest-even 转换 raw/65536，可能损失 Q16.16
低位；需显式移除旧权威。Bridge 遇到双 Sim 类型或无效 Det 字段不发布；
native double 插值避免极值差溢出，仅用于 Present，不参与权威校验。
可选 quaternion 旋转见下述第四阶段扩展；scale/physics/script/网络确定性集成尚未实现。

命中判定应使用 Sim 代理（胶囊 / AABB），由动画在 Present 轨驱动视觉，与 [`ENGINE-DETERMINISM-ARCHITECTURE.md`](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md) §5.3 一致。

### 14.5.1 浮点旋转扩展（第四阶段，2026-10-07）

`DetSimTransformComponent` 默认只拥有平移。`setRotation` 对有限非零输入
做软件归一化，首次启用初始化两组旋转、无历史；World 既有 begin-step
入口在每 tick 的 Sim writer 之前复制已启用的 rotation。`rotateLocal` 使用
rotation * delta 的归一化合成，不经过 native 类型；`disableRotation` 清理
历史并释放权威。成功写增加共享 revision，失败不修改任何字段。

Snapshot v2 与 scalar profile 分开编号，包含 rotation profile 1、两组 XYZW
bits 与 enabled/history 标记。restore 在任何赋值前验证所有版本、有限位置、
非零有限旋转（包括休眠字段）及“有历史必已启用”，随后原位恢复 bits，
避免重归一化破坏回放。旧 v1 五项平移字段显式解码进 fresh v2 Snapshot；
Fixed import 不含旋转，清回 identity/disabled。没有新增持久化文件格式。

Bridge 先校验完整 Det pose，任何非法旋转都阻止部分 Present 写入；以
software nlerp（归一化端点、最短半球）采样启用的旋转，再位复制到 Transform，
同步 previousRotation 并关闭二次插值。alpha 仍是表现输入，不写 Sim。
未启用旋转时保留现有 Present 旋转。外部不得并行改字段或加入竞争 writer。

验收：16 项 DetFloatSim、5 项实际 Host，旋转历史/接管/禁用、失败原子性、
v2 恢复与 legacy 解码、Bridge 无反馈、256 步逐字段回放；数学 oracle 和
平台状态见[第四阶段](../../AYDocs/DETERMINISTIC-FLOAT-STAGE4.md)。

### 14.5.2 软件角速度积分（第五阶段，2026-10-07）

已启用旋转的组件提供 `integrateAngularVelocityLocal/World`。omega 是
`DetVec3` radians/秒，dt 是有限非负 `DetFloat32`；分别右乘/左乘软件
半角 delta。算法与 overflow 规则见 AYMath README 的积分 profile 1。
验证在写入之前完成，失败保留 rotation、previous、flags、revision；成功
只写当前 rotation 并增加一次 revision，tick 统一维护历史。零 dt/omega
仍执行归一化并成功增加 revision，不创建新的历史。

Snapshot 继续使用 v2 的 pose 字段及 scalar/rotation profile，积分没有
改变现存状态的编码。创建状态所用 `kDetMathProfileVersion` 与
`kAngularIntegrationProfileVersion` 应写在 replay/session 的输入契约中。
这是恒定角速度单步运动，不提供 torque、角加速度或刚体动力学。
Core 20 项、Host 5 项验证乘序、非法输入原子性，以及 256/128 步真实
角速度运动检查点回放；见[第五阶段](../../AYDocs/DETERMINISTIC-FLOAT-STAGE5.md)。

### 14.5.3 注册状态会话与输入回放（第六阶段，2026-10-07）

`AYEntity::Determinism` 是依赖 Core + AYReplay 的显式 integration，不给 Core 添加
Replay 依赖。`DeterministicSession` 独占 World Sim/结构推进；现存标准 Host Sim
责任须替换后才能接入（第七阶段提供显式标准 adapter）。单线程、World 晚于 session，关闭 World 会撤销旧 owner。
callback 只访问临时 DetTickContext，不使用隐藏可变捕获或外部副作用。

受管实体仅包含 DetSimTransform、runtime-only DetSimState 和表现 Transform。
自定义权威字段使用注册的 uint64 word blocks，schema/version/field ID 稳定；
不是任意 Component codec。系统按 priority/ID，actor 按 SimEntityId，input/event
按 source/sequence；下一 tick 交付事件，结构命令 tick 末按调用序执行。
销毁 Sim ID 不复用。原生 ID、UUID、RTTI、Transform/alpha 和渲染对象不参与状态比较。

seal 固定 manifest 中的应用/内容/输入版本、软件 dt、数值 profiles、schemas、
systems、RNG seeds 和 global 集。checkpoint 捕获 pose/history/revision/flags、
actor/global words、RNG state/inc、pending events、retired IDs、nextTick。
无效 input/restore 在写入前拒绝；系统错误 fault 后须显式恢复。恢复保持 pose bits，
可重建 Entity，因此按 Sim ID 重新获取表现指针。边界拒绝外部 Sim 写入，不能沙箱
任意 native callback。禁止 callback 修改 World/组件生命周期。

`.rpl` adapter 使用普通 event 0x20001..0x20005 的 manifest/input/witness/checkpoint/
completion，避开旧 raw checkpoint 歧义，Reader 自建 checkpoint 索引。所有内部
payload 显式 LE、有界、带 FNV-1a64；诊断比较完整字段。writer 每 tick 存完整 witness，
reader 恢复最近 checkpoint 后以同一 advance 验证到 seek 目标。单段 256 MiB，最多
100000 records，不实现 delta、分段或 peer 输入收集。缺 seal/未知/损坏记录拒绝。

测试验证 invalid restore 原子性、ID 重建/退役、事件顺序、fault、World teardown、
文件诊断，以及 10000 tick 独立进程录制/实时/回放/5000 checkpoint 继续；反转
注册顺序、改变 Present rate/alpha 与宿主舍入模式，Debug/Release 位型一致。
完整契约与限制见[第六阶段](../../AYDocs/DETERMINISTIC-SESSION-STAGE6.md)。

### 14.6 与网络 / 回放的关系

| 网络模型 | ECS 用法 |
|----------|----------|
| **状态复制**（`AYNetwork` P0） | 可复制 float `TransformComponent`；服务器 Jolt 为权威 |
| **Lockstep / 输入回放** | 仅 Sim 组件参与 checksum；Present 轨本地插值 |

详见 [`AYNetwork/design.md`](../AYNetwork/design.md) 与 [`AYExtension/design.md`](../AYExtension/design.md) §8.1。

---

## 15. 引擎集成与模块引导（2026-07）

### 15.1 渲染链路

```
GameLoop::processVariableUpdates
  → EntitySubSystem::update → World::update → RenderSystem::onStart/onUpdate
  → (demo) onUpdate listener：创建实体、更新 Transform
GameLoop::submitRenderCommands
  → RendererSubSystem::renderFrame
  → RenderSystem::buildRenderScene → RenderScene
  → Renderer::render
```

`RenderSystem` 在 `onStart` 向 `RendererSubSystem` 注册 `SceneBuildCallback`；
每帧由 Renderer 子系统回调填充 `RenderScene`。

### 15.2 `bootstrapModule()`（静态库必需）

MSVC 静态库会丢弃未被引用的 `.obj`（`REGISTER_SUBSYSTEM` / `AY_SYSTEM` 静态初始化 TU 可能未链接）。
因此提供显式、幂等的模块引导 API（`include/AYEntity/EntityModule.h`）：

```cpp
void bootstrapModule();              // 入口：依次调用下列三者
void registerEntityComponents();     // Transform、HealthComponent 类型名
void registerRenderSystem();         // World::registerSystem<RenderSystem>
void registerEntitySubSystem();      // GameLoop::registerSubSystem<EntitySubSystem>
```

**调用时机**：`GameLoop::run()` 之前一次（见 `AYEngineIntegration_Demo`）。

> 不再使用 link-anchor（`extern const int`）方案：namespace 内 `const` 内部链接 + 符号解析 fragile。

### 15.3 组件序列化

| 组件 | 反射宏 | 注册位置 |
|------|--------|----------|
| `Transform` | `AY_PROPERTY` + `AY_FINALIZE_REGISTRATION_METADATA` | 组件头文件 |
| `HealthComponent` | 同上 | 组件头文件 |
| `MeshComponent` | 无序列化字段 | `AY_COMPONENT` 或 `addComponent` 时自动 storage |

`src/AYEntityReflection.cpp` 负责 `World::registerComponentType`（World 查询用），
**不**负责 `SerializerFor`（由 AYSerializer 默认偏特化处理）。

Win32：`Transform` 名称与 GDI 宏冲突时使用 `(Transform)` 括号形式。

### 15.4 源文件布局（当前）

```
AYEntity/
├── include/
│   ├── AYEntity/EntityModule.h
│   ├── AYEntity/RenderSystem.h
│   ├── AYEntity/World.h
│   └── components/
├── src/
│   ├── AYEntityModule.cpp
│   ├── AYEntitySubSystem.cpp
│   ├── AYEntityReflection.cpp
│   ├── AYRenderSystem.cpp
│   ├── AYWorld.cpp
│   └── AYEntity.cpp
└── design.md
```

### 15.5 变更摘要（2026-07）

| 项 | 说明 |
|---|---|
| SparseSet | 按值拷贝 → 指针存储；修复 RenderSystem 读不到 meshPath |
| 模块引导 | `bootstrapModule()` 替代 link-anchor |
| 序列化 | 组件仅用 `AY_FINALIZE_REGISTRATION_METADATA` |
| RenderSystem | 诊断日志（matched / skip / submitted / sceneItems） |
| **P2.1 (2026-07-27)** | **BlendSpace 1D/2D Blend Tree:** `BlendSpaceComponent` + `BlendSpaceSystem@430` + `SkeletonComponent::skinMatricesBlendSpace` + AnimationSystem memcpy pick-non-null；见 §15.7 |

### 15.6 GL-01 系统 tick 顺序契约

`World::registerSystem<T>(priority)` 按 priority 升序排序；`World::update(dt)` 依次
调 `onUpdate`。`bootstrapModule()` 必须在以下顺序内注册系统：

| 优先级 | 系统 | 责任 |
|--------|------|------|
| 0–399 | （未占用） | 留给调试 / 测试 CounterSystem 等 |
| 405 | `OrthoCameraUpdateSystem` (CM-3) | 把 OrthoCameraComponent 写到渲染侧相机源 |
| 430 | `BlendSpaceSystem` (P2.1) | 驱动 BlendSpace1D/2D,写 `SkeletonComponent::skinMatricesBlendSpace` |
| 450 | `AnimationSystem` | tick AnimationPlayer,刷新 `SkeletonComponent::skinMatrices`(BlendSpace 非空时 memcpy pick 非空) |
| 460 | `TilemapAnimationTickSystem` (CM-5) | 按 QPC 墙钟推进每 path 动画表,tick 幂等(同 path 多实体同帧只推进一次) |
| 500 | `SkinnedMeshRenderSystem` | 注册 scene-builder,把 skinned 实体写进 RenderScene |
| 500 | `RenderSystem` | 注册 scene-builder,把非 skinned 实体写进 RenderScene |
| 510 | `TilemapRenderSystem` / `SpriteRenderSystem` (CM-3) | 注册 scene-builder,把 2D 实体写进 RenderScene；tile 经动画 resolve 后按可见层、图集与 tint 分批，语义阴影单独透明提交 |
| 600+ | （未占用） | 留给 Physics / Audio / Script / 工具系统 |

**契约**：`AnimationSystem` 必须早于所有 render 系统（priority 450 < 500），
否则渲染端会读到上一帧的 bone matrices,快方向切换时会出现 1 帧延迟。
同样地，`BlendSpaceSystem` 必须早于 `AnimationSystem`（priority 430 < 450）,
否则 AnimationSystem 的 memcpy pick 看不到本帧的 BlendSpace-base skin matrices,
回退到 AnimationComponent 的单 clip 路径,BlendSpace 的工作就丢了。
2D 车道同序：`OrthoCameraUpdateSystem` 405 < 510、`TilemapAnimationTickSystem` 460
< 510 —— tick 先于 render 消费,渲染侧读到的永远是本帧 resolved 的 tileId
（`TilemapAnimationRuntime::resolve` 的 `resolved[]` 在 tick 内同步刷新）；
否则会画出上一帧的帧（1 帧动画延迟）。

Tilemap runtime v3 不再要求一个组件只绑定一张规则图集。系统先按 layer 顺序读取
resolved Tile ID，再用资源内精确 sourceRect 生成 UV，并以 `(atlasId, tint)` 为最小
draw batch；层级通过相邻 sortingKey 保持稳定顺序。四分格 shadow mask 生成独立透明
几何，颜色取资源内 `0xRRGGBBAA`，因此 Edit 与 Play 消费同一份烘焙数据。v1/v2 资源
继续走组件 `atlasPath/atlasTexturePath` 的旧规则网格分支。

v3 表现缓存以 `(资源路径、chunk 尺寸、layer、chunk 坐标)` 定位 CPU 分组；每组
保存批次元数据和源动画 tile ID 对应的已解析帧。命中时只复用 GPU 网格与材质，
不调用 `buildTilemapChunkBatches`；相关动画帧变化、网格逐出或首次建立才重新扫描
瓦片并生成几何。材质仍在提交时解析，以便运行期材质变化生效。驻留上限同时约束
空区块元数据，renderer 上下文清理会清除整套缓存；资源重载须显式清理动画缓存。
`authoredChunksBatched` 统计实际执行 CPU 分组的区块，和 `cellsVisited`、
`chunkMeshesBuilt` 分别用于辨别扫描及上传成本。回归用例为
`AYEntity2DRenderSystems.authored_tilemap_reuses_static_batches_and_only_rebuilds_animated_chunk`。

**验证**：`unittest/SkinnedAnimationTest.cpp::animation_system_priority_before_render_systems`
在每次构建时跑 `bootstrapModule()` → 枚举 `World::systemCount()` → 断言
三个 priority 值与上表一致。`unittest/AYTest_BlendSpaceSystem.cpp::blend_space_system_priority_before_animation_system`
额外断言 BlendSpaceSystem 430 < AnimationSystem 450。改 priority 是破坏性变更,必须同时更新本表 + 单测。

### 15.7 P2.1 — BlendSpace 1D / 2D Blend Tree（2026-07-27）

`BlendSpace1D` / `BlendSpace2D` 是 AYAnimation 提供的线性单纯形 BlendTree（UE BlendSpace / Unity AnimationBlendTree 1D/2D 等价物）。
本节只记 ECS 集成层；纯算法细节（2D 单纯形算法、tangent-space quaternion blend、bounding-rect heuristic）见
[AYAnimation/BlendSpace.h](../AYAnimation/include/AYAnimation/BlendSpace.h) 的文件头注释。

**组件**（`include/AYEntity/components/BlendSpaceComponent.h`）：

- `BlendSpaceEntry`：单个 sample point 的 spec — `samplePosition`（1D 取 x、2D 取 xy）、`clipPath`、`playRate`、`looping`、`blendSpaceIndex`。
- `BlendSpaceComponent`：`is2D` 切 1D/2D、`entries[]`（≥1 才 `isValid()`）、`sampleInput`、`playRate`、`looping`。

**系统**（`include/AYEntity/BlendSpaceSystem.h`，priority 430）：

- `onUpdate(dt)` 遍历 `World::query<SkeletonComponent, BlendSpaceComponent>()`；
  对每个有效实体：懒加载每个 entry 的 `clipPath`（`_clipCache` 路径缓存，N 个实体共享 clip 只 parse 一次）→
  调 `BlendSpace1D::setSkeleton / setParameter / tick / evaluate`（或 2D 版本）→
  把 per-bone parent-local TRS 提升为 world × inverseBind 矩阵 → memcpy 到
  `SkeletonComponent::skinMatricesBlendSpace`。
- 复用 `AssetBoneCache`（P1.7 引入）做 `(ISkeleton*, boneName) → boneIdx` 的跨 player 缓存。

**SkeletonComponent 扩展**：

- 新增 `Float4x4* skinMatricesBlendSpace = nullptr;` 字段（与既有 `skinMatrices` 平级，独立生命周期）。
- `BlendSpaceSystem` 在懒加载后第一次 tick 时分配；同一 entity 销毁时 dtor 释放。
- AnimationSystem 在 priority 450 memcpy pick：**`skinMatricesBlendSpace != nullptr` 时用它替换既有 `skinMatrices`**，
  作为渲染端读到的"权威 base pose"。这意味着同一 entity 可以同时挂 `BlendSpaceComponent`（base）+ `AnimationComponent.additiveLayers[]`（additive on top），
  AnimationSystem 的 Phase 1b additive 逻辑不变，自动在 BlendSpace base 上累加。

**正交-fields 模型（设计原则）**：

- BlendSpaceSystem 写 `skinMatricesBlendSpace`，AnimationSystem 写 `skinMatrices`，两者不互相覆盖。
- 加法层只走 AnimationSystem 的 Phase 1b，BlendSpaceSystem 不触碰。
- 同一 entity 移除 `BlendSpaceComponent` → `skinMatricesBlendSpace == nullptr` → AnimationSystem 自动回退
  AnimationComponent 单 clip 路径，无需切换 component。

**测试覆盖**：

- 单元：`AYRuntime/AYAnimation/unittest/AYTest_BlendSpace.cpp` — 12 个 case（1D boundary clamp / 2D heuristic / 编辑器 triangulation / nearest-vertex / library-mode / shared skeleton lifecycle）。
- ECS 集成：`AYRuntime/AYEntity/unittest/AYTest_BlendSpaceSystem.cpp` — 6 个 case（priority 契约 / empty-entries skip / skeleton-not-loaded defer / 1D 路径写入 skinMatrices / 2D 路径 / 无变更不重 bind）。
- AYAnimation_UnitTests 471/471 PASS（459 旧 + 12 新）；AYEntityTest_BlendSpaceSystem 57/57 PASS（用 `runSuite("BlendSpaceSystemTests")` 隔离 AYEntityTest 已存在的 ComponentTest::network_component AV flake）。

**Bootstrap 现状**：P2.1 阶段 `bootstrapModule()` **未自动注册** `BlendSpaceSystem` —— 引擎集成侧还在对齐 `registerBlendSpaceSystem()` 的入口时机。
单测里显式调 `registerBlendSpaceSystem()`，未来 §15.2 的 `bootstrapModule()` 改成"无条件注册 BlendSpaceSystem" 时直接补一行即可。

### 15.8 物理参数桥 + ColliderComponent（2026-08-19）

**背景**：RigidBodyComponent 的 `_bodyHandle` 之前没有任何桥接代码创建 body（只有外部场景/手动赋值），
mass / friction / restitution / velocity 字段是死字段。本次补齐 create-time 参数桥，并把碰撞体从无到有建立起来。

**组件**（`include/AYEntity/components/ColliderComponent.h`）：

- `ColliderShapeSpec`：单个形状 spec — `shape`（Box/Sphere/Capsule，枚举值镜像 `ayt::physics::ColliderShape` 但独立，桥接用 switch 映射）、
  `halfExtents`（Box）、`radius`/`height`（Sphere/Capsule）、`isTrigger`、`friction`/`restitution`（material override，Unity 语义挂 collider）。
  **无 offset 字段**：AYPhysics `ColliderDesc` 尚无形状局部变换（Jolt 后端 offset 恒为 identity），等物理层支持再加。
- `ColliderComponent`：`shapes[]`（一个组件 = 一个 body 的全部形状；复合形状 = vector 多条目，避免 per-type 单实例存储改 multi-map）、
  `revision`（与 `Transform::revision` 同语义：mutator（addShape/removeShape/clearShapes）自增；直接改 vector 绕过 →
  桥接层 deep-compare 兜底）。

**桥**（由 `AYEntityPhysicsIntegration` 目标实现）：

- `EntitySubSystem` 只推进 World；独立的 `EntityPhysicsBridge` SubSystem 持有桥，
  并声明 FixedPrePhysics / FixedPostPhysics 阶段。测试用 `setPhysicsManager()`
  注入，生产走 `PhysicsSubSystem::findRegistered()`。
- **FixedPrePhysics `syncEntityToPhysics()`**：
  1. body 无效且 `SyncMode != None` → 用组件字段构造 `RigidbodyDesc`（type 由 static/kinematic 映射、mass、velocity、friction/restitution、pose）→ `createRigidbody` → `setBodyHandle` 写回。失败保持 binding 下 tick 重试。
  2. collider 同步：`revision` 变更或 deep-compare 不等 → destroy 旧 collider 句柄 → 按 `shapes[]` 顺序重建。
  3. pose 提交（EntityToPhysics，revision 快路径 + poseEquals 兜底，与 2859aa2 相同）。
  4. epoch sweep：实体销毁 / 组件移除 → **destroy 自己创建的 body + collider**（修复此前 body 泄漏）。
- **FixedPostPhysics `syncPhysicsToEntity()`**：PhysicsToEntity snapshot → Transform `applySimulationPose`，同时更新组件速度和桥接的速度基线。下一个 FixedPrePhysics 只提交组件的实际速度编辑。
- **所有权规则**：桥创建的 body（`ownsBody`）在 sweep / manager 切换时销毁；外部预置句柄（场景作者）只收养不销毁。
  `shutdown()` 只清表不销毁（PhysicsManager 自身 shutdown 会销毁后端 world 的全部 body，避免子系统关停顺序导致悬垂）。

**注册点**（全部位于 Physics integration）：

- `EntityPhysicsIntegrationModule::registerTypes()` 注册 RigidBody 与 Collider；
  `AY_FINALIZE_REGISTRATION_METADATA(ColliderShapeSpec)` 必须先于 ColliderComponent。
- `ComponentRegistry` 的 scene callbacks 提供 `.ayscene` factory 与序列化入口，
  Core 不再维护 Collider 的硬编码 wire entry。
- 编译期注意：bridge 实现 TU 必须自行 include `<AYPhysics/PhysicsManager.h>` 等实体头 —— `EntityPhysicsBridge.h` 只做前置声明。

**测试**（1132/1132 PASS）：

- `ComponentTest.cpp`：默认值 / revision 自增语义 / 直接 vector 写不 bump（兜底文档化）。
- `EntityPhysicsBridgeTest.cpp`（8 case，Mock 后端命令/载荷捕获 + Null 行为路径）：
  body 创建参数映射（mass/friction/restitution/velocity/pose 逐字段断言 payload）、static/kinematic type 映射、
  `SyncMode::None` 不创建、collider 创建与幂等（二次 sync 零新命令）、revision bump 重建、直接 vector 写兜底重建、
  空 shapes 零 collider、实体销毁连带 body+collider 销毁、外部句柄收养不销毁、2D 路径。
- `AYTest_SceneSerializer.cpp`：ColliderComponent `.ayscene` round-trip（vector-of-struct + enum 序列化首例）。

### 15.9 ComponentRegistry、IModule 与 Core/Integration 拆分（2026-09-02）

组件类型改为启动期显式注册：`ComponentRegistry` 以稳定名称保存 C++ 类型、
编辑器分类、动态增删回调和可选 `.ayscene` 序列化回调。注册表在所有
`IModule::registerTypes()` 完成后由 Host 调用 `seal()`；封存后拒绝新增或
修改描述符，编辑器可以安全枚举并持有描述符指针。

`Entity::addComponent<T>()` 不再按需注册。每个 World 首次创建 T 的
SparseSet 时验证一次 T 已注册，之后 add/get/query 继续直接访问存储。这样既
保留未注册类型的 fail-fast 行为，也不把注册判断放进常规组件访问热路径。

`ComponentFactory` 和场景序列化不再维护第二张硬编码表，而是统一查询
`ComponentRegistry`。场景写入使用注册表中的规范名称，不再依赖实例
`getName()`；因此 `HealthComponent` 的运行时名称 `Health` 也会稳定写成
线缆名 `HealthComponent`。场景保存和读取本身不执行注册，避免在运行期
重新打开类型集合；Host 必须在进入场景生命周期前完成注册和封存。

`EntityComponentModule` 只注册 Transform、SimTransform、Health 等 Core 类型；
`EntityRuntimeModule` 只接管 Entity SubSystem 与 Core systems。Animation、
Render、2D、Physics、Script、Network 的类型和行为由对应
`Entity*IntegrationModule` 注册，因此未选择某项能力时既没有模块节点，也没有
静态库依赖。

旧的 `registerEntityComponents()`、`bootstrapEntityCore()` 与
`bootstrapModule()` 继续复用同一注册表，其中 `bootstrapModule()` 属于完整 facade
兼容路径。生产 Host 在所有模块 `registerTypes()` 后封存上下文中的同一注册表，
类型模块不得在模块路径中自行回退到另一份进程单例。

### 2D 粒子碰撞面的表现层数据流

`AYEntityParticleIntegration` 注册可序列化的
`ParticleSurface2DComponent`。`ParticleSimulationSystem` 每个 Present 帧
从 `Transform + ParticleSurface2DComponent` 建立临时世界 XY 矩形查询：
Ground 查询返回落点上方出生高度以内的最高表面；Sweep 查询返回运动线段
首先进入的 `solid` 矩形。场景查询对象仅在本帧粒子更新期间存活，粒子
运行时只保存选中的高度和标签，不持有 Entity 或组件指针。命中光斑由
表现系统持有，最多 256 个，同时每个粒子实例每帧最多报告 256 次命中。
Sweep 接受恰好在帧末进入矩形的接触。世界空间出生与局部空间绘制均使用
当前 World 的呈现插值系数。CPU 粒子在推进已有存量后使用剩余生存额度。
`loadScene` 批量替换实体后，上一场景的命中光斑立即退出绘制。
组合资源首次准备时应用此前收到的显式 `play()`，恢复合法字段可重启自动播放的内联发射器。

这些区域与物理碰撞体分离，运行在可变表现帧；其命中事件不驱动确定性
Gameplay。当前矩形只使用 Transform 平移，不使用旋转或缩放。俯视模式
将 XY 作为固定落点，另用视觉高度推进，因此粒子的 XY 初速度与重力必须
为零。场景保存几何配置，不保存运行时粒子、命中事件或光斑。

---

## 16. 参考

- [Engine determinism architecture](../../AYDocs/ENGINE-DETERMINISM-ARCHITECTURE.md) — dual-layer Sim/Present, DET-01..08
- [Flecs ECS](https://github.com/SanderMertens/flecs)
- [Entt ECS](https://github.com/skypjack/entt)
- [Unity Entity Component System](https://docs.unity3d.com/Packages/com.unity.entities@latest/)
- [Unreal Gameplay Architecture](https://docs.unrealengine.com/en-US/ProgrammingAndScripting/GameplaySystems/networking/)
- [O3DE Game Entity](https://o3de.org/docs/user-guide/components/)

### 14.5.4 标准 Host/Scene 会话 adapter（第七阶段，2026-10-07）

`AYEntity::DeterminismHost` 依赖 Determinism + Application + Scene + EventSystem，
通过晚声明函数建立，不进入 All，避免 Application→Entity→Application 依赖环。
Core 的 IEntitySimulationDriver 是基础设施：标准 Entity 单个 shared driver 返回
nullopt 选择 legacy Sim，true 提交成功，false 映射 GameLoop 固定步 Blocked。
绑定期间 Entity.requiresOwnerThread 为 true，phase layer 固定在 Host caller 线程。
Controller 的 Scene recipe 显式选择 ordinary / Live / Record / Replay，只有一个
推进 owner；没有故障 fallback。固定 step 比例与 bits、Host simTick 在输入采集前验证。
Live/Record 输入编码后经 Session.advance，Replay 经同一内核校验。

World 持有借用 shutdown observer，驱动/Controller 的 shared implementation 保活。
shutdown 先交换并通知 observer，健康 Writer finish，然后释放 actor/session，最后
World 撤销 owner 和存储。订阅借用 weak state，模块结束移除自己的服务和 driver。
Scene current 变更由 EventBus 和标准边界解析；旧会话先 close，再 configure 新会话。
同 Scene 内容重载需要 stop/restart，禁止 callback 重入生命周期和控制操作。

GameLoop Blocked 不提交固定 tick，暂停并清除欠账；真实 phase failure 仍 fatal。
Live restore / Replay seek 都先暂停；Record 恢复拒绝，存在目的文件拒绝覆盖。
partial callback fault 必须显式恢复；I/O 失败不能撤销已执行 tick。host simTick 与
presentation frame index 只作调度/采集元数据，权威身份为 session.nextTick。
完整行为和限制见[第七阶段](../../AYDocs/DETERMINISTIC-HOST-STAGE7.md)。

### 14.5.5 类型化注册字段（第八阶段，2026-10-07）

DetTypedStateSchema initial 的封闭 variant 类型映射到显式固定 wire code，
不以 variant index、RTTI 或 sizeof 作为持久身份。Session 拷贝 descriptor，
legacy/typed 共用 schema ID 空间；逻辑 field ID 保持稳定，多分量字段保存
2/3/4 canonical lanes。DetSimState 的 words 继续作为内部显式持久化存储，
业务 typed access 返回值副本并校验 field type；typed blocks 禁止 raw span。
字节 codec/初始 defaults/回调访问共用验证规则。字段写入先预检后全量替换；
callback 非法 typed access 设置 sticky fault，即使 catch 也不能提交该 tick。

含 typed fields 的 manifest 2 保存每 field 的 type 和 default lanes，legacy-only
仍生成原 manifest 1；checkpoint envelope 1/.rpl v2 不变，无隐式迁移。
decode 完整解析有界 manifest、profile、field/default 和 actor/global shapes，
最后才替换输出；restore 进一步要求封存 manifest 完全一致，再原子预检恢复。
diff 将每个 lane 映射回逻辑 field ID + zero-based lane；scalar 为 lane 0。
整数固定-width bit pattern 零扩展到 u64，binary32 只用低 32 bits，bool 0/1。
非有限 binary32 拒绝但 signed zero/subnormal 保留；raw quaternion 只要求有限，
rotation 入口继续负责旋转有效性。EntityRef 是可空/未解析 stable ID，非 ownership。
128 logical fields/schema，最多 512 lanes，仍同时受 manifest/checkpoint byte budgets 限制。
Windows typed Host 10k 四进程/Debug-Release 和 legacy golden 验收见[第八阶段](../../AYDocs/DETERMINISTIC-STATE-STAGE8.md)。

### 14.5.6 软件 Float32 2D 碰撞（第九阶段，2026-10-07）

实现位于既有 Determinism target，不增加 Core 的依赖。Math DetGeometry2D
负责 value-only closed-ray/strict-sweep profile 1；Entity 安装 typed body fields
及全局 policy/pair-history。所有 actor/schema/system 身份稳定，双向 mask、
min.x/ID broadphase、canonical pairs、time/axis/ID 窄相次序明确。
每 tick scratch 先解 kinematic/static AABB，法线轴速度清零、切线滑动，接触
重建后最多 16 ULP 向外调整并复检；无 initial penetration/depenetration。
计算 final positive trigger overlap，再 merge 旧/新有序 pair 生成下一 tick 事件。
容量和语义验证先于本系统 pose/history 提交；emit 总 budget、前序 callbacks 和
kernel history 仍按 session fault/explicit restore 契约处理，不声称全 tick 自动回滚。
Typed restore 验证表示；profile/policy/跨字段 history/body 语义在 callback 前检查。
无持久 proxy 缓存，checkpoint 直接保存 typed bodies/globals 与 pending events。
24-byte LE event profile/phase/u64 pair 是 session payload，现有 manifest 2 /
checkpoint envelope 1 / replay v2 不变。默认 schema 4/5、system 30、event 0x30001；
geometry/collision profiles 和 policy defaults 入 manifest，改变拒绝跨配置恢复。
64 active bodies / 61 trigger pairs 硬上限，XY translation only；未来动态刚体、
旋转/3D shapes、连续触发 crossing 和网络/脚本需另立阶段。验收见第九阶段文档。

### 14.5.7 语义校验与访问成本（第十阶段）

Typed schema 注册时编译 DetStateLayout，字段二分定位，读取不分配 defaults。
边界 outside-write 检查直接比较注册 bits/container，诊断 API 保持首字段/lane。
纯只读 validator ID/version 表在 manifest 3 的 global table 后、FNV 前编码；
u32 count + sorted (u32 id,u32 version)，1..64，非零唯一 ID/version。
无 validator 时保留 manifest 1/2；manifest 3 总是包含 typed/Word type codes。
表示验证后执行 callback，异常/拒绝包含 validator ID；Session 重入拒绝是 sticky。
tick 在 scratch checkpoint 应用 spawn/despawn/events/nextTick 再验证，合格后提交
World 结构与 last witness；前序 callbacks 的字段写入仍需显式 restore。
不可把可访问的 const checkpoint 当作 C++ 沙箱；纯函数/版本维护是调用方契约。

### 14.5.8 网络输入/状态屏障（第十一阶段）

DetLockstepBarrier 是 std-only 固定 roster 协议；Session adapter 保持 Core 不依赖
Network，INetwork sendTo helper 由使用者显式链接。握手包含初始 tick/hash、
完整 manifest、规范 roster 和 window/buffer 参数。每条消息 header 是 magic
0x4c534441/profile1/sessionId64/epoch32/member32/kind32/tick64/bodySize32，
末尾 FNV64；kind 1 Hello、2 Input、3 Hash。LE、48-byte envelope、有界解析。
current input + hash barrier 防止缺员/分歧继续；输入 source 必须属于成员，合帧
重走 Session canonical validation。Hash 是 full checkpoint FNV，不是认证。
history/future/buffer 限制固定；retain+resend 修复乱序/重复/应用丢包，不无限缓存。
配置和 handshake 不进入 gameplay checkpoint；恢复 agreed state 后新 epoch 重建。
Wall clock/connection/member admission/timeout 层独立，输入与完整 state 复用 replay。

### 14.5.9 相对运动与连续触发（第十二阶段）

Profile 2 显式选择，body/history schema versions2，history 增加 field7 bool
extended=true 和 field8 u32 contact-pass budget；1–60 slots 保持 ≤128 fields。
同一全局残余时间找全部 solid pair relative delta 的最早 sweep，time、X/Y、
stable pair 次序固定，共同推进并更新 residual；双 Kinematic 法线等权平均，
MovingObstacle 无限质量规定运动，固定 Static 零速度。接触 snap 继续最多16ULP。
保留每个同步运动段 before/after scratch，trigger 使用相对分段 swept interior
检测。只对 previous/current 均 absent 的 transient pair 发 Enter+Exit；多次
leave/reenter 聚合，不宣称逐 TOI 回调。current+transient 先过 pair budget，
pair/phase 排序后统一提交 pose/history/events，无未注册的持久缓存。
纯 validator 检查 finite/body/cap/policy/history/已发行 stable IDs/payload 和
solid penetration；manifest3 绑定 systemId/version2 validator，旧 profile1 无变化。
迭代上限/挤压/未能表示的运动拒绝，未解决冲突不返回伪成功；tick 显式 restore。
各 body 表现/网络/replay 继续使用同一 registered checkpoint 闭包。
# Stage13: shared Session storage and standard Host network owner

The same Session/typed-state/wire/collision/lockstep source is compiled into
AYEntity::DeterminismKernel. Owned registered actors retain the actual
DetSimTransformComponent/typed blocks. Private DetSessionStorage separates
actor storage only; AYEntity::Determinism adds the World topology/lifetime adapter
and replay file integration. World and owned execution compare complete canonical
bytes including structural operations, RNG, events and restore.

Host recipe.lockstep owns one coordinator. A missing ready barrier returns fixed
Blocked before committing Host or Session tick, caches exactly one local input,
and freezes the latest committed presentation pose. External owner-thread packet
ingress resumes only a network wait, preserving explicit controller pause/step.
Live resetNetwork validates an agreed checkpoint/newer epoch, pauses and resets
the protocol; no live Record history rewrite or Replay network owner.

Logic profiles enter manifest4 as sorted stable ID/version/u64 identity (max64),
with an optional empty validator table. Manifests1..3 retain old bytes when no
logic identity is registered. See the stage13 project document for format,
portable actual Session/collision golden gates and standard Host/network process tests.

Native acceptance run 37653449840 passed all four GCC13.3/Clang18.1 x64/ARM64 jobs:
actual shared Session and both solver profiles, 10000 ticks and 5000 checkpoint replay,
legacy/extended complete hashes match the previously verified Windows Host.
Full engine Host presentation and AYNetwork transport remain Windows integration gates.

### 14.5.10 Bounded rollback, prediction and recovery (Stage14)

The shared kernel contains DeterministicRollback and DeterministicRollbackNetwork.
The core stores boundary checkpoints, canonical per-member actual frames, used
merged frames and the last actual predictor seed retained on eviction. Replay
rebuilds guesses from nearest EARLIER real frames, advances the same actual Session
callbacks and replaces speculative witnesses. A matching late frame needs no replay
when subsequent merged frames remain equal. Current complete input cannot bypass
older unconfirmed gaps. Execution/budget failure restores pre-operation registered
state and faults the owner; no rollback of external effects or C++ hidden captures.

Input-confirmed and all-peer-hash-verified boundaries are distinct. Only confirmed
state is hashed/published; predicted state does not trigger terminal divergence.
Effect IDs are epoch/emissionTick/stable producer/sequence. Sim delivery remains
next-tick, presentation drains copies only when committed; replay never redelivers.
The application owns reliable dispatch after draining. InputDelay bootstraps neutral
frames then samples nextTick+delay exactly once per forward Host tick.

Network uses a separate profile1 LE/FNV envelope, fixed roster and normalized
prediction policy in hello. Prediction/historical verification both bound progress.
Trusted recoveryMember explicitly begins a strictly newer epoch from latest confirmed
checkpoint. Bounded chunks stage checkpoint plus canonical old-epoch event journal;
complete checksum/manifest/state/presentation-frontier validation precedes restore,
new roster hello precedes advancement/event delivery. Undelivered events are repaired,
played effects are skipped. Journal expiry is rejected, never silently loses effects.
No authentication, authority election, dynamic membership or timeout policy.

Standard Host Live recipe.rollback owns this coordinator exclusively. Record/Replay
or simultaneous strict lockstep rejects before configure. Resimulation ingress changes
no Host scheduling tick or input sampling. Horizon wait uses fixed Blocked; external
input/new-epoch handshake resumes only network wait, preserving manual pause.
Protocol shape, canonical-byte budgets and portable/Host evidence are in Stage14;
checkpoint/input/.rpl and sealed Session manifest formats remain unchanged.


## Stage15: confirmed rollback recording and reproduction

Link Determinism and include DeterministicRollbackReplay.h. The recording writer
observes verified retained history, never advances/restores Sim and never writes
predictions. Host Record+rollback syncs on ingress/forward/recovery, seals only the
verified prefix, and records speculative head metadata. Host Replay auto-detects
schema2; seekRollback(epoch,nextTick) and confirmed effects use the same controller.

Existing .rpl container header.version=1 (current v2 player) gains adapter schema2 event0x20006: bounded LE/FNV
profile1 initial state, real input+witness, epoch recovery snapshot+repair events,
and completion seal. Schema1 is unchanged. Recovery may skip unavailable real
input; segments expose skippedTicks, gap interior seek rejects, and snapshot gaps
are trusted recovery rather than proof of simulation. Matching checkpoint/manifest
and monotonic epoch/frontiers are validated before playback; missing seals,
corruption, unknown records and incompatible witnesses fail. Bound: 256 MiB stored
and decoded, 100000 container records, each adapter record <=8 MiB. No file rotation.

Recorder sync must run after every network mutation/before recovery; failures stop
recording. Reader seek clears pending effects and suppresses seek replay; backward
playback needs presentation reset. Tick/confirmation/verification frontiers,
rollback/replayed/last/max depth, speculative forward ticks and canonical history
bytes are observable without writing Sim. Counters reset per epoch; byte count is
not allocator heap size and network transfer buffers are separate.

AYTest_DeterministicRollbackReplay covers prefix sealing, unsealed/overwrite and
corruption rejection, exact effects, epoch seek, changed-logic first-field diagnosis
and asymmetric snapshot-gap recovery. The actual Host/AYNetwork worker runs a
10000-tick typed/RNG/topology/collision example, delayed/dropped/reordered inputs,
epoch2 recovery, confirmed recording/replay/seek and diagnostic CSV output.
See [Stage15](../../AYDocs/DETERMINISTIC-ROLLBACK-REPLAY-STAGE15.md).

The offline AYEntity_DeterministicRollbackReplayWorker accepts recording.rpl, expected.state and optional epoch/nextTick; verifies full bytes and event identity trace, prints segment/gap/first-field diagnostics, without Host/network.

## Stage16: egress scheduling boundary

The portable scheduler stores payloads once, with at most eight delivery records,
and atomically replaces the complete current owner retransmission set. Exact-byte
identity preserves per-peer accepted timestamps; obsolete history/epoch/recovery
chunks retire on sync. Resource failure rejects replacement without losing old
work. Payload bounds exclude allocator/metadata; replacement can hold two sets.

Each external frame pumps independent member token buckets and byte/packet attempt
budgets. Failures consume budget, RetryLater sets bounded retry backoff without
marking accepted, Disconnected parks until explicit resume, unsupported/permanent
rejection or sender exception faults this scheduler. No Session mutation or hidden
clock. Weighted realtime/recovery cursors service unsent before due resends within
each lane; a selected large packet accumulates credit instead of starving forever.
Network send acceptance does not acknowledge protocol delivery. Retained periodic
resends repair loss; registered Sim still controls confirmation/recovery.

The trusted-local profile1 classifier routes hello/input/hash to realtime and
recovery chunks to bulk. Existing wire/profile, hashes, checkpoints and replay
formats are unchanged. The Windows Host process uses the public scheduler and
checked AYNetwork path; portable tests bound in-flight queues and inject loss and
backpressure across 10000 ticks and multi-chunk epoch recovery.

## Stage17: automatic replay file segmentation and indexed seek

Opt-in `DetRollbackReplayArchiveOptions` on writer.begin or Host recipe.rollbackArchive
(Record+rollback only) rotates complete records by byte/count budgets. Healthy finish
publishes .rpi; each physical .rpl remains independently sealed schema2. Reader files()
exposes physical metadata; segments() remains logical recovery epochs. Indexed seek
loads a bounded target file, silently replays, rejects gaps; continuous transitions
preserve exact state and emit boundary effects once. One decoded file retained, two
temporarily during replacement. Missing/corrupt files fail before use; partial output
is not automatically salvaged. Fresh single-writer output and immutable playback.
Defaults64 MiB/10000 records; hard per-file256 MiB, index16 MiB/65536 files/epochs.
See [Stage17](../../AYDocs/DETERMINISTIC-ROLLBACK-ARCHIVE-STAGE17.md).
Windows x64 MSVC Host/replay regression: Release8.70s, Debug144.49s; actual dual
process network/archive + offline playback/seek589.45s PASS. Each archive11 files,
10000 ticks/30910 exact events; Release independently reads both Debug archives.

## Stage18: offline interruption recovery and archive inspection

Link `AYEntity::Determinism`, include `DeterministicRollbackReplay.h` and call
`DetRollbackReplayArchive::inspect`, `scan` or `rebuildIndex`. Build
`AYEntity_ReplayArchiveTool` for `ayreplay inspect|scan|recover|rebuild` JSON CLI.
Scanning derives ordinal filenames from .rpi/.rpi.partial, ignoring source index
bytes. Stop at the first missing/invalid/discontinuous/budget segment; retain only
independently sealed files. Rebuild copies into a NEW directory, verifies hashes
and serialized metadata, then publishes profile2 .rpi. Original files stay intact.
Recovered prefixes remain explicitly marked by Reader.recovery() and Host
replayRecovery(), even when atEnd()/playbackCompleted(). No unsealed-tail salvage,
gap skipping, Sim execution proof, authentication or power-loss durability promise.
Inputs/output must be quiescent. Budgets and naming rules remain Stage17's.
Profile1 writer and schema2 .rpl stay unchanged; older readers reject profile2.

ArchiveChecks covers a process exiting without destructors, malformed recovery
metadata, lost/corrupt index, middle gaps, truncated tail, discontinuous splice,
exact prefix state and source preservation. Fixed checked-in Windows 128-tick,
five-file/two-epoch archive and state/event byte oracles are read by native CI
with actual AYReplay/AYIO/LZ4 adapters. Full Host/AYNetwork remains Windows-only.
See [Stage18](../../AYDocs/DETERMINISTIC-REPLAY-RECOVERY-STAGE18.md).

## Stage19: executable regressions, witness comparison and short repros

Include `DeterministicReplayRegression.h`, link `AYEntity::Determinism`. Supply an
application factory returning a fresh configured/sealed Session to `verify` or
`runnerMain`. `compare` sequentially compares logical input/state/event records,
ignoring physical segmentation and restart layout; equal recorded witnesses are
not an executable proof. Reports distinguish version/initial/input/state/event/
recovery/range/file/execution/budget failures, with exact stable field/input details.
Trusted recovery gaps and event repair remain explicit, separately counted; recovered
prefix flags persist after successful verification. No Sim is invented from a file.

`writeArtifacts` publishes report.json in a NEW directory. Locatable failures also
export independently sealed schema2 left/right_000.rpl cases (previous full
checkpoint plus one input/recovery), original manifest and available actual state.
These are constructed diagnostic cases, not full original sessions. Re-reading
checks reported record identity. Registered-state closure is required for a
one-step repro; hidden callback/external state cannot be reconstructed.

`ayreplay verify SOURCE RUNNER NEW_DIR [TIMEOUT_MS]`, `compare LEFT RIGHT NEW_DIR`
and `reproduce PACKAGE_DIR RUNNER NEW_DIR [TIMEOUT_MS]` complement Stage18 commands.
The tool uses AYPlatform owned shell-free processes, default300s/bounded output;
exit0 without a bounded protocol report is rejected. Application runners use
`--ayreplay-verify SOURCE NEW_DIR`. Global logical record and decoded artifact
budgets apply, in addition to existing file/record bounds. Inputs stay immutable.

ReplayRegressionChecks executes the fixed Windows archive, checks layout-independent
equality and input/state/event/version/gap/range distinctions, source identity,
budgets and short repros. ReplayRegressionProcesses injects an epoch2/tick96 fault
after physical transitions; an independent one-tick run must reproduce all difference
fields. Spaced/special paths, deadlines, missing runner/report and bad arguments are
tested. Native CI uploads reports, repros, actual state and exact module/root revisions
even on failure. See [Stage19](../../AYDocs/DETERMINISTIC-REGRESSION-STAGE19.md).

## Stage20: simulation fault boundaries, immutable queries and seed campaigns

Tick-context failures share the existing sticky access-fault path. A callback may
catch an exception for diagnostics, but cannot turn an invalid context access or
request into a successful tick by returning true. Pose, legacy/typed actor/global
state, RNG and spawn/despawn/emit paths use this rule. Malformed or over-budget
requests do not append; successful earlier writes/requests are not rolled back
automatically. The Session remains faulted at the unchanged tick boundary and
rejects checkpoint/advance until a valid explicit restore. Restore clears the
fault and transient request/event accounting. Pre-tick invalid input still follows
its existing rejection contract, without making a previously healthy Session faulted.

Structural identity validation stays deferred and ordered. A well-formed request
to spawn an existing/retired stable ID or despawn an unknown nonzero stable ID can
be appended, but the prospective boundary must reject the resulting topology
before structural commit. It must not be documented as a successful mutation or
as an immediate malformed-request check. This preserves spawn/despawn ordering,
retired-ID rules, the existing restore contract and checkpoint/wire profiles.

Event accounting is tick-wide, including all producer callbacks, rather than a
per-context allowance. Each command costs payload bytes plus its 16-byte canonical
header. Count (1024), aggregate bytes (65536), type, individual payload and sequence
limits are checked before copying/appending a command; counters advance only after
successful append. A single 65520-byte payload, two 32752-byte payloads from different
producers, or 1024 empty commands are legal upper-bound cases. The next command is
rejected and faults the tick even if the producer catches that exception. Directed
checks also exercise malformed requests, missing accesses, deferred topology, later
system suppression, blocked checkpoint/retry and canonical equality after restore.

### Scene query acquisition and validation

`DetCollisionQuery2D` is a bounded immutable value facade over registered collision
bodies, acquired from `DetTickContext` during a system callback or from a matching
Session checkpoint at a quiescent boundary. Use the exact installed collision
policy. The checkpoint path reads the manifest, checks numeric profiles and exact
body/history schema identity (schema ID/version, field IDs/types/lane widths),
validates policy globals/body lanes/history ordering and restores each represented
pose through its snapshot validity checks. Disabled bodies do not enter the copied
proxy list; active bounds must remain valid after software XY arithmetic and must
fit `config.maxBodies` (hard maximum 64). Invalid data/capacity is rejected rather
than yielding a truncated scene. This is collision-data validation, not application
logic/content compatibility, authentication or an arbitrary user-validator proof;
file decoding alone does not establish the application factory contract.

Capture copies stable ID, represented XY bounds, layer/mask and trigger status.
It stores no World/context pointer, authority outside registered state or hidden
mutable cache. A callback capture observes preceding writes in (priority,id)
system order; a boundary capture observes the supplied checkpoint. Capturing again
after movement or restore is required to query the new state; older copies continue
to describe their original state. Query operations do not mutate poses, RNG,
collision history, events or the originating Session. Offsets are world XY;
rotation, scale and Z do not transform these axis-aligned shapes.

### Exact geometric query contract

The facade retains AYMath's software Float32 geometry semantics, without epsilon
or native physics. `overlap(box,filter,interior)` returns every matching stable ID
in ascending order; the default is closed overlap, including face/corner touching,
whereas interior overlap requires positive intersection on both axes. Raycast is
the finite closed segment `origin + displacement*t`, `t` in [0,1]. Zero displacement
is handled explicitly; an inside/boundary start returns fraction zero and zero
normal. Sweep requires a positive-area moving box; initial penetration is reported,
inward face entry blocks, outward/tangent face motion and grazing corner contacts
do not block, and a true entry at the segment endpoint does block. Every target is
frozen at capture, including moving obstacles; this does not predict target motion
or perform collision response.

Ray/sweep return all matching hits ordered by software fraction, axis, then stable
ID. Exact geometric entry-time ties select X; signed zeros follow software numeric
comparison. Filtering is reciprocal (`body.mask & filter.layer` and
`filter.mask & body.layer`), with nonzero query layer, intentional empty mask zero,
optional ignored stable ID and trigger inclusion by default. Capture validates
bodies before filtering, so filtering cannot conceal invalid represented data.
Queries validate their own arguments even for an empty scene. Invalid shapes,
policy/filter, represented bounds or unrepresentable coordinate differences throw;
quotients outside binary32 range may use software infinities to classify intervals
outside the segment. Callers receive no partial result vector on an exception.
A caught pure geometric query exception does not set the
context access-fault flag. Illegal context reads made during capture remain sticky;
an uncaught capture/query exception faults the normal system execution path.

### Sustained simulation verification and diagnostics

The campaign constructs three fresh owned/sealed Sessions per seed. The forward
lane receives all true inputs. The corrected lane receives Hold/Zero/Omit member
prediction with bounded late arrivals, shuffled ingress, duplicate contributions
and explicit replay-history probes. The restore lane receives true inputs and
returns to seed-selected earlier checkpoints, replaying each boundary. Reversed
schema/RNG/system/actor registration order must produce identical canonical state.
Rational dt, command payload lengths, registered structural decisions, RNG draws,
typed fields, collision trigger histories and restore points vary deterministically
with the seed. Callback captures contain immutable policy only; mutable simulation
authority remains registered in the Session.

Forward/restore checks compare complete canonical checkpoint bytes. Every newly
confirmed corrected boundary must match the forward reference, not merely its
final checksum. Committed events must match epoch/tick/source/sequence and payload,
and repeated drains must be empty after delivery. Intermediate references are
pruned only outside both confirmed comparison and rollback needs. The harness uses
16..48 history ticks, a 16 MiB canonical history budget, 2..6 arrival-delay ticks,
4..8 prediction ticks, eight future-input ticks and at most 8192 forward ticks per
case. Fresh Sessions and references are discarded per completed case, so sustained
mode does not accumulate every case's state in memory. These are harness limits,
not a claim that arbitrary application callbacks have bounded allocation.

The executable accepts `--seed` (UInt64, default 1), `--cases` (1..1000000, default 8),
`--seconds` (0..86400, default 0), optional `--ticks` (16..8192; default 256..512 per
seed), required `--output DIRECTORY`, and `--context-only`. Unknown/missing/invalid
arguments exit 2. It creates a fresh run directory under an ordinary output directory.
With positive seconds, the steady-clock deadline and minimum case count must both
be satisfied; it finishes a whole case, then advances the seed, without sleeping to
consume time. Context-only mode runs the directed fault checks without seed cases.
The fixed seed189145/ticks16 test forces an idempotent tick0/member1 bootstrap
duplicate in every case: a valid short random schedule could contain no duplicate,
so this is a coverage-harness correction rather than an engine regression.

Schema1 `progress.json` is updated at case boundaries approximately every 15 seconds
and at completion/failure. It records base/last/next seeds, requested time, minimum
cases, elapsed time, cases/ticks, checkpoint/event comparisons, restored ticks,
rollback/replay/duplicate counts, last hash and output path. Updates are operational
progress, without atomic publication or power-loss durability promises. A failure
report records seed, case length, failing tick/lane, first available canonical field
difference and a complete `--seed S --cases 1 --ticks N --output NEW_OUTPUT_DIRECTORY`
recipe for the same executable. Available before/expected/actual checkpoint and
canonical input bytes are saved as localization witnesses; a corrected-lane failure
can depend on ingress/history, so those binaries alone are not universally a one-step
reproduction. Exit 0 means pass, 1 regression/harness/setup failure, 2 bad arguments,
and 3 failure while publishing diagnostic artifacts.

`AYEntity_CollisionQueryChecks` adds directed geometry/filter/order/capture/restore
checks and seeded independent integer oracles for overlap, ray and sweep. Root and
portable builds register it alongside `AYEntity_ContextFaultChecks`,
`AYEntity_SimulationCampaign`, `AYEntity_SimulationCampaignShortCase` and
`AYEntity_RunnerReportChecks`. The external runner now uses a bounded structural
JSON protocol check for required fields, source identity, result/recovery consistency
and exit status; malformed/duplicate-key/trailing reports cannot become success
through matching text. Existing legal reports remain within the protocol. See
[Stage20](../../AYDocs/DETERMINISTIC-SIMULATION-STAGE20.md) for its complete contract.
That record tracks actual build, sustained campaign and cross-platform acceptance
separately from the implementation contract, retaining incomplete and failed runs.
Portable rollback validation retains identical fixed workloads across configurations;
Debug has a 1500s budget for checked iterators/unoptimized execution, Release 240s.

## Stage21: registered character movement and platform support

The character facade composes a pre-intent callback, the existing profile2 relative
collision solver and a post-settlement callback in one priority. Default system
IDs are 20/30/40; input precedes pre, and consumers follow post. Installation
preflights schema/system/validator/logic-profile collisions and capacity before
registration. Policy/schema/profile hashes enter the manifest, and a registered
semantic validator binds policy globals and each actor policy to the installed
immutable configuration. Installation must precede actors/seal; allocation failure
during registration can leave partial configuration, requiring abandonment.

Only collision advances pose. Pre approaches the held target own X speed using
acceleration/deceleration, applies downward gravity/fall limits, recognizes top
support, consumes the jump request and writes body world velocity. Post uses the
solver response to settle own velocity and support. Ground adhesion extends a
downward velocity intent toward the still-overlapping previous support; the same
solver resolves obstacles and continuous trigger crossings. It does not teleport
or add a second position writer. Jump resets own Y to jumpSpeed after gravity,
then optional inheritance adds the carrier; support recognition is suppressed for
the complete jumping tick. Zero jumpSpeed disables the request while retaining
support, and zero gravity/maxFallSpeed are valid.

Support requires reciprocal collision masks, positive horizontal overlap and a
solid Static/MovingObstacle top face. Candidate ordering is gap then stable ID.
Probe distance identifies candidates; actual grounded state additionally requires
explicit contact tolerance and nonascending relative Y. No implicit host-float
epsilon or frozen moving-target sweep is introduced. A snap cannot manufacture
grounded state for an open gap beyond tolerance. Direct support changes replace
the carrier without an old-platform velocity kick.

Own velocity excludes active carrier velocity. Each pre adds the full carrier XY
velocity once; each post subtracts the applied carry from solved velocity. The
horizontal settlement clips this result to the intended direction/range so a wall
blocking a platform cannot manufacture reverse own velocity. Discard removes the
carrier on release/jump; Inherit transfers the last observed carrier once. Repeated
inheritance and solver pushes are bounded: own X by maxHorizontalSpeed plus
maxPlatformSpeed, own Y by jumpSpeed plus maxFallSpeed plus maxPlatformSpeed.
These bookkeeping caps affect subsequent motion rather than the solver's already
solved pose. The next pre also limits downward own Y by maxFallSpeed. Unrepresentable
motion still follows the collision failure contract.

Enable/ground/support/own velocity/carrier velocity, held target, jump request and
support boundary stamp are typed fields. Temporary applied-carry/intent/jumped/
snapped fields are registered for intra-tick authority but must be zero at every
committed boundary. Disabled actors have canonical zero controller state and keep
ordinary collision behavior. A despawn queued during the tick is invisible to post;
the checkpoint may contain a freshly stamped retired support ID for one boundary,
which the next pre releases. Unknown/unissued IDs, stale stamps, invalid enabled
bodies, policy mismatch and invalid finite speeds reject restore atomically.

Pure invalid input throws before writes; catching it cannot make the input applied.
Illegal context access remains sticky, and uncaught executing errors fault Session.
Applications must not write private intent fields, body velocity after pre, or pose
outside the collision owner. The profile retains collision's maximum 64 bodies and
axis-aligned world XY boxes. No step-up, slopes, one-way/capsule/rotated shapes,
dynamic mass/friction, crouch, coyote/buffered jump or 3D behavior is implied.

The directed portable gate combines hand-computed motion boundaries with a shared
2048-tick dyadic-lattice oracle and explicit trigger payloads. It compares complete
canonical checkpoints under reversed registration, restore continuation and actual
late-input rollback, with exact confirmed-event identities and repeated empty drains.
Real replay/archive artifacts and standard Host process checks provide separate
integration coverage. Host runs use 1/64 versus 1/128 presentation frames, live
pause/restore/single-step and checkpoint seek. See
[Stage21](../../AYDocs/DETERMINISTIC-CHARACTER-CONTROLLER-STAGE21.md) for executable
recipes and actual acceptance evidence. Local Release passed16/16 portable gates.
The new controller passed Debug and AddressSanitizer with identical fixed2048-tick
summary/hash, and standard Host process/portable checks passed Release/Debug. The
first descending-platform fixture had an invalid jump premise and was repaired to
a legal initially supported state without changing production behavior. The first
AddressSanitizer run exceeded the ordinary240s budget; its preserved retry passed
in240.87s with a separate900s instrumented budget. Debug uses600s; ordinary native
Release remains240s and every configuration keeps the full workload. These checks
cover fixed3-tick corrections and a single-member logical archive owner; they do not
claim new real network transport or native Linux/ARM64 Host integration. Native
shared-kernel acceptance and any remaining checks are recorded separately in Stage21.

## Stage22: registered practical movement and one-way top planes

The advanced controller is an explicit opt-in. Controller profile2/state+policy
version2/new implementation fingerprint requires collision profile3 with
`extended=true` and `oneWayPlatforms=true`. Legacy default identities and semantics
are kept; new options cannot be silently applied to a profile1 controller. The
existing numeric, geometry, input/checkpoint/event and replay wire versions do
not change. Manifest identity rejects mismatching policy/state/code semantics.

Collision profile3 appends registered `DetBodyOneWay` and `DetBodyIgnoredOneWay`
fields. One-way flags are legal only on solid Static/MovingObstacle bodies; an
ignored stable platform reference belongs to a solid Kinematic body. Unknown,
self and alive non-platform references fail semantic validation. Retired IDs are
never recycled. The body/history schema versions and history profile field bind
new semantics without adding redundant history fields, preserving the128-field
history budget and60-pair extended limit.

The relative solver uses an exact software top-plane sweep for one-way pairs.
A candidate requires actor bottom at/above the top, negative relative Y and
strictly positive X overlap at the crossing fraction. Stable pair/time/axis order
and prescribed moving-obstacle normal response are retained. Side/bottom/inside
passages are intentional; ordinary solid penetration remains invalid. Trigger
traces still use the actual solved path, and geometric scene queries continue
returning shapes independently of directional blocking rules.

Advanced windows use registered bounded tick counters, never elapsed host time.
A buffer of N retains the press pre and N future pre opportunities; coyote N gives
N pre opportunities after loss of ground. Consumption clears the window. Held
jump/drop samples and rising-edge latches are persistent registered fields, with
explicit false release; one held press cannot replay as repeated actions. Drop
requires a current one-way support, clears jump/grace/snap and records the ignored
identity. Its timer and actual clearance both govern release. A fresh drop boundary
stamp admits only the explicit deferred-despawn transition before the next pre
clears it. The collision body reference is the single stored ignore identity.

Standing half/offset are registered, captured on initial pre or explicitly authored
for later enabling/spawn. Crouch scales halfY and translates offsetY to preserve
the bottom face without writing pose. A candidate must have positive represented
area and exactly equal current/candidate foot minY bits. Pure nonrepresentable
geometry keeps the complete old stance/shape; it does not fault otherwise valid
input or search adjacent ULPs. Normal collision begin/set-position history still
advances; unchanged current pose does not mean an unchanged complete ActorSnapshot.
Stand-up expansion inspects current solid
reciprocal-mask geometry, including one-way geometry, and changes neither stance
nor shape if obstructed. Earlier stable-ID shape changes are visible to later
actors in the same deterministic pre scratch scene. Validators bind stance to the
represented body shape and reject invalid counter/latch/policy combinations.

Portable directed fixtures and full-checkpoint continuations cover window edges,
one-way traversal/drop, low roofs, restore and late-input correction. Real file
recording, indexed segments and cross-file seek share this registered closure.
The executable example uses actual standard Host/module startup, input encoding
and read-only presentation. Tests and actual local results are linked in
[Stage22](../../AYDocs/DETERMINISTIC-CHARACTER-CONTROLLER-STAGE22.md); final native
VM execution remains explicitly deferred and is not substituted by local passes.

Windows local acceptance on2026-10-11 passed Release17/17 portable gates, focused
Debug/AddressSanitizer legacy+advanced checks and standard Host Release/Debug.
Advanced256-tick final hash14226949613902538608 and all257 complete checkpoint
rows/30 events/manifest bytes match across five builds. Standard Host512-tick
final hash16517448268532947218, all four state files, full live/record/replay traces
and seek256 suffix agree; its actual seven feature counters are nonzero.
First stance test incorrectly expected normal previous-pose/revision metadata
not to advance; the assertion was corrected without changing engine behavior.
Low-concurrency retry resolved the initial compiler heap exhaustion. Two trials
had an approximately11-hour progress gap and timeout; unchanged actual runtime
retries passed (legacy ASan208.31s, Debug Host39.95s), retaining original failures.
These elapsed gaps are not sustained campaign evidence. Windows skips one POSIX
mode000 runner-report fixture; neither that fixture nor native VM execution is
claimed as passed by these local results.

## Stage23: streamed advanced-character behavioral campaigns

The campaign reuses the production controller2/collision3 and registered Stage22
descriptors without changing numeric, manifest, input/checkpoint or replay wire
contracts. Every seed starts fresh owned baseline/corrected/restored Sessions.
Immutable policies vary held timing, integer windows, platform direction/stable
IDs, commanded horizontal speed, authored displacement, topology timing and
contribution arrival order. Reciprocal-mask-separated bodies and wide supports
keep the random scene legal; arbitrary crush/teleport inputs are not generated.
The separate prescribed-one-way roof template has an explicit expected fault and
ignored-ID positive control, followed by explicit full-checkpoint restore.

An independent integer lattice computes selected positions, velocities,
controller held/latch/window/support/shape state, ignored IDs, registered stats
and pending trigger bytes. `oracleCheckpoint` copies actual then overwrites these
defined channels: manifest, history/revision and other unmodified metadata are
not independently synthesized. Full canonical closure additionally compares
reverse registration/command order and fenv, real restore/replay continuation,
every confirmed late-input-corrected boundary, and actual file readers/seeks.
Effect drains compare exact event identity/payload and assert a second empty drain.

The sole finite-set channel is bodyY at exact hand-derived first-terminal-contact
rows: A k65 per96-tick flight period, B row64, D rowlanding/landing+65, and
E row127+coyoteTicks. Incoming values are respectively -2, -4, -landing/16 or -2,
and -63/16; only those bits or +0 are accepted. Simultaneous fraction1 contacts
can finish all remaining motion after the first stable pair's response, leaving
another body velocity incoming while controller post clears grounded ownY.
This does not allow arbitrary downward values, -0 or a general grounded exception.
Other bodyY/bodyX, geometry and controller/action expectations remain unique bits.
Baseline checks accumulate `terminalBodyChecks`; representative recording applies
the same constraint. Complete actual terminal bytes must match every other lane,
fenv, restore/rollback and .rpl/.rpi execution; no cross-lane finite-set substitution
is accepted. `oracleScope` exposes this distinction in progress/summary.
Original seeds, schedules and inputs remain; production code was not changed.

Held types1..4 predict Hold; type5's integer delta Zero is a no-op; topology type6
predicts Omit. Each case forces a bootstrap duplicate and late member2 contribution
so coverage does not depend on random luck. Future frames do not seed earlier
prediction. History16..48, delay2..5, prediction delay+2, future8 and16MiB buffered
state bound the corrected owner. The campaign prunes full checkpoints to the
correction horizon; supplied ticks are192..1024, default seeded256..512.

Optional long-boundary prefixes really advance65535 windows, with seven coyote,
buffer and drop last/expired/clearance/retired templates. Their specified total is
196648 advances, kept separate from ordinary cases and representative playback.
Only a few branch checkpoints survive; no full65535-row array is retained.
The long-group report explicitly does not mean whole-campaign completion.
`BoundaryResult.checkpoints` counts only explicit `cp` helper checks (specified
196647), excluding other reads such as pre-operation witness capture. It is not
the total checkpoint API calls or a count of independently generated full states.

`--cases` is a minimum and `--seconds` a steady budget; both must be satisfied.
Each next seed uses modular unsigned64 addition. Progress15s updates distinguish
active seed/tick/phase from the last completed seed/hash and use decimal strings.
Counts represent executions/checks, not distinct tick/state/policy coverage.
Only two fresh representative cases write files, bounded to32 segments per index.
Original canonical inputs execute into `.rpl`; distinct source/sequence-remapped
single-member inputs execute into `.rpi` with the same physical state/effects.
Both actual submitted frame streams and digests are saved. Byte binding is not
transport authentication, multi-peer integration or proof of an untrusted runner.

Failed operations retain the current input and available before/expected/actual
checkpoints; a faulted Session without a legal checkpoint remains null. Lane
switches reset witnesses, and seek/finish have no invented single input. A complete
seed command reproduces the fixture schedule with matching code/policy; witness
files alone are not guaranteed independent one-step replays. Resource/file writes
are bounded by this harness, not a guarantee for arbitrary application workloads.
The rollback submit wrapper captures the actual member contribution's original
tick/canonical bytes and corrected Session checkpoint before late/duplicate/future
submission. These remain bound even when the corrected head has advanced past
the contribution tick. `inputMember` records that member, not a derived command
guess. A partially predicted head has no independent full expected checkpoint,
so expected may be null; no baseline/stale-lane checkpoint is substituted.

`CharacterCampaign.cmake` is shared by module and portable builds; it registers
Checks/SeedEndpoints/MaxTicks and optional LongBoundaries. MaxTicks uses seed23,
2cases,1024ticks and its separate1200s Release /2400s Debug timeout; detected
address sanitizer flags select2400s for MaxTicks. Ordinary/SeedEndpoints remain
Release300s,Debug900s,ASan1200s. The old instrumented MaxTicks1200.06s timeout
occurred during late remapped playback/seek and remains preserved; the enlarged
budget alone does not establish a pass. The final submission-witness retry actually
passed MaxTicks in1219.02s under2400s, with the same workload. Release/Debug/ASan
each passed all three ordinary gates (CTest real60.80s/1146.29s/1949.92s).
Final short-evidence normalization matches the three summaries per recipe; six
groups of corresponding physical archives/input/tick-hash files compare equal
whole bytes. This is actual-path equivalence, not independent full-byte goldens
or transport/execution authentication.
Release/Debug/ASan upper-boundary gates actually passed in18.05s/340.81s/620.48s
total, each recording7 templates/196648 advances/196647 boundary `cp` helper checks.
The Long reader verified one seed1 sample per configuration,8 physical/input/hash
files per sample and16 complete file pairs across two configuration pairs.
Standard root Release fresh configure/build/CTest/source captures exited0;
three ordinary gates passed in61.90s. Standard versus portable R/D/ASan evidence
matched9 gate pairs/18 sample pairs/228 whole-file pairs. Actual source captures
bind selected frozen files plus a dirty overlay, not a clean-HEAD assertion.
The outer wrapper post-test path error and initial evidence-reader completion-text
error remain preserved; read-only recovery did not rerun product tests.
The seed5 sustained lane requested32400s and ended as **UserRequestedStop**, not a
completed9h campaign. The retained observer records OS start/exit
2026-10-11T07:12:16.6268516Z/2026-10-11T09:42:40.2509881Z,
elapsed9023.6241365s and exit-1. Last reported completed prefix is4153cases/
1585805ticks through seed4157; active4158 is excluded. There are601 observations,
no gaps and stderr0bytes. Original wrapper failed/-1 and the stop PowerShell
ExitTime metadata failure remain; the validated stop receipt is not wholeCampaign
passed or proof of capture-pump completion. No final passed summary exists.
Recorded startup CMake identity
`dfb5f5345e2bdebbc40945619aabfcf2a49175d4eedc434be98a10b6d78c57a6`
remains historical; final ASan-budget registration SHA is
`7172956d6d24c6d8bca15d869ff648e585ec5f6a3f8e3abcf3bf5b2c4c1ef506`.
Stage23 applicable short/boundary/standard gates are **LocalPassed**; the sustained
lane is **UserRequestedStop**. Final SDK doctor actually exited0 (94 capabilities/53 modules/51 search cases/300 entry symbols, baseline28, 0 errors/0 warnings; completion observed2026-10-11T09:53:56Z); it checks catalog structure/references/symbols, not simulation execution. Stage23 verified local commits are AYEntity `6c02dc0ef222b143967aa4d27d7a50e2e6d6770d` and root `1f6ed71320e710ad7fb228084b17db39538b6b0c`; historical source pins remain unchanged;
native execution is deferred to final VM by user instruction, with no GitHub CI
or push. Actual logs, versions, failures, duration and final counts belong in
[Stage23](../../AYDocs/DETERMINISTIC-CHARACTER-CAMPAIGN-STAGE23.md); source existence,
doctor structure checks and Stage22 history do not establish remaining runtime passes.


## Stage26: static step-up / collision4 / controller3

This opt-in motion content keeps the existing XY sole-owner pipeline.
`advanced + collision.oneWayPlatforms + collision.stepUp` with finite positive
`maxStepHeight<=1000` selects new controller state/policy/validator/logic profile3
and collision body/history/validator profile4. Old profiles and default bytes are
unchanged; stepUp=false requires canonical zero height. Public collision-only
installation rejects stepUp before registration; a private character binding
installs the transient request/result protocol. The history height pin is field9
and limits current+transient pairs to59 (`9+2*59<=128`).

Pre requests only supported ordinary-Static horizontal walking without actual
jump/drop/rise or an active ignored platform. The full-world baseline is solved
and trigger-budget checked first. Each request's first horizontal ordinary-Static
contact supplies its height-eligible target. Candidate actors are sorted by stable
ID and one `tick%count` actor is attempted; fairness holds only for a fixed set.
The trial runs the complete world through dt/4 upward, dt/2 horizontal and dt/4
downward phases; it never treats frozen query targets as relative solver authority.
Quarter/half time sums must preserve original dt bits, and upward/final foot-top
height is exact bits rather than tolerance. Strict target X overlap and improved
signed horizontal progress against baseline are mandatory.

Phase2 uses twice requested X speed and commits its actual solvedVX/2 with Y0,
including ordinary wall clipping. Earliest simultaneous nonStatic/one-way solid
response involving the stepper rejects the trial even if another pair sorts first.
Geometry/representation, phase contact-pass or trial trigger budget failure
discards all trial poses/traces and commits the already valid baseline. Unknown
exceptions and allocation failures propagate; illegal baseline remains an
execution fault with explicit restore required. Accepted continuous trigger paths
use all actual physical segments, not the endpoint chord. Each phase has contact
budget I (1..256), baseline+trial<=4I and accepted trace<=3I; maxBodies<=64.

Body Bool100 Requested and Bool110 Stepped are private intra-tick authority and
false at every committed boundary. Controller Bool280 stepped is copied by post
and cleared on the following pre, with initialization/spawn false. A true result
requires grounded ordinaryStatic support, zero carrier and bodyY; restore validates
these relations, including the explicit fresh-retired-support transition. All
persistent policy/state is typed and registered, with immutable manifest identity
and no mutable callback cache. Invalid restore remains atomic.

The standard Host example's separate `steps` scenario uses public headers,
canonical command input, module-owned Host lifecycle and registered observations.
Actor10 stops on the third quarter-height stair after96 ticks; actual success
counts and committed position are layout checks, not an independent full-CP golden.
Default Stage22 configuration/scene/script/output remain compatible. New directed
and one standard Host Release integration gates are **LocalPassed** (Steps0.15571s, Host0.393514s/128ticks/3actual steps), native
**Deferred to Final VM**. No new campaign/long-stability matrix is added.
Static AABB stairs only: slopes, moving/one-way stairs and airborne climbing remain
outside scope. See
[Stage26](../../AYDocs/DETERMINISTIC-CHARACTER-STEP-UP-STAGE26.md) for contract and
[example](examples/detcharacter/README.md) for the explicit CLI.

Actual Stage26 source/outputs and the preserved localized-LastTest evidence-reader failure are recorded in [acceptance.json](../../out/detstep26-20261011/acceptance.json) and Stage26. The reader correction did not rerun products; before/after12 source/example SHA checks and SDK doctor exit0 passed. Full CP compares actual production paths, not an independent full-byte golden. No new default Host, Debug/ASan or native acceptance is inferred.

## Stage27–29: registered path intent and slope motion

The path driver is a separate facade, installed alongside the sole collision
owner. Immutable relative waypoints (2..24), outgoing durations (1..65535), dwell
counts (0..65535), mode/period and IDs enter registered policy state. Bound actors
are ordinary solid MovingObstacle bodies. The pre/post pipeline writes only
velocity and typed path authority. The tick period must exactly match Session dt;
the velocity/displacement roundtrip must reach every sampled target exactly or
fault explicitly. Post compares actual solved XY, advances phase only on arrival
and exposes blocked otherwise. Arrival velocity describes the completed tick;
the following pre enters zero-motion dwell/finish. Disabled/unbound defaults are
canonical and no hidden mutable timeline exists. Loop closes physically, PingPong
uses the lower-index leg duration backwards, pause/disable retains phase, restart
requires actual origin rather than writing pose.

Collision5 introduces StopPrescribedOnConflict as an explicit policy. Ordinary
MO/Static and MO/MO blocking, and directly opposed actual residual AABB face
constraints with a participating prescribed mover, raise a dedicated classified
conflict. Generic contact budget exhaustion is never reclassified as crushing.
The retry starts from the complete original scratch world, zeros only classified
mover velocities, removes still-active continuous character carry from those
supports, and solves/validates the entire dt once. A failed retry propagates.
Discarded geometry/traces never commit events. Severity-ordered typed motion
results include the actual partner/feature and nextTick stamp; canonical Clear
zeros metadata. Fresh retired partners are explicit boundary transitions, not
unknown references. Profile5 adds history field128 and keeps pair capacity59.

Collision6 adds immutable static-slope geometry identity in history129/130, body
shape160 and pair capacity58. The independent AYMath slope profile uses a filled
right triangle and exact software X/Y/diagonal configuration-space intervals.
Only ordinary solid Static bodies may be wedges. Diagonal normals are raw
(-height,width)/(height,width), never fed into the old axis-only snap/response.
The diagonal response projects remaining displacement/velocity, reconstructs
tangent Y in fixed operation order and makes bounded outward Y ULP corrections
until real wedge nonpenetration is verified; an unrepresentable result faults.
Legacy branches retain their previous schema/defaults and operation order.

Controller5 adds groundNormal290 and maxSlopeRisePerRun policy. Flat grounded
normal is (0,1), slope normal is raw, airborne/disabled normal is zero. Supported
own Y retains its existing canonical zero meaning; pre converts own X to tangent
intent and collision owns the entire displacement. The highest footprint corner
supplies the candidate support plane; real nonpenetration remains collision's
responsibility. Ground support requires walkable slope and nonascending relative
tangent motion. Steep uphill input is blocked before diagonal projection; gravity
may slide down. Jump/drop suppress support recognition, snap remains downward
intent, crouch checks true wedge interior, and static step requests/trials exclude
slopes. Queries use frozen real geometry and do not predict path/controller intent.

Grounded walkable characters also supply represented slope surface-change events
to the same whole-world solver. At the high footprint corner, uphill remaining Y
and actual body Y velocity become zero; a still-overlapping top flat segment is
handled at fraction0 without restoring the upward tangent on the next pre.
Descending across that segment restores tangent Y only after the highest corner
crosses the high endpoint. Real entity collisions win equal times; actor/wedge
stable order resolves surface ties. Every event advances all bodies together,
records the actual physical trace and consumes the existing contact-pass budget.
Jump/airborne/disabled/steep characters and the active step trial actor are excluded.
There is no second pose writer, additional mutable timeline or implicit step trial
over a slope; contact with a slope also rejects a static-AABB step trial.

The controller uses the actual footprint's local support tangent for intent,
support recognition and checkpoint validation. Beyond the high endpoint it is
zero, even without an adjacent AABB floor. At the exact join, uphill intent is
zero and downhill intent uses the diagonal; support/restore accept both legal
terminal velocities through max(0,gradient*X). Before the join the ordinary
diagonal tangent is used. This keeps slow top-segment reversals grounded and
allows immediate jumping and restore there. GroundNormal still identifies the
wedge's raw shape normal; it is not replaced by a unit cap-feature normal.

Necessary new Release gates are LocalPassed: Path0.101359s,
MotionPolicy0.0528883s and Slopes0.0397255s. The same final source passed the
three old character gates and retained legacy hash9155686912840316892.
The final real standard Host Live128 motion scene passed in0.279483s, observing128
actual actor-ticks/attempts for each of the four scene feature channels.
Path16/Motion8 actual sealed replay and3 seeks each, late rollback and exactly-once
confirmed effects compare complete checkpoints across production paths; they do
not claim an independent full-byte golden. Slopes check hand motion/query/limit,
both high-end flat transitions, standalone top-segment reversal/jump/restore,
order/restore and combined path/pinch/carry.
The initial build declaration error, Loop test oracle error and both high-end
transition failures and standalone-cap support failure remain preserved in root
out/detmotion27-29-20261011.
Final native acceptance remains Deferred to Final VM. See
[Stage27–29](../../AYDocs/DETERMINISTIC-MOTION-AND-SLOPES-STAGE27-29.md).

## Stages30–32: translating wedges, continuous terrain and canonical level content

Collision7/controller6 explicitly enable ordinary translating MovingObstacle
wedges; collision8/controller7 add grounded terrain continuity. Flags require
staticSlopes/extended, and terrain also requires movingSlopes. History adds only
Bool131/132 in new versions, policy37/38 mirrors them, and schema/validator/logic
versions and hashes bind semantics. Pair caps57/56 retain the128-field ceiling
even with optional step-up. Old profile defaults/schema bytes and existing wires
are preserved. Math/geometry profile1 is unchanged.

Narrowphase uses relative AABB/wedge or a true continuous triangle/triangle SAT
over X/Y and both inclined normals. Finite projection/gap operands are checked
before time division. Inclined kinematic response projects relative velocity and
remaining motion then adds the prescribed wall frame; snap uses its same-time
true geometry. Surface transitions use relative footprint corner displacement.
Direct opposed-axis conflict classification may use real wedge base, high side
and local high-foot horizontal segment only in the new profile. Nonparallel
diagonal crush and arbitrary chains are not classified as recoverable.

Terrain scratch reads Enabled/Grounded/Support, accepted carry and Intent from
typed state each tick. True walkable upward contacts preserve own X clamped to
the registered intent's sign/range and adopt the new carrier; actual residual time
determines the remaining path. This avoids speed loss at a valley and fictitious
reverse own motion after carrier clipping. High-end whole-world splits, crest
caps and low flat seams consume the same bounded contact-pass budget. A low
vertex's zero-area X tie is promoted to its slope only with exact height continuity
and prior ground proof; other real walls keep axis precedence. At a terminal low
vertex with no positive footprint, old valid support/tangent persists. No second
pose writer or persistent adjacency/broadphase cache exists. Accepted carry writes
occur after scratch validation and are consumed/cleared by the ordinary post.
A real inclined landing also takes this response when own IntentY is nonpositive
and registered Jumped/DropStarted are false. This requires an actual upward sweep
contact, never mere airborne proximity. It settles a fresh airborne character's
own motion and carry together rather than repeatedly projecting gravity without
accepting support. Only enabled controllers qualify; the accepted contact marks
scratch ground proof for a later high-cap transition in the same tick.
Old profile6 static surface-change operations retain their
original signed-zero order.

Experimental level format1 (`AYDLEVEL`, `.dlt`) is configured before actors/seal,
with64KiB ASCII /8KiB canonical semantic-byte limits,64 bodies and8 paths. Float
tokens are eight hex bits; IDs and named path bindings increase. It imports only
initial XY/body/role/policy, not arbitrary checkpoint fields. Decoder and loader
replace output only after actual fresh Session factory/install/seal validation.
Destination configure is not transactional: registration failure requires discard.
Complete LE canonical bytes plus length are packed into UInt64 typed defaults,
registered globals and actor copies, with immutable pure validation. ContentHash
identifies content; all bytes independently participate in manifest compatibility.
File whitespace has no authority, while any policy/bit/role/path change does.
Resource loading remains outside ticks; no automatic editor/cook/Scene/Tilemap
integration is implied. See the root
[Stage30–32](../../AYDocs/DETERMINISTIC-TERRAIN-STAGE30-32.md) for actual evidence.

### Stage33–35: registered actions and finite trigger interactions

Actions profile1 installs immutable full-config bytes in1000-byte typed-policy
chunks and one mutable global result/budget schema. Actor copies are canonical
defaults; pure validators check copies, counters, last-result stamps, controlled
mask and configured path bindings. It installs no system: direct callers precede
all path/character pre callbacks at matching collision.priority. Its mask gate
uses current captured real geometry before a solid enable, with reciprocal
mask filtering and strict interior overlap; one-way neighbours are conservative
full solids. A denied operation records a result while retaining the target.
Ordinary AABB Static/MO and AABB triggers can be controlled. Restart prechecks
the actual origin then uses the existing path setter. Pose remains collision-owned.

Interaction profile1 separately binds an already-installed Actions facade, both
by complete encoded policy and by pure matching-state validation. Up to16 sorted
rules use eight fixed typed global fields each: fired/pending, schedule/attempt
counts, last schedule/due/last execution ticks and result. Derived cooldown has
no external mutable clock. Existing due jobs execute by rule ID first; matching
producer/type Enter/Exit events then use canonical order followed by rule ID.
Delay0 executes immediately; delayN is processingTick+N. Pending suppresses new
events. Once is consumed on schedule; normal action denial consumes the attempt,
without retry. Counters/timing arithmetic is checked before replacing rule state.
Policy chunks, actor immutable/default copies and semantic relationships are
validated at seal, prospective tick, checkpoint and restore.

The new standard Host example acquires actual stdin outside authority, encodes
movement/mechanism requests, and performs recovery only at Host boundaries.
Observers read committed masks/path controls to count actual features. A bounded
gate compares final complete checkpoint bytes for Live recovery, recording,
playback, seek and real interactive input, plus per-tick replay/seek traces.
No existing numeric/geometry/collision/controller/path/level/wire profile changes;
no new persistent resource format. Full contract and actual acceptance are in
[Stage33–35](../../AYDocs/DETERMINISTIC-INTERACTION-STAGE33-35.md).

## Stage36–40: authored policy, finite progress and external persistence

Level format2 extends the existing strict grammar after actors with actions and
rules. Format1 refuses nondefault new fields and preserves original semantic
bytes/hash. Format2 binds full tables and resolved action/path authority into the
level's canonical content. Real fresh install/seal preflight checks references,
schema budgets, geometry and ordering; decode/getters do not invoke application
callbacks. Destination configuration then installs internal facades, invokes the
optional beforeActors hook once, registers content identity and creates actors.
Setup is not transactional; any rejection leaves a destination to discard.

Progress profile1 binds complete Actions identity plus sorted counters,
thresholds and claim permissions in up to10000 policy bytes/10 chunks. Mutable
global state has at most57 fields; immutable actor copies stay at defaults.
Counter operations use checked UInt64 arithmetic and inclusive bounds. Objectives
are derived, with no irreversible completion latch. A claim self-checks producer,
type, delivered Enter pair, live reciprocal participation and counter range before
the sole Actions collision disable. Only Applied increments/marks the claim.
Denied requests register a result but preserve progress and target participation.
Retired references remain known; an unknown identity or a re-enabled collected
live trigger is semantically invalid. Pure validation covers identity, defaults,
values, results and time stamps at seal, commit, capture and restore.

Save envelope1 adds only an ordinary-file container around the original canonical
checkpoint codec; input/checkpoint/replay profiles are unchanged. Exact EOF and
8MiB payload bound precede staged decode. Encode/decode preflight precedes exclusive
fresh creation; write/flush/close failures explicitly retain possible partial
output. There is no replacement transaction, resource handle persistence, slot
manager, authentication or durability claim. Session restore remains the semantic
and manifest gate. The Host example performs read/restore/resume outside tick
callbacks and accepts recovery only in Live mode.

The authoring CLI consumes the same decoder/real seal as runtime and emits exact
bits/stable IDs without native floating-point rounding. Its canonicalizer retains
every authored field and format version, with fresh-only output. The real content
Host adds registered application progress consumers/observers; they consume actual
Enter events and inspect committed mask/path/support results. Six short process
paths compare complete checkpoints and per-tick continuation traces, including a
fresh Host loaded at64 and real stdin recovery. Tests establish these bounded
scenarios, not an independent full-byte oracle or general rigid-body correctness.
All seven necessary/affected local Release targets pass; native VM acceptance and
resource/editor/cook integration remain outside this stage. See
[the execution record](../../AYDocs/DETERMINISTIC-CONTENT-TEN-HOUR-20261011.md).

## Stage41: registered progress routing

Flow profile1 binds full Progress/Actions policy and increasing claim/rule tables.
Collect/objective global schemas have maximum113/49fields; actor copies stay at
defaults. Up to16 claim bindings and8 edge-action rules fit at most12288 policy
bytes/13 immutable chunks. Event(source,sequence) precedes claim ID; each binding
attempts once per tick at most. Every gate sees current counter values. Goal rules
follow claims by rule ID, with explicitly false initial edge memory. Denial is an
attempt and consumes once; non-once needs another edge. There is no hidden pending
queue or timer. Getters copy count/stamp/result/consumption from typed authority.

Pure validation checks full installed dependencies and ordering of authorized
path pre callbacks. Application assembly still orders all other character/path
pre and external Progress writes correctly. At a noninitial committed boundary,
previousSatisfied must equal the current derived routed truth; late changes fault
and require explicit restore. Counts, results, references, actor defaults and tick
relationships are checked at all Session boundaries. Numeric, wire and previous
facade profiles remain unchanged. The short test uses real events and complete
production checkpoint equivalence across restore/rollback/replay, with bounded
negative prospective/restore cases; no independent full-byte golden is claimed.
## Stage42: authored registered progress

Version3 uses `AYDLV003` field-wise semantic bytes and adds Progress and Flow tables
after version2 Actions/Rules. All references close over initial actor/target/counter/
objective/claim IDs. Progress policy options default96/97, Flow112/113/114; mutable
and immutable actor copies are installed before the destination-only registration
hook. Flow8 precedes Rules9, every path pre and character pre at collision.priority.
External Progress writers must precede Flow. Zero-target Actions supports pure counter
authority without granting a target. No counters requires all dependent tables empty.
Validation uses actual scratch Session installation/seal, complete8KiB semantic identity,
policy chunk requirements and aggregate64-registration budgets. Versions1/2 branches
and bytes retain their original identity; mutable current progress is never an authored
initial checkpoint import. Short LevelProgress3 and authoring-tool gates are LocalPassed.

## Stage44: explicit character relocation

The fresh Respawn installer selects controller8/collision9 with profile1 full immutable
spawn policy. Existing ordinary installers reject the flag. Actor-local pending requests
are transient and must be zero at committed boundaries; copied results carry committed
nextTick stamps. The first valid early request wins; unknown/unavailable and duplicate
requests are ordinary return codes. Wrong closure/late request is a tick fault.

Collision completes its normal scratch solve, real trace and event-budget proof before
relocation. Requests resolve in stable actor-ID order with full standing shape and reciprocal
solid clearance (one-way thickness and filled wedges included). A normal destination denial
leaves baseline motion intact. Accepted placement preserves Z/rotation, clears velocities,
support/carry/windows/step/motion and speed, restores captured standing shape, and resets
current/previous interpolation to the destination. Held jump/drop remain consumed; subsequent
ordinary pre evaluates support, which need not attach immediately. Endpoint trigger transitions
combine with actual normal movement; the relocation chord is never tested as physical travel.

The readonly `canEmitEvents` check accounts for existing sequence/count/byte budgets before
any commit; it does not emit or relax normal fault rules. Profile9 requires advanced,
extended and one-way policy, at most55 trigger pairs, and1..8 immutable actor-specific spawns.
Pure validators bind actual installed character/collision closure, descriptors and complete
policy; malformed pending/result/standing/presentation states reject restore atomically.
Necessary short Respawn, affected Advanced/Steps and Actions Release gates are LocalPassed;
native final VM remains deferred. No automatic Level1/2/3 authoring or Actions authority is added.

## Stage45: bounded cooked envelope

`AYDLC001` is exactly32 header bytes: magic8, LEu32 envelope version1, LEu32 payload length,
LEu64 semantic content hash and LEu64 payload FNV64. Payload is canonical Level text from
the actual default-options encoder, at most65536 bytes; total is at most65568. Decode stages
output, checks exact EOF/checksum, delegates to the actual Level decoder/preflight, re-encodes
and requires identical text bytes plus semantic hash. Whitespace-equivalent noncanonical
payload is refused. The original full field-wise level identity still enters Session policy;
checksums are damage detection/content identification, without authentication or migration.
Runtime options/callbacks are selected only by later `configureDetLevel2D` and are not hidden
authority in the buffer. The codec is pure memory and stays in DeterminismKernel. The optional
Resource/import adapter retains the separate dependency boundary through the optional
`AYEntity::DeterministicLevelResources` target. The runtime loader stages full validation
before publishing an immutable snapshot and keeps previous content on failure. Offline
authoring dependencies are acquired only by Import/ProjectBuild/Cook targets. Complete
cached canonical content, importer contract and sole logical output are checked against
the current source; checksums alone do not establish cache identity. Necessary local
Release import/loose/two-Pak paths and302-character staging/replacement/reuse passed.
No concurrent reload, running Session replacement, filesystem transaction or native
cross-platform acceptance is implied; see the resource example for acquisition order.

## Stage46: complete authored respawn routing

Format4 adds one explicit collision ownership flag and actor-specific spawn/default/
Checkpoint0-or-Death1 region tables, retaining complete format3 progress content.
AYDLV004 binds new data while old1/2/3 use unchanged branches. Factory planning and
fresh scratch seal enforce combined8KiB semantic/64schema/55pair budgets. Actions
selects2 only for the new flag and encodes it in own/nestedPath collision identity;
false keeps1 bytes/hash. Progress/ProgressFlow match the selected complete Actions
identity without changing algorithm/profile1. Path's new descriptor factory returns
its exact unchanged profile1 layout for committed observers.

RespawnFlow1 owns at most121 mutable fields and4096byte/five-chunk full Respawn/routing
policy. Canonical source/sequence then region ID selects first checkpoint per actor;
all selections precede actor-ID requests. Death wins manual and uses the newly active
spawn. ManualRequested is a registered one-tick protocol committedfalse, ProcessedTick
equals nextTick. Request and outcome are separate; ordinary denial/Stay never retries.
Accepted endpoint Enter remains a real subsequent event. Full descriptor/default/logic/
policy, issued-retired references, counts/stamps and queued-this-tick outcome bind pure
validation. A narrow internal wrapper reuses actual Respawn validation for empty retired
worlds. The closure checks state consistency rather than historical authentication.
The Host observer verifies cached door/path bools against actual typed state; six local
content processes pass. Native VM deferred, no soak or generic Combat authority imported.

## Stage47: finite HP authority and protection

Vitality1 composes an explicitly dedicated Progress1 with the same full shared
Actions1/2 policy. Sorted actors each own one min0/max>0 HP counter; no HP objectives
or claims, and every external Progress attempt invalidates owned-sequence closure.
Hurt/Heal saturates0/max; dead Heal is denied. Successful nonlethal Hurt t,N sets
deadline t+N and protects[t,t+N); N0 is canonical zero, lethal clears protection,
Heal neither clears nor refreshes. LastHurtTick closes the exact deadline after
later healed/denied attempts. All overflow planning precedes the sole HP write.

At most8actors/16permissions/16regions,1..64 attempts per tick, complete4096-byte
policy/five chunks and maximum84 typed fields. Unknown permissions are ordinary
attempts with their own count, so sum(actor attempts)+unknown equals total exactly.
Owned Progress sequence equals positive Hurt+Heal writes; last numerical write is
exact. Actor HP mirrors dedicated counters; initialHP0 stays dead, and initially
alive actors have at most one death in profile1. Pure policy/defaults/manifest,
references, roles, reciprocal initial participation and boundary ProcessedTick
close atomic restores. This is consistency, not historical authentication.

Canonical direct calls precede Vitality6. The callback consumes only exact producer
AND type and24-byte Enter, canonical source/sequence then region ID, at most one
binding attempt/tick; Stay/Exit and unrelated namespaces do nothing. Actor copies
remain defaults. No pose/mask/controller/lifecycle/respawn mutation occurs; HP0
does not freeze movement. Local Release8tick/9CP actual restore/late rollback/drain/
sealed replay/two seeks passed; only this necessary short gate, no broad matrix.


## Stage48: explicit source and recovery closure

Flow2 external authority is an actual producer permission, distinct from input
source. Its41-field schema168 closes pending/count/stamps; pending clears at commit.
Checkpoint selection completes for all actors before RegionDeath > ExternalDeath >
Manual actor-ID arbitration. Normal request denials never create retry authority.
False/default remains exact Flow1. Complete nested policy remains4096/five chunks.

Vitality2 holds full Flow2 and per-actor source/restoration policy. Direct input4
may create a typed lethal flag; only actual Vitality6 flushes before Flow7. Post62
follows motion post and uses same-tick Queued+bottomAccepted stamp/spawn once per
actor. Persistent HP0/stale or unrelated acceptance never qualifies. RestoredHP1..max
uses exact Add/Subtract; equal HP consumes no numerical Progress sequence. Restores,
revivals and writes are separate counts; initialHP0 is handled explicitly. Historical
normal result.hpAfter, protection deadline and latest attempt remain separate from
current post-restoration HP, with registered write/attempt/hurt provenance. Full owned
Progress sequence/last-write plus HP cycle/stamps close pure restore. No pose writer.
Primary84 and recovery122 maximum fields;8192-byte/nine-chunk policy; profile1 unchanged.

Level5 adds explicit health/direct effect/real Enter tables, UInt64 quantities and
manual opt-in. Dedicated HP Progress has no objectives/claims and may share zero-target
Actions. Getters use actual facade factories; scratch assembly checks joint8KiB,
64schema,64KiB text and actual seal budgets. Earlier1..4 bytes/hash retained.
Necessary local short core and six actual128tick Host paths passed; native deferred.


## Stage49: real periodic regions and Level6

Prefer Level6 authored acquisition. The vitality header adds a periodic boolean
after recovery and before counts; each region line appends periodTicks. Explicit
periodicRegions selects Vitality3, false retains exact1/2 and requires period0.
Period0 remains Enter-only;1..65535 starts an episode/attempt on real Enter and
allows only future real Stay at processingTick>=nextEligible. All callbacks consume
previous collision events in canonical order, then region ID. At most one attempt
per binding/tick, but later matching Exit/reentry transitions still run. Exit clears
the clock; reentry starts afresh; transient Enter+Exit has one attempt and ends inactive.
Normal protection/dead/budget/inactive/Unchanged denials consume the interval.
No independent poll, overlap sampling, fake Enter, wall time or implicit death retry.

Separate region224 is<=114fields for16regions, complete policy<=8192/nine chunks.
Copied `detVitalityRegionState2D` exposes attempts/lastAttempt/nextEligible/episode/
transition/phase. Pure closure checks exact registered counts/sums/stamps/deadlines
and actor-attempt witness. Delivered episode frontier precedes current motion/respawn,
so it is not falsely tied to final collision history. Retired references clear in the
next routing callback; same-boundary retirement remains valid. Actor copies defaults.
Level1..5 retain complete bytes/hash, including actual fixed Level5 fixture identity.

Necessary local Release periodic core0.331411s, Level6 0.324838s passed; selected
hand interval/protection/budget/Exit/reentry/transient/recovery behavior is distinct
from full CP actual restore/late rollback/rpl/seek equality. Native final VM deferred.
Actual standard Host example includes Hurt2 period3, Heal2 period2, accepted death
placement outside hazard and equalHP Manual recovery; six actual file/input paths
agree. Full source/failure/commit receipt is acceptance-49.json.

## Stage50: explicit moving trigger paths and Level7

`DetPathMotion2DConfig::movingTrigger=false` keeps Path1 identity; true selects2
for bound non-one-way AABB MovingObstacle triggers. Path still writes velocity only,
collision is the sole pose owner and emits actual swept Enter/Stay/Exit. Triggers
have no solid response or support/carry. Mask0 suppresses participation independently
of enabled/paused phase controls. Exact sampled XY reachability and origin-only
restart remain required. Use public `detPathMotionPolicySchema2D` and mutable factory
instead of guessing Path1 fields/version. Mutable path state is actor-only; only
immutable policy has a global alongside actor copies.

Actions3 is selected only by an authorized target's explicit Path2. It binds actual
version/role and full nested collision/path bytes, including mixed Path1 targets.
Ordinary trigger collision gates do not select3; old Actions1/2 literals stay exact.
Progress1, ProgressFlow1 and Vitality1/2/3 keep their algorithms/profiles while matching
the actual nested Path/Actions descriptors, priorities, validator versions and logic.
Internal selector headers are compatibility metadata, not additional gameplay APIs.

AYDLEVEL7 adds `path <id> <playback> <moving-trigger> <waypoint-count>`;
old1..6 reject nondefault roles and preserve complete writer/canonical/hash identity.
Use normal Level acquisition/getters; author via `aydetlevel` and inspect explicit
path flags. Full combined schema/chunk/semantic budgets still apply.
The [moving-region example](examples/detmovingregion/README.md) uses real standard
Host input→Actions/HP/Flow→Path/Character→Collision→Present, not a second tick owner.

Initial fresh Release six affected core gates passed1.95s. Path2's actual12ticks,
13fullCP/9events/11rollbacks/21replayed/one sealed rpl and seeks0/3/6 completed;
hash5258465926788394780 is diagnostic, full bytes compare real execution paths.
The subsequent combined Host/tool gate failed in Flow/Vitality because the new
actor-only mutable Path descriptor was incorrectly required to have a global.
The narrow fix retains all layout/version checks and every original global check.
Failure materials remain at stage50-host2. Corrected actual Host/CLI gates passed in stage50-host3 (two gates, CTest3.19s), with unchanged source pins. The six16tick Host paths agree in full state/trace/load/seek/stdin saves; actual four actions independently pause/resume and disable/enable the moving hazard. Final necessary local gates passed: Level7 authoring0.753711s (3 cases/12 rejects/57 complete CP comparisons), old Level6/Flow/Vitality/Regions3, and Resource1.08742s/Cooked0.10974s. Exact Stage50 receipts preserve source fixes and failures; native final VM deferred.
Native Deferred to Final VM; no new long-run, compiler matrix or remote CI claim.


## Stage51: registered finite attack policy and damage ledger

Attack profile1 is separate from numeric/collision/character/HP mathematical profiles.
A complete nested Vitality policy and finite per-owner shape/window/target rows enter
literal typed defaults. Registered globals contain processed-tick input/phase/latch,
locked facing, checked tick+1 stamps, consumed target mask, cumulative counts,
recovery generation and last HP ledger. All actor copies stay defaults. Exact installed
system priority/validator1/logic1 fingerprint, nested policies and schema layouts are
validated at seal/commit/restore. Default240/241/242+ namespaces and121/97 field
maxima reserve finite state; up to16384 policy bytes/17 chunks still share the actual
64-schema Session capacity with all dependency policies. Installer failure discards
partial assembly. No hidden mutable capture, query cache, RNG or external side effect.

Attack samples all owner/target geometry and alive flags before any damage. Owner ID
then target ID order gives deterministic simultaneous trade: initial alive participants
complete their prepared hits even when an earlier hit kills them. Reciprocal body
filters and literal Hurt permission select strict interior overlap. A target's normal
Applied/Dead/Invulnerable/BudgetExceeded consumes one cycle bit. Missing geometry may
be reconsidered on later active ticks, but an attempt never retries merely because
protection/budget changed. All local box/count prechecks precede HP writes; a later HP
fault is explicit Session failure, not a transaction that undoes earlier legitimate writes.

Start T windows are W[T,T+W), A[T+W,T+W+A), R[T+W+A,T+W+A+R). Copied phase
at CP.nextTickN describes N-1. Registered latches consume busy/dead/cancellation edges;
zero windows skip. Recovery generation snapshots `restoreCount`, including equal-HP
normalization. A same-tick post may be exactly one accepted restore ahead; the next
Attack cancels an open cycle by default. Death and retirement always cancel. Historical
attempt HP remains historical after later damage/heal/recovery. Latest shared sequence
requires exact current result identity, cumulative sum and cycleAttemptBase+popcount
bind the attack-local ledger. Pure consistency does not authenticate earlier execution.

Necessary MSVC Release Attack2DChecks passed1/1, JUnit3.51278s. Its selected hand W2/A2/R2,
mirror/touch/mask/whitelist, normal denial, initial-alive trade and accepted generation
assertions are distinct from complete actual16tick/17CP execution equivalence via reverse
registration/input order, active restore, real late correction/effect drain and one sealed
rpl/two seeks. Invalid config/restore/late input retain specific failure witnesses. No
new matrix/long campaign, native VM result, full-byte independent golden, ordinary Combat
migration, level authoring grammar or standard Host attack content is claimed.
Actual summary has56 hand rows/130 explicit advance calls/10 restore and11 config
negatives/16confirmed events/1rollback/1replayed tick. Standard production Kernel
compiled26.219s, with no new Host/Debug/ASan/native run. Receipt
stage51core-diagnostic2/result.json binds unchanged runtime sources and executable;
first existing Replay dependency build exit1 without diagnosis is retained, and
the unchanged-source retry passed without a production behavior fix.


## Stage52: Level8 attack identity and content lifecycle

Format8 selects AYDLV008 and content identity profile8, appending cancelOnRecovery
and complete field-wise owner geometry/window/target permission/quantity tables after
Vitality. Older1..7 default branches encode no new field and reject nondefault new
content. Empty owners mean no Attack installation and require cancel=true; getter
fails instead of returning unusable empty authority. Ordinary solid Kinematic owners
and targets resolve within the bounded dedicated HP table. Preflight reserves actual
state/policy factories, compares namespaces and installs/seals a fresh complete Session;
no fixed guessed policy chunk count, implicit version migration or source hash shortcut.

Destination order installs shared actions/HP Progress/Vitality then Attack before the
configuration-only application hook/content identity/actors. canonical input4 precedes
Attack5/Vitals6/optional Flow7/ProgressFlow8/Rules9 and motion pre. Input mapping and
all attack geometry edits precede the one owned capture; only actual Vitals6 flushes
lethal authority. Full immutable config enters registered descriptors/manifest. Attack
profile1, existing numeric/collision/control and checkpoint/replaywire identities remain
separate. Generic cooked envelope1 resolves the new canonical text through actual Level,
without a second parser or runtime file owner. Combined real budgets remain unchanged.

The opt-in standard Host example has its own immutable input-mapping logic74/profile1,
app52/input5 and eight-byte packet; it loads format8 rather than reconstructing content
in a Unitfixture. Script samples absolute tick0/8/14 hero and0/12 foe held edges, jump5,
manual10, with explicit release on other ticks. Boundary4 contains a real open attack
and consumed target state. File save/load runs between Host frames, restores through
controller lifecycle and reacquires copies; Record cannot rewind and Replay captures
no live input. Interactive restore may repeat observed tick rows, which remain recorded
rather than silently normalized. Complete output CP and tickhash suffixes compare actual
paths, not an independent full-state golden. Selected feature assertions target short/
long windows, jump miss and equal-HP restoration cancellation, not all combat behavior.

Actual necessary Release LevelAttack8 passed0.463677s (3cases/29rejects/16ticks/
16handRows/29wholeCP comparisons), old70.931608s/Cooked0.180456s. Authoring fixture
performed actual cooked/text roundtrip. Standard Host6.14051s/CLI1.06216s and existing
Resource0.975352s/27CP/14rejects passed. The bounded harness actually compared live+
save4/freshload/record/replay/seek4/stdin paths, complete state/trace/suffix/savebytes.
Script24 rows, load/seek20, interactive28 due to load4 and suffix starting rowindex8;
Replay has0input calls. Hero18HP/3attacks/2attempts/1Recoveredcancel/1restore/0write,
enemy14HP/2attacks/1attempt: selected miss/recovery facts actually passed. No dedicated
new attack content Pak run is inferred from existing resource compatibility. Initial
unchanged Actions TU compile exit1 without diagnostic remains, same-source retry
passed without runtime behavior changes. No new long campaign,
compiler/sanitizer matrix, transport authentication or nativeVM result is claimed.

## Stage53: bounded registered decisions and observation provenance

Brain profile1 owns fixed sorted actor/target policy and registered input decisions,
not a second motion/HP system. Installation matches actual Character descriptors/
implementation identity and full Attack policy, then registers its own globals,
literal policies and callback/validator. New public Character state/policy factories
reuse actual builders without changing old wire, fields/types/defaults or algorithms;
private identity selection is compatibility metadata, not a new gameplay facade.
Brain schema272/273+, system3, validator/logic78 occupy distinct namespaces. Max8
owners yields121 mutable fields; full nested policy <=18432bytes/19chunks and actual
joint64-schema preflight apply. Dependencies are installed separately; failure
abandons partially configured Session. All actor copies of Brain blocks are defaults.

The same-priority Brain callback precedes Attack/Vitals/optional RespawnFlow and every
nested path/Character pre. It acquires all owners' actual position/HP alive and prior
Attack phase before writing any owner input. Inclusive finite center XY sense and X
attack distance are deliberate policy; absolute patrol bounds choose direction but
never clamp pose. Busy derives previous phase and releases held; Dead and Busy zero
desired speed still execute ordinary deceleration/gravity/carrier/collision. The fixed
target whitelist remains Attack's actual damage authority. The primary target selects sensing; it does not narrow
the complete authored damage whitelist. There is no line of sight,
navigation, obstacle/ledge avoidance, RNG, hidden timer or external mutable callback.

ProcessedTick, per-owner decision/pulse counts, retained direction/facing, desired
speed/held and observation phase/tick/alive/position are registered. CP.nextTickN
observations came from tickN-1 before current Attack/HP/solver; observedAttackProcessedTick
is N-1 and refers to prior Attack processing, not current checkpoint phase. Checked
tick+1 stamps and default initial observation state close temporal consistency. Pure
validation reconstructs the decision from recorded observations, binds full actual
dependency layouts/priorities/validator/logic/literal defaults, verifies actor copies,
and checks committed owner input. A real fresh Accepted respawn can clear targetSpeed;
copied recovery counts alone cannot grant that exception. Live owners stay enabled,
while issued retired refs permit a fresh queued-despawn frontier then Retired release.
No simulation history or absence of transient input overwrites is authenticated.

The short Brain fixture selects hand patrol/chase/range/facing, previous-Attack/Busy
windows, dead/retired behavior and noninstant deceleration. A separate16tick/17CP
baseline compares actual reverse registration/input, restore, late corrected rollback,
confirmed effect drain, one sealed replay and seeks4/16. Invalid config/restore and
foreign persistent input are rejected with explicit Session recovery. These are
finite directed checks and actual full-byte execution equality, not a full-CP
independent golden. Actual necessary MSVC Release passed four gates: Brain3.6326s,
Controller6.04419s, Advanced4.27686s, Respawn0.21503s. Standard production Kernel
compile passed29.344s, not a Host runtime acceptance. Summary27hand rows/107advance
calls/81CPcomparisons/11negative restores/10configs/16confirmed events/1rollback/
1replayed tick accompanies16tick/17CP, one physical sealed replay and two seeks.
Source/executable freeze binds531candidate pins/9owned files/4binaries. First fixture
C2665 referenced a nonexistent Character CP getter, then used the actual public
descriptor typed read with unchanged7/4 oracle; production behavior was unchanged.
The second reader rejected mixed Windows paths after actual test exit0; preserved
material and full LastTest.log enabled OUT evidence recovery without repeating
successful product gates. Receipt stage53core-evidence-completion/result.json and
stage53-actual-freeze.json record both outcomes. Matching Brain respawn-recovery
branch has no directed new-combination gate; old Respawn compatibility is separate.
No new Host or Level authoring Brain route, Debug/ASan/native/backend matrix or
long-run result; final native VM deferred. Existing numeric/Character/Attack/
checkpoint/replay identities are unchanged; Brain full policy has a distinct manifest.

## Stage54: Level9 prepared Brain identity and content input ownership

Format9 selects AYDLV009/profile9 and appends exact owner/primary target IDs,
software bits for bounds/speeds/sensing/attack distance, and initial direction.
Level1..8 writers/defaults/semantic/hash branches encode no new fields and reject
nonempty Brain content. The fresh prepare planner uses public Brain state/policy
factories and complete actual Character/Attack/HP configs, validates roles/whitelist/
namespaces and installs/seals scratch before configuring a destination. Actual
18KiB Brain policy is separate from8KiB Level semantics/64KiB original source;
all dependencies still share real64-schema/system/validator/logic budgets.

Brain installs immediately after Attack and before configuration-only application
hook/immutable content/actors. The getter returns this prepared authority; empty
content throws. It does not authorize additional target inputs. Default Brain3
precedes player4/Attack5/Vitals6/optional Flow7/Character pre. Fixed target sensing
does not narrow Attack's complete whitelist. Preserved observations refer to prior
Attack processing; later positions/HP/window state remain separate. Ordinary
braking/carrier/gravity execute for zero intent; no navigation, sight or pose writer.

Optional standard Host app54/inputVersion6 owns immutable Hero packet mapping at
logic80. Six bytes are speed+2,jump,crouch,drop,HeroHeld,HeroFacing; Enemy never
receives external input. Pre-frame polls encode canonical commands, the existing
Host owns ticks and presentation reads committed getters. The authored no-recovery
scene runs64ticks with real patrol/chase, prepared attack/jump miss and later death.
Warmup boundary38 is the complete persistent/replay continuation point. Save/load
is outside Sim and obeys controller restore/resume; Record cannot rewind, Replay
has zero live input callbacks. This is not the Stage52 Manual/EnemyHeld map.

LevelBrain9Checks selects16tick hand content/typed observations and actual restore
execution equality, file/cooked roundtrip and authoring negatives. BrainHostExample
completed six64tick state/trace/seek/stdin/save38 paths in11.3003s. Real stdin68rows
retains4revisited ticks, and index42 suffix equals26baseline rows; Replay0input
callbacks. HeroHP6/hurts1/attacks3/attempts3; EnemyHP0/dead/hurts3/attacks3/
attempt1/cancel1/64decisions/3pulses/Dead passed selected hand checks. Level9
1.24213s has16tick/17CP/16hand rows/13fullCP comparisons/28rejects and actual
text/cooked roundtrip. Old8 .476128s/old7 .740938s/Cooked .18782s, CLI1.19754s
and existing Resource .986975s compatibility passed; the latter is not new9 Pak
content execution. Result/source snapshots stage54-levels1/host1 are unchanged;
public-layout consumers were forced rebuilt, without production behavior fixes.
No OUT metadata/preflight is promoted to runtime proof. Final diagnostic
hash9235648105896247954/content2553473865409833715 is not a state golden. No new
independent whole-CP golden, recovery-combination, Host matrix, long-run or nativeVM
result is claimed. Stage53 core and failures remain separate historical evidence.

## Stage55: finite registered Character input ownership

Control1 is an optional input facade, not a Character/Collision algorithm fork.
Its literal policy contains the exact actual Character mutable/policy/body
descriptors and selected fingerprint, optional complete matching Respawn policy,
registration IDs and strictly sorted fixed owners. Install dependencies once,
then Control before actors/seal. Advanced Character is intrinsic; no automatic
existing facade adoption. Brain/Control owners must be disjoint and live owners
stay enabled. Default callback15 runs at collision priority before Character pre;
external complete samples come from an actual earlier system, not packet sourceId.

Two registered global blocks contain15input+15timeline fields per owner plus one
ProcessedTick: maximum120/121fields. Raw input, latch, emitted input, pre-Control
presence/ground/Accepted observation, fixed windows/lock direction and counts are
closed state; actor copies stay defaults. Full policy<=8KiB/9chunks with real
joint64-schema budget. No mutable capture, RNG/timer, HP/pose/bodyvelocity authority
or new tick owner. read-only descriptor factories expose exact layouts.

All owner arithmetic/decisions are planned before the first Character write.
Held dash edge starts [T,T+duration) only when present, uncanceled, no fresh actual
Accepted, ready and (if required) previous-grounded. The edge is consumed for every
denial. Facing locks on start; normal jump/crouch/drop propagate, target speed
remains subject to real Character acceleration/gravity/carrier/wall response.
Explicit cancel/previous Accepted/retirement ends active once and retains the
original ready deadline. Missing input preserves every held sample, not one-shot
requests. Death itself is outside this facade; application explicit cancel owns it.

At nextTick N>0 captured decision/phase/output describe tick N-1; do not recompute
from current support. Active may be the final emitted tick when N==endTick.
Same-tick actual Accepted post can reset committed Character speed/crouch;
validation grants this exact actual-result/stamp exception only. Next Control
observes/cancels, while denied/Queued results do not. Pure closure binds installed
systems/priorities/versions/logic, complete literals/layouts/default actorcopies,
counts/window/stamps/output and retirement frontier. It is atomic restore
consistency, not historical authentication or transient-overwrite certification.

Actual necessary local MSVC Release single Control gate passed JUnit0.423906s,
standard production Kernel compile passed14.062s only. Actual16ticks/17fullCP,
41selected independent hand rows/121explicit advances/85CP comparisons,
10negative restores/10negative configs,16confirmed events,1rollback/1replayed
tick,1physical sealed RPL/2seeks. Selected finite decision/ground/physical-field
expectations and complete actual execution equality across reverse registration,
active restore, late-Hold correction and sealed replay/seek are distinct scopes,
not a whole-byte independent golden. Candidate540 source snapshots/exe match
before/after in `stage55core-integration-fix/result.json`; final actual freeze
retains source identities and first portable omitted-TU eight-symbol LNK2019
failure. The correction adds one source-registration line and nearby State Doxy
brief, not production behavior or weakened oracle. Old successful gates did not
repeat. No new numeric/Character/Collision/checkpoint/save/replay profile, Level
grammar, Host Control scene, Debug/ASan/backend matrix or long-run/native result;
final native VM deferred.

## Stage56: field-wise authored Control identity and Host authority

Version10 adds0..8 sorted Character Control owners after Brain, with exact dash
bits/duration/cooldown/groundOnly/initialFacing. AYDLV010 binds complete semantics;
old1..9 default/writer/semantic branches stay unchanged and reject nonempty new
tables. Preparation uses actual Control mutable/policy factories over exact
advanced Character/body/optional full Respawn, rejects actor-role and Brain-owner
intersection, and reserves actual selected schemas/system/validator/logic IDs.
Defaults input304/state305/policy306+/system15/validator&logic79 apply only when
used. Source64KiB/Level8KiB/realjoint64schema capacities remain; Control8KiB/9chunks
is separate policy ceiling, not additional aggregate capacity.

Install selected Control after Brain before destination-only hook/identity/actors.
Empty installs none; detLevelCharacterControlConfig2D throws for no content. These
are immutable registration/content contracts, not mutable input migration.
App input4 owns only Hero complete Control samples and Attack held/facing; Enemy
Brain3 owns its Character/Attack inputs. No second writer, mutable capture or
tick owner. Control15 at collision priority hands target speed/normal inputs to
actual Character, retaining physical acceleration/gravity/support/wall response.
groundOnly observes previous committed ground; explicit cancel and held release
are application policy, not inferred from HP or future probe. Accepted relocation
has the original Control next-decision cancellation and current-post exception.

Standard default-OFF Control Host app56/inputVersion7/logic81 has eight bytes,
not Stage52 Manual/EnemyHeld or Stage54 six-byte packet. External console/script
acquisition precedes immutable canonical encode; presentation reads committed
copies. It runs64ticks, active-save4 and load/seek60row suffix, full six-path
state/trace/save comparison and selected hand movement/window checks. Live file
I/O outside Sim, actual Host restore/resume on load; Record cannot rewind,
Replay acquires no Live input. Outputs/paths preserve existing fresh-only/ASCII
boundary. Execution cannot be inferred from source freeze or fresh seal.

Necessary local MSVC Release7 unique cases passed: LevelCharacterControl10Checks
0.223617s, old9 1.17518s/old7 .654778s/Cooked .116577s, standard ControlHost
13.2032s, CLI1.37562s and existing Resource1.00207s. New Level10 actual16ticks/
17CP,16selected hand rows/46advances/33CP comparisons/25authoring rejects,
real file/text/cooked roundtrip and active restore. Optional Respawn checks initial
seal/getter/restore binding only, not a new Accepted-motion exercise.
Actual64tick active-save4 six-path full state/trace/suffix/save equality passed;
load/seek60rows, stdin68rows with suffix8 of60, Replay0input calls. Control has
4starts/11requests/7denials/1cancel, ends Active/ready73; HeroHP96/hurts2/attacks2/
attempts2 and EnemyHP94/alive/hurts2/attacks2/attempts2/cancel0/64decisions2pulses.
FinalHash5877846431418660777/content15814538279326814389 are diagnostics, not
independent state goldens or authentication. Existing Resource27CP/14negatives
uses old samples, not new10 combat Pak execution. Selected hand fields and whole
actual CP execution equality are separate scopes; final native VM deferred.
No new matrix/Debug/ASan/long/native run or numeric/Character/Collision/checkpoint/
save/replay wire change is claimed; explicit Level profile10 is separate.

Receipts stage56-levels2/levels3/host2 and stage56-actual-freeze.json bind
per-run unchanged sources. levels2 remains overall Failed, with three genuine old
case passes retained without rerun; only new10 was retried. First new fixture
C2677/C2661 came from quoted-helper ADL (renamed jsonQuote); later CRLF source1007
was wrongly equated with canonical LF980, corrected using independent previously
accepted Stage54 canonical bytes/FNV3155852323544543593 while retaining original
source/content fingerprints. Production behavior/hand oracle unchanged. First
standard build exit1 had no compiler diagnostic; cause remains unconfirmed.
All three failed receipts remain. The new test changed across batches, so whole
source snapshots are not claimed identical between them. Stage55 standalone
core evidence remains separate historical scope.

## Stage57: validated starter acquisition and bit-text boundary

The existing CLI adapts software text and public Level factories. `float-bits`
requires exact8 hexadecimal spelling and finite binary32, then formats that same
bit pattern without native floating conversion; `float` retains its previous
parser/rounding. No numeric/profile/checkpoint/save/replay wire changes follow.

The two source-defined starters are initial content, not an application factory.
Both author reciprocal solid Kinematic10/Static100 bodies at exact dyadic standing
positions; format1 selects ordinary Character, format10 selects explicit advanced
Character/one-way policy and one groundOnly Control owner. application/input1 and
step1/64 belong to their content identity. No Enemy, HP, attacks, progress, rules,
mutable dash phase or input mapping is inferred. A caller needs matching input
and Host ownership. The first pre can legitimately refuse groundOnly dash when
initial committed support has not yet been established.

Complete validation/seal and canonical encoding precede fresh exclusive output;
existing targets never get replaced. Flush and close failures retain diagnostics
and can leave a partial new file for explicit handling, without deletion or
durability claims. Existing format1..10 serialization branches are unchanged.
Actual local Stage57 LevelToolChecks passed1.8485s; standard Tool build4.953s.
The existing finite gate exercised reverse1.25/-0 and malformed/nonfinite cases,
both real fresh starters/create/validate/inspect, full canonical byte roundtrip,
and no-overwrite/invalid-kind paths. Source/executable pins and before/after
snapshots match stage57-actual-freeze.json; no production retry/fix. Physical
flush/close fault injection was not run. No simulation matrix or new Host
recipe is accepted by these static authoring checks; native final VM Deferred.

## Stage58: scene capture, idle visibility and restore observation limits

Brain2 retains the same finite owners/registered fields but opts into true
geometric decision capture with `lineOfSight`. False takes the complete original
Brain1 bytes/defaults/descriptor/validator/logic/behavior branch. True binds
selected identity2 and query profile1 in full policy; Retired6 remains, mode7
is SightBlocked, joint121-field/18KiB/19chunk/64schema limits remain real limits.
No numeric/Character/Collision/Attack/checkpoint/save/replay profile changes.

All owners share one matching immutable collision snapshot acquired before any
owner input writes. Each alive present previous-idle sensed owner uses its
actual reciprocal masks and closed pose-center segment. Ignore self, exclude
triggers, skip primary-target hits; any other full solid AABB/wedge geometric
hit blocks. Endpoints/inside starts/Kinematics count, one-way direction/drop
does not filter sight, and prescribed motion is frozen. Every decision and
finite subtraction is planned before stable-owner writes, without partial
query results, hidden captures or runtime geometry state.

Blocking changes only the new idle decision to normal patrol/false held;
Busy/Dead/Retired retain precedence and an already open Attack still executes
its actual authored targets/HP authority. There is no pathfinding, automatic
target switch, freeze, blocker ID/cache or geometry-history claim. Pure closure
uses the recorded blocked mode together with pre-motion center observations/
range/phase/counters/input/full identity. A later checkpoint can have moved or
changed masks, so it cannot substitute a new ray for prior visibility.

Existing Level1..10 and standard examples retain default Brain1. The finite new
LineOfSight2DChecks passed actual MSVC Release0.780831s, default Brain2DChecks
3.65266s and existing BrainHostExample11.4542s. New2 actual selected dyadic
ray/decision/HP/no-hit scope has12hand/6geometry rows,16advances/6CP comparisons/
4bad restores/1bad config; the short closure is4ticks/5CP with max3scene bodies.
Full actual CP continuation is separate from selected independent hand fields,
not an independent whole-CP golden or historical visibility authentication.
Nineteen selected legacy wholefiles are equal to their accepted Brain1 core
initial/final CP, inputs, tick hashes and sealedRPL; old Host sixfinal states/
twoSave38/six traces are unchanged. This does not certify a new2 archive, late
rollback or LOS Host. Sources/executable/receipt pins and unchanged snapshots
are fixed by stage58-actual-freeze.json. Initial core1 cl.exe CreateProcess
Access is denied failed before tests; j4->2 same-source orchestration retry
passed. The failure remains and no production/oracle change was made.
No new Debug/ASan/matrix/long/native/VM proof; final native VM Deferred.

## Stage59: selected Brain identity and callback observation closure

Format11 binds `brainLineOfSight` in AYDLV011 semantic bytes and the brains header;
no row order/control grammar is changed. The selected real Brain factory supplies
state/policy/defaults/version/validator/logic over full prepared Character/Attack/
query identity. False retains Brain1; old formats reject true before scratch
installation, empty Brain requires false. Existing text/semantic/aggregate schema
limits still apply; this is not a new gameplay facade or a budget expansion.

The standard sight sample reads immutable content and registers application
logic83 and input4 before normal Level configuration. Its full canonical command
is app59/inputVersion8/type8/source10/sequence0/one bool byte at step1/64.
Brain3 samples the closed door first; input4 executes real authorized Collision
Enable/Disable on actor101. It does not write pose, HP or Character/Attack intent.
CP9 legitimately carries the prior blocked decision with mask0; pure closure
does not substitute a current ray for the old observation. Already-launched
Attack still uses full HP permission, not an added damage-stage occlusion test.

The actual finite six-path Host checked Live/save9, fresh load9, Record, Replay,
seek9 and actual stdin save/load. Full checkpoints/save files and per-tick hash
traces are compared with continuation suffixes; selected hand fields are a
separate oracle scope, not independent complete CP goldens or authentication.
Live file I/O stays outside Sim, restore/resume reacquires observations, Record
cannot rewind and Replay acquires no live input.
Necessary local MSVC Release seven unique cases passed: new Level11 1.10249s,
old CharacterControl10 .204423s/MovingTrigger7 .69038s/Cooked .115796s,
standard SightHost10.4039s, CLI1.85419s and existing Resource1.06179s. New authored
scope is8ticks/9CP,16selected hand rows/23advances/9full actual CP comparisons/
16rejects with real file/text/cooked and restore continuation. Six64tick Host
paths agree in complete final CP/twoSave9/full hash trace or55-row continuation;
stdin68rows has suffix13 of55, Replay0input calls. Selected hand fields and full
actual execution equality are separate scopes, not independent whole-CP goldens
or historical ray authentication. Existing Resource uses old samples, not a
separately packaged Level11 sight scene. Final native VM Deferred; no new matrix/long proof.

Receipts stage59-levels2/host1/host2 and stage59-actual-freeze.json bind sources,
executable/artifacts and genuine individual JUnit passes. host1 remains overall
Failed: Resource passed and was not repeated; only failed Host/CLI retried after
changing the source fixture's `action 101` literal to existing `target 101`
grammar. Production/hand checks were unchanged and original OUT/failed raw files
remain. First levels1 harness named unknown AYEntity_LevelControl10Checks before
product tests; corrected existing CharacterControl10 target then passed.
Snapshots match before/after each batch; fixture source changed across batches,
so cross-batch full snapshot equality is not claimed.

## Stage60: initial-content geometry adapter (local checks passed; native Deferred)

The tool adapts existing Level/Math authority rather than introducing a preview
simulation or public geometry owner. Runtime-equivalent software bounds are
formed in the order poseXY+body.offset, then center-half/center+half. SVG uses
absolute polygon endpoints so a browser's min+rounded-width recomposition is
not treated as the represented body. Wedges retain the complete filled triangle.

Path display is separately poseXY+relative waypoint offset for each binding.
This does not alter the body's offset, named path policy, future path guards,
absolute spawn positions or content identity. Initial mask0/role data is visible;
initial Disabled actors remain forbidden by Level itself.

All geometry, aggregate software spans, SVG bytes and receipt are computed
before exclusive I/O. The1MiB output and64x24 point ceilings bound this offline
adapter; Yflip and viewBox are presentation only. Existing profiles and Sim,
checkpoint/save/replay wire bytes are unchanged.

Actual local MSVC Release `AYEntity_LevelToolChecks` passed2.26624s; the
standard production Tool build passed5.438s. The single finite gate performed
seven preview invocations: four successful outputs and three explicit refusals.
Selected hand vertices/world and viewBox bits, path origin independent of body
offset, mask0, repeated terrain whole-SVG byte equality and XML parsing of all
four outputs passed. The terrain output has5518 bytes,11 actors,1 path instance
and2 waypoints, with contentHash `1216874329789544449`.
Evidence is `stage60-actual-freeze.json` / `stage60-tool2`. The earlier
`stage60-tool1` ran the old Stage59 CLI after a closure-plan EOF/guarded-install
refusal and is explicitly excluded from preview acceptance. Only the closure
plan was repaired before the genuine installed-preview gate; no product behavior
or hand oracle changed. Raw excluded and accepted records are preserved.
No simulation tick/current CP, browser-rendering acceptance, future reachability,
independent full-CP golden or native/transport authentication is established.
Physical flush/close fault injection was not run; final native VM Deferred.

## Stage61: whole-content validation around a narrow initial edit (local checks passed; native Deferred)

The CLI copies/decodes a complete Level into temporary authoring state and looks
up a fully parsed nonzero UInt64 ID. place writes only position; resize-half
writes only body.half after both software values compare strictly above0.
It then invokes the existing whole-Level validation/seal and canonical writer,
retaining every format/application/input/step/policy/table field not selected.

Changing initial actor position naturally changes Path origin through the
existing Level preparation; point offsets remain immutable. Respawn positions
are separately absolute and stay unchanged. No implicit offset rewrite,
center-to-foot recentering, shape migration or runtime relocation is performed.
The new contentHash follows exact canonical bits and is not an input/Host recipe.

Exclusive write occurs only after the changed full content is accepted and
encoded. Normal failures never mutate source/destination; physical write-failure
partial new files keep the existing disclosure. inspect adds authored half/offset
bits, not Controller standing capture or CP observations.

Actual local MSVC Release `AYEntity_LevelToolChecks` passed2.41834s, with
production Tool build5.891s. Selected independent dyadic place(-1.25,0.5) and
resize-half(0.5,0.5) inspect bits, changed content identity, retained unselected
tables, full edited/canonical/no-change byte equality and four unknown-actor/
nonfinite/nonpositive-half/existing-output refusals passed. The genuine evidence
is `stage61-actual-freeze.json` / `stage61-tool1`; source/executable pins and
before/after snapshots are bound there, without production behavior/oracle fix.
This finite offline gate does not separately execute an edited bound path or
absolute-spawn gameplay, Sim/current CP, physical I/O faults or browser rendering.
No hot reload, save migration, runtime pose writer, new numeric/wire profile or
historical authentication is added; final native VM Deferred.

## Stage63: whole-content closure for one added Static (local verified; native VM Deferred)

The offline CLI fully decodes a local Level and parses a new UInt64 identity,
actual finite software decimals and UInt32 layer/mask before sorted insertion.
argc12 has fixed source/ID/shape/XY/halfXY/layer/mask/destination slots. No state,
system, permission, action, trigger or tick owner is added. The body's unused
authoring fields retain canonical zero/false defaults, including offset/velocity/
ignored reference/path/character/trigger/oneWay. Shape is Aabb or a true filled
triangle, with the existing exact geometry and collision meaning.

An existing source must already select staticSlopes for a wedge; absence is a
normal authoring failure rather than policy inference. Existing format/session/
input and every unselected policy/table remain. New create terrain sets only
staticSlopes on the character starter, selecting existing controller5/collision6
with format1, nonadvanced/non-one-way. No continuity or moving-wedge authority
is silently enabled. Layer0 is rejected by actual validation and mask0 is legal.

Actual full Level preparation/fresh seal checks represented geometry/initial
matching penetration, references, identity, configured body count and real joint
budgets before complete canonical encoding/exclusive fresh write. Static-static
composition follows existing semantics. New content has a different full identity;
this is not hot reload, restore migration, a Host/input mapping or future motion
proof. Physical I/O partial fresh files retain the existing disclosure.

The finite actual gate checks use independent dyadic actor bits/SVG triangle vertices,
full unselected nonactor canonical lines and original actor equality, canonical
stability, sorted IDs, mask0, property-edit composition and protected refusals.
Actual local MSVC Release AYEntity_LevelToolChecks passed in 3.41s; the standard tool build completed in 6.188s. This finite gate exercised create/add/place/resize/preview, selected dyadic actor bits and actual filled-polygon points, sorted identities, full unselected canonical policy/original actors and canonical stability, legal mask0, a valid 64-body source and 16 protected normal refusals. The recorded source snapshots matched; the actual executable and artifacts are hash-bound. Evidence is out/detcontent36-40-20261011/stage63-actual-freeze.json and stage63-tool1/result.json. No Sim advance, future walkability, whole-checkpoint golden, authentication, new content Pak execution, broad matrix or native VM acceptance is claimed; native final VM remains Deferred. No production/oracle repair or prior gate reuse was needed for this actual invocation.

## Stage64: path-table edits preserve complete content closure (local verified; native VM Deferred)

Private CLI branches have fixed argc10/6/10 for add-path/bind-path/edit-waypoint.
They use actual finite software text conversion and complete Level factories.
The source and temporary replacement remain whole authoring models. A new sorted
ordinary path is paired with its body binding before validation; no unused policy
can escape. Binding changes only ordinary Static mode to MovingObstacle, initial
velocity to zero and path reference. Character/trigger/one-way/Kinematic/bound
roles and Path2 are refused by that operation. Translating wedges require the
source's existing movingSlopes flag, never an implicit collision upgrade.

The point0 bit contract is positive zero; two-point creation gives equal explicit
travel counts and zero dwell. Editing one existing point keeps immutable playback,
count/role and sharing. Prepared actor origins derive from actor.position, not
shape offset; absolute spawns and every permission table remain. Existing Path2
edits retain their actual selected descriptor. No auto Actions authorization,
runtime phase import, pose write, restart or input owner is introduced.

All current valid formats1..11 retain their branches and explicit identities.
Sorted path insertion can alter index-derived registration IDs, so a new complete
manifest is resolved rather than promising old runtime compatibility. Actual
used-path/role/geometry/full nested-policy,8KiB semantic/64KiB text and combined
Session budgets are checked before canonical encoding and fresh file creation.
Finite points/durations alone do not establish future software sample reachability
or safe collisions. Ordinary refusal leaves no output; physical partial new-file
scope remains.

Actual local MSVC Release AYEntity_LevelToolChecks passed in 4.32962s; the standard tool build completed in 5.938s. The finite authoring gate checked Once/Loop/PingPong spellings, shared per-actor origins versus body offsets, one-point edits and previews, an explicitly enabled moving wedge, existing Path2 role preservation, complete modern Level11 tables, canonical stability, a valid eight-path source and 20 protected normal refusals. Source snapshots matched; the actual executable and raw artifacts are hash-bound in out/detcontent36-40-20261011/stage64-actual-freeze.json and stage64-tool1/result.json. No production/oracle repair or old gate reuse was needed for this actual invocation. No Sim tick, executed trajectory, future sampled reachability, collision safety, whole-checkpoint golden, Host/Pak/matrix, history authentication or native VM acceptance is implied; native final VM Deferred.

## Stage65 bounded content expansion adapter (local verified; native VM Deferred)

The private tool parser/merger delegates semantics to actual Level factories;
there is no new simulation, Scene, Resource or prefab authority.

stamp-solids donor.dlt target.dlt shiftX shiftY old:new[,old:new...] fresh.dlt
has argc8 including argv0. Both ordinary files independently load as complete
validated Level. The map token is1..1024 bytes/1..16 full nonzero decimal UInt64
pairs: exactly one colon per entry, no empty entry, overflow, duplicate donor/new
ID, missing donor or existing target ID. Map order is irrelevant; merged actor
IDs are sorted. Shifts use real finite software FloatText and software addition.
Actual rounding and signed-zero rules apply, so zero shift does not universally
preserve source position bits. A nonfinite translated pose is rejected.

Only unbound ordinary nontrigger/non-one-way Static AABB or filled left/right
wedges qualify, never Character or a path user. All authored actor references
are rejected: Action targets; Interaction trigger/actor/action target; Progress
claim trigger/actor and objective action target; Respawn spawn/binding/regions;
Vitality actor/permission/region; Attack owner/targets; Brain owner/target; Control
owner. Claim/objective/path/counter/rule IDs in separate namespaces are not
misread as actor references. This closes known authored authority, without
certifying unknown application code or remapping gameplay graphs.

The eligible complete initial body is copied, changing only explicit actor ID
and software-translated position. Shape, half extents, offset, layer/mask and
zero velocity/default roles persist. Every destination format/app/input/step,
policy/table and existing actor remains intact. Wedges require destination
staticSlopes already enabled; donor policy is never imported or auto-upgraded.
Actual full merged Level validation/fresh seal and canonical encoding precede
exclusive fresh output. Max64/configured lower bodies, text64KiB/canonical8KiB,
represented geometry/initial penetration and joint namespaces remain binding.
Static-static overlap retains the existing composition semantics.

Output is flat expanded initial content in the existing full identity, not a
prefab/reference/hot reload handle; later donor edits do not propagate. Existing
source/target/output are protected, normal refusal writes no file and physical
I/O failure may leave a partial fresh file. Existing .dlt/.dlc loading recipes
consume it unchanged. No .act/detprefab format, Resource loader, public facade,
permission remap, running-state pose/HP writer, Sim advance or future motion/
walkability/restore migration guarantee is added. inspect/preview stay offline;
actual filled polygons are shown without simulation or history authentication.

Actual local MSVC Release AYEntity_LevelToolChecks passed in 5.13788s; the standard tool build completed in 6.0s. The finite offline gate checked independent dyadic translated body fields, actual three-shape polygon/SVG vertices, permuted mapping and canonical reencoding whole-byte equality, complete unselected destination policy/actors and 22 protected normal refusals. Source snapshots matched; the actual executable and raw artifacts are hash-bound in out/detcontent36-40-20261011/stage65-actual-freeze.json and stage65-tool1/result.json. The product gate passed on its first actual invocation. JUnit stdout was truncated to 1024 characters; only the private freeze reader was adjusted to bind the genuine LastTest.log from the same CLI run directory. No product/oracle repair or gate rerun occurred. No Sim tick, Host, executed future movement, prefab lifecycle, whole-checkpoint golden, unknown application/historical authentication or native VM acceptance is implied; native final VM Deferred.

### Stage66 opt-in content workshop (local verified; native VM Deferred)

An additive branch of the existing Control Host acquires an explicit app66/input9
nine-byte sample protocol. Schema400/logic+validator86 bind immutable full protocol
defaults in globals and every actor copy. Matching Level11 getters configure all
facades once. Input4 controls only Hero Control/Attack plus one authorized gate
Action; Brain3 owns Sentry input and observes its immutable scene before that
tick's gate operation. No HP/path/pose authority or denial retry lives in the sample.

The independently authored final seven-body file matched the entire
fresh current-tool authoring recipe output before Host use. The sole new focused
gate performed320 actual advances across Live128+restore64 and Record128, retaining
actual final bytes and all original tick hashes. Live compares every restored
suffix CP byte; Record existence is not playback/history authentication. Selected
dyadic motion/window checks are not independent whole-CP generation. The original
Control default content, protocol and existing six-path gate remain separate.

Actual local MSVC Release AYEntity_WorkshopHostExample passed in 11.1761s; the affected original AYEntity_ControlHostExample passed in 13.4204s. Seven actual offline authoring commands succeeded and the entire generated canonical content equaled independently authored workshop.dlt before Host acquisition. Live128 plus captured CP64 continuation64 and Record128 performed320 actual advances; final complete CP bytes, every original tick trace and all64 restored suffix CP comparisons agreed. The committed workshop summary records heroHP=18, heroHurts=1, attackStarts=2, attackAttempts=1, brainPulses=2 and finalHash=10463999747462011456 (diagnostic UInt64 string). Original Control complete-byte compatibility was separately checked. Source snapshots were stable within their separate real execution episodes. Final Workshop executable bytes were unchanged; the earlier Control executable SHA remains an honest historical pre-test observation whose path was subsequently relinked, not a current-file byte verification. Exact raw authoring/Host/legacy evidence is in out/detcontent36-40-20261011/stage66-actual-freeze.json. The native-encoded LastTest.log is retained as raw bytes, not JSON/UTF-8 authority. Selected hand observations plus full CP execution equality are not independent whole-CP goldens; closed recording existence is not playback/seek/history authentication. No new interactive, broad matrix, Pak or native VM acceptance is claimed; native final VM Deferred.

The subsequent corrected-content Workshop attempt also remains failed: its selected absolute-X hand check rejected at CP121 (JUnit3.71437s). The earlier expected static cap was a false premise because Enemy is the existing actual Kinematic body, not Static. The only final Host change corrected this narrow hand oracle: absolute XY is checked through CP120; CP121..128 instead check both Y=1.5, EnemyX minus HeroX=0.5 and monotone Hero movement against actual previousPosition. No kernel, Enemy role, permission, profile or runtime behavior was changed. Its already successful seven-command recipe and configure were reused unchanged; only the necessary final Host build and sole Workshop gate continued. The directed earlier CP41 diagnostic retains 40 complete tick-trace rows (1..40), then reports the CP41 mismatch; it is a failed diagnostic prefix, not an extra passed41-tick gate. Both original failure episodes and diagnostic bytes remain bound separately from the final passing execution; no soak or native acceptance is inferred.

The first genuine composite gate is retained: the original Control case passed while Workshop failed its selected hand check at CP41. Diagnostics showed legitimate ordinary-floor X/Y corner contact at fraction0 resolving with the existing fixed X priority; Session had no execution fault. The content revision preserves the original explicitly selected continuousTerrain/terrain8 policy and every kernel/oracle rule. It changes only the new floor layout and stable authored ID so initial strict-X overlap and the intended carrier priority are explicit. The corrected complete template, independently authored expected text and seven-command recipe are bound to the final actual descriptors, not the original failed content hashes. A necessary sole Workshop continuation is new content validation; the already passed original Control case is not repeated, and its composite remains overall failed.

The earlier private pre-test CTest path-discovery refusal is retained in the resumedPreTestFailure receipt. Its completed authoring/configure/build steps and unchanged executable were reused after correcting only the OUT evidence discovery; no product gate or successful tool recipe was repeated.

## Stage67 finite filter/one-way authoring adapter (local verified; native VM Deferred)

These are private offline Tool operations over real Level acquisition/validation,
not new Sim authority. Selected initial fields enter the existing literal content
identity, retaining every selected profile and downstream fixed permission.

edit-filter source.dlt actor-id layer mask fresh.dlt has argc7;
add-oneway source.dlt new-id x y halfX halfY layer mask fresh.dlt has argc11,
including argv0 and command. IDs are fully consumed nonzero decimal UInt64;
layer/mask are fully consumed decimal UInt32. Floats use the actual finite
software binary32 decimal parser, including normal rounding/signed-zero rules.
Half extents must be represented strictly positive; nonfinite/overflow or an
underflow-to-zero half extent is refused.

edit-filter changes only one existing actor's initial body.layer/mask, preserving
its mode/shape/geometry/offset/velocity/trigger/oneWay/character/path, all selected
policies/tables and source format/app/input/step. Active layer0 is invalid; mask0
remains active geometric content, not Disabled.
Retained proxy geometry does not promise an unconditional filtered query hit:
reciprocal collision/raycast filters still exclude a mask0 body.
Full actual Level validation checks authored permissions: an Actions-controlled
initial mask can only0 or its
existing literal collisionMask. Another mask is refused; authority is never
rewritten to make an edit succeed.

add-oneway requires the source's explicit advanced+extended+oneWayPlatforms
policy. Existing create dash supplies it; ordinary character and terrain
starters do not. There is no automatic policy/version upgrade and no artificial
format>=10 restriction on otherwise valid explicit-policy content. The sorted
new unique body is ordinary nontrigger Static AABB, oneWay=true, with zero
offset/velocity, no Character/path/ignored identity. No wedge, trigger, moving
platform or gameplay permission is inferred. Runtime one-way response remains
the existing relative downward top-face crossing with strict X overlap; side,
bottom and already-inside motion is allowed, queries inspect complete AABB
geometry. Existing one-way inside and Static/Static overlap semantics remain;
the authoring tool does not promise general overlap rejection or repair.

Both commands load/validate complete ordinary source content, edit local
authoring only, then actual full initial Session validation and canonical
encoding precede exclusive fresh output. Bodies64/configured lower capacity,
source64KiB/canonical8KiB, represented geometry and joint namespace/authority
bounds remain binding. Existing source/protected output are never replaced;
normal refusals create no destination, physical I/O failure may leave a partial
fresh file under the existing writer contract. All unselected fields/tables and
versions persist. Full existing content identity includes the changed body.

inspect appends actor.oneWay Bool; old fields remain. Preview already renders
true box/top line and one-way role without simulation advance. A mask0 platform
still appears in geometric preview. Adding one-way does not supply a drop-through
timer/input or grant Actions collision-control permission for that role.
No new capability/format/facade, physics profile, Scene/runtime writer, editor,
hot reload, replay migration or future movement/walkability guarantee is added.
Existing .dlt/.dlc acquisition and canonical bits remain the current recipe.

The finite CLI checks select independent dyadic body/box/top fields, full untouched
policy/actors, canonical stability, mask0 active role and actual authorized-door
refusals. They do not execute movement/replay or authenticate history. Actual local MSVC Release AYEntity_LevelToolChecks passed in 6.08132s; the standard tool build completed in 6.485s. The finite offline gate verified selected dyadic box/top fields and role flags, full unselected policy/actors, canonical stability, mask0 active geometric content with reciprocal filters, actual authorized-door refusal, bounded-body capacity and protected argument/role refusals. Matching source snapshots, the actual executable, raw CLI artifacts and genuine JUnit/LastTest log are bound in out/detcontent36-40-20261011/stage67-actual-freeze.json. The document reader does not run product tests. No Sim tick, Host/movement/replay execution, whole-checkpoint golden, unknown application/historical authentication or native VM acceptance is implied; native final VM Deferred.

## §1 制作入门

[确定性关卡制作入门](tools/detlevel/AUTHORING.md)给出实际执行过的矩形、坡面、编辑、共享路径、实体组
复用与单向平台步骤。27条finite制作命令均通过，完整源码与工具身份相同。
它制作初始内容；运行与恢复证据由组合Host示例提供，native最终VM仍延期。

## §2 Stage69 registered collectible progression

Stage69 LocalPassed / NativeDeferred: one actual standard Host gate AYEntity_ChallengeHostExample in 14.3985s. Live128 plus actual CP97 restore31 (159 advances), and Record128. Real collision Enter is queued at CP97; processing tick97 applies collectible-disable Action sequence1, counter1/objective1 and gate-disable sequence2. CP98 retains the pre-Flow Brain sight observation. Final claimed stamp97, counter1, objective true and both masks0 were read from registered authority. Complete actual CP97/final checkpoint/trace compare between Live and Record; 31 complete restored suffix checkpoints compare inside Host. Independent motion bits stop at CP120; thereafter actual two Kinematic actors maintain Y1.5, X separation.5 and nondecreasing previousPosition. HP/Attack use actual observations, not copied future counts. Record existence is not playback or authentication; no new numeric/backend matrix, runtime profile, native VM or long campaign. Evidence: D:\Aliyat\AliyatEngine\out\detcontent36-40-20261011\stage69-challenge1\result.json.

## Stage70: complete immutable content closure (local verified; native VM Deferred)

The tool changes only one selected body.offset or path.playback field. Existing actual Level/Path/FloatText facades perform every semantic/role/geometry/joint-budget check. No runtime state is manufactured.

The argument counts including argv0 are7 and6. Source must be a complete
valid current Level1..11. IDs are full-token nonzero unsigned decimal: actor
UInt64 and path UInt32. Offsets use the existing finite ASCII software FloatText
parser, including preserved signed zero; no native float intermediate is used.

edit-offset changes only the selected body's geometry offset. Its pose, shape,
half/layers/mask/role, path binding, all waypoint offsets and absolute respawn
spawns remain. A bound path still starts at actor.position, never body.offset.
The represented initial geometry can become invalid or overlap other solids;
actual full validation decides before any output is created. Preview shows exact
software endpoints of that new initial geometry, not a current checkpoint.

edit-playback changes only one existing immutable path playback field, for every
sharing actor. It preserves path ID/count/points/travel/dwell/movingTrigger role,
all bindings and full permission tables, including an already authored Path2.
Once/Loop/PingPong are the actual existing Path modes; Loop includes its real
last-to-first leg rather than a promised teleport. This does not execute a path,
restart/import its cursor, authorize Actions or prove future sampled reachability.

Format/application/input/step and all unrelated content remain explicit. A real
fresh Session/manifest validates the edited complete Level and canonical encoding
finishes before exclusive fresh output. Changed content resolves a new full
contentHash/manifest, not old-checkpoint compatibility or live hot reload.
Existing64-body/8-path/24-point,64KiB text/8KiB semantic and joint Session limits
still apply; no table size or capacity is upgraded. Normal validation/argument
rejection creates no output. Physical I/O failure can leave a partial new file.
No core/wire/API module or capability entry is added. Actual local MSVC Release AYEntity_LevelToolChecks passed in 6.84019s; the standard tool build completed in 6.141s. Eight successful property CLI calls and eleven normal refusals checked selected independent software geometry/offset fields, path sharing and playback edits, complete unselected source policy/actors, canonical stability and protected normal refusals were checked by that finite offline gate. Source snapshots, the executable, raw CLI outputs and genuine JUnit/LastTest log are bound in out/detcontent36-40-20261011/stage70-actual-freeze.json. The document reader executes no product. No Sim tick, current checkpoint, Host/path movement, restart/reachability, unknown application or historical authentication is implied. No new capability, entry, module, wire/profile or test target is added; native final VM Deferred.

### Stage71 verified bounded offline recipe1

Stage71 verified offline recipe1 runner wraps one operator-selected, full-SHA256-pinned aydetlevel executable. JSON declares only closed authoring commands, exact structured parameters, bound ordinary .dlt sources, previous-step references and fresh leaf outputs; manifest cannot select a shell/executable. The actual CLI remains the software FloatText/Level/fresh-seal validator. Recipe1 <=1MiB, 1..64 steps, <=16 source bindings; .dlt <=64KiB, SVG <=1MiB, logs <=2MiB each, parsed CLI JSON <=256KiB, aggregate output/log <=64MiB, receipt <=8MiB, each process30s. Finite grammar/range/reference/output preflight occurs before a fresh child is created. All input/manifest/tool/previous-output byte fingerprints are rechecked at each step. Successful stdout/stderr/exit/selected contentHash are retained; a runtime refusal preserves completed-prefix/partial files and stops the suffix, without multi-file atomicity or resume/overwrite guarantees. No Sim tick, current CP, gameplay authority, new Level/profile/wire/asset registration, remote/native acceptance or authentication is added. Tool SHA and source SHA are input bindings, not provenance certification. Existing generic creation/shape/path/stamp/one-way/filter constraints apply unchanged; mask0 leaves authored proxy geometry but reciprocal filtered collision/ray does not match it. Actual local MSVC Release existing AYEntity_DetLevelTool build completed in 0.6719999999913853s; the finite check_recipe.py process passed in 4.01600000000326s. Two real recipes executed 15 successful CLI commands, checking complete canonical and SVG bytes and selected wedge/shared-path/one-way geometry. Five graph/source/size preflight refusals created no fresh child. A separate failed recipe actually ran two CLI commands: successful create then finite-software-value refusal, preserving the successful prefix and stopping the suffix. Selected source snapshots and tool-before/after bytes matched; the five installed source files, raw process logs, recipe/checker receipts and full finite artifacts are bound in out/detcontent36-40-20261011/stage71-actual-freeze.json. No CTest or JUnit case was created or claimed; catalog validation retains existing AYEntity_LevelToolChecks. No Sim tick, current checkpoint, gameplay authority, future movement, whole-checkpoint golden, OS-creation identity authentication or native acceptance is implied. SHA bindings detect incidental byte changes, not provenance certification; native final VM Deferred.

## Stage73 verified ordinary static removal

Acceptance: selected local offline checks Passed; native final VM Deferred.

Stage73 verified remove-solid <source.dlt> <actor-id> <fresh.dlt> is finite offline initial-content editing (argc5). The ID is strict nonzero decimal uint64. Only an authored ordinary Static AABB or filled left/right wedge with no Character, trigger, one-way, ignored reference or path binding is eligible. It reuses stamp-solids full actor-reference closure: Actions targets, rules trigger/actor/action target, Progress claims, objective actions, Respawn spawns/bindings/regions, Vitality actors/permissions/regions, Attack owners/targets, Brain owners/targets and Control owners reject removal. Numeric counter/path/rule/objective/permission IDs alone are separate namespaces. No reference repair, ID reassignment, policy/version promotion or other actor/table edits occur. The entire ordinary source is loaded and validated; the remaining Level is validated through actual factories and a fresh scratch seal, then encoded before exclusive fresh output. Full content identity changes, while every unselected actor and complete policy/table remains. Existing destination is protected; a failed physical new-file write may leave a partial fresh file. No Sim tick, runtime despawn, future support/reachability guarantee, new facade/format/profile/capability/module or authentication is added. Actual local MSVC Release AYEntity_LevelToolChecks passed in 7.36969s; standard tool build completed in 7.515s. Eight successful removal CLI calls and thirteen protected normal refusals checked AABB/left/right wedge removal, complete remaining actors/policies/tables, canonical whole-byte equality and genuine independent counter/path numeric namespaces. Matching source snapshots, actual executable and raw CLI/JUnit/LastTest evidence are bound in out/detcontent36-40-20261011/stage73-actual-freeze.json. No Sim tick, runtime despawn, future support/reachability, unknown application or historical authentication is implied; no core capability/format/profile/wire/test target/module is added and native final VM Deferred.

### Stage74 verified closed property/removal recipe commands

The current recipe1 wrapper accepts 17 closed commands; Stage71 initially exposed 14. Stage74 extends that command set with edit-offset (actor/x/y), edit-playback (path/playback), and remove-solid (actor). These map only to the operator-pinned real CLI argv; manifest schema1, all previous commands/fields/source bindings, budgets, fresh leaves, failed-prefix preservation and stopped suffix remain unchanged. IDs are canonical nonzero decimal UInt64 actor strings/UInt32 path strings; playback is once/loop/pingpong; coordinates use bounded software-decimal tokens and real FloatText/Level validation. Offset affects only body.offset; paths remain actor.position-relative and do not add offset. Playback updates only an existing shared path mode without changing owners/waypoints or promising future reachability. Remove-solid delegates complete actual authoring reference closure and role restrictions to the real CLI: only unused ordinary Static AABB/filled wedge geometry, no trigger/one-way/character/path or gameplay authority references, no automatic repairs or format/policy promotion. The new shared-properties recipe adds two platform instances, changes one geometry offset and shared playback, and removes a third unused Static actor. The real finite check_recipe.py process passed in 5.5310000000172295s against the exact already accepted Stage73 CLI; no tool build, CTest or JUnit was executed or invented. The unchanged first two recipes and new shared-properties recipe actually executed 9, 6 and 12 successful CLI commands (27 total). Five existing graph/source/size refusals created no fresh child. A separate deliberately failed recipe ran two actual CLI commands: its successful create prefix was preserved, the finite software-value refusal was retained and the suffix stopped. Selected dyadic geometry, body-offset versus actor-position path origins, shared playback/owners, complete unselected canonical text and complete canonical/SVG bytes were checked by real receipts. Three installed source files, stable selected source snapshots, identical accepted-tool bytes, process logs, successful recipes and the failed-prefix receipt are bound in out/detcontent36-40-20261011/stage74-actual-freeze.json. The document reader runs no product. No Sim tick, current checkpoint, Host movement, independent full-checkpoint golden, OS-creation identity authentication, transport/backend matrix or native acceptance is implied; final native VM Deferred. Selected dyadic bits/endpoints, complete unselected canonical text and whole canonical/SVG bytes are checked; this does not execute simulation or generate an independent full-checkpoint golden. No C++ core, Level/wire profile, new capability/module, transport/native authentication or backend matrix is added. Selected local finite recipe checks Passed; native final VM Deferred.

The original Stage74 OUT checker had an incorrect open-path expectation for its third recipe's Loop preview. Before actual execution, the explicit closing first waypoint was restored only in that new expectation; old PingPong, runner, recipe inputs, kernel and authoring policy were unchanged. The original frozen proposal and narrow loop-expectation-revision remain preserved.

No CTest or JUnit case is introduced; the existing validation target remains AYEntity_LevelToolChecks.

## Stage76–78：binary64 注册闭包与 rigid3D profile1

Typed state追加Float64=15，variant旧索引/类型码保持；finite二进制64字段独占一条
完整lane。manifest5仅在存在binary64字段时生成，新增binary64 profile1，并保留
validator/logic两表（可空）；旧manifest3/4非空语义及无Float64的旧字节分支保持。
读侧拒绝未知profile、旧manifest的type15和无binary64 surface的manifest5。
CP/input envelope1、Pose snapshot2、旧Numeric/2D/Replay字段没有提升或迁移。

Rigid3D全部可变状态属于body/history注册字段，所有immutable config/joint表
进入policy globals/default副本与logic identity。闭包验证shape/mass/惯量/姿态、
budget、完整policy副本、固定joint端点和trigger frontier；没有mutable callback缓存。
Scratch body数组稳定ID排序，重建world inertia/axes，固定子步做力/陀螺项/姿态积分，
SAT/clipped-face/sphere几何后按pair/feature顺序求累计法向/切向冲量并投影摩擦圆盘。
Distance/BallSocket/Fixed约束同样稳定排序；有限位置/角度校正。最终事件预算、几何和
状态检查先于pose/typed/global提交，成功后清零force/torque；故障沿用Session与Rollback边界。

Domain仍为有限binary32球/OBB，受角步<=1rad/substep和分量<=1e6限制。
不借用Jolt，不补Capsule/Mesh/CCD/睡眠/动力学岛/跨tickwarm cache或一般3D角色。
不将其它系统写pose自动沙箱化，应用承担sole-owner闭包约定。
新标准Host示例同时注册Float64时钟，在同一manifest5状态中实际运行/录制/恢复/播放。
验收和源码入口见[Stage76–78](../../AYDocs/DETERMINISTIC-PHYSICS-NUMERICS-STAGE76-78.md)。

## Stage79–82：binary64 几何闭包与 rigid3D profile2

稳定state type16..18追加于既有variant末尾，不重编号旧值。DetStateLayout宽度从canonical initial
编码确定；decoder分别验证full64-bit finite lanes。manifest6只在新geometry surface存在时发射，
追加math64/rotation64/angular64 profiles；scalar-only5与旧1..4路径保留。Raw quat不是unit语义，
应用validator负责。标准pose/dt仍32，matrix不注册对象内存。

Rigid3D body/schema2追加continuous bool；policy2封存skin/hit/cast预算；joint2每joint15字段，
limits/motor合并canonical UInt32 flags，8joint+2header为122字段。logic version/hash2隔离旧profile1。
Capsule localY、segment0=sphere，惯量含半球中心偏移；segment-OBB距离在plane crossing intervals
求有限quadratic minima，稳定最早t。每capsule pair一个contact，inside用稳定minimum box axis。

Hinge两轴对齐+anchor3行，twist自由；Slider两横向anchor行+rotation3行，axis travel自由。
Hinge wrap[-pi,pi]限位、Slider signed-distance限位，motor lambda scratch每substep按force*dt clamp，
position阶段只修约束，所有策略进入注册joint global/actor defaults。没有warm cache/servo/breakage。

Pure sphere sweep用当前CP冻结geometry；runtime CCD只准Static geometry+Dynamic spheres且无joints，
按relative displacement conservative planes求最早impact，推进全部sphere并施加冲量，再走remaining。
Stable pair IDs/earliest fraction，量化/iteration/hit预算明确失败；scratch所有检查后physics写入。
skin上小分离/闭合<=slop交给离散校正，sensors保留end-boundary事件语义。CCDradius>=2*skin。
Numeric、motor/contact scratch每tick从closure重建，restore/实际late-input重新执行一致，无进程隐藏缓存。

必要Windows checks与双scenario标准Host；完整CP/trace相等是生产路径证据，不是独立whole-CP golden。
最终原生VM Deferred，范围/失败材料见Stage79–82文档与out/detcompletion79-20261014。

Pose publication preflights complete snapshots, restores exact solver quaternion bits and retains two logical revisions; no setter renormalization after final trigger geometry.32 nontrivial-rotation checks expose non-idempotent normalization and assert integrator/published bits equality.

## Debug content extension (2026-10-15)

Successful installDetBrain2D retains immutable owned diagnostic policy copies on DeterministicSession::debugBrainConfigs2D. They never enter canonical state, manifest, replay or checkpoint bytes. The editor uses the standard DeterminismHost session and matching checkpoint detBrainState2D; sensing/target/patrol/intent drawings are historical pre-motion observations and never recompute LOS or write inputs. Rigid/skinned render extraction tags optional Entity/World provenance for renderer diagnostics. Particle observations use existing instances and budget counters; GPU reserved capacity is never reported as a live count.

Module-local regression sources were updated. Runtime tests and interactive editor acceptance are deferred by the current task request; previous validation reports cover the earlier baseline. These changes remain uncommitted until focused runtime checks are requested and pass.

## Extended diagnostic observations (2026-10-15)

DeterministicSession::debugPolicies2D exposes Session-owned immutable copies of successfully registered collision, character, path, interaction, respawn and flow policies (64/type, best effort allocation). Diagnostic metadata changes no schema, manifest, checkpoint, replay or canonical simulation bytes. Readers pair it with the same Session checkpoint. CameraRuntimeSystem optionally captures actual adapter outputs (256 probes), and returns owned collisions/view transition observations without issuing queries or advancing transitions. Capture defaults off; clear only removes diagnostic probes.

Regression sources are included. Runtime tests and interactive editor acceptance are deferred for this content task; untested changes remain uncommitted.

## Camera / spatial hierarchy integration (2026-10-14)

Camera controllers bind persistent Entity identity with a World-scoped runtime handle; explicit missing targets cannot rebind by name. Presentation control samples world-space ancestor poses and converts once back to local position/orientation through the same alpha, preserving local scale and refusing singular/sheared parents.

Entity.PhysicsIntegration installs the default Jolt sphere-sweep adapter. Host custom queries override it; collisionEnabled explicitly disables per controller. The finite-volume query ignores sensors/self/target bodies, checks generation handles and reports initial penetration at zero center travel. Null/Mock/2D return Unsupported. Orbit distance plus collision radius/padding implement the camera arm and damped recovery. Explicit manager adapters must be detached before manager destruction.

Editor has stable target selection, collision parameters, and undoable main-window hierarchy dragging. CameraRigProject is a portable visual/authoring fixture; its Wall is visual-only, while AYEntity_CameraRigIntegrationTests exercises actual Jolt wall avoidance, lens effects/blending, self-ignore and recovery. See ../../AYDocs/CAMERA-SYSTEM.md and the integration evidence in ../../AYDocs/ENTITY-SPATIAL-HIERARCHY.md. Native Computer Use acceptance is deferred by user request.

## Tilemap Scene animation mirror arithmetic (2026-10-22)

`TilemapAnimationRuntime` now matches the AY2D CPU helper's elapsed-time
arithmetic while retaining AYEntity's per-path resource cache and visible
revision. Forward microsecond subtraction is unsigned after the order check,
so an `INT64_MIN` to `INT64_MAX` clock span cannot overflow. Sub-millisecond
remainders carry across ticks; clock reversal resets the remainder. Positive
duration frames skip complete cycles before a bounded walk, so a long pause
does not run work proportional to elapsed frames. Zero-duration frames keep
their stop behavior and elapsed milliseconds saturate instead of wrapping.
The resolved buffer and revision update only when the visible frame tile ID
changes. Cross-module tests run the AY2D and AYEntity implementations through
short steps, a 60-frame sequence, extreme jumps and reversal; the Harbor
content sample exercises the same production Scene path on D3D11.

The tick system still samples `performanceNowUs()` directly; pause and time
scaling of the game clock do not apply automatically. `ensure(path, resource)`
still caches the first animation table under a path until `clear()`. Clock
source and resource reload semantics are separate integration decisions, not
changed by this arithmetic alignment.

# 2026-10-23 arbitrary-up presentation

The 3D camera controller maps local yaw/pitch/roll through a frame that rotates
Y onto its serialized `upVector`. Look-at first resolves forward in that frame,
then applies optional bank. The default up/roll preserves old scene behavior;
invalid up or roll leaves the prior pose untouched. The particle presentation
system holds a borrowed `GravityQuery3D` pointer, passes it to CPU runtimes and
forces a diagnosed GPU-to-CPU fallback while the pointer is installed. The
owner clears it before destroying the provider. No physics module dependency
is added to AYEntityCore or AYParticle.

## Intrinsic Spatial gravity (2026-10-23)

`SpatialGravitySettings` is value data on Spatial Entity, independent of
Transform and not a removable component. `setSpatialGravity` validates values
before replacement. Data Entity has no gravity settings. Scene schema6 writes
it under `spatial.gravity`; schema5 and earlier load with default World mode.
Editor history, duplication and Scene save preserve the value.

`Entity.PhysicsIntegration` gathers enabled sources at each FixedPrePhysics,
using world position as center and Entity ID as tie key. The 64-source cap is
deterministic by Entity ID. Uniform/box direction is world-space; boxes remain
axis-aligned, independent of source rotation. Channel masks filter before
priority selection. A Field receiver samples only matching sources; uncovered
space produces zero field acceleration. A Custom receiver applies its authored
world-space acceleration. None uses no gravity. World uses PhysicsManager's
global gravity, multiplied by intrinsic multiplier and the legacy
`RigidBodyComponent::gravityScale`. The legacy scale remains authoritative for
2D and compatible 3D scenes, but is not exposed a second time in the new
Spatial gravity inspector. Field/Custom/None set backend gravityScale to zero;
the former two enqueue mass-independent acceleration for dynamic 3D bodies.
Static and kinematic bodies do not receive acceleration. Nonzero global
gravity may still affect other bodies that are not Field/Custom/None.

Character handles remain gameplay-owned. The bridge's explicit
`setCharacterInputForEntity` reads the same Spatial value and field after
pre-physics sync, then sends a gravity override when needed. World mode with
default multiplier leaves the character descriptor's own gravity scale alone.
Changing Entity gravity does not rotate the camera; camera up/roll are a
separate presentation choice. Runtime field sampling is float/Jolt based and
does not join deterministic lockstep state.

## 2D authored-action presentation adapter (2026-10-24)

`presentActionFrame2D` is a small optional bridge from AY2D's completed
`ActionStep2D` to `SpriteComponent`. It changes the source UV rectangle and
horizontal flip bit while preserving vertical flip and all other Sprite
properties. It does not step the action runtime, infer gameplay hits, or
claim rollback authority. A game selects this presenter instead of the
independent `SpriteAnimationSystem` for any one Sprite.

## Named pixel clip presentation (2026-10-27)

SceneOverlay Sprite samplingQuality 2 selects a nearest-texel atlas shader and
uses a distinct material cache key from linear (0) and Retro AA (1). Clip
presentation leaves that Sprite property under game control. Masked and
WorldLit2D Sprite materials do not use this setting.

`presentSpriteClip2D` reads a validated AY2D frame and writes the texture,
pixel-accurate UV, quad center and size to a separate visual Spatial Entity.
Its local parent anchor must have unit scale; gameplay actor Transform and
collision remain untouched. Replacing an atlas page clears stale resident
texture ID. The game creates/owns the visual hierarchy, chooses clips and
advances its presentation clock before SpriteRenderSystem. One Sprite has one
writer: it must not also carry SpriteAnimationComponent. Root motion, gameplay
events, save state and Pak residency are outside this presenter.
The explicit mirrorX overload sets the horizontal UV flip and reflects the
trimmed quad center around the authored logical pivot. The legacy overload
does not own Sprite.flip. Games mirror sockets with AY2D's matching overload.
`presentSpriteClipSocket2D` applies that same pivot-relative, optionally
mirrored socket position to a sibling attachment Transform. It leaves the
Transform unchanged on missing sockets or invalid scale. Attachment lifetime,
visibility and gameplay effects remain with the game.
`presentSpriteClipAttachment2D` composes a source player socket with a second,
independently timed clip player. The socket Entity is a sibling of the source
visual under the unit-scale actor anchor; its child presents the attachment
clip. The source mirror reflects only the socket, while the attachment mirror
controls the overlay quad separately. A missing source socket or invalid overlay
pose hides the attachment Sprite without moving either Transform. A valid call
updates both and makes the Sprite visible. The host advances both clocks, owns
the hierarchy and texture residency, and may rotate the socket Transform for
continuous visual effects. It does not infer sockets from image pixels or turn
presentation cues into gameplay state.
`snapSpriteAnchorToScreenPixel2D` optionally projects an interpolated visual
anchor through an orthographic CameraFrame, rounds its viewport-local pixel
coordinates, and unprojects at the same depth. It does not write the actor or
camera. Rejection preserves the caller output. This only stabilizes the anchor;
non-integer source texel footprints, rotation and filtering remain independent.


## WorldLit2D Sprite pixel sampling

Sprite samplingQuality=2 maps to the existing WorldLit payload Nearest value;
0/1 retain Linear (Retro AA remains SceneOverlay-only). The renderer obtains
inverse dimensions from the bound live albedo in both GBuffer and shadow
cutout stages, so Entity does not duplicate GPU texture size/lifetime state.

Tilemap animation resolves relative atlas textures through the tilemap's asset
mount and tracks definitions independently from tile occupancy and atlas-grid
geometry. Each cached chunk rebuilds when a tile first enters an animation or an
atlas texture changes. Extra layers on external grid tilemaps use the same
visibility, animation and tint rules as the base layer. Point-sampled tilemaps
and sprites preserve the authored UV bounds. WorldLit tilemap shadows preserve
mirrored cell order, and their 16-bit batches can address vertex 65535.

Grid Sprite animations carry the remainder of the microsecond conversion across
presentation updates. Pause retains that remainder. Restart, configuration
changes and once-mode completion reset the grid clock.

Tilemap chunk vertices carry one normalized texel-center rectangle per tile.
Dense grid atlases and authored rectangles populate it with the same bounds
at all four corners. The SceneOverlay 4-tap and 9-tap shaders use it to keep
each neighboring sample on the source tile.

In WorldLit mode, TilemapRenderSystem sends authored semantic shadows to the
depth-tested world color composite with their baked geometry, layer and tint.
SceneOverlay mode keeps these shadows in its camera overlay ordering.
