# 东方红魔乡：新典 — 插件适配与自研高刷：进度笔记

> 2026-12-13 追加：游戏更新到 v1.0.8（构建 2026-12-11 23:03），本文件的“立绘分离”部分暂时作废
> （`data\*.dat` 全被替换）。下面是新构建上的自研高刷进度。

## A. 新版（v1.0.8 / 2026-12-11 构建）已确认的事实

- `th06nc.exe`：7,287,808 字节，SHA256 `ef36252b990b9b4a402f7e1730758b3af0e924b7ed21f14c2df726987534c90d`
- `SizeOfImage = 0xfcb000`（旧版 `0xcbc000`）；`image base = 0x140000000`
- **引擎代码存在两份**（多仿真引擎，为了播放旧版录像）：
  - 当前引擎 sprite_draw = **RVA `0x75020`**（实测每秒 1000–2600 次调用）
  - 归档引擎 sprite_draw = **RVA `0xa0d90`**（正常游戏不调用）
- **AnmVm 结构未变**：位置 `+0xc8`(3×float)、缩放 `+0xe4`(2×float)、旋转 `+0x9c`、flags `+0xc4`、
  脚本指针 `+0xf8`。实测读到 `pos=(88.5,46.9) scale=1.0`，正常。
- **绘制分发循环**：`0x1400269d0` 起
  ```
  mov 0x8(%rsi),%rax      ; node->callback
  mov 0x38(%rsi),%rcx     ; node->argument
  call *%rax
  cmp $0x2,%eax
  je  0x1400269d0
  ```
  与旧版 HFR profile 的 `node_callback=0x08`、`node_argument=0x38` 完全一致。
- **每帧调用链**（实测，全部路径一致的后三层）：
  ```
  sprite_draw(0x75020)
    ← 各系统绘制回调: 0x7f229 / 0x7f3bb / 0x7f52c / 0x82164 / 0x77a87 / 0x77c83
                     0x860cf / 0x8613d / 0x86198 / 0x861a7 / 0x862e6
    ← 0x269da   (draw 分发循环)
    ← 0x2a1c3
    ← 0x30b136  (位于函数 0x30b030 内，形似主循环)
  ```
- 旧版 HFR v0.13 的 profile 对新构建**全部失效**：31 条特征码里唯一匹配 4 条、多处匹配 15 条、
  12 条彻底消失；旧函数开头（`push %rbx; sub $0x30,%rsp; mov 0xc4(%rdx),%eax`）在新版已不存在于
  任何函数入口（编译器重新分配了寄存器）。

## B2. 帧结构（2026-12-13 凌晨实测）

**60Hz 不是 Sleep、也不是 vsync 压的**，而是 DxLib 的**可等待计时器**：

| 调用 | 位置 |
| --- | --- |
| `CreateWaitableTimerExW` | `0x275d9` |
| `SetWaitableTimerEx`（设置下一帧到期时间） | `0x26d77` |
| `WaitForSingleObject`（等待） | `0x26d89` |

**主循环**（函数 `0x29420`，循环体 `0x29bc0` … `0x2a34b`）骨架：

```
0x29f01:  call 0x213c0        ; 疑似 ProcessMessage / 输入
0x29f08:  call 0xe2e90
0x29f12:  call 0xe30a0
0x29f19:  call 0xe3050
...      （若干 0x25280 / 0x33c200 / 0x30a800 等工具函数）
0x2a038:  call 0x5ce40
0x2a042:  call 0x26730        ; 疑似 update 之一
0x2a0e9:  call 0x26730
0x2a1be:  call 0x26900        ; <== DRAW（内含 0x269d0 绘制分发循环）
0x2a1c3:  call 0x26db0        ; <== 帧等待（waitable timer）
0x2a1cb:  call 0x10e440
0x2a33b:  jne  0x29bc0        ; 循环
```

`0x26900`（draw）内部：`call 0x140002240` → … → 绘制分发循环 `0x269d0`：
```
mov 0x8(%rsi),%rax ; node->callback
mov 0x38(%rsi),%rcx; node->argument
call *%rax
cmp $0x2,%eax ; je 0x1400269d0
```

## B3. 阶段 1 的实现方案（待做）

1. **放开帧率**：在 `0x26db0`（帧等待）里把 waitable timer 的周期从 1000/60 改成 1000/刷新率
   （或直接跳过等待，由我们自己的节拍控制）。
