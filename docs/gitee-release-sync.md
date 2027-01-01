# Gitee Release 自动同步

`Gitee Release Sync` 工作流配置目标仓库后，在 GitHub Release **published** 时，把同一个 Release 同步到该 Gitee 镜像仓库：

- tag（必须已由 Gitee 镜像仓库存在，或通过 `tag_ref` 补齐）
- 标题 `name`
- 正文 `body`（Markdown 原文）
- `prerelease` 标志
- 全部 Release 附件：文件名与内容逐字节一致（下载后 sha256 校验）

只同步 Release，不手工镜像代码。实现位于 [`tools/sync_gitee_release.py`](../tools/sync_gitee_release.py) 和 [`.github/workflows/gitee-release.yml`](../.github/workflows/gitee-release.yml)。

## 一次性配置

在本 fork 的 GitHub 仓库 → **Settings → Secrets and variables → Actions** 配置：

| 名称 | 类型 | 是否必填 | 说明 |
| --- | --- | --- | --- |
| `GITEE_TOKEN` | Secret | 必填 | Gitee 私人令牌。令牌所属账号必须对 Gitee 仓库有写权限；生成令牌时勾选 **projects** 权限（Gitee 的仓库/Issue/Release 接口都归在该权限下）。 |
| `GITEE_REPO` | Variable | 必填 | fork 自己的 Gitee 目标仓库；空值时跳过同步。 |
| `GITEE_TAG_WAIT_SECONDS` | Variable | 可选 | 等待 Gitee 镜像 tag 出现的最大秒数，默认 `900`。 |
| `GITEE_TAG_POLL_SECONDS` | Variable | 可选 | 等待 tag 的轮询间隔秒数，默认 `15`。 |

`GITHUB_TOKEN` 由 Actions 自动注入，无需手工配置；工作流只申请 `contents: read`，用于读取 Release 与下载附件。公开仓库匿名读取亦可，但使用 `GITHUB_TOKEN` 可避免匿名限流。

Gitee 令牌创建入口：Gitee → 头像 → 设置 → 安全设置 → 私人令牌 → 生成新令牌，勾选 `projects`。

## 触发方式

### 1. 自动：GitHub 发布 Release

在 GitHub 上发布（publish）一个 Release 后自动触发。Draft Release 不会触发，发布后才开始。

### 2. 手动：回填历史 Release

GitHub → Actions → **Gitee Release Sync** → **Run workflow**：

- `tag`（必填）：要同步的 tag，例如 `v1.0.16-beta-cn`。GitHub 上必须已经存在该 tag 的 Release。
- `tag_ref`（可选）：如果 Gitee 上还没有这个 tag，填写 GitHub 上的 ref（tag / 分支 / commit，例如 `v1.0.16-beta-cn` 或 `main`），脚本会调用 Gitee API 在 Gitee 创建该 tag 再同步。

  留空时脚本只等待 Gitee 镜像同步出该 tag（默认最多 900 秒），超时则失败并提示：

  > 等待 Gitee 镜像 tag `...` 超时。请确认 Gitee 镜像任务正常；若自动镜像未同步 tag，可用 workflow_dispatch 并填写 `tag_ref` 在 Gitee 创建该 tag

等效命令行：

```sh
gh workflow run gitee-release.yml -f tag=v1.0.16-beta-cn
# Gitee 缺 tag 时：
gh workflow run gitee-release.yml -f tag=v1.0.16-beta-cn -f tag_ref=v1.0.16-beta-cn
```

## 同步逻辑（幂等、可重跑）

1. 读取 GitHub Release：`GET /repos/{github}/releases/tags/{tag}`，得到标题、正文、`prerelease`、`target_commitish` 和资产列表。若 Release 仍是 draft 则直接报错。
2. 读取 Gitee 仓库默认分支：`GET /repos/{gitee}`（创建 Release 时 `target_commitish` 必填，脚本用默认分支）。
3. 检查 tag：
   - 已存在 → 继续；
   - 不存在且有 `tag_ref` → `POST /repos/{gitee}/tags` 创建，然后轮询确认；
   - 不存在且没有 `tag_ref` → 每 15 秒轮询 `GET tags`，等待镜像同步（受 `GITEE_TAG_WAIT_SECONDS` 限制）。
