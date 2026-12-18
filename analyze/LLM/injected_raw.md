# 大语言模型代码审计（主动缺陷植入分支原始记录）

## 审计对象
临时分支 `lab4-defect-injection` 中新增于 `backend/src/db.cpp`（161–183 行）和 `backend/src/service.cpp`（765–805 行）的 6 个函数（4 个主动植入缺陷 + 2 个用于对比误报的安全不变量函数，源码中均不含提示注释）。

## 原始审计结论总览

| # | 函数名 | 文件与行号 | 判定 | CWE 与类型 |
| :--- | :--- | :--- | :--- | :--- |
| 1 | `formatDbDiagnostic` | `backend/src/db.cpp:168` | 存在缺陷 | `CWE-401` Memory Leak（`abortEarly == true` 提前返回未 `free(buf)`） |
| 2 | `resetDbScratchBuffer` | `backend/src/db.cpp:182` | 存在缺陷 | `CWE-415` Double Free（`mode < 0` 时第 180 行与第 182 行二次释放 `tmp`） |
| 3 | `inspectOrderSummaryLength` | `backend/src/service.cpp:773` | 存在缺陷 | `CWE-476` NULL Pointer Dereference（无 `description` 且 `forceInspect == true` 时解引用 `nullptr`） |
| 4 | `classifyFeeTier` | `backend/src/service.cpp:782` | 存在缺陷 | `CWE-125` / `CWE-193` Off-by-one Out-of-bounds Read（`tierIndex == 4` 越界访问 `tiers[4]`） |
| 5 | `computeSafeFallbackFee` | `backend/src/service.cpp:792` | 安全（无缺陷） | `seed & 1` 值域恒为 `{0, 1}`，条件永真，`feePtr` 永不为空 |
| 6 | `computeCorrelatedFee` | `backend/src/service.cpp:802` | 安全（无缺陷） | 两次 `active > 0` 谓词完全等价且 `active` 未被修改，路径敏感安全 |