2. **逻辑仍 60Hz**：定位 update 函数后，用累加器让它每 1000/60 ms 才真正执行一次，
   其余帧只跑 draw。
3. **插值**：在 `0x75020`（sprite_draw）钩子里，用 VM 的上一帧/当前帧位置（`+0xc8`）与相位混合，
   写回 VM 后再调用原函数（HFR 用的是同一手法：改 VM 字段 → 调原函数 → 还原）。

**还缺**：确认 update 到底是 `0x26730` 还是 `0x5b850`/`0xe2e90`——需要再读一段反汇编，
或在运行时对候选函数打点、比较 VM 位置是否在调用前后发生变化（更稳妥）。

## B9. 用户反馈与修正（2026-12-13 03:00 之后）

**反馈 1**：144 帧确认，但自机/子机抖动、判定点乱动、魔理沙穿透激光断裂。
**原因**：这些是玩家自己操控/紧盯的 60Hz 状态，插值等于给它们加一帧延迟；激光逐帧改缩放，插值后段间跳变。
**修正（4a）**：
- 玩家结构 `base+0x549ff0`（约 0xB000 字节，含自机/子机/炸弹/自机子弹）内的精灵**不插值**；
- 缩放正在变化的精灵（激光、生成特效）**不插值**；
- 其余（敌机/敌弹/道具）继续插值。

**反馈 2**：录像回放按住 Z 的 8 倍速失效。
**原因**：快进是靠同一帧内连续多次调用 update 实现的，而节流把每帧 update 限成一次。
**修正（4b）**：每帧第一次 update 走节流；同帧内第 2 次及以后一律放行（`updates_this_frame` 在 draw 里清零）。

当前安装：`dxgi.dll` = stage4b（77,100 字节）。

## B8. 可用版本：stage3g（2026-12-13 03:15 验证通过）

**架构**（`dxgi.dll`，76,488 字节，懒加载代理）：
1. `0x26db0`（每帧函数，内含 Present/翻屏）——**必须调用原函数**，否则画面冻结
   （实测：整段替换后两帧差异像素 = 0）；
2. 帧间隔来自全局 **`0x140f78310`**（QPC ticks，默认 166667 = 16.67ms）；
   在调用原函数前后临时改成 69444（6.94ms）→ 144Hz；
3. `0x26730` update 用 1/60s 累加器节流 → 逻辑仍 60Hz；
4. `0x75020` sprite_draw 里做前后帧插值（VM `+0xc8` 位置、`+0xe4` 缩放，
   改字段 → 调原函数 → 恢复）。

**实测**（我自己用 `steam://rungameid/4659620` 启动 + 截图/日志）：
```
frame interval: 166667 -> 69444 ticks
1s: upd=144 runs=60 skips=84 | draw=144 | sprites=10214 blends=10214
```
游戏内右下角显示 **144.00fps**，Stage 1 画面正常（截图 `th06nc_144fps_ingame.png`）。

**尚未验证**：手感/速度是否与原版一致、背景滚动是否变快、光标、菜单、录像回放。

## B6. 突破：帧率解耦已跑通（2026-12-13 03:00）

关键测量（我自己用 `steam://rungameid/4659620` 启动 + 读日志验证，不需要用户操作）：

| 调用 | 实测 |
| --- | --- |
| `0x26730` update | 61µs/次 |
| `0x26900` draw | ~350µs/次 |
| `0x26db0`（draw 之后每帧一次） | **16470µs/次** ← 帧等待本体 |
| `0x26d10`（0x26db0 内部的分片等待） | 每帧约 11 次 × 1.4ms |

**做法**：把 `0x26db0` 整个替换成自研定拍器（截止时间 = 上次 draw + 1/144s），
update 用 1/60s 累加器节流。

**实测结果**：
```
1s: upd calls=139 runs=60 skips=79 | frames=139
```
→ 渲染 139 帧/秒、逻辑 60 次/秒，速度不变。**解耦成立。**

注意：`0x26db0` 里还做一些窗口/光标处理，被一并跳过；如果之后发现光标异常，再改成
“调用原函数 + 缩短等待”。

## B7. 待办

- 插值版（`stage3e`）已装：`sprite_draw(0x75020)` 里做前后帧混合。标题画面不调用该函数
  （`sprites=0`），需要进关卡才能验证。
- 需要用户目视确认：是否顺滑、速度是否正常、背景/特效有没有变快。

