# CrossDesk 3B · Windows x64 体验及独立审核

2026-12-25。状态为待本人体验、待 Chat 独立审核。接口未冻结。正式 Provider 项目未启动。

## 直接体验

解压 CrossDesk-3B-client.zip 至可信、可写的独立目录，普通用户双击 Client/Start.cmd。请先从托盘退出其他 CrossDesk 实例。完整程序 1.7.13 使用官方 --child 入口。首次如提示安装服务、更新或公告，请取消安装和下载、关闭公告。原生客户端会访问现有信令和公告服务，在此副本生成 data、logs 和本机身份，不要分享运行过的目录。关闭主窗默认进托盘，结束请用托盘退出。

1. 历史记录旁点“我的设备”，选择“配对并启用”或“仅允许读取”，确认。登录后约 4 秒可确认账号。等待期间点“取消授权”会作废本次请求，面板底部“取消”仅关闭弹窗。退出登录后再登录切换到下一账号。每次重新启动、重连或撤权后都要重新授权。
2. 左侧按钮切换历史与目录。卡片 … 可改名、设置组、解绑。右侧组按钮循环筛选。更多操作可建组或修改选定组，删组保留设备。绑定本机只在本机注册有效时提供，确认会把真实本机 ID、服务范围摘要和名称交给本地测试进程，体验可取消。
3. 测试控制台单键操作。登录后 a/b 切换账号，+/- 增删示例，p 切换写权限，s 暂停/恢复，c 令下次写冲突，u 令下次成功写先返回未知，可在更多操作查结果。o 注销，r 撤权，q 模拟崩溃。撤权后停用再配对。模拟数据仅在进程内。测试卡片的三类在线状态是固定预览，连接及仅观看已拦截。禁止将模拟 ID 输入手输、历史或桌面墙。
4. 默认已装 A。验证替换时点更多操作 → 停用 → 确认，等控制台退出。把 Provider-B 下的 mock_v2.exe 和 mock_v2.exe.sig 一起复制覆盖 Client 同名文件。无需退出宿主。重新配对可见 CrossDesk TEST · v2，登录后第一张卡片为 Studio B。恢复 A 同理。只换 EXE 会拒绝启动。不要覆盖 crossdesk.exe 或 DLL。

## 结果与证据

