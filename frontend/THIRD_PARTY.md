# 网页依赖

依赖由 npm 安装，精确版本与完整性值保存在 [package-lock.json](./package-lock.json)，重现环境请使用 `npm ci`。

| 包 | 本次锁定版本 | 用途 | 官方来源 / 许可证 |
|---|---|---|---|
| Vue | 3.5.45 | 页面与响应式状态 | https://github.com/vuejs/core / MIT |
| Vue Router | 4.6.4 | Hash 路由与导航守卫 | https://github.com/vuejs/router / MIT |
| Element Plus | 2.14.8 | 表单、表格、对话框等组件 | https://github.com/element-plus/element-plus / MIT |
| @element-plus/icons-vue | 2.3.2 | 界面图标 | https://github.com/element-plus/element-plus-icons / MIT |
| Vite | 7.3.7 | 开发代理与构建 | https://github.com/vitejs/vite / MIT |
| @vitejs/plugin-vue | 6.0.10 | Vue SFC 编译 | https://github.com/vitejs/vite-plugin-vue / MIT |
| @playwright/test | 1.65.0 | 真实浏览器自动化测试 | https://github.com/microsoft/playwright / Apache-2.0 |

完整许可证随各包保存在 node_modules 中。网页使用系统字体，没有远程字体或图片依赖；首页插画由 CSS 绘制，未引用外部照片。后端依赖见 [backend/THIRD_PARTY.md](../backend/THIRD_PARTY.md)。
