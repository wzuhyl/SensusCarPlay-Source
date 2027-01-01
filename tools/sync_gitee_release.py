#!/usr/bin/env python3
"""One-way, idempotent mirror of one GitHub Release to Gitee.

Mirrors only Release metadata (tag, title, body, prerelease flag) and every
Release asset (same file name, same bytes). It never mirrors source code.

Used by .github/workflows/gitee-release.yml, but can be run locally:

    GITEE_TOKEN=... python tools/sync_gitee_release.py --tag v1.0.17-beta-cn

Environment fallbacks:
    TAG, TAG_REF, GITHUB_REPOSITORY, GITEE_REPO, GITEE_TOKEN,
    GITHUB_TOKEN (or GH_TOKEN), GITHUB_API_URL, GITEE_API_URL,
    GITEE_TAG_WAIT_SECONDS.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import tempfile
import time
from pathlib import Path
from urllib.parse import quote

import requests

DEFAULT_GITEE_API = 'https://gitee.com/api/v5'
DEFAULT_GITHUB_API = 'https://api.github.com'

_SECRETS: list[str] = []


class SyncError(Exception):
    pass


class ApiError(SyncError):
    def __init__(self, status, message, *, transient=False, retry_after=None):
        super().__init__(f'HTTP {status}: {message}' if status else message)
        self.status = status
        self.transient = transient
        self.retry_after = retry_after


class TransientError(SyncError):
    pass


def log(msg):
    print(f'[{time.strftime("%H:%M:%S")}] {msg}', flush=True)


def redact(text):
    text = str(text)
    for secret in _SECRETS:
        if secret:
            text = text.replace(secret, '***')
    if len(text) > 800:
        text = text[:800] + '...'
    return text


def backoff(attempt, base=1.0, cap=30.0):
    return min(cap, max(0.0, base) * (2 ** attempt))


def safe_url(url):
    return url.split('?', 1)[0]


def response_message(resp):
    try:
        data = resp.json()
    except ValueError:
        data = None
    if isinstance(data, dict):
        msg = data.get('message') or data.get('error') or data.get('error_description')
        if msg:
            if isinstance(msg, (dict, list)):
                msg = json.dumps(msg, ensure_ascii=False)
            return redact(str(msg))
    return redact((resp.text or '').strip()[:300])


def parse_retry_after(resp):
    value = resp.headers.get('Retry-After')
    if value and value.strip().isdigit():
        return min(120, int(value.strip()))
    return None


def close_files(files):
    if not files:
        return
    for item in files.values():
        handle = item[1] if isinstance(item, tuple) and len(item) > 1 else None
        if handle is not None and hasattr(handle, 'close'):
            try:
                handle.close()
            except OSError:
                pass


class Http:
    def __init__(self, retries):
        self.session = requests.Session()
        self.session.headers['User-Agent'] = 'SensusBridge-release-sync/1.0'
        self.retries = retries
        self.retry_base = 1.0

    def request(self, method, url, *, params=None, headers=None, data=None, json_body=None,
                files_factory=None, timeout=(20, 120), ok=(200, 201, 204), stream=False,
                retries=None):
        retries = self.retries if retries is None else retries
        last = None
        for attempt in range(retries + 1):
            files = files_factory() if files_factory else None
            try:
                resp = self.session.request(method, url, params=params, headers=headers,
                                            data=data, json=json_body, files=files,
                                            timeout=timeout, allow_redirects=True, stream=stream)
            except requests.RequestException as exc:
                last = TransientError(f'{method} {safe_url(url)}: {type(exc).__name__}: {redact(exc)}')
            else:
                if resp.status_code in ok:
                    return resp
                status = resp.status_code
                msg = response_message(resp)
                resp.close()
                if status == 429 or 500 <= status <= 599:
                    last = ApiError(status, msg, transient=True, retry_after=parse_retry_after(resp))
                elif status in (401, 403):
                    raise ApiError(status, msg + '（请检查令牌是否有效、权限是否足够）')
                else:
                    raise ApiError(status, msg)
            finally:
                close_files(files)
            if attempt < retries:
                delay = last.retry_after if isinstance(last, ApiError) and last.retry_after else backoff(attempt, self.retry_base)
                log(f'{method} {safe_url(url)} 暂时失败（{redact(last)}），{delay:.1f}s 后重试 {attempt + 1}/{retries}')
                time.sleep(delay)
        raise last


class Gitee:
    def __init__(self, http, api, repo, token):
        owner, name = split_repo(repo, 'Gitee')
        self.http = http
        self.api = api.rstrip('/')
        self.token = token
        self.prefix = (f'{self.api}/repos/{quote(owner, safe="")}/{quote(name, safe="")}')

    def _get(self, path, params=None, **kwargs):
        query = dict(params or {})
        query['access_token'] = self.token
        return self.http.request('GET', self.prefix + path, params=query, **kwargs)

    def get_repo(self):
        resp = self._get('', timeout=(20, 60))
        return resp.json()

    def get_release_by_tag(self, tag):
        url = f'{self.prefix}/releases/tags/{quote(tag, safe="")}'
        try:
            resp = self.http.request('GET', url, params={'access_token': self.token}, timeout=(20, 60))
        except ApiError as exc:
            if exc.status == 404:
                return None
            raise
        return resp.json()

    def create_release(self, tag, name, body, prerelease, target_commitish):
        payload = {
            'access_token': self.token,
            'tag_name': tag,
            'name': name,
            'body': body,
            'prerelease': bool(prerelease),
            'target_commitish': target_commitish,
        }
        last = None
        for attempt in range(4):
            try:
                resp = self.http.request('POST', f'{self.prefix}/releases', json_body=payload,
                                         timeout=(20, 120), retries=0)
                return resp.json()
            except (ApiError, TransientError) as exc:
                last = exc
                # The POST may have succeeded even if the response was lost, or the
                # release may already exist for this tag. Re-read before trying again.
                existing = self.get_release_by_tag(tag)
                if existing is not None:
                    return existing
                if isinstance(exc, ApiError) and not exc.transient:
                    raise
            if attempt < 3:
                time.sleep(backoff(attempt, self.http.retry_base))
        raise last

    def update_release(self, release_id, tag, name, body, prerelease):
        payload = {
            'access_token': self.token,
            'tag_name': tag,
            'name': name,
            'body': body,
            'prerelease': 'true' if prerelease else 'false',
        }
        resp = self.http.request('PATCH', f'{self.prefix}/releases/{release_id}', data=payload,
                                 timeout=(20, 120))
        return resp.json()

    def list_attach_files(self, release_id):
        items = []
        seen = set()
        page = 1
        while page <= 100:
            resp = self._get(f'/releases/{release_id}/attach_files',
                             params={'page': page, 'per_page': 100}, timeout=(20, 60))
            batch = resp.json() or []
            if not isinstance(batch, list):
                raise SyncError(f'Gitee 附件列表返回格式异常: {redact(batch)[:200]}')
            new = 0
            for item in batch:
                if not isinstance(item, dict):
                    continue
                key = item.get('id', id(item))
                if key not in seen:
                    seen.add(key)
                    items.append(item)
                    new += 1
            # 不依赖服务端每页上限（可能小于请求的 100）：空页或无新条目即结束。
            if not batch or new == 0:
                break
            page += 1
        else:
            raise SyncError('Gitee 附件列表分页超过上限，无法确认附件是否同步完整')
        return items

    def upload_attach_file(self, release_id, path, name):
        def files_factory():
            return {'file': (name, open(path, 'rb'), 'application/octet-stream')}

        resp = self.http.request(
            'POST', f'{self.prefix}/releases/{release_id}/attach_files',
            data={'access_token': self.token}, files_factory=files_factory,
            # GitHub Actions 节点到 Gitee 上传较慢（实测 ~30KB/s）：urllib3 在发送
            # 请求体时沿用连接超时，30s 会触发 "The write operation timed out"。
            # 调大连接/写超时，给附件上传留足时间。
            timeout=(900, 600), retries=0)
        try:
            return resp.json()
        except ValueError:
            return {}

    def delete_attach_file(self, release_id, attach_id):
        url = f'{self.prefix}/releases/{release_id}/attach_files/{attach_id}'
        try:
            self.http.request('DELETE', url, params={'access_token': self.token},
                              ok=(200, 204, 404), timeout=(20, 60))
        except ApiError as exc:
            if exc.status == 404:
                return
            raise

    def download_attach_file(self, release_id, attach_id, **kwargs):
        return self._get(f'/releases/{release_id}/attach_files/{attach_id}/download', **kwargs)

    def tag_exists(self, tag):
        page = 1
        seen = set()
        while page <= 100:
            resp = self._get('/tags', params={'page': page, 'per_page': 100}, timeout=(20, 60))
            batch = resp.json() or []
            if not isinstance(batch, list):
                raise SyncError(f'Gitee tag 列表返回格式异常: {redact(batch)[:200]}')
            new = 0
            for item in batch:
                if not isinstance(item, dict):
                    continue
                name = item.get('name')
                if name == tag:
                    return True
                if name and name not in seen:
                    seen.add(name)
                    new += 1
            if not batch or new == 0:
                return False
            page += 1
        raise SyncError('Gitee tag 列表分页超过上限，无法确认 tag 是否存在')

    def create_tag(self, tag, refs):
        payload = {'access_token': self.token, 'tag_name': tag, 'refs': refs}
        last = None
        for attempt in range(4):
            try:
                self.http.request('POST', f'{self.prefix}/tags', json_body=payload,
                                  timeout=(20, 60), retries=0)
                return
            except (ApiError, TransientError) as exc:
                last = exc
                if self.tag_exists(tag):
                    return
                if isinstance(exc, ApiError) and not exc.transient:
                    raise
            if attempt < 3:
                time.sleep(backoff(attempt, self.http.retry_base))
        raise last


class GitHub:
    def __init__(self, http, api, repo, token):
        owner, name = split_repo(repo, 'GitHub')
        self.http = http
        self.api = api.rstrip('/')
        self.owner = owner
        self.name = name
        self.token = token
        self.prefix = f'{self.api}/repos/{quote(owner, safe="")}/{quote(name, safe="")}'

    def headers(self, accept='application/vnd.github+json'):
        headers = {'Accept': accept, 'X-GitHub-Api-Version': '2022-11-28'}
        if self.token:
            headers['Authorization'] = f'Bearer {self.token}'
        return headers

    def get_release_by_tag(self, tag):
        url = f'{self.prefix}/releases/tags/{quote(tag, safe="")}'
        resp = self.http.request('GET', url, headers=self.headers(), timeout=(20, 60))
        return resp.json()

    def asset_url(self, asset):
        url = asset.get('url')
        if url:
            return url
        if asset.get('id') is None:
            raise SyncError(f'GitHub 附件缺少 url/id: {asset.get("name")!r}')
        return f'{self.prefix}/releases/assets/{asset["id"]}'


def parse_args(argv=None):
    p = argparse.ArgumentParser(description='Mirror a GitHub Release to Gitee (metadata + assets).')
    p.add_argument('--tag', default=os.environ.get('TAG') or '', help='Release tag on GitHub (env TAG)')
    p.add_argument('--tag-ref', default=os.environ.get('TAG_REF') or '',
                   help='If the tag is missing on Gitee, create it at this ref (branch/SHA). '
                        'Leave empty to only wait for the mirror.')
    p.add_argument('--github-repo', default=os.environ.get('GITHUB_REPOSITORY') or '', help='owner/repo')
    p.add_argument('--gitee-repo', default=os.environ.get('GITEE_REPO') or '', help='owner/repo')
    p.add_argument('--gitee-api', default=os.environ.get('GITEE_API_URL') or DEFAULT_GITEE_API)
    p.add_argument('--github-api', default=os.environ.get('GITHUB_API_URL') or DEFAULT_GITHUB_API)
    p.add_argument('--wait-tag-seconds', type=int,
                   default=int(os.environ.get('GITEE_TAG_WAIT_SECONDS') or '900'))
    p.add_argument('--poll-seconds', type=float, default=float(os.environ.get('GITEE_TAG_POLL_SECONDS') or '15'))
    p.add_argument('--retries', type=int, default=5, help='Retries for ordinary API calls')
    p.add_argument('--upload-retries', type=int, default=4)
    p.add_argument('--download-retries', type=int, default=4)
    p.add_argument('--retry-base-seconds', type=float, default=1.0)
    p.add_argument('--no-prune-assets', action='store_true',
                   help='Keep Gitee attachments that do not exist on GitHub')
    p.add_argument('--no-verify-downloads', action='store_true',
                   help='Skip downloading Gitee assets to compare sha256')
    return p.parse_args(argv)


def split_repo(value, what):
    value = (value or '').strip().strip('/')
    parts = value.split('/')
    if len(parts) != 2 or not all(part and part not in ('.', '..') for part in parts):
        raise SyncError(f'{what} 仓库必须是 owner/repo，实际: {value!r}')
    return parts[0], parts[1]


def normalize_text(value):
    return (value or '').replace('\r\n', '\n').replace('\r', '\n')


def text_equal(a, b):
    # Gitee may normalize line endings / trim trailing whitespace; compare logically.
    return normalize_text(a).strip() == normalize_text(b).strip()


def release_fields_equal(release, name, body, prerelease):
    return (text_equal(release.get('name') or '', name)
            and text_equal(release.get('body') or '', body)
            and bool(release.get('prerelease')) == bool(prerelease))


def safe_name(name):
    if (not isinstance(name, str) or not name or name != os.path.basename(name)
            or '/' in name or '\\' in name or '\x00' in name
            or any(ord(ch) < 32 for ch in name) or name in ('.', '..')):
        raise SyncError(f'不支持的附件文件名: {name!r}')
    return name


def download_github_asset(http, github, asset, dest_dir, retries):
    name = safe_name(asset.get('name'))
    expected_size = asset.get('size')
    dest = Path(dest_dir) / name
    last = None
    for attempt in range(retries + 1):
        if dest.exists():
            dest.unlink()
        digest = hashlib.sha256()
        written = 0
        resp = None
        try:
            resp = http.request('GET', github.asset_url(asset),
                                headers=github.headers('application/octet-stream'),
                                stream=True, timeout=(20, 300), retries=0)
            with open(dest, 'wb') as handle:
                for chunk in resp.iter_content(1024 * 1024):
                    if chunk:
                        handle.write(chunk)
                        digest.update(chunk)
                        written += len(chunk)
        except ApiError as exc:
            if not exc.transient:
                raise
            last = exc
        except (requests.RequestException, OSError) as exc:
            last = TransientError(f'下载 GitHub 附件 {name} 中断: {type(exc).__name__}: {redact(exc)}')
        else:
            if expected_size is not None and written != int(expected_size):
                last = TransientError(f'GitHub 附件 {name} 大小不一致（期望 {expected_size}，实际 {written}）')
            else:
                return dest, digest.hexdigest(), written
        finally:
            if resp is not None:
                resp.close()
        if attempt < retries:
            delay = last.retry_after if isinstance(last, ApiError) and last.retry_after else backoff(attempt, http.retry_base)
            log(f'下载 GitHub 附件 {name} 失败（{redact(last)}），{delay:.1f}s 后重试 {attempt + 1}/{retries}')
            time.sleep(delay)
    raise SyncError(f'下载 GitHub 附件 {name} 失败: {redact(last)}')


def gitee_asset_digest(gitee, release_id, attach_id, retries):
    last = None
    for attempt in range(retries + 1):
        resp = None
        try:
            resp = gitee.download_attach_file(release_id, attach_id, stream=True,
                                              timeout=(20, 300), retries=0)
            digest = hashlib.sha256()
            written = 0
            for chunk in resp.iter_content(1024 * 1024):
                if chunk:
                    digest.update(chunk)
                    written += len(chunk)
            return digest.hexdigest(), written
        except ApiError as exc:
            if not exc.transient:
                raise
            last = exc
        except (requests.RequestException, OSError) as exc:
            last = TransientError(f'下载 Gitee 附件 {attach_id} 中断: {type(exc).__name__}: {redact(exc)}')
        finally:
            if resp is not None:
                resp.close()
        if attempt < retries:
            delay = last.retry_after if isinstance(last, ApiError) and last.retry_after else backoff(attempt, gitee.http.retry_base)
            log(f'下载 Gitee 附件 {attach_id}（校验）失败（{redact(last)}），{delay:.1f}s 后重试 {attempt + 1}/{retries}')
            time.sleep(delay)
    raise SyncError(f'下载 Gitee 附件 {attach_id} 校验失败: {redact(last)}')


def ensure_release(gitee, release, tag, default_branch):
    expected_name = release.get('name') or tag
    expected_body = release.get('body') or ''
    expected_pre = bool(release.get('prerelease'))

    current = gitee.get_release_by_tag(tag)
    action = 'unchanged'
    if current is None:
        current = gitee.create_release(tag, expected_name, expected_body, expected_pre, default_branch)
        action = 'created'
        log(f'Gitee Release 已创建: id={current.get("id")} tag={tag}')
    release_id = current.get('id')
    if release_id is None:
        raise SyncError(f'Gitee Release 响应缺少 id: {redact(current)[:300]}')

    if not release_fields_equal(current, expected_name, expected_body, expected_pre):
        log('Gitee Release 标题/正文/预发布标记与 GitHub 不一致，更新中')
        gitee.update_release(release_id, tag, expected_name, expected_body, expected_pre)
        action = 'updated' if action == 'unchanged' else action

    current = gitee.get_release_by_tag(tag)
    if current is None or current.get('id') != release_id:
        raise SyncError('更新后无法按 tag 取回同一个 Gitee Release')
    if not release_fields_equal(current, expected_name, expected_body, expected_pre):
        raise SyncError('更新后 Gitee Release 的标题/正文/预发布标记仍与 GitHub 不一致')
    return release_id, action


def asset_matches(gitee, release_id, asset, sha256, size, verify, retries):
    meta_size = asset.get('size')
    if meta_size is not None and int(meta_size) != size:
        return False
    if verify:
        got_sha, got_size = gitee_asset_digest(gitee, release_id, asset['id'], retries)
        return got_sha == sha256 and got_size == size
    return meta_size is not None


def ensure_asset(gitee, release_id, spec, upload_retries, verify, retries):
    name = spec['name']
    sha256 = spec['sha256']
    size = spec['size']
    path = spec['path']
    touched = False
    last = None

    for attempt in range(upload_retries + 1):
        attachments = gitee.list_attach_files(release_id)
        same = [a for a in attachments if a.get('name') == name]

        matched = None
        for asset in same:
            if asset_matches(gitee, release_id, asset, sha256, size, verify, retries):
                matched = asset
                break

        if matched is not None:
            for asset in same:
                if asset.get('id') != matched.get('id'):
                    gitee.delete_attach_file(release_id, asset['id'])
                    log(f'附件 {name}: 删除重复/不匹配的旧附件 id={asset.get("id")}')
            if touched:
                log(f'附件 {name}: 已上传并通过校验（{size} 字节）')
                return 'uploaded'
            log(f'附件 {name}: Gitee 已有同名且内容一致的附件，跳过')
            return 'kept'

        for asset in same:
            gitee.delete_attach_file(release_id, asset['id'])
            log(f'附件 {name}: 删除旧附件 id={asset.get("id")}（大小/内容与 GitHub 不一致）')

        touched = True
        try:
            uploaded = gitee.upload_attach_file(release_id, path, name)
        except ApiError as exc:
            if not exc.transient:
                raise
            last = exc
        except TransientError as exc:
            last = exc
        else:
            if not verify:
                log(f'附件 {name}: 上传完成（{size} 字节，未回读校验）')
                return 'uploaded'
            attach_id = uploaded.get('id')
            if attach_id is None:
                current = gitee.list_attach_files(release_id)
                candidates = [a for a in current if a.get('name') == name]
                if len(candidates) == 1:
                    attach_id = candidates[0].get('id')
            if attach_id is not None:
                got_sha, got_size = gitee_asset_digest(gitee, release_id, attach_id, retries)
                if got_sha == sha256 and got_size == size:
                    log(f'附件 {name}: 上传完成，回读 sha256 校验一致（{size} 字节）')
                    return 'uploaded'
                last = SyncError(f'附件 {name}: 上传后回读校验不一致（期望 {sha256[:12]}.../{size}，'
                                 f'实际 {got_sha[:12]}.../{got_size}）')
                log(f'{last}，删除后重试')
                gitee.delete_attach_file(release_id, attach_id)
                touched = False
            else:
                last = SyncError(f'附件 {name}: 上传后无法定位附件 id')

        if attempt < upload_retries:
            delay = last.retry_after if isinstance(last, ApiError) and last.retry_after else backoff(attempt, gitee.http.retry_base)
            log(f'附件 {name}: 上传未确认（{redact(last)}），{delay:.1f}s 后重新核对并重试 {attempt + 1}/{upload_retries}')
            time.sleep(delay)

    raise SyncError(f'附件 {name}: 上传/校验失败: {redact(last)}')


def verify_final_assets(gitee, release_id, specs, allow_extras=False):
    attachments = gitee.list_attach_files(release_id)
    by_name = {}
    for asset in attachments:
        by_name.setdefault(asset.get('name'), []).append(asset)
    missing = set(specs) - set(by_name)
    extra = set(by_name) - set(specs)
    if missing or (extra and not allow_extras):
        raise SyncError(f'最终附件集合不一致: 缺少={sorted(missing)} '
                        f'多余={sorted(str(k) for k in extra)} GitHub={sorted(specs)}')
    for name, spec in specs.items():
        items = by_name[name]
        if len(items) != 1:
            raise SyncError(f'最终 Gitee 上存在 {len(items)} 个同名附件: {name}')
        got = items[0].get('size')
        if got is not None and int(got) != spec['size']:
            raise SyncError(f'最终附件 {name} 大小不一致: Gitee={got} GitHub={spec["size"]}')


def write_step_summary(markdown):
    path = os.environ.get('GITHUB_STEP_SUMMARY')
    if not path:
        return
    try:
        with open(path, 'a', encoding='utf-8') as handle:
            handle.write(markdown + '\n')
    except OSError as exc:
        log(f'写入 GITHUB_STEP_SUMMARY 失败（忽略）: {exc}')


def run(args):
    tag = (args.tag or '').strip()
    if not tag:
        raise SyncError('缺少 --tag 或环境变量 TAG')
    if not (args.github_repo or '').strip():
        raise SyncError('缺少 --github-repo 或环境变量 GITHUB_REPOSITORY')
    if not (args.gitee_repo or '').strip():
        raise SyncError('缺少 --gitee-repo 或环境变量 GITEE_REPO')

    token = os.environ.get('GITEE_TOKEN', '').strip()
    if not token:
        raise SyncError('未设置 GITEE_TOKEN。请在仓库 Settings → Secrets and variables → Actions 中添加 '
                        'GITEE_TOKEN（Gitee 私人令牌，需要 projects 权限且对目标 Gitee 仓库有写权限）')
    gh_token = (os.environ.get('GITHUB_TOKEN') or os.environ.get('GH_TOKEN') or '').strip()
    _SECRETS.extend([token, quote(token, safe='')])
    if gh_token:
        _SECRETS.extend([gh_token, quote(gh_token, safe='')])

    retries = max(0, args.retries)
    http = Http(retries)
    http.retry_base = max(0.0, args.retry_base_seconds)
    github = GitHub(http, args.github_api, args.github_repo, gh_token)
    gitee = Gitee(http, args.gitee_api, args.gitee_repo, token)

    log(f'同步 GitHub Release -> Gitee: tag={tag} github={args.github_repo} gitee={args.gitee_repo}')
    if not gh_token:
        log('提示: 未设置 GITHUB_TOKEN/GH_TOKEN，将以匿名方式读取 GitHub API（受速率限制）')

    try:
        release = github.get_release_by_tag(tag)
    except ApiError as exc:
        if exc.status == 404:
            raise SyncError(f'GitHub 上找不到 tag={tag} 的 Release（draft Release 或尚未发布的 tag 不在 API 中）') from None
        raise
    if release.get('draft'):
        raise SyncError(f'GitHub Release tag={tag} 仍是 draft，发布后再同步')
    tag = release.get('tag_name') or tag

    try:
        repo_info = gitee.get_repo()
    except ApiError as exc:
        if exc.status == 404:
            raise SyncError(f'Gitee 仓库 {args.gitee_repo} 不存在或当前令牌无权访问：{exc}') from None
        if exc.status in (401, 403):
            raise SyncError(f'Gitee 认证/权限失败，请检查 GITEE_TOKEN 是否有效、是否勾选 projects 权限、'
                            f'令牌账号对 {args.gitee_repo} 是否有写权限：{exc}') from None
        raise
    default_branch = (repo_info.get('default_branch') or 'main').strip() or 'main'

    # 1. The Gitee mirror must have the tag before we create a Release for it.
    if gitee.tag_exists(tag):
        log(f'Gitee 已存在 tag: {tag}')
    elif (args.tag_ref or '').strip():
        ref = args.tag_ref.strip()
        log(f'Gitee 尚无 tag {tag}，按 --tag-ref={ref} 创建')
        try:
            gitee.create_tag(tag, ref)
        except ApiError as exc:
            raise SyncError(f'在 Gitee 创建 tag {tag}（ref={ref}）失败：{exc}') from None
        deadline = time.monotonic() + 60
        while not gitee.tag_exists(tag):
            if time.monotonic() >= deadline:
                raise SyncError(f'调用创建接口后 60s 内仍未在 Gitee 查到 tag {tag}')
            time.sleep(1.0)
        log(f'Gitee tag 已创建: {tag} -> {ref}')
    else:
        wait = max(0, args.wait_tag_seconds)
        poll = max(0.1, args.poll_seconds)
        log(f'等待 Gitee 镜像 tag {tag}（最多 {wait}s，每 {poll:g}s 检查一次）')
        deadline = time.monotonic() + wait
        checks = 0
        while True:
            checks += 1
            if gitee.tag_exists(tag):
                log(f'Gitee 已出现 tag: {tag}（第 {checks} 次检查）')
                break
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise SyncError(
                    f'等待 Gitee 镜像 tag {tag} 超时（{wait}s）。请确认 Gitee 镜像任务正常；'
                    f'若自动镜像未同步 tag，可用 workflow_dispatch 并填写 tag_ref 在 Gitee 创建该 tag')
            delay = min(poll, remaining)
            log(f'Gitee 尚未出现 tag {tag}（第 {checks} 次检查），{delay:.1f}s 后再查，剩余 {remaining:.0f}s')
            time.sleep(delay)

    with tempfile.TemporaryDirectory(prefix='gitee-release-sync-') as tmp:
        # 2. Download and hash every GitHub asset before touching Gitee.
        specs = {}
        assets = release.get('assets') or []
        log(f'GitHub Release 含 {len(assets)} 个附件，开始下载并计算 sha256')
        for asset in assets:
            name = safe_name(asset.get('name'))
            if name in specs:
                raise SyncError(f'GitHub Release 中存在重复附件名: {name}')
            path, sha256, size = download_github_asset(http, github, asset, tmp, max(0, args.download_retries))
            specs[name] = {'name': name, 'path': path, 'sha256': sha256, 'size': size}
            log(f'已下载 {name}（{size} 字节，sha256={sha256[:12]}...）')

        # 3. Create / update Release fields.
        release_id, release_action = ensure_release(gitee, release, tag, default_branch)

        # 4. Reconcile attachments one by one, then prune extras.
        verify = not args.no_verify_downloads
        counts = {'uploaded': 0, 'kept': 0, 'deleted': 0}
        for name in sorted(specs):
            status = ensure_asset(gitee, release_id, specs[name], max(0, args.upload_retries),
                                  verify, retries)
            counts[status] += 1

        attachments = gitee.list_attach_files(release_id)
        extras = [a for a in attachments if a.get('name') not in specs]
        if extras and args.no_prune_assets:
            for asset in extras:
                log(f'附件 {asset.get("name")}: Gitee 多余附件（--no-prune-assets，保留）')
        else:
            for asset in extras:
                gitee.delete_attach_file(release_id, asset['id'])
                counts['deleted'] += 1
                log(f'附件 {asset.get("name")}: Gitee 多余附件，已删除')

        # 5. Verify final state.
        verify_final_assets(gitee, release_id, specs, allow_extras=args.no_prune_assets)

    summary = (f'同步完成: GitHub Release `{tag}` -> Gitee Release id={release_id} '
               f'（{release_action}）；附件 kept={counts["kept"]} uploaded={counts["uploaded"]} '
               f'deleted={counts["deleted"]}；共 {len(specs)} 个附件，'
               f'{"已回读 sha256 校验" if verify else "未回读校验"}。')
    log(summary)
    write_step_summary(
        '### Gitee Release 同步结果\n\n'
        '| 项目 | 值 |\n| --- | --- |\n'
        f'| Tag | `{tag}` |\n'
        f'| Gitee Release ID | `{release_id}` |\n'
        f'| Release 字段 | {release_action} |\n'
        f'| 附件 | 共 {len(specs)} 个；保留 {counts["kept"]}，上传 {counts["uploaded"]}，删除 {counts["deleted"]} |\n'
        f'| 内容校验 | {"回读 sha256 一致" if verify else "未回读校验（--no-verify-downloads）"} |\n')
    return 0


def main(argv=None):
    args = parse_args(argv)
    try:
        return run(args)
    except SyncError as exc:
        log(f'ERROR: {redact(exc)}')
        return 1
    except KeyboardInterrupt:
        log('已中断')
        return 130


if __name__ == '__main__':
    sys.exit(main())
