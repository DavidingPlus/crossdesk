# Windows 设备目录 IPC 2.0 · 3B 冻结候选

本页是独立实现基准。[向量](../apps/desktop/tests/directory_v2_vectors.json) 是单帧编解码样例，不能按文件顺序回放成登录流程。签名安装、真实服务和发布信任尚未验收。未冻结。

## 配对和进程

普通交互式 Windows 主窗按需发现。正式入口只枚举 64 位 HKLM\Software\CrossDesk\DirectoryProviders 下至多 16 个子键。每个键名为 providerId，1–64 字节，限小写 ASCII 字母、数字、点、连字符，点分段非空。REG_SZ InstallId 是首次安装生成的 128 位小写十六进制标识，原地升级保留，重装更换。REG_SZ Executable 指向 `Program Files\CrossDesk Directory Providers\<providerId>\<build>\provider.exe`。路径固定、本地磁盘，禁止各层重解析点、可替换权限和硬链接。签名映像 RCDATA 201 是 ≤8192 字节的 UTF-8 JSON 数组。

~~~json
[1,"org.example.directory","Example",7,2,0,["enroll","groups","read","rename","session","unbind"]]
~~~

字段依次为清单版本、来源、展示名、正 build、主版本、次版本、能力。宿主以数据形式读取资源，用 WinVerifyTrust 验证双方 Authenticode，取签名者公钥 SHA-256 指纹。签名者、来源、安装号、根目录相同，build 不降，同 build 摘要一致才允许沿用配对。首次握手成功后保存接受水位。当前仅接受唯一合格候选，每次启动都须用户显式授权，允许只读或声明范围内的写操作，登录与退出属于会话管理。禁用关闭通道，解除配对另清本地配对文件。两者均不注销云账号，不清原生历史或可信设备。安装、启动器升级、吊销、用户凭据处置属于独立 Provider 的职责。

宿主先建本地首实例消息管道，再以绝对路径 CreateProcessW 启动，参数为 `--directory-v2 <hostPID> <instance>`。子进程只能连接 `\\.\pipe\CrossDesk.Directory.v2.<hostPID>.<instance>`，主机 PID 为十进制，instance 是每次新生成的 32 位小写 hex。双方核验实际 PID、同登录 SID、同终端会话、普通完整性和映像。子进程须限制模拟级别，先核验宿主签名与授权、必要时由独立窗口请求允许，再完成连接，EOF 后退出。宿主不接收任意已运行实例。安装器必须保护注册表、依赖库与版本目录。不得把摘要、PID 或 sid 当作账号认证。

测试便携分支与正式信任完全分离。仅在编译时为 Windows portable 的 directory_local.cpp 定义 CROSSDESK_DIRECTORY_TEST_HASH，值是临时测试公钥的 SHA-256 小写 hex。宿主只认同目录 mock_v2.exe 及 mock_v2.exe.sig，使用 --directory-test，providerId 为 test.crossdesk.mock，installId 为 32 个 a。签名文件恰 540 字节，依次为 283 字节 BCRYPT_RSAPUBLIC_BLOB（2048 位、公钥指数 65537）、一位 ASCII build 1–9、256 字节 RSA PKCS#1 v1.5 SHA-256 签名。签名原文是 ASCII 的 build、冒号、EXE 小写 SHA-256，三者直接拼接。公钥摘要和签名均须匹配。先停用，换入完整文件对，再重新发现、配对。测试分支允许在有效签名版本间往返，无持久防降级。未保护测试目录依赖库，务必在自有可信目录解压。整个模拟来源禁止连接、仅观看及在线订阅，示例 ID 不得用于联网。

## 线格式

一次写一帧。严格 UTF-8，无 BOM，首尾必须为方括号，最多六层，宿主发 ≤8192 字节、收 ≤262144 字节。只允许数组、字符串、布尔和 0 至 9007199254740991 的无符号十进制整数。禁止对象、浮点、负数、尾随内容和额外字段。集合按 UTF-8 字节严格升序，展示列表保序。下列 hex 键一律 32 位小写，摘要 64 位小写。计数耗尽关闭通道。

请求 [2,0,sid,seq,method,args]。响应 [2,0,sid,seq,code,data]。每条通道一个随机 sid，自 1 严格递增 seq，单在途，只有宿主发起。响应限 2 秒，协议错误失效，异常中断按 1、2、4 秒重连，稳定 60 秒重置预算。每次重连重新握手和核对主体，不重放写请求。

|方法|args|应答|
|---|---|---|
|hello|[0,0,providerId,installId,caps]|ok [0,providerId,installId,caps]，必需 read 和 session，能力至多 16，取双方、清单、用户及主体授权交集。不兼容返回 incompatible [] 并断开|
|read|[]|ok [state,epoch,subject,label,revision,freshMs,rights,groups,rows]|
|act|[op,epoch,subject,expectedRevision,verb,payload]|ok [op,committedRevision] 或 accepted [op]|
|cancel|[loginOp]|ok [loginOp] 或 unknown []，只取消当前通道的待授权登录|
|result|[op]|pending [op]、ok [op,committedRevision] 或错误|

