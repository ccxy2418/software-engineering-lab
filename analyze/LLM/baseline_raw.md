# 大语言模型代码审计（基线版原始记录）

## 1. 审计 Prompt 设计
> 你现在扮演一名资深 C++17 后端安全与软件质量代码审计专家，正在执行《软件分析、测试与修复》实验中的“大语言模型代码缺陷分析”任务。
>
> 请严格按以下审计清单，仔细阅读 `backend/src/` 目录下的全部 5 个源码文件（`db.hpp`、`db.cpp`、`service.hpp`、`service.cpp`、`main.cpp`）：
> 1. 内存与资源安全：Memory Leak (CWE-401)、Double Free (CWE-415)、NULL Pointer Dereference (CWE-476)、未受 RAII 保护的句柄/内存释放、未定义行为（UB）；
> 2. 输入校验与边界异常：整数溢出/截断（CWE-190）、未捕获的标准库异常（如 `std::stoll`/`std::stoi` 越界导致 500，CWE-20/CWE-755）、正则/解析边界问题；
> 3. 业务逻辑与状态机一致性：权限校验漏洞、状态转移遗留脏字段、并发/事务/幂等性边界、资金/库存/凭证生命周期漏洞；
> 4. 工程可维护性与安全细节：接口声明与实现不一致、异常处理与错误码泄漏、跨平台或安全配置隐患。
>
> 输出要求：给出 6 到 8 条最值得关注的潜在缺陷报告（尽量覆盖不同 CWE 类型），每条包含 `编号`、`CWE`、`name`、`File`、`Line`、`At`、`分析理由`。

## 2. 原始审计结果

### DEF-01 (`CWE-401` / `SQLite Handle Leak on Constructor Exception`)
- **File**: `backend/src/db.cpp`
- **Line**: `20`（关联 `backend/src/db.hpp:19`）
- **At**:
  ```cpp
  sqlite3_busy_timeout(handle_, 10000);
  exec("PRAGMA foreign_keys=ON");
  ```
- **理由**：`Db::handle_` 为裸指针 `sqlite3*`。第 13 行 `sqlite3_open` 成功后，第 20 行 `exec("PRAGMA foreign_keys=ON")` 若抛出异常（如数据库损坏或锁超时），C++ 不会调用 `~Db()`，`sqlite3_close(handle_)` 永不执行，导致连接内存和文件句柄泄漏。

### DEF-02 (`CWE-476` / `NULL Pointer Dereference and Unsequenced SQLite Column Extraction`)
- **File**: `backend/src/db.cpp`
- **Line**: `57-58`（关联第 `51` 行）
- **At**:
  ```cpp
  std::string name = sqlite3_column_name(raw, i);
  ...
  row[name] = std::string(reinterpret_cast<const char *>(sqlite3_column_text(raw, i)),
                          sqlite3_column_bytes(raw, i));
  ```
- **理由**：SQLite OOM 时 `sqlite3_column_name` / `sqlite3_column_text` 可返回 `nullptr`，直接构造 `std::string` 触发空指针解引用 UB；且 C++17 函数实参求值顺序未指定，可能先调 `sqlite3_column_bytes` 再调 `sqlite3_column_text`。

### DEF-03 (`CWE-252` / `Unchecked WideCharToMultiByte Causing Empty-String pop_back UB and Non-RAII Leak`)
- **File**: `backend/src/main.cpp`
- **Line**: `31-37`
- **At**:
  ```cpp
  int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
  std::string value(static_cast<size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, value.data(), size, nullptr, nullptr);
  value.pop_back();
  argv.push_back(std::move(value));
  }
  LocalFree(wide);
  ```
- **理由**：未校验 `WideCharToMultiByte` 返回 `0`（失败）的情况，若 `size == 0` 则 `value.pop_back()` 对空串弹出触发 UB；且 `wide` 未用 RAII 封装，循环内抛异常会跳过 `LocalFree(wide)`。

