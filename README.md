# libriichi

面向立直麻将 AI 推理的 **libriichi** 原生引擎：纯 **C++20 + CMake + CPython C-API** 实现，零第三方 C++ 依赖、构建期无需 NumPy 头文件，单个扩展模块 `libriichi._core` 同时内置四人麻将（`four`）与三人麻将（`three`）两套规则引擎。

## 架构概览

```text
libriichi/
├── CMakeLists.txt                   # 统一 CMake 构建：riichi_core + _core + riichi_tests
├── pyproject.toml                   # scikit-build-core PEP 517 打包配置
├── cmake/embed_data.py              # 构建期嵌入/解压查表数据
├── data/                            # 共享查表数据（和牌分解 / 数牌与字牌向听表，约 243 KB）
│   ├── agari.bin.gz
│   ├── shanten_jihai.bin.gz
│   └── shanten_suhai.bin.gz
├── cpp/
│   ├── include/libriichi/           # 规则参数化（FourPlayer / ThreePlayer）核心头文件
│   │   ├── tile.hpp / hand.hpp / chi_type.hpp / ruleset.hpp / rankings.hpp / json.hpp
│   │   ├── algo/{point,shanten,agari,sp}.hpp
│   │   ├── mjai/event.hpp
│   │   ├── state/{action,item,player_state,obs_encoder}.hpp
│   │   └── agent/mortal_agent.hpp
│   ├── src/                         # 核心实现与零第三方依赖 CPython C-API 绑定
│   │   ├── bindings/{py_module,py_consts,py_state,py_mjai,py_numpy,py_stubs}.*
│   │   └── ...
│   └── tests/test_core.cpp          # 独立 C++ 单元测试（ctest）
├── python/libriichi/                # Python 门面与 PEP 561 类型存根
│   ├── __init__.py
│   ├── __init__.pyi
│   └── py.typed
├── tests/
│   ├── test_api.py                  # Python 公开 API 测试
│   └── test_parity.py               # 与基准 wheel 的差分一致性验证
├── scripts/build.ps1                # Windows (MSVC + Ninja) 本地构建与测试脚本
└── .github/workflows/build-libriichi.yml
```

## 对外 Python API

对外公开接口与原 Mortal / mortal-sanma 推理核心完全兼容：

```python
import libriichi

# 显式选择四麻或三麻命名空间
libriichi.four.consts.ACTION_SPACE     # 46
libriichi.three.consts.ACTION_SPACE    # 44
libriichi.four.mjai.Bot                # 四麻 Bot(engine, player_id)
libriichi.three.mjai.Bot               # 三麻 Bot(engine, player_id)

# 顶层默认平铺四麻，兼容上游 Mortal 写法
from libriichi.mjai import Bot           # -> libriichi.four.mjai.Bot
from libriichi.consts import obs_shape   # -> libriichi.four.consts.obs_shape
```

| 命名空间 | 玩家数 | `ACTION_SPACE` | `obs_shape` | `GRP_SIZE` | 特殊规则 |
|---|---|---|---|---|---|
| `libriichi.four` | 4 | 46 | `(1012, 34)` (v4) | 7 | 含吃（3 槽位） |
| `libriichi.three` | 3 | 44 | `(780, 34)` (v5) | 6 | 无吃、有拔北（`nukidora`）、三麻自摸损 |

> **说明**：本版本聚焦于推理核心（`consts` / `state` / `mjai.Bot`）。`dataset`、`arena`、`stat` 子模块保留了兼容接口与类定义，实例化时抛出 `NotImplementedError`。

## 本地构建与测试

依赖要求：支持 C++20 的编译器（MSVC v143+ / GCC 11+ / Clang 14+）、CMake 3.20+、Python 3.11+（含开发头文件），运行 Python 测试与推理时需安装 `numpy`。

### Windows (MSVC + Ninja)

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build.ps1
```

脚本会通过 `vswhere`（或 `-BuildTools <path>` / `$env:VS_BUILD_TOOLS`）定位 Visual Studio Build Tools，加载 `vcvars64.bat` 并使用 Ninja 编译 `riichi_core`、`_core` 与 `riichi_tests`，随后运行 `ctest` 与 `tests/test_api.py`，并将完整包输出到 `build/stage/`。如需生成 `.whl` 包，追加 `-Wheel` 参数（可通过 `-Python <path>` 指定目标 Python 解释器）。

### Linux / macOS

```bash
# C++ 核心与单元测试
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLIBRIICHI_BUILD_PYTHON=OFF -DLIBRIICHI_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# 构建并安装 Python 包 / wheel（基于 scikit-build-core）
pip wheel --no-deps -w dist .
```

### 差分一致性验证（可选）

如果手头保留了原始 Rust 版 `libriichi` wheel，可运行差分测试验证四麻（v1–v4）与三麻（v5）所有观测张量、动作掩码和 `Bot.react()` 输出是否逐位一致：

```bash
python tests/test_parity.py --golden-wheel /path/to/libriichi-rust.whl
# 可选传入自定义三麻 mjai 日志流：
python tests/test_parity.py --golden-wheel /path/to/libriichi-rust.whl --fixture-3p /path/to/3p.jsonl
```

## 致谢与许可

状态编码格式、规则动作空间及核心算法设计兼容并致敬上游 [Mortal](https://github.com/Equim-chan/Mortal) 与 [mortal-sanma](https://github.com/Equim-chan/mortal-sanma) 项目；`data/` 中的向听与和牌查表数据延续自上游算法表。

本项目遵循 **AGPL-3.0-or-later**（见 [LICENSE](LICENSE)）。
