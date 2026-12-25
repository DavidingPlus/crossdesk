# 原生设备目录 · 2C 正式宿主接口与安装机制设计

2026-12-25 ｜ Windows 普通交互桌面 ｜ **提案，待 Chat 独立审核**

按本次审核结论，[2A、2B](native-device-directory-phase2.md) 的 Windows 离线 PoC 已通过，沿用独立 Provider、通用宿主和主窗直连。[前期研究](native-device-directory-research.md) 第 12–14 节的隔离边界继续有效。协议、时限、安装条件和行数预算均为拟议值，未实现、未冻结。完整客户端和真实远控仍未验收。

**建议审核的取舍**。保留 v1 供离线回归，另开互不降级的 v2。第一版只配对一个来源，按账号返回有界全量，允许跨服浏览，仅同服可连接。账号管理交给 Provider，CrossDesk 只展示固定动作。首版被动读取原生在线缓存，未订阅设备可能一直未知。正式自动启动限受保护目录内已签名的程序。若要求全量实时在线、无管理员便携安装自动启动或同一 OS 用户下强隔离，需另审范围。

## 1. 从现状到正式接口

|已核对的 PoC|正式缺口和处理|
|---|---|
|[directory.h](../apps/desktop/src/gui/features/devices/directory.h) 的 Poll 只有空指针或不可变快照，行只有一个组名|保留不可变发布，补齐状态、权限、稳定键、租约、组表与命令结果。来源不可用、未登录和登录后零设备分开|
|[directory_protocol.h](../apps/desktop/src/gui/features/devices/directory_protocol.h) 固定七元数组、public、ASCII、16 KiB、64 行、模拟三态|旧解析器严格拒绝新增字段。新主版本独立编解码，禁止把 v1 标签推断成主体或把旧状态带入正式卡片|
|[directory_pipe.h](../apps/desktop/src/gui/features/devices/directory_pipe.h) 宿主开管道，50 ms UI 轮询、250 ms 请求、2 s 失效，断开清水位|保留单请求、完整消息、进程核验，改由可取消工作线程执行双向收发。区分本地存活、远端同步和授权有效期|
|[directory_local.cpp](../apps/desktop/src/gui/features/devices/directory_local.cpp) 读取环境路径，不启动程序，只在公共服投影|正式产品不读此变量。安装发现、配对、进程校验和服务范围均独立建模|
|[directory_view.h](../apps/desktop/src/gui/features/devices/directory_view.h) 用窗口递增行键防止同槽换号，手动开页，按组名循环|保留按下到释放的复核，推广到菜单、确认和延迟结果。已登录首次自动开页，提供固定管理菜单，名称不作主键|

宿主内部只需四项职责。`Read()` 返回最新不可变状态和本地代次，`Submit(intent, guard)` 有界入队，`Drain()` 在 UI 线程消费最新状态与未消费的终态，`Close()` 使代次失效并取消工作。一个窗口一个绑定，换绑先 Close。工作线程不持有窗口、Slint 模型或应用裸指针。快照可合并，撤销、换号和写结果不可被覆盖，队列满拒绝新写，不能丢失失效事件继续工作。宿主实现本地展示、许可和验证，Provider 实现账号会话、服务同步、访问控制和事务。无 DLL 插件、脚本、任意 RPC 或 Provider 指定的 UI。

## 2. IPC v2.0 线契约

### 2.1 通道与帧

- 冻结测试协议 `CD1 <序号>` 和 `CrossDesk.Directory.v1.<PID>`，仅离线夹具使用。正式管道 `\\.\pipe\CrossDesk.Directory.v2.<十进制宿主PID>.<随机实例号>`，实例号为 128 位系统随机数的小写 hex。宿主服务端、Provider 客户端。每次建立新管道，先按第 6 节验进程，再交换 hello。旧端连接失败提示版本不兼容，禁止自动尝试 v1。
- 一次写一条消息，UTF-8 无 BOM、无尾随内容。请求 ≤ 8 KiB，响应 ≤ 256 KiB，数组嵌套最多 6 层。只允许下列定长数组、限定列表、字符串、布尔和规定整数。拒绝对象、浮点、负数、越界、重复集合项、半包、超限、额外字段及未请求的消息。读取前限长，解析中限深，校验整批才替换。工作线程使用可取消的重叠 I/O，不能沿用 v1 的 128 字节出站缓冲假设。
- 宿主唯一发请求，Provider 每次恰好回复一帧。请求 `[2,minor,sid,seq,method,args]`，响应 `[2,minor,sid,seq,code,data]`。sid 为每次握手新生成的 128 位 hex，seq 为从 1 起严格递增的正整数。所有计数和时间采用 0 至 2^53−1 的 JSON 整数，耗尽时停用对应序列，禁止回绕。一次最多一个在途帧，拒绝错序、迟到串线和额外响应。sid 和实例号仅用于关联。
- 首帧 minor=0，`hello [minMinor,maxMinor,providerId,installId,caps]`，成功数据 `[chosenMinor,providerId,installId,caps]`。2.0 只支持 [0,0]。选双方及已签安装声明交集中的最高次版，校验回显身份和能力交集，后续固定选定版本。能力字符串集合最多 16 项，必需 `read`，可选 `session,enroll,unbind,rename,groups`，未知可选项忽略，未协商不调用。当前有效能力还须与配对许可、主体权限和本机条件取交集。次版只能协商扩展，变更已有位置或含义升主版。空交集回 `incompatible` 后关闭。
- 本地响应限 2 s，普通 `read` 每 1 s 一次，待处理时每 500 ms 查询结果，仍至少每 2 s 一次 read，超过 4 s 无有效 read 清屏。Provider 立即答本地状态，网络或浏览器任务不得阻塞管道。协议错误、进程退出或超时直接失效，重连重新握手。写入可能已送达，按 2.4 处理。

