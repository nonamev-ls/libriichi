# libriichi

`mjapi-server` 用的 **libriichi**：一个 wheel，四麻和三麻都在里面。

libriichi 是 [Mortal](https://github.com/Equim-chan/Mortal) 仓库里的 Rust 扩展，
不在 PyPI 上；三麻是 [mortal-sanma](https://github.com/Mateces/mortal-sanma) 的 fork。
两份源码几乎每个常量都不一样，**不能合并成一个模块**，但可以打包成一个 wheel：

```
libriichi/
├── __init__.py      # 门面：four / three 两个命名空间
├── _four.<abi>.pyd  # 四麻：46 个动作、136 张牌、有吃
└── _three.<abi>.pyd # 三麻：44 个动作、108 张牌、无吃、有拔北
```

本仓库不复制上游源码，只做三件事：

1. 锁定上游 commit，按 `pins.env` 拉取；
2. 用 GitHub Actions 交叉编译成 Windows / Linux × x64 / arm64 × CPython 3.11–3.13；
3. 把每一对 `_four` / `_three` 合成一个 wheel。

```
majai/
├── mjapi-server/      # HTTP 服务（消费这个 wheel）
└── libriichi/         # ← 本目录
    ├── pins.env       # 上游 repo + commit，CI 与本地脚本的唯一事实来源
    ├── python/libriichi/__init__.py   # 门面，打进 wheel
    ├── scripts/
    │   ├── build.sh          # 本机编（默认两个都编并合并）
    │   ├── merge_wheels.py   # 合并两个 wheel
    │   └── install.sh        # 装进某个 venv 并验证两个扩展
    └── .github/workflows/build-libriichi.yml
```

## 为什么是两个二进制

| | 四麻 | 三麻 |
|---|---|---|
| 上游 | `Equim-chan/Mortal` @ `0cff2b5` | `Mateces/mortal-sanma` @ `bf69bc3` |
| `ACTION_SPACE` | 46（含吃 3 个槽位） | 44（去吃掉 3 个，加拔北 1 个） |
| `obs_shape` | 1012 × 34 | 780 × 34 |
| `GRP_SIZE` | 7 | 6 |

两个 fork 的源码 diff 出来是 **1479 行、26 个文件**，改的是手牌结构、牌编码、动作空间、
观测编码，不是加个参数就能切换的。所以是两个 `.pyd`，靠模块名区分：

```python
import libriichi

libriichi.four.consts.ACTION_SPACE     # 46
libriichi.three.consts.ACTION_SPACE    # 44
libriichi.four.mjai.Bot                # 四麻的 Bot
libriichi.three.mjai.Bot               # 三麻的 Bot
```

四麻那份还平铺到了顶层，所以按上游写法写的代码不用改：

```python
from libriichi.mjai import Bot          # → libriichi.four.mjai.Bot
from libriichi.consts import obs_shape  # → libriichi.four.consts.obs_shape
```

三麻没有默认值可用，必须显式写 `libriichi.three` —— 两种规则之间没有"猜一个"的余地。

## 下载

打 tag 之后，Releases 页面会挂上合并好的 wheel：

```
https://github.com/nonamev-ls/libriichi/releases
```

一次只需要一个文件，按三个标签挑：

```
libriichi-0.1.0-cp313-cp313-win_amd64.whl
libriichi-0.1.0-cp313-cp313-manylinux_2_17_aarch64.whl
```

| 位置 | 取值 |
|---|---|
| 版本 | 上游 crate 的版本，与 tag 对应 |
| cpXXX | 目标解释器版本，必须与要装进去的那个 venv 一致 |
| 平台标签 | `win_amd64` / `win_arm64` / `manylinux_2_17_x86_64` / `manylinux_2_17_aarch64` |

branch push 的产物只在 Actions → 该次运行 → Artifacts 里，名字是
`libriichi-merged`（合并后）和 `libriichi-<flavor>-cp<版本>-<架构>-<系统>`（合并前的半成品）。

## 装进 mjapi-server

```bash
bash scripts/install.sh ~/Downloads/libriichi-0.1.0-cp313-cp313-win_amd64.whl ../mjapi-server/.venv
```

装完脚本会 import 一次，打印两个扩展各自的 `ACTION_SPACE` 与 `Bot`：装错架构、
装成半成品、或者 `_three` 缺失，都会当场报错。

装进项目的 `.venv` 时 `extra_sys_path` 留空即可；装到别处就把它指过去：

```yaml
engines:
  mortal-4p:
    extra_sys_path:
      - ../libriichi/.venv/Lib/site-packages   # Linux/macOS 是 lib/python3.x/site-packages
```

四麻和三麻共用这一个环境即可，不需要再准备两个 venv。

## CI 编什么

`build-libriichi.yml` 的矩阵是 2 个 flavor × 4 个平台 × 3 个 Python = **24 个半成品 wheel**，
再由 merge job 两两合成 **12 个**：

| 平台 | 构建机 | target | wheel 标签 |
|---|---|---|---|
| Linux x64 | `ubuntu-latest` | `x86_64-unknown-linux-gnu` | `manylinux_2_17_x86_64` |
| Linux arm64 | `ubuntu-latest`（交叉） | `aarch64-unknown-linux-gnu` | `manylinux_2_17_aarch64` |
| Windows x64 | `windows-latest` | `x86_64-pc-windows-msvc` | `win_amd64` |
| Windows arm64 | `windows-latest`（交叉） | `aarch64-pc-windows-msvc` | `win_arm64` |

几个实现上的选择：

- **模块名在构建时改**。两个上游 crate 的 `#[pymodule]` 都叫 `libriichi`，直接编会在
  一个包里撞名。CI 和 `build.sh` 都只改这一行 `fn libriichi(...)` → `fn _four/_three(...)`，
  再配 `module-name = "libriichi._four"` 与 `python-source = "python"`。
- **4p 的 `[lib] name` 是 `riichi`**。它不能泄漏到模块名里，否则会产出 `riichi.pyd`，
  而 `PyInit_riichi` 这个符号根本不存在，要到 import 时才会炸。
- **合并用标准库重算 RECORD**（`scripts/merge_wheels.py`），不依赖额外的 wheel 包；
  两份 wheel 的版本或 tag 对不上就拒绝合并，而不是产出一个人看不懂的包。
- **不用 abi3**。libriichi 走 numpy 的 C API，稳定 ABI 覆盖不到，所以每个 CPython
  小版本一个 wheel。矩阵里的 `python` 就是为这个存在的。
- **Linux 交叉用 manylinux 容器**（`maturin-action` 选 `manylinux: auto`），
  aarch64 用 `manylinux_2_17-cross` 镜像，不需要 QEMU。
- **Windows arm64 交叉**跑在 `windows-latest` 上：镜像自带
  `MSVC v143 - C++ ARM64 build tools`，`ilammy/msvc-dev-cmd` 负责把 arm64 的
  `link.exe` 放进 PATH；pyo3 侧用 `PYO3_CROSS=1` + `PYO3_CROSS_PYTHON_VERSION` 指明目标解释器。
- **只有原生 x64 会跑 import 冒烟**（arm64 的 wheel 在 x64 机器上装不上）。冒烟会断言
  当前 flavor 的 `ACTION_SPACE`，所以"checkout 错了源码"这类错误也拦得住。

### 触发

| 事件 | 行为 |
|---|---|
| push 到 `main` | 全量构建 + 合并，产物只作为 Actions artifact |
| 打 tag（`v*`） | 全量构建 + 合并 + 建 Release，12 个 wheel 全部挂上去 |
| Pull request | 全量构建，验证改动没把构建弄坏 |
| 手动 `workflow_dispatch` | 可临时指定 `mortal_ref` / `sanma_ref`（commit、tag 或分支），用来试上游新版本 |

手动跑一次：

```bash
gh workflow run build-libriichi.yml -f mortal_ref=main
```

## 本地构建

```bash
bash scripts/build.sh          # 两个都编，合并成一个 wheel（默认）
bash scripts/build.sh 4p       # 只编四麻，调试用
PYTHON=../mjapi-server/.venv/Scripts/python.exe bash scripts/build.sh
```

脚本会：读 `pins.env` → 拉指定 commit 到 `src/<flavor>/` → 改 `#[pymodule]` 名 →
补 `pyproject.toml` 与门面 → `maturin build` → 合并。产物在 `dist/`。

需要 Rust 工具链（`rustup`）和 `maturin`（脚本会装）。首次编译较慢：上游 release
profile 开了 `lto = true` + `codegen-units = 1`，这是 3–8 分钟的量级。

## 升级上游

1. 改 `pins.env` 里对应的 `*_REF`；
2. 本地跑一遍 `scripts/build.sh`，装进 mjapi-server 跑
   `tools/smoke_test.py` 与 `tools/verify3p_http.sh`；
3. 推上去，打 tag，把新 wheel 换进部署目录。

矩阵、模块名、合并逻辑都不需要动。上游如果改了 `#[pymodule]` 的函数名，
`build.sh` 与 CI 会在改名那一步直接失败，而不是编出一个 import 不了的包。

## 许可

libriichi 与其上游（Mortal / mortal-sanma）是 **AGPL-3.0**。本目录只有构建配置、
一个门面和几个脚本，不含上游源码；但**产出的 wheel 是 AGPL 代码的编译结果**，
随服务分发时同样受 AGPL 约束（包括第 13 条的网络使用条款）。自用无所谓，
对外提供服务前请自行确认。