### DEF-04 (`CWE-20` / `Uncaught std::out_of_range on Unbounded Numeric Path Parameter`)
- **File**: `backend/src/service.cpp`
- **Line**: `518-519`（同类见 `301`、`316`、`340` 行）
- **At**:
  ```cpp
  if (std::regex_match(path, match,
                       std::regex("/api/(orders|errands)/([0-9]+)(?:/([a-z-]+))?"))) {
      auto id = std::stoll(match[2]);
  ```
- **理由**：路径正则 `([0-9]+)` 无位数上限，传入 20 位以上数字时 `std::stoll` 抛出 `std::out_of_range`，绕过 `Service::request` 的 `catch (const Error&)` 审计日志并返回 HTTP 500。

### DEF-05 (`CWE-372` / `Stale exception_admin Retained After Exception Resume Causing Admin Lockout`)
- **File**: `backend/src/service.cpp`
- **Line**: `698-699`（关联 `670-672`、`678` 行）
- **At**:
  ```cpp
  db.exec("UPDATE businesses SET state=previous_state WHERE id=?", {id});
  db.exec("UPDATE tasks SET state=previous_state WHERE business_id=?", {id});
  ```
- **理由**：`resolve` 选择 `resume` 后未清空 `exception_admin`，订单后续再次异常时其他管理员调用 `assign-exception` 会因第 678 行校验失败被拒（`409 ASSIGNED`），导致异常锁死在旧管理员名下。

### DEF-06 (`CWE-863` / `Excessive Courier Access to Errand Credentials in Exception and Delivered States`)
- **File**: `backend/src/service.cpp`
- **Line**: `532-535`
- **At**:
  ```cpp
  bool allowed =
      uid == b["owner_id"] ||
      (!terminal(b) && u["qualification"] == "active" && t["courier_id"] == uid) ||
      (u["admin"] == 1 && b["state"] == "exception" && b["exception_admin"] == uid);
  ```
- **理由**：`!terminal(b)` 在 `exception` 和 `delivered` 状态下仍为真，配送员在任务冻结调查期或已送达后仍可读取 `pickup_code` 和 `contact`。

### DEF-07 (`CWE-840` / `Cancellation Decision Default-Reject and Courier Pickup Bypass of Pending Cancel`)
- **File**: `backend/src/service.cpp`
- **Line**: `603-607` 及 `642-643`
- **At**:
  ```cpp
  if (flag(p, "approve"))
      cancel(db, b, reason, now, flag(p, "simulate_refund_failure"));
  else
      db.exec("UPDATE businesses SET cancel_pending=0,cancel_reason=? WHERE id=?",
              {reason, id});
  ```
  ```cpp
  db.exec("UPDATE businesses SET state='delivering',cancel_pending=0 WHERE id=?",
          {id});
  ```
- **理由**：`decide-cancel` 漏传 `approve` 时默认静默驳回；且普通订单配送员调用 `pickup` 未校验 `cancel_pending == 0`，直接清零 `cancel_pending` 并推进状态。

### DEF-08 (`CWE-178` / `Unnormalized String Inputs Bypassing Credential Deduplication and Refund Guard`)
- **File**: `backend/src/service.cpp`
- **Line**: `23-28`（影响 `429-431`、`706-708` 行）
- **At**:
  ```cpp
  auto result = body[name].get<std::string>();
  require(!result.empty() && result.size() <= max && result.find('\0') == std::string::npos, 400,
          "INVALID_FIELD", name + " empty or too long");
  require(result.find_first_not_of(" \t\r\n") != std::string::npos, 400, "INVALID_FIELD",
          name + " must not be blank");
  return result;
  ```
- **理由**：`stringField()` 未做首尾空白裁剪，在 `cabinet`/`pickup_code` 后加空格即可绕过重复凭证与二次发布拦截；`resolve` 中 `responsibility` 传 `"Merchant"` 或 `"merchant "` 可绕过商家责任必退款校验。
