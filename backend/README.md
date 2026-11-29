# 校园外卖后端 v0.1

基于 [需求基线](../实验1_241840098_陈昕宇/requirements.md) 和 [实验二报告](../实验2_241840098_陈昕宇/实验报告.md) 的第一版可运行实现。核心使用 C++17；HTTP 使用 cpp-httplib，JSON 使用 nlohmann/json，数据保存在 SQLite。此版本面向 Windows 本机课程演示，默认仅监听 `127.0.0.1`。现已配套 [Vue 网页前端](../frontend/README.md)，可以使用 `--static frontend/dist` 同源托管构建后的页面。

这是一版业务原型，不代表 36 条需求已经全部通过验收。已实现功能、暂定规则和未完成范围见本文末尾。

## 编译和启动

要求 Windows 10/11、MinGW-w64 GCC 14 或兼容 C++17 的编译器，`g++` 在 PATH 中。密码与随机令牌使用 Windows BCrypt，因此当前版本尚不能直接在 Linux 上编译。依赖源码已保存于 [vendor](./vendor)，常规编译无需联网。

在项目根目录的 PowerShell 中执行：

```powershell
powershell -ExecutionPolicy Bypass -File ./backend/build.ps1 -Test
./backend/build/campus_server.exe --db ./backend/build/campus.db --port 8080 --seed
```

保持服务器终端运行，Ctrl+C 停止。数据库会持久化；重启时继续使用相同 `--db` 路径。`--seed` 仅在用户表为空时加入演示账号，不会重置已有业务。

| 演示用户名 | 身份 |
|---|---|
| customer、customer2 | 顾客 |
| merchant | 顾客＋店铺 1 的商家 |
| courier、courier2 | 顾客＋有效配送资格 |
| admin | 顾客＋管理员 |

演示密码统一为 `Demo12345!`。只有显式传入 `--seed` 才创建这些公开演示账号。数据库内保存随机盐和 PBKDF2-HMAC-SHA256 哈希（600000 次），不保存明文密码。登录令牌为操作系统生成的 256 位随机值，数据库仅保存其 SHA-256；有效期 24 小时。此演示服务没有 TLS、登录限流或生产部署配置，请仅用于本机联调。

另提供 [CMakeLists.txt](./CMakeLists.txt)，可用 Ninja 或 Visual Studio 配置。当前机器的 MinGW Make 在含中文路径的构建中异常退出，因此提供直接调用编译器的 [build.ps1](./build.ps1) 作为首选入口。

## 接口约定

- 基址：`http://127.0.0.1:8080`。
- 注册、登录、健康检查之外的接口需要 `Authorization: Bearer <token>`。
- 除注册、登录、退出外，所有 POST 必须附带 `Idempotency-Key`，最多 128 字符。每个用户的键全局唯一，不同操作也不能复用。
- 同键、同路径、同请求体返回首次成功结果；同键不同内容返回 409。失败请求回滚，可以修正原因后重试。重放返回的是原始操作结果；要查看最新状态应重新 GET 详情。
- 请求与响应均为 JSON。成功为 `{"data": ...}`，失败为 `{"error":{"code":"...","message":"..."}}`。
- 所有金额都是整数“分”，例如 `1800` 表示 18 元；数量也是整数，拒绝小数与字符串数字。
- 所有时间为 UTC Unix 秒。接口状态值见下文。
- 输入字符串长度按 UTF-8 字节限制。默认请求体上限 256 KiB。

### 一次普通下单

在另一个 PowerShell 窗口执行：

```powershell
$base = 'http://127.0.0.1:8080'
$login = Invoke-RestMethod "$base/api/auth/login" -Method Post -ContentType 'application/json' -Body '{"username":"customer","password":"Demo12345!"}'
$h = @{Authorization="Bearer $($login.data.token)"; 'Idempotency-Key'=[guid]::NewGuid().ToString()}
Invoke-RestMethod "$base/api/dishes?store_id=1" -Headers $h
$body = '{"store_id":1,"area_id":1,"address":"North dormitory 101","expected_delivery_fee":200,"items":[{"dish_id":1,"quantity":1,"expected_price":1800}]}'
$order = Invoke-RestMethod "$base/api/orders" -Method Post -Headers $h -ContentType 'application/json' -Body $body
$h['Idempotency-Key'] = [guid]::NewGuid().ToString()
Invoke-RestMethod "$base/api/orders/$($order.data.id)/pay" -Method Post -Headers $h -ContentType 'application/json' -Body '{}'
```

然后分别登录商家、配送员操作 `accept → claim → ready → pickup → deliver`，最后由原顾客调用 `complete`。`claim` 和 `ready` 可以互换顺序，但 `pickup` 必须在 `ready` 之后。

### 完整接口索引

`{id}` 均指业务单编号，不是配送任务编号。普通订单和柜代送使用不同路径，但业务编号在数据库中全局唯一。