state 只允许 signed_out、authorizing、syncing、ready、revoked、unavailable、too_large。epoch 始终正且不回退，换号、注销、撤权和重授递增。非 ready 的主体与展示名为空串，版本和时限为 0，后三项为空数组。ready 时 subject 是租户与账号的不透明 hex 键，revision 按主体持久递增，包含权限与顺序。freshMs 为最近服务确认剩余的 1–45000 毫秒，轮询不可续期。宿主从请求发出时计时，最多再展示 4 秒，每秒请求一次。对 [subject,label,revision,rights,groups,rows] 的紧凑 UTF-8 JSON 算 SHA-256，同版异内容、回退均拒绝。正式水位由 private_file 保存在用户缓存目录下 directory-v2/pair.json，不存原始行或令牌。

groups 最多 64 个 [gid,name]，组键和 NFC 名各自唯一。rows 最多 128 个 [rid,scope,id,name,platform,gids,registeredAt,review]，rid 和 (scope,id) 各自唯一。gid 和 rid 为不可重用 hex 键。id 恰九位 ASCII 数字，保留前导零。platform 只允许 windows、linux、macos、android、ios、unknown。gids 至多 16 个有效组键。时间为 UTC Unix 秒，review 布尔。超限整批报 too_large。禁止在线状态、密码、授权码、URL、命令、远控参数进入目录帧。

scope 是 public/ 或 self/ 拼接 有效信令端点的 UTF-8 SHA-256。宿主校验当前注册代次、实际端点、服务模式及 ID，拒绝带 @、?、# 的地址。仅用户确认绑定本机时发当前 scope、ID。异服、待复核、本机、身份不明确均不交给连接入口。连接沿用 connect_requested 或 recent_view_only，后续完全由原生认证处理。正式版在用户确认账号后将当前服务范围、非本机且免复核的全部 ID 合入原生历史和桌面墙订阅，过滤分组不改变集合。展示只读原生缓存，切换注册隔离 60 秒，切号、撤权、过期或停用时撤下目录贡献，历史或墙本来订阅的设备仍保留。缓存未命中、超龄 60 秒或断线显示未知。模拟预览在测试编译分支标为 [TEST]，不得据此推断真实在线。

名称严格解码、写前 NFC，收包须为 NFC。label、设备、组分别限 128、192、96 UTF-8 字节，禁止空串、首尾 Unicode 空白、C0/C1、双向控制与行段分隔符。允许组合重音、自然 RTL 与 emoji。当前使用 Windows NLS，隐形字符检查为显式列表，完整 Unicode 属性覆盖和跨版本一致性待核。

## 动作和结果

|verb|payload|能力及前提|
|---|---|---|
|login|[]|session，signed_out，空主体和版本 0，切号先退出|
|logout|[]|session，按原会话处理，版本竞争不能注销新主体|
|enroll|[scope,id,name]|enroll，仅本机确认，禁止手填远端 ID|
|unbind|[rid]|unbind，二次确认，连同成员关系删除|
|rename|[rid,name]|rename，仅目录名称|
|group.create|[name]|groups，独立建组|
|group.rename|[gid,name]|groups，保留 gid|
|group.delete|[gid]|groups，删除成员关系，保留设备|
|group.set|[rid,gids]|groups，完整替换，空集合清组|

每次意图新随机 op。服务基于自己的授权校验对象和版本，按来源、主体、op 幂等，先查回执再比较版本，异参拒绝。目录写成功返回更高版本，重新读取达到该版本的快照才显示。会话成功版本为 0。每 500 ms 查未决结果，登录 180 秒、普通写 15 秒。超时按未知结果对账。正式服务须原子保留回执至少 24 小时，跨会话查询必须验证原授权。模拟进程仅内存保存。

失败统一空数组。invalid、forbidden、unsupported、not_found、already_exists、conflict、too_large、busy、unavailable 均不得已提交。conflict 重新读全量并废弃旧编辑。unauthorized、revoked 立即锁定。unknown 不代表回滚。未知码断开。禁止服务器提供任意 UI 或错误文案。部分错误合并为本地保存失败。

## 实现必读