|检查|结论与定位|
|---|---|
|完整构建|3A 已配置隔离副本，Windows x64 Release portable、VS 2019 14.29、Slint 1.19.1、Xmake 3.1.3。portable.log 首次完整编译链接，final.log 在过期隔离、退出和提示调整后增量重编并最终链接。A/B 实验开始后未再构建宿主。production.cmd 无测试宏编译 directory_local.cpp 通过，未链接正式签名版。|
|协议及异常|ipc-final.log、fixture.log 覆盖向量、NFC、非法帧、重复、授权取消、目录操作、退出切号、冲突、幂等、崩溃重连。fault/fault.log 为单独密钥及测试进程，验证不兼容、直接恢复旧账号、取消后迟到 ready、100 ms 过期、同版本异内容、撤权、阻塞响应及重连。未穷举 fuzz、180 秒授权或 15 秒写超时。|
|完整实例 A|experiment.log、panel-A、shot-A、shot-panel-cancel、shot-unknown、shot-panel-query、shot-panel-result、shot-group、shot-panel-logout、shot-A-bob、shot-disabled。新建组先返回 unknown，仅发 result 取得回执。退出并登录另一账号。|
|独立替换|同一 run/crossdesk.exe、PID 26420。A 进程 2248 停用退出后先配 B 映像和 A 签名，只有解配入口、没有启动夹具。再装 B 签名，进程 7124，第一张卡片由工作站 A 变为 Studio B。见 shot-panel-mismatch、shot-panel-B、shot-B 及 experiment.log 的三组文件摘要。A/B 来自同一夹具源的两次独立 cl 调用，B 带 DIRECTORY_BUILD_B。证明同一信任根下映像可替换，未证明第三方独立实现或生产签名链可用。|
|完整实例 B|控制台切 Bob 后重新确认，q 后新 PID 6976 回到未登录，登录后 r 撤权清屏。重新配对登录，宿主 26420 与子进程 21440 经托盘退出后 HasExited 均 True。重启同一目录 PID 25168，未自动启用，配对后需登录。重新授权后完成改名、成员设置、未分组筛选与解绑、绑定弹窗取消、历史切换。最后 25168 与 6756 亦正常退出。见 shot-panel-reconnected、shot-panel-revoked、shot-restart、shot-panel-restart、shot-reauthorized、shot-rename、shot-panel-assigned、shot-removed、shot-history。|
|验证方式|Windows UI Automation 和定向窗口交互，截图为 125% winit-software 的实际客户端，遮挡身份和密码，未打包运行数据。experiment.log 保留自动化重试，初次托盘键盘操作等待码 258，随后按菜单项 1001 确认并点击退出，两轮等待码均为 0。HasExited 证明进程结束，未采集退出码和堆泄漏报告。|
|未安装、禁用与原生入口|另用无夹具副本 PID 26360 和最终 Start.cmd 默认图形后端启动，正常首帧、历史切换、无配对选项、托盘退出。见 absent*.log、runtime.log。最终启动脚本去掉了旧的夹具存在性前置判断。smoke-final.log 通过原生手输、历史、仅观看、失效键、切源、编辑、禁用及模拟来源拦截。正式交接复用 connect_requested 与 recent_view_only，未真实发起连接。localization.log 检查 1478 条、14 语言，未逐语种验图。|
|在线|SyncPresenceIds 将已确认且同范围的账号设备与墙设备合并，沿用现有额外 ID 参数。connection_runtime.cpp 的周期订阅和单次探测共用同一列表。presence.log 对原生构帧和缓存做离线断言。未对模拟 ID 发任何联网请求，未用真实账号实测订阅上限、命中率、跨服切换或真机认证。|
|主线和核心|apply.log 在独立临时 Git 索引检查、应用并比较树，同时核对 16 个隔离构建输入。core.log 对比主线已跟踪路径，正式树采集文件与 master 一致，MiniRTC 8f9e9651f634db18090217db4cd6aa0cd88ff17d 干净。隔离目录比工作区仅既有 screen_capturer_win.cpp 与 windows_capture_encoder.cpp 兼容差异，另附 compatibility 供审计，不进正式源码或补丁。|

### SHA-256

|对象|摘要|
|---|---|
|宿主，替换前后和重启后相同|96A7BEE515E56376F2BFD4167975A89D1475A657380D385D0116580B4702459D|
|A|EF235DEFE1288BC1C80E25B68EC605E3E26FC89B597785FC10B8A6EFA073113E|
|B|B5A12952CD4E615A9A65878703079BC07CEFAB4F1CBB00BEDC932DD5F38137EC|
|临时测试公钥|d1882895cff95d2e187a197126341feec4c89df905d5f2f41ca03bfd6e38b664|

测试签名私钥未落盘。已签 A/B 可直接互换，无法用本包为 C 签名。独立持续测试应另设受控测试签名密钥，在首个测试宿主构建时固定公钥，以后只更新 Provider 文件对。生产走安装与 Authenticode 路径。测试版无持久防降级。

## 源码、同步及复现

本地 master b0d09c5760d74a18d8f7b6ac32c8e3def2c97f0c。host.patch 是纯宿主及宿主测试，16 文件 +3185/−49。cumulative.patch 含夹具与旧版离线工具，23 文件 +4182/−49。incremental.patch 从 3A 已核实的源码树 77dc2a7da9d94fe0a7c92c71d7be4ed9ba52403a 起算，14 文件 +449/−118。补丁三选一，文档另列。先 git apply --check，再 git apply。源码包不含兼容改动或子模块内容，按 SUBMODULES.txt 取对应版本。未修改 master、用户暂存区，未提交或推送。当前分支曾包含采集兼容提交，工作树已在 3A 恢复该文件，因此相对 HEAD 仍有差异。

