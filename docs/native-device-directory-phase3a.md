# CrossDesk 3A 体验版与复核记录

2026-12-25，Windows x64。完整客户端已编译、链接和实机启动，等待体验及 Chat 独立审核。接口尚未冻结，未启动正式 Provider 项目。

## 启动与操作

本地目录为 D:\Workspace\crossdesk\build\phase3a。直接运行 Client\Start.cmd，或解压 CrossDesk-3A-client.zip 后双击 Client\Start.cmd。主程序是 Client\crossdesk.exe，模拟进程是 Client\mock_v2.exe。请一起保留 DLL 和辅助程序。无需安装。若已有 CrossDesk 进程，请自行从托盘退出后再运行。关闭主窗会最小化到托盘。测试完通过系统托盘的退出菜单结束。

1. 启动脚本使用官方 --child 入口，保留客户端单实例检查，便携数据与日志存放在该副本下的 data 和 logs。首次出现锁屏服务安装提示选择取消，关闭更新内容，取消新版下载。无需开通服务或改变系统权限。客户端仍会按原生逻辑访问公共信令、公告等服务，并生成新的本机身份。不要分享 data、原始日志或密码截图。
2. 右上角菜单 → 我的设备 → 配对并启用 → 确认。此时由宿主启动独立模拟控制台。无需另开 EXE。选择仅允许读取可限制目录写入。授权不跨启动自动恢复。
3. 登录 → 确认，稍候选择确认账号 → 确认。首次为 A，再次退出并登录为 B。手动切换也可在模拟控制台按 a 或 b，回主窗核对账号。历史记录和我的设备可互切。
4. 更多操作 → 绑定本机。只有在本机九位 ID 已有效注册、信令连接且范围一致时可用。请自行决定是否将当前 ID、服务范围摘要和名称发送给本地模拟进程。也可以直接在模拟控制台按 + 添加纯测试卡片，无需提供本机身份。
5. 卡片右上角 … 可改名、修改分组或解绑。更多操作可新建分组。点击右侧分组按钮在全部、未分组和各组之间循环。选中具体组后可通过更多操作改组名或删除组。删组保留设备。
6. 测试目录中的连接和仅观看会提示仅测试，未连接。严禁把卡片 ID 输入真实手输或桌面墙。原生手输、历史和桌面墙仍为真实客户端入口。无授权不发起任何远控。
7. 模拟控制台单键生效，通常一秒内更新。+ / - 增删测试记录，p 切换写权限，s 暂停或恢复同步，c 令下一次目录写触发版本冲突，o 退出，r 撤权，q 模拟异常退出。撤权后先停用再配对。异常退出会清屏并尝试拉起新进程，模拟内存数据重置，重新登录。主动停用不会重连。模拟器无真实服务，无持久账号或令牌。

## 构建对照

使用已有 Xmake、Slint 1.19.1、nlohmann/json 3.11.3 和 VS 2019 Build Tools 14.29.30133，Release x64，CUDA 关闭。官方 CI 使用 windows-2022。本机未新增工具链、未修改系统环境。Xmake 在现有用户缓存中重建过 libdatachannel。日志按构建调用保留。

|对象|结果和证据|
|---|---|
|本地 master b0d09c5760d74a18d8f7b6ac32c8e3def2c97f0c，MiniRTC 8f9e9651f634db18090217db4cd6aa0cd88ff17d|build/base 原样源码对照。baseline.log 在 MiniRTC WindowsCaptureEncoder 报 MSVC C2280，未链接。源码核对见 base-check.txt、basertc-check.txt|
|当前分支无兼容改动的扩展工作树|modified.log 同类 C2280。该对照在末次 UI 和注册修订前执行。最终正式发现分支的 directory_local.cpp 在 production-final.log 单独编译通过，非完整正式版链接|
|已批准的便携副本 build/isolated/src|仅沿用其中已有的 screen_capturer_win.cpp 与 windows_capture_encoder.cpp 兼容修改。isolated-check.txt 和 isolatedrtc-check.txt 对照已跟踪的源码、资源和构建脚本。工作树采集文件相对 master 无差异，子模块干净。兼容改动均未放入宿主补丁|
|便携构建历程|portable1 包含 Winsock 头顺序问题，已调整为先引入端点头。portable2 首次链接。portable3 链接时找不到 datachannel.lib，随后核实缓存恢复。portable4 的 Slint 尺寸约束冲突已修正。portable5 编译了最终面板与通道。完整实测发现原生登录缓冲区复制导致本机入口被过滤，改用 CurrentRegistration() 后 portable6 重编 gui_application.cpp 并重新链接成功。build.py 记录 15 项输入摘要，apply.log 比对当前工作树与便携副本|
|最终客户端|50,829,824 字节，SHA-256 5CF1D68B68A2D2E65E0DA28508C4DA05349F40AB9AAB71963BFDED995E3F0C25。模拟器 C2BA4D8F4F89F186663CCC1939384D86680409C6F5189CFD942FF5D65C25A8F4。Client-sha256.csv 列出完整文件。无安装包、服务安装程序、正式签名或自动更新|

