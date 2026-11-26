# 第三方依赖

依赖源码随本项目保存，以便离线编译。请保留原文件中的版权和许可证声明。

| 依赖 | 固定版本 | 官方来源 | 许可证 |
|---|---|---|---|
| cpp-httplib | v0.18.3 | https://github.com/yhirose/cpp-httplib/tree/v0.18.3 | MIT，见 [许可证](./vendor/LICENSE-httplib.txt) |
| nlohmann/json | v3.11.3 | https://github.com/nlohmann/json/tree/v3.11.3 | MIT，见 [许可证](./vendor/LICENSE-json.txt) |
| SQLite amalgamation | 3.49.1 / 3490100 | https://www.sqlite.org/2025/sqlite-amalgamation-3490100.zip | Public domain，声明见 sqlite3.c 文件头 |

这些是本原型固定的构建依赖，并非对最新版本或生产安全状态的声明。正式部署前需要进行依赖升级与安全检查。

Windows BCrypt 与 Winsock 属于目标平台 API；未复制其实现源码。密码 PBKDF2 与令牌随机生成通过系统 BCrypt 调用。

新增 Vue 网页的 npm 依赖、固定版本和许可证另见 [frontend/THIRD_PARTY.md](../frontend/THIRD_PARTY.md)。本轮网页接入未增加 C++ 第三方依赖。