### 2.2 数据查询

`read []` 总返回 `ok [state,epoch,subject,label,revision,freshMs,rights,groups,rows]`。完整对象一次发布，禁止跨版拼接。

|字段|规则|
|---|---|
|state|`signed_out / authorizing / syncing / ready / revoked / unavailable / too_large`。仅 ready 能返回主体和目录。其他状态 subject、label 为空串，revision、freshMs 为 0，三个列表为空。epoch 始终正，通道内单调不减|
|subject、epoch|subject 是 Provider 为稳定的租户和账号组合分配的不透明键。label 只显示。身份变更、退出、撤销、重新授权须递增 epoch，即便再次登录同一账号。不得同代换主体|
|revision、freshMs|ready 时 revision 正数，按主体永久递增，覆盖名称、成员、登记、顺序和权限变化。freshMs 为最近一次服务确认所剩毫秒，1…45000，详见第 4 节|
|rights|服务授予主体的能力集合，按 2.0 能力词表编码，不代表服务端最终许可。已登录的退出始终可本地执行。只读来源可以外部登录|
|groups|最多 64 个 `[gid,name]`，允许空组。gid 和规范化名称分别唯一，顺序即展示顺序|
|rows|最多 128 个 `[rid,scope,id,name,platform,gids,registeredAt,review]`。rid 唯一，(scope,id) 唯一，id 为九位 ASCII 数字字符串，保留前导零。platform 限 windows/linux/macos/android/ios/unknown。gids 最多 16 个已存在的不同 gid。registeredAt 为 UTC Unix 秒，review 为是否待复核的布尔值。无 online、密码、地址指令或连接参数|

providerId 为 1–64 位小写 ASCII 反向域名式标识，限定字母数字、点和连字符，不允许空段。installId、subject、gid、rid、op 均为 32 位小写 hex，删除后不得重新分配对象键。scope 见第 4 节。集合按键升序编码，展示列表保留顺序。超出任一容量须返回 too_large 并引导去 Provider 管理，禁止静默截断、分页假全量或用旧列表代替。写前服务检查结果可表示性。大目录分页另立能力。

例为合法空设备、一个空组的已登录响应，数值和身份仅用于离线对照。

```json
[2,0,"11111111111111111111111111111111",2,"ok",["ready",1,"22222222222222222222222222222222","小林",7,30000,["groups","rename"],[["33333333333333333333333333333333","办公室"]],[]]]
```


### 2.3 固定动作与发起权

`act [op,epoch,subject,expectedRevision,verb,payload]`。op 是每次明确意图新生成的随机操作号。除登录外取最近 ready 的上下文。宿主保存点击时上下文，不能用确认时的新版本替换。服务从会话确定主体，校验对象归属、权限和预期版本，拒绝跨租户、跨账号、跨记录操作。下表的外部操作指用户在 Provider 或其网站直接管理自己的目录，不能反向向宿主下命令。

