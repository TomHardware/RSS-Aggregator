/* RSS Aggregator 前端（TypeScript）
 *
 * 与 C 核心通过本地 JSON API 通信：
 *   GET  /api/status, /api/articles
 *   POST /api/refresh, /api/mark-read, /api/bookmark, /api/sources, /api/summarize
 * 所有请求附带启动时注入的令牌（URL 的 ?token=）。
 */

interface Article {
  id: number;
  title: string;
  link: string;
  summary: string;
  source: string;
  published: number;
  read: boolean;
  bookmarked: boolean;
}

interface StatusPayload {
  version: string;
  articles: number;
  sources: number;
  unread: number;
  ai: boolean;
  ai_model: string;
}

type ViewKey = "all" | "unread" | "starred";

const state = {
  view: "all" as ViewKey,
  search: "",
  articles: [] as Article[],
  activeId: 0,
  aiEnabled: false,
  aiModel: "",
  summarizing: false,
  summaryCache: new Map<number, string>(),
};

const token = (() => {
  const fromUrl = new URLSearchParams(location.search).get("token");
  if (fromUrl) {
    sessionStorage.setItem("rss_token", fromUrl);
    return fromUrl;
  }
  return sessionStorage.getItem("rss_token") ?? "";
})();

const el = <T extends HTMLElement>(id: string): T => {
  const node = document.getElementById(id);
  if (!node) throw new Error(`missing element: ${id}`);
  return node as T;
};

const api = async <T>(path: string, init?: RequestInit): Promise<T> => {
  const url = path.includes("?") ? `${path}&token=${token}` : `${path}?token=${token}`;
  const response = await fetch(url, init);
  if (!response.ok) {
    const text = await response.text();
    throw new Error(text || `HTTP ${response.status}`);
  }
  return (await response.json()) as T;
};

const postJson = <T>(path: string, body: unknown): Promise<T> =>
  api<T>(path, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body),
  });

const formatTime = (epoch: number): string => {
  if (!epoch) return "";
  const date = new Date(epoch * 1000);
  const pad = (n: number) => String(n).padStart(2, "0");
  return `${date.getFullYear()}-${pad(date.getMonth() + 1)}-${pad(date.getDate())} ${pad(
    date.getHours(),
  )}:${pad(date.getMinutes())}`;
};

const escapeHtml = (text: string): string =>
  text
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");

let toastTimer = 0;
const toast = (message: string): void => {
  const node = el<HTMLDivElement>("toast");
  node.textContent = message;
  node.hidden = false;
  window.clearTimeout(toastTimer);
  toastTimer = window.setTimeout(() => {
    node.hidden = true;
  }, 2600);
};

/* ---------------------------------------------------------------------- */
/* 渲染                                                                    */
/* ---------------------------------------------------------------------- */
const renderStatus = (status: StatusPayload): void => {
  state.aiEnabled = status.ai;
  state.aiModel = status.ai_model;
  el("version").textContent = `v${status.version}`;
  el("status-line").textContent = `${status.articles} 篇 · 未读 ${status.unread} · ${status.sources} 个源`;
};

const renderSources = (articles: Article[]): void => {
  const names = Array.from(new Set(articles.map((a) => a.source).filter(Boolean)));
  el("sources").innerHTML = names
    .map((name) => `<li><span class="source-dot"></span><span>${escapeHtml(name)}</span></li>`)
    .join("");
};

const renderStream = (): void => {
  const stream = el("stream");
  if (state.articles.length === 0) {
    stream.innerHTML = `<div class="stream-empty">这里还没有文章。<br />点左下角「添加源」开始。</div>`;
    return;
  }
  stream.innerHTML = state.articles
    .map((article) => {
      const active = article.id === state.activeId ? " is-active" : "";
      const dot = article.read ? "" : `<span class="unread-dot"></span>`;
      const star = article.bookmarked ? `<span class="star">★</span>` : "";
      return `
        <button class="article${active}" data-id="${article.id}">
          <p class="article-title">${dot}<span>${escapeHtml(article.title)}</span>${star}</p>
          <p class="article-meta"><span>${escapeHtml(article.source)}</span><span>·</span><span>${formatTime(
            article.published,
          )}</span></p>
        </button>`;
    })
    .join("");
};

