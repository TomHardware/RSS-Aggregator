# 介绍页 / Landing page

这个目录就是 <https://tomhardware.github.io/RSS-Aggregator/> 的源文件。

## 发布方式

GitHub Pages 有两种常见配置，任选其一：

1. **从 `/docs` 目录发布（推荐）**
   `Settings → Pages → Source: Deploy from a branch → Branch: main，文件夹选 `/docs``
2. **从根目录发布**
   如果 Pages 已经指向仓库根目录，把 `docs/index.html` 与 `docs/assets/` 复制到根目录即可。

## 文件

| 文件 | 用途 |
|---|---|
| `index.html` | 单文件页面，样式与脚本都内联，无需构建 |
| `assets/app.png` | 界面截图（由 `tests/test_ui_ai.py` 生成） |
| `.nojekyll` | 跳过 Jekyll 处理，保证资源路径原样输出 |

## 更新截图

```powershell
python tests/test_ui_ai.py          # 会在工作区生成 _ui_v2.2.0.png
copy _ui_v2.2.0.png docs/assets/app.png
```

## 验证

```powershell
python tests/test_landing.py        # 结构、资源与渲染检查
```