|verb / payload|CrossDesk 原生入口|Provider 或浏览器的职责与边界|
|---|---|---|
|`login []`，session|未登录菜单，subject 为空、版本 0、epoch 取 signed_out。切号先退出再登录|也可独立登录。Provider 打开自己的可信站点、处理认证、回调和账号选择。宿主只看状态，首次见到或变更主体须本地确认后展示，不接收 URL、授权码或令牌|
|`logout []`，session|账号菜单，先本地锁定，使用冻结的旧上下文发送退出。版本变化不能挡住同一会话退出|外部也可退出或撤销。Provider 停同步、清本地凭据并申请注销该授权。不得按旧请求注销新会话|
|`enroll [scope,id,name]`，enroll|**只能在目标机原生 UI 发起和确认**，ID 和范围由宿主现取，不允许手填、远程选择或静默登记|服务在本账号内去重，首次生成新 rid、登记时间，默认无组。已存在返回 already_exists，不自动覆盖。外部不能让宿主代确认|
|`unbind [rid]`，unbind|任一已授权端卡片二次确认，展示账号、范围和完整 ID|也可在外部明确确认。原子删除记录和成员关系，禁用该登记续报，保留删除版本，旧请求不能复活。再登记须回目标机|
|`rename [rid,name]`，rename|卡片编辑云名称|也可外部操作。仅改目录显示名，保留 rid、本地别名和远端主机名|
|`group.create [name]`、`group.rename [gid,name]`、`group.delete [gid]`，groups|筛选器旁新建，组菜单改名或确认删除|也可外部操作。改名保留 gid，删组原子移除关系，保留设备|
|`group.set [rid,gids]`，groups|卡片多选后一次提交完整目标集合，空数组清组|外部同语义，允许不同服务的设备共组。全部和未分组为本地派生项，不能写入|
|无 IPC 动作|**启用、配对、变更许可、解除配对、同意披露本机 ID、连接和仅查看**均须本机原生交互|禁止提供 connect、输入密码、静默授权、远程执行、改服或设置可信设备接口。已有手输、近期及其他官方入口保持原行为|

登录不自动登记。登记要求普通交互桌面，非托管前端、非服务进程、允许 ID、非切服、HasRegistration、signal_connected_、有效 client_id_，且注册代次和服务与打开确认框时一致。确认前和入队前复查，任一不可证即拒绝。仅发确认所列字段。此流程只承诺本机用户确认的个人目录声明，服务无法仅凭 IPC 证明产权、物理机唯一性或信令密钥持有。不得全局抢占 ID、透露其他账号或改变 Join。ID 更换后旧记录不自动迁移，能确定关联时标为待复核，不能从离线推断解绑。

### 2.4 完成、冲突与未知结果

- `act` 同步完成答 `ok [op,committedRevision]`，会话操作版本为 0。异步答 `accepted [op]`，最多一个普通操作未决。`result [op]` 沿用同一成功结构，处理中 `pending [op]`。退出有优先权，停止普通轮询，不能等待浏览器。授权中取消由 Provider 关闭流程，宿主可立即禁用并锁定，迟到授权不能自行打开目录。
- 失败统一 `code` 加 `[]`。`invalid / forbidden / unsupported / not_found / already_exists / conflict / too_large` 均未提交，按固定本地文案展示。conflict 重取全量，旧弹窗作废，须重新确认。`unauthorized / revoked` 清状态并锁定。`busy / unavailable` 仅在确定尚未受理时使用。`unknown` 表示无法确定结果。未知响应码按协议错误断开。不得透传服务端文本。
- 目录写由服务按来源、主体、op 原子保存写入与结果，重复同参返回原结果，异参拒绝，检查幂等先于版本比较。结果至少保留 24 h，查询须同一安装及原授权上下文，退出只允许查询本次注销回执。过期或无法关联答 unknown。不可把新 sid 当原账号凭据。登录超时 180 s，普通写等待 15 s 后提示未确认，停止自动轮询并允许查结果。超时、断线、换号不表示回滚。重连仅在验证原上下文后查结果，无凭据或宿主重启丢失 op 时先对账，不自动重发或排离线队列。
- 成功后主动 read，目录写须见同主体 revision ≥ 已提交版本才显示最新状态，不在 UI 乐观改行。例，甲乙都读到 7，甲解绑提交为 8，乙改组携带 7，服务返回 conflict。乙刷新后无此 rid，即便同 ID 后来重新登记也不能套用旧编辑。

## 3. 主窗与文本

|位置|交互与复用|
|---|---|
|未配对|普通 Windows 主窗现有设置入口附近增一个固定「设备目录」管理项，按需发现。无来源不增加卡片区按钮、轮询或进程。不占用远控密码区、DeskHub 和全局状态栏|
|来源已启用|沿用 [主窗](../apps/desktop/src/gui/ui/main_window.slint) 926–938、2125–2202 的来源切换和 WorkbenchButton。未登录显示登录，授权中提示去浏览器，加载、空列表、失联、权限撤销和版本不兼容分别显示 WorkbenchNotice。失效立即回历史，管理入口仍可重试或解除配对|
|已登录|首次确认主体或启动恢复成功时自动打开一次，用户已手动切回历史、正在输入或有弹窗时不抢焦点。标题行展示账号、GroupFilter 和固定更多菜单，窄窗把登记、新建组、切号、退出放入菜单。来源名与账号分开，长名省略并可查看全文|
|卡片|沿用 RecentConnection、DeviceCardBadge、RecentActionButton 和提示框，完整九位 ID 始终可核对，异服明确标注并禁两种连接。仅在目录模式给 GalleryMenuButton 单独的改名、分组、解绑列表，关闭电源子菜单及旧索引处理，保留历史菜单。禁止调用历史删除、写密码、断开和唤醒回调|
|编辑与确认|单一静态 Slint 面板复用 RoundedLineEdit、WorkbenchButton 和 DeviceGroupDialog。GroupFilter 与 DeviceGroupDialog 有按名称回调，使用弹窗冻结的唯一名称到 gid 映射，切版即关。建组与设成员分步确认，禁用一次保存隐式创建并改组。删除、解绑、退出明确说明影响范围。Esc 取消、回车只提交一次，失败恢复焦点。无权限隐藏写项，待决禁重复提交|