const aiCardHtml = (article: Article): string => {
  const cached = state.summaryCache.get(article.id) ?? "";
  if (!state.aiEnabled) {
    return `
      <div class="ai-card">
        <div class="ai-head">
          <div class="ai-title"><span class="ai-badge">AI</span>总结</div>
        </div>
        <div class="ai-body is-muted">未配置 AI。在 config.yaml 填入 ai.api_key 后重启即可使用。</div>
      </div>`;
  }
  return `
    <div class="ai-card" data-ai-for="${article.id}">
      <div class="ai-head">
        <div class="ai-title"><span class="ai-badge">AI</span>总结</div>
        <button class="ghost-btn" id="btn-summarize" ${state.summarizing ? "disabled" : ""}>
          ${state.summarizing ? "正在总结…" : cached ? "重新总结" : "生成总结"}
        </button>
      </div>
      <div class="ai-body${cached ? "" : " is-muted"}" id="ai-body">${
        cached ? escapeHtml(cached) : `用 OpenAI 兼容模型（${escapeHtml(state.aiModel)}）生成三条要点。`
      }</div>
    </div>`;
};

const renderReader = (): void => {
  const reader = el("reader");
  const article = state.articles.find((item) => item.id === state.activeId);
  if (!article) {
    reader.innerHTML = `
      <div class="reader-placeholder">
        <p class="placeholder-title">选择左侧文章开始阅读</p>
        <p class="placeholder-sub">或按 ↑ ↓ 浏览，Enter 打开原文</p>
      </div>`;
    return;
  }
  reader.innerHTML = `
    <div class="reader-head">
      <p class="reader-source">${escapeHtml(article.source)} · ${formatTime(article.published)}</p>
      <h1 class="reader-title">${escapeHtml(article.title)}</h1>
      <hr class="reader-divider" />
      <div class="reader-body">${escapeHtml(article.summary || "（这篇没有摘要，点下方按钮阅读原文）")}</div>
    </div>
    <div class="reader-actions">
      <a class="primary-btn" href="${escapeHtml(article.link)}" target="_blank" rel="noopener noreferrer">打开原文</a>
      <button class="ghost-btn" id="btn-read">${article.read ? "标为未读" : "标为已读"}</button>
      <button class="ghost-btn" id="btn-star">${article.bookmarked ? "取消收藏" : "收藏"}</button>
    </div>
    ${aiCardHtml(article)}`;

  el("btn-read").addEventListener("click", () => void toggleRead(article.id));
  el("btn-star").addEventListener("click", () => void toggleBookmark(article.id));
  const summarizeButton = document.getElementById("btn-summarize");
  if (summarizeButton) {
    summarizeButton.addEventListener("click", () => void summarize(article.id));
  }
};

/* ---------------------------------------------------------------------- */
/* 数据操作                                                                */
/* ---------------------------------------------------------------------- */
const load = async (): Promise<void> => {
  const params = new URLSearchParams({ view: state.view });
  if (state.search) params.set("q", state.search);
  const [status, listing] = await Promise.all([
    api<StatusPayload>("/api/status"),
    api<{ items: Article[]; total: number }>(`/api/articles?${params.toString()}`),
  ]);
  state.articles = listing.items;
  renderStatus(status);
  renderSources(listing.items);
  if (!state.articles.some((item) => item.id === state.activeId)) {
    state.activeId = state.articles.length ? state.articles[0].id : 0;
  }
  renderStream();
  renderReader();
};

const select = (id: number): void => {
  state.activeId = id;
  renderStream();
  renderReader();
};

const toggleRead = async (id: number): Promise<void> => {
  await postJson("/api/mark-read", { id });
  await load();
};

const toggleBookmark = async (id: number): Promise<void> => {
  await postJson("/api/bookmark", { id });
  await load();
};

