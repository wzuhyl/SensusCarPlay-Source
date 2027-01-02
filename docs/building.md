# 构建、打包与发布

> 本文档由 [README](../README.md) 迁出。基础的克隆、构建、预览与测试命令见 [README「构建与测试」](../README.md#构建与测试)。

## 商店仓库产物

产物在 `out/package`。若把 [SPAppstore-SampleRepo](https://github.com/aaayd/SPAppstore-SampleRepo) 放在与本目录同级的 `SPAppstore-SampleRepo` 目录，`build.py` 会顺带生成 VoCarplay 的商店仓库到 `out/repo-0x000000EB`（也可用 `repo-tool.py` 手动 `init` / `add` / `check`）。


## 打包 U 盘 VBF

`tools/build_release.py` 使用 `app.conf` 和 `tools/vbf-version.conf` 读取当前版本，执行 ARM 构建、部署型 VBF 打包及逐文件校验，并生成安装 ZIP、SHA256 清单、安装回滚说明和中文更新记录。GitHub Build 工作流使用同一个工具。

```sh
python tools/build_release.py --deploy-vbf path/to/SPAppstore/tools/deploy-vbf.py
```

默认产物在 `out/releases/<VersionName>`。已经构建的同版本 `out/package` 可以用 `--skip-build` 直接打包，`--output` 可指定产物目录。

下一版本可用 `--set-version <名称> --app-version <整数> --sw-version <字母> --summary <简介> --sync-only` 同步应用清单、程序日志、QML 版本和版本台账。补齐 `docs/changelog.md` 与 `README.homebrew.md` 中本版本的发布说明后，运行上述打包命令。仅在打包外壳需要更换字母时，可单独指定 `--sw-version`。

打包无 Homebrew 冷启动封装 VBF（模板可用任意 31494215 外壳，如 `AppStore_v18.vbf` 或之前构建的封装；1.0.16 起外壳字母 `ZZ` 已用尽，下面以 1.0.15 为例）：

```sh
python tools/coldstart/build_coldstart.py \
  --template AppStore_v18.vbf \
  --zip packages/0x000000E9-1.0.15-beta-cn.zip \
  --version ZZ \
  --out SensusCarPlay_v1.0.15-beta-cn_coldstart.vbf
python tools/coldstart/verify_coldstart.py SensusCarPlay_v1.0.15-beta-cn_coldstart.vbf --package-id 0x000000E9 --app-version 56
```

## Gitee Release 同步

配置 fork 自己的 `GITEE_REPO` variable 和 `GITEE_TOKEN` secret 后，GitHub Release 发布事件才会同步到配置的目标仓库，也可用 `workflow_dispatch` 按 tag 回填历史版本。详见 [gitee-release-sync.md](gitee-release-sync.md)。
