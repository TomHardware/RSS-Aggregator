# RSS Aggregator

**当前版本：2.2.1** · C 核心 + TypeScript/CSS 界面的本地 RSS 阅读器。

仓库地址：<https://github.com/TomHardware/RSS-Aggregator>
在线介绍页：**<https://tomhardware.github.io/RSS-Aggregator/>**

## 架构

- **C 核心**：抓取订阅源（WinHTTP）、TSV 存储、OPML，以及只监听回环地址的本地服务。
- **TypeScript + CSS 界面**：编译成单个文件，由 `ui/` 目录提供。
- **桌面外壳**：C 启动器用 Edge 应用窗口打开界面，没有浏览器地址栏，也不对外开端口。
  只绑定 `127.0.0.1`，所有 API 调用都要带每次启动生成的令牌。
- **AI 总结**：C 核心代理 OpenAI 兼容的 `chat/completions` 请求，密钥不会进入浏览器。

## 功能

- 三个视图（全部 / 未读 / 收藏）、即时搜索、键盘导航。
- 文章流与阅读区同屏，未读圆点与收藏星标一眼可见。
- **AI 总结卡片**：一键生成三条要点，通过 SSE 边生成边显示。
- **按文章的摘要缓存**：结果保存在 `data/summaries.tsv`，再次打开立即回放。
- **WebView2 窗口**：界面直接在原生窗口里承载，没有外层浏览器进程。
- 添加订阅源、后台刷新、OPML 导入导出。
- 「检查更新」入口指向 GitHub 仓库。

## 构建

```powershell
python build_ui.py      # TypeScript + CSS -> ui/app.js（esbuild）
python build_c.py       # C 核心：rssagg.exe / rssagg-cli.exe / rssagg-native.exe
```

`build_ui.py` 会依次在 `tools/esbuild/`、工作区 `_tools/`、PATH 里找 `esbuild.exe`。
`build_c.py` 自动识别 `zig cc`、GCC/Clang 与 MSVC。

## 运行

```powershell
.\rssagg.exe
```

首次启动会创建 `data/`，并用 Edge 应用窗口打开界面。也可以命令行运行：
`rssagg.exe --headless --port 8080`（会打印带令牌的地址）。

## AI 配置

```yaml
ai:
  enabled: true
  base_url: "https://api.openai.com/v1"   # 任意 OpenAI 兼容地址
  api_key: "sk-..."
  model: "gpt-4o-mini"
```

请求使用 OpenAI 的对话格式（`model` + `messages`），从 `choices[0].message.content` 取结果。
没有配置密钥时，AI 卡片会给出配置提示，其余功能照常可用。

## 测试

```powershell
python run_tests_c.py
```

依次运行 C 单元测试（45 项）、命令行自检与 OPML 往返、原生界面冒烟，以及界面与 AI 集成测试：
后者会起一个 mock OpenAI 服务，用无头浏览器驱动真实界面，点击「生成总结」并断言结果出现。
所有产物写到项目外的 `_test-artifacts/`。

## 目录结构

```
src/            C 源码（服务、AI 代理、存储、抓取、OPML、密码学、更新、工具、命令行）
ui/             index.html、app.ts、style.css（app.js 为生成物）
build_ui.py     TypeScript 构建（esbuild）
build_c.py      C 构建（三个目标）
run_tests_c.py  测试入口（产物写到项目外）
config.yaml     运行配置
```