| 版本 | 做法 | 文件 |
| --- | --- | --- |
| **2a** | 缩放 `SetWaitableTimerEx` 的相对 due time（IAT `0x340058`）+ update 60Hz 节流 | `dxgi_s2a.dll` |
| **2b** | 2a + 在 `sprite_draw(0x75020)` 里做前后帧插值（VM 位置/缩放，改→调原函数→还原） | `dxgi_s2b.dll` |
| **2c** | 直接替换等待函数 `0x26d10` 为自研 144Hz 定拍器 + update 60Hz 节流（不依赖 due time 缩放是否有效） | `dxgi_s2c.dll` |

等待函数的内部逻辑（`0x26d10`）：
```
test %rcx,%rcx ; jle skip        ; rcx = 本帧剩余等待量（>0 才等）
imul $0x5c28f5c28f5c28f5 ; sub %rcx,%rdx ; sar $0x6,%rdx   ; 换算成 100ns
call SetWaitableTimerEx(&due, period=0)   ; IAT 0x340058
call WaitForSingleObject(handle, -1)      ; IAT 0x340050
```
判定要点：如果游戏每帧把剩余量重新算成 ~16666us，那么缩放 due time 有效（2a 成功）；
如果它维持“上一截止 + 16.67ms”的绝对截止，缩放无效、必须走 2c。

## C. 已构建的诊断工具（都在 `游戏目录\_mods_backup\`，需要时改名成 `dxgi.dll` 使用）

| 文件 | 作用 |
| --- | --- |
| `dxgi.dll.s1b` | 懒加载 dxgi 代理 + 单钩子 `0x75020` + 调用栈回溯，日志 `%TEMP%\th06nc_stage1.log` / `stage1b.txt` |
| `dxgi.dll.stage0b` / `s0b_off` | 早期双钩子版本（会导致游戏起不来，别用） |
| `dxgi.dll.hfr_off` | 官方 HFR v0.13 的代理（对新构建拒绝打补丁，留着等作者更新覆盖） |

关键写法（已验证可安全加载新版游戏）：**DllMain 里什么都不做**，真正的 `LoadLibrary(System32\dxgi.dll)`
与“启动诊断线程”都推迟到游戏第一次调用 `CreateDXGIFactory*` 时；不要在 DllMain 里加载 DLL 或开线程。

## D. 官方适配状态

- 作者仓库 issue #15（2026-12-10）仍 **0 回复**；没有任何 fork 或 PR 在做新版适配。
- 报告文本在 `hfr_newbuild_report.md`，可直接贴到 issue 里。

---

# 以下为 2026-12-05 的“符卡立绘分离”记录（对新版已作废，仅备查）

日期：2026-12-05
目标：**剧情对话**用原立绘，**符卡演出**用自定义立绘，两者互不影响。

## 一、当前游戏文件状态

| 路径 | 内容 |
| --- | --- |
| `data\th06CM.dat` | 357,302,440 字节，SHA1 `36E77D5D6DBA`。HMX 立绘包基础上，在 `face00a/b` 图集 **x=1400 空白区**多烤了一份自定义立绘（对话用的 622 区仍是 HMX 原图） |
| `data\_backup\th06CM.dat.hmx` | HMX 立绘包原版 |
| `data\_backup\th06CM.dat.orig` | 官方原版 |
| `dxgi.dll` | 高刷补丁（Touhou HFR），已恢复启用 |
| `touhou_hfr64.dll` + `touhou_hfr.ini` | 高刷补丁主体 |

视觉现状：对话与符卡演出**都显示 HMX 原图**（自定义图仍躺在图集空白区，等待重定向逻辑）。

## 二、已确认的引擎事实

- 引擎：DxLib 派生，64 位 Direct3D 11，`th06nc.exe` SHA256 `48630a42…`（2026-09-14 构建）。
- 精灵绘制入口（HFR 补丁逆向结果）：
  - `0x6de0` sprite_draw，`0x5440` rotated，`0x3c90` menu
  - 签名 `uintptr_t f(void* manager, void* AnmVm* vm, uintptr_t flags)`