构建命令均为 xmake b -P . -vy -j 6 crossdesk，在对应副本运行。测试仅在 Windows portable 配置中由构建进程提供 CROSSDESK_DIRECTORY_TEST_HASH，固定同目录模拟映像。普通构建不设该变量。build.py 依赖本机已配置的便携副本和旧兼容修改，不能直接套到干净主线。mock.cmd、fixture.cmd、ipc.cmd、generate.cmd、smoke.cmd 位于 build/phase3a，使用本机已有开发者环境与 build/phase1 的 JSON 头、Slint SDK。先编译 mock，再运行夹具、双进程和 UI 测试。重编 mock 会改变摘要，需要同步重编体验版。不要单独替换交付文件。

## 验收矩阵

|项目|证据与结论|
|---|---|
|协议与异常数据|通过已列样本。ipc.log 对真实头文件运行 JSON 正反例、深度、错误序列、非法 UTF-8、NFC、重复行和额外字段。fixture.log 覆盖幂等、异参、冲突、A→B→A、缩权、同步中、撤权。未做全量 fuzz|
|双进程|ipc.log 通过真实 Windows 消息管道握手、异步登录、同号跨范围、登记、改名、四项组操作、解绑、退出、切号、终止夹具与重连。测试宿主位于 ipc 子目录，不属于交付客户端|
|原生回归|project-final.log、project-final-run.log 和 smoke.log 通过。完整 Slint 主窗的内存回归覆盖按下后切源、手输编辑、历史、仅观看、旧键和重绑。额外宏启用的冒烟测试加载 v2 绑定并与 mock 通信，检查预览拦截、编辑、注册代次变化和禁用。localization/generate.py --check 通过 1473 条与 14 种语言，未逐语种目测|
|完整实例|普通账户，启动未绕过身份或文件保护。使用 Windows UI Automation 调用原生按钮。verification 对应 portable5，client- 前缀截图记录 A/B 切号、筛选、卡片解绑、模拟进程 12044 退出后新进程 16296 恢复未登录、停用和历史。gallery.png 对应停用后打开桌面墙。桌面墙仅验证打开|
|最终实例|final-check 对应 portable6。final- 前缀截图记录绑定入口、确认账号后列表、改名为研发 Écran、创建移动办公、设置成员、筛选、冲突拒写、撤权清屏和解除配对。核对本机绑定弹窗后取消，未将实际本机 ID 发往夹具。完整 UI 截图使用进程级 winit-software 以便窗口截取，125% 缩放。随后同一目录运行 Start.cmd，默认图形后端首帧及信令连接见 runtime.log、launcher.log。测试实例按准确路径与 PID 结束，未验证自然托盘退出和注销清理。未操作遮挡鼠标的 Windows 系统对话框|
|范围与在线|同范围且有注册才读取原生缓存，无新增信令查询或订阅。三个固定示例状态来自测试编译分支。未验证真实跨服务器切换、真实设备缓存命中和 60 秒到期、真实远控认证或连接复用|

原始应用日志仅留在本机各验收副本的 logs 下。审核包用白名单提取启动与连接日志，截图遮挡本机 ID 与密码。不要传播验收副本。Client 是无 data 和 logs 的独立目录。测试窗口没有替换正式安装。未推送、发布、部署或切换 master。