| 方法与路径 | 请求字段／说明 |
|---|---|
| GET `/health` | 健康检查 |
| POST `/api/auth/register` | `username,password`；只能注册顾客，不能指定管理员身份 |
| POST `/api/auth/login` | `username,password`；返回令牌 |
| POST `/api/auth/logout` | 撤销当前令牌 |
| GET `/api/me` | 当前身份、配送资格 |
| GET `/api/areas` | 有效配送区域 |
| GET `/api/stores` | 店铺与营业状态 |
| POST `/api/stores/{id}` | 商家修改 `name,open,delivery_fee`，字段可选；`open` 是布尔值 |
| GET `/api/dishes` | 查询参数 `store_id,keyword,category,price_min,price_max,on_sale,open,offset`；每页 20 条，查询布尔条件取 0/1 |
| POST `/api/dishes` | 商家新增：`store_id,name,category,price,stock,on_sale`；`on_sale` 可选 |
| POST `/api/dishes/{id}` | 本店商家更新 `name,category,price,stock,on_sale`，字段可选 |
| GET `/api/cart` | 本人购物车，按店铺排序 |
| POST `/api/cart` | `dish_id,quantity`；数量 0 表示删除，正整数表示设置数量 |
| POST `/api/qualification/apply` | 无额外字段，原顾客身份保留 |
| POST `/api/admin/users/{id}/qualification` | 管理员审核：`state` 为 `active/rejected/disabled` |
| POST `/api/admin/areas` | 管理员新增区域：`name` |
| POST `/api/orders` | 上述下单示例；提交当前价格和配送费以确认报价 |
| POST `/api/errands` | `cabinet,pickup_code,contact,description,area_id,address,fee,meal_in_cabinet:true`；模拟支付与发布原子完成 |
| GET `/api/orders`、`/api/errands` | 本人、本人店铺、本人承接或管理员范围；可按 `state` 过滤，最多 100 条 |
| GET `/api/orders/{id}`、`/api/errands/{id}` | 业务详情、任务、支付、退款、结算；不会附带取餐码和完整联系方式 |
| GET `/api/errands/{id}/credentials` | 独立鉴权后返回取餐码、联系方式与资料生成时间 |
| GET `/api/tasks/hall` | 有效配送员；只返回可领任务摘要；支持 `cabinet,area_id,fee_min,fee_max,kind`，最多 100 条 |
| GET `/api/tasks/mine` | 本人承接任务，最多 100 条 |
| GET `/api/admin/logs` | 管理员查询最近 200 条未到期日志 |
| GET `/api/admin/summary` | 分普通订单／柜代送汇总数量、实付、成功退款、结算和净收 |

下列操作均为 POST，路径为 `/api/orders/{id}/{动作}` 或 `/api/errands/{id}/{动作}`：

| 动作 | 操作者与请求体 |
|---|---|
| `pay` | 普通订单顾客；可用 `simulate_failure:true` 演示失败 |
| `accept`、`ready` | 普通订单所属商家；请求体 `{}` |
| `reject` | 普通订单所属商家；`reason`，仅待接单允许 |
| `claim` | 有效配送员；`{}`，不得自接本人业务 |
| `pickup`、`deliver` | 当前有效配送员；`{}` |
| `complete` | 原顾客／发布者；`{}` |
| `cancel` | 原顾客／发布者；`reason`，必要时只创建申请 |
| `decide-cancel` | 普通订单商家／柜代送承接人；`approve:true/false,reason` |
| `exception` | 当前承接人或管理员；`reason` |
| `assign-exception` | 管理员领取异常处理权限；`{}` |
| `resolve` | 已领取该异常的管理员；`decision:refund/no_refund/resume,reason,responsibility`；柜代送不支持 resume |
| `retry-refund` | 管理员重试失败退款；可用 `simulate_failure:true` 保持失败 |

取消、拒单、批准取消和异常结案可传 `simulate_refund_failure:true` 演示退款失败；业务仍取消，管理员可按同一退款记录重试。柜代送创建可传 `simulate_payment_failure:true`，发布完全回滚。这些是课程演示的模拟故障开关，不是真实支付网关。

## 状态、数据与事务

普通订单：`pending_payment → pending_accept → preparing → ready → delivering → delivered → completed`；另有 `cancelled,exception`。商家接单时将 `made=1`，从此取消不恢复可售库存。

柜代送：本版 POST 创建同时模拟付款并发布，成功后 `waiting_claim → claimed → delivering → delivered → completed`；另有 `cancelled,exception`。失败不保留待发布草稿。

配送任务：`waiting_claim → claimed → delivering → delivered → completed`；另有 `cancelled,exception`。普通订单制作中可先领取任务，订单状态保持 `preparing`。