- AnmVm 结构（stride `0x120`）：位置 `+0xc8`(3×float)、旋转 `+0x9c`、缩放 `+0xe4`(2×float)、`+0xf0`/`+0xf8` 脚本指针、`+0x100` 管理器指针、`+0x88` autoRotate。
- 玩家结构：`base+0x549ff0`（静态 .data，非指针槽）
  - `+0x7ac4` BombTimer(int)、`+0x7ac0` BombPrevTimer、`+0x9ec8` BombIsInUse(u8)、`+0x9f20` BombDuration
  - `+0x7ac8` AnmVm[32]（bomb 特效池，**不是**立绘）
  - 实测：bomb 时 `timer 0→300`、`inuse=1`，时间窗可靠
- 立绘图集：`th06CM.dat` 内 `face00a/b/c`、`face01a/b/c`，2048×2048 未压缩 BGRA（4K 版 4096×4096）；
  每个图集两块精灵矩形：`(1,1,620,1024)` 站立/待机、`(622,1,620,1024)` 飞行/演出。
- 关键结论：**剧情对话与符卡演出读的是同一块图集区域**（对话在“说话”帧切到 622 那块），所以纯改贴图无法分离。

## 三、PKGL 归档格式（可解包/回打包）

```
magic "PKGL" + u32 table_len
table = XOR(data[8:8+table_len], keystream(crc32(archive_name)))
keystream(k) = splitmix64(k*0x9E3779B1 + (k<<32) + 1) 两个 64 位输出
entry = <u16 compressed, u32 key, u64 decsize, u64 size, u64 offset, u16 namelen> + name(shift_jis)
payload = XOR(raw, keystream(key)); compressed 则再 zstd 解压
gap = 表后 11 字节 0；文件末尾 1 字节 0
```
- CM/ST/TL 三个归档所有条目的 `key` 都是常量 `0x6f6f70`（引擎按此解密）。
- 工具：`z4ke/vibe-th06nc-toolkit`（python + zstandard）；本机自写打包器 `pack2.py`（保留常量 key，round-trip 校验通过）。

## 四、已尝试且失败的方案

| 方案 | 结果 |
| --- | --- |
| 直接替换图集 622 区 | 演出与对话同时变（确认共用） |
| 启动时扫描内存中矩形 `(622,1,620,1024)` 浮点并改写 x | 只找到 1 条，改写无视觉变化 |
| bomb 开始时重扫全内存（4 种存储格式：像素/UV、宽高/右下角）改写 x | 找到 6 条，改写仍无视觉变化 |

→ 说明绘制时并不读取这些矩形拷贝（可能加载时已转成别的结构，或按 VM 缓存）。

## 五、下一步方案（推荐）：GPU 贴图内容替换

不依赖任何内存结构，成功率最高：

1. 代理从 `dxgi.dll` 改为 **`d3d11.dll`**（游戏按名加载 D3D11），转发 3 个导出：
   `D3D11CreateDevice`、`D3D11CreateDeviceAndSwapChain`（+ 其它按需）。
2. 在 `D3D11CreateDevice*` 里拿到 `ID3D11Device` / `ID3D11DeviceContext`。
3. 挂 `ID3D11Device::CreateTexture2D` 与 `CreateShaderResourceView`，记录尺寸为 2048×2048（4K 模式 4096×4096）的纹理。
4. bomb 窗口打开时（`BombTimer>0 && BombIsInUse`）把**预制的替换图集**整张 `UpdateSubresource` 上去（622 区 = 自定义立绘），bomb 结束时把 HMX 原图集传回去。
   - 预制资源：`face00a_patch.dds` / `face00b_patch.dds`（已可从 `CM_hmx_mod2` 生成），放在游戏目录旁。
   - 需确认纹理格式为未压缩 BGRA/RGBA；若不是则要先 `CopyResource` 到 staging 再处理。
5. 风险点：多张 2048² 纹理中如何定位“当前角色那张”→ 可先只处理 bomb 期间被绑定过的、且尺寸匹配的纹理，并记录日志验证。

预计：1–2 小时编码 + 2–3 轮进游戏验证（每轮约 1 分钟）。

## 六、备选方案（低技术风险）

接受“对话与演出共用一张图”，即直接整张替换图集（HMX 作者的做法）。等于放弃“独立演出图”。

## 七、常用操作

- 回退到 HMX 原版：`copy data\_backup\th06CM.dat.hmx data\th06CM.dat`
- 回退到官方原版：`copy data\_backup\th06CM.dat.orig data\th06CM.dat`
- 关闭高刷：删除 `dxgi.dll`（`touhou_hfr64.dll` + `.ini` 可保留）
- 诊断日志：`%TEMP%\th06nc_diag*.txt`