- 版本固定 2.0，hello 的前两位是可接受次版本最小值和最大值，当前都为 0。sid 为 32 位小写 hex，独立于启动 instance。首帧 seq=1，后续加一。响应须完整回显四项帧头，data 必为数组。服务只答请求，禁止主动推送。管道为双向消息模式，每次 ReadFile 接收完整消息，超长、半帧、粘连、重复、乱序或未知码均终止。进程启动后正式版连接限 120 秒，测试版 10 秒。子进程工作目录为 EXE 所在目录，环境只提供 SystemRoot 与 WINDIR。利用系统已知目录定位用户数据，避免依赖 PATH。
- caps、rights、gids 是有序无重复集合。能力名为 1–64 字节字符串。正式实现至少声明并协商 read、session。hello 发出清单能力，用户只读选择由宿主本地限制写入口。ready 的 rights 至少有 read，目录写须同时有对应清单、协商、用户和 rights 权限。session 由握手控制，必须允许安全退出。未识别能力不产生操作入口。新增可选行为须双方显式协商，不给固定帧追加字段。改变现有字段、语义或必需方法须另协商版本。3A 试验件缺少 cancel 与新授权语义，不能当作兼容版本发布。禁止回退 v1。
- 登录会话只对当前管道有效。启动、重连、重启从 signed_out 开始，禁止自动发 ready。用户明确登录后，act 可直接 ok 或 accepted。未完成时 read 为 authorizing 且 epoch 不变。返回成功回执时递增 epoch，再在下次 read 返回 ready 或 syncing；首次 ready 后还需宿主用户确认才展示、订阅和允许操作。切换主体（包括 A→B→A）必须递增 epoch 并重新确认。失去授权发 revoked 或 unauthorized，撤下数据、关闭通道，重新配对登录。退出、取消、断管、重启均不得凭持久凭据自动复活原会话。Provider 可自行管理长期凭据，必须独立校验服务端失效和注销。失效期间绝不续签旧快照。
- cancel 使用原登录 op，清除登录意图并作废后续回调。成功后下一次 read 必为 signed_out。若已完成或无法判定则返回 unknown，宿主锁定并断开。先清本地展示，管道 EOF 同样取消该通道授权，迟到成功无效。关闭面板只隐藏，等待授权时使用“取消授权”。logout 提交立即清本地状态，异步退出仅查询结果，成功后 read 必为新 epoch 的 signed_out，失败保留锁定。停用和解除配对均关闭本地会话，后者还删除配对水位。两者均不等同于服务端撤销。
- 目录变更、权限变化、切号和撤权由下一次全量 read 同步，禁止增量合并。非 ready 清空设备和编辑上下文。读超时或过期即失效。按主体保留版本水位，摘要比较对象是解析后的数组，序列化为无空格无换行 JSON，非 ASCII 原样 UTF-8，标准 JSON 转义，不转义斜杠。不得重排列表。用户确认期间新版本到达须重新选择编辑对象。
- 写回执未知或 15 秒仍 pending 时，宿主在同一通道、epoch、主体中保留原操作标识，显示“查询操作结果”，暂停新写。按钮只发 result，不重放 act。查询成功回报原提交版本，允许随后快照已经更高。若仍 unknown 可再次查。退出、主体变化、失去 ready 或断线后不跨会话查询，由用户重新登录核对全量状态。登录超时关闭会话，断线后的执行结果不作成功或失败推断。进程结束先关管道，约 800 ms 后仍未退出会终止宿主创建的该进程，业务持久性不得依赖退出回调。
- invalid 表示参数或重复 op 不一致，forbidden 表示无权，unsupported 表示未实现，not_found 表示对象不存在，already_exists 表示重复，too_large 表示超限，busy 与 unavailable 表示繁忙与不可用。读正常状态一律 ok 包装，读失权也可回 unauthorized 或 revoked 加空数组。只对传输故障自动重连，协议不兼容、签名异常、授权失效需人工重新启用。
- scope 应当原样持久化和回传。若需独立生成，去除 wss/https 方案头，ASCII 主机小写去末尾一点，IPv6 按 Windows inet_ntop 压缩并带方括号，拼接冒号、有效十进制端口、区分大小写的路径。根路径 / 视为空，显式端口优先。例 WSS://Example.org.:443/ 的散列输入为 example.org:443。公共服务用 public/，自建用 self/。scope 和 ID 只标识路由，账号绑定不授予远控权限。
- 名称空白集合按码点为 0020、00A0、1680、2000–200A、202F、205F、3000。禁 0000–001F、007F–009F、061C、200E–200F、2028–202E、2066–206F。至少一个字符在空白及 00AD、FEFF、034F、3164、200B–200D、2060–206F、FE00–FE0F、E0000–E0FFF 之外。名称上限按 NFC 后 UTF-8 字节计，比较区分大小写。
- 正式升级应先停用，安装到新的签名版本目录，最后切换注册表指针，保留旧版直到旧进程退出。签名公钥、来源或安装号变更须解除配对再确认。签名有效不能替代 Provider 自身的宿主发布者授权策略。生产必须另验安装目录及注册表 ACL、签名链和吊销、依赖加载、凭据保护与升级回滚。

### 最小取消交换示例

以下仅列 method/args 与 code/data，调用方按上表补帧头，op 为示例，不能在真实请求中复用。

~~~json
["read",[]]
["ok",["signed_out",1,"","",0,0,[],[],[]]]
["act",["0123456789abcdef0123456789abcdef",1,"",0,"login",[]]]
["accepted",["0123456789abcdef0123456789abcdef"]]
["cancel",["0123456789abcdef0123456789abcdef"]]
["ok",["0123456789abcdef0123456789abcdef"]]
["read",[]]
["ok",["signed_out",2,"","",0,0,[],[],[]]]
~~~