- 每次业务请求使用独立数据库连接及 `BEGIN IMMEDIATE` 事务，SQLite WAL 模式，写锁等待上限 10 秒。此原型为保证一致性将业务读请求也串行纳入事务；HTTP 工作线程池为 8 线程。它适合本机演示，不宣称高吞吐或已经达到 REQ-029。
- 所有 SQL 参数使用绑定，不拼接用户输入。库存条件更新、任务唯一约束、付款／退款／结算业务主键与持久化幂等记录共同约束重复操作。
- 请求提交成功后再返回响应；已提交但响应丢失时，相同键可找回结果。
- 请求幂等表只保存请求内容的 SHA-256 指纹和不含取餐秘密的操作结果；不保存取餐码原请求。
- 已取消与已完成为终态，退款状态可以后续更新。全额退款与柜代送结算互斥，模拟金额不含外部餐费。
- 定时扫描每 30 秒执行；业务请求前也扫描，且付款／商家接单／抢单时再次校验截止时间。10 分钟、5 分钟和 30 分钟分别从创建、付款和发布时起算。
- 取餐资料和日志满 7 天拒绝读取并清理；未结束的柜代送转入异常。账户、订单、支付退款与结算记录保留。此版本将联系方式与取餐码一起清理。
- 日志记录操作路径、业务关键状态变化、操作者和时间；拒绝操作在业务事务回滚后另行记录。不会将请求正文、密码或取餐码写入日志。

## 验证

```powershell
# 完整构建并执行 C++ 业务测试
powershell -ExecutionPolicy Bypass -File ./backend/build.ps1 -Test
# 已构建时直接重跑
./backend/build/campus_tests.exe
# 真正启动 HTTP 服务，自动验证并关闭测试进程
powershell -ExecutionPolicy Bypass -File ./backend/tests/http_smoke.ps1
```

[业务测试](./tests/service_test.cpp) 使用独立随机测试数据库，覆盖两条完整流程、权限、价格变更、幂等、并发抢单、最后一份库存、数据库失败回滚、服务重建后的重试、超时、失败退款重试、异常结算和资料过期。时钟从 C++ 构造函数注入，HTTP 不开放改时间接口。HTTP 测试使用独立端口 18081 和临时数据库，不修改演示数据。

本机验证结果（2026-11-06，Windows／MinGW-w64 GCC 14.2.0）：44 项 C++ 业务检查通过；真实 HTTP 健康检查、登录、创建订单、幂等重试、付款、未登录拒绝和组合查询通过。数据库路径包含中文的场景已通过 HTTP 启动测试。上述结果不替代需求中规定的完整验收。

## 本版范围与待完善项

已经实现了两条业务正常流程，以及基础账号与配送资格、店铺菜品、购物车、价格快照、库存事务、取消审批、模拟付款退款结算、共享配送、超时、取餐码鉴权、资料到期、基础日志和分类汇总。

以下部分尚未完成，不能宣称已满足相应需求：

1. **REQ-036 照片上传**：尚未提供上传、解码验证、受控原图与文件清理。传入 `photo` 字段明确返回 501，不会假装保存。
2. **REQ-025/028 换码重新发布与跨账号疑似重复审核**：目前拒绝检测到的重复凭证；已披露凭证后的同发布者同柜点异常／取消重发采取保守阻止，没有管理员核实换码后放行接口。跨账号审核工单、清理后的重复风险识别需要完善，不能当作完整防重机制。
3. **REQ-018/019 复杂查询**：目前只有基础筛选和总汇总，尚缺完整日期／金额／日志多条件过滤、所有列表分页及导出。
4. **REQ-001/002 管理配置**：没有商家入驻、店铺创建、管理员账号初始化向导与区域停用接口，演示数据通过 `--seed` 创建。
5. **REQ-008/019 失败记录**：模拟付款失败不产生有效付款且保持原状态，但尚未单独保存每一次失败支付尝试；失败登录与未知端点审计也未完整覆盖。
6. **REQ-027/030 权限验收**：已加入服务端归属与角色校验及重点越权测试，但还没有全部接口的完整权限矩阵验收报告。已配套 Vue 前端；开发通过 Vite 代理、演示通过同源托管访问 API，没有开放跨域访问。
7. **REQ-029/031/032 正式验收**：未做规定的 1000 菜品、20 并发性能验收，未逐一注入所有资金步骤的中断，未做 5 人易用性测试。
8. 取消争议与异常改派尚未提供专门工作流；普通配送收入没有新增结算规则；柜代送只按已确认规则结算。

**暂定实现规则，需要后续讨论确认**：普通订单配送费为每店固定费用（演示店 2 元，可由商家修改）；库存上限校验包含未制作订单的可退库存占用，以避免手工补库存至 1000 后取消产生超上限库存；取餐凭证接口按明确的合法主体读取，已终结任务的原承接人不能再访问凭证。

## 文件布局

- [src/main.cpp](./src/main.cpp)：HTTP 入口、错误响应、线程池和后台扫描。
- [src/service.cpp](./src/service.cpp)：权限、状态、业务事务和超时规则。
- [src/db.cpp](./src/db.cpp)：SQLite RAII 封装、建表、密码与随机令牌、演示数据。
- [tests](./tests)：C++ 业务集成测试与 PowerShell HTTP 冒烟测试。
- [THIRD_PARTY.md](./THIRD_PARTY.md)：依赖版本、来源与许可证说明。

后续可以按现有服务边界把业务类拆成 OrderService、ErrandService、DeliveryService 和 PaymentService，并补充 OpenAPI 文件供网页前端联调；本版优先把流程和事务行为落实为可运行程序。