保留 v1 窗口行键不复用及耗尽停发规则。指针按下、键盘选中或打开菜单时冻结窗口代次、sid、epoch、subject、revision、服务代次、行键、rid、scope 和 ID。释放或确认时先消费失效事件、复读租约和当前范围，再查可见映射。切源、换组、换版、删行、重绑或同号换人均丢弃旧动作，取消提示、菜单和草稿。连接另拒本机、无本机身份和非主窗，保留 `connect_requested / recent_view_only → ConnectFromUi` 的原生参数和仅查看语义。目录不接触保存密码，已连复用仍归原生路径。

**名称规则**。label、设备名、组名分别限 NFC 后 128、192、96 个 UTF-8 字节，非空。输入和服务写入先严格解码再 NFC，接收端要求已规范化。拒绝非法序列、孤立代理项、转义后的 NUL、C0/C1、行段分隔符、双向控制符、首尾 Unicode 空白及全不可见名称。允许中文、组合音标、自然 RTL、emoji 和合法连接序列。协议测试固定 Unicode 版本及属性样本，Windows 拟用 [NormalizeString](https://learn.microsoft.com/en-us/windows/win32/api/winnls/nf-winnls-normalizestring) 校验，规范化失败拒绝。按 NFC 字节区分大小写，组名同主体唯一，设备可同名。仅作纯文本，名称与 ID 分控件布局，系统组按索引区分，禁止用省略串回写。例，`研发👩‍💻` 可用，分解的 e 加重音写入前合成 é，与已有 é 组冲突。超限提示修改，禁止按字节截短。

**资源**。移除 PoC 的我的设备、返回历史、全部分组、暂无设备和未知等硬编码。先查已有词条，复用 UiStrings 与 GalleryStrings，新增词条仅追加到 [catalog.json](../localization/catalog.json) 的 strings、platforms.desktop 和 slint，按当前 14 语种补齐。运行 [generate.py](../localization/generate.py) 后经 ApplyMainWindowStrings 自动更新，检查生成索引、占位符及其他平台零差异。Provider 自理网页和自身窗口翻译，协议不传本地化 UI。测试 640×472、125%/200%、长德文、简繁日、阿拉伯语和希伯来语、缺字与键盘导航。


## 4. 服务、账号和撤销边界

**服务身份**。宿主从 [GetSignalServerSettings](../apps/desktop/src/config_center/signal_server_settings.h) 取活动模式与有效端点，复用 [HistoryServerEndpoint](../libs/controller/include/history_server_endpoint.h) 的端口优先级、主机大小写、尾点、IPv6 和区分大小写的 target。拒绝 invalid/、空主机、无效端口和带凭据或敏感查询参数的路由。拟定 scope 为 `public/` 或 `self/` 后接对规范端点 UTF-8 字节所算 SHA-256 的 64 位小写 hex。模式也必须比较。仅宿主计算，Provider 仅校验格式和按原值分区。摘要减少直接披露，可被猜测，不证明服务器或设备身份。展示当前服务的本机名称，异服显示模式及摘要短码并可查看完整值，匹配只用全值。仅确认登记时发送本机 scope 与 ID。

不能仅依赖公共服空 Key、历史目录变化或九位 ID。相同地址的公私服、不同端口及不同路由独立，同号可共存。同一端点后端换租户或 ID 回收无法自动辨别，须用户复核。`ApplySettingsFromConfig` 在 changed_history 条件外作废旧范围，绑定时及每次操作再核对实际注册的端点、registration_generation_、切服状态和 ID。变化即递增窗口服务代次，关旧菜单、清状态、重投影。异服仅可管理云记录，不可连接、探测或自动切服。IP-only、注册来源不明时禁登记和目录直连。

**同步与水位**。Provider 初次或恢复时须在线验证主体并取一致全量，变更通知触发重取，至少每 30 s 核版本和授权。通知链中断进入 syncing，重新确认前禁用。freshMs 只能来自有效服务确认，Provider 用单调时间扣减，重复本地读取、浏览器活跃和在线徽标不得续期。宿主从发出 read 的单调时间加 freshMs 计算最晚到期，睡眠恢复强制重验。不同于 IPC 失联，服务静默撤销在诚实实现下仍有检测窗口，45 s 是最后一次服务确认后的本地上限，不能约束恶意 Provider。

按配对身份和 subject 存最高 revision 及规范化内容摘要（固定数组顺序、紧凑 UTF-8 JSON、非 ASCII 不转义，排除 sid、seq、epoch、freshMs 和本地在线状态）。同版异内容或回退拒绝，重连、重启和 A→B→A 不重置。主体版本须覆盖授权能力原值，rights 传服务权限，宿主另与协商能力取交集，避免升级造成同版误判。损坏、写失败或服务恢复导致版本倒退时锁定并提示重新核验，不能自动删水位。主动解除配对删除该配对水位，再配对从可信全量重新建立，告知连续性已中断。宿主不持久化原始账号名、行、令牌或目录副本。

|事件|宿主立即执行|来源与后续边界|
|---|---|---|
|A 换 B、外部换号|先失效旧代次，清账号、筛选、行、编辑、提示、待发动作，B 确认前不投影。即便名称、版本和 ID 相同也不能复用|Provider 取消 A 同步并清旧授权，浏览器可能仍登录，须明确选择并核对 B。已交服务的 A 写入可能完成，不得把回执当 B 的更新|
|退出、授权撤销、权限缩减|退出先清屏并持久写禁止自动恢复标记，再尽力通知旧会话。撤销同样锁定。缩权立即撤旧动作，按新版本重建|Provider 终止刷新并清凭据，远端失败显示“本机已停用，远端撤销未确认”。断线仍可本地停用。只有明确重新授权并确认主体后可解锁，不能因下一帧 ready 自解锁|
|失联、禁用、销毁|关通道、取消 I/O、释放进程句柄，隔离迟到事件。临时失联清目录后可重连，禁用须显式再开|关闭窗口和停用不等于注销。没有可靠本地存储时禁止自动恢复，若退出标志写失败须告警下次启动可能恢复，提示从 Provider 撤销|
|解绑或退出时已有连接动作|尚未交接的点击作废，已交 ConnectFromUi 的探测、认证草稿、重连和活动会话由原窗口取消或断开|账号退出、解除配对、删除云记录均不撤销原生远控信任，不删本地历史、密码、缩略图、DeskHub 或其他来源会话。相同 OS 用户切号后仍可能复用这些数据|

## 5. 在线徽标的含义

1. 仅同服、有效注册且信令已连时读取 [DevicePresenceCache::GetOnline](../apps/desktop/src/gui/runtime/device_presence_cache.h)。[PeerEventHandler](../apps/desktop/src/gui/runtime/peer_event_handler.cpp) 的 CurrentRegistration 和 presence / presence_update 路径写缓存。时间起点是本机收到并 SetOnline 的 steady_clock 时刻，非设备自报时间。未命中、断开、满 60 s、范围不明或异服一律未知。禁止用 IsOnline 把未知折成离线。
2. [HandleConnectionStatusChange](../apps/desktop/src/gui/runtime/connection_runtime.cpp) 在已有历史与墙订阅上常规 30 s 刷新，最短重试间隔 1 s。目录可见时每秒重读，切服或断线立即清徽标。缓存按 ID 存储，切换后若不能确认原生清缓存已发生，至少隔离旧值 60 s 并等待新注册有效，无法确认来源继续未知。现有 API 不给出更新时间，提示“信令缓存，60 秒内有效”，不编造最后在线时间。状态刷新不变更目录 revision 或行键。
3. 本版**不把陌生目录 ID 发给信令端**，不改 SyncGallery、订阅集合、探测队列或缓存。仅在目录出现的设备可能长期未知，仍可由用户按原流程尝试连接。若要求主动覆盖，另审用户同意、可见同服 ID 与原订阅去重并集、退订、限流和旧服兼容。不得逐行主动探测。
4. v2 无 Provider 在线字段，多出字段拒帧。即使来源标记已登记、原生显示在线或已有账号授权，也不能授权远控、免密、绕过确认或代表已连接。离线提示不替换原生连接判断。状态不回传 Provider。

## 6. Windows 安装、发现与生命周期

**建议以受保护的机器安装配合逐用户启用**。Provider 自带独立签名安装器，由用户自行获取和安装。安装可能需要管理员授权，CrossDesk 与 Provider 运行阶段均不提权。没有可信签名链或普通权限安装条件不满足时保持关闭。PoC 的环境路径比较只能限制期望位置，不能证明发布者、文件未变或用户已授权。

1. **发现**。安装器在 Program Files 的专属目录写版本化文件，在固定 64 位 `HKLM\Software\CrossDesk\DirectoryProviders\<providerId>` 登记 installId 和当前版本绝对 EXE 路径。仅管理页打开和已配对启动时读取，最多枚举 16 个候选。同 ID 冲突拒选。不扫描 PATH、下载目录、用户注册表、工作目录或网络路径。注册表仅作索引。签名 EXE 内嵌只读清单 ≤ 8 KiB，固定字段 manifestVersion=1、providerId、displayName、正整数 build、协议范围、caps。按数据读取，不加载执行。installId 由安装器首次生成，原地升级保留，重装换新。
2. **核验**。验证注册项、最终本地路径和各级目录 ACL，拒绝普通用户可替换文件、重解析跳转、相对路径及不受控依赖。使用 [WinVerifyTrust](https://learn.microsoft.com/en-us/windows/win32/api/wintrust/nf-wintrust-winverifytrust) 按 Authenticode 策略校验，仅返回零通过，检查签名链、时间、吊销和实际签名者公钥指纹，无法确认则不启动。核对内嵌声明与索引。首次显示可核对的发布者、指纹、路径、版本和权限，不把有效签名等同于官方推荐。保持文件句柄限制替换，启动后复核实际映像文件标识与签名，变更即拒绝握手。
3. **用户配对**。用户从主窗选一个候选，确认允许读取目录、可选写能力、披露本机 ID 的逐次确认规则及是否随主窗启动，默认不自启。以 OS 用户、providerId、installId、签名者公钥指纹、受保护安装根绑定，记录许可、最高接受 build 和锁定状态。Provider 首次收到连接也验证宿主 PID、登录 SID、终端会话及受信发行签名，独立界面显示宿主身份并请求用户允许，允许前不发账号信息。无可核验正式宿主签名时只做隔离测试，发行身份和轮换政策仍待确认。配对不授予账号权限。
4. **启动**。显式启用或已批准自启时，先建唯一管道，按 [CreateProcessW](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessw) 指定完整应用路径、受控工作目录与最小环境，不经 shell，不继承句柄，参数只含固定开关、宿主 PID 和实例号。普通同完整性级别交互进程，一宿主一子进程，不接任意已运行实例。保留子进程句柄，核对管道客户端 PID 等于所启动且仍存活的进程。双方核对服务端或客户端实际 PID、会话、登录 SID、映像和配对记录。使用首实例、本机消息模式、[登录 SID DACL](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights) 和最低所需管道权限，客户端不允许服务端模拟。首次配对交互在 hello 前独立等待，最长 120 s，常规启动 10 s，失败清理重试入口。
5. **停止和移除**。仅异常掉线按 1、2、4 s 各重试一次，稳定 60 s 后重置预算。明确拒绝、签名异常、撤销和版本不兼容不自动重试。宿主退出关闭管道，子进程观察 EOF 或宿主句柄结束，停止本次任务并自行退出，不按进程名杀进程。解除配对立即禁止再启动、清本地许可并提示撤销 Provider 侧授权。卸载由独立安装器撤销注册、清程序文件，用户凭据由 Provider 明示处理。缺失时标为不可用，不寻找同名替代。
6. **独立升级**。Provider 安装器验证新包，旁路写新版本目录，等待旧实例释放再切换注册指针，旧连接不得热换二进制。下次启动重验，签名键、安装根、安装 ID 和来源相同、build 不降、同 build 文件摘要不变、协议兼容且不扩权方可沿用配对。新权限默认关闭，确认后才开放。换键、迁址或重装须重配，已吊销签名禁止放行。切换前验证失败保留原指针，握手失败不提升版本水位，可恢复仍受信且不低于已接受 build 的旧版本。接受后不静默降级，修复版须以更高 build 重新签发。CrossDesk 更新器不下载、不替换 Provider。

**威胁边界**。宿主私有记录按用户保护、原子写入，Provider 凭据独立用系统存储，例如用户范围 [DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata)。日志只记阶段、错误码和匿名计数，不记帧、ID、账户、令牌或浏览器参数。上述检查降低误接、跨登录访问和路径替换风险。同一用户下恶意代码仍可能读写用户状态、操纵 UI、干扰进程或回滚记录，合法签名的恶意来源也能谎报目录。不能承诺防同用户攻击、强制远端撤销或绝对防回滚。强隔离需独立 OS 边界，超出本次设计。


## 7. Provider 独立 Git 仓库

建议仓库名 `crossdesk-directory-provider`，版本、依赖锁、许可证审查、漏洞响应、签名和发布节奏独立。宿主只接受协议，不引入子模块、源码链接、生成头、构建路径或 Provider SDK。

|归属|拆分动作与验收|
|---|---|
|Provider 仓 `spec/`|收录经审核的线协议、错误表、清单格式和版本化 JSON 正反例。按协议标签发布只含文档及数据的归档和摘要。宿主仓保存评审过的固定副本或等价测试向量，人工对齐版本，构建不下载另一仓|
|Provider 仓 `src/`、`tests/`|提取 [provider.cpp](../examples/directory-provider/provider.cpp) 作为 v1 离线夹具，去掉 build/phase1 依赖。v2 自行实现 Win32 进程验证、帧处理和模拟账号适配。自写最小假宿主，覆盖错误 PID、换号、并发写冲突、断线、清理、版本矩阵。模拟 ID 只在隔离测试进程使用|
|宿主仓|[directory_test.cpp](../examples/directory-provider/tests/directory_test.cpp) 引入宿主管道头，[probe.py](../examples/directory-provider/tests/probe.py) 提取真实 GUI 片段，均不搬入 Provider。保留 2B 源码及测试在原离线审核归档，v2 用宿主专属测试和假 Provider 替代，不把旧 examples 编入生产或正式补丁|
|Provider 仓 `CMakeLists.txt / CMakePresets.json / packaging/`|Windows SDK、C++20、固定版本和校验值的 nlohmann/json，使用自身依赖清单。脚本构建签名资源、安装器、版本清单和校验和。账号服务将来仅经公开服务接口接入，不随宿主发布|

拟定独立 CI 在没有 CrossDesk、MiniRTC、Slint、Xmake 及其缓存的干净 Windows runner 上，仅检出 Provider，按锁定依赖执行 `cmake --preset win-x64`、`cmake --build --preset win-x64`、`ctest --preset win-x64`。核查编译包含路径、链接和运行时依赖。测试版不持有正式签名凭据，发行流水线隔离签名并在干净虚机安装、配对、升级、卸载。另设可选互操作作业，仅消费已构建的对端二进制，验证当前/上一兼容次版及不兼容拒绝，不让任一仓编译依赖另一仓。上述命令为未来仓库契约，本轮未建仓、移动文件或发布。

## 8. 官方主线改动预算

### 8.1 统计基准

本地 `master=b0d09c57`，功能分支 `HEAD=76d231c8`，审核对象包含尚未提交的 2A、2B 工作树。`git diff --numstat master` 加未跟踪的五个 directory 文件实际行数，排除报告、examples、离线证据及兼容补丁。现有两处业务文件 +79/−36、冒烟 +215/−0、新宿主 359 行，合计 **8 文件 +653/−36**。screen_capturer_win.cpp 对 HEAD 的反向差异相对 master 为零，不能算作目录成本。前期研究第 14 节含账号服务和主动订阅，本表不沿用其总数。

下表为物理增删行，替换一行计 +1/−1。第二列是 PoC 对 master 实测，第三列为**在 PoC 上继续实施**的规划中值。路径 G = `apps/desktop/src/gui`，D = `G/features/devices`，T = `apps/desktop/tests`。风险括号为 `git log master -100 --no-merges --name-only` 中触及该路径的提交数，不代表冲突概率。

### 8.2 既有官方文件，预计 6 个

|文件|已改 +/−|还需 +/−|必要性与冲突位置|
|---|---:|---:|---|
|`G/application/gui_application.cpp`|4/0|52/4|高（37）。替换 BindMainCallbacks 的 public 布尔回调，提供最少的当前范围、注册代次、本机 ID 和只读在线查询。ApplySettingsFromConfig 提前失效，SlintUi 管理绑定寿命。禁止把账号事务写进 Tick|
|`G/ui/main_window.slint`|75/36|130/25|高（8）。主菜单约 2899、来源与模型 926、标题 2125、卡片 2237、状态 2312、菜单 2362、仅查看 2480 和提示 2728。固定动作、焦点、模态互斥、历史隔离必须在共享窗口分流|
|`localization/catalog.json`|0/0|792/2|高（19）。暂按新增 44 条，每条 14 翻译加对象两行、平台和 Slint 各一行，另有尾逗号调整。最终以词条复用和生成差异为准|
|`G/assets/localization/localization_data.h`|0/0|88/0|高（17）。44 条翻译行和 44 个 Slint 索引，由脚本重建，不手并生成物|
|`T/slint_ui_smoke_test.cpp`|215/0|108/12|中（1）。扩展 VerifyDirectory，复用真窗按键、语言、禁用态和历史回归。坐标、焦点与生成 API 易变|
|`apps/desktop/xmake/targets.lua`|0/0|38/0|中（6）。新增独立测试目标与 Windows 条件系统库，核对 Wintrust、Crypt32、Normaliz 等的传递链接。797 已收录 devices/*.cpp，无需重复列源|

既有文件还需 **+1,208/−43**，其中原有业务代码 **+182/−29**，资源 **+880/−2**，测试及构建 **+146/−12**。资源估算按两处尾逗号替换预留删除行，新增量已取整。主线最需保护的是回调和卡片语义。

### 8.3 相对官方新增文件，预计 12 个

|文件|已改 +/−|还需 +/−|必要性与冲突风险|
|---|---:|---:|---|
|`D/directory.h`|32/0|45/6|低。补全来源状态、快照、对象键、动作与守卫|
|`D/directory_view.h`|124/0|95/16|中。投影、选组、旧动作校验和在线增量，跟随 Slint 生成接口|
|`D/directory_pipe.h`|116/0|155/71|中。改可取消消息 I/O、进程绑定和超时，依赖现有 Windows 句柄助手|
|`D/directory_protocol.h`|64/0|175/37|低。严格 v2 帧、协商、响应和动作编解码，跨仓协议偏差风险高|
|`D/directory_local.cpp`|23/0|110/20|中。替换环境变量入口，接入工作线程、重连、停止及非 Windows 空实现|
|`D/directory_session.cpp`|0/0|155/0|低。代次、水位、租约、队列与结果状态机，独立于窗口|
|`D/directory_identity.cpp`|0/0|190/0|中。服务范围、Unicode 校验、配对记录与恢复锁，跟随端点及私有文件约定|
|`D/directory_install_win.cpp`|0/0|265/0|中。只读发现、ACL、签名、受控启动、版本检查。安全评审和平台差异是最大估算不确定项|
|`G/ui/directory_panel.slint`|0/0|155/0|低。固定来源详情、确认和名称编辑，复用已有控件，入口文件直接 import|
|`T/directory_contract_test.cpp`|0/0|235/0|低。协议样本、名称、冲突、过期、跨重启和异服测试|
|`T/directory_ipc_test.cpp`|0/0|235/0|低。双进程夹具、断连、超限、迟到回包及取消|
|`T/directory_install_test.cpp`|0/0|180/0|低。发现、替换、拒配、降级及撤销测试，真实签名另需虚机|

新增文件还需 **+1,995/−150**。两表总增量 **18 文件 +3,203/−193，净增 3,010 行**。按上述假设相对 master 最终净增 **3,627 行**，其中原有业务文件净增 196 行。分段增删不能直接当最终 numstat，PoC 中间行会被再次替换。以实现和测试增量预留约 ±30% 的规划误差，资源按每多一条约再加 20 行单列。未计独立 Provider、安装器、服务端、签名基础设施、额外平台与文档。若签名策略需新平台库或扩大核心接口，应重新估算。

### 8.4 合并策略与零改动范围

- 本地缓存 `origin/master=8b8eedda`，`git rev-list --left-right --count master...origin/master` 为 3/0。缓存落后 3 个提交，未联网刷新。两基线间上述六文件仅 gui_application.cpp 有变化，涉及光标、显示恢复和 SlintUi 邻近成员。不能据此保证未来 PR 自动合并。升级前重取目标基线，逐段比对上述绑定、菜单动作序号、窗口寿命、语言索引和构建通配。
- 先按主线重放通用模型与测试，再接 Windows 发现、管道和安装验证，最后接固定 UI 和翻译。冲突时保留官方新卡片及历史行为，只重新应用目录分支。重跑生成器并检查其他平台输出，禁用态检查卡片区基线，新增管理菜单按明确差异验收。完整跑双端协议矩阵后才讨论合并。
- 预算为零的有 MiniRTC、信令服务器和消息、认证、采集、传输、连接运行时、DevicePresenceCache、密码和可信设备存储、历史、DeskHub、官方安装器与更新器。沿用现有 GalleryStrings 字符串向量、GroupFilter 和 DeviceGroupDialog，故不改 ui_localization.h、crossdesk_ui.slint 和共享控件。若无法从绑定读到可信注册范围，先禁登记和直连并提交审核，禁止改核心补洞。

## 9. 后续实施和验收门槛

|顺序|审核后拟做|通过条件|
|---|---|---|
|1 契约|冻结版本和测试向量，分别实现假两端|v1 隔离，次版交集与拒绝、未知能力、超限、非法 UTF-8、NFC、重复键、同版异内容、A→B→A 和重启回退均有正反例|
|2 生命周期|独立仓干净构建，Windows 虚机测试安装、配对、升级和卸载|错签、签名不可确认、同名替换、不同 SID/会话、提升权限、抢管道、重装、降级、扩权和宿主异常退出均按策略处理。无信任条件不得签收生产启动|
|3 原生交互|假服务驱动全动作、分组与失败注入|同号换服、组改名、按下期间换号、注销断线重启、操作提交后丢回执、撤销、缓存 59/60 s、未知仍走原入口。检查无目录订阅、无历史污染、无凭据出站。回归手输、近期、已连、仅查看、墙与多语言|
|4 完整客户端|另行构建、链接和普通用户实际运行，双端联调|未安装和故障降级、真实窗口销毁、历史落盘与系统凭据策略、浏览器登录和服务撤销分别留证。若需账号服务，先单独批准其范围|
|5 真实远控|仅对获授权的真实设备复核，严禁固定模拟 ID 联网|原生认证、错误密码、拒绝、重试、取消、仅查看、会话复用、切服及退出时已交接动作符合第 4 节。离线替身不能替代这一项|

**停止点**。请 Chat 优先裁定 v2 容量和时限、跨服可见但同服直连、个人登记证明上限、仅用既有在线缓存、机器安装及双方签名要求、同用户隔离边界和改动预算。本阶段仅交设计，不进入上述实施步骤。
