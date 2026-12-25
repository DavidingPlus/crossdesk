# 原生设备目录扩展 · 阶段 2A / 2B

## 开工计划与边界

基于 [前期研究](native-device-directory-research.md) 第 10–16 节的主窗口直连方案。第一阶段有限可行性已通过，B 的离线记录和本轮 PoC 分开审核。仅验证 Windows 用户进程，不开发账号服务。官方基线为 master b0d09c57，当前功能分支 HEAD 为 76d231c8。先剥离 8aedd25d 和 MiniRTC 未提交补丁，保持 gitlink 8f9e9651。只用已有工具和缓存。

|阶段|文件与职责|验证条件|
|---|---|---|
|2A|将 gui/features/devices/mock_directory.h 换成通用快照、来源接口和 Slint 适配器。gui_application.cpp 仅在主窗绑定，main_window.slint 去掉模拟业务按钮，保留来源切换、分组和原卡片|同 ID 换号、旧版本、删行、按下期间刷新、重绑与来源关闭均不能串用。手输、近期、已连和仅查看沿用原入口|
|2B|在原 devices/*.cpp 通配内实现 Windows 通道。独立 examples/directory-provider 只依赖 Windows 与已有 JSON 库。宿主不启动外部程序|缺席、误接、协议错误、超时、正常退出、进程终止与重新接入。只接受对当前请求的有界完整快照|
|复核|更新 desktop/tests/slint_ui_smoke_test.cpp，另放协议测试、双进程测试及连接探针。保存命令、日志、补丁和每文件统计|对照禁用 UI、主窗实际点击和原生入口离线参数。尝试项目 UI 测试与宿主翻译单元，不重试整机环境|

重查 instance_activation.cpp 仅传激活，device_cli.cpp 有设备命令和凭据语义，LocalHostChannel::Authenticate 限同映像及 SYSTEM/控制台身份。均不接入其端点。借用 named_pipe_deadline.h 的句柄管理和 CLI 的非等待模式，独立消息管道限定本机、当前登录、指定程序。宿主轮询请求只含协议和序号。账号、分组、设备和模拟状态来自 Provider，连接动作只从主窗进入。首版限定公共服，不把状态写入原在线缓存。不可用时回到原生视图。

保留整机运行和授权真机远控为待验项。禁止用固定模拟 ID 联网。若需改动认证、传输、MiniRTC 或大改官方逻辑，停止并交审。

## 结论与审核状态

**在 Windows 离线验证范围内可行。** 账号切换、样例设备及其状态已经移出客户端。独立进程只依赖 Win32、C++20 和 nlohmann/json，未引用 CrossDesk 头文件或链接 MiniRTC。换成另一个提供相同协议的进程只需在启动宿主前指定其映像路径。宿主保留通道、目录投影和点击校验。尚未验证真实服务、真实账号或完整客户端。待 Chat 独立审核，未进入产品开发。

```text
窗口绑定 → BindLocal → 用户级独立管道 → 查询 CD1 序号 → Provider
                                 ← 全量快照 ← 账号和设备模拟
             校验 → Current → View → directory-rows → 官方卡片
用户点击 → 刷新并重查行键与 ID → connect_requested / recent_view_only
         → ConnectFromUi → 原认证和会话路径（离线探针在 ConnectTo 截断）
```

### 2A 宿主契约

- `directory.h` 定义不可变的 `Current = shared_ptr<const Snapshot>`。每份快照含账号代次、版本、账号标签和设备序列。一个来源对应一个已校验的进程通道。账号是 Provider 声明的标签，不能据此证明归属。回调 `Poll()` 在 UI 线程返回最新完整对象。无变化时沿用指针，失效返回空指针，空设备数组仍是合法目录。新适配器负责在发布前校验内容、版本和通道身份。
- `directory::View::Bind(window, poll)` 只持有窗口裸指针。窗口回调共同持有 View，View 持有定时器、快照和来源。定时器不持有窗口强引用。窗口销毁释放通道，不启动、结束或注入第三方进程。正常程序仅在 `BindMainCallbacks(false)` 绑定一次。测试可替换内存来源。配置是启动时读取的进程环境变量，不支持热改配置。
- `BindLocal(window, public_server)` 是唯一接线点。Windows 上未设置或清空 `CROSSDESK_DIRECTORY_PROVIDER` 时没有管道和额外定时器。其他平台为空实现。显式启用时宿主创建监听端，未接入或校验失败时仍可手输及使用历史。切服中或自建服不投影也不允许点击，通道可继续收公共服模拟快照。切回公共服只恢复入口。不开启桌面墙来源。
- 每 50 ms 非等待检查一次，另在点击时先检查。首次收到有效目录只显示「我的设备」入口，用户自行打开。账号显示为只读标签，分组按快照首次出现顺序循环。模拟更新、切号由外部程序驱动。首版保留手动进入，未实现前期研究中登录后自动选中。空状态、目录状态和失去来源分开处理。
- `Render` 为可见记录构造值初始化的 `ui::RecentConnection`，只填键、ID、名称、分组、平台和三态在线提示。切号重置分组，同账号刷新尽量保留分组。目录不写历史、缩略图、信令在线缓存或工作区。模拟在线仅供展示，不产生订阅，不代表已认证或已连接。关闭目录清空可见行，断开清除快照并返回原视图，不取消已有认证草稿或会话。
- 卡面、主按钮、仅查看统一回传行键、ID 和查看标志。每次重建都从窗口计数器发新键，耗尽停止发键。用当前可见索引重查内存中的不可变记录，拒绝刷新期间的旧动作、非目录、墙窗口、无本机身份、本机及错误 ID。即使同 ID 位于相同槽位，旧键也不能再用。目录无历史管理、断开或电源动作。普通入口沿用主窗查看模式，仅查看固定为真。连接后使用原有本机密码查询策略，任何密码都不交给 Provider。
- 失效边界为**宿主已观察到的最近有效快照**。两次查询之间的服务端变更无法即时获知，已交给原生连接链的动作也不随目录撤销。真实授权不能依赖这层检查。

### 2B 本地协议 v1

Windows 消息管道 `\\.\pipe\CrossDesk.Directory.v1.<宿主十进制PID>`，宿主为服务端。单实例、首实例保护、拒绝远程、显式受保护 DACL 只授予当前登录 SID。宿主从操作系统取得客户端 PID、终端会话、登录 SID 和完整映像路径，路径与配置逐字符比较，并持有进程句柄检查存活。Provider 由用户或测试独立启动，按显式 PID 打开通道，核对服务端 PID，限制模拟级别。宿主从不执行环境变量中的文件。

参见 Microsoft [命名管道访问控制](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights) 和 [消息、读取与等待模式](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-type-read-and-wait-modes)。这里用非等待轮询处理有界小消息。未把同步句柄当后台异步任务，未复用带凭据的 CLI 或系统服务权限。

|项目|契约|
|---|---|
|请求|一条 ASCII 消息 `CD1 <正十进制序号>`，无换行和终止符。进程内 UI 线程递增，跨重连不重置。首次接入立即查询，此后最短间隔 250 ms，至多一个未答请求。无账号密码、设备 ID、远控动作或任意命令|
|响应|单次写入一条 UTF-8 JSON 数组 `[1, request, "public", epoch, account, revision, rows]`。最多 16,384 字节、64 行，禁止附加字段、对象、原始 NUL 或超出结构的嵌套。包边界由消息管道提供，不拼接半包|
|行|固定 `[id, name, group, platform, presence]`。九位 ASCII 数字字符串且批内唯一，保留前导零。平台限 windows、linux、macos。状态为整数 −1 未知、0 离线、1 在线。账号、名称、组名分别限 32、48、16 字节，允许 ASCII 字母、数字、空格、下划线和连字符，不允许空或两端空格|
|关联与顺序|版本为整数 1，序号必须匹配当前查询。代次、修订号均为正 uint64。通道内代次不得回退，同代次账号不能变，修订号不能回退。同版同内容只续期，不重排行键。同版异内容拒绝。切号增加代次，可以重新从版本 1 开始。重连重新核对进程、清空旧水位并要求新查询，不能证明新进程提交的业务内容一定更新|
|错误和退出|超长、错误形状、多个堆积响应、无请求响应、错误来源、旧版本、读写错误、进程退出或 2 秒未收到有效响应均关闭当前会话并恢复监听。检测依赖 UI 调度。宿主没有外部程序管理权限，重连由新 Provider 打开监听端。响应不承载控制指令，协议没有操作回传|

例，独立程序在收到 `CD1 42` 后可以返回以下单条消息。

```json
[1,42,"public",2,"Demo B",1,[["012345678","B Laptop","Office","windows",1]]]
```

路径匹配和 PID 校验属于本地 PoC 的来源限制。假定指定路径及运行环境可信，同一登录下的恶意替换、进程注入、占用端点、跨完整性级别与真实安装配对不在证明范围。序号只做关联。正式来源需单独评审身份、互信、重放防护及资源限额。账号标签、状态和设备清单均不具备远控授权效力。

## 实测和复核方法

Windows x64，原有 VS 2019 Build Tools 14.29、Slint 1.19.1、nlohmann/json 3.11.3。以下日志位于 `build/phase2/`，审核压缩包保持相同相对路径。最终七项命令均返回 0。独立测试保留 assert，项目冒烟用显式失败返回码。日志来自 PowerShell 重定向，部分为 UTF-16LE。

|证据|实测结果及限制|
|---|---|
|`final-ipc.log`|C++ 解码测试拒绝错误版本、账号串用、旧代次、旧修订、同版异内容、非法 ID、重复、非法状态、超限和额外字段。实际管道测试覆盖抢占第二实例、无响应超时、旧连接序号、16,385 字节输入、未请求回复、对方仍存活时关闭管道、映像不匹配。独立子进程两轮完整响应，一轮主动终止，退出码依次为 0、37、0。每次均清屏并恢复监听|
|`final-smoke.log` 和 `final-project-run.log`|独立 SDK 和项目构建的 Slint 主窗均通过。内存快照覆盖三处按下期间切号或切源、分组、刷新、旧键、零键、本机、空本机身份、重绑、历史菜单、认证草稿和断开确认。已连行由测试注入，状态栏的已连接文字也是夹具|
|`final-probe.log` 和 `probe.cpp`|独立进程送目录给 Slint 主窗。用真实按键位置触发原绑定和 ConnectFromUi，确认手输及目录请求均为空密码、remember 和 bypass 均为 false、load_saved_password 为 true。仅查看保留。切服、进程终止和重新接入后旧键均拒绝，主窗销毁后 Provider 结束。探针提取真实片段，ConnectTo、凭据读、会话和断开均由测试替身接管，密码提示、拒绝、重试及取消为合成事件，无 Join|
|`final-project-ui.log`、`final-project-gui.log`、`final-project-local.log`|Xmake 生成并链接 slint_ui_smoke_test，分别编译真实 gui_application.cpp、directory_local.cpp。未链接本轮整个 crossdesk|
|`audit.txt`、`*.ppm`|中文 640×472、winit-software、缩放 1。未绑定、禁用、启用但缺 Provider 三张图与前期官方基线 baseline.ppm 逐字节相同，SHA-256 均为 `2f87dbe9e98d759762942fe2bed88384c0c291ebfc6e547c41d54197d9d51f67`。检查了账号和空目录截图。未覆盖所有语言、缩放或系统后端|

保留两次重要失败记录。`ipc1.log` 复现断开后立即重新打开失败，在 Drop 内重新进入监听后，`ipc2.log` 和最终版均通过。`project-smoke-build.log` 记录沙箱拒绝执行已有缓存中的 Slint 编译器。在获准使用当前缓存后构建成功，见 `project-smoke-retry.log`。没有安装或切换全局工具链。

### 独立重跑

请用验证副本保存新日志，以下命令假定在仓库根，已按前期研究准备好 Slint SDK、字体、头文件和 MiniRTC 固定版本。测试脚本中的 vcvars64.bat 使用本机路径。只测 IPC 时，使用 x64 开发者命令环境，`build/phase1` 只需含现有 nlohmann 头文件。

```powershell
New-Item -ItemType Directory -Force build/phase2 | Out-Null
Push-Location build/phase2
.\ipc.cmd
Pop-Location
```

`ipc.cmd` 编译 [provider.cpp](../examples/directory-provider/provider.cpp) 和 [directory_test.cpp](../examples/directory-provider/tests/directory_test.cpp)。单独编译 Provider 可在仓库根的开发者终端运行 `cl /nologo /utf-8 /std:c++20 /EHsc /MD /Ibuild/phase1 examples/directory-provider/provider.cpp /Fo:build/phase2/provider.obj /Fe:build/phase2/provider.exe`。程序参数为 `provider.exe <离线宿主PID> [--once]`，默认每 1.5 秒推进一步，依次为 A 初始、状态变化、添加、移除、切至同 ID 的 B，随后回到新代次的 A。指定 --once 后一轮结束。测试宿主会自动传入自己的 PID，正常使用不必手工启动。不要将样例指向联网客户端，固定 ID 可能属于他人。

离线审核包提供下列 cmd 文件及生成后的探针源码。Slint 生成的 UI 编译输出、第三方包和编译器本身不打包。先运行 ipc.cmd，再执行以下步骤。项目构建沿用已有 Windows x64 release 配置，CUDA 关闭。

```powershell
python examples/directory-provider/tests/probe.py
Push-Location build/phase2
.\generate.cmd
.\smoke.cmd
.\probe.cmd
Pop-Location
xmake b -P . -vy -j 4 slint_ui_smoke_test
$env:SLINT_BACKEND='winit-software'
$env:SLINT_SCALE_FACTOR='1'
.\build\windows\x64\release\slint_ui_smoke_test.exe
xmake b -P . -vy --files=apps/desktop/src/gui/application/gui_application.cpp gui
xmake b -P . -vy --files=apps/desktop/src/gui/features/devices/directory_local.cpp gui
```

### 主线改动量与冲突位置

按 Git numstat 相对 master 统计，包含第一阶段保留的代码，不含文档、证据和两处兼容补丁。正式业务既有文件只涉及前两项，共 **+79 / −36**。新增宿主 359 行，连同既有业务文件合计 +438 / −36。源码及测试总计 **11 文件 +1,159 / −36**。

|文件|增 / 删|必须接入的位置与可缩减空间|
|---|---:|---|
|`gui/application/gui_application.cpp`|4 / 0|头文件及 BindMainCallbacks 的 connect_requested 附近注入公共服判断。低冲突。删去这个接点将无法取得真实主窗及当前服务器。可在上游增加标准注册点后复用|
|`gui/ui/main_window.slint`|75 / 36|高冲突。RecentConnection 31、模型和清理 926–972、历史与目录入口 2113–2209、卡片和菜单 2225–2498、悬浮提示 2722、断开确认 3425。升级优先比对原卡片三个动作、上下文菜单、状态提示和确认框。独立抽出标题行只减少本文件行数，无法省去来源与动作隔离。未复制卡片或重构工作台|
|`tests/slint_ui_smoke_test.cpp`|215 / 0|中等冲突。VerifyDirectory 和 main 测试入口，复用现有窗口、字体、截图。可以移出函数体到测试头，仍需入口，布局变更仍需更新坐标|
|`features/devices/directory.h`、`directory_view.h`|32 + 124 / 0|类型、ID 边界和模型投影。主要跟随 Slint 生成 API 和字段变化|
|`directory_local.cpp`、`directory_pipe.h`、`directory_protocol.h`|23 + 116 + 64 / 0|启用条件、Windows 传输和协议解析。依赖 devices/*.cpp 通配、现有 JSON 与 Windows 句柄助手。无新增构建依赖|
|`examples/directory-provider/provider.cpp`|71 / 0|独立样例。仅按线协议耦合，可直接移入其他项目|
|`examples/directory-provider/tests/directory_test.cpp`、`tests/probe.py`|179 + 256 / 0|验证宿主、协议、异常和入口。探针靠源码片段边界，升级后需要审查提取范围。它们与宿主同版本复核，外置 Provider 无需携带|

相对第一阶段分支 HEAD，只看目录源码增量为 **12 文件 +933 / −114**，其中 gui_application.cpp +4 / −5，main_window.slint +10 / −11，移除 mock_directory.h 78 行，原冒烟 +54 / −20。主线接入可分两步评审。先交 `directory.h` 与 `directory_view.h`、Slint 变更及内存来源测试，供上游评估通用接口，约 +446 / −36，缺少实际数据源时入口默认隐藏。再单独评审 Windows 通道及四行主窗接线。若要求首个 PR 可实际接入，建议将宿主和传输一起评审，仍排除 Provider 模拟业务。不能把两处既有文件的行数当作整个 PR 大小。没有提交或发起 PR。

### 归档及遗留风险

- `build/phase2/source.patch` 为 master 到最终源码，`phase2.patch` 仅为已剥离兼容补丁的第一阶段到当前源码，`full.patch` 为 master 到全部源码及两份研究文档。任选对应基线，禁止叠加。每份附 numstat。用独立临时树正向应用、统一换行后比对并反向还原。审核包 `build/phase2/review.zip` 含日志、源码、复核脚本及校验清单。
- 另存 `build/phase2/msvc2019.zip`，SHA-256 为 `eeb210386892736ca011efcfdc33ca66fdb7183646b0216b0282344d38c3e470`。内有两份独立补丁、修改前后原始文件、restore.json、失败和带补丁链接日志、专项测试、历史隔离启动证据与清单。两个文件均在副本中完成正向、反向、再正向逐字节核验。需要恢复时在独立干净副本中分别从主仓库、子模块根对相应补丁做 git apply --check 后应用。历史归档保持原样。
- 当前功能分支 HEAD 已包含 8aedd25d，故相对 HEAD 的 screen_capturer_win.cpp 显示 +4 / −6 的未暂存反向变更。文件内容与 master 一致，撤销该反向变更会重新引入补丁。MiniRTC 工作树干净，gitlink 不变。初始未跟踪的 debug.log 后续不再存在，原因未确认，本轮未对其执行删除或覆盖，初始 SHA-256 为 `70cfbe6be9ad00626560960f2b46db81d53a4d7816c2bac78f12c66610eda9db`，无可确认的内容副本。
- **未验收**。本轮未构建完整客户端，前期原样编译受 MSVC 2019 的 C2280 阻塞，带两处补丁的版本曾完成链接，隔离启动因私有路径权限和设备身份初始化失败退出。没有确认本轮完整链接、普通进程运行、真实远控、认证与系统凭据、历史落盘、真实会话复用、在途切号或真实在线状态。禁止用固定模拟 ID 补测。
- 审核后建议优先确定真实来源的安装信任、跨重启版本水位、公共服和自建服作用域、状态时效与撤销语义。再评估后台 I/O、跨语言标签、本地化、分页、跨用户及权限差异测试。完整主窗和真实远控单列验收，需授权目标。未实现 OAuth、数据库、绑定、云服务或部署，本轮到此停止。
