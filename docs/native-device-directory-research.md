# CrossDesk 原生账号设备目录扩展技术研究

> **第一阶段 B · 离线验证 · 待独立审核**　Chat 已通过第一阶段有限可行性验证。用户确认暂无授权设备，B 仅执行离线部分。真实远控仍缺证，未批准正式开发。最新结果见[第 16 节](#phase1b)。以下第 1–15 节保留历次研究的当时结论和估算。

**2026-12-25 · 桌面端 · 待独立审核。仅研究设计，未放行验证、开发或上线。**

## 1. 决策摘要

**建议只批准下一阶段的有限可行性验证，暂不进入正式开发。** 最有价值的上游接口是“给 DeskHub 的导入器增加一个可选、只读、有来源标识的设备目录”。用户仍在官方窗口选择设备、指定本地组、导入，之后用原有卡片连接。宿主无须理解租户、OAuth、绑定数据库或厂商 SDK。

|用户要做的事|A 最小通讯录|B 完整原生入口，含 A 的展示能力|
|---|---|---|
|看统一账号下多台设备|已配对的后台 Provider 发布当前账号快照，在 DeskHub 添加菜单单独打开|同一选择器，经认证的本地通道更新目录和账号状态|
|登录、切换、绑定、解绑|宿主没有这些入口，需已有账号会话或预配置|在 DeskHub 发起、确认、看结果。建议系统浏览器完成身份认证，回到原窗口，不另建管理应用|
|分组和在线状态|目录组只作标签，选择一个本地目标组。在线状态来自当前 CrossDesk 信令|同左，账号组变化只更新来源视图|
|持久化和退出|仅明确导入的 ID 和本地分组留在本地，退出隐藏来源|解绑撤销账号关系，不自动删本地成员、密码、可信项或断开会话|
|能否证明某 ID 属于某账号|不能，只是目录记录|可做“本机登记并确认”。权威归属需要可信签发方，公共服支持尚未证实|

**关键取舍。** 这里的统一管理是同一账号在多端共享目录和绑定状态。账号设备不会静默出现在所有本地墙面，也不自动从墙上消失。若验收要求“所有账号设备无需导入就作为可操作的实时墙面卡片”“换账号后绝不能看到前账号主动导入的 ID”或“登录框内直接输入账号密码”，本方案不能按原估算验收。前两项需要重新设计工作区所有权与隔离，最后一项需要单独审核身份提供方流程。若账号功能从第一版就必需，直接验证 B，跳过文件传输适配，保留共用的目录投影。

## 2. 可复现基线与边界

|对象|核查结果|
|---|---|
|本机|Windows，`D:\Workspace\crossdesk`，分支 `master`，初始工作区干净，无 `.codegraph/`，非浅克隆|
|跟踪源|`origin = git@github.com:DavidingPlus/crossdesk.git`。按追加指令执行 `git pull --ff-only` 返回 Already up to date。此时本地、origin/master、origin/upstream-dev 均为 `8b8eeddaa24ea8397c68c4aa5c8cf6f95c825fa0`|
|[官方客户端](https://github.com/kunkundi/crossdesk/tree/b0d09c5760d74a18d8f7b6ac32c8e3def2c97f0c)|README.md:115、381 指向官方仓库及独立服务端。核对远端 HEAD 与 dev 后执行 `git pull --ff-only https://github.com/kunkundi/crossdesk.git dev`，快进 3 个提交，11 文件 +269/−31。未改跟踪关系、未推送、未创建提交|
|分析锚点|`b0d09c5760d74a18d8f7b6ac32c8e3def2c97f0c`，2026-12-25 07:30:42 +0800，master 领先 origin/master 3 个提交。以下行号全部按快进后版本|
|版本|`apps/desktop/xmake/options.lua:7–8` 与 `python -B scripts/version.py show`，desktop 1.7.13，CLI/MCP 1.7.13-4。版本号在快进前后相同，不能充当源码指纹|
|[MiniRTC 源码 M](https://github.com/kunkundi/minirtc/tree/8f9e9651f634db18090217db4cd6aa0cd88ff17d)|.gitmodules:1–3 和 git submodule status 固定 `8f9e9651f634db18090217db4cd6aa0cd88ff17d`。本地未初始化，按 gitlink 在线读取对应源码归档，没有更新子模块|
|[官方服务端 S](https://github.com/kunkundi/crossdesk-server/tree/eb23af9d8d4a358a4befd5005108dc42de3e18a6)|核查时 HEAD `eb23af9d8d4a358a4befd5005108dc42de3e18a6`，按 SHA 在线读取源码归档。独立仓库，未证明与生产部署同版或与本客户端成套发布|

复核时用 `git show <SHA>:<仓库相对路径>` 按 1 起算定位。下文 **D/** 表示 `apps/desktop/src/`，**G/** 表示 `apps/desktop/src/gui/`，**F** 表示 [G/application/gui_application.cpp](https://github.com/kunkundi/crossdesk/blob/b0d09c5760d74a18d8f7b6ac32c8e3def2c97f0c/apps/desktop/src/gui/application/gui_application.cpp)，**W** 表示 `G/features/gallery/gallery_workspace.h`，**V** 表示 `G/ui/gallery_view.slint`。S/ 与 M/ 从各自仓库根起算。既有行为依据下面的函数体和调用点。第 4 节以后的接口、限值、工时及文件均为设计建议，未实测。

## 3. 从界面到服务端的源码证据

### 3.1 宿主、模型和导入边界

|定位|实际调用和约束|
|---|---|
|G/application/gui_application.h:39，F:1778、1813–1814、1888–1891、2052–2059、2119、2245–2246、2352、2600、2685–2687|GuiApplication 是 final，私有继承 GuiRuntime。Run 启动激活接收、初始化可信设备，进入 Slint 事件循环，返回后 Cleanup。InitializeUi 加载工作区并为主窗口、墙窗口绑定回调。SlintUi 分持 GalleryRecentDevice、GalleryTile、GalleryActionDevice 的 VectorModel。适合在此持有可选目录状态，无需让 RuntimeState 依赖账号|
|F:4346–4361、4397、4524、4595–4599、4694–4703、4773、13019|UpdateTickInterval → 重复 Timer → Tick，分阶段处理信任、CLI、自动化、激活、历史、在线状态和 SyncGallery。Tick 有提前返回路径。扩展只在 UI 线程消费已完成结果，退出前先使回调失效，禁止在此读大文件、联网或等待进程|
|F:2931、2950–2995、11377–11412，G/ui/main_window.slint:622–632、2510–2519，V:72–79、209–222、228、343–358、1015–1061|BindMainCallbacks → ShowGalleryWindow。GalleryView 添加菜单前两项进入添加，兜底分支发 recent-open，设置 importing。MainWindow 透传模型和 import-recent；关闭触发 recent-close，勾选按 device.id 回传。增加菜单项必须显式区分索引，避免落入原兜底|
|F:11844–11925|GalleryAction 在 recent-open 遍历 recent_connections_，跳过入站记录，LAN 转 LanRecordId，ValidMemberId、seen 去重，用 RecentConnectionDisplayName 及缓存生成行，set_vector。recent-select/all 更新行。账号目录应独占一次选择器会话，避免同 ID 的来源冲突及“全选”误导入|
|F:11606–11660，W:67–105、152–167、271 起、423–438，G/features/gallery/gallery_storage.cpp:11–35|ImportGalleryRecent 复制 Workspace，从选中且未加入的行收集 ID，非空 endpoint 走 RegisterLanEndpoint。ResolveAssignmentGroup → AddMany → Save → WriteAtomically 成功才替换内存。**随后已存在且非恢复的会话可能变为 wall_managed 并静音**。目录仅允许九位 ASCII 数字，保留前导零，endpoint 永远为空。确认前提示持久化和会话影响|
|F:11526、11572–11595、11702–11745、11749–11809、11813–11840，W:28–44、84–105、167–197、292–352、366–438|AddGalleryDevice 会排入操作并携带密码，不能拿它同步名单。SaveDeviceGroups / RenameGroup / DeleteGroup 改本地工作区。members 可多组，wall_ids_ 决定上墙，device_order_ 独立，Ids 按组去重排序。Save v2 将成员、顺序、墙 ID、LAN、流设置一起写出。直接合并远端 members 会泄漏到其他保存路径|
|F:12374–12409、12743–12769、12839–12843，V:1032–1040|SyncGallery 按节奏更新，选择器稳定行序并用 set_row_data 改状态，墙面数量变化时 set_vector。选择器 online 只有布尔值，墙面另有 presence_known。来源行必须增加“未知”语义，保留原历史行和 LAN 文案|

### 3.2 历史、服务器范围与在线状态

- **两种键有差异。** D/config_center/config_center.cpp:923–932 的 SignalServer::Key 对公共服返回空串，自建返回 HistoryServerEndpoint。G/features/settings/settings_manager.cpp:254–294、458–459、609–616 的 SettingsManager::ServerIdentity / ActiveIdentity 按当前键取身份。D/config_center/signal_server_settings.h:16–24 的 GetSignalServerSettings 返回模式、有效地址、端口。libs/controller/include/history_server_endpoint.h:23–41 解析嵌入端口、规范主机大小写、末尾点和 IPv6，保留区分大小写的 target。解析失败有 invalid/ 前缀，扩展必须拒绝。
- **历史按有效端点落盘。** G/features/settings/settings_manager.cpp:766–780、885–897 的 ConfiguredHistoryDirectory / SelectHistoryServer 使用 recent_servers 下的端点摘要并选择 Thumbnail。F:10174–10224 的 LoadHistoryWorkspace 加载该目录 deskhub.json，另取共享流设置。ApplySettingsFromConfig 在 changed_history 时关闭会话、重载历史、清缓存/探测/队列/模型并重置窗口。因此公共与自建指向相同端点时，不能只靠 changed_history 判断来源切换。也不能宣称已有按账号隔离。
- **历史有敏感字段。** D/thumbnail/thumbnail.h:42–55、89–98 定义 Thumbnail::RecentConnection 及取密接口，含图路径、主机名、密码、方向和 LAN 信息。G/runtime/gui_runtime.cpp:741–754、777–822 的 GuiRuntime::ReloadRecentConnections / HandleRecentConnections 通过 LoadThumbnail 读历史，仅非入站非 LAN 进入 recent_connection_ids_ 并置刷新标志。G/features/settings/settings_manager.cpp:990–1014 的 RecentConnectionDisplayName 优先本地别名再用主机名。不得伪造成功连接、写缩略图或自动覆盖本地别名。
- **订阅统一出口。** F:12378–12385 的 SyncGallery 从所有组收集 ValidId，变化时写 gallery_presence_ids_ 并置位。G/runtime/runtime_state.h:69–71 存放列表和缓存。G/runtime/connection_runtime.cpp:33–35、186–209、596–619 中 HandleConnectionStatusChange 检查注册和连接，最短重试 1 秒、常规刷新 30 秒，失败重置请求标志。RequestSingleDevicePresence 走一次性探测。G/runtime/device_presence_request.h:17–43 的 BuildDevicePresenceRequest 合并历史、附加 ID、探测 ID，去旧后缀、排 LAN、线性查重。一次性请求也保留原订阅以兼容旧服务器。不要用单目标探测循环刷新通讯录。
- **服务端语义。** [S/src/signal_server.cpp:1922、2022–2056](https://github.com/kunkundi/crossdesk-server/blob/eb23af9d8d4a358a4befd5005108dc42de3e18a6/src/signal_server.cpp#L2022-L2056) 的 SignalServer::ProcessMessage 从连接取得 user_id 并核对请求。subscribe=true 替换，省略合并，false 只查询。[S/src/presence_manager.cpp:96–161](https://github.com/kunkundi/crossdesk-server/blob/eb23af9d8d4a358a4befd5005108dc42de3e18a6/src/presence_manager.cpp#L96-L161) 的 UpdateUserDevices 操作 associations_，BatchQuery 调 DeviceDBManager::BatchQueryOnline（S/src/device_db_manager/device_db_manager.cpp:1956 起），NotifyUserDevices 按关联生成 presence_update。这些关联用于状态分发，不能作为账号资产清单。
- **回包与过期。** G/runtime/peer_event_handler.cpp:119–123、202–217、303–346、403 起，PeerEventHandler::OnSignalMessage 检查注册代次、服务键和消息类型，presence / presence_update 写缓存并可能满足同 ID 的待决探测。G/runtime/device_presence_cache.h:17–57 的 DevicePresenceCache 在信令状态变化时清缓存，GetOnline 在断开、未命中或满 60 秒时返回空，IsOnline 则折为 false。扩展不接受 Provider 提供的 online，也不据此授予连接权限。

### 3.3 三层身份与授权

1. **本机向信令注册。** F:2119 → G/runtime/device_trust_runtime.cpp:14–22 的 InitializeTrustedDevices。G/runtime/gui_runtime.cpp:514–567 的 CreateConnectionPeer 绑定 server.Key 和递增 registration_generation_，按自建/公共取身份。G/runtime/peer_event_handler.cpp:125–140 的 OnSignalExchange → G/runtime/device_login.cpp:9–69 的 DeviceLogin::Exchange。准备登录时去除密码部分，提交 device_key，校验挑战阶段、ID 和版本，按需使用已有密码并调用 G/runtime/trusted_devices.cpp:161–165 的 SignLogin，成功后核对分配 ID。无本机身份时失败。服务端 S/src/signal_server.cpp:1950–1958 → S/src/signal_negotiation.cpp:302–318 的 login_user → [S/src/device_login.cpp:36–146](https://github.com/kunkundi/crossdesk-server/blob/eb23af9d8d4a358a4befd5005108dc42de3e18a6/src/device_login.cpp#L36-L146) 的 SignalNegotiation::LoginWithKey / VerifyDeviceSignature，挑战限时，校验签名、注册或匹配已绑定公钥，旧凭据首次绑定有单独处理。此处绑定的是信令设备密钥，不能挪作账号绑定证明。
2. **控制端请求连接。** F:12068–12102 的 GalleryAction 去重复操作、入 BatchOperation；SyncGallery（F:12575–12599、12619–12639）复用已有 peer 或以 background 模式调用 GuiRuntime::ConnectTo，没有显式密码才尝试 load_saved_password。G/runtime/connection_runtime.cpp:1065 起、1161–1183、1292–1306 → D/thumbnail/thumbnail.cpp:756–781 的 Thumbnail::LoadConnectionPassword 区分前台和后台访问。后台不覆盖交互探测。临时码按 invite 类型处理且不记忆，调用 MiniRtcStartTrackedJoin，原 UI 保留密码等待、节流及失败处理。
3. **信令 Join 与被控端准入。** [M/src/rtc/minirtc_inner.cpp:277–282](https://github.com/kunkundi/minirtc/blob/8f9e9651f634db18090217db4cd6aa0cd88ff17d/src/rtc/minirtc_inner.cpp#L277-L282) 转 peer_connection→Join；[M/src/signaling/session_signaling.cpp:67–78、199–213](https://github.com/kunkundi/minirtc/blob/8f9e9651f634db18090217db4cd6aa0cd88ff17d/src/signaling/session_signaling.cpp#L199-L213) 的 SessionSignaling::Join / SendJoinLocked 生成 join_transmission。S/src/signal_server.cpp:1978–1981 分派给 [S/src/signal_negotiation.cpp:730–808](https://github.com/kunkundi/crossdesk-server/blob/eb23af9d8d4a358a4befd5005108dc42de3e18a6/src/signal_negotiation.cpp#L730-L808) 的 join_transmission，合法目标空密码触发 PASSWORD_REQUIRED，区分邀请和常规凭据，AuthenticateDevice（218–265）包含限流与密码核验。被控端另有 G/runtime/device_trust_runtime.cpp:24–44、105、162–205、212–257 的 BeginControllerTrust / HandleDeviceTrustMessage / TickControllerTrust；G/runtime/trusted_devices.cpp:249–266、282 起的 Verify 校验 nonce 和签名，可信策略开启时未列入信任、无效或超时拒绝。G/runtime/peer_data_callbacks.cpp:106–134 的 OnReceiveDataBuffer 在本机处理前检查 TrustedControllerAllowed，转发另传 trusted 标志。不能把所有部署描述成强制可信名单。

**推论。** 账号可见、信令在线、Join 成功、控制权限是四种独立状态。宿主只接受目录数据和有限账号操作结果。禁止扩展调用 AddTrustedDevice、写入密码、签署任意挑战或代发连接、文件、电源、输入命令。无须修改上述三层。

### 3.4 已有 IPC 能复用到哪一步

|入口与源码|观察和结论|
|---|---|
|F:2059、4599，D/platform/windows/gui/instance_activation.cpp:60–125、128–149，D/platform/common/posix_instance_activation.cpp:22–49、94、136–205|InstanceActivationReceiver::Start / TakeRequest。Windows 消息窗口允许激活消息，RequestInstanceActivation 用无载荷 PostMessageW。POSIX 私有目录、AF_UNIX 数据报、固定 CrossDesk.Activate.v1 和可选激活 token。仅复用在 Tick 消费的方式，激活 token 不提供插件认证|
|G/cli/device_cli.cpp:19–44、57–85，G/cli/device_commands.cpp:144–181、213–226、255 起，F:4524|device_cli::Parse / Command::Decode 限定 status、设置密码、服务器、TURN。TickDeviceCli → Listener::Poll → StartDeviceCommand，另有 RunDeviceCommand。它是管理命令面，缺少目录订阅与账号边界。禁止借设置命令切服或写密码|
|D/platform/windows/gui/application/device_cli.cpp:31–53、58–80、123–166|Forward 侧 TrustedOwner 检查服务进程路径及 SID。Listener 用户/机器 DACL 不同，适用时高完整性限制，拒绝远程、单实例管道并处理超时。不能把客户端验证服务端等同双向认证|
|D/platform/linux/device_cli.cpp:29–57、90–104、124–162|UID 抽象地址、SOCK_SEQPACKET；TrustedPeer 通过 SO_PEERCRED、UID、/proc 可执行文件设备号和 inode 校验，Forward 与 Poll 均调用。独立 Provider 无法按正常身份通过，不能放宽原检查|
|D/platform/windows/service/local_host_channel.cpp:61–94、135–168、193–223、289–308|LocalHostChannel::Authenticate 检查 PID、会话、同安装映像以及 SYSTEM/控制台用户；Send、Queue、Receive、Reconnect 有可参考的生命周期。该管道跨服务权限边界，不给用户级扩展复用|
|G/runtime/peer_data_callbacks.cpp:129–134、193，G/runtime/automation_runtime.cpp:6–30、49–52、112–121，F:4595|远端数据回调 → GuiRuntime::HandleAutomation 校验 DataAllowed、能力和请求，部分任务排队，ProcessAutomationRequests 取出执行。它服务远端会话，绝不能让远端读取账号目录或触发绑定。只借鉴有界队列|
|D/platform/windows/screen_capturer/wgc_plugin_entry.cpp:21–30|CrossDeskCreateWgcCapturerWithFrameRate 导出的是采集器工厂。在审查范围内未发现可注册 DeskHub 来源的稳定插件 ABI。此工厂不能提供目录生命周期、崩溃隔离或账号权限控制|

### 3.5 构建、持久化与本地化

- 根 xmake.lua:38–47 引入桌面规则。apps/desktop/xmake/targets.lua:291–317 的 crossdesk_ui 从 G/ui/crossdesk_ui.slint 生成，入口第 15 行导出 Gallery 类型，另有 slint_ui_smoke_test。apps/desktop/xmake/rules/slint.lua:108–135 跟踪生成依赖。targets.lua:764–799 的 gui 是 C++20 object，已有 OpenSSL、nlohmann_json、Asio 及 features/gallery/*.cpp 通配。新实现放同层即可，平台文件若同层须整文件编译条件保护，测试单列目标。
- G/ui/ui_localization.h:43–57 的 ApplyMainWindowStrings → G/ui/device_strings.slint:1–5 的 GalleryStrings；localization/generate.py:100–112、160–189 从 catalog.json 的 desktop 平台词条与 slint 序列生成 G/assets/localization/localization_data.h。只追加索引，重放补丁后重新生成并查索引，保持其他平台输出不变。
- D/common/private_file.cpp:85–129、144–199、246–283 的 private_file::Write / Read / EnsureDirectory 有私有文件处理和 64 KiB 读取限制。Windows 校验句柄及所有者并可能修复旧所有者。POSIX 路径检查和流打开分离。面向外部输入不可把它当成完整的只读安全加载器。优先复用写入约定，另在来源模块对同一打开句柄限长、验权，禁止修复外来文件权限。G/runtime/device_identity_store.cpp:74–97 的 Read / Update 是设备身份专用存储，不放账号令牌。

## 4. 架构选择

|方向|最小通讯录|原生登录、绑定、解绑|故障与维护|
|---|---|---|---|
|A 独立 Provider → 私有快照|推荐验证。只需单向全量、短租约、按需读取，适合低频小名单|不能可靠表达交互取消、确认、幂等和即时撤销。添加指令文件会再造 IPC|进程隔离，文件有过期与重放窗口，需可信签发和隐私保护|
|B 独立 Provider ↔ 独立本地 IPC|能承载同一份目录契约。若第一版要实时切号可直接选 B|推荐产品方向。平台适配隔离，原生按钮映射有限请求，业务在进程外|能主动失效、身份握手，需处理断连、背压和跨平台打包。复用 Tick、模型、订阅，保持原有 IPC 边界|
|C 进程内插件|可省传输，名单体量不足以证明需要|须有 ABI、线程归属、内存释放、签名、卸载和版本协商。即使 C ABI 也不能隔离崩溃|可接触进程内凭据，插件故障可能拖垮宿主，不符合约束。淘汰|
|外部改 deskhub.json 或历史文件|表面零宿主行数，运行中内存与文件可能互相覆盖|无原生操作入口|绕过校验、分组和保存时序，淘汰|

**推荐结构。** A、B 是可替换的传输方式。B 已启用时不得在断线后自动读 A 旧文件。交付完整产品时可只保留 B。宿主接口只认识数据源、能力、展示状态和固定动作，不提供任意菜单脚本、可执行命令、动态代码或通用 RPC。

```mermaid
flowchart LR
  subgraph U[官方桌面进程]
    T[可选来源适配器] --> Q[有界最新结果]
    Q --> G[GuiApplication Tick]
    G --> V[DeskHub 原有导入选择器]
    V -->|用户确认导入| W[本地 Workspace 与分组]
    W -->|用户连接| R[GuiRuntime 原认证与会话]
    G -->|临时 ID 并集| P[原 Presence 订阅和缓存]
    P --> V
    V -->|仅 B 固定动作| T
  end
  subgraph E[用户会话内独立进程]
    D[Provider 账号与同步]
    D --> K[系统凭据库]
  end
  D -->|A 签名快照| T
  D <-->|B 双向认证 IPC| T
  D <-->|HTTPS| C[账号目录服务与身份提供方]
  P <--> S[当前信令服务]
  R <--> S
  R <-->|被控端准入| H[远端设备]
```

### 4.1 目录导入与连接时序

```mermaid
sequenceDiagram
  actor User as 用户
  participant UI as DeskHub
  participant Host as 来源适配器与 Tick
  participant Ext as Provider
  participant RTC as 原 Runtime
  participant SS as 信令服务
  Ext-->>Host: A 发布快照或 B 返回当前全量
  Host->>Host: 验来源、范围、版本、有效期、代次与字段
  User->>UI: 打开外部目录
  UI->>Host: directory-open
  Host-->>UI: GalleryRecentDevice 列表，未知状态
  Host->>RTC: 合并历史、墙面、当前来源 ID
  RTC->>SS: 原订阅消息
  SS-->>RTC: presence 或 presence_update
  RTC-->>UI: 缓存经 SyncGallery 按行更新
  User->>UI: 选设备和本地组，确认留存
  UI->>Host: import-recent
  Host->>Host: 再核快照与选择，调用原导入保存
  alt 成功
    Host-->>UI: 更新工作区，关闭来源并重算订阅
    User->>UI: 单独发起连接
    UI->>RTC: GalleryAction 到 ConnectTo
    RTC->>SS: Join，按原策略取密或提示
    SS-->>RTC: 认证结果，随后执行被控端准入
  else 范围已变或保存失败
    Host-->>UI: 丢弃失效选择或保留有效选择供重试
  end
```

### 4.2 B 的账号时序

```mermaid
sequenceDiagram
  actor U as 用户
  participant G as 官方 DeskHub
  participant P as 用户级 Provider
  participant A as 账号服务
  U->>G: 登录
  G->>P: 已认证通道发起 signIn
  P->>A: 系统浏览器授权与 PKCE
  A-->>P: 账号会话
  P-->>G: 脱敏账号状态、能力、目录版本
  U->>G: 核对当前服务器和本机 ID，确认登记
  G->>P: bindLocal，请求号、代次、范围、本机 ID
  P->>A: 提交登记及可用的独立证明
  A-->>P: 关系状态和新版本
  P-->>G: 更新来源，不启动连接
  U->>G: 确认解绑指定记录
  G->>P: unbind，记录键和期望版本
  P->>A: 按账号权限和版本条件撤销
  A-->>P: 已撤销或冲突
  P-->>G: 重新拉取权威目录
  U->>G: 退出
  G->>G: 立即隐藏来源，取消待决请求
  G->>P: signOut
  P->>A: 撤销会话并清理本地令牌
```

## 5. 接口、安全和降级设计

### 5.1 最小契约与视图状态

|边界|建议规则|
|---|---|
|宿主入口|单个可选来源，未配置时不建线程、不扫描、不启动外部程序、不显示菜单。安装时经用户同意登记受信来源和公钥，卸载可删除。仅交互用户上下文可用，服务、无人值守后台、CLI、IP-only 和无法确认用户隔离的提升进程默认关闭|
|全量信封|major、minor、sourceId、不可反查的 accountScope、sessionEpoch、revision、issuedAt、expiresAt、serverScope、devices。签名覆盖版本、范围及原始载荷，解析前限制外层字节数，认证后检查字段，拒绝重复键、类型不符和未知关键能力。禁止令牌、密码、私钥、截图、任意 URI 和远控指令|
|设备记录|稳定的目录 recordId、九位字符串 deviceId、短 displayName、可选 groupLabel、登记状态。建议先限 64 KiB、200 行、名称和组名各 96 UTF-8 字节、有限嵌套，任一越界整批拒绝且提示。去控制字符和双向覆盖符，显示完整 ID 与来源，纯文本。相同服务器同 ID 同内容折叠，冲突拒绝，排除本机、LAN、入站控制器和错误服务器|
|命名空间|按 OS 用户、来源、租户/账号、服务模式、HistoryServerEndpoint、deviceId 隔离。模式明确 public 或 selfHosted，额外校验传输安全策略和配置的服务标识，避免同址重建混淆。宿主从当前配置产生范围并核对，禁止 Provider 指定新连接地址或引导改服。公共服空 Key、端点摘要均不能单独代表账号|
|变更规则|同代次 revision 严格递增，相等且摘要一致可幂等。切号、切服、退出、禁用时提升宿主本地代次，清选择、行、提示和临时 ID，取消旧请求。所有结果携带发起时上下文，主线程提交时重验。旧 epoch 不能自行声明重置。快照版本变化时关闭来源选择并提示重开，避免旧选择落到新对象。状态更新只改行|
|展示与导入|不混排历史。来源组只在选择器展示，不自动创建同名组。不把远端名称拼入本地历史。已在墙上时沿用 Contains 禁选。导入前再查有效期、范围、recordId 与 ID 对应，不能只信 Slint 行。保存失败不切换内存。用户确认前明示本地留存、活动会话转墙和静音。导入成功后仍走原连接按钮|
|在线状态|只在来源选择器打开且用户已同意向当前信令披露这些 ID 时，把有限列表并入 SyncGallery 的局部 presence_ids，先保留墙 ID，去重后交原通路。关闭、隐藏、过期或退出都重算并请求刷新，保留历史与墙的交集，不全清共享缓存。未刷新前只显示未知或有效宿主缓存。过迟回包不重建来源。旧服务若不能替换订阅，关闭来源预订阅，仅导入后用原刷新|

### 5.2 A 的可信快照

- **信任根。** 先约定固定的用户私有目录和固定文件名。来源公钥由受信安装清单或独立确认的配对记录固定，不能从快照中自证。优先由账号服务签发短期、绑定安装实例和账号范围的只读信封，Provider 仅负责原样落盘。用现有 OpenSSL 的标准签名验证能力和独立密钥用途，不碰 TrustedDevices。若没有可信配置渠道或签发能力，关闭 A，不能静默接受任意 JSON。
- **读取与同步。** Provider 同目录写私有临时文件、刷盘并原子替换，退出先撤下当前发布物。宿主后台定时检查或打开时刷新，建议 2 秒一次，单任务、最新结果覆盖，UI 不做 I/O。拒绝网络路径、符号链接、重解析点、错误所有者、宽松权限及非常规文件，固定父目录并按打开句柄复核大小和权限。Windows 限用户 DACL，POSIX 目录 0700、文件 0600。解析失败关闭来源，日志仅错误码和计数。
- **撤销上限。** 例如 30 秒续租、最长 90 秒有效期，本地另设单调时钟截止，异常回拨拒绝。按安装及账号保存最近接受的代次与版本下界，重启后无法可信恢复则重新配对或要求在线刷新。删除、签名错误、过期即隐藏。正常退出可在下一轮检测消失，崩溃后仍有租约窗口。同一用户具备任意进程控制权时，签名不保障本机机密性，无法完全防本地状态回滚。需要即时退出或严格共享电脑隔离时选 B，禁用落盘名单。

### 5.3 B 的通道与操作

- **端点隔离。** Provider 作为用户级服务端，宿主只连预登记端点。Windows 管道按用户和登录会话命名，显式 DACL、禁止远程和抢占，双方核对 SID、会话、完整性、进程映像与可信安装身份。Linux 私有运行目录 Unix socket，验 SO_PEERCRED；macOS 单独验证对端 UID 与签名身份，不能照抄 Linux。权限依据见 [Microsoft 命名管道安全说明](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights) 和 [Linux unix(7)](https://man7.org/linux/man-pages/man7/unix.7.html)。平台无可靠身份校验则不启用。
- **双向身份。** 受信安装或显式配对固定彼此独立的应用身份，使用成熟库的双向认证安全通道，校验对端、会话新鲜度和密钥轮换。不要把 UID、PID、路径、端点名或旁置可改配置当作唯一证明。避免让伪宿主驱动账号变更。升级保留身份，撤销后拒绝旧密钥。私钥及刷新令牌分别放用户级系统安全存储，禁止明文回退和写到 CrossDesk 配置、历史、命令行、日志。没有系统安全存储时禁持久化，无法可靠配对则禁写操作。
- **协议。** Hello 协商支持的主次版本、能力集和上限，主版本无交集关闭扩展，次版本取交集，忽略未知可选字段，未知动作一律拒绝。目录全量复用 A 语义，B 由通道认证，无需文件。仅开放读取状态/目录、登录、退出、登记本机、解绑选定记录。每个写请求绑定 requestId、sessionEpoch、期望 revision 和目标，服务端对账号、租户和对象逐次授权，幂等处理；版本冲突重拉并重新确认。登录和解绑不可由消息推送直接触发。
- **登录与证明。** 原生入口显示来源名、脱敏账号、服务器、ID、确认与错误。Provider 按 [RFC 8252](https://www.rfc-editor.org/rfc/rfc8252) 使用系统浏览器、授权码及 PKCE，核验 state 和回调，宿主不接收密码或任意跳转地址。绑定只从已完成注册的当前本机取纯 ID，用户在本机确认，禁止把包含凭据的 ActiveIdentity 原串传出。单凭本地声明最多标为“已登记”。若需要“已验证”，必须由可信信令运营方提供绑定当前注册、账号受众、一次性挑战及有效期的独立证明，账号服务验证并处理换机、回收及争议。未确认该接口存在，禁止复用登录签名或读取服务数据库。无证明就隐藏验证标记，若业务强制证明则停止绑定上线。
- **故障。** 消息限长、队列有界，目录只保留最新一份，写请求单独跟踪。建议握手 3 秒、普通请求 5 秒，交互登录可取消并单设期限。断线立即禁用入口并清来源，指数退避带抖动，重连先全量同步，超时写操作查结果，禁止盲重发。退出即使远端撤销失败也先阻断本机会话，提示远端撤销待确认。关闭程序先取消 I/O、使弱引用失效、停止工作线程，再销毁 SlintUi。原生工作区、手动连接、信令重连和活动会话不依赖 Provider。

## 6. 逐文件估算

下列各行按 **新增 / 删除 / 原位修改** 估算物理行，修改一行只计一次。总触及量为三者和，非 git diff 统计。已有资源含翻译与生成头，独立列示以免误读宿主复杂度。新模块符号均为建议名。**P/** 和 **SVC/** 分别指未来独立仓库 `crossdesk-directory-provider/` 和 `crossdesk-account-service/`，不放入官方树。假设复用已有 IdP、数据库、系统凭据库和成熟认证库，先估 Windows 桌面一条可交付路径。非 Windows 默认关闭扩展，不改原生功能。估算不含新建身份平台、部署、独立信令签发服务或多平台移植。未发现可直接使用的账号后端契约，外部估算不确定性最高。


### 6.1 A 最小通讯录

|分类|文件|类、函数或配置|目的与方式|增/删/改|影响及冲突|更少改法|
|---|---|---|---|---:|---|---|
|宿主|`F`|SlintUi、Tick、GalleryAction、ImportGalleryRecent、SyncGallery、ApplySettingsFromConfig、Cleanup|持有可选来源，接入结果、临时 ID、再校验和失效。只加窄调用|55/2/9|选择器与订阅，高|只在导入后查询在线可省临时 ID|
|宿主|`G/ui/main_window.slint`|MainWindow → GalleryView|透传来源可用性、来源标题和状态，沿用 action|8/0/1|两窗口绑定，中|借用现有文案会混淆来源|
|宿主|`V`|GalleryRecentDevice、GalleryView|加来源菜单分支、未知态、留存提示与确认，复用列表|32/1/7|菜单和对话框，中|混入最近列表更少但来源不清|
|资源|`localization/catalog.json`|platforms.desktop、slint、译文|追加目录、未知、留存和错误文案|144/0/2|词条冲突高|复用已有同义词条|
|资源|`G/assets/localization/localization_data.h`|kTranslationRows、kSlintLiterals|由 generate.py 生成，不手改|12/0/0|生成冲突高|不可漏交跟踪产物|
|模块|`G/features/gallery/directory_source.h`|DirectorySnapshot、DirectorySource|声明不可变目录、范围和消费接口|60/0/0|内部类型，低|不暴露虚接口|
|模块|`G/features/gallery/directory_source.cpp`|Validate、ProjectRows、MergePresence、CanImport|处理身份范围、去重、标签、重验、关闭失效及订阅并集|155/0/0|只生成候选行，低|仅导入后查在线|
|模块|`G/features/gallery/directory_snapshot.cpp`|SnapshotReader::Poll、Verify、Stop|固定来源、句柄校验、签名、租约版本下界、后台读取及取消|230/0/0|新文件输入面，低|已有安全分发 SDK 时替换读取层|
|外部|`P/src/main.cpp`|main、LoadEnrollment、Stop|用户态启动退出、受信安装配对、范围配置和事件循环|115/0/0|独立|复用已装同步代理|
|外部|`SVC/src/main.cpp`|main、RegisterRoutes|接入已有 HTTPS 服务框架、身份中间件及数据库|90/0/0|独立|托管路由可省|
|外部|`P/src/snapshot.cpp`|Publisher::Refresh、Withdraw|用预配置用户会话取服务签名包，私有原子替换并撤下|145/0/0|过期窗口，独立|已有同步客户端时并入|
|外部|`SVC/src/snapshot.cpp`|IssueSnapshot|校验已有身份，按范围发短租约签名目录|130/0/0|需管理签发密钥，独立|已有签发 API 可省|
|外部|`SVC/src/directory.cpp`|ListDevices、AuthorizeScope|复用租户权限，按账号和端点返回限定字段|105/0/0|敏感列表，独立|已有目录 API 可省|
|外部|`SVC/db/001_directory.sql`|directory_records、revision|范围唯一约束、状态、修订号。A 由已有资产系统供数|42/0/0|新表，独立|已有表可映射|
|测试|`apps/desktop/tests/directory_source_test.cpp`|main、ProjectionCases、SnapshotCases|范围、签名、回滚、去重、组、断连与共享订阅断言|210/0/0|独立，低|表驱动压缩|
|测试|`apps/desktop/tests/slint_ui_smoke_test.cpp`|ConfigureMainCapturePage|增加禁用、未知、已导入和长名称状态|38/0/2|既有测试，中|手测会失去回归样本|
|测试|`P/tests/snapshot_test.cpp`|PublishCases|撤下、半写、过期和权限|75/0/0|独立|合并发布契约用例|
|测试|`SVC/tests/directory_test.cpp`|ScopeCases|跨租户、错误端点、签名和租约|85/0/0|独立|复用后端测试夹具|
|构建|`apps/desktop/xmake/targets.lua`|directory_source_test|注册测试、依赖及平台条件，产品沿用通配|18/0/0|测试目标，中|合并到兼容测试目标|
|构建|`P/xmake.lua`|provider、snapshot_test|链接 HTTP、安全存储和测试依赖|30/0/0|独立|已有工程可复用|
|构建|`SVC/xmake.lua`|account_service、directory_test|注册服务和契约测试|28/0/0|独立|已有后端可复用|

### 6.2 B 完整原生入口在 A 上的增量

|分类|文件|类、函数或配置|目的与方式|增/删/改|影响及冲突|更少改法|
|---|---|---|---|---:|---|---|
|宿主|`F`|SlintUi、BindMainCallbacks、GalleryAction、Tick、Cleanup|接状态和固定动作，核对本机纯 ID、用户确认、超时及退出|48/0/5|窗口生命周期，高|仅做只读目录则省|
|宿主|`G/ui/main_window.slint`|MainWindow|绑定账号摘要、可用操作和忙状态|14/0/2|窗口状态，中|只用通知会缺确认|
|宿主|`V`|GalleryView|原生账号菜单、登录退出、本机登记、解绑确认与错误，用原控件|75/2/9|布局和焦点，中|只保留登录不满足完整要求|
|资源|`localization/catalog.json`|desktop、slint 词条|新增账号、确认、撤销失败及冲突文案|288/0/2|高|减少重复提示|
|资源|`G/assets/localization/localization_data.h`|kTranslationRows、kSlintLiterals|重新生成|24/0/0|高|无|
|模块|`G/features/gallery/directory_source.h`|DirectoryAction、AccountSummary|加封闭动作与最小摘要|35/0/4|内部接口，低|不传自由格式参数|
|模块|`G/features/gallery/directory_source.cpp`|ApplyState、Submit、Invalidate|能力门控、请求代次、断线清理、禁止回退旧快照|95/0/6|状态机，低|仅全量同步|
|模块|`G/features/gallery/directory_ipc.cpp`|DirectoryChannel::Start、Exchange、Cancel|Windows 用户级客户端，对端校验、安全通道、限帧队列、退避|320/0/0|本地输入面，低|既有合规 IPC 库可减|
|外部|`P/src/main.cpp`|main、SelectTransport|选择已配对通道并注册账号处理器|22/0/4|独立|仅发 B 可去文件分支|
|外部|`SVC/src/main.cpp`|RegisterRoutes|接入写操作和结果查询|16/0/1|独立|已有框架自动注册|
|外部|`P/src/channel.cpp`|Listen、Authenticate、Dispatch|私有管道、双向认证、版本协商和动作白名单|275/0/0|独立|与宿主共用已审库|
|外部|`P/src/account.cpp`|SignIn、SignOut、Refresh、BindLocal、Unbind|浏览器授权、系统令牌库、幂等 API 和撤销|310/0/0|独立|使用 IdP 原生 SDK|
|外部|`SVC/src/directory.cpp`|BindLocal、Unbind、GetResult|逐对象鉴权、冲突和幂等事务、审计，未验证登记不授信|205/0/8|独立|复用资产 API|
|外部|`SVC/db/002_bindings.sql`|bindings、operations|幂等唯一键、撤销、修订和审计字段|56/0/0|增量迁移，独立|已有关系表可减|
|测试|`apps/desktop/tests/directory_ipc_test.cpp`|HandshakeCases、DisconnectCases|冒名、越界、旧包、取消、关机与写超时|205/0/0|独立，低|复用协议夹具|
|测试|`apps/desktop/tests/slint_ui_smoke_test.cpp`|ConfigureMainCapturePage|登录中、解绑确认、错误和禁用|46/0/2|已有测试，中|沿用 A 页面|
|测试|`P/tests/account_test.cpp`|AccountCases|令牌隔离、撤销与重连|150/0/0|独立|IdP 测试桩|
|测试|`SVC/tests/directory_test.cpp`|BindingCases|越权、并发解绑、重复请求、未验证状态|135/0/0|独立|共用 A 数据|
|构建|`apps/desktop/xmake/targets.lua`|directory_ipc_test、gui|平台链接及测试目标|20/0/2|中|库已链接可减|
|构建|`P/xmake.lua`|provider、account_test|管道、身份客户端及测试|14/0/2|独立|沿用平台包|
|构建|`SVC/xmake.lua`|account_service|登记依赖和测试配置|8/0/1|独立|沿用现有依赖|

### 6.3 分类汇总

|分类|A 增/删/改|A 触及|B 增量增/删/改|增量触及|完整累计触及|
|---|---:|---:|---:|---:|---:|
|宿主|95/3/17|115|137/2/16|155|270|
|资源|156/0/2|158|312/0/2|314|472|
|模块|445/0/0|445|450/0/10|460|905|
|外部|627/0/0|627|884/0/13|897|1524|
|测试|408/0/2|410|536/0/2|538|948|
|构建|76/0/0|76|42/0/5|47|123|
|合计|1807/3/21|1831|2361/2/48|2411|4242|

“宿主”只含原有 C++ 与 Slint 业务文件，“模块”含新增宿主模块及其后续修改，“外部”含 Provider 与账号后端。就官方原有文件而言，A 为 115 + 158 + 40（已有测试）+ 18（构建）= **331 行**，B 再触及 155 + 314 + 48 + 22 = **539 行**，累计 **870 行次**。同一行跨阶段可能重复。官方新增模块与新增测试另计。A 官方树总计 986 行次，B 增量 1204 行次，余量属独立仓库。翻译按约 6/12 条新消息预留，实际按语言和已有词条重算。宿主估算建议按 ±40% 评审，外部与认证按 0.5–2 倍准备，不能据此承诺工期。

B 累计按分阶段保留 A 兼容模式估算，两个来源不能同时生效。直接做 B 可去掉 directory_snapshot.cpp、P/src/snapshot.cpp、SVC/src/snapshot.cpp 和 P/tests/snapshot_test.cpp 的文件专用工作（约 580 行），须重新估计共享启动、验证和测试部分。**不计划改** W、Thumbnail、SettingsManager、GuiRuntime、MiniRTC、官方信令服务或现有 IPC。若必须由信令服提供权威归属证明，先单独定义签发方、协议及部署范围，再对该增项逐文件估算，不将其藏在 B 成本中。

## 7. 主线兼容、PR 顺序与维护

### 7.1 实际提交样本

取固定基线执行 `git log -100 --no-merges --format="@%h %cs" --name-only b0d09c57`，按提交内精确路径计数，不追踪改名前历史。样本从 465fd68c（12 月 20 日）到 b0d09c57（12 月 25 日），是高活跃短窗口，不能解释为冲突概率。

|路径|触及提交数 / 100|最近样本|应对|
|---|---:|---|---|
|F|37|b0d09c57|只放必要成员和短调用，按符号定位，避免格式化周边代码|
|localization/catalog.json、G/assets/localization/localization_data.h|19、17|e588a6fd|词条按键合并，生成头重建，检查索引漂移|
|G/runtime/gui_runtime.h、G/runtime/peer_event_handler.cpp|16、13|dae11bab、465bfe1d|不改回调协议和公共头|
|G/ui/main_window.slint、G/application/gui_application.h|8、7|a3e901e9|只改前者的属性透传，状态放 SlintUi|
|apps/desktop/xmake/targets.lua、G/runtime/connection_runtime.cpp|6、5|c7f5c9ac、3ffe6fb0|沿用通配和现有连接入口|
|G/runtime/gui_runtime.cpp、V|4、2|6e6864d0、91467281|不碰输入和视频渲染段|
|W、G/features/settings/settings_manager.cpp、D/thumbnail/thumbnail.cpp、G/runtime/automation_runtime.cpp、G/cli/device_cli.cpp、两平台激活实现|各 0|窗口内无|低频不代表可跨边界写入|

本次快进即是一次样例。91467281 改远端光标，6e6864d0 改 Windows 大小写状态，b0d09c57 改视频恢复提示。三者均触及 F，V 的变化集中在光标导入和画面字段。另有 8b8eedda 的电源菜单调整、7a197b50 的远程电源管理。更早的 4307d9b7 涉及自建身份隔离，07c071a4 涉及 Windows/Linux 设备 CLI。用 `git show --stat <短 SHA>` 与 `git log -p -- <路径>` 可重查。即使版本号不动，行号和同窗口控件也会变化。

### 7.2 拆分与升级策略

1. **上游 PR 1，通用只读目录。** 一个可独立运行的功能补丁，内部按契约/快照校验与测试、选择器接线与资源两个提交组织。默认关闭，不依赖专属账号服务，提供可供其他来源实现的字段和信任约定。拒绝连带修改认证和持久化格式。
2. **上游 PR 2，可选交互来源。** 仅在实时需求和维护者意愿确认后提交。通道、握手与失败测试独立提交，固定动作、原生确认和本地化单独提交。宿主仅调用通用的来源会话和记录操作，Provider 负责把它们映射到登录、绑定和解绑。若直接采用 B，可先交只读 IPC，再加交互。
3. **外部独立发布。** 账号服务、Provider、IdP 配置、签发密钥、凭据和安装配对不进入上游 PR。按宿主支持的协议范围分批升级，至少覆盖当前和前一兼容小版本，先双读后切写。主版本不兼容时提示升级并隔离来源，禁止退回不安全通道。保留独立停用和回滚能力。
4. **自动检查设计，尚未创建任务。** 独立集成仓库在官方 dev 或发布标签变化时固定 SHA 和子模块，临时工作树顺序检查补丁可应用性、必需符号及 Slint 属性存在性。应用后生成资源并运行 localization/generate.py --check，构建 crossdesk_ui、gui、独立测试及 slint_ui_smoke_test。覆盖 Windows 常规和 portable、Linux/macOS 禁用态构建、旧新 Provider 互配与无插件回归。对源码变更、生成差异、认证行为或兼容矩阵失败阻止发布，保留上一可用组合。源码检查不能替代编译和行为测试。

|官方结果|是否还需维护客户端分支|预算假设，每次跟进一个已选定官方版本|
|---|---|---|
|均未接受|需要维护少量补丁、构建、签名、分发及更新通道。避免官方自动更新静默覆盖扩展，发布前另审发行与更新策略|单 Windows、流水线已稳定，A 常规 0.5–1 人日，B 1–2 人日。遇模型或生命周期重构另留 2–5 人日。每月跟进两版时常规约 1–2 / 2–4 人日|
|仅接受 A|官方发行包确实启用受信来源且外部可独立安装时，A 可停止维护分支。B 原生动作仍需补丁|A 只保留互操作回归；B 仍预留约 0.5–1.5 人日/版|
|接受覆盖 B 的能力|正式发行覆盖平台、协议、配对、动作和界面后才可完全转官方二进制|仍需 Provider 和服务升级、契约验证及支持，非零维护|

这些数字是工程预算假设，不是从提交频率推导的人时。未计首次流水线、证书申请、翻译审校、事故处理和后端运营。若始终要求直接使用当前未扩展的官方二进制，且官方不接收接口，在禁用注入、补丁、Hook 的约束下，没有发现能实现完整原生体验的已支持路径。

## 8. 下一阶段验证计划与否决条件

以下均未执行。需独立审核后另行授权，每一步先记录基线、输入、结果和失败归因。

|顺序|验证内容|可检查的通过条件|
|---|---|---|
|0 产品与信任边界|确认“目录→显式导入”的留存语义、浏览器授权、公共/自建服务器及是否要求权威归属|审核人确认可接受的状态和证明来源。严格归属无可信签发方则不进入绑定开发|
|1 原版基线|固定以上 SHA，准备匹配 MiniRTC、测试账号、隔离信令环境与两台设备。记录无插件窗口、分组、连接、激活、CLI 及可信策略行为|有可重放基准，避免将原版差异归咎扩展|
|2 只读选择器|空、重复、前导零、已在组、多组、入站、LAN、同 ID 异服、保存失败、存在活动会话。观察导入前后历史、deskhub.json、静音和归组|浏览不写历史与工作区，不排连接，不动会话。明确确认后只产生原生导入预期变化，失败不提交内存|
|3 在线与性能|0、1、200 条和超限，离线、延迟、旧服、刷新风暴、关窗、切服同端点。对照请求集、重试计时、UI 帧耗时和缓存|原历史及墙面订阅不丢，不覆盖交互探测，未知不误报离线，关窗移除临时集合。建议 UI 消费 P95 小于 2 ms，超预算先限制或取消预订阅|
|4 失效与冒名|错误 ACL、链接替换、截断、过期、旧签名、时钟回拨、同用户假进程、通道中断、快速换号、重启及关闭时回包|未授权来源不可见，不恢复旧账号，宿主可正常启动、退出、手动连接。A 实测残留窗口满足约定，B 断线即清|
|5 授权等价性|对照手动与导入设备的空/错/保存密码、临时码、限流、未信任、可信、撤销信任、证明超时|相同策略下结果一致，账号绑定不能消除任何原认证步骤，Provider 永远拿不到远控凭据|
|6 B 专项|取消登录、授权失败、跨账号解绑、版本冲突、写超时后重试、退出时服务不可用、信令 ID 更换或回收|请求可核对、无重复写、无越权、无自动重绑，解绑不清本地信任。审计区分已登记与已验证|
|7 主线演练|选择相邻版本实际重放补丁、构建、回归、升级和回退，记录冲突文件及用时|禁用态与原版一致，无旧数据损坏，依据两次演练重估维护成本|

## 9. 未决风险与结论

- **最高优先级是归属证明与共享电脑隐私。** 公共服务是否愿意提供可验证登记凭据、账号解绑后如何处理已导入本地副本、多个账号能否共享同一 OS 用户，均需产品和服务方决策。当前信令登录、Presence 和管理员数据不能回答这些问题。
- **上线前需要证据。** 服务端实际版本、列表容量与限额、老服务取消订阅行为、签名密钥分发和轮换、系统安全存储及提升权限场景尚未实测。账号服务和身份提供方不是本次核验过的现成依赖。
- **建议决策。** 值得验证原生导入扩展，现阶段不批准正式开发。先用第 0–5 项判断通用接口、授权等价和退出隔离是否成立。若必须原生管理账号，同步评审 B 的证明链和第 6 项。任一方案要求降低原认证、共享服务级 IPC 权限或静默改写历史时均否决。

**研究截止。** 已执行用户追加授权的官方快进同步和只读核查，仅新增本报告。未编写 PoC、修改业务实现、构建运行客户端、提交、推送、创建 PR 或部署服务。等待独立审核与下一阶段授权。

<a id="round2"></a>

## 10. 第一轮限项补正与产品选择

**提请第二轮审核的方案为②。** 账号登录成功后，主窗口下半区自动选中「我的设备」，显示该账号有权查看的全部登记记录。当前服务器的其他设备可点「连接」或「仅查看」，无需添加、归组或预先连过。保留上半区手输 ID 和原近期入口。全量可见与能够立即连接分开判定，本机、异服、失效记录都要说明原因。每次连接仍由用户发起。

本轮在本地重新核对第 2 节同一客户端 SHA，重点查调用点、回调和写入边界。M、S 沿用第 3 节固定版本证据，未复核线上部署。下文“现有”指该客户端源码，“建议”均为未实施设计。**①②③是视图选择，原 A/B 是传输和账号能力选择。** 原 B 仍要求导入。新②和③直接按完整 IPC 设计，取消文件适配。第 5.1 节的单服过滤、排除本机、单标签和整批 200 行限制仅留给原方案。第 6–8 节的累计数、先 A 后 B 顺序和验证建议不自动沿用。

### 10.1 用户实际要走的路径

|比较项|① 原外部目录导入|② 主窗口「我的设备」|③ DeskHub 临时「账号设备」|
|---|---|---|---|
|登录后第一屏|A 需外部已登录，B 可在墙内登录。仍需打开来源|主窗口自动显示账号卡片，首次拉取有加载态|登录成功自动打开 DeskHub 并选中账号页，否则仍多一次打开操作|
|首次连接|选设备、选本地组、确认导入、点墙卡、按原策略认证|点账号卡、按原策略认证|点临时卡、回主窗口按原策略认证|
|再次使用|已导入的本地墙可离线浏览，新增设备仍需导入|打开已登录主窗口自动恢复账号页，已有会话可打开|进入墙内账号页，重新获取列表，不恢复临时墙成员|
|云端改组、解绑、退出|只更新来源，不会清理已导入副本|云组随账号更新，退出清账号页|同②，另需清理墙窗口自己的交互状态|
|主线耦合|选择器与工作区保存，存在转墙、静音副作用|近期卡片、提示及账号回调，前台连接路径最短|双窗口、墙操作及焦点路由，易误入批处理或保存|
|适用条件|用户明确要长期离线保留本地墙副本。偏离本轮目标|个人多机，优先看列表和直接连接|以墙为日常入口且接受切窗。仅作临时列表，不提供自动实时预览|

### 10.2 布局与交互示意

以下为信息布局，示例 ID 均为占位。三者共用原生连接认证提示。登录入口返回时不自动发起远控。

**① 原方案**　打开 DeskHub → 添加 → 外部目录 → 勾选 → 选本地组并确认 → 墙卡连接。退出后在本地墙仍能看到已导入设备。

```text
DeskHub   [添加 ▾]   [本地分组 ▾]
  外部目录 · 账号甲               [关闭]
  [✓] 书房电脑  001 234 567   云组 家庭
  加入 [本地默认组 ▾]       [确认导入]
  本地墙 → 书房电脑             [连接]
```

**② 推荐**　点登录 → 浏览器授权返回 → 自动选中我的设备 → 点连接或仅查看。空账号提示在每台目标机上登录同一账号并明确登记。查看别的设备不要求先登记当前控制端。

```text
CrossDesk   本机 ID / 密码       远端 ID [连接]   [DeskHub]
[近期连接 | 我的设备●]    [全部分组 ▾]    [账号甲 ▾]
  书房电脑            笔记本              此电脑
  001 234 567         002 345 678        003 456 789
  家庭 · 在线         工作 · 状态未知      本机 · 已登记
  [仅查看][连接][⋯]   [仅查看][连接][⋯]    [管理]
  ← 横向浏览 →        其他服务器 · 1 台 [查看范围]
```

账号菜单含登记本机、管理分组、切换和退出。卡片菜单含调整云组、解绑。其他服务器记录同在“全部”中，显示服务器标识并禁连，用户自行在原设置切服后重核。示意底行是范围提示，不另设隐藏列表。显式切回近期后保留用户选择，后台刷新不抢焦点。

**③ 临时视图**　登录 → 墙窗口账号页 → 选卡 → 前置主窗口 → 发起前台连接。关闭该页即丢弃临时交互状态，回到本地工作区不改变成员和顺序。

```text
DeskHub   [本地工作区 | 账号设备●]    [账号甲 ▾]
[全部云组 ▾]  书房电脑  001 234 567   [仅查看][连接]
              笔记本    002 345 678   [仅查看][连接]
              本机      003 456 789   [管理]
```

③可借 V:186–224 的分组栏位置，账号页单独挂载只读设备列表和云端管理动作。禁止给 Workspace 临时加成员再恢复。F:2968–2977 拖动就可能保存副本，F:12043–12099、12575–12639 的墙连接会排队、请求墙认证或走后台模式。账号页不接选中集、拖动、上墙、批控、自动拉流、静音和本地分组回调。F:5983–6011 根据 gallery_auth_id 选认证窗口，F:11443–11454 关墙还会清认证状态。故先完成窗口切换再发起连接，不能先连后关墙。若要求留在墙内认证或显示实时桌面，须重新审查会话归属和副作用。

## 11. 主窗口复用和直连证据

### 11.1 复用到哪一层

以下 U = `G/ui/main_window.slint`，C = `G/runtime/connection_runtime.cpp`，E = `G/runtime/peer_event_handler.cpp`。

|现有位置|建议改法与界限|
|---|---|
|U:12–27、75–149、923–969、2089–2195|近期区已有二态 ModeSwitch、GroupFilter、空态和横向 ScrollView。加独立来源选择，近期页继续保留出站/入站二态，账号页同位显示云组和账号菜单。窄窗把管理动作收进菜单，保留键盘焦点和可读名称。不要把 incoming 的布尔值扩义|
|U:30–46、939–941、2195–2301，G/ui/crossdesk_ui.slint:8|卡片是循环内联 Rectangle，已有导出的是 RecentConnection 展示结构。复用同一循环、三卡宽度、80px 预览区、平台占位、DeviceCardStyle、DeviceCardBadge、RecentActionButton。新增独立账号模型属性，按来源选当前展示模型。用现有展示结构加少量账号字段或关联键，复用原导出，无需抽出整块卡片或改 Thumbnail 类型|
|F:1921、2599、5845–5980、10206–10207|在 SlintUi 并列持有账号 VectorModel，主窗单独绑定。原模型签名、别名、预览分辨率、本地组均随历史生成，禁止把账号行塞入 recent_model 或 recent_connections_。账号行只投影云名、纯 ID、云组、平台占位、范围和状态，不读取本地缩略图、主机名或本地别名。连接状态按同服 FindRemoteSession 计算|
|U:2095–2106、2150–2195、2211–2218、2269–2280、2679–2690|空态、长度、悬停索引和 DetailPopup 要同时切到当前模型。原角标将不可用折成离线，提示默认近期状态已知。账号行须保留未知、在线、离线，另标本机、异服、已连接。切来源、换号或删行时先关菜单和提示、复位滚动及选择，防同 ID 或同索引串行|
|U:2204–2209、2302–2389、2425–2459，F:3297–3319|卡面、主按钮、仅查看全部分流。已连主按钮改为打开。账号菜单独立，禁止落入历史别名、删除、改密、电源、本地组或断开动作。GroupFilter 的重命名/删除也须独立路由，不能复用 U:2135–2141 的本地处理。仅主窗绑定，墙窗默认不启用|

结果是**共享外观和原生连接入口，分开维护数据和动作**。未配置 Provider 时原布局和原回调保持不变。加载、空目录、无匹配分组、断线、服务不可用需分别提示。以上是静态可行性判断，尚未核验最小宽度、长译文、焦点、滚动性能或 Slint 编译。

### 11.2 从一次点击到真实历史

**结论成立的范围**是已允许 ID 连接、对应当前服务、原生注册可用的有效目标。即使历史和工作区都为空，也有完整的前台发起路径。能发起不保证对方在线、密码有效或被控端准入。

1. **入口对照。** U:793–799、1164–1167、2204–2209、2442–2459 → F:3287–3296。手输的 on_connect_requested 和近期的 on_recent_connect 绑定同一 lambda，读取当前窗口 connect_view_only，on_recent_view_only 固定传 true。另两处 F:8613、8808 也是直接调用。账号卡建议单独回传宿主生成的当代行键与动作，在 UI 线程按来源、账号代次、版本、范围、recordId 重查当前记录。拒绝过期、已解绑、本机、异服、非九位 ASCII、LAN、带凭据或后缀的输入。仅将重查出的原始 ID 与原查看模式交给 ConnectFromUi，保留前导零。不能只传行号，也不让 IPC 调用它。
2. **入口副作用。** F:588–590、10282–10329，W:67–70。切服直接返回，随后取消目标电源操作并清 gallery_auth_id。只有 lan- 路径会遍历近期查地址。普通路径检查 IdConnectionsAllowed、Linux X11 限制、CompactPeerId 和 ValidId。W 在此只提供静态校验，无 Contains、AddMany、ImportGalleryRecent 或历史存在性检查。已有非 closing 会话可切为仅查看并前置已建窗口，普通点击不会自动升级仅查看权限。切仅查看还会释放控制等（F:10331–10345）。账号入口应同步手输忙碌门控，墙认证、其他交互探测、连接对话框或 LAN 连接占用时禁止争抢，错误在当前页可见。
3. **前台默认值。** F:10328 传入 `ConnectTo(remote_id, "", false, false, {.view_only = view_only, .load_saved_password = true})`。初始无显式密码、不要求新记忆、不跳过探测判断，未启用 background。C:1065–1157 先处理重试冷却、已有密码提示、旧 peer 清理和排队重连，再检查 HasRegistration、处理失效会话。C:39–44 的 HasRegistration 仅检查注册对象或 peer 存在。入口返回 void，不能把调用完成、排队或注册对象存在显示为登录或连接成功。
4. **空历史分支。** C:1159–1191、596–626、293–359，E:303–346，F:4702–4703。符合条件才按 Foreground 取本地保存密码，允许为空。新目标、前台、未绕过、非 DetachedHostFrontend、无密码且缓存未显示在线时发单目标探测。原调用返回 −1 也可能仅是等待。在线回包经 HandlePendingPresenceProbe 以 bypass=true 续接，离线、发送失败或约 5 秒超时走原警告。已有密码或缓存在线可直接继续。仅有一个交互探测槽，目录刷新不可逐台占用。状态未知仍可手动尝试。
5. **建连与认证。** C:1193–1310 新建 RemoteSession，记录历史存储和版本，BindIdViewer、CreateIdPeer、初始化。前台打开流窗口标志，后台才会在该分支设 wall_managed 和静音。G/runtime/connection_auth_state.h:27–47 的 Begin 遇空密码要求输入，冷却中拒绝继续。F:5983–6068、3587–3633 原弹窗负责取消、重试和提交，F:4671–4675 → C:251–276 续接。临时码不记忆，仍经 MiniRtcStartTrackedJoin 和 PollIdJoin（C:211–248、1279–1306），重复点击不能刷新现有 Join 截止时间。
6. **回调与落盘。** E:275–298 按会话、handler、closing 校验后处理送达、拒绝和错误已存密码失效；第 3.3 节的服务端认证及被控端信任策略继续生效。E:477、593–616 在连接状态回调中置 established、was_connected 和历史脏标志。G/runtime/gui_runtime.cpp:777–822 在成功连接后可先写无图记录，C:786–807 关闭时可更新预览。记住密码与列入历史独立。由此，浏览和分组不产生历史，真实连接可留下 ID、缩略图和按原策略保留的凭据，失败也可能触发旧凭据失效。不能承诺连接尝试零本地写入或据历史证明远控获准。

## 12. 账号目录的一致性和退出边界

### 12.1 目录、在线、会话各有来源

|数据|权威来源和建议时序|断线和迟到结果|
|---|---|---|
|可见设备、云名、分组、登记状态|账号服务按租户及账号鉴权，提交事务后增加账号级 revision。登录先取一致全量，再从该版本续订变更通知。Provider 收到更高版本就合并通知、重取最新全量，经 IPC 推送。其他已登录端无需手动刷新|建议正常联网从提交到其他前台呈现 P95 ≤ 3 秒，30 秒核版本，作为待审目标。丢通知靠核对收敛。服务事件流失效即标记重同步并禁用动作，无法重建或租约到期清屏。重连先核身份再取全量|
|信令在线|只读当前服务 DevicePresenceCache.GetOnline。按第 3.2 节原生更新、30 秒刷新、60 秒失效，不承诺与目录同延迟。账号在线心跳不代替信令|断开或过期显示未知，异服不查询。认证、已连接和在线徽标独立。迟到状态不能创建行、恢复成员或证明归属|
|远控会话|当前服务 FindRemoteSession 和原连接弹窗。用户点击才发起，目录推送不产生连接、重试或远端操作|目录变化不关闭共享 peer。保留原生取消、超时、重连和断开路径。信令切服仍按 F:10174–10224 的既有清理规则|

**全量的含义。** 账号服务返回所有已授权范围的登记记录（包括离线、本机及异服），不枚举公网 ID 或自动收集近期设备。账号、来源、服务模式、规范端点、服务实例标识共同界定目标，同号异服分行。当前服务标识不足以消除歧义时禁连，不能凭相同端点猜测。仅由宿主决定当前范围。目录记录用不可变 recordId，组用 groupId，关系引用这些键。前端筛选不改变总数。

沿用第 5.1 节字段校验和名称长度，建议把 64 KiB 改作单帧上限，按同一 revision 分页传输，标明页序、总数、完成标志和有效期。整批先校验去重、引用完整性和总量，再原子替换。缺页、版本混合、重复键、范围冲突、未知关键能力均不得发布。建议个人版先约定最多 1,000 条、解码前总计 4 MiB，服务写入同步约束；越界给出明确错误，不能只显示前 200 条却称全部。若已有账号超过该容量，须重审分页展示和资源预算。此上限未经压测。

**在线订阅单独限量。** 账号页可见且用户同意向当前信令披露时，在 F:12374–12385 构造的局部列表里追加当前页同服非本机 ID，优先原有墙成员。建议账号附加量最多 200 个，超出按可见窗口分批替换，余者显示未知。隐藏、离页、解绑、切号时立即重算去掉临时项并置刷新标志，不等待下一次打开墙。复用 C:186–209、596–619 两个发送点和 G/runtime/device_presence_request.h:17–43 去重，保留历史、墙、探测的交集。F:4699 早于 F:4773，常规变化可能下一 Tick 才发送，退出清理须在失效路径同步更新本地集合。服务端替换订阅有延迟且未证明旧服行为，能力不明、限额不明或无同意就关闭附加订阅，仍可显示全部和点击直连。共享缓存按服务和 ID 存储，不提供账号代次保证，不能宣称已撤回发出的查询或抹除对端日志。

### 12.2 写操作和多端冲突

- **登记本机。** 登录只读目录。用户在目标机点登记，展示账号、当前服务、纯 ID、拟用名称和证明等级。确认前后复核本机注册代次与在线状态。服务按当前主体检查写权限，按账号内的服务范围和 ID 去重，同一请求重复提交返回同一结果。新记录默认未分组，其他端收到新版本后自动出现。用户不能直接提交任意远端 ID 作为本机。
- **解绑。** 在任一已授权端确认指定记录，显示不会撤销远控信任的提示。服务在同一事务移除登记和全部组关系，撤销该登记的续报权限，保留防重放所需的删除版本。所有端移除该行并关闭其菜单。旧心跳或离线写不能复活，重新登记需目标机再次确认并使用新 recordId。解绑不会注销其他账号、卸载客户端或取消信令注册。
- **云分组。** 同一账号可建组、改名、删组和调整多组成员。组名在账号内按约定规范化后唯一，重命名保留 groupId，删组只删关系，无剩余组的设备进入派生的“未分组”。“全部”、筛选、滚动及卡片顺序偏好不上传。云组允许跨服，连接仍按行限服。①只把来源组作标签，②③完全不调用 F:3004–3017、11702–11840 的本地组编辑路径，不双向复制同名组。
- **提交规则。** 账号和租户取自服务会话，逐对象复核权限。写请求携带 requestId、会话代次、期望版本和目标键。版本不符先重拉，再请用户确认，不以最后到达覆盖。两个端同时改组与解绑时，先提交者生效，后提交者看到新状态，已删除目标禁止重试。写超时按主体验证原请求结果，不盲重发。离线禁写，不维护离线变更队列。

### 12.3 隔离的精确承诺

|事件|必须移除或阻断|有意保留及风险|
|---|---|---|
|甲切乙、退出|先提升宿主代次并停用旧动作，再清账号摘要、行、云组、筛选、弹窗、提示、分页缓冲、队列及临时订阅。Provider 终止甲的订阅、清内存与本地会话凭据。乙先显示空加载态，认证完成后才发布乙的数据|服务上的甲目录仍在，退出不等于解绑。远程撤销失败须显示未确认，禁用旧授权自动恢复。浏览器已有 IdP 会话可能仍在，换号须明确选择并核对新主体|
|IPC 断开、禁用、窗口销毁|断线即清账号数据，取消 I/O，迟到回调按宿主代次、通道会话、主体、版本拒绝。退出请求遇断线时宿主锁定自动恢复，须完成退出或显式重新授权，重启也不得静默恢复被退出账号|Provider 不可达时无法保证其令牌已删除。需保存最小“禁止自动恢复”标志，独立于目录内容。单纯关闭窗口不等于退出账号|
|信令切服、本机换 ID|冻结点击、登记和旧状态，清旧服务临时订阅，重取范围并重算行。公私服同址也换代。本机 ID 变化旧记录标为待复核，不能自动迁移，其他端只在服务获知变化后更新|按账号跨服展示已授权目录。切服不迁移本地凭据或历史。原生切服可能关闭会话|
|用户点击后退出或解绑|尚未交给 ConnectFromUi 的动作作废。已交接的探测、认证、排队重连和活动会话保持原生管理，明确提示可在原窗口取消或断开|可能在退出后才出现原认证窗或完成真实连接。不得按一个相同 ID 强制取消其他来源共用的操作。若要求退出即取消所有账号发起的在途连接，须另审运行时来源跟踪|

**隔离止于账号目录。** 本地历史、缩略图、已保存密码、可信设备、原 DeskHub 和会话仍属于本地环境。甲连过后，乙在同一 OS 用户和服务下可能看到该近期项，甚至按原规则使用保存密码或打开既有会话。账号页不复制这些内容，退出也不擅删。建议限同一人使用的 OS 配置，换人用独立 OS 用户。若验收要求同一 OS 用户内远控凭据、历史和会话强隔离，三案均不能据本预算通过。

## 13. 个人登记的证明上限

|问题|可依据的证据|不能由此推断|
|---|---|---|
|谁在使用目录|独立 IdP 登录，账号服务验证主体、租户、权限和会话，Provider 只向 UI 提供最小摘要|登录者拥有某个信令 ID 或获准操作远端|
|哪台设备被登记|正常客户端在本机看到当前注册状态，用户在该机确认，配对通道传递声明，服务审计确认时间、范围、记录和撤销|服务端独立验证该 ID 当前绑定的信令密钥、唯一物理设备或产权|
|谁能远控|原信令登录、Join 的密码或邀请、限流、被控端已配置的可信策略和会话权限，详见第 3.3、11.2 节|目录可见、在线、同账号、已登记均不能代替任何一步|

**最低可接受登记条件。** 参考 F:5216、5713，C:39–44，E:390–431。普通交互桌面要求允许 ID、非切服、HasRegistration、signal_connected_、当前 client_id_ 合法且注册代次和服务一致。只传纯 ID，不传 ActiveIdentity、信令密钥、密码、签名或挑战。E:394–395 说明托管前端的状态可能由其他进程镜像，无法确认本机注册来源时禁登记。服务进程、无人值守宿主和 IP-only 不开放此动作。

**个人场景建议接受“本机已登记”。** 这足以避免日常抄写 ID 并同步个人通讯录，前提是使用者信任自己登录的终端，目录没有授权价值。单纯手填仅是收藏；本机确认提高误操作门槛。即使另用独立安装密钥证明同一安装持续响应，也只证明持有该安装凭据。受控或伪造客户端仍可能声明别人的 ID，ID 还可能被回收。只在本账号内去重，不据弱声明全局抢占、披露其他账号、自动转移或排斥真实持有人。显示服务、完整 ID、登记时间和待复核状态，不显示“官方认证归属”。离线不能证明已失去归属。

**更高要求的停止条件。** 第 3.3 节的登录挑战只由信令方核验，Presence 只是可达性。现有证据未见账号服务可独立验证、绑定账号受众和当前 ID 的官方证明。在不改官方信令且没有另获可信签发接口的约束下，本案最多承诺经本机确认的声明。若需要排他所有权、资产审计或凭登记免密，前两项需重新确定可信签发与撤销机制，免密要求直接否决。不得复用登录签名、提升信任、变更 Join 或让 Provider 获取任何远控凭据。

## 14. 直接采用独立 Provider + IPC 的完整估算

### 14.1 唯一传输路径

建议②从零按一个协议核算。主窗口只与已配对的本机用户级 Provider 通信，Provider 通过受认证的网络连接访问独立账号服务及 IdP。远控流量仍从宿主走原链路。**没有文件目录读取器、签名文件发布器、文件监视、旧格式迁移、双来源切换或文件回退。** 这里的全量是同一通道内的内存数据，不在磁盘缓存账号目录。系统身份凭据和退出锁定标志单独存放。原 A/B 文件方案仅保留为研究对照。

- **建立通道。** 沿用第 3.4、5.3 节的权限边界，拒绝复用激活、CLI、自动化或服务级控制通道。Windows 交互用户进程使用限定用户及登录会话的本机管道，显式 DACL、禁远程、核对进程身份，叠加成熟库的双向身份验证及受信安装配对。参见 [Microsoft 管道访问控制](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights)。平台无法隔离、配对失效或协议主版本不合时关闭账号功能，保留原生功能。
- **登录。** 宿主只发送明确用户动作，Provider 使用系统浏览器、授权码和 PKCE，校验授权响应与发起会话、回调和签发方，系统凭据库保管刷新令牌。参考 [RFC 8252 §6](https://www.rfc-editor.org/rfc/rfc8252.html#section-6)、[RFC 9700 §2.1](https://www.rfc-editor.org/rfc/rfc9700.html#section-2.1)。宿主不处理浏览器令牌、账号密码或任意跳转地址。配对只证明本地通道身份，不能补上第 13 节的归属证明。
- **运行。** 握手协商版本、能力及限额。允许登录、退出、读取状态和目录、订阅版本、登记本机、解绑、维护云组和查询操作结果。Provider 只能推送状态、数据页、版本和对应结果，不能发起连接或要求宿主执行命令。后台校验后合并到有界队列，目录只保留最新完整版本，写结果独立关联。UI 线程提交前再验代次，禁止在 Tick 内等待 I/O。沿用第 5.3 节超时及退避建议。退出清理独立于 Tick 可能提前返回的路径。
- **交付取舍。** 相比①的文件路径，多了常驻进程的配对、升级、故障处理和实时服务运维，省去文件可信读取及过期副本处理。Provider 不可用时明确显示账号功能不可用，原手输和近期照常。现有官方二进制仍缺视图与 IPC 接入点，未获上游接收前需要维护客户端补丁。

### 14.2 ②逐文件预算

沿用第 6 节“新增/删除/原位修改”物理行口径，每文件只计一次。以下均为估算，非已产生的 diff。假设 Windows 普通交互桌面、已有安装签名和配对基础、可复用的身份 SDK、认证通道库、数据库和事件框架。含服务端业务、客户端及测试接线，不含 IdP 建设、发布安装包、部署运维、翻译审校、其他平台启用或权威证明服务。P、SVC 为第 6 节拟议独立仓库。风险栏数字为同一 SHA 最近 100 个非合并提交的路径触及数，已按第 7.1 节口径复查。高低综合考虑共享状态及改动位置，独立仓库没有客户端文本冲突，仍有协议联调风险。

|类别|文件|增/删/改|冲突风险及样本|责任及核算依据|
|---|---|---:|---|---|
|宿主|`F`|145/3/20|高 37|SlintUi、主窗回调、行键复核、Tick 消费、订阅并集、切服和销毁|
|宿主|`G/ui/main_window.slint`|155/9/43|高 8|独立模型、来源与筛选、卡片分流、空态、提示和焦点|
|资源|`localization/catalog.json`|576/0/2|高 19|约 24 条新增词条，复用连接和组名文案|
|资源|`G/assets/localization/localization_data.h`|48/0/0|高 17|按原生成器重建并核序|
|模块|`G/ui/account_panel.slint`|175/0/0|低|账号菜单、登记与解绑确认、云组编辑，不复制卡片|
|模块|`G/features/devices/account_directory.h`|85/0/0|低|目录状态、行键、范围及封闭操作|
|模块|`G/features/devices/account_directory.cpp`|310/0/0|低|分帧校验、整批发布、代次撤销、分组、订阅候选及动作校验|
|模块|`G/features/devices/directory_ipc.h`|45/0/0|低|异步会话、收发和取消边界|
|模块|`G/features/devices/directory_ipc.cpp`|340/0/0|低|管道对端验证、库握手、限帧、队列、重连和关闭|
|模块|`G/features/devices/directory_pairing.cpp`|115/0/0|低|读取受信安装身份、系统存储及禁止自动恢复标志|
|宿主测试|`apps/desktop/tests/slint_ui_smoke_test.cpp`|100/0/5|中 1|切源、同号、未知、空态、旧菜单和禁用态|
|宿主测试|`apps/desktop/tests/account_directory_test.cpp`|235/0/0|低|范围、分页、撤回、冲突、订阅与陈旧点击|
|宿主测试|`apps/desktop/tests/directory_ipc_test.cpp`|220/0/0|低|对端、限帧、断线、退出失败和销毁|
|宿主构建|`apps/desktop/xmake/targets.lua`|38/0/3|中 6|测试目标、Windows 链接和平台条件|
|Provider|`P/src/main.cpp`|85/0/0|独立|单用户生命周期、启动与退出|
|Provider|`P/src/pairing.cpp`|150/0/0|独立|安装配对、身份轮换与撤销|
|Provider|`P/src/channel.cpp`|295/0/0|独立|用户管道、双向认证、协商和动作白名单|
|Provider|`P/src/account.cpp`|290/0/0|独立|浏览器回调、会话刷新、系统令牌库、切换及撤销|
|Provider|`P/src/directory.cpp`|300/0/0|独立|拉取、事件续订、组及登记操作、版本收敛与结果查询|
|Provider|`P/include/provider.h`|75/0/0|独立|进程内会话、请求及事件类型|
|P 测试构建|`P/tests/account_test.cpp`|160/0/0|独立|作用域、授权取消、撤销与恢复|
|P 测试构建|`P/tests/channel_test.cpp`|155/0/0|独立|配对、握手、冒名及协议互操作|
|P 测试构建|`P/tests/directory_test.cpp`|140/0/0|独立|重连、乱序、写超时与翻页|
|P 测试构建|`P/xmake.lua`|52/0/0|独立|服务进程、平台库和测试|
|后端|`SVC/src/main.cpp`|90/0/0|独立|装配现有身份中间件、路由和数据库|
|后端|`SVC/include/directory.h`|85/0/0|独立|服务对象、范围和事务接口|
|后端|`SVC/src/directory.cpp`|225/0/0|独立|鉴权查询、一致分页、版本及结果读取|
|后端|`SVC/src/bindings.cpp`|215/0/0|独立|登记、解绑、审计、去重和删除版本|
|后端|`SVC/src/groups.cpp`|185/0/0|独立|组和关系事务、冲突处理|
|后端|`SVC/src/events.cpp`|145/0/0|独立|提交后通知、断点续订与租约|
|后端|`SVC/db/001_directory.sql`|115/0/0|独立|账号域、索引、关系、版本、幂等与事件表|
|SVC 测试构建|`SVC/tests/directory_test.cpp`|230/0/0|独立|越权、同号异服、删除重放和并发写|
|SVC 测试构建|`SVC/tests/sync_test.cpp`|150/0/0|独立|双端分组、缺页、缺事件和过期|
|SVC 测试构建|`SVC/xmake.lua`|48/0/0|独立|服务、数据库驱动和测试|

F、U、两项资源、已有 smoke test 和 targets.lua 为原有文件，余下均拟新增。G/features/devices/*.cpp 已由 targets.lua:797 收录，新增平台代码仍须条件编译。Slint 经 U 导入账号面板，沿用 crossdesk_ui.slint:8 的导出和第 3.5 节本地化生成链。按 SlintUi 持有状态和现有绑定点接线估算，未增加 GuiApplication 头文件接口。**预算为零**的还有 V、W、gallery_storage.cpp、Thumbnail、SettingsManager、原 IPC、RuntimeState、C、E、MiniRTC 和官方信令端。要求在途任务按账号取消、隔离本地凭据或出具权威证明都将突破该边界。

|范围|文件数|增/删/改|触及|
|---|---:|---:|---:|
|宿主原业务|2|300/12/63|375|
|本地化及生成物|2|624/0/2|626|
|宿主新增模块|6|1070/0/0|1070|
|宿主测试和构建|4|593/0/8|601|
|客户端小计|14|2587/12/73|2672|
|Provider 实现 + 测试构建|6 + 4|1702/0/0|1702|
|账号服务实现及 SQL + 测试构建|7 + 3|1488/0/0|1488|
|合计|34|5777/12/73|5862|

客户端已有 6 文件触及 **1,147** 行（375 + 626 + 105 + 41），新增 8 文件 **1,525** 行（1,070 + 235 + 220）。新增功能本体分为宿主 1,070、Provider 1,195、服务端及 SQL 1,060，共 **3,325** 行，另有外部测试构建 935 行。重点复核 F 的生命周期和认证抢占、U 的历史动作泄漏及生成资源索引。外部目录协议、身份 SDK 和安装配对尚未选型。按客户端 ±40%、外部 0.5–2 倍作敏感性估计，整体约 3,200–10,100 行，不能承诺工期。第 6 节 4,242 行次含分阶段重复和文件链路，却未覆盖云组写入、全量分页、推送及新卡片交互，不能直接减 580 得出新总数。

### 14.3 同一 IPC 能力下的视图成本对照

为区分展示方式和传输成本，再作控制变量估算。按三案都具有相同账号、云组、分页、同意后订阅和测试基础，只替换下表中视图相关文件，其他 **31 文件合计 5,382 行**（5,862 − 168 − 207 − 105）。①在此为使用 IPC 的导入交互，原始最小文件版仍按第 6.1 节。V 仅①③触及。

|替换文件或结果|① 目录导入|② 主窗独立列表|③ 临时墙页|
|---|---:|---:|---:|
|F，选择器 / 主窗 / 双窗路由|130/2/16|145/3/20|175/4/26|
|U，来源与事件绑定|40/0/6|155/9/43|60/1/10|
|V，选择器改造 / 不动 / 临时页|85/3/12|0/0/0|170/5/30|
|slint_ui_smoke_test.cpp|80/0/4|100/0/5|115/0/6|
|上述触及合计|378|480|602|
|含外部完整触及|5,760|5,862|5,984|

①③的 V 近百次样本为 2 次，但①涉及导入持久化，③必须隔离墙的操作和认证生命周期。差额小于估算误差，选择②主要依据用户路径、原生前台认证和可控的数据边界。若只追求可维护性，先把 F 限定为接线点，保持新增模块独立，避免整体搬移近期卡片，更有利于跟进主线。

## 15. 第二轮独立审核待判事项

|审核问题|本次建议与否决边界|
|---|---|
|登录能否直接用|采②，授权后自动展示全部登记设备，当前服合格目标一击进入原生流程。若要求跨服无提示自动切换，当前设计不覆盖|
|个人登记是否足够|仅作为个人通讯录接受明确本机确认。若需官方排他归属证明，停止在本结论，不得改用信令登录、在线状态或免密替代|
|隔离是否满足使用环境|目录按账号隔离，原生历史、已交接的连接与本地信任保留。共享同一 OS 用户且要求换人强隔离时不能通过|
|完整 IPC 依赖是否可接受|无文件回退，失效时账号功能关闭。账号服务、受信配对、容量、实时目标和旧信令订阅能力均待核，不默认为已有能力|

后续若另行获准，最有判别力的对照是空历史、空工作区时同一目标分别从手输与账号卡发起，观察探测、认证、成功历史和工作区差异。还需覆盖同 ID 异服、已连仅查看、旧密码拒绝、解绑与改组并发、换号迟到页、退出时原生探测尚未完成及无 Provider 时原版回归。这里只列审核所需证据缺口，未执行这些验证。

**本轮截止。** 仅补充本研究报告，原第 1–9 节及其证据保留。没有修改业务源码、创建测试或 PoC、构建运行客户端或部署服务。等待第二轮独立审核，未放行后续阶段。

<a id="phase1b"></a>
## 16. 第一阶段 B 离线复核（2026-12-25）

**结论限于已测层次。** 窗口可以把手输 ID 和账号卡片交给同一套前台连接入口。账号换号不会清除本机历史或撤销已交接的会话。同一操作系统用户、同一服务和同一设备 ID 仍可复用原生凭据与会话。需要换人强隔离时，维持第 12 节的否决条件。无授权设备，未进行联网连接，未执行真实 Join、画面接收、输入控制或断开。不能依据下表宣称真实远控通过。

### 16.1 基线与构建

主仓库锁定第 2 节完整 SHA，MiniRTC 恢复到父提交记录的 `8f9e9651f634db18090217db4cd6aa0cd88ff17d`。在 `davidingplus/device-directory` 上保留第一阶段工作区。基线用两份 Git 归档在 build/base 展开，逐文件复核 1,456 + 608 个文件。归档不带 .git，构建身份规则会记录 unknown，版本以归档提交和校验结果为准。修改版使用当前根目录。审核包内的文件名均相对于证据目录。

Windows x64、release、CUDA 关闭、桌面默认 1.7.13。文档推荐 VS 2022，本机只检出 VS 2019 Build Tools 14.29。Xmake 3.1.3 调用 VS 自带 clang-cl 12 编译 libyuv，日志显示头文件已安装但编译器忽略 -external:I。仅对子进程设置 CPATH 后原有函数检查通过。libintl 1.0 在 vasnprintf.c:7474 使用单参数静态断言，MSVC 19.29 的 C 编译报 C2143。只在依赖构建时强制包含 intl-msvc.h，限定 IN_LIBINTL 的 C 编译，把表达式文本作为第二参数。check.log 的正例成功、反例仍触发 C2338。移除额外强制包含参数后重跑 Meson。未修改子模块、包配方或关闭校验。

**VS 2019 完整构建对照。** base-next.log 与 modified-1-configure.txt 均退出 0。两版执行 `xmake b -P . -vy -j 6 crossdesk` 均失败。base-1-client.txt:985 与 modified-1-client.txt:987 同报 C2280。未改的 screen_capturer_win.cpp:1132–1138 将持有 unique_ptr 的不可复制闭包传给 packaged_task，本机 MSVC 14.29 的 future 中 _Packaged_state 以 std::function 存储它，实例化复制构造失败。归类为官方基线与本机工具集不兼容，未改采集代码。两个版本按项目规则分别构建并运行 slint_ui_smoke_test 均退出 0（*-project-smoke.txt），单独构建 gui_application.cpp 均退出 0（*-tu.log，有同一未生成 about 目录警告）。这覆盖实际宿主编译和定制版 Slint，尚不能凭此判断整机链接与运行。

**后续 MSVC 2019 兼容性复测（独立补充，2026-12-25）。** 保留上面的原始失败结果。宿主 RetireDxgi 将独占指针改为任务参数后，screen_capturer 编译通过，完整构建继续在 MiniRTC 的 windows_capture_encoder.cpp 中报同类 C2280。随后在锁定子模块提交上局部修改 StartCodecTask，将不可复制的工作对象作为线程参数移动给无捕获闭包。子模块工作树有未提交修改，父仓库 gitlink 未变。两份兼容补丁叠加目录修改后，原工具链增量构建 crossdesk 退出 0，生成 50,689,024 字节的 x64 Release 客户端。此结果只适用于带补丁版本。未修改的官方基线仍未通过。两处异步任务的离线测试及项目 UI 冒烟复跑通过。此轮未启动完整客户端，后续隔离启动见 16.5。实际 DXGI / WMF 和联网测试未执行。补充包见 build/crossdesk-msvc2019-review.zip，单独保存两份补丁、modified-4-client.txt 和产物哈希，不覆盖原审核包。

### 16.2 按证据层次区分结果

|项目|离线实测|限制与复核入口|
|---|---|---|
|原生主窗|基线与修改版独立 smoke、probe 退出 0。禁用开关时中文 640×472 窗口与基线 PPM 字节相同。开启后测试含截图与不截图两轮|独立 SDK 为 Slint 1.19.1，winit-software，缩放 1。项目自带补丁另由 Xmake 构建。见 baseline-、modified- 开头的测试文本、without-capture.txt 和 audit.txt|
|空历史和仅查看|实际手输点击和卡面进入 ConnectFromUi，规范化后 ID 一致，空密码、remember 和 bypass 均为 false，load_saved_password 为 true。仅查看令 view_only 为 true|probe.py 从工作树提取 F:3288、10287 和 connection_runtime.cpp:1162 等片段。ConnectTo 在探针中记录参数并执行原自动填充分支，历史读取用内存替身。未执行探测和网络请求|
|密码与取消|合成口令提示后派发提交，调用原 ConnectionAuthState、锁定版本 signaling_api.cpp 解析合成拒绝，检查重试、Complete、取消回调|F:3592、3622。两条入口后分别手动设置相同状态，取消仅记录 DisconnectSession 调用。Complete 只结束 validating，不能证明远端接受密码。真实成功、失败、取消及认证后的历史联动均未执行|
|已有会话|手输和已连账号主按钮复用同 ID 模拟会话，未重入 ConnectTo。仅查看使既有会话进入仅查看，切号后普通打开不自动恢复控制|FindRemoteSession、ShowStreamWindow、SetSessionViewOnly 为替身。真实渲染、输入撤销、重连和在途切号未测|
|历史与凭据|history.cpp 直接调用未改的 Thumbnail，在独立路径从空目录生成 JSON，验证不记密码也生成历史、同配置重开读取、同 ID 两服务分离、旧修订拒绝无效、当前修订拒绝停用自动填充|history2.log 和 sandbox 下两份 JSON。系统凭据接口用内存替身。未访问用户凭据。生产路径 gui_runtime.cpp:777–816 依赖 was_connected_ 与脏标记，peer_event_handler.cpp:281–299 异步处理拒绝。未验证成功事件驱动写盘和系统凭据库|
|来源和刷新|三处按下后切换账号、历史与目录双向切换、分组变化、刷新再松开，均未误触。覆盖同 ID 旧键、移除、错误 ID、离开、重绑、菜单及对话框残留|slint_ui_smoke_test.cpp 的 VerifyMockDirectory。历史菜单先用键盘打开别名框作正对照，切源后检查卡片响应。弹窗组合由属性注入。未模拟异步 Provider、跨进程队列、所有焦点组合|

### 16.3 已连接分支专项

第一阶段模拟行默认未连接。用第一阶段原补丁重建主窗，注入 connected=true 和行键 0，点击主按钮实测打开了历史断开确认。确认后仅按 ID 路由到 F:3302，该路径没有目录行键校验。另一个问题是重复绑定会将行键计数归零，相同槽位和 ID 可再次匹配。重绑后重放旧键实际触发一次连接回调。见 before-ui.txt 中两个值为 1 的 BEFORE 观测，退出 0 表示复现脚本成功。

按第 11 节卡片设计，U:2488 仅允许历史显示断开。账号主按钮经卡片连接函数和当前行键复查，由 ConnectFromUi 判断打开已有会话或发起连接。实测已连账号零键无动作，有效键打开，切源关闭历史确认框，返回历史明确确认后仍触发一次断开。账号页没有独立断开权限。行键由窗口持有，重绑先清空并关闭目录。切源只收起历史操作，不清空原认证草稿。模拟目录没有实时会话状态订阅，已连行是测试注入；按钮显示可能滞后，动作仍以宿主查找为准。

**运行限制。** 固定模拟 ID 可能属于他人。完整程序开启模拟开关后仍有真实联网路径。普通环境仅运行审核包内独立离线测试。完整客户端的隔离启动条件与失败点见 16.5，禁止把现有模拟行用于真实连接。未来真实测试须另有明确授权和安全的目标注入方式。

### 16.4 实测改动量与正式估算

|相对官方基线|Git 增/删|新增/删除/原位修改|触及|
|---|---:|---:|---:|
|gui_application.cpp|5/0|5/0/0|5|
|main_window.slint|76/36|45/5/31|81|
|mock_directory.h|78/0|78/0/0|78|
|slint_ui_smoke_test.cpp|181/0|181/0/0|181|
|合计|340/36|309/5/31|345|

按第一阶段零上下文 hunk 内配对口径，既有两业务文件触及从 65 增到 86，模拟头文件从 71 增到 78，测试从 94 增到 181。累计触及从 230 增到 345。差值为两次对基线统计的差，不代表 B 单独补丁行数。证据脚本、日志和报告另计。

正式开发情景重新核算时，仅将第 14.2 节 smoke 的 105 行调整到本次已用的 181 行，其他假设不变。客户端参考值 2,748 行，含外部两端 5,938 行。按原敏感性假设约 3,200–10,200 行。测试仍缺跨服、在途撤销、真实联调，模拟代码也不能直接计入产品完成量。此数用于评估范围，不能作为工期、预算承诺或开发批准。

### 16.5 完整客户端隔离启动专项（2026-12-25）

**带兼容补丁的两版均构建通过，均在设备身份初始化时退出。完整主窗交互未执行。** 官方原样基线仍为第 16.1 节的 C2280 构建失败。以下测试使用独立便携副本、--child、空白数据目录和单进程作业。未启动普通安装版，未点击固定模拟 ID。所有证据路径相对于合并审核包的 build/isolated。

|对象|实测结果|证据|
|---|---|---|
|两处兼容补丁及目录改动|便携构建退出 0，50,585,088 字节。最终关闭模拟开关，启动退出 -1|portable-cfg.log、portable-client.log、directory2.log|
|仅两处兼容补丁|同一构建副本撤下目录改动，重新生成界面并链接，50,496,512 字节。启动退出 -1|control-client.log、control2.log。check.log 比对两份归档共 2,064 个文件|
|隔离对照|普通进程可连接回环及本机网卡地址的临时 TCP 监听端口。零网络能力 AppContainer 两次均为 WSA 10060，监听端未收到容器连接|probe3.log、probe3/results.txt。范围仅两条本机 TCP 路径，未测外部网络或抓包|
|私有目录对照|普通进程完成官方私有目录保护、写入、读回。容器可写普通文件，在 EnsureDirectory 内抛出 Cannot open private path，代码 5|acl.cpp 直接链接未改的 common/private_file.cpp。aclhost/results.txt、acl1/results.txt。容器测试退出 0 表示复现预期拒绝|

**失败路径。** 两版均先记录可信设备私有路径打开失败，随后在 GuiApplication::InitializeSettings 因设备身份初始化失败退出（目录版 F:2269，对照版 F:2268）。首次运行时 SettingsManager::LoadIdentitiesLocked 调用 private_file::EnsureDirectory(path.parent_path(), true)。Windows 实现按当前用户 SID 保护目录，并通过 OpenPrivatePath 打开检查。日志无法区分具体哪次打开失败。无目录扩展也能复现，不能据此判断普通桌面启动正常。未放宽用户专属访问控制，未替换身份数据，未更改认证机制。

**证据边界。** 初次开启模拟开关的尝试同样止于初始化。运行日志只保留诊断片段、退出码、配置和日志大小，无原始身份日志和凭据。临时容器清理均返回 0。第 16.2、16.3 节仍属于独立 UI、代码探针和存储测试。完整进程中的空历史手输与卡片对照、密码成功和拒绝、取消、仅查看、保存密码、会话复用与断开、认证后生成历史和在途切换均未验证。

**剩余条件与估算。** 完整窗口验证需要可正常执行用户私有目录保护的隔离桌面，例如断网虚拟机内的空白用户配置。真实远控仍需单独授权。若需调整宿主权限模型或身份流程，应先专项评审。第 16.4 节只统计目录验证，另计两处编译兼容改动，宿主 +6/-4、子模块 +4/-2。隔离脚本和环境调试不计入产品完成量。正式估算维持第 16.4 节范围，当前证据不支持缩小区间或批准开发。