## 变更与主线兼容

host.patch 仅宿主，基于本地 master，15 文件 +2872/−39。六个既有文件 +859/−39，其中主业务两文件 +176/−37。其余九个新增文件 +2013。cumulative.patch 含所有源码和测试夹具，22 文件 +3841/−39。incremental.patch 以本轮开工时含未提交 2C 的代码快照为基线，16 文件 +2706/−27。报告与日志单列，不进入代码差异。三个补丁只选一个。已在独立临时索引执行 git apply --check --cached、应用并比较目标树，未更动用户暂存区。直接应用宿主补丁用 git apply --check host.patch 和 git apply host.patch。

|相对 master 的文件|增/删|必要性与同步关注点|
|---|---:|---|
|gui_application.cpp|23/0|主窗回调、当前注册、原生缓存读取和切服失效。高冲突，升级先核对注册语义和生命周期|
|main_window.slint|153/37|共用卡片、历史分流、管理入口与模态操作。高冲突，检查菜单和仅观看回调|
|catalog.json|362/2|追加 20 个桌面词条和各语言内容。高冲突，重排索引须同步 C++ 和 Slint|
|localization_data.h|40/0|生成资源，冲突时重跑生成器|
|slint_ui_smoke_test.cpp|274/0|禁用态、来源切换、原生 UI 与 v2 联动，关注控件坐标和窗口 API|
|targets.lua|7/0|测试摘要只编入便携目标指定翻译单元，保持正式构建隔离|
|directory.h|32/0|九位 ID 校验、离线回归模型|
|directory_view.h|133/0|主窗绑定契约和内存测试投影，依赖生成的 UI 类型|
|directory_install.h|221/0|安装索引、ACL、签名、清单、文件哈希与测试分离|
|directory_peer.h|60/0|进程、身份、会话和管道名|
|directory_v2.h|207/0|帧、文本、动作、目录的共用编解码与校验|
|directory_session.h|393/0|工作线程、超时、进程生命周期、结果轮询、版本水位|
|directory_local.cpp|452/0|UI 动作、主体确认、分组和卡片映射，升级复核 Slint 生成接口|
|directory_v2_test.cpp|116/0|契约和双进程异常测试|
|directory_v2_vectors.json|399/0|跨实现互测输入|
|mock_v2.cpp、tests/mock_v2_test.cpp|247、36/0|独立控制台和模拟业务断言，仅累计与增量包|
|directory_pipe.h、directory_protocol.h|116、64/0|v1 离线管道与解析器，仅累计包|
|provider.cpp、tests/directory_test.cpp、tests/probe.py|71、179、256/0|历史 v1 离线工具，仅累计包，不作为本轮正式端点|

新增独立文件与主线同名冲突风险较低，语义冲突集中在 Slint 字符串编号、历史卡片的动作映射、窗口生命周期、注册和缓存失效。升级先重新定位接口，再生成语言资源，最后重跑禁用态与双进程矩阵。比较基准为本地 master，不代表联网最新 upstream。

## 待冻结和未通过

- [IPC v2 及发现契约](native-device-directory-v2.md) 与测试向量提交审核。当前一次只接纳一个合格候选，未做多选来源、后台自动启用或跨启动自动登录。配对信任与版本水位在正式路径持久化，写许可每次确认。正式签名链、目录和注册表权限、防替换、降级、轮换与撤销的安装矩阵未实机验证。正式发现和签名复核可能阻塞 UI。未签收生产安全性。
- 模拟器同进程内保存账号和回执，进程重启重置，未实现真实服务 24 小时幂等或独立双端实现互操作。超时或断线只报告未知并重新取目录，尚无手动查询旧 op 的按钮。未完成睡眠恢复强制重验、完整 Unicode 属性验证、所有错误逐码文案和跨重启撤销测试。确认前不得冻结。
- 未获真实远控目标授权。测试版整个模拟来源拦截直连与仅观看，原生交接只在非模拟路径保留。签名正式 Provider、真实信令身份和长期在线状态需另行验收。正式 Provider 项目保持未启动。