const summarize = async (id: number): Promise<void> => {
  if (state.summarizing) return;
  state.summarizing = true;
  renderReader();
  try {
    const result = await postJson<{ ok: boolean; summary?: string; error?: string }>(
      "/api/summarize",
      { id },
    );
    if (result.ok && result.summary) {
      state.summaryCache.set(id, result.summary);
      toast("AI 总结已生成");
    } else {
      toast(result.error ?? "AI 总结失败");
    }
  } catch (error) {
    toast(`AI 总结失败：${(error as Error).message}`);
  } finally {
    state.summarizing = false;
    renderReader();
  }
};

/* ---------------------------------------------------------------------- */
/* 事件绑定                                                                */
/* ---------------------------------------------------------------------- */
const bind = (): void => {
  el("views").addEventListener("click", (event) => {
    const target = (event.target as HTMLElement).closest<HTMLButtonElement>(".view-tab");
    if (!target) return;
    state.view = (target.dataset.view as ViewKey) ?? "all";
    document.querySelectorAll(".view-tab").forEach((tab) => {
      tab.classList.toggle("is-active", tab === target);
    });
    void load();
  });

  el("stream").addEventListener("click", (event) => {
    const target = (event.target as HTMLElement).closest<HTMLButtonElement>(".article");
    if (target?.dataset.id) select(Number(target.dataset.id));
  });

  let searchTimer = 0;
  el<HTMLInputElement>("search").addEventListener("input", (event) => {
    state.search = (event.target as HTMLInputElement).value.trim();
    window.clearTimeout(searchTimer);
    searchTimer = window.setTimeout(() => void load(), 160);
  });

  el("btn-refresh").addEventListener("click", async () => {
    toast("正在刷新订阅源…");
    try {
      const result = await postJson<{ added: number }>("/api/refresh", {});
      toast(result.added > 0 ? `刷新完成，新增 ${result.added} 篇` : "已是最新");
      await load();
    } catch (error) {
      toast(`刷新失败：${(error as Error).message}`);
    }
  });

  const modal = el<HTMLDivElement>("modal");
  el("btn-add").addEventListener("click", () => {
    modal.hidden = false;
    el<HTMLFormElement>("add-form").querySelector<HTMLInputElement>("input[name=name]")?.focus();
  });
  el("modal-cancel").addEventListener("click", () => {
    modal.hidden = true;
  });
  modal.addEventListener("click", (event) => {
    if (event.target === modal) modal.hidden = true;
  });
  el<HTMLFormElement>("add-form").addEventListener("submit", async (event) => {
    event.preventDefault();
    const form = event.target as HTMLFormElement;
    const data = new FormData(form);
    try {
      await postJson("/api/sources", {
        name: String(data.get("name") ?? ""),
        url: String(data.get("url") ?? ""),
      });
      modal.hidden = true;
      form.reset();
      toast("已添加，正在抓取…");
      await postJson("/api/refresh", {});
      await load();
    } catch (error) {
      toast(`添加失败：${(error as Error).message}`);
    }
  });

  el("btn-update").addEventListener("click", () => {
    window.open("https://github.com/TomHardware/RSS-Aggregator", "_blank", "noopener");
  });

  document.addEventListener("keydown", (event) => {
    if ((event.target as HTMLElement).tagName === "INPUT") return;
    const index = state.articles.findIndex((item) => item.id === state.activeId);
    if (event.key === "ArrowDown" && index + 1 < state.articles.length) {
      event.preventDefault();
      select(state.articles[index + 1].id);
    } else if (event.key === "ArrowUp" && index > 0) {
      event.preventDefault();
      select(state.articles[index - 1].id);
    } else if (event.key === "Enter") {
      const article = state.articles.find((item) => item.id === state.activeId);
      if (article) window.open(article.link, "_blank", "noopener");
    }
  });
};

const boot = async (): Promise<void> => {
  bind();
  try {
    await load();
  } catch (error) {
    el("status-line").textContent = `加载失败：${(error as Error).message}`;
  }
  window.setInterval(() => {
    void load().catch(() => undefined);
  }, 60000);
};

void boot();
