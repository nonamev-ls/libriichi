# libriichi

`libriichi` 是面向立直麻将 AI（[Mortal](https://github.com/Equim-chan/Mortal) 与 [mortal-sanma](https://github.com/Mateces/mortal-sanma)）的原生推理核心库，基于 **C++20 + CMake + CPython C-API** 实现。单份 C++ 源码通过编译期规则参数化同时提供四人麻将（`four`）与三人麻将（`three`）引擎，无任何第三方 C++ 依赖，构建期亦无需 NumPy 头文件。

## 状态

- **推理核心（稳定可用）**：`consts`、`state`（`PlayerState` / `ActionCandidate` / `encode_obs` v1–v5）与 `mjai.Bot` 已通过完整单元测试及与原版 Rust wheel 的逐位一致性校验。
- **兼容性存根**：本仓库聚焦在线推理，`dataset`、`arena`、`stat` 子模块仅保留接口定义，实例化时抛出 `NotImplementedError`。

## 快速开始与用法

### 从 GitHub Releases 安装 wheel

前往 [Releases](https://github.com/nonamev-ls/libriichi/releases) 下载与当前 Python 版本及系统架构匹配的 `.whl`（`pre` 为最新 `main` 自动构建的预发行版，`vX.Y.Z` 为手动触发的版本发布）：

```bash
pip install numpy
pip install libriichi-0.1.0-cp313-cp313-win_amd64.whl
```

| 平台标签 | 对应环境 | 支持的 Python |
|---|---|---|
| `win_amd64` | Windows x64 | CPython 3.11 / 3.12 / 3.13 |
| `manylinux_2_28_x86_64` | Linux x86_64 | CPython 3.11 / 3.12 / 3.13 |
| `manylinux_2_28_aarch64` | Linux arm64 | CPython 3.11 / 3.12 / 3.13 |

### Python API 示例

对外公开接口与原版 `libriichi` 保持一致，四麻默认平铺于顶层，三麻需显式选择 `libriichi.three`：

```python
import libriichi

# 显式选择四麻或三麻命名空间
libriichi.four.consts.ACTION_SPACE     # 46
libriichi.three.consts.ACTION_SPACE    # 44
bot_4p = libriichi.four.mjai.Bot(engine_4p, player_id=0)
bot_3p = libriichi.three.mjai.Bot(engine_3p, player_id=0)

# 顶层默认映射为四麻（兼容上游 Mortal 写法）
from libriichi.consts import obs_shape   # -> libriichi.four.consts.obs_shape
from libriichi.mjai import Bot           # -> libriichi.four.mjai.Bot
```

| 命名空间 | 玩家数 | `ACTION_SPACE` | `obs_shape` | `GRP_SIZE` | 规则差异 |
|---|---|---|---|---|---|
| `libriichi.four` | 4 | 46 | `(1012, 34)` (v4) | 7 | 含吃（3 槽位） |
| `libriichi.three` | 3 | 44 | `(780, 34)` (v5) | 6 | 无吃、支持拔北（`nukidora`）、三麻自摸损 |

## 构建与测试

依赖要求：支持 C++20 的编译器（MSVC v143+ / GCC 11+ / Clang 14+）、CMake 3.20+、Python 3.11+（含开发头文件），运行 Python 测试需安装 `numpy`。

### Windows（MSVC + Ninja）

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build.ps1
```

脚本会自动通过 `vswhere`（或 `-BuildTools <path>` / `$env:VS_BUILD_TOOLS`）定位 Visual Studio Build Tools，完成 CMake 编译、运行 `ctest` 与 [test_api.py](tests/test_api.py)，并将包输出到 `build/stage/`。追加 `-Wheel` 可同时生成 `dist/*.whl`。

### Linux / macOS

```bash
# C++ 核心与单元测试
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DLIBRIICHI_BUILD_PYTHON=OFF -DLIBRIICHI_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# 构建 PEP 517 wheel
python -m pip wheel --no-deps -w dist .
```

### 代码风格与差分验证

```bash
# C++ 与 Python 风格检查（Google Style）
clang-format --dry-run --Werror --style=file $(find cpp -type f \( -name '*.hpp' -o -name '*.cpp' \))
ruff check python tests cmake scripts

# 可选：与原始 Rust wheel 做逐事件差分比对
python tests/test_parity.py --golden-wheel /path/to/libriichi-rust.whl
```

## 目录索引

| 路径 | 说明 |
|---|---|
| [CMakeLists.txt](CMakeLists.txt) | 统一 CMake 构建脚本（`riichi_core`、`_core`、`riichi_tests`） |
| [pyproject.toml](pyproject.toml) | `scikit-build-core` 打包配置与 `ruff` 规则 |
| [.clang-format](.clang-format) | Google C++20 格式化配置 |
| [cpp/](cpp/) | C++20 核心引擎头文件、实现、CPython C-API 绑定与单元测试 |
| [data/](data/) | 共享查表数据（和牌分解 / 数牌与字牌向听表，约 243 KB） |
| [python/libriichi/](python/libriichi/) | Python 门面模块、PEP 561 类型存根（`.pyi`）与 `py.typed` |
| [tests/](tests/) | Python API 冒烟测试与基准 wheel 差分验证脚本 |
| [scripts/](scripts/) | Windows 本地构建脚本（`build.ps1`）与版本更新工具（`set_version.py`） |
| [.github/workflows/](.github/workflows/) | CI 测试、自动 pre 编译与手动发版工作流 |

## CI 与发版流程

| 工作流 | 触发方式 | 产物与行为 |
|---|---|---|
| [ci.yml](.github/workflows/ci.yml) | push / PR 到 `main` | 检查 `clang-format`、`ruff`、LF 换行，并在 Linux/Windows 运行 `ctest` 与 `test_api.py` |
| [pre-release.yml](.github/workflows/pre-release.yml) | push 到 `main`（自动，忽略 `*.md`）或手动触发 | 生成版本号 `X.Y.Z.dev<run_number>`，交叉编译 Linux x64/arm64 + Windows x64 wheel 并更新滚动 `pre` Release |
| [release.yml](.github/workflows/release.yml) | 手动 `workflow_dispatch` | 输入 PEP 440 版本号（如 `0.2.0` 或 `0.2.0rc1`），校验 tag 不重复后编译全平台 wheel 并发布带 Release Notes 的正式/预发布版本 |

通过 GitHub CLI 手动触发指定版本号编译：

```bash
gh workflow run release.yml -f version=0.2.0
```

## 联系与贡献

- 问题反馈与建议：请提交 [GitHub Issues](https://github.com/nonamev-ls/libriichi/issues)。
- 代码规范：C++ 遵循 [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html)，Python 遵循 [Google Python Style Guide](https://google.github.io/styleguide/pyguide.html)，文档遵循 [Google README Guide](https://google.github.io/styleguide/docguide/READMEs.html)。
- 提交信息规范：采用 [Conventional Commits](https://www.conventionalcommits.org/)，并保持所有文本文件为 LF 换行。

## 许可与致谢

观测编码结构、动作空间定义与核心查表算法兼容并致敬上游 [Mortal](https://github.com/Equim-chan/Mortal) 与 [mortal-sanma](https://github.com/Mateces/mortal-sanma) 项目。

本项目遵循 **AGPL-3.0-or-later**（见 [LICENSE](LICENSE)）。