复现用 build/phase3b 内脚本。先 mock.cmd（生成全新密钥和文件对），再 fixture.cmd、ipc.cmd、generate.cmd、smoke.cmd、production.cmd、presence.cmd。故障夹具在 fault 子目录单独运行 fault.cmd。build.py final 从仓库根用 python build/phase3b/build.py final 调用，内部执行 xmake b -P . -vy -j 6 crossdesk。脚本依赖本机 VS 路径、Python cryptography、build/phase1 的 JSON 和 Slint SDK、已有 build/isolated/src 及 Xmake 缓存。不可在原交付目录直接重签或覆盖证据。未重做干净 MSVC 2019 兼容构建。独立审核材料使用日志白名单，不含真实用户数据目录。

### 同步风险

clean.log 记录从本地 master 实际导出文件、在独立目录初始化 verify 分支、执行 git apply --check 和 git apply，并逐一核对 16 个文件与源码包及工作区（统一行尾）。没有在该导出目录重新编译。逐文件行数详见三个 .numstat。

|文件|相对 master 增/删|相对 3A 增/删|
|---|---:|---:|
|gui_application.cpp|43/8|21/9|
|gui_application.h|1/0|1/0|
|localization_data.h|50/0|10/0|
|directory.h|32/0|0/0|
|directory_install.h|240/0|29/10|
|directory_local.cpp|494/0|83/41|
|directory_peer.h|60/0|0/0|
|directory_pipe.h|116/0|0/0|
|directory_protocol.h|64/0|0/0|
|directory_session.h|504/0|146/35|
|directory_v2.h|211/0|7/3|
|directory_view.h|134/0|2/1|
|main_window.slint|155/39|8/8|
|directory_v2_test.cpp|129/0|13/0|
|directory_v2_vectors.json|399/0|0/0|
|slint_ui_smoke_test.cpp|274/0|1/1|
|targets.lua|7/0|0/0|
|mock_v2.cpp|270/0|31/8|
|provider.cpp|71/0|0/0|
|directory_test.cpp|179/0|0/0|
|mock_v2_test.cpp|41/0|5/0|
|probe.py|256/0|0/0|
|catalog.json|452/2|92/2|

以上为累计源码口径，包含测试和历史离线工具。正式宿主范围以 host.numstat 为准。gui_application.cpp/.h 的高风险点为主窗生命周期、注册身份及墙设备订阅集合，主线升级检查两处原生请求调用方。main_window.slint 的风险在卡片复用、控件宽度、事件切源与本地化数字索引。catalog.json 与生成头应一同更新。targets.lua 保持测试宏只作用于 Windows portable 的独立翻译单元。新增目录文件与主线同名冲突概率低，协议、用户态授权和进程清理需重跑双进程与完整 UI。只对本地基准验证，不代表远端最新主线。

## 后续接入和待审项

1. 在独立仓库选用任意支持 Windows 消息管道、严格 JSON 和 Unicode NFC 的语言。先按 [IPC 2.0 候选](native-device-directory-v2.md) 和向量实现 hello/read、授权与取消、撤权、回执，再实现设备操作。独立实现不引用宿主头文件。按需使用独立授权窗口，账号、令牌、数据库和真实服务全部留在 Provider。无需修改宿主。
2. 实现签名资源、安装、宿主发布者核验及原地升级。先在隔离环境验证错误签名、回滚和重装。正式安装目录和注册表保护、证书轮换吊销、真实服务回执原子性与 24 小时幂等、跨重启云端撤权均待验。发现和签名检查已移到后台，进程退出时仍可能等待系统验签或文件操作。若正式环境发现信任、退出阻塞或发现兼容问题，可能需要宿主安全修订。
3. 只有同通道同账号可手动查未知写，跨断线只做重新登录和全量对账。若要求跨重启追查原 op、长期离线使用、多来源并存、动态能力扩展或睡眠后强制交互重验，需要另审宿主及协议。当前规范要求每次重新连接都重新登录，测试夹具未持久化真实凭据。正式服务的登录页面、账号管理和设备数据更新不应要求重编宿主。
4. 等待授权真实设备验证在线订阅和原生远控。未获授权，未验收真实远控、密码、可信设备、跨服和端到端认证。账号权限不能替代原生认证。不据本次结果宣告冻结。
