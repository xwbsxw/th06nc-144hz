# th06nc-144hz

Unlocks high-refresh presentation (144 Hz and up) for **Touhou Koumakyou: New Classic** (Steam)
while keeping the simulation at its original **60 Hz** – same speed, same hitboxes.
Sprite positions are interpolated between the two 60 Hz logic frames, so the extra frames are
real motion, not duplicates.

* Supported build: **v1.0.8, Steam build of 2026-12-11** (`th06nc.exe` SHA-256 `ef36252b…`).
* Install: copy `dxgi.dll` next to `th06nc.exe`. Uninstall: delete it.
* Not affiliated with Team Shanghai Alice. No game files included.

Chinese documentation below. — 中文说明见下。

---

## 1. 它解决什么问题

这作是 2002 年原版的重制版，引擎把逻辑和画面都锁在 60Hz：即使你的显示器是 144/165/240Hz，画面依然每 16.67ms 才更新一次，快速移动的弹幕看起来是“跳格”的。

本补丁把**呈现**和**模拟**拆开：

| 部分 | 频率 |
| --- | --- |
| 游戏逻辑（update） | **60 Hz，与原版完全一致**（速度、判定不变） |
| 画面呈现（draw + Present） | **跟随显示器刷新率** |
| 判定位置 | 在两次逻辑帧之间做**线性插值**，所以多出来的帧是连续运动 |

![144fps](docs/screenshot_144fps.png)

（截图里加载了up主：Jin_cpp的自机强化 mod）
## 2. 支持范围

| 项目 | 值 |
| --- | --- |
| 游戏 | 东方红魔乡：新典 / Touhou Koumakyou: New Classic |
| 版本 | **v1.0.8，Steam 构建 2026-12-11** |
| `th06nc.exe` | 7,287,808 字节，SHA-256 `ef36252b990b9b4a402f7e1730758b3af0e924b7ed21f14c2df726987534c90d` |
| 系统 | Windows 10/11 x64 |
| 显示器 | 刷新率 > 60Hz（60Hz 显示器上补丁不做任何事） |

补丁按 exe 精确识别构建；换成别的版本会**自动拒绝加载**（不会破坏游戏）。

## 3. 安装 / 卸载

安装：把 `release/dxgi.dll` 复制到游戏目录（与 `th06nc.exe` 同级），正常从 Steam 启动。

```
...\steamapps\common\th06nc\dxgi.dll
```

卸载：删掉这个 `dxgi.dll` 即可，游戏立即恢复原状。

日志写在 `%TEMP%\th06nc_144hz.log`，每秒一行，形如：

```
1s: upd=144 runs=60 | draw=144 | sprites=6200 blended=4100 (player=2100 scale=0)
```

- `draw` = 实际呈现帧率，`runs` = 真正跑的逻辑帧（应恒为 60）；
- `blended` = 被插值的判定数，`player` / `scale` = 按规则跳过的数量。

## 4. 实现概要

补丁是一个 **`dxgi.dll` 代理**（游戏按名加载它，Windows 会优先命中游戏目录）。`DllMain` 不做任何事，真正的初始化推迟到游戏第一次调用 `CreateDXGIFactory*` 时，避免加载锁问题。

| 目标 | RVA（本构建） | 作用 |
| --- | --- | --- |
| `update` | `0x26730` | 逻辑帧，用 1/60s 累加器节流 |
| `draw` | `0x26900` | 绘制整帧 |
| 每帧函数 | `0x26db0` | 含 Present/翻屏，**不能整段替换**（替换会导致画面冻结） |
| 帧间隔全局 | `0x140f78310` | QPC ticks，默认 166667(=16.67ms)；调用前后临时缩放为 1/刷新率 |
| `sprite_draw` | `0x75020` | 所有 AnmVm 的绘制点，在此做插值 |
| AnmVm 字段 | `+0xc8` 位置 / `+0xe4` 缩放 / `+0xf8` 脚本 | 插值读写点 |
| 玩家结构 | `0x549ff0` | 落在其内（约 0xB000 字节）的判定**不插值** |

插值规则：

1. **玩家自己的判定不插值**（自机、子机、炸弹、自机子弹）——它们由玩家实时操控，插值会引入延迟，导致抖动、判定点与贴图错位；
2. **缩放正在变化的判定不插值**（如魔理沙的穿透激光）——逐帧生长的光束插值后会断裂；
3. 其余（敌机、敌弹、道具）在前后两次逻辑帧之间按相位线性插值，绘制后立即还原 VM 字节。

录像回放的 8 倍快进靠“同一帧内连续多次 update”实现，因此节流规则是：**每帧第一次 update 走节流，同帧第 2 次及以后一律放行**。

更完整的逆向记录、失败方案与地址推导过程见 [`docs/REVERSE_ENGINEERING_zh.md`](docs/REVERSE_ENGINEERING_zh.md)。

## 5. 已知限制

- **只支持上面那一份 exe**。游戏每次更新都要重新适配（RVA 会变）。
- **目标刷新率目前写死为 144Hz**（`src/th06nc_144hz.c` 里的 `DISPLAY_HZ`）。165/240Hz 显示器同样是 144Hz 输出；要改就改这个常量再重新编译（`build.ps1`）。
- 插值最多引入 **1 个 60Hz 帧（约 16ms）的视觉延迟**，对高速弹幕的判断是轻微影响。
- 自机本身仍是 60Hz 台阶运动（未被插值），周围敌弹是平滑的——两者对比时观感略有差异。
- 与第三方 mod（如自机强化 mod）可共存，但未做系统性测试。
- 不改变判定、不改录像数据；录像回放在高刷下按 60Hz 逻辑播放。

## 6. 致谢与灵感来源

- **[Touhou HFR](https://github.com/vittorioromeo/th12_hfr)**（Vittorio Romeo）——本项目的**直接灵感来源与先例**。
  它最早实现了“逻辑 60Hz + 按刷新率插值呈现”的完整方案，并公开了上一构建的 profile（`sprite_draw`、AnmVm 字段偏移、
  `node_callback=0x08 / node_argument=0x38` 等）。本补丁的插值思路与这些偏移的直接利用都源自该项目；
  本仓库只是针对 **2026-12-11 新构建**重新定位了全部地址，并采用了不同的节流点（帧间隔全局而非等待函数）。
- **[MinHook](https://github.com/TsudaKageyu/minhook)**（Tsuda Kageyu，BSD-2-Clause）——函数挂钩库。
- **[th06nc-reimu-marisa-mod](https://github.com/Jin-cpp/th06nc-reimu-marisa-mod)**（Jin-cpp）——其 `PlayerOff`
  偏移表（玩家结构基址 `0x549ff0`、BombTimer `+0x7AC4`、子机 VM `+0x9F38` 等）被用来判定“哪些判定属于玩家、不应插值”。
- 游戏本体 © Team Shanghai Alice / 上海爱丽丝幻乐团，重制版 © Shanghai Alice Reprise。

## 7. 许可

本项目源码以 MIT 许可发布（见 `LICENSE`）。MinHook 为 BSD-2-Clause，作为第三方依赖单独引入。
本仓库**不包含**任何游戏文件、美术资源或 exe。