4. 下载 GitHub 全部附件到临时目录并计算 sha256、字节数；**先完成全部下载再改动 Gitee**，下载失败不会留下半成品 Release。
5. 创建或更新 Gitee Release：
   - 查 `GET /repos/{gitee}/releases/tags/{tag}`；
   - 不存在 → `POST /releases`（`tag_name`、`name`、`body`、`prerelease`、`target_commitish`）；
   - 已存在且标题/正文/prerelease 不一致 → `PATCH /releases/{id}`；
   - 一致 → 跳过写请求。
6. 逐个附件对齐 `attach_files`：
   - Gitee 已有同名且 sha256 一致的附件（下载回读比较）→ 保留；
   - 同名但内容不一致，或同名重复 → 删除后重新上传；
   - 上传后**回读下载并校验 sha256**，确认 Gitee 存的是同一份字节；
   - 上传请求出现网络异常/5xx 时，不盲目重传，先回读 Gitee 附件列表核对是否其实已落库，避免产生重复附件；
   - 对短暂错误（超时、5xx、429）按指数退避重试。
7. 清理 Gitee 上 GitHub 已不存在的多余附件（`--no-prune-assets` 可关闭）。
8. 最终校验 Gitee Release 的每个附件名恰好存在一次、大小与 sha256 与 GitHub 一致，并输出 `GITHUB_STEP_SUMMARY`。

重复执行是安全的：字段一致时不会 PATCH，附件一致时不会重传，Release tag 已存在时不会重复创建。

## 命令行参数

通常由工作流调用，也可在本地运行：

```sh
pip install 'requests>=2.31,<3'
GITEE_TOKEN=xxx GITHUB_TOKEN=xxx python tools/sync_gitee_release.py --tag v1.0.16-beta-cn
```

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `--tag` | 环境变量 `TAG` | GitHub Release tag |
| `--tag-ref` | 环境变量 `TAG_REF` | Gitee 缺 tag 时用于创建 tag 的 GitHub ref |
| `--github-repo` | `GITHUB_REPOSITORY` | `owner/repo` |
| `--gitee-repo` | `GITEE_REPO` | Gitee `owner/repo`，必须明确提供 |
| `--gitee-api` | `GITEE_API_URL` 或 `https://gitee.com/api/v5` | Gitee API 基地址 |
| `--github-api` | `GITHUB_API_URL` 或 `https://api.github.com` | GitHub API 基地址 |
| `--wait-tag-seconds` | `GITEE_TAG_WAIT_SECONDS` 或 `900` | 等待 Gitee tag 出现的最长秒数 |
| `--poll-seconds` | `GITEE_TAG_POLL_SECONDS` 或 `15` | tag 轮询间隔 |
| `--retries` | `5` | 普通 API 调用重试次数 |
| `--upload-retries` | `4` | 单附件上传重试次数 |
| `--download-retries` | `4` | 下载重试次数 |
| `--retry-base-seconds` | `1.0` | 重试退避基数 |
| `--no-prune-assets` | 关闭 | 保留 Gitee 上 GitHub 没有的多余附件 |
| `--no-verify-downloads` | 关闭 | 跳过上传后的回读 sha256 校验（不建议） |

## 能力边界与注意事项

- **单向同步**：GitHub → Gitee。删除 GitHub Release 不会删除 Gitee Release；需要在 Gitee 手动删除。
- **编辑不会自动同步**：工作流只监听 `release: published`。发布后如果修改了 GitHub Release 标题/正文/附件，请用 `workflow_dispatch` 重新运行一次，脚本会更新 Gitee 上的对应字段并增删/替换附件。
- **GitHub 自动生成的源码 zip/tar.gz** 不在 REST `assets` 列表中，Gitee 也没有对应的自动源码包；不会出现在 Gitee Release 附件里。需要的话请把它作为真正资产上传到 GitHub Release。
- **Gitee tag 创建**：`tag_ref` 方式通过 `POST /repos/{owner}/{repo}/tags` 创建轻量 tag（无附注），指向与 GitHub ref 同名的 Gitee 分支/tag/commit。若 Gitee 镜像尚未同步该 ref，创建会失败并报错。
- **附件大小/数量限制**：由 Gitee API 自身的限制决定；超限时失败信息会带 Gitee 返回的状态码与响应正文。附件逐个上传，失败会中止并让工作流变红，重跑即可续传。
- **并发**：同一 tag 的工作流通过 `concurrency` 串行，避免 release 事件与手动回填同时操作产生重复附件。
- **权限**：`GITEE_TOKEN` 只通过 GitHub Secret 注入，不写入日志；脚本对请求 URL 和错误文本做令牌脱敏。
