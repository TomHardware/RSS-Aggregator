# Changelog

本项目所有值得注意的变更都记录在此文件。
*All notable changes to this project are documented in this file.*

格式参考 [Keep a Changelog](https://keepachangelog.com/en/1.1.0/)，版本号遵循语义化版本。
*The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to Semantic Versioning.*

---

## [2.2.1] - 2026-11-29

流式与内嵌版本：AI 总结改为 SSE 流式输出，摘要按文章缓存，窗口换成 WebView2，并新增官方介绍页。
Streaming and embedding release: AI summaries stream over SSE, summaries are cached per article, the window uses WebView2, and an official landing page ships with the project.

### 新增功能 / Added

- **SSE 流式总结**：AI 返回的文字逐段出现在卡片里，不再等整段生成完才显示。
- *SSE streaming summaries: text appears in the card as it is generated instead of waiting for the whole answer.*
- **按文章的摘要缓存**：每篇生成过的文章都会把结果写入 `data/summaries.tsv`，再次打开立即回放。
- *Per-article summary cache: every generated summary is written to `data/summaries.tsv` and replayed instantly next time.*
- 缓存按模型区分，换模型不会误用旧结果。
- *The cache is keyed by model, so switching models never reuses an old answer.*
- **重新总结**：卡片上的按钮会带上强制标记，绕过缓存重新生成。
- *Regenerate: the card's button forces a fresh generation that bypasses the cache.*
- **增量保留**：即使生成中途失败，已经拿到的部分也会存入缓存，不会白等。
- *Incremental retention: even if generation fails midway, the text already received is kept in the cache.*
- **WebView2 内嵌窗口**：主窗口直接承载界面，不再依赖外层 Edge 进程与地址栏。
- *WebView2 embedded window: the main window hosts the interface directly, with no outer Edge process or address bar.*
- **官方介绍页**：新增 `docs/` 站点，可直接发布到 GitHub Pages。
- *An official landing page: a `docs/` site ready to publish on GitHub Pages.*
- README 双语版本都加上了介绍页链接。
- *Both README languages now link to the landing page.*

### 改进 / Changed

- 前端从一次性请求改为 `EventSource`，并在卡片里显示流式光标。
- *The front end switched from a one-shot request to `EventSource` and shows a streaming cursor in the card.*
- 文章列表接口会带上已缓存的摘要，选中文章即可看到历史结果。
- *The article list endpoint now carries cached summaries, so selecting an article shows previous results immediately.*
- 窗口标题、版本号与日志统一到 2.2.1。
- *Window title, version and logs are unified on 2.2.1.*

### 修复 / Fixed

- **AI 按钮无响应**：`renderReader` 中的局部变量遮蔽了同名函数，点击时抛异常。
- *The AI button did nothing: a local variable in `renderReader` shadowed the function of the same name and threw on click.*

### 兼容性 / Compatibility

- 数据格式不变，旧的 `data/` 目录可直接沿用，新增 `summaries.tsv`。
- *The data format is unchanged; an existing `data/` directory keeps working and gains a `summaries.tsv`.*
- WebView2 需要系统已安装 WebView2 Runtime（Windows 10/11 通常自带）。
- *WebView2 requires the WebView2 Runtime, which Windows 10 and 11 normally ship with.*
- 未配置 `ai.api_key` 时 AI 卡片只显示配置提示，其余功能不受影响。
- *Without `ai.api_key` the AI card only shows configuration hints and everything else keeps working.*

## [2.2.0] - 2026-11-29

桌面上位版本：整个应用用 C 重写为原生 Windows 桌面程序，网页版移除。
Desktop-first release: the whole application is rewritten in C as a native Windows desktop program, and the web version is removed.

### 界面与 AI 扩展 / Interface and AI extension

- **TypeScript + CSS 界面**：前端由 `ui/app.ts` 与 `ui/style.css` 构建，esbuild 打包成单个文件后由 C 服务托管。
- *A TypeScript and CSS interface: the front end is built from `ui/app.ts` and `ui/style.css`, bundled by esbuild into a single file served by the C core.*
- **本地回环服务**：只绑定 `127.0.0.1`，每次启动生成随机令牌，API 必须携带令牌才能访问。
- *A loopback-only service: it binds `127.0.0.1`, generates a random token per launch, and every API call must present that token.*
- **桌面应用窗口**：启动器用系统自带的 Edge 应用窗口承载界面，没有地址栏，也不监听公网端口。
- *A desktop app window: the launcher hosts the interface in an Edge app window, with no address bar and no public port.*
- **OpenAI 兼容的 AI 总结**：C 核心代为请求 `chat/completions`，把三条要点回填到阅读区的 AI 卡片。
- *OpenAI-compatible AI summaries: the C core calls `chat/completions` on your behalf and renders three bullet points into the AI card.*
- **密钥不出后端**：API 密钥只存在于 C 进程与配置文件中，浏览器端拿不到。
- *The key never leaves the backend: the API key lives only in the C process and the configuration file, never in the browser.*
- **可配置的模型与提示词**：`ai.base_url`、`ai.api_key`、`ai.model`、`ai.prompt` 均可改。
- *Configurable model and prompt: `ai.base_url`, `ai.api_key`, `ai.model` and `ai.prompt` are all adjustable.*
- **一键生成**：AI 卡片提供「生成总结 / 重新总结」按钮，结果按文章缓存，切回不重复请求。
- *One-click generation: the AI card offers generate and regenerate buttons, and results are cached per article so switching back does not re-request.*
- **界面测试**：用无头浏览器驱动真实界面，点击「生成总结」并断言三条要点出现。
- *Interface testing: a headless browser drives the real UI, clicks generate and asserts the three bullet points appear.*

### 新增功能 / Added

- **原生桌面程序**：双击即用，不需要浏览器、Python 运行时或任何第三方运行库。
- *A native desktop program: double-click to run, with no browser, Python runtime or third-party runtime library required.*
- **本地数据文件**：订阅源与文章保存在本地 TSV 文件里，复制目录即可备份或迁移。
- *Local data files: feeds and articles live in local TSV files, so copying the folder is enough to back up or migrate.*
- **三区阅读界面**：顶部品牌与操作区、左侧文章流、右侧正文区，一屏内完成浏览与阅读。
- *A three-zone reading layout: brand and actions at the top, the article stream on the left and the reading pane on the right.*
- **视图切换按钮**：全部、未读、收藏三个按钮直接切换，当前视图高亮显示。
- *View switch buttons: All, Unread and Bookmarked switch instantly, with the active view highlighted.*
- **未读圆点与收藏星标**：列表用圆点标记未读、用星标标记收藏，扫一眼就知道该读什么。
- *Unread dots and bookmark stars: the list marks unread items with a dot and bookmarks with a star, so it is obvious what to read next.*
- **即时搜索**：输入即过滤标题与摘要，不需要按回车。
- *Instant search: typing filters titles and summaries immediately, with no need to press Enter.*
- **键盘优先**：上下键选择、回车打开原文、空格切换已读、Ctrl+B 收藏、F5 刷新。
- *Keyboard first: arrows select, Enter opens the original, Space toggles read, Ctrl+B bookmarks and F5 refreshes.*
- **检查更新按钮**：一键查询 GitHub 仓库的最新版本，发现新版本时直接给出下载入口。
- *A check-for-updates button: one click queries the latest version on the GitHub repository and offers a download link when a newer one exists.*
- 更新检查对应的仓库地址是 `https://github.com/TomHardware/RSS-Aggregator`。
- *The update check points at `https://github.com/TomHardware/RSS-Aggregator`.*
- **后台抓取**：启动后立即在后台抓取，界面不会卡住；之后按订阅源间隔自动刷新。
- *Background fetching: fetching starts in the background right after launch so the interface never freezes, and repeats on each feed's interval.*
- **订阅源管理**：可直接添加订阅源，也支持 OPML 导入与导出，方便从其它阅读器迁移。
- *Feed management: feeds can be added directly, and OPML import and export make it easy to migrate from another reader.*
- **单文件可执行**：主程序约 280 KB，命令行工具约 260 KB，拷贝即用。
- *A single-file executable: the main program is about 280 KB and the command-line tool about 260 KB, ready by copying.*
- **命令行工具**：支持抓取、列出、添加源、OPML 往返、统计、生成口令哈希与自检。
- *A command-line tool: fetching, listing, adding feeds, OPML round-trips, counts, password hashing and self-checks.*

### 改进 / Changed

- **界面重做为克制风格**：浅色背景、白色卡片、充足留白、单一紫色强调色，视觉参考 DeepSeek 官网。
- *The interface is redesigned in a restrained style: light background, white cards, generous whitespace and a single violet accent, visually informed by the DeepSeek site.*
- **列表与详情自绘**：不再使用系统默认控件外观，行高、选中态、分隔线全部统一。
- *The list and reading pane are custom-drawn: no default widget look, with consistent row height, selection state and dividers.*
- **状态栏内联显示**：文章数、未读数与订阅源数量在窗口底部一行内呈现。
- *An inline status bar shows article, unread and feed counts on a single line at the bottom.*
- **网页版归档**：原 Flask 实现移入 `legacy/python/`，仅作参考，不再随程序启动。
- *The web version is archived: the former Flask implementation moved to `legacy/python/` for reference and no longer starts with the app.*

### 修复 / Fixed

- **带 BOM 的数据文件导致首条记录丢失**：读取时识别并跳过 UTF-8 BOM。
- *A BOM in a data file caused the first record to be lost: UTF-8 BOMs are now detected and skipped.*
- **异常 id 会丢文章**：读到的 id 不合法时会补一个新编号，而不是丢弃整条记录。
- *Invalid ids dropped articles: an illegal id is now given a fresh number instead of discarding the record.*
- **首次启动详情区为空**：启动时自动选中最新一篇，右侧立即显示内容。
- *The reading pane was empty on first launch: the newest article is selected automatically so the right side shows content immediately.*

### 测试 / Tests

- 45 项 C 单元测试：字符串工具、配置解析、存储往返、密码学标准向量、OPML 往返、BOM 容错。
- *45 C unit tests: string helpers, configuration parsing, storage round-trips, cryptographic standard vectors, OPML round-trips and BOM tolerance.*
- 3 套集成冒烟：单元测试、命令行自检与 OPML 往返、桌面界面启动并自截图。
- *Three integration smoke suites: unit tests, CLI self-check with OPML round-trip, and launching the desktop UI to capture its own screenshot.*
- 所有测试产物写到项目外的 `_test-artifacts/`，运行结束后项目目录保持干净。
- *All test artefacts go to `_test-artifacts/` outside the project, leaving the project directory clean afterwards.*

### 兼容性 / Compatibility

- 仅支持 Windows 桌面；数据格式为纯文本，可跨平台读取。
- *Windows desktop only; the data format is plain text and can be read on any platform.*
- 不再提供网页服务，也没有 HTTP 端口暴露。
- *No web service is provided and no HTTP port is exposed.*
- 从旧版本迁移时，把原 `data/` 目录放到程序旁边即可。
- *To migrate from an older version, place the former `data/` directory next to the program.*

## [2.1.3] - 2026-11-26

安全加固版本：按代码审查修复六处风险，并引入可选的原生字符串引擎。
Security hardening release: six risks from code review are fixed and an optional native string engine is introduced.

### 安全修复 / Security

- **登录限流不再采信伪造的 `X-Forwarded-For`**：默认只用 `request.remote_addr`，只有在可信反向代理后才通过 `security.trust_proxy_headers` 开启转发头。
- *Login throttling no longer trusts a forged `X-Forwarded-For`: it uses `request.remote_addr` by default and only reads forwarding headers behind a trusted proxy, enabled by `security.trust_proxy_headers`.*
- **CSV 导出中和表格公式**：以 `=`、`+`、`-`、`@`、制表符或换行开头的单元格会加上单引号前缀，避免被 Excel 等软件当公式执行。
- *CSV export neutralises spreadsheet formulas: cells starting with `=`, `+`, `-`, `@`, a tab or a newline get a leading apostrophe so spreadsheet software treats them as text.*
- **OPML 导入拒绝超长地址**：超过列宽的订阅地址不再截断保存，而是跳过并计入失败，避免订阅到「另一个地址」。
- *OPML import rejects over-long URLs: instead of truncating a feed address to fit the column, it is skipped and counted as a failure so it never subscribes to a different address.*
- **健康检查验证可写性**：`/healthz` 在事务里做一次最小写入探测，磁盘满或只读挂载会返回 503。
- *The health check verifies writability: `/healthz` performs a tiny write probe inside a transaction, returning 503 when the disk is full or mounted read-only.*
- **入库异常一律回滚**：批量写入遇到底层数据库错误时回滚并向上抛出，不再让 session 停留在坏状态。
- *Database errors always roll back: a low-level failure during a batch insert now rolls back and re-raises instead of leaving the session in a broken state.*
- **手动刷新不再阻塞请求**：单个源的手动刷新优先转后台任务，并发已满时才同步执行。
- *Manual refresh no longer blocks the request: refreshing a single feed is handed to a background task whenever a slot is free.*

### 修复 / Fixed

- **「今天」视图的日期边界用错时区**：原来按 UTC 计算，非 UTC 用户会看到错误的今日范围。
- *The Today view used the wrong timezone for its day boundary: it was computed in UTC, so users outside UTC saw the wrong range.*
- 现在按 `app.timezone` 取本地零点，再换算回 UTC 查询。
- *It now takes local midnight from `app.timezone` and converts it back to UTC for the query.*
- **健康检查只做只读查询**：数据库可读但不可写时仍被判为健康。
- *The health check was read-only: a database that was readable but not writable still looked healthy.*

### 新增功能 / Added

- **可选原生字符串引擎**：空白压缩、CSV 单元格与按字符截断提供 C 实现，放在 `native/rssnative.c`。
- *An optional native string engine: whitespace collapsing, CSV cells and character-safe truncation have C implementations in `native/rssnative.c`.*
- 没有编译产物时自动回退到语义完全相同的纯 Python 实现，功能不受影响。
- *Without a compiled artifact it automatically falls back to a pure-Python implementation with identical semantics, so behaviour never changes.*
- `python native/build.py` 负责构建；没有 C 编译器时会给出明确提示并以非 0 退出。
- *`python native/build.py` builds it and, when no C compiler is present, prints a clear message and exits non-zero.*
- 统计页会显示当前生效的字符串引擎（`native` 或 `python`）。
- *The statistics page reports which string engine is active, `native` or `python`.*
- C 模块只做纯字符串处理，不接触网络、文件或数据库，便于审计。
- *The C module only handles pure strings and never touches the network, files or the database, which keeps it auditable.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移。
- *The database schema is unchanged, so no migration is needed.*
- 未引入 Python 第三方依赖；C 模块完全可选。
- *No new Python dependency was added and the C module is entirely optional.*
- 新增 `test_v213_bugs.py`（18 例），测试产物仍写到项目外的 `_test-artifacts/`。
- *Adds `test_v213_bugs.py` with 18 cases; test artefacts still go to `_test-artifacts/` outside the project.*

## [2.1.2] - 2026-10-24

测试隔离与交互版本：视图内分页不再串味，新增键盘跳转，测试产物全部移出项目目录。
Test isolation and interaction release: view-aware pagination, keyboard view jumps, and all test artefacts moved outside the project.

### 新增功能 / Added

- **键盘跳视图**：按 `g` 再按 `a` / `u` / `s` / `t`，即可在全部、未读、收藏、今天之间切换。
- *Keyboard view jumps: press `g` followed by `a`, `u`, `s` or `t` to switch between All, Unread, Bookmarked and Today.*
- **空状态给出下一步**：没有内容时不再是干巴巴一行字，而是给出可点的动作，比如「查看全部文章」或「立即抓取」。
- *Empty states offer a next step: instead of a bare sentence, each empty view shows an action such as show all articles or fetch now.*
- **视图分页保持一致**：在某个视图里滚动加载更多，结果仍然属于该视图。
- *Pagination stays inside the view: loading more while inside a view keeps returning that view's articles.*
- **分页接口支持视图**：`/api/articles?view=unread|starred|today` 与网页筛选结果完全一致。
- *The API understands views: `/api/articles?view=unread|starred|today` matches the web filters exactly.*
- **统一测试入口**：新增 `run_tests.py`，一条命令跑完全部套件。
- *A single test entry point: `run_tests.py` runs every suite with one command.*
- 测试产物统一写到项目外的 `_test-artifacts/`，运行结束后自动清理，并按套件分目录便于排查。
- *Test artefacts go to `_test-artifacts/` outside the project, are cleaned up afterwards, and are grouped per suite for debugging.*
- 运行测试时不再生成 `__pycache__`，项目目录保持干净。
- *Test runs no longer create `__pycache__`, keeping the project directory clean.*
- **交付前自动兜底清理**：入口脚本会在结束时删除项目内残留的数据库、日志与字节码。
- *Automatic safety net before release: the entry script removes any leftover database, log or bytecode file from the project.*

### 修复 / Fixed

- **视图内「加载更多」会跳出当前视图**：分页接口不认识 `view` 参数，翻页后混入了其它文章。
- *Load more escaped the current view: the paging endpoint ignored the `view` parameter, so the next page mixed in other articles.*
- **今天视图在接口层缺失**：只有网页支持，`/api/articles` 不支持。
- *The Today view was missing from the API: only the web page supported it.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移。
- *The database schema is unchanged, so no migration is needed.*
- 未引入任何第三方依赖。
- *No third-party dependency was added.*
- 仓库地址迁移到 `https://github.com/TomHardware/RSS-Aggregator`，代码与上一版完全一致。
- *The repository moved to `https://github.com/TomHardware/RSS-Aggregator` with the code identical to the previous release.*
- 新增 `test_v212_bugs.py`（13 例）。
- *Adds `test_v212_bugs.py` with 13 cases.*

## [2.1.1] - 2026-10-20

视图与观感版本：每个视图拥有独立的视觉身份，切换时整块工作区随之变化，并清理了误提交的运行时产物。
View and polish release: each view gains its own visual identity so switching transforms the whole workspace, and stray runtime artefacts were removed.

### 新增功能 / Added

- **视图各有身份**：切换「全部 / 未读 / 收藏 / 今天」时，主区域顶部会换成对应图标、标题、说明与计数。
- *Views have their own identity: switching between All, Unread, Bookmarks and Today swaps the icon, heading, description and count at the top of the main area.*
- 每个视图有各自的色调——全部为蓝紫、未读为蓝色、收藏为琥珀、今天为青绿，强调色会贯穿按钮与未读圆点。
- *Each view has its own colour tone — blue-violet for All, blue for Unread, amber for Bookmarks and teal for Today — and the accent carries through buttons and unread dots.*
- 切换视图时 hero 会有一段很短的入场动画，明确告诉用户「换到了另一个地方」。
- *Switching views plays a short entrance animation on the hero, making it obvious that you moved somewhere else.*
- **个性化空状态**：不同视图没有内容时给不同的图形与提示语。
- *Per-view empty states: each view shows its own illustration and guidance when it has nothing to display.*
- **筛选标签**：当前生效的搜索词、分类、屏蔽词与来源都会显示为标签，点一下即可移除。
- *Active filter chips: the current search term, category, muted keywords and feed all appear as chips that can be removed with one click.*
- 视图内的强调色、悬停色与卡片描边都会跟随视图色调，整体观感保持统一。
- *Accents, hover colours and card outlines inside a view follow that view's tone, keeping the whole surface coherent.*

### 修复 / Fixed

- **切换视图后主界面几乎没有变化**：原来只替换列表内容，标题永远写着 Articles，配色与空状态也不变，用户没有切换感。
- *Switching views barely changed the main area: only the list was replaced, the heading always said Articles, and neither the palette nor the empty state changed, so it never felt like a different place.*
- **运行时产物再次被提交**：`app/__pycache__/` 下 20 个字节码文件与 `data/rss.db` 混进了版本库，现已从仓库删除。
- *Runtime artefacts were committed again: twenty bytecode files under `app/__pycache__/` plus `data/rss.db` slipped into the repository and have been removed.*
- 打包检查已覆盖这类文件，后续提交会被测试拦住。
- *Packaging checks now cover these files, so future commits are blocked by the tests.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移。
- *The database schema is unchanged, so no migration is needed.*
- 未引入任何第三方依赖。
- *No third-party dependency was added.*
- 新增 `test_v211_bugs.py`（12 例），覆盖视图身份与仓库卫生。
- *Adds `test_v211_bugs.py` with 12 cases covering view identity and repository hygiene.*

## [2.1.0] - 2026-10-18

语言与筛选版本：补回语言切换并让控件彻底本地化，新增排序与关键词屏蔽。
Language and filtering release: the language switcher is restored with fully localised controls, plus sorting and keyword muting.

### 新增功能 / Added

- **语言切换按钮**：每个页面的侧栏底部都有「中文 / English」切换，当前语言高亮显示。
- *Language switcher: every page shows a Chinese / English switch at the bottom of the sidebar with the active language highlighted.*
- 窄屏下侧栏收起时，顶部条会保留一个语言按钮，随时可切。
- *When the sidebar collapses on narrow screens, a language button stays in the top bar.*
- **语言选择会被记住**：选择写入 cookie，之后访问沿用上次的语言，无需每次带参数。
- *The choice is remembered: it is stored in a cookie, so later visits keep the last language without URL parameters.*
- **文件上传按钮本地化**：上传控件由程序绘制，按钮文字跟随界面语言，不再出现中英文混排。
- *Localised upload button: the upload control is drawn by the app so its label follows the interface language instead of mixing languages.*
- 选择文件后会显示文件名，过长自动省略。
- *The chosen file name is shown after selection, truncated when long.*
- **排序**：列表可按最新优先、最早优先或按订阅源排序。
- *Sorting: order the list by newest, oldest or feed.*
- **关键词屏蔽**：填入逗号分隔的关键词即可隐藏标题命中的条目，中英文逗号都支持。
- *Keyword muting: comma-separated keywords hide items whose titles match, with both English and Chinese commas accepted.*
- 屏蔽可与搜索、未读、收藏、分类等条件叠加使用。
- *Muting composes with search, unread, bookmark and category filters.*
- 排序与屏蔽同时作用于网页列表与 `/api/articles` 接口，外部脚本行为一致。
- *Sorting and muting apply to both the web list and the `/api/articles` endpoint, so scripts behave the same way.*

### 修复 / Fixed

- **找不到语言切换按钮**：v2.0.9 重写布局时把切换入口丢了，界面语言只能靠 URL 参数控制。
- *The language switch had disappeared: the v2.0.9 layout rewrite dropped the entry point, leaving the language controllable only through URL parameters.*
- **英文模式下「选择文件」仍是中文**：原生上传按钮的文字由浏览器/系统语言决定，页面无法控制。
- *The upload button still showed the Chinese label in English mode: the native control's label comes from the browser and cannot be controlled by the page.*
- **语言切换存在开放重定向风险**：切换后的跳转地址做了站内校验，不会把用户带去外站。
- *The language switch was open to redirects: its target is now validated to stay on the same site.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移。
- *The database schema is unchanged, so no migration is needed.*
- 未引入任何第三方依赖。
- *No third-party dependency was added.*
- 新增 `test_v210_bugs.py`（16 例），覆盖两个已报告的缺陷。
- *Adds `test_v210_bugs.py` with 16 cases covering both reported bugs.*

## [2.0.9] - 2026-10-18

界面重构版本：Web UI 按桌面级应用重做（侧栏工作区 + 密度 + 强调色），交互逻辑抽成单一模块，并新增批量操作。
Interface rewrite: the web UI is rebuilt as a desktop-grade workspace (sidebar, density, accent colour), interaction logic moves into one module, and batch actions are added.

### 新增功能 / Added

- **侧栏工作区**：左侧固定侧栏承载视图与订阅源，右侧专注内容，取代旧版顶部导航。
- *Sidebar workspace: a fixed left sidebar holds views and feeds while the right side stays focused on content, replacing the old top-bar navigation.*
- **智能视图**：全部 / 未读 / 收藏 / 今天四个视图，各自显示实时计数。
- *Smart views: All, Unread, Starred and Today, each with a live count.*
- **订阅源侧栏**：所有订阅源按名称排列并显示未读数，点击即可只看该源。
- *Feed sidebar: every feed is listed alphabetically with its unread count; one click filters to that feed.*
- **批量操作**：勾选任意文章后可一次标记已读、未读、收藏、取消收藏或删除。
- *Batch actions: select any articles and mark them read, unread, bookmarked, unbookmarked or delete them in one go.*
- 批量请求走 `POST /api/articles/batch`，单次上限 500 条，返回受影响行数。
- *Batch requests go through `POST /api/articles/batch`, capped at 500 ids per call and returning the affected row count.*
- **单篇删除**：文章可以从列表里单独删除，不影响订阅源。
- *Single deletion: an article can be removed on its own without touching its feed.*
- **外观可调**：侧栏可切换五种强调色与两档列表密度，选择按浏览器保存。
- *Tunable appearance: five accent colours and two list densities switchable from the sidebar and remembered per browser.*
- **交互逻辑收拢**：命令面板、快捷键、无限滚动、即时搜索、SSE、Toast、批量选择全部移入 `app/static/app.js`。
- *Interaction logic consolidated: command palette, shortcuts, infinite scroll, live search, SSE, toasts and batch selection all live in `app/static/app.js`.*
- 模板因此保持声明式，不再内联大段脚本，改版时不必在 HTML 与 JS 之间来回找。
- *Templates stay declarative with no inline scripts, so restyling no longer means hunting between HTML and JS.*
- **设计体系重写**：新的令牌体系覆盖颜色、圆角、间距、字号与密度，深浅色各一套。
- *Design-system rewrite: a new token set covers colour, radius, spacing, type size and density, one set per theme.*
- 列表改为紧凑行式布局，标题、来源、时间、阅读时长与操作按钮在一行内对齐。
- *Lists became compact rows with title, feed, time, reading time and actions aligned on one line.*

### 修复 / Fixed

- **命令面板怎么点都关不掉（阻塞级）**：遮罩层用 `display: flex` 布局，压过了浏览器对 `[hidden]` 的默认隐藏规则，于是 `hidden = true` 毫无效果；现在为 `[hidden]` 增加了全局兜底，关闭时还会同时写入内联样式。
- *The command palette could not be closed at all: the backdrop used `display: flex`, which overrode the browser's default `[hidden] { display: none }`, so setting `hidden = true` did nothing; `[hidden]` now has a global fallback and closing also writes inline styles.*
- **命令面板在初始化时默认打开**：现在启动即关闭，只有点击或快捷键才会唤起。
- *The palette started open on load: it is now closed by default and only opens on click or shortcut.*
- **点面板内部也会误关**：遮罩的点击判定改为排除面板区域，并阻止内部点击冒泡。
- *Clicks inside the panel closed it by mistake: backdrop handling now excludes the panel and stops propagation from inside it.*
- **文章勾选框挤在标题上方单独占一行**：改为绝对定位到行左侧留白处。
- *The article checkbox occupied its own line above the title: it is now absolutely positioned in the row's left gutter.*
- **摘要重复显示两遍**：部分 feed 的摘要本身就含重复句子，渲染前做了去重并跳过与标题相同的摘要。
- *Summaries appeared twice: some feeds repeat sentences in their summaries, so duplicates are collapsed and summaries equal to the title are skipped.*
- **时间戳带着微秒**：列表中的发布时间现在截到分钟。
- *Timestamps showed microseconds: publish times in lists are now trimmed to the minute.*
- **登录页在缺少侧栏上下文时无法渲染**：基础模板现在对可选变量做了默认值兜底。
- *The sign-in page failed to render without sidebar context; the base template now falls back to defaults for optional variables.*
- **搜索与过滤页面的文本断言失效**：关键词高亮会插入 `<mark>`，导致连续字符串断言失败；相关用例改为先剥标签再匹配。
- *Text assertions on search pages broke because keyword highlighting inserts `<mark>`; the affected tests now strip tags before matching.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移；旧书签链接仍然可用。
- *The database schema is unchanged, so no migration is needed, and existing bookmarks keep working.*
- 未引入任何第三方依赖：侧栏、批量操作与外观切换都是原生实现。
- *No third-party dependency was added: the sidebar, batch actions and appearance controls are hand-rolled.*
- 新增 `test_v209_bugs.py` 与 `test_v2091_palette.py`；旧用例中依赖内联脚本的断言已改为检查 `app.js`。
- *Adds `test_v209_bugs.py` and `test_v2091_palette.py`; older assertions that expected inline scripts now check `app.js`.*

## [2.0.8] - 2026-10-17

实时交互版本：新增分页接口与 SSE 实时推送，网页支持无限滚动与即时搜索，并修复 4 项缺陷。
Real-time release: adds a paginated API and SSE push, infinite scroll and live search in the web UI, plus four bug fixes.

### 新增功能 / Added

- **分页接口**：`GET /api/articles` 支持分页与全部筛选条件，返回结构化 JSON。
- *Pagination API: `GET /api/articles` pages through articles with every filter and returns structured JSON.*
- 同一接口加 `html=1` 会返回**服务端渲染的文章片段**，前端直接追加即可。
- *The same endpoint with `html=1` returns **server-rendered article markup**, ready for the frontend to append.*
- **无限滚动**：滚动到底部自动加载下一页，不再需要翻页按钮。
- *Infinite scroll: reaching the bottom loads the next page automatically, so pagination buttons are no longer needed.*
- 卡片片段由服务端渲染，保证「加载更多」与首屏的样式完全一致。
- *The card fragment is rendered server-side, so appended items look exactly like the first page.*
- **即时搜索**：搜索框输入两个字符即开始查询，下拉显示匹配的文章，点击直达阅读页。
- *Live search: typing two characters queries the API and shows a dropdown of matches that link straight to the reading view.*
- 输入做了防抖与请求序号控制，快速输入不会出现旧结果覆盖新结果。
- *Input is debounced and responses are sequence-checked, so fast typing never lets a stale result overwrite a newer one.*
- **SSE 实时推送**：新增 `GET /api/events`，用 Server-Sent Events 推送任务进展与未读数。
- *SSE push: `GET /api/events` streams task progress and the unread count via Server-Sent Events.*
- 页头出现一个连接指示灯，连上为绿色；断线会自动重连，最终退回原有的轮询。
- *A connection dot in the header turns green when connected; dropped connections retry and finally fall back to polling.*
- 推送只在实际变化时发送，其余时间发送心跳，减少无谓流量。
- *Events are only sent when something changes; otherwise a heartbeat keeps the connection alive.*
- **后端与前端分离**：新增 `app/web/api_live.py` 承载实时接口，路由文件不再继续膨胀。
- *Backend/frontend split: `app/web/api_live.py` holds the live endpoints so the routing module stops growing.*

### 修复 / Fixed

- **未读缓存跨实例串用**：缓存原本挂在模块全局，同一进程里的其它应用实例会读到别的库的计数；现在按应用实例隔离。
- *The unread cache leaked across instances: it lived in a module global, so other app instances in the same process read another database's counts; it is now isolated per application.*
- **标记已读后未读数不刷新**：写操作没有让缓存失效，页面最多 3 秒显示旧数字。
- *Unread counts did not refresh after marking read: writes never invalidated the cache, leaving stale numbers for up to three seconds.*
- **老文章的上一篇/下一篇消失**：导航只扫最近 300 条，更早的文章没有上下篇链接。
- *Newer/older links vanished for older articles: navigation only scanned the latest 300, leaving early articles without links.*
- **切换分类会丢掉当前筛选**：点分类链接后搜索词与未读条件被清空；现在会一并保留。
- *Switching category dropped active filters: clicking a category cleared the search term and unread filter; both are now preserved.*
- **跳过导航的文案写死双语**：页面里硬编码「Skip to content / 跳到正文」，现在按界面语言显示。
- *The skip link was hardcoded in both languages inside the markup; it now follows the interface language.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移。
- *The database schema is unchanged, so no migration is needed.*
- 未引入任何第三方依赖：SSE、无限滚动与即时搜索都是原生实现。
- *No third-party dependency was added: SSE, infinite scroll and live search are hand-rolled.*
- 新动效同样尊重系统的「减少动态效果」设置。
- *New animations also respect the system reduce-motion setting.*

## [2.0.7] - 2026-10-17

视觉与数据洞察版本：网页视觉按现代站点风格重做，新增统计页、搜索高亮、文章缩略图与命令面板。
Visual and insight release: the web interface was restyled in a modern idiom, adding a statistics page, search highlighting, article thumbnails and a command palette.

### 新增功能 / Added

- **统计页**：`/stats` 展示文章总数、未读数、收藏数、订阅源数量与整体已读比例。
- *Statistics page: `/stats` shows total articles, unread, bookmarks, feed counts and the overall read ratio.*
- 最近 14 天的新增趋势用柱状图呈现，纯 CSS 绘制，不依赖任何图表库或 CDN。
- *The last 14 days of activity render as a bar chart drawn in pure CSS, with no chart library or CDN.*
- 按订阅源分列文章总数、未读数与已读比例条，一眼看出哪些源在积压。
- *A per-feed table lists totals, unread counts and read-ratio meters, so it is obvious which feeds are piling up.*
- **搜索关键词高亮**：命中的词在标题与摘要里标出来，快速定位为什么这条被搜到。
- *Search highlighting marks matched terms in titles and summaries, so it is obvious why an item matched.*
- 高亮由服务端生成且**先转义再标记**，feed 内容无法借此注入标记。
- *Highlighting is produced server-side and **escapes before marking**, so feed content cannot inject markup.*
- 支持多关键词同时高亮，并限制单条的最大标记数量避免页面被切碎。
- *Multiple terms are highlighted at once, with a cap on marks per item so the page is not shredded.*
- **文章缩略图**：自动提取正文里的第一张图片，作为列表中的视觉锚点。
- *Article thumbnails: the first image in the body is extracted automatically as a visual anchor in the list.*
- 缩略图懒加载并限制尺寸，加载失败自动隐藏，不会撑破排版。
- *Thumbnails lazy-load, stay size-capped and hide themselves on error, so they cannot break the layout.*
- **命令面板**：`Ctrl`/`Cmd` + `K` 唤起，输入即筛选，方向键选择，回车跳转。
- *Command palette: `Ctrl`/`Cmd` + `K` opens it, typing filters, arrow keys navigate and Enter jumps.*
- 面板里包含页面入口、当前列表的文章与所有订阅源，纯键盘即可完成跳转。
- *It contains page entries, the articles currently listed and all feeds, so navigation is fully keyboard-driven.*
- **视觉重做**：页面顶部加入柔和渐变光晕，页头改为毛玻璃吸顶，滚动时始终可用。
- *Visual refresh: a soft gradient glow at the top, and a frosted sticky header that stays available while scrolling.*
- 卡片悬停轻微上浮并加深阴影，文章条目左侧出现强调色，替代粗边框的廉价感。
- *Cards lift slightly with a deeper shadow on hover and articles get an accent bar on the left, replacing heavy borders.*
- 抓取进行中显示骨架屏占位，等待时不再是空白。
- *Skeleton placeholders appear while a fetch is running, so waiting is no longer a blank screen.*
- 空状态加上图形化占位，不再是干巴巴一行字。
- *Empty states get an illustrated glyph instead of a bare line of text.*
- 所有动效都尊重系统的「减少动态效果」设置，滚动条与选区也做了配色。
- *Every animation respects the system reduce-motion setting, and scrollbars and text selection were themed too.*

### 修复 / Fixed

- **导出忽略分类筛选**：按分类浏览时点导出，导出的仍是全部文章；现在分类会带进导出参数与查询。
- *Export ignored the category filter: exporting while browsing a category produced all articles; the category now flows into both the link and the query.*
- **按源统计的未读数算错**：用了不存在的聚合写法，静默退化后未读数恒等于总数；已修正为正确的条件求和。
- *Per-feed unread counts were wrong: an unsupported aggregate silently degraded so unread always equalled the total; it now uses a correct conditional sum.*

### 兼容性 / Compatibility

- 数据库结构不变，无需迁移。
- *The database schema is unchanged, so no migration is needed.*
- 未引入任何第三方依赖：柱状图、缩略图与命令面板都是原生实现。
- *No third-party dependency was added: the chart, thumbnails and palette are all hand-rolled.*
- 所有新增页面对登录鉴权、深色主题与窄屏都已适配。
- *Every new page works with authentication, the dark theme and narrow screens.*

## [2.0.6] - 2026-10-11

界面增强版本：新增阅读视图与键盘操作等高级功能，重做网页排版，并移除本地桌面 GUI。
Interface release: adds a reading view, keyboard operation and other advanced features, refines the web typography, and removes the local desktop GUI.

### 重要变更 / Breaking change

- **移除本地桌面 GUI**：不再提供 `desktop_gui.py` 与 `app/gui.py`，界面统一收敛到网页端，入口只有 `python main.py`。
- *The local desktop GUI was removed: `desktop_gui.py` and `app/gui.py` are gone, the interface is now web-only and the single entry point is `python main.py`.*
- 这样只需维护一套界面，跨平台差异也随之减少；原来桌面窗口里的操作在网页端都有对应入口。
- *This leaves one interface to maintain and reduces cross-platform surface; everything the desktop window could do is available on the web.*

### 新增功能 / Added

- **阅读视图**：每篇文章都有独立的沉浸式阅读页，正文按长文阅读排版（行宽、行高、首字下沉）。
- *Reading view: every article has its own distraction-free page with typography tuned for long-form reading (measure, line height, drop cap).*
- 阅读页提供上一篇 / 下一篇导航，可一路读下去。
- *The reading page offers newer and older navigation so you can keep reading in sequence.*
- 阅读页顶部有滚动进度条，随时知道还剩多少内容。
- *A scroll progress bar at the top of the reading page shows how much is left.*
- 打开文章自动标记已读，也可以一键改回未读。
- *Opening an article marks it read automatically, and it can be flipped back to unread in one click.*
- 显示预估阅读时长，方便判断要不要现在读。
- *An estimated reading time is shown, so you can decide whether to read it now.*
- **键盘快捷键**：`j` / `k` 在文章间移动，`o` 打开，`s` 收藏，`m` 切换已读，`/` 聚焦搜索，`?` 显示快捷键表。
- *Keyboard shortcuts: `j` / `k` move between articles, `o` opens, `s` bookmarks, `m` toggles read, `/` focuses search and `?` shows the cheat sheet.*
- 列表中被选中的文章有明显描边，纯键盘操作也能看清当前位置。
- *The focused article is clearly outlined, so keyboard-only navigation always shows where you are.*
- **分类导航**：首页顶部按订阅源分类显示筛选按钮，并显示每个分类下的文章数。
- *Category navigation: filter chips at the top of the home page show feed categories with their article counts.*
- **全部标为已读**：一键清空积压，也可以在控制台里只针对某个源。
- *Mark all as read: clear the backlog in one action, optionally for a single feed from the console.*
- **即时反馈**：收藏等轻量操作用 Toast 提示，不再整页跳转。
- *Instant feedback: lightweight actions such as bookmarking confirm with a toast instead of a page reload.*
- **标签页未读数**：浏览器标签标题会带上未读数，切到别的标签也能看到有没有新内容。
- *Unread count in the tab title, so you notice new items even while on another tab.*
- **正文按段落渲染**：阅读页把 HTML 正文切成段落再排版，避免整块 HTML 直接塞进页面。
- *Article bodies render as paragraphs: the reading page splits HTML into paragraphs instead of injecting a raw HTML block.*

### 修复 / Fixed

- **数据库文件与日志被提交进仓库**：`data/rss.db` 与 `rss_aggregator.log` 混进了版本库，会把本地数据泄露给所有使用者，已删除并加入忽略规则。
- *The database file and log were committed: `data/rss.db` and `rss_aggregator.log` slipped into version control and would expose local data to everyone, so they were removed and ignored.*
- **打包文件又一次缺失**：`.dockerignore` 仍未入库，`app/.dockerfile` 与 `app/web/__pycache__/` 又一次被提交。
- *Packaging files were missing again: `.dockerignore` was still absent while `app/.dockerfile` and `app/web/__pycache__/` were committed once more.*
- **新增路由的跳转参数缺失**：批量已读与收藏的跳转调用少了参数，会直接报 500，已修正。
- *New routes passed too few arguments to the redirect helper, causing 500 errors on mark-all-read and bookmark actions; fixed.*
- **分类过滤缺参数**：搜索函数新增了按分类过滤的能力，页面与导出都能用。
- *The search function gained category filtering, usable from the list page and from export links.*

### 兼容性 / Compatibility

- 升级后数据库结构不变（收藏列已在 2.0.5 提供），无需迁移。
- *The database schema is unchanged from 2.0.5 (the bookmark column already exists), so no migration is needed.*
- 不再需要图形环境：删掉桌面 GUI 后，纯服务器部署也能用全部功能。
- *No graphical environment is required any more: with the desktop GUI gone, a headless server runs everything.*

## [2.0.5] - 2026-10-11

界面与跨平台版本：重做网页视觉与主题、新增收藏与导出等高级功能，并修复 5 项缺陷。
UI and cross-platform release: a redesigned web interface with themes, new advanced features such as bookmarks and export, plus five bug fixes.

### 新增功能 / Added

- **浅色与深色主题**：网页自动跟随系统深浅色，也可手动切换，选择按浏览器记住，切换时不闪白屏。
- *Light and dark themes: the web UI follows the system preference, can be switched manually, remembers the choice per browser, and never flashes white on load.*
- **全新的网页视觉**：统一的设计系统（配色、间距、卡片、按钮、表格、状态标签），页面结构更清晰，窄屏也能正常使用。
- *A redesigned web interface: one design system for colors, spacing, cards, buttons, tables and status pills, with a clearer layout that also works on narrow screens.*
- **无障碍与动效偏好**：键盘焦点可见、提供「跳到正文」链接、支持系统「减少动态效果」设置。
- *Accessibility and motion preferences: visible keyboard focus, a "skip to content" link, and respect for the system "reduce motion" setting.*
- **收藏**：任意文章可加星收藏，并提供「只看收藏」页面；网页上点击即时生效无需刷新。
- *Bookmarks: star any article and browse a bookmarks-only page; the web UI applies the change instantly without a reload.*
- **数据导出**：文章可导出为 JSON（完整备份，含订阅源）、CSV（带 BOM，Excel 打开中文不乱码）与 Markdown（按源分组的阅读归档）。
- *Data export: articles can be exported as JSON (full backup including feeds), CSV (with BOM so Excel shows Chinese correctly) and Markdown (a reading archive grouped by feed).*
- **导出跟随当前筛选**：搜索、未读、收藏等过滤条件会带进导出链接，导出的内容与眼前看到的一致。
- *Export follows the current filter: search, unread and bookmark filters carry over to the export link, so the file matches what you see.*
- **桌面 GUI 增强**：新增菜单栏、输入即搜（300 毫秒防抖）的搜索框、右键收藏与已读/未读、三种格式的导出，以及「关于」对话框。
- *Desktop GUI improvements: a menu bar, instant debounced search, right-click bookmark and read/unread actions, export in three formats, and an About dialog.*
- **跨平台适配**：按平台惯例定位数据目录（Windows 用 `%APPDATA%`、macOS 用 `Application Support`、Linux 用 XDG），Windows 高分屏 DPI 感知与终端 UTF-8 编码处理，各平台使用正确的默认字体，无图形界面时给出可复制的替代命令。
- *Cross-platform support: per-platform data directories (`%APPDATA%` on Windows, `Application Support` on macOS, XDG on Linux), Windows high-DPI awareness and UTF-8 console encoding, correct default fonts per platform, and a copy-pasteable fallback command when no display is available.*
- **文章列表信息更全**：显示来源、预估阅读时长与收藏状态。
- *Richer article list: each entry now shows its feed, an estimated reading time and its bookmark state.*

### 修复 / Fixed

- **桌面窗口字体错误**：`font=("", 10, "bold")` 里的空字体名不会继承主题字体，Windows 上会退化成宋体；现在按平台显式指定正确字体。
- *Wrong desktop fonts: an empty family name such as `font=("", 10, "bold")` does not inherit the theme font and fell back to a poor default (SimSun on Windows); the correct per-platform font is now used explicitly.*
- **高分屏界面模糊**：Windows 下未声明 DPI 感知，窗口被系统拉伸；现在启动时声明并按真实 DPI 调整缩放。
- *Blurry UI on high-DPI screens: Windows was never told the process is DPI aware, so the window was stretched; it is now declared at startup and scaling follows the real DPI.*
- **Windows 控制台中文日志乱码**：默认 GBK 编码会破坏日志；现在把标准输出切换为 UTF-8。
- *Garbled Chinese logs on Windows: the default GBK console encoding corrupted log output; standard streams are now switched to UTF-8.*
- **静态样式文件 404**：样式与脚本放在了 `app/web/static/`，而 Flask 只伺服 `app/static/`，导致新界面完全没有样式。
- *Static assets returned 404: styles and scripts lived in `app/web/static/` while Flask only serves `app/static/`, so the new interface rendered unstyled.*
- **导出与模板引用错误**：导出器引用了模型里不存在的字段，模板引用了不存在的路由端点，都会直接报 500。
- *Export and template reference errors: the exporter read a model field that does not exist and a template built a URL for a route that does not exist, both causing 500 responses.*

### 兼容性 / Compatibility

- 老数据库启动时自动补上 `article.bookmarked` 列，无需手工迁移。
- *Existing databases get the `article.bookmarked` column added automatically at startup; no manual migration is needed.*
- 无需新增任何第三方依赖，桌面 GUI 仍然只用 Python 自带的 tkinter。
- *No new third-party dependency: the desktop GUI still uses only the bundled tkinter.*

## [2.0.4] - 2026-10-11

本地 GUI 版本：新增桌面窗口与网页控制台，并修复 4 项缺陷、补齐任务可见性功能。
*Local GUI release: adds a desktop window and a web console, fixes four bugs and completes the task-visibility features.*

### 新增功能 / Added

- **本地桌面 GUI**：运行 `python desktop_gui.py` 打开原生窗口（tkinter，随 Python 自带，无需安装新依赖）。
- *Local desktop GUI: run `python desktop_gui.py` to open a native window (tkinter ships with Python, no extra dependency).*
- 桌面窗口内可管理订阅源：新增、编辑、暂停/恢复、删除，并显示每个源的未读数与上次抓取时间。
- *Manage feeds in the desktop window: add, edit, pause/resume and delete, with the unread count and last fetch time for each feed.*
- 桌面窗口内可阅读文章列表、双击打开原文，并自动标记为已读。
- *Read articles in the desktop window: browse the list, double-click to open the original page, which marks it as read.*
- 桌面窗口内嵌启动同一套 Web 服务，因此浏览器可以同时访问同一份数据；窗口状态栏实时显示抓取进展。
- *The desktop window starts the same web service in the background, so the browser can be used at the same time; the status bar shows fetch progress live.*
- **网页控制台**：访问 `/console` 得到一个紧凑的仪表盘——订阅源一览、未读数、批量「全部抓取」，以及暂停/恢复、编辑、删除等操作。
- *Web console: open `/console` for a compact dashboard — a feed overview, unread counts, a bulk "Fetch all" action, plus pause/resume, edit and delete.*
- **全部抓取**：新增一键抓取全部启用中的订阅源；后台并发已满时自动改为同步抓取。
- *Fetch all: one click fetches every enabled feed; when the background concurrency limit is reached it falls back to synchronous fetching.*
- **共享业务层**：网页、控制台与桌面 GUI 共用 `app/services.py`，三端行为一致。
- *Shared service layer: the web UI, the console and the desktop GUI all use `app/services.py`, so all three behave identically.*

### 修复 / Fixed

- **抓取条数上限设为 0 时会一条文章都存不进来**：现在 0 表示不限条数，与其他配置一致。
- *Setting the fetch entry cap to 0 stored nothing at all: 0 now means unlimited, consistent with the other settings.*
- **配置明文口令时每次登录都要重新计算一次慢哈希**：现在只派生一次并缓存。
- *A plaintext password was re-hashed on every login: it is now derived once and cached.*
- **登录失败记录只增不减**：现在会清理过期记录并限制总量，长期运行不再持续占用内存。
- *Login failure records only ever grew: expired entries are now pruned and the total is capped.*
- **文章保留策略在保留量很大时可能超出数据库参数上限**：改为子查询，保留量再大也不会出错。
- *Article retention could exceed the database parameter limit: it now uses a subquery, so large limits are safe.*

### 仓库整理 / Repository housekeeping

- 补回 `.dockerignore`，缺少它会把 `.git` 与本地数据库打进镜像。
- *Restored `.dockerignore`; without it, `.git` and the local database were baked into the image.*
- 删除 `app/.dockerfile`（已被根目录 `Dockerfile` 取代）与误提交的 `app/web/__pycache__/`。
- *Removed `app/.dockerfile` (superseded by the root `Dockerfile`) and the accidentally committed `app/web/__pycache__/`.*

## [2.0.2] - 2026-10-07

第五轮审查 + 任务可见性：修复 **4 项缺陷**，新增 **任务状态接口与前端轮询**。
Fifth audit plus task visibility: **4 bugs fixed** and a **task status API with front-end polling**.

### 新增功能 / Added

- **任务状态接口 `GET /api/status`**：返回正在运行 / 最近完成的后台抓取任务、
  未读总数、源数量、服务端时间与版本号；`GET /api/tasks/<id>` 查询单个任务。
  只读、无副作用，未登录时返回 JSON 401（不再把 `fetch()` 重定向到登录页）。
- *`GET /api/status`: returns running and recently finished background fetch tasks, the unread total, the feed count, server time and the version. `GET /api/tasks/<id>` looks up a single task. Read-only, and when logged out it answers with a JSON 401 instead of redirecting a `fetch()` to the HTML login page.*

- **前端轮询**：首页每 5 秒轮询一次接口，显示「正在抓取：某源」/「已抓到 N 篇」，
  并在一次抓取刚结束时自动刷新页面——添加源之后不用再手动刷新就能看到新文章。
- *Front-end polling: the index page polls every five seconds, shows "Fetching: feed" or "Fetched N new articles", and reloads itself when a fetch finishes, so new articles appear without a manual refresh.*

- **并发上限 `tasks.max_concurrent`（默认 5）**：后台任务达到上限时，
  「添加源」退回同步抓取、定时抓取跳过本轮，而不是无限起线程。
- *Concurrency cap `tasks.max_concurrent` (default 5): once the limit is reached, adding a feed falls back to a synchronous fetch and scheduled runs are skipped instead of spawning unbounded threads.*

### 修复 / Fixed

- **明文口令每次登录都重新派生哈希**：配置里写 `auth.password` 时，
  `generate_password_hash`（故意很慢）在每次登录尝试时都会再跑一遍；现在派生一次并缓存。
- *Plaintext passwords were re-hashed on every login: with `auth.password` configured, `generate_password_hash` (deliberately slow) ran again on every attempt; it is now derived once and cached.*

- **失败记录表从不清理**：`LoginThrottle` 以来源 IP 为键，键只增不减，长期运行会持续占内存；
  现在定期清理过期项，并给键数量设上限。
- *The failure table was never pruned: `LoginThrottle` keyed entries by client address and only ever grew. Expired entries are now pruned periodically and the key count is capped.*

- **`/api/` 未登录时返回 HTML 重定向**：轮询脚本会拿到登录页 HTML 而不是可解析的响应；
  现在统一返回 JSON 401，前端据此刷新页面重新登录。
- *`/api/` returned an HTML redirect when logged out: the polling script received the login page instead of a parseable response. It now returns a JSON 401 and the script reloads the page to sign in again.*

- **`retention.py` 里的动态 import**：`__import__("datetime").timedelta(...)` 改为正常的模块级导入。
- *Dynamic import in `retention.py`: `__import__("datetime").timedelta(...)` replaced with a normal module-level import.*

- **未读统计加了 3 秒短缓存**：页面每 5 秒轮询一次，避免把分组统计压到每次轮询上。
- *Unread counts gained a three-second cache so the five-second polling does not run the grouping query on every request.*

- **打包遗漏（第四次）**：补回 `.dockerignore`、`.gitignore` 运行时项，删除 `app/.dockerfile`。
- *Packaging gaps, fourth time: restored `.dockerignore` and the `.gitignore` runtime rules, removed `app/.dockerfile`.*

> **本轮开发中自己引入并被测试抓住的缺陷**：给 `LoginThrottle` 加清理逻辑时，
> `_trim()` 会把空窗口从字典里删掉，于是 `setdefault` 新建的窗口被删后，
> 调用方 append 的是游离的 `deque`——**首次失败根本记不进去，限流直接失效**。
> 已修复，并由 `test_login_throttle_prunes_stale_entries` 与登录限流用例双重覆盖。
>
> **A bug introduced and caught during this round**: while adding pruning to `LoginThrottle`,
> `_trim()` deleted empty windows from the dict, so the window created by `setdefault` was
> removed and the caller appended to a detached `deque` — **the first failure was never
> recorded and throttling silently stopped working**. Fixed, and covered by both
> `test_login_throttle_prunes_stale_entries` and the login-throttling test.

### 测试 / Tests

| 套件 / Suite | 结果 / Result |
|---|---|
| `tests/test_bugfixes.py`（30 例 / cases） | 30 / 30 |
| `tests/test_v13_bugs.py`（8 例 / cases） | 8 / 8 |
| `tests/test_v14_bugs.py`（7 例 / cases） | 7 / 7 |
| `tests/test_v2_bugs.py`（16 例 / cases） | 16 / 16 |
| `tests/test_v202_bugs.py`（本轮新增 14 例 / 14 new cases） | 14 / 14 |
| `tests/test_e2e_smoke.py`（端到端 / end-to-end） | 通过 / passed |
| `tests/test_debug_reloader.py`（进程级 / process-level） | 调度器启动 1 次 / 1 scheduler |

## [2.0.1] - 2026-10-07

第四轮审查 + 功能版本：修复 **5 项缺陷**、新增 **5 项功能**，并把版本号收敛到单一来源。
Fourth audit and feature release: **5 bugs fixed**, **5 features added**, and the version number now has a single source of truth.

> 你要求发到 v2.0.1。主版本升到 2 是因为「登录鉴权 + 首次抓取改为后台」属于行为变更，
> 详见下方 2.0.0 小节。
> You asked for v2.0.1. The major version moved to 2 because authentication and the asynchronous
> first fetch change behaviour — see the 2.0.0 section below.

### 新增功能 / Added

- **登录鉴权（单用户）**：`config.yaml` 配置 `auth.password_hash`（生成方式
  `python -m app.auth <password>`），或用环境变量 `RSS_AGGREGATOR_PASSWORD`；
  未配置口令时鉴权自动关闭并在启动日志里给出醒目警告，不会把现有部署锁在门外。
  同一来源连续失败 5 次会锁定 5 分钟，抵挡在线爆破。
- *Single-user login: set `auth.password_hash` in `config.yaml` (generate it with `python -m app.auth <password>`) or provide `RSS_AGGREGATOR_PASSWORD`. When no password is configured, authentication stays off and a prominent warning is logged, so existing deployments are not locked out. Five consecutive failures from one source trigger a five-minute lockout.*

- **订阅源编辑与暂停**：可修改名称 / 分类 / 更新间隔，也可暂停某个源
  （暂停后不再调度，但保留已抓到的文章）。README 与翻译表里一直写着 `edit`，
  但此前没有对应实现。
- *Edit and pause feeds: change name, category and interval, or pause a feed (pausing stops scheduling but keeps the articles already fetched). The README and the translation table had advertised `edit` for a long time without an implementation.*

- **未读统计**：首页显示全局未读总数与每个源的未读数，未读列表用上了新的复合索引。
- *Unread counters: the index shows a global unread total and a per-feed unread count, backed by a new composite index.*

- **文章保留策略**：`retention.max_articles_per_source` / `retention.max_age_days`
  在每次抓取后自动裁剪，避免自托管实例的数据库无限膨胀。
- *Article retention: `retention.max_articles_per_source` and `retention.max_age_days` trim articles after each fetch so a self-hosted instance does not grow without bound.*

- **首次抓取改为后台执行**：`fetch.initial_async`（默认开启）。原来添加源会在请求里
  同步抓取，最坏要等「网络重试 × 超时 + 全文抽取配额」几十秒。
- *Asynchronous first fetch: `fetch.initial_async` (on by default). Adding a feed used to fetch synchronously inside the request, worst case tens of seconds of retries plus full-text extraction.*

### 修复 / Fixed

- **`fetch.max_entries` 会永久丢文章**：原来直接切 `feed.entries[:N]`，一个源一次发布 200 条时，
  第 51 条之后的内容被静默丢弃、再也不会入库。现在遍历全部条目，上限只约束**本次新增条数**，
  剩下的留给后续抓取补齐。
- *`fetch.max_entries` permanently dropped articles: the code sliced `feed.entries[:N]`, so when a feed published 200 items the ones after the 50th were silently discarded forever. It now walks every entry and the cap only limits how many new articles are stored per run; the rest are picked up on later fetches.*

- **老数据库升级会直接报错**：`db.create_all()` 不会给已有表补列，新增 `source.enabled` 后
  老库一启动就因缺列失败。`app/schema.py` 现在会幂等补列（`ALTER TABLE ... ADD COLUMN`）
  与补索引。
- *Upgrading an existing database failed outright: `db.create_all()` never adds columns to existing tables, so the new `source.enabled` column would break every old database on start. `app/schema.py` now backfills missing columns (`ALTER TABLE ... ADD COLUMN`) and indexes idempotently.*

- **会话 Cookie 与请求体缺少加固**：`SESSION_COOKIE_SAMESITE = None`、`MAX_CONTENT_LENGTH = None`
  在 Flask 默认配置里**已经存在**，用 `setdefault` 根本改不动——现在显式设为
  `Lax` / `HttpOnly`，并给请求体加上限（默认 8 MB），超限返回 413。
- *Session cookies and request bodies were not hardened: `SESSION_COOKIE_SAMESITE = None` and `MAX_CONTENT_LENGTH = None` already exist in Flask's default config, so `setdefault` silently did nothing — they are now assigned explicitly (`Lax`, `HttpOnly`), and request bodies are capped (8 MB by default) with a 413 response.*

- **模板里的带参翻译会 500**：`_('unread_total', count=3)` 这类调用要求翻译函数接受关键字参数，
  原来只接受一个 `key`，一渲染就抛 `TypeError`。
- *Parameterised translations crashed the page: calls like `_('unread_total', count=3)` need the translator to accept keyword arguments; the old lambda accepted only `key` and raised `TypeError` while rendering.*

- **应用工厂在上下文之外读配置**：判断「是否启用鉴权」时用了 `current_app`，
  在 `create_app()` 阶段会抛 `RuntimeError: Working outside of application context`。
- *The app factory read config outside a context: the authentication check used `current_app`, which raises `RuntimeError: Working outside of application context` during `create_app()`.*

- **调度器时区配置从未生效**：`app.timezone` 一直被读进配置却没人使用，现在真正传给
  `BackgroundScheduler`（写错时回退系统时区并告警）。
- *The configured scheduler timezone was never applied: `app.timezone` was loaded but unused; it is now passed to `BackgroundScheduler` (falling back to the system timezone with a warning if invalid).*

- **打包遗漏（第三次）**：补回 `.dockerignore`、`.gitignore` 运行时项，删除 `app/.dockerfile`。
- *Packaging gaps, third time: restored `.dockerignore` and the `.gitignore` runtime rules, removed `app/.dockerfile`.*

### 版本号 / Version

- 新增 `app/version.py` 作为版本号唯一来源，`/healthz` 与页面页脚都会显示它；
  测试会校验它与 `CHANGELOG.md`、两份 README 一致。
- *`app/version.py` is now the single source of truth; `/healthz` and the page footer expose it, and a test asserts it matches `CHANGELOG.md` and both READMEs.*

### 测试 / Tests

| 套件 / Suite | 结果 / Result |
|---|---|
| `tests/test_bugfixes.py`（30 例 / cases） | 30 / 30 |
| `tests/test_v13_bugs.py`（8 例 / cases） | 8 / 8 |
| `tests/test_v14_bugs.py`（7 例 / cases） | 7 / 7 |
| `tests/test_v2_bugs.py`（本轮新增 16 例 / 16 new cases） | 16 / 16 |
| `tests/test_e2e_smoke.py`（端到端 / end-to-end） | 通过 / passed |
| `tests/test_debug_reloader.py`（进程级 / process-level） | 调度器启动 1 次 / 1 scheduler |

---

## [2.0.0] - 2026-10-07

**破坏性变更汇总（自 1.x 起）**。本次没有单独发布 2.0.0，2.0.1 直接包含下列全部变更，
这里列出是为了说明主版本号为何升到 2。
**Summary of breaking changes since 1.x.** No 2.0.0 release was published separately; 2.0.1 includes everything below. This section exists to explain the major version bump.

- **登录鉴权**：一旦配置口令，所有页面与接口都要求登录（`/healthz` 保持公开）。
- *Authentication: once a password is configured, every page and endpoint requires a login (`/healthz` stays public).*
- **首次抓取异步化**：`POST /add_source` 立即返回，抓取在后台完成，页面上的文章会稍后出现。
- *Asynchronous first fetch: `POST /add_source` returns immediately; the fetch happens in the background and articles appear shortly after.*
- **删除源 / 刷新源 / 标记已读未读只接受 POST**（1.3 起），跨站 POST 返回 403。
- *State-changing endpoints only accept POST (since 1.3) and cross-site POSTs return 403.*
- **数据库默认路径**：`sqlite:///rss.db` → `sqlite:///data/rss.db`（容器内即挂载卷 `/app/data`）。
- *Default database path: `sqlite:///rss.db` → `sqlite:///data/rss.db` (i.e. `/app/data` in the container).*
- **默认拒绝内网抓取**：需要内网源时设置 `security.allow_private_networks: true`。
- *Internal addresses are rejected by default: opt in with `security.allow_private_networks: true`.*
- **全文抽取默认每次最多 5 篇**；`fetch.max_entries` 语义改为「每次新增上限」。
- *Full-text extraction defaults to 5 articles per run, and `fetch.max_entries` now means "max new articles per run".*
- **配置项类型写错会直接启动失败并指明位置**（`ConfigError`）。
- *A wrongly typed config value now fails startup with a `ConfigError` naming the offending key.*

---

## [1.5.0] - 2026-10-07

第三轮审查版本：修复 **6 项缺陷**（含一处可稳定触发 500 的输入处理问题），并补回 v1.4 上传时再次丢失的文件。
Third audit release: **6 bugs fixed** (including input handling that reliably caused a 500), plus files that went missing again during the v1.4 upload.

### 安全 / Security

- **`next` 参数里的控制字符会打崩请求**：只要在「标记已读」请求中把 `next` 填成含换行的值，
  Werkzeug 的响应头注入检查就会抛 `ValueError: Header values must not contain newline characters`，
  请求返回 500。现在 `_local_redirect` 直接拒绝含控制字符的目标，回落到首页。
- *Control characters in the `next` parameter crashed the request: posting a `next` value containing a newline made Werkzeug's header-injection check raise `ValueError: Header values must not contain newline characters`, returning a 500. `_local_redirect` now rejects targets containing control characters and falls back to the index page.*

### 修复 / Fixed

- **超长订阅地址被静默截断**：624 字符的地址被截成 500 字符入库，随后按这个「另一个地址」去抓取
  （实测返回 HTTP 404）。现在超过列宽直接拒绝并提示，不再截断。
- *Oversized feed URLs were silently truncated: a 624-character URL was stored as 500 characters and then fetched in that truncated form (observed as HTTP 404). Over-long URLs are now rejected with a message instead of truncated.*

- **超长文章链接被截断入库**：feed 里超过 1000 字符的链接会被截成一个无效地址存下来；
  现在跳过该条并记录日志。
- *Oversized article links were truncated: links longer than 1000 characters were stored truncated, producing an invalid URL; those entries are now skipped and logged.*

- **配置写错时报错不指明位置**：`server.port: "abc"` 之前只报
  `ValueError: invalid literal for int() with base 10: 'abc'`。现在抛 `ConfigError`，
  指明配置项、当前值与配置文件路径，并校验端口范围、超时/重试下限与日志级别。
- *Unclear errors on invalid configuration: `server.port: "abc"` used to produce only `ValueError: invalid literal for int() with base 10: 'abc'`. It now raises `ConfigError` naming the key, the offending value and the config file, and validates port ranges, timeout/retry minimums and the log level.*

- **用户可见提示没有本地化**：中文界面下仍然显示 `Feed URL is required.`，
  英文界面下反而出现硬编码的中文提示；现在所有提示都走 i18n。
- *User-facing messages were not localized: the Chinese UI still showed `Feed URL is required.` while the English UI showed hard-coded Chinese; every message now goes through i18n.*

- **把内部异常原文显示给用户**：抓取失败时提示里带着
*`HTTPConnectionPool(...) Max retries exceeded ... Errno 11001`。*
  现在只提示「失败，详见日志」，细节留在日志里。
- *Raw internal exceptions were shown to users: a failed fetch displayed `HTTPConnectionPool(...) Max retries exceeded ... Errno 11001`. Users now see "failed, see the log" while the details stay in the log.*

### 修复 · 上传时再次丢失的文件 / Fixed — Files lost again during upload

- 补回 `.dockerignore`（网页上传容易漏掉这类点文件）。
- *Restored `.dockerignore` (the web upload tends to skip dotfiles like this one).*
- 补回 `CHANGELOG.md`：v1.4 的提交（`Delete CHANGELOG.md`）把它删掉了。
- *Restored `CHANGELOG.md`: the v1.4 commit named `Delete CHANGELOG.md` removed it.*
- 删除 `app/.dockerfile`：网页上传无法删除文件，所以它一直残留。
- *Removed `app/.dockerfile`: the web upload cannot delete files, so it kept surviving.*
- 补回 `.gitignore` 中的运行时忽略项（`data/`、`*.db`、`*.sqlite3`、`*.log`、`logs/`）。
- *Restored the runtime ignore rules in `.gitignore` (`data/`, `*.db`, `*.sqlite3`, `*.log`, `logs/`).*
- **新增仓库布局断言**（`tests/test_v14_bugs.py`）：上列任一文件缺失、或 `app/.dockerfile` 仍然存在，
  测试就会失败，避免再次静默丢失。
- *Added repository-layout assertions (`tests/test_v14_bugs.py`): the suite fails if any of the files above is missing or if `app/.dockerfile` still exists, so this cannot regress silently again.*

> **提示**：GitHub 网页上传只能新增/覆盖文件，**不能删除文件**，也容易漏掉 `.dockerignore` 这类点文件。
> 建议改用 `git` 命令行提交（见 `提交到GitHub-说明.md`），提交后跑一次 `python tests/test_v14_bugs.py` 即可确认没有丢文件。
>
> **Note**: GitHub's web upload can only add or overwrite files — it **cannot delete** them, and it tends to skip dotfiles such as `.dockerignore`. Prefer committing with the `git` CLI (see `提交到GitHub-说明.md`), then run `python tests/test_v14_bugs.py` to confirm nothing was dropped.

### 测试 / Tests

| 套件 / Suite | 修复前 / Before | 修复后 / After |
|---|---|---|
| `tests/test_bugfixes.py`（第一轮回归，30 例 / first round, 30 cases） | 30 / 30 | 30 / 30 |
| `tests/test_v13_bugs.py`（第二轮，8 例 / second round, 8 cases） | 8 / 8 | 8 / 8 |
| `tests/test_v14_bugs.py`（本轮，7 例 / this round, 7 cases） | **0 / 7** | **7 / 7** |
| `tests/test_e2e_smoke.py`（端到端 / end-to-end） | 通过 / passed | 通过 / passed |
| `tests/test_debug_reloader.py`（进程级 / process-level） | 2 个调度器 / 2 schedulers | 1 个调度器 / 1 scheduler |

## [1.4.0] - 2026-10-07

第二轮审查版本：在 v1.3 基础上又修复 **8 项缺陷**，其中包含一个可绕过 SSRF 防护的安全漏洞。
Second audit release: **8 more bugs fixed** on top of v1.3, including a security hole that let SSRF protection be bypassed.

新增 8 个针对性用例与 1 个真实进程级验证脚本，全部通过。
*8 new targeted test cases and 1 real process-level verification script were added; all of them pass.*

### 安全 / Security

- **修复可绕过 SSRF 防护的重定向漏洞（高危）**：原来只校验订阅地址本身，而 `requests` 默认自动跟随重定向；
  一个公网 feed 只要返回 `302 Location: http://169.254.169.254/...` 就能让服务端去访问内网，防护形同虚设。
  现在改为不自动跟随重定向，逐跳校验后再跳（最多 5 跳），正文抽取路径同样处理。
- *Fixed a redirect hole that bypassed SSRF protection (high severity): only the feed URL itself was validated, while `requests` follows redirects by default; a public feed returning `302 Location: http://169.254.169.254/...` was enough to make the server reach the internal network, leaving the protection useless.*
*Redirects are no longer followed automatically: every hop is re-validated before it is taken (at most 5 hops), and the full-text extraction path is handled the same way.*

- **限制响应体大小**：恶意源可以返回几十 GB 响应，原来会被整份读入内存导致进程被打爆。
  新增 `fetch.max_bytes`（默认 8 MB）与 `fulltext.max_bytes`（默认 2 MB），超出即截断。
- *Response size is now bounded: a malicious feed could return tens of GB, and the whole body used to be read into memory, killing the process.*
*New `fetch.max_bytes` (8 MB by default) and `fulltext.max_bytes` (2 MB by default); anything larger is truncated.*

### 修复 / Fixed

- **调试模式 / 多进程下调度器重复启动**：`flask run --debug` 会派生父/子两个进程，两者都会执行引导逻辑；
  原来只判断配置里的 `server.debug`，而 `--debug` 时该值仍是 `false`，实测两个进程各起一个调度器（重复抓取、重复发信）。
  现在同时判断 `FLASK_DEBUG` 环境变量与 `app.debug`，并新增逐进程开关 `RSS_AGGREGATOR_SCHEDULER=off`（多 worker 部署时只让一个进程跑调度器）。
- *The scheduler started twice under debug mode / multiple processes: `flask run --debug` forks a parent and a child process, and both ran the bootstrap logic; the old check only looked at `server.debug`, which is still `false` under `--debug`, so both processes started a scheduler (duplicate fetching and duplicate emails).*
*The check now also considers the `FLASK_DEBUG` environment variable and `app.debug`, and a per-process switch `RSS_AGGREGATOR_SCHEDULER=off` was added (run the scheduler in only one process when deploying multiple workers).*

- **`/healthz` 不校验数据库**：原来无条件返回 `ok`，数据库或表结构损坏时容器仍被判定为健康、不会重启；现在会真的查询 `source` / `article` 表，失败返回 503。
- *`/healthz` did not check the database: it always returned `ok`, so a container with a broken database or schema was still reported healthy and never restarted; it now really queries the `source` and `article` tables and returns 503 on failure.*

- **`read` 为 NULL 的文章在「只看未读」里消失**：过滤条件只有 `read IS false`，历史数据或外部写入的 NULL 行会被静默隐藏；现在 NULL 与 false 一并视为未读。
- *Articles with `read = NULL` disappeared from "Unread only": the filter was `read IS false`, silently hiding NULL rows from legacy data or external writers; NULL is now treated as unread together with false.*

- **通知邮件列出并未入库的文章**：并发冲突导致部分文章被跳过时，邮件正文仍会列出全部候选条目；现在只列出真正写入数据库的文章。
- *Notification emails listed articles that were never stored: when a concurrency conflict skipped some entries, the email body still listed every candidate; it now lists only the articles actually written to the database.*

- **正文抽取按原始字节解析**：交给 BeautifulSoup 的是响应字节而非 `response.text`，由它按 meta/BOM 判断编码，避免 GBK 等页面正文乱码。
- *Full-text extraction parses raw bytes: BeautifulSoup receives the response bytes instead of `response.text`, letting it detect the encoding from meta tags or the BOM and avoiding mojibake on GBK and similar pages.*

### 修复 · 打包遗漏（v1.3 上传时丢失）/ Fixed — Packaging gaps (lost during the v1.3 upload)

- 补回 `.dockerignore`（缺失会把 `.git`、本地数据库打进镜像）。
- *Restored `.dockerignore` (without it, `.git` and local databases were baked into the image).*

- 补回 `.gitignore` 中的运行时忽略项（`data/`、`*.db`、`*.sqlite3`、`*.log`、`logs/`）。
- *Restored the runtime ignore rules in `.gitignore` (`data/`, `*.db`, `*.sqlite3`, `*.log`, `logs/`).*

- 删除 `app/.dockerfile`：它已被仓库根目录的 `Dockerfile` 取代，留着会让 `docker build` 的行为取决于使用哪一份，容易误构建。
- *Removed `app/.dockerfile`: it was superseded by the root `Dockerfile`, and keeping both made `docker build` depend on which one was used, inviting broken builds.*

- 补上 `tests/` 测试目录（v1.3 未包含）。
- *Restored the `tests/` directory (missing in v1.3).*

### 测试 / Tests

| 套件 / Suite | 结果 / Result |
|---|---|
| `tests/test_bugfixes.py`（第一轮回归，30 例 / first round, 30 cases） | 30 / 30 通过 / passed |
| `tests/test_v13_bugs.py`（本轮新增，8 例 / new this round, 8 cases） | 8 / 8 通过 / passed |
| `tests/test_e2e_smoke.py`（端到端 / end-to-end） | 21 / 21 通过 / passed |
| `tests/test_debug_reloader.py`（`flask run --debug` 进程级验证 / process-level check） | 修复前 2 个调度器 → 修复后 1 个 / 2 schedulers before → 1 after |

测试随仓库一起分发，只用标准库 `unittest.mock`，不引入额外依赖：
*Tests ship with the repository and use only the standard-library `unittest.mock`, adding no extra dependencies:*

```bash
python tests/test_bugfixes.py        # 第一轮 30 项回归 / first round, 30 regression cases
python tests/test_v13_bugs.py        # 本轮 8 项 / this round, 8 cases
python tests/test_e2e_smoke.py       # 端到端（会真的起一次服务）/ end-to-end (starts a real server)
python tests/test_debug_reloader.py  # 进程级：确认调度器只启动一次 / confirms the scheduler starts once
```

镜像里不包含 `tests/`（见 `.dockerignore`）。
*The image does not contain `tests/` (see `.dockerignore`).*

Dockerfile 在构建期额外做一次模块导入检查，确保镜像内所有模块都能正常加载。
*The Dockerfile additionally performs an import check at build time so that every module in the image loads correctly.*

### 配置新增 / Configuration

```yaml
fetch:
  max_bytes: 8388608       # feed 响应体上限（字节）/ max feed response size in bytes
fulltext:
  max_bytes: 2097152       # 文章页响应体上限（字节）/ max article page size in bytes
```

多进程部署时，除运行调度器的那个进程外，其余进程设置环境变量 `RSS_AGGREGATOR_SCHEDULER=off`。
*When deploying multiple processes, set `RSS_AGGREGATOR_SCHEDULER=off` in every process except the one that runs the scheduler.*

---

## [1.3.0] - 2026-10-07

本次为缺陷修复版本：共修复 **30 项缺陷**，其中 7 项导致程序在修复前**完全无法使用**。
Bug-fix release: **30 bugs fixed**, 7 of which made the application **completely unusable** before this release.

同时新增 30 个回归用例与 21 项端到端冒烟检查，全部通过。
*30 regression cases and 21 end-to-end smoke checks were added; all of them pass.*

### 修复 · 致命（修复前程序不可用）/ Fixed — Critical (the app was unusable)

- **`create_app()` 必然崩溃，应用无法启动**：`app/config.py` 的 `_load_config()` 把配置写在实例属性上，而 `get()` / `to_flask_config()` 读的是类属性（恒为 `None`），导致 `to_flask_config()` 抛 `TypeError: argument of type 'NoneType' is not iterable`。
- *`create_app()` always crashed, so the app could not start: `_load_config()` in `app/config.py` stored the config on an instance attribute while `get()` and `to_flask_config()` read the class attribute (always `None`), making `to_flask_config()` raise `TypeError: argument of type 'NoneType' is not iterable`.*

- **`ConfigLoader.get()` 恒返回默认值**：同上的类/实例属性错位；异常被 `except (KeyError, TypeError)` 静默吞掉，所有通过它读取的配置都失效。
- *`ConfigLoader.get()` always returned the default value: the same class/instance attribute mismatch; the exception was silently swallowed by `except (KeyError, TypeError)`, so every setting read through it was lost.*

- **每个页面都返回 500**：模板位于 `app/web/templates/`，但蓝图未声明 `template_folder`，Jinja 只会在 `app/templates/` 查找 → `TemplateNotFound: index.html`。
- *Every page returned 500: the templates live in `app/web/templates/`, but the blueprint did not declare `template_folder`, so Jinja only looked in `app/templates/` → `TemplateNotFound: index.html`.*

- **`flash()` 一律 500**：从未设置 `SECRET_KEY`，`RuntimeError: The session is unavailable because no secret key was set`，表现为「添加源」写库成功却返回 500。
- *`flash()` always returned 500: `SECRET_KEY` was never set, giving `RuntimeError: The session is unavailable because no secret key was set`; adding a source wrote to the database but still answered 500.*

- **定时抓取 100% 失败**：`fetch_source` 被直接交给 APScheduler，而应用上下文只在注册任务时推入；任务在调度线程执行时 `Source.query` 抛 `RuntimeError: Working outside of application context`。
- *Scheduled fetching failed 100% of the time: `fetch_source` was handed straight to APScheduler while the application context was only pushed while registering jobs; when the task ran on the scheduler thread, `Source.query` raised `RuntimeError: Working outside of application context`.*

- **OPML 导入必然失败**：使用了 lxml 专有的 `outline.getparent()`，而模块导入的是标准库 `xml.etree.ElementTree`，异常被宽泛捕获后恒返回 `(0, 1)`。
- *OPML import always failed: it called `outline.getparent()`, which is lxml-specific, while the module imported the standard-library `xml.etree.ElementTree`; the broad `except` swallowed the error and it always returned `(0, 1)`.*

- **抓取失败不回滚**：失败分支只记日志便返回，已 `add` 未提交的文章残留在 session 中，会被之后任意一次 `commit()` 悄悄写进数据库。
- *A failed fetch did not roll back: the failure branch only logged and returned, leaving added-but-uncommitted articles in the session to be silently written by any later `commit()`.*

### 修复 · 安全 / Fixed — Security

- **新增 SSRF 防护**（`app/urlsafety.py`）：只允许 http/https，拒绝回环、私有、链路本地与保留地址；已接入抓取、正文抽取、OPML 导入、新增源四条路径。纯内网场景可用 `security.allow_private_networks` 放开。
- *Added SSRF protection (`app/urlsafety.py`): only http/https is allowed, and loopback, private, link-local and reserved addresses are rejected; it is wired into fetching, full-text extraction, OPML import and adding a source. For internal-only setups it can be relaxed with `security.allow_private_networks`.*

- **改状态的接口不再接受 GET**：`delete_source` / `refresh_source` 由 GET 改为 POST（原来浏览器预取、`<img>` 标签或爬虫即可删库）。
- *State-changing endpoints no longer accept GET: `delete_source` and `refresh_source` moved from GET to POST (previously browser prefetching, an `<img>` tag or a crawler could delete data).*

- **新增跨站请求来源校验**（`app/security.py`）：POST 的 `Origin`/`Referer` 与本站不一致直接 403，可通过 `security.csrf_origin_check` 关闭。
- *Added a cross-site origin check (`app/security.py`): a POST whose `Origin`/`Referer` does not match this site is rejected with 403; it can be disabled with `security.csrf_origin_check`.*

- **转义 LIKE 通配符**：原来用户输入 `%` 会退化成全表匹配，`_` 会匹配任意单字符。
- *Escaped LIKE wildcards: a user-supplied `%` used to degrade into a full-table match, and `_` matched any single character.*

### 修复 · 数据正确性 / Fixed — Data correctness

- **`Article.link` 增加唯一索引**：原来只靠「先查再插」去重，手动刷新（请求线程）与定时任务（调度线程）并发时会重复入库。
- *Added a unique index on `Article.link`: de-duplication relied on check-then-insert, so a manual refresh (request thread) racing a scheduled job (scheduler thread) inserted duplicates.*

- **并发冲突降级重试**：批量提交撞唯一约束时改为逐条 savepoint 重试，不再整批失败。
- *Graceful retry on concurrency conflicts: when a bulk commit hits the unique constraint it now falls back to per-row savepoint retries instead of failing the whole batch.*

- **新增 `app/schema.py`**：为已有数据库幂等补索引，并先清理历史重复文章（同一 `link` 保留 id 最小的一条），删除条数写入日志。
- *Added `app/schema.py`: it idempotently backfills indexes on an existing database and first removes historical duplicate articles (keeping the lowest id per `link`), logging how many rows were deleted.*

- **去重查询由 N+1 改为一次批量查询**（按 400 分批，避开 SQLite 变量上限）。
- *De-duplication switched from N+1 queries to one batched query (chunked by 400 to stay under the SQLite variable limit).*

### 修复 · 健壮性与性能 / Fixed — Robustness and performance

- **新增/导入的源立即注册调度任务**（原来必须重启才会自动更新）。
- *Newly added or imported sources are scheduled immediately (previously automatic updates only began after a restart).*

- **全文抽取加配额与超时**：原来每个没有 `content` 的条目都同步抓一次网页，单次请求最坏可阻塞 50 × 10 秒；现由 `fulltext.enabled` / `max_per_fetch` / `timeout` 控制。
- *Full-text extraction gained a quota and timeouts: it used to fetch one web page synchronously per entry lacking `content`, blocking a single request for up to 50 × 10 seconds; it is now governed by `fulltext.enabled` / `max_per_fetch` / `timeout`.*

- **`interval` 容错解析并强制 ≥ 5 分钟**（原来非数字直接 500，0/负数注册非法任务）。
- *`interval` is parsed tolerantly and clamped to at least 5 minutes (a non-numeric value used to cause a 500, and 0 or negative values registered invalid jobs).*

- **重复 URL 友好提示**，不再抛 `IntegrityError` 500。
- *Duplicate URLs now produce a friendly message instead of an `IntegrityError` 500.*

- **分页链接保留查询条件**：原来用 `request.view_args`，把 `q` / `source_id` / `unread` / `lang` 全丢掉，搜索翻到第二页会变成全量列表。
- *Pagination links keep the query conditions: they used `request.view_args`, dropping `q` / `source_id` / `unread` / `lang`, so page two of a search turned into the full list.*

- **`unread` 过滤形成闭环**：新增「标记已读 / 标记未读」接口与按钮（原来 `Article.read` 永远是 `False`）。
- *The `unread` filter became a closed loop: "mark as read" and "mark as unread" endpoints and buttons were added (previously `Article.read` was always `False`).*

- **`init_scheduler` 尊重 `scheduler.enabled`**，并在调试重载器父进程中不启动，避免起两个调度器重复抓取。
- *`init_scheduler` honours `scheduler.enabled` and no longer starts in the debug reloader's parent process, avoiding two schedulers fetching twice.*

- **引导逻辑移出 `__main__` 分支**：用 gunicorn/uwsgi（`main:app`）或 `flask run` 启动时同样会建表（原来首个请求报 no such table）。
- *Bootstrap logic moved out of the `__main__` block: starting with gunicorn/uwsgi (`main:app`) or `flask run` now creates the tables too (the first request used to fail with "no such table").*

- **日志只配置一次**：支持绝对路径与 UTF-8，并让 `app.logger` 只做透传，消除每条日志被输出两次的问题。
- *Logging is configured once: it supports absolute paths and UTF-8, and `app.logger` now only propagates, eliminating every log line being printed twice.*

- **调度器实例移入 `app/scheduler.py`**：同名子模块会把包属性 `app.scheduler` 覆盖成模块对象，导致 `from app import scheduler` 拿到模块而非实例。
- *The scheduler instance moved into `app/scheduler.py`: the same-named submodule overwrote the package attribute `app.scheduler` with a module object, so `from app import scheduler` yielded a module instead of the instance.*

- **邮件通知支持多收件人**（逗号/分号分隔）、显式 `ehlo()`、配置不全时明确报错。
- *Email notifications support multiple recipients (comma or semicolon separated), call `ehlo()` explicitly, and report a clear error when the configuration is incomplete.*

- **时间统一为 naive UTC**，避开 Python 3.12 起废弃的 `datetime.utcnow()`。
- *Timestamps are uniformly naive UTC, avoiding `datetime.utcnow()`, deprecated since Python 3.12.*

- **页面显示 `app.name`**：原来模板只取 i18n 字典，配置里的应用名配了也不会显示。
- *The page shows `app.name`: the template only read the i18n dictionary, so the application name from the config never appeared.*

### 修复 · 部署与配置 / Fixed — Deployment and configuration

- **`Dockerfile` 移到仓库根目录**：原来位于 `app/.dockerfile`，而 compose 使用 `build: .`，`docker compose build` 必然失败。
- *`Dockerfile` moved to the repository root: it lived at `app/.dockerfile` while compose uses `build: .`, so `docker compose build` always failed.*

- **数据库不再随容器重启丢失**：`sqlite:///rss.db` 是相对路径，Flask-SQLAlchemy 3.x 会解析到 instance 目录（`/app/instance/rss.db`），而 compose 只挂载了 `./data:/app/data`；现改为 `sqlite:///data/rss.db`，并在代码中把相对 SQLite 路径锚定到项目根目录（容器内即 `/app/data`）。
- *The database no longer disappears when the container restarts: `sqlite:///rss.db` is a relative path that Flask-SQLAlchemy 3.x resolves into the instance folder (`/app/instance/rss.db`), while compose only mounts `./data:/app/data`; it is now `sqlite:///data/rss.db`, and the code anchors relative SQLite paths to the project root (i.e. `/app/data` inside the container).*

- **新增 `.dockerignore`**：避免把 `.git`、本地数据库、`__pycache__` 打进镜像。
- *Added `.dockerignore`: keeps `.git`, local databases and `__pycache__` out of the image.*

- **`docker-compose.yaml`**：移除已废弃的 `version` 字段，补充时区环境变量。
- *`docker-compose.yaml`: removed the obsolete `version` field and added a timezone environment variable.*

- **修正 README 与仓库不一致之处**：补上缺失的 `CHANGELOG.md`，改正 `docker-compose.yml` → `docker-compose.yaml`，更新项目结构与配置示例，并显著提示「本项目无鉴权，请勿直接暴露公网」。
- *Fixed README inconsistencies: added the missing `CHANGELOG.md`, corrected `docker-compose.yml` to `docker-compose.yaml`, updated the project structure and configuration examples, and made the "this project has no authentication, do not expose it publicly" warning prominent.*

### 新增 / Added

- `app/urlsafety.py` — 出站 URL 安全校验（SSRF 防护）。
- *`app/urlsafety.py` — outbound URL safety checks (SSRF protection).*

- `app/security.py` — 跨站请求来源校验。
- *`app/security.py` — cross-site request origin check.*

- `app/schema.py` — 建表、幂等补索引、清理重复数据。
- *`app/schema.py` — table creation, idempotent index backfill, duplicate cleanup.*

- `Dockerfile`（仓库根目录）、`.dockerignore`。
- *`Dockerfile` (repository root) and `.dockerignore`.*

- `/healthz` 健康检查路由，以及容器 `HEALTHCHECK`。
- *The `/healthz` health-check route and a container `HEALTHCHECK`.*

- `tests/test_bugfixes.py` — 30 个回归用例，`python tests/test_bugfixes.py` 直接运行。
- *`tests/test_bugfixes.py` — 30 regression cases, run directly with `python tests/test_bugfixes.py`.*

- `tests/test_e2e_smoke.py` — 端到端冒烟：真启动 `main.py`、真发 HTTP、真抓本地 RSS 源。
- *`tests/test_e2e_smoke.py` — end-to-end smoke test: really starts `main.py`, really sends HTTP, really fetches a local RSS feed.*

### 变更（可能影响已有部署）/ Changed (may affect existing deployments)

- **数据库默认路径**：`sqlite:///rss.db` → `sqlite:///data/rss.db`。升级时请把旧库文件移动到 `data/rss.db`，或在 `config.yaml` 中写回原路径。
- *Default database path: `sqlite:///rss.db` → `sqlite:///data/rss.db`. When upgrading, move the old database file to `data/rss.db` or point `config.yaml` back at the original path.*

- **接口方法**：删除源、刷新源、标记已读/未读改为 **POST**。
- *Endpoint methods: deleting a source, refreshing a source, and marking read/unread are now POST.*

- **默认拒绝内网抓取**：需要订阅内网源时设置 `security.allow_private_networks: true`。
- *Internal addresses are rejected by default: set `security.allow_private_networks: true` if you subscribe to internal feeds.*

- **全文抽取默认每次最多 5 篇**：需要更多请调大 `fulltext.max_per_fetch`。
- *Full-text extraction is capped at 5 articles per run by default: raise `fulltext.max_per_fetch` for more.*

- **新增配置段**：`fetch`、`fulltext`、`security`、`logging`，以及 `app.secret_key`（可选）。
- *New configuration sections: `fetch`, `fulltext`, `security`, `logging`, plus the optional `app.secret_key`.*

### 测试 / Tests

| 套件 / Suite | 结果 / Result |
|---|---|
| `tests/test_bugfixes.py`（回归 / regression） | 30 / 30 通过 / passed |
| `tests/test_e2e_smoke.py`（端到端 / end-to-end） | 21 / 21 通过 / passed |

修复前后对比（同一套回归用例）：
*Before-and-after comparison (the same regression suite):*

| 阶段 / Stage | 结果 / Result |
|---|---|
| 原始代码 / original code | 0 / 27 失败 / failing（全部被「应用无法启动」挡住 / all blocked by "the app cannot start"） |
| 仅修 `create_app` / only `create_app` fixed | 10 通过 / 19 失败 / 10 passing, 19 failing（其余缺陷逐条暴露 / remaining bugs exposed one by one） |
| 全部修复后 / all fixes applied | 30 / 30 通过 / passed |

---

## [1.2.0] 及更早 / and earlier

v1.2 及更早的版本没有 `CHANGELOG.md`，变更记录见各版本的提交历史与 README。
*v1.2 and earlier shipped without a `CHANGELOG.md`; see the commit history and README of each release instead.*
