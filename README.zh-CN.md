<p align="right"><a href="README.md">English</a> | <b>简体中文</b></p>

# zf-keyboard — 尼康 Zf 按模式切换的 QWERTY 屏幕键盘模块

面向 **尼康 Zf（固件 C 3.01）** 的独立 [Fenestra](https://github.com/WonderLantern/Fenestra) `.wlm` 模块（模块文件 `zf-keyboard.wlm`，模块 ID `zf-keyboard`）。本模块将屏幕键盘的大写和小写字母页面从原厂字母顺序（`ABCD...`）切换为标准 **QWERTY** 布局，并将 `_` 键上移至第 2 行最右侧（`L`/`l` 右边），使底部 7 字母行（`Z X C V B N M`）无需改动任何按键几何尺寸即可自然放入原厂 4×10 网格，同时保持符号页、空格与 `Aa&` 键不变，并自动让受限键盘（文件命名、IPv6 十六进制、IPv4）回退到原厂布局。

| 选项（菜单 **QWERTY Keyboard**） | 完整文本键盘（图像注释、版权信息、优化校准、Wi-Fi/FTP、IPTC）与存储文件夹 | 符号页与 `Aa&` 键 | 受限键盘（文件命名、IPv6、IPv4） |
| :--- | :--- | :--- | :--- |
| `QWERTY` *（默认）* | 大小写均为 **QWERTY**，第 0 行为 `1–9, 0`，`_` 位于第 2 行第 9 列，`ZXCVBNM` 位于第 3 行 | 100% 原厂 | 100% 原厂（按模式自动隔离） |
| `Stock (ABCD)` | 100% 原厂（`0–9 A–Z`）——自动恢复全部 4 条原厂指令 | 100% 原厂 | 100% 原厂 |

```text
第 0 行:  1  2  3  4  5  6  7  8  9  0
第 1 行:  Q  W  E  R  T  Y  U  I  O  P     (q w e r t y u i o p)
第 2 行:  A  S  D  F  G  H  J  K  L  _     (a s d f g h j k l _)
第 3 行:  Z  X  C  V  B  N  M [ ] [Aa&]    (z x c v b n m [ ] [Aa&])
```

> [!WARNING]
> 固件模块在相机固件内以完整权限运行。任何异常都可能导致相机死机或崩溃、损坏存储卡或需要拔电池恢复。
> 使用风险由你自行承担，请先阅读[免责声明](#免责声明)。

## 功能特性

- **零几何改动的大小写 QWERTY 布局：** 将大写与小写字母页从 `A–Z` / `a–z` 转换为 `QWERTY`，将数字 `0` 移至数字行最右侧（`1 2 3 4 5 6 7 8 9 0`，与实体键盘一致），并将 `_` 上移至第 2 行第 9 列（`L`/`l` 右侧），使 `Z X C V B N M` 紧贴空格与 `Aa&` 键，不改动任何按键框坐标、字体或触屏命中区。
- **完整保留符号页与 `Aa&` 键：** 全部符号按键以及 `Aa&` 键的位置、标签、方向键移动、`OK` 切换与触屏交互均为 100% 原厂行为。
- **按输入模式自动隔离，零回归：** 运行时读取 `g_kbd.mode`（`0x0A0350D548`），完整文本键盘（模式 `1`、`3`、`4`）和 5 字符存储文件夹（模式 `2`）启用 QWERTY，而前缀截断的受限键盘——**文件命名**（不含 `_` 的 `0–9 A–Z`，模式 `0`）、**IPv6 十六进制**（`0–9 A–F`，模式 `5`）与 **IPv4**（`0–9`，模式 `6`）——自动回退到原厂字符表。
- **全路径覆盖：** 覆盖键盘字符表（`0x42A2CAC2`）在固件中的全部 4 处引用——按键文字渲染（`0x4061DE70`）、`OK`/输入上屏（`0x4061E740`）以及触屏预览/确认的两条分支（`0x4061F9B0`）。
- **实时切换、干净恢复与模块共存：** 可在相机菜单中无需重启直接切换 `QWERTY` 与 `Stock (ABCD)`，选择保存在 `FENESTRA/zfkb.sel` 中。切回 `Stock (ABCD)` 或停止模块即恢复全部 4 条原厂指令并同步指令缓存。仅占用 DRAM 页 `0x412D4000..0x412D4FFF` 内的 248 字节，可与 [zf-topscreen](https://github.com/QHXWL/zf-topscreen)、[zf-battery](https://github.com/QHXWL/zf-battery)、[zf-burst-precapture](https://github.com/QHXWL/zf-burst-precapture)、[zf-crop](https://github.com/QHXWL/zf-crop)、[zf-overheat](https://github.com/QHXWL/zf-overheat) 及 [zf-lumixVR](https://github.com/QHXWL/zf-lumixVR) 干净共存。

## 使用前提

- 运行 **C 3.01** 固件的尼康 Zf 相机。
- 来自 [WonderLantern/Fenestra](https://github.com/WonderLantern/Fenestra) 的 Fenestra，版本 `v0.1.0-2-g67ca45f`（提交 [`67ca45f`](https://github.com/WonderLantern/Fenestra/commit/67ca45f4a6d49a095ddf7ddb1dccd5954a56c780)），目标 `zf-c301`。
- 已包含 Fenestra `FENESTRA` 目录的 exFAT 存储卡。

在修改任何运行期内存之前，模块会探测 DRAM 洞与全部 4 处挂钩地址的地址转换（`AT S1E1R` / `AT S1E1W`），校验 4 处只读 ASCII 字符表指纹，并逐一验证 4 条原厂指令前像；若任一项不匹配，会显示 `Preflight guard (stock)` 并保持相机原厂状态不变。

## 安装方法

1. 从 [Releases](../../releases) 页面下载 `zf-keyboard.wlm`（或按下方步骤自行编译）。
2. **仅**将 `zf-keyboard.wlm` 复制到存储卡的 `FENESTRA/zf-keyboard.wlm`（不要复制 `module.json`）。
   在 macOS 上请去除扩展属性并清理 AppleDouble 文件——Fenestra 会将 `._zf-keyboard.wlm` 视作模块并拒绝加载：
   ```sh
   COPYFILE_DISABLE=1 cp -X zf-keyboard.wlm "/Volumes/<CARD>/FENESTRA/zf-keyboard.wlm"
   find "/Volumes/<CARD>/FENESTRA" -name '._*' -delete
   ```
3. 在 Fenestra 中启用 `zf-keyboard` 并激活；如在激活后更改了启用状态请重启相机。

如需停用，可在 **WonderLantern → QWERTY Keyboard** 中选择 `Stock (ABCD)`，或在 Fenestra 模块管理器中禁用，也可将文件重命名为 `zf-keyboard.wlm.disabled`。

## 菜单说明

打开 **WonderLantern → QWERTY Keyboard**（相机菜单文字使用英文，仅包含全套相机字库含中日韩字体均支持的 ASCII 字符）：

- **Keyboard layout**：`Stock (ABCD)` / `QWERTY` *（默认 `QWERTY`）*。
- **Status**：显示当前实时挂钩数（`QWERTY (4/4)`、`Stock ABCD (0/4)`、`Sync err (N/4)` 或 `Preflight guard (stock)`）及 `.sel` 保存状态后缀（`(saved)` / `(save err)`）。

布局选择保存在存储卡的 `FENESTRA/zfkb.sel`（格式 `zf-keyboard qw=N`）中，每次切换原地更新。

## 工作原理

尼康 Zf 全部 77 个文本输入界面共用同一套键盘引擎（`0x4061C588..0x406201B4`）与位于 `0x42A2CAC2` 的单个 `char[3][39]` 字符表（大写、小写、符号）。模块启动后，将 248 字节的独立 AArch64 桩代码与 `3×39` QWERTY/符号表上传至 DRAM 洞 `0x412D4000`（零 FP/SIMD/`x18` 指令），执行 D-cache 清理与 I-cache 失效，并在 `0x42A2CAC2` 的全部 4 处读取点安装单指令 `B`/`BL` 挂钩。桩代码仅用 3 条指令检查 `g_kbd.mode`，在模式 `1–4` 返回内嵌 QWERTY 表，在模式 `0`/`5`/`6` 回退到原厂 `0x42A2CAC2`。完整地址表、寄存器契约与恢复流程见 [docs/qwerty-keyboard.zh-CN.md](docs/qwerty-keyboard.zh-CN.md)。

## 构建与主机测试

使用上述版本的 Fenestra 与 AArch64 交叉编译器（`aarch64-linux-gnu-gcc` / binutils）构建：

```sh
# 1. 使用你自行提取的 Zf C 3.01 解密 EG 镜像校验指令前像、指纹与零洞
python3 tools/generate_payload.py --eg /path/to/zf-c301.eg.bin --check

# 2. 在 Fenestra 源码树内构建 zf-keyboard.wlm
mkdir -p /path/to/Fenestra/modules/zf-keyboard
cp src/module.c src/zf_keyboard_payload.h src/zf_sel.h /path/to/Fenestra/modules/zf-keyboard/
python3 /path/to/Fenestra/host/build_sdk_module.py \
    /path/to/Fenestra/modules/zf-keyboard/module.c \
    --id zf-keyboard --target zf-c301 --output-dir /path/to/Fenestra/build/zf-keyboard
```

`--eg` 接收由你自己从固件中提取的解密 Zf C 3.01 EG 载荷；本仓库不包含任何尼康固件。

运行独立主机单元测试（无需相机或模拟器）：

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
    tests/test_keyboard.c -o build/test_keyboard
./build/test_keyboard
```

## 测试状态

| 检查项 | 状态 |
| :--- | :--- |
| 静态 C 3.01 前像（`4/4` 挂钩、`4/4` ASCII 指纹、`2/2` 删档锚点）与零洞（`0x412D4000..0x412D4FFF`）校验（`tools/generate_payload.py --eg …`） | 通过 |
| `zf-c301` `.wlm` 封装校验（`relocations = 0`，`entry_abi = 1`，`simd = false`） | 通过 |
| 独立主机单元测试（`tests/test_keyboard.c`，ASan + UBSan + `-Werror`，CJK 字库安全字符串检查） | 通过 |
| `zf-qemu` 实时模拟（激活、`4/4` 挂钩、WonderLantern 菜单、大小写 QWERTY 渲染、`_` 与 `Aa&` 切换、按键输入、模式 0 原厂回退、实时切回 `Stock (ABCD)` 与 `.sel` 保存） | 通过 |
| 尼康 Zf（固件 C 3.01）真机硬件实测 | **尚未在真机上测试** |

## 免责声明

这是一个非官方的独立项目，**与尼康公司（Nikon Corporation）及 Fenestra / WonderLantern
的作者均无关联，也未获得其授权或认可**。"Nikon" 和 "Zf" 是其各自所有者的商标，此处仅用于说明兼容性。

本仓库不包含尼康固件、解密或修改过的固件镜像，也不包含尼康代码；只包含原创源代码、
校验绑定位置所需的最小指令字和地址，以及文档。相机和固件需由你自行提供。

本软件**按"原样"提供，不附带任何形式的担保**。改变相机固件的行为可能使保修失效、损坏数据
或导致相机故障。任何使用后果由你自行负责。请不要在无法承受故障风险的相机上使用。

## 许可证

采用与 Fenestra 相同的 [CC BY-NC-SA 4.0](LICENSE) 许可证，并附带 Fenestra 同样适用的
[商业摄影附加许可](EXCEPTIONS.md)：你可以使用本模块配合自己的相机从事商业摄影与视频拍摄，
但不得出售本模块或对安装行为收费。详见 [NOTICE.md](NOTICE.md)。
