# Touhou HFR（东方高帧率补帧补丁）

> [English](README.md) | **简体中文**

**[下载最新版本 (Releases)](https://github.com/yanglihnu/touhou_hfr/releases)** · [更新日志 (CHANGELOG)](CHANGELOG.md) · [开发文档索引](docs/README.md) · 基于上游项目 [vittorioromeo/th12_hfr](https://github.com/vittorioromeo/th12_hfr)

**Touhou HFR** 可让东方 Project 正作以显示器原生刷新率（144 / 240 / 360 Hz 等）流畅渲染，并对自机、弹幕、激光、道具与敌机进行高帧率补帧或插值，同时保持 60 Hz 游戏逻辑节奏。

同时内置：可自由缩放窗口、无边框全屏、像素画放大滤镜、后处理锐化、内部分辨率与贴图放大、背景/道具/特效/自机子弹淡化、练习变速（慢放/加速），以及按 **F11** 呼出的**中英双语实时配置菜单**。

> **免绝对路径依赖设计**：`install_cn.ps1` 与 `touhou_hfr_cn.exe` 默认优先使用**相对路径**（自动探测 `.\thcrap`、`..\thcrap`、`..\..\thcrap` 或同盘相对路径），并自动识别游戏目录中的 `.lnk` 快捷方式及 `thcrap\config\` 下任意中文 `.js` 配置文件。整套目录复制到其他盘符或其他电脑后依然可以直接运行。

> **目录**
> - [一、支持游戏与三大汉化场景总览](#一支持游戏与三大汉化场景总览)
> - [二、安装与必备文件（核心前提必读）](#二安装与必备文件核心前提必读)
> - [三、快速配置（推荐：使用汉化配置脚本）](#三快速配置推荐使用汉化配置脚本)
> - [四、三大汉化场景配置详解](#四三大汉化场景配置详解)
> - [五、使用说明：F11 简体中文菜单、快捷键与游戏变速](#五使用说明f11-简体中文菜单快捷键与游戏变速)
> - [六、完整配置项说明](#六完整配置项说明)
> - [七、Mod 兼容总表](#七mod-兼容总表)
> - [八、录像与局限性](#八录像与局限性)
> - [九、各作品特性与注意事项](#九各作品特性与注意事项)
> - [十、启动前自检与常见排错（FAQ）](#十启动前自检与常见排错faq)
> - [十一、开发者文档入口](#十一开发者文档入口)
> - [十二、致谢与开源许可](#十二致谢与开源许可)

---

## 一、支持游戏与三大汉化场景总览

Touhou HFR 完整适配国内玩家常见的**三类中文环境**：

1. **场景 1：`thcrap` 汉化用户**（支持任意目录布局与任意中文配置名 `.js`，涵盖 TH07–TH18）。
2. **场景 2：独立汉化用户**（涵盖 `th15c`/`th16c`/`th18c.exe` 独立汉化内核、社区自定义汉化启动器/外壳 EXE、仅替换 `.dat` 或代码签名与原版一致的静态汉化版，以及 Steam TH20 独立汉化 ZIP）。
3. **场景 3：官方汉化 / 官方多语言版用户**（涵盖 TH06 New Classic x64 官方内置中文、Steam 官方加密版，以及非加密直启版）。

| 作品 | 支持版本 | 原版主程序 | 常见汉化场景 | 推荐中文启动入口 | 作品说明 |
| --- | --- | --- | --- | --- | --- |
| 东方妖妖梦（TH07） | v1.00b | `th07.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) | `touhou_hfr_cn.exe` | [详情](#东方妖妖梦th07) |
| 东方永夜抄（TH08） | v1.00d | `th08.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) | `touhou_hfr_cn.exe` | [详情](#东方永夜抄th08) |
| 东方风神录（TH10） | v1.00a | `th10.exe` / `th10e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 版从 Steam 启动） | — |
| 东方地灵殿（TH11） | v1.00a | `th11.exe` / `th11e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 版从 Steam 启动） | — |
| 东方星莲船（TH12） | v1.00b | `th12.exe` / `th12e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 版从 Steam 启动） | — |
| 东方神灵庙（TH13） | v1.00c | `th13.exe` / `th13e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 版从 Steam 启动） | — |
| 东方辉针城（TH14） | v1.00b | `th14.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) | `touhou_hfr_cn.exe` | [详情](#东方辉针城与东方绀珠传th14--th15) |
| 东方绀珠传（TH15） | v1.00b | `th15.exe` | [场景 2：独立汉化 `th15c.exe`](#场景-2独立汉化用户) / [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) | `touhou_hfr_cn.exe` | [详情](#东方辉针城与东方绀珠传th14--th15) |
| 东方天空璋（TH16） | v1.00a | `th16.exe` | [场景 2：独立汉化 `th16c.exe`](#场景-2独立汉化用户) / [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) | `touhou_hfr_cn.exe` | [详情](#东方天空璋th16) |
| 东方虹龙洞（TH18） | v1.00a | `th18.exe` | [场景 2：独立汉化 `th18c.exe`](#场景-2独立汉化用户) / [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) | `touhou_hfr_cn.exe` | [详情](#东方虹龙洞th18) |
| 东方锦上京（TH20） | v1.00c（Steam `19424574`） | `th20.exe` | [场景 2：TH20 独立简体中文 ZIP](#4-steam-th20东方锦上京独立简体中文-zip) | `touhou_hfr_cn.exe` | [详情](#东方锦上京th20) |
| 东方红魔乡 New Classic | 发售版 / 0914 / Steam `27438036`（[记录](docs/games/TH06NC_DEVNOTES.md#25-steam-build-27438036)） | `th06nc.exe` | [场景 3：x64 官方内置中文](#场景-3官方汉化--官方多语言版用户) | Steam 启动 或 `touhou_hfr_cn.exe` | [详情](#东方红魔乡-new-classic) |

- 需要 **Windows** 系统以及刷新率高于 **60 Hz** 的显示器（60 Hz 显示器下补丁不会启用补帧）。
- Steam 版 TH10–TH13 的主程序在启动前处于加密状态，无法由外部启动器直接校验启动；放入 HFR 文件后**直接从 Steam 启动**即可通过 `dinput8.dll` 自动挂载补帧。
- 支持与 THRotator、thprac、thcrap 共存，详见[Mod 兼容总表](#七mod-兼容总表)。

---

## 二、安装与必备文件（核心前提必读）

### 1. 必须保留未修改的原版代码签名

Touhou HFR 不会修改任何游戏本体文件，所有补帧补丁都在游戏启动后**动态写入内存**。为防止版本不匹配导致崩溃，补丁会对目标 EXE 的大量代码位置执行**冻结字节签名校验**：

- 代码段已被静态改写覆盖的旧式魔改/硬汉化 EXE（以及非上述支持版本号的 EXE、旧式英文覆盖版或 `th06c.exe`）会被直接拒绝安装。
- 仅替换资源 `.dat`（不改 EXE 代码段）或通过运行时注入的汉化方案（`thcrap`、`th15c`/`th16c`/`th18c.exe` 独立汉化内核、社区外壳启动器、TH20 独立补丁栈）均可与 HFR 正常共存。

### 2. 必备文件与代理 DLL 加载原理

二进制发布压缩包**仅包含需要直接部署到游戏目录的文件**（无外层套娃目录、无源码/文档/安装脚本，下载后直接解压至游戏目录即可）：

- **32 位正作（TH07 / TH08 / TH10–TH16 / TH18 / TH20）**：关闭游戏后，下载 **`touhou_hfr_v*.zip`** 并直接解压到原版 `thXX.exe` 同级目录，包含：
  ```text
  dinput8.dll
  touhou_hfr.dll
  touhou_hfr.exe
  touhou_hfr_cn.exe
  touhou_hfr.ini
  touhou_hfr_cn.ini
  D3D8TO9_LICENSE.md
  shaders/
  ```
  - `touhou_hfr_cn.exe`（简体中文启动器）会自动设置环境变量 `TOUHOU_HFR_LANG=zh-CN`，拉起对应的中文启动链路；当游戏进程启动时，同目录的 **`dinput8.dll` 代理**会自动加载 `touhou_hfr.dll` 并默认以简体中文显示 F11 菜单。
  - `touhou_hfr.exe`（原版启动器）会设置 `TOUHOU_HFR_LANG=en`，用于启动原版日/英主程序。
  - `touhou_hfr_cn.ini` 为中文注释版配置模板（如需替换默认配置，可覆盖或重命名为 `touhou_hfr.ini`）。
  - `shaders/` 文件夹为可选项：所有内置滤镜均已编译进 DLL，仅在你想额外添加自定义 `.hlsl` 着色器时才需要该文件夹。
- **64 位作品（TH06 New Classic）**：下载专用 64 位压缩包 **`touhou_hfr64_th06nc_v*.zip`** 并直接解压到 `th06nc.exe` 所在目录，然后从 Steam（或 `touhou_hfr_cn.exe` / `touhou_hfr64.exe`）启动，仅包含：
  ```text
  dxgi.dll
  touhou_hfr64.dll
  touhou_hfr64.exe
  touhou_hfr_cn.exe
  touhou_hfr.ini
  touhou_hfr_cn.ini
  ```
  - **切勿**在 TH06 New Classic 目录中放入 32 位的 `dinput8.dll` 或 `touhou_hfr.dll`。
  - 注意：ReShade 同样使用 `dxgi.dll`，二者不能同时存在。
- **卸载方式**：删除放入游戏目录的上述文件即可，不留残留。从旧版 `th11_hfr` / `th12_hfr` 升级请参阅 [docs/UPGRADING.md](docs/UPGRADING.md)。

---

## 三、快速配置（推荐：使用汉化配置脚本）

二进制发布压缩包仅含需直接解压到游戏目录的运行时与 `touhou_hfr_cn.ini`；如需**批量扫描或引导式自动配置**，可从代码仓库或 GitHub Release 页面附带的 `Source code (zip)` 获取根目录的 `setup_cn.bat`、`install_cn.ps1`、`install.ps1` 及 `tools/prepare_th20_zh_hans.py`。脚本不依赖任何固定盘符或个人路径，会自动识别当前目录结构、同盘自动写入**相对路径**、自动解析 `.lnk` 快捷方式和任意中文 `thcrap` 配置，并在完成后运行 `touhou_hfr_cn.exe --resolve` 校验最终启动链路。

### 方式 1：双击或拖拽 `setup_cn.bat`（无需记命令）

1. **直接拖拽（最快捷）**：将**单个游戏文件夹**（如 `C:\Games\Touhou\[th12] 东方星莲船`）或**整个东方游戏合集根目录**（如 `C:\Games\Touhou`）拖到 `setup_cn.bat` 图标上，脚本会自动识别单作/合集并完成安装与配置。
2. **直接双击运行**：打开简体中文交互菜单：
   - `[1] 配置单个游戏目录`
   - `[2] 批量配置整个东方游戏合集目录`
   - `[3] 仅检测预览 (DryRun)`（只扫描与诊断，不写入任何文件）
   - `[4] 退出`
   - 若目录内未自动检测到 `thcrap` 或 `thXXc.exe`，交互模式会提供 `thcrap` / 独立汉化 / 官方汉化选择，不会卡死。

### 方式 2：PowerShell 命令行使用 `install_cn.ps1`

在代码仓库或 `Source code (zip)` 解压根目录打开 PowerShell，将示例路径替换为你自己的游戏目录：

```powershell
# 1. 先仅检测预览整个合集目录（不写入任何文件，查看每作匹配到的汉化模式）
.\install_cn.ps1 -RootDirectory "C:\Games\Touhou" -DryRun

# 2. 批量自动配置整个东方游戏合集目录（同盘 thcrap 自动写相对路径）
.\install_cn.ps1 -RootDirectory "C:\Games\Touhou"

# 3. 仅配置单个游戏目录（原生支持含方括号 [thXX] 与中文的目录名）
.\install_cn.ps1 -GameDirectory "C:\Games\Touhou\[th12] 东方星莲船"

# 4. 场景 1（thcrap）：手动指定 thcrap 目录与自定义中文配置名
.\install_cn.ps1 -RootDirectory "C:\Games\Touhou" `
  -LaunchMode thcrap `
  -ThcrapDirectory "C:\Games\thcrap" `
  -ThcrapProfile "zh-hans"

# 5. 场景 2（独立汉化）：指定社区独立汉化启动器或自定义汉化 EXE（如 th12_chs.exe）
.\install_cn.ps1 -GameDirectory "C:\Games\Touhou\[th12] 东方星莲船" `
  -LaunchMode standalone `
  -ChineseExe "th12_chs.exe"

# 6. 场景 2（Steam TH20）：一键解包 2025-09-06 独立简体中文 ZIP 并配置 HFR
.\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\th20" `
  -Th20Archive "C:\Downloads\th20_zh-hans_2025-09-06.zip"

# 7. 场景 3（官方汉化 / 官方多语言）：配置 TH06 New Classic 或 Steam / 直启官方中文版
.\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\th06nc" `
  -LaunchMode official
```

`install_cn.ps1` 核心参数一览：

| 参数 | 说明 |
| --- | --- |
| `-GameDirectory` | 配置单个游戏目录 |
| `-RootDirectory` | 批量扫描并配置根目录下的全部受支持游戏目录 |
| `-LaunchMode` | 指定本地化启动模式：`auto`（默认自动检测）、`thcrap`、`standalone`（独立汉化）、`official`（官方汉化/官方多语言） |
| `-ChineseExe` | 可选，指定独立汉化 EXE 或社区汉化启动器文件名（如 `th15c.exe`、`th12_chs.exe`） |
| `-ThcrapDirectory` | 指定 `thcrap` 目录（支持根目录或 `bin\` 目录；不填时自动按 INI → `.lnk` 快捷方式 → `.\thcrap` / `..\thcrap` / `..\..\thcrap` → `%APPDATA%\thcrap` 顺序发现，同盘自动保存为相对路径） |
| `-ThcrapProfile` | 指定 `thcrap\config\` 下任意中文配置名（可带或不带 `.js`；不填时自动扫描目录快捷方式与全部 `.js` 中文配置） |
| `-Th20Archive` | 指定 TH20 2025-09-06 独立简体中文 ZIP 路径，自动查找 `PATH` 中的 Python 调用 `tools/prepare_th20_zh_hans.py` |
| `-Language` | 写入 `[video] language` 的菜单语言：`zh-cn`（脚本默认）、`auto`、`en` |
| `-OverwriteIni` | 默认保留已有 `touhou_hfr.ini` 的全部用户设置，仅更新 `[launcher]` 与 `[video] language`；加上 `-OverwriteIni` 则重置为带中文注释的 `touhou_hfr_cn.ini` |
| `-DryRun` | 仅预览计划操作与路由诊断，不修改任何文件 |
| `-SkipVerify` | 跳过末尾的 `touhou_hfr_cn.exe --resolve` 校验 |

> **安全保护**：写入前自动检测游戏是否正在运行，并将原有文件原子备份到游戏目录的 `hfr-backups\<时间戳>-cn\manifest.json`，任何步骤失败自动回滚；文件写入后自动执行 SHA-256 校验。

---

## 四、三大汉化场景配置详解

无论你在任何电脑、任意目录布局下使用哪类中文版本，都可以按以下三大场景配置（脚本与手动方式均支持）。

### 场景 1：`thcrap` 汉化用户（TH07–TH18）

适用于通过 `thcrap` 加载简体中文（或繁体中文）补丁的玩家，**不限定 `thcrap` 安装位置、目录结构或配置文件名**。

- **便携与自动发现能力**：
  - 同时兼容 `<thcrap目录>\bin\thcrap_loader.exe` 与根目录 `<thcrap目录>\thcrap_loader.exe`（即便 `thcrap_dir` 指向 `...\thcrap\bin` 也会自动识别上级的 `config\`）。
  - `[launcher] thcrap_dir` 留空时，`touhou_hfr_cn.exe` 按相对路径顺序自动探测 `.\thcrap` → `..\thcrap` → `..\..\thcrap`；使用 `install_cn.ps1` 时还会自动读取游戏目录内的 `.lnk` 快捷方式（直接提取其中的 `thcrap` 路径和配置名），并优先写入**同盘相对路径**（仅跨盘符时才写绝对路径）。
  - `[launcher] thcrap_profile` 留空时，依次匹配：① 游戏目录内任意 `thXX (<配置名>).exe` 快捷方式标记；② 常见中文配置名（`lang_zh-hans-base_tasofro-base_tsa-taso-tsa.js`、`lang_zh-hans.js`、`zh-hans.js`、`zh-hant.js`、`lang_zh-hant.js`）；③ 自动扫描 `config\*.js` 中文件名或内容包含 `zh-hans` / `zh-hant` / `lang_zh` 的任意自定义中文配置。

- **手动配置步骤**：
  1. 确认游戏目录有未修改的原版 `thXX.exe`（可用 `.\touhou_hfr.exe --check ".\th12.exe"` 确认退出码为 `0`）。
  2. 在 `thcrap_configure.exe` 中配置中文补丁栈，扫描游戏时**务必拒绝安装 vpatch**（若之前装过，见 [FAQ 与 Mod 共存](#2-常见报错与解决办法)）。
  3. 将 `dinput8.dll`、`touhou_hfr.dll`、`touhou_hfr.exe`、`touhou_hfr_cn.exe` 和 `touhou_hfr.ini`（可由 `touhou_hfr_cn.ini` 重命名而来）放入游戏目录。
  4. 按需编辑 `touhou_hfr.ini`：
     ```ini
     [launcher]
     cn_exe=
     ; 推荐写相对路径（如 ..\thcrap 或 .\thcrap）；留空自动探测 .\thcrap / ..\thcrap / ..\..\thcrap
     thcrap_dir=..\thcrap
     ; 可选：thcrap\config\ 下的配置名（可省略 .js）；留空自动扫描任意中文 .js 配置
     thcrap_profile=

     [video]
     language=auto
     ```
  5. 运行 `.\touhou_hfr_cn.exe --resolve` 确认输出 `thcrap-zh-hans`，随后双击 `touhou_hfr_cn.exe` 启动游戏。
     - **说明**：`touhou_hfr_cn.exe` 会将同目录已通过校验的原版 `thXX.exe` 直接传给 `thcrap_loader.exe`，不受 `thcrap\config\games.js` 中旧路径影响。
     - 如果习惯直接双击自己创建的 `thcrap` 中文快捷方式（不经过 `touhou_hfr_cn.exe`），只要目录放有 `dinput8.dll` + `touhou_hfr.dll` + `touhou_hfr.ini`，HFR 同样生效，且 `language=auto` 下检测到中文参数会自动开启简体中文 F11 菜单（若自定义参数不含 `zh`/`cn`/`chs`/`cht`，将 `[video] language=zh-cn` 即可）。

---

### 场景 2：独立汉化用户

完整覆盖国内常见的 **4 种独立汉化形态**：

#### 1. 独立汉化内核（TH15 `th15c.exe` / TH16 `th16c.exe` / TH18 `th18c.exe`）

- 确认目录中**同时保留**未修改的原版 `thXX.exe` 与汉化内核 `thXXc.exe`（文件属性 `InternalName` 为 `Touhou localization kernel`）。
- 复制 `dinput8.dll`、`touhou_hfr.dll`、`touhou_hfr.exe`、`touhou_hfr_cn.exe`、`touhou_hfr.ini` 到游戏目录（或运行 `.\install_cn.ps1 -GameDirectory "<你的游戏目录>"`）。
- `[launcher] cn_exe=` 留空即可自动识别（多作混放时填 `cn_exe=th15c.exe` 等），运行 `.\touhou_hfr_cn.exe --resolve` 应输出 `chinese-launcher`，双击 `touhou_hfr_cn.exe` 启动即可。

#### 2. 社区自定义独立汉化启动器 / 外壳 EXE

- 适用于附带第三方独立中文启动器或外壳注入程序（例如 `<自定义启动器>.exe`）且同目录有原版（或 Steam 加密版）`thXX.exe` 的独立汉化包。
- 使用脚本配置：
  ```powershell
  .\install_cn.ps1 -GameDirectory "<你的游戏目录>" -LaunchMode standalone -ChineseExe "<自定义启动器>.exe"
  ```
- 或手动在 `touhou_hfr.ini` 中显式指定：
  ```ini
  [launcher]
  cn_exe=<自定义启动器>.exe

  [video]
  language=zh-cn
  ```
- `touhou_hfr_cn.exe --resolve` 会输出 `standalone-chinese-launcher`，启动时设置 `TOUHOU_HFR_LANG=zh-CN` 并通过目录里的 `dinput8.dll` 挂载 HFR。

#### 3. 仅替换 `.dat` 或代码签名与原版一致的静态独立汉化版

- 如果你的独立汉化版只替换了数据 `.dat` 文件，或提供了代码段与原版签名完全一致的汉化 EXE（如 `thXX.exe`、`thXX_chs.exe`、`thXX_cn.exe`、`thXXcn.exe`、`thXXchs.exe`、`thXX_zh.exe`）：
  - 文件名为 `thXXc.exe` / `thXX_chs.exe` / `thXX_cn.exe` / `thXXcn.exe` / `thXXchs.exe` / `thXX_zh.exe` 等常见中文命名且通过签名校验时，`touhou_hfr_cn.exe` 可直接自动识别并注入启动（`native-x86`）。
  - 若直接是替换 `.dat` 的原名 `thXX.exe`，使用 `.\install_cn.ps1 -GameDirectory "<你的游戏目录>" -LaunchMode standalone`（或手动设置 `cn_exe=thXX.exe` 与 `language=zh-cn`），即可由 `touhou_hfr_cn.exe` 直接启动并进入简体中文 F11 菜单。

#### 4. Steam TH20（东方锦上京）独立简体中文 ZIP

适用于 Steam build `19424574`（v1.00c 原版 `th20.exe`），需要 **Python 3.11+** 以及 **2025-09-06 独立简体中文汉化包 ZIP**：

- **一键配置（推荐）**：
  ```powershell
  .\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\th20" `
    -Th20Archive "<汉化包路径>\th20_zh-hans_2025-09-06.zip"
  ```
- **手动分两步**：
  ```powershell
  .\install.ps1 -GameDirectory "<Steam库目录>\steamapps\common\th20"
  python .\tools\prepare_th20_zh_hans.py "<汉化包路径>\th20_zh-hans_2025-09-06.zip" "<Steam库目录>\steamapps\common\th20"
  ```
  （`install.ps1`、`install_cn.ps1`、`setup_cn.bat` 与 `tools\prepare_th20_zh_hans.py` 位于代码仓库 / GitHub Release 页面附带的 `Source code (zip)` 中；二进制发布压缩包仅包含直接解压进游戏目录的文件。）
- 确认生成了 `th20_hfr_zh-hans\config\zh-hans.js` 与 `th20_hfr_zh-hans\bin\thcrap.dll`，运行 `.\touhou_hfr_cn.exe --resolve` 应输出 `steam-zh-hans`，双击 `touhou_hfr_cn.exe` 即可通过 Steam 携带 `--hfr-zh-hans` 启动简体中文高刷版（直接从 Steam 点“开始”则以原版语言启动 HFR）。

---

### 场景 3：官方汉化 / 官方多语言版用户

适用于自带官方中文界面或无需外挂汉化补丁的官方正版（Steam / 实体 / 数字直启）：

1. **TH06 New Classic（x64 / Steam 官方内置中文）**：
   - 运行 `.\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\th06nc" -LaunchMode official`（或手动放入 `dxgi.dll` + `touhou_hfr64.dll` + `touhou_hfr.ini` 并设 `[video] language=zh-cn`，**切勿放入 32 位 `dinput8.dll`**）。
   - 直接从 **Steam** 启动即可；若同时放入了 `touhou_hfr_cn.exe` 与 `touhou_hfr64.exe`，也可通过 `touhou_hfr_cn.exe` 启动（`--resolve` 输出 `native-x64`）。
2. **Steam 官方加密版 / 内置多语言版（例如 Steam TH10–TH13）**：
   - Steam 加密主程序无法由外部启动器直接解密启动，运行 `.\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\<游戏目录>" -LaunchMode official`（或手动放入 `dinput8.dll`、`touhou_hfr.dll`、`touhou_hfr.ini` 并设 `language=zh-cn`），然后**直接从 Steam 启动**即可自动挂载 HFR 并启用简体中文 F11 菜单。
3. **非加密官方多语言直启版**：
   - 运行 `.\install_cn.ps1 -GameDirectory "<你的游戏目录>" -LaunchMode official`（或手动设 `[launcher] cn_exe=thXX.exe` 与 `[video] language=zh-cn`），双击 `touhou_hfr_cn.exe` 启动即可。

---

## 五、使用说明：F11 简体中文菜单、快捷键与游戏变速

### 1. 默认快捷键一览

| 快捷键 | 功能说明 |
| --- | --- |
| **F11** | 打开 / 关闭 HFR 实时配置菜单。修改立即生效；点击 **保存设置** 写入 `touhou_hfr.ini`。当前环境下无法使用的选项会自动置灰并标明原因 |
| **F10** | 循环切换窗口尺寸：640×480 → 960×720 → 1280×960 → 无边框全屏 |
| **Page Down / Page Up / End** | 游戏变速：慢放、加速、恢复 100% 正常速度（见下方[游戏变速](#3-游戏变速慢放--加速)） |

上述快捷键均可在 `touhou_hfr.ini` 中重新绑定或设为 `0` 禁用。

### 2. F11 简体中文菜单自动切换与字体

在 `[video] language=auto`（默认值）下，HFR 按以下优先级自动决定 F11 菜单语言：

1. **启动器环境变量 `TOUHOU_HFR_LANG`**（最高优先级）：`touhou_hfr_cn.exe` 设置 `zh-CN`（简体中文），`touhou_hfr.exe` 设置 `en`（英文）。
2. **直接启动时的自动识别回退**（未经过 `touhou_hfr*.exe` 时）：检测命令行中的 `--hfr-zh-hans`、`zh-hans`、`zh_hans`、`zh-cn`、`zh-hant`、`zh_hant`、`zh-tw`、`lang_zh`；或检测已加载 `thcrap.dll` 且参数含 `zh`/`cn`/`chs`/`cht`；或检测独立中文文件名（`thXXc.exe`、`thXXcn.exe`、`thXX_cn.exe`、`thXXchs.exe`、`thXX_chs.exe`、`thXXcht.exe`、`thXX_cht.exe`、`thXX_zh.exe` 及含 `_chs`/`_cn`/`-cn`/`zh-hans`/`zh-hant`/`中文`/`汉化` 的文件名，绝不误触发于原版 `thXX.exe`、`thXXe.exe`、`th06nc.exe`）。
3. **手动指定与游戏内热切换**：可在 `touhou_hfr.ini` 中设 `language=zh-cn` / `en` / `auto`，也可随时在 **F11 → 画面 → 界面语言（Language）** 下拉框中**实时切换**并保存。
4. **中文字体自动加载**：启用中文界面时自动加载 Windows 系统字体（优先 `微软雅黑 msyh.ttc / msyh.ttf`，回退至 `黑体 simhei.ttf`、`宋体 simsun.ttc`），仅打包界面所需字符集，加载快且无 `????` 方框乱码。

### 3. 游戏变速（慢放 / 加速）

所有受支持作品均内置慢放与快进功能，适合分段练习或快进观看录像：

- 打开 **F11 → 时序与补帧**，拖动 **游戏速度** 滑块（范围 **10%–1600%**）；**Ctrl+点击** 或 **双击** 滑块可直接输入精确百分比，按回车或点击空白处确认。
- 滑块下方提供一键预设：**25%、50%、75%、100%、150%、200%、300%、400%、800%**，快捷键 `Page Down` / `Page Up` 也按此档位步进，`End` 立即恢复 100%。
- 当前速度不是 100% 时，画面角落会显示小幅速度提示。**速度不会保存到 INI**，每次重启游戏都会恢复 100% 正常速度。
- 部分键盘上翻页键紧邻方向键，容易误触：取消勾选滑块下方的 **变速快捷键**（`speed_keys=0`）即可一键关闭全部三个变速热键并保存。在菜单中输入数值时，键盘输入不会穿透到游戏中（按回车确认不会误触游戏菜单）。
- 变速**仅改变每秒运行的游戏帧数**，每一帧的模拟逻辑与 100% 原速完全一致：
  - 录像在任意变速下都保持同步，回放时可随时慢放或快进；
  - 变速练习时录制的录像可正常以原速回放，补丁会在录像扩展数据与日志中注明该录像使用过变速。
- 背景音乐保持原速。快进最高速度取决于硬件性能（TH06 New Classic 上限为呈现帧率除以 60）。慢放时，原版录像或 `substep=0` 按游戏时间每秒更新 60 次（例如 50% 时每秒画面动 30 次），开启高刷子步进后在慢放状态下依然丝滑流畅。
- **验证补丁生效**：打开 **F11 → 时序与补帧**，确认呈递帧率等于你的显示器刷新率（或 `fps` 设定值），逻辑模拟帧率为 60；游戏自带的 FPS 计数也会显示当前呈递帧率。游戏目录生成的 `touhou_hfr.log` 会记录完整的识别、补丁与测速信息，反馈问题时请一并附上。

---

## 六、完整配置项说明

编辑游戏旁的 `touhou_hfr.ini` 后重启生效（中文注释模板见 `touhou_hfr_cn.ini`）。标注 **仅限 INI** 的选项不在 F11 菜单中；标注 **需重启** 的选项在下次启动游戏时生效。

### `[launcher]` — 启动器

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `exe` | 空 | `touhou_hfr.exe` 启动的目标 EXE。留空时优先选择受支持的原版日文 EXE，其次回退到受支持的英文版 EXE |
| `cn_exe` | 空 | `touhou_hfr_cn.exe` 启动的汉化/官方 EXE、独立汉化启动器或快捷方式。留空时自动检测 `thXXc.exe` / 已校验中文 EXE、TH06 New Classic x64、Steam TH20 或本地 `thcrap` |
| `thcrap_dir` | 空（自动） | thcrap 根目录（或 `bin\` 目录）。推荐使用相对路径（如 `..\thcrap`）以保持便携；留空时依次探测 `.\thcrap`、`..\thcrap`、`..\..\thcrap` |
| `thcrap_profile` | 空 | 可选，`<thcrap_dir>\config\` 下的配置名（可带或不带 `.js`，如 `zh-hans`）。留空时自动识别同目录 `thXX (*).exe` 快捷方式、默认中文栈或 `config\` 下任意中文 `.js` 配置 |

### `[hfr]` — 时序与补帧

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `fps` | `0` | 自动跟随显示器刷新率；也可手动指定 `60`–`1000` 之间的逻辑帧率 |
| `vsync` | `1` | 垂直同步步调；`0` 使用软件呈递限帧器 |
| `substep` | `1` | 开启高刷子步进（平滑移动）；`0` 保持原版 60 Hz 逻辑，仅以高刷新率呈现 |
| `subtick_input` | `1` | 子帧输入：在 60 Hz 逻辑帧之间按显示刷新率采样移动与低速键 |
| `enemy_interp` | `1` | 在 60 Hz 位置之间对敌机与子机精灵进行平滑插值 |
| `d3d9ex` | `1` | 可用时启用 Direct3D 9Ex |
| `max_frame_latency` | `1` | D3D9Ex 最大排队帧数，用于降低显示延迟；`0` 遵循显卡驱动默认 |
| `fullscreen_refresh` | `0` | 独占全屏刷新率；`0` 跟随自动或手动 `fps`。**仅限 INI** |
| `flipex` | `0` | 实验性窗口化 Flip 呈递模式。**仅限 INI，需重启** |
| `log` | `1` | 在游戏目录写入 `touhou_hfr.log`。**仅限 INI**；TH06 New Classic 始终写日志 |
| `debug` | `0` | 定期输出诊断信息；`2` 和 `3` 输出更详细的绘制统计表 |

### `[video]` — 画面、窗口、语言与视认性

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `scaling` | `1` | `0` 拉伸铺满，`1` 保持 4:3 等比黑边，`2` 仅整数倍像素完美缩放 |
| `language` | `auto` | F11 菜单界面语言：`auto` 跟随启动器/汉化环境，`en` 英文，`zh-cn` 简体中文。支持菜单内实时切换 |
| `filter` | `sharp-bilinear` | 画面放大滤镜：`nearest`、`bilinear`、`sharp-bilinear`、`mmpx`、`xbr-lv2`、`super-xbr`、`scalefx`，或 `shaders/` 中任意 `.hlsl` 文件 |
| `sharpen` | `none` | 成图后处理锐化：`none`、`cas`、`unsharp-mask` |
| `sharpen_strength` | `50` | 锐化强度，`0`–`100` |
| `resizable` | `1` | 允许自由拖拽调整窗口大小 |
| `window_scale` | `0` | 启动窗口大小，按 640×480 的百分比计算（`200` = 1280×960）；`-1` = 屏幕可容纳的最大整数倍；`0` = 遵循游戏默认 |
| `snap_aspect` | `0` | 拖拽窗口边框时强制锁定 4:3 比例 |
| `fullscreen_mode` | `1` | `1` 将游戏全屏转为覆盖整个显示器的无边框窗口全屏；`0` 保持游戏原有全屏方式 |
| `cursor` | `2` | 无边框全屏下的鼠标指针：`0` 始终隐藏，`1` 始终显示，`2` 移动时显示（菜单打开时始终显示） |
| `menu_key` | `122` | F11 配置菜单虚拟键码；`0` 禁用菜单。**仅限 INI** |
| `size_cycle_key` | `121` | F10 窗口尺寸循环虚拟键码；`0` 禁用。**仅限 INI** |
| `speed_keys` | `1` | 是否响应变速快捷键；`0` 一键关闭全部三个变速键 |
| `speed_slower_key` / `speed_faster_key` / `speed_reset_key` | `34` / `33` / `35` | 慢放 / 加速 / 恢复原速虚拟键码（默认 Page Down / Page Up / End）；`0` 单独禁用。**仅限 INI** |
| `warn_wrapper` | `1` | 检测到第三方 d3d9 包装器接管呈递时在启动时提示。**仅限 INI** |
| `external_renderer` | `-1` | 将画面交由 THRotator 等旋转包装器处理：`-1` 自动识别，`1` 始终交出，`0` 始终由本补丁呈递。**仅限 INI** |
| `own_present` | `-1` | 使用哪条交换链呈递到屏幕；`-1` 自动决策 |
| `internal_scale` | `1` | 以 `N × 640×480` 内部分辨率渲染（`1`–`4`）：实现亚像素级精灵位移与更清晰的 3D 背景。**仅限 INI，需重启** |
| `texture_scale` | `0` | 贴图加载时预放大倍率（`2`–`4`；`0`/`1` 为关闭），建议搭配 `internal_scale` 使用。**仅限 INI，需重启** |
| `texture_filter` | `xbr-lv2` | 贴图预放大滤镜：`xbr-lv2`、`mmpx`、`super-xbr`、`scalefx`，或 `shaders/` 中的 `.hlsl`。**仅限 INI，需重启** |
| `dim_background` | `0` | 关卡背景向纯黑淡化的百分比（`0`–`100`） |
| `dim_items` | `0` | P 点、得点等掉落道具淡化百分比 |
| `dim_effects` | `0` | 爆炸、击中火花、消弹粒子与特效淡化百分比 |
| `dim_special` | `0` | 作品专属物件淡化（TH13 神灵、TH16 季节道具；TH10–TH12、TH14–TH15、TH18、TH20、TH06NC 无此项） |
| `dim_player_shots` | `0` | 自机子弹与子机淡化百分比 |

淡化功能**绝不会**淡化敌机、敌弹、激光、自机本体或 UI 界面。

### `[game]` — 单作专属选项

仅在对应作品的 F11 菜单淡化滑块下方显示：

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `th15_graze_bullets` | `1` | TH15：擦弹时子弹染色与抖动效果；设为 `0` 后子弹保持原色静止绘制（判定框完全不变） |
| `th15_graze_glow` | `1` | TH15：子弹进入擦弹范围时自机周围的大型光环开关 |
| `th20_graze_bullets` | `1` | TH20：靠近自机的子弹染色与抖动效果；设为 `0` 后保持原色静止绘制（判定框完全不变） |

上述开关纯属视觉表现，不影响擦弹计数、分数、道具减速或录像同步。

### `[fixed60]` — 妖妖梦（TH07）、永夜抄（TH08）与 New Classic

适用于基于 60 Hz 模拟引擎的作品。`[hfr] fps` 与 `vsync` 仍控制呈递帧率。TH08 使用 `[hfr] substep` 和 `subtick_input` 控制子步进（不读取下方 `subtick`/`substep`）；TH07 与 TH08 均忽略 `[hfr] enemy_interp`。

| 选项 | 默认值 | 说明 |
| --- | --- | --- |
| `interpolate` | `1` | 在 60 Hz 帧之间平滑插值精灵位置、旋转与缩放 |
| `predict` | `1` | 仅 TH07 与 TH08。沿上一帧速度外推场景并结合实时按键绘制自机，避免最多一帧的插值延迟（[原理说明](#东方永夜抄th08)）。不改变游戏状态 |
| `subtick` | `0` | 仅 New Classic。自机子帧移动。**不兼容录像** |
| `substep` | `0` | 仅 New Classic。敌弹与激光子步进。实验性功能，**不兼容录像** |
| `d3d9ex` | `0` | 仅 TH07 与 TH08。通过 D3D8 桥接启用 Direct3D 9Ex。**仅限 INI，需重启** |
| `vsync` | `0` | 仅 New Classic。D3D11 垂直同步 |
| `diag_seconds` | `0` | 仅 New Classic。诊断开关：记录 N 秒绘制/更新链表后退出 |

`[systems]` 段提供按子系统排查的子步进开关（可用于关闭某个子系统的子步进，但不会强行开启被作品配置限定在 60 Hz 的子系统）。

---

## 七、Mod 兼容总表

| Mod / 工具 | 是否兼容 | 使用注意事项 |
| --- | --- | --- |
| [THRotator](https://github.com/massanoori/THRotator) | 兼容（TH10–13） | 无需额外设置。THRotator 接管画面（缩放/滤镜/窗口），本补丁负责高刷时序与 F11 菜单 |
| [thprac](https://github.com/touhouworldcup/thprac) | 兼容（TH10–13） | 在 thprac 启动器中**取消勾选 *Use VsyncPatch* 和 *Use OpenInputLagPatch***，保持 `internal_scale=1` |
| [thcrap](https://github.com/thpatch/thcrap) | 兼容（TH07–18 及 [TH20 Steam 汉化](#4-steam-th20东方锦上京独立简体中文-zip)） | 配置 thcrap 时拒绝安装 vpatch。若在 TH10–13 上需要 thcrap 自带 Direct3D 翻译注释气泡，设 `[hfr] d3d9ex=0` |
| vpatch / OpenInputLagPatch | **不兼容** | 必须移除；本补丁已完全替代其功能 |
| Direct3D 9 包装器（PivotDX9 等） | 部分兼容 | 缩放与无边框全屏交由包装器处理，滤镜与 F11 菜单仍可用 |

已知冲突会在 `touhou_hfr.log` 与屏幕提示中明确报告。更多详情请参阅 [docs/OTHER_MODS.md](docs/OTHER_MODS.md)。

---

## 八、录像与局限性

- **录像（Replay）**：开启子步进录制的录像会在原版数据尾部写入刷新率与逐子帧输入（详见 [docs/REPLAYS.md](docs/REPLAYS.md)），可在 HFR 下准确回放，但不保证在未打补丁的原版或其他版本 HFR 中同步。若需录制原版可直接回放的录像，请将 `substep=0`。未打补丁录制的原版录像可正常播放。
- **成绩不可与原版对比**：请勿将开启补帧或变速游玩取得的成绩提交至原版排行榜。
- **游戏变速仅用于练习与观战**：使用过变速的录像会在扩展数据中留下标记。
- **子步进可能轻微改变极端判定**：高刷下每 60 Hz 帧内多次检测碰撞，原本在两帧间“穿帧”的高速细弹可能被正常判中，极少数计时器也可能存在细微边界差异。
- 全流程录像与原版完全等价性尚未对所有作品的完整通关逐一校验。
- **内部分辨率（`internal_scale > 1`）**：TH07、TH08 与 TH10–TH18 均已实现亚像素精灵对齐（`sprite_round_sites`）与 2D 贴图拼缝防溢（`internal_scale > 1`），TH07/TH08 已修复 `CopyRects` 缩放；TH20 的内部分辨率精灵对齐尚待补齐。
- `dim_special` 仅对 TH13（灵界神灵）与 TH16（季节道具）生效。

---

## 九、各作品特性与注意事项

### 东方妖妖梦（TH07）

日文原版 **TH07 v1.00b** 保持原生 **60 Hz** 更新链与原版录像格式。补丁以显示器刷新率渲染，并对自机、敌机、弹幕、道具、UI 与关卡摄像机进行平滑插值；开启 `[fixed60] predict=1` 后还会结合实时按键绘制自机与子机，降低输入延迟。碰撞、擦弹、射击与录像输入完全遵循原生更新链。内置 Direct3D 8 转 9 桥接支持 F10 窗口切换、F11 菜单、滤镜、内部分辨率缩放与淡化。详见 [TH07 开发记录](docs/games/TH07_DEVNOTES.md)。

### 东方永夜抄（TH08）

TH08 基于早期的 Direct3D 8 固定步长引擎，因此采用混合方案：**主体模拟保持 60 Hz，仅对肉眼最敏感的自机移动以及敌弹/激光按显示器刷新率子步进**，其余元素以高刷新率平滑渲染，并通过内置 D3D8→D3D9 桥接支持全部画面特性与 F11 菜单：

- `[hfr] subtick_input=1`（默认）：自机随显示刷新率采样移动；`[hfr] substep=1`（默认）：敌弹与激光按显示刷新率移动并逐子帧判定，且在每个 60 Hz 帧边界与原版位置对齐（[实测记录](docs/games/TH08_DEVNOTES.md#9-sub-stepped-projectiles-hfr-substep1-on-by-default)）。
- **录像**：记录采样率、配置与子帧输入，支持任意刷新率回放；原版录像与标题演示仍以 60 Hz 原样播放。
- **预测（`[fixed60] predict=1`）**：对保留在 60 Hz 的敌机、道具、特效与背景沿上一帧速度外推，避免一帧插值滞后；设为 `0` 则全部采用插值。
- 仅支持日文 `th08.exe` v1.00d，中文/英文翻译请配合 [thcrap](docs/OTHER_MODS.md#thcrap) 使用。

### 东方辉针城与东方绀珠传（TH14 & TH15）

两作共用引擎，功能与 TH10–TH13 持平：弹幕、自机、自机子弹、道具与激光均以显示器刷新率子步进，支持子帧输入、敌机与子机插值、携带子帧数据的录像、淡化与完整画质链路（含内部分辨率精灵对齐与拼缝防溢）。尚未覆盖：未校验的英文/Steam 可执行文件与脚本级淡化规则。

### 东方天空璋（TH16）

与 TH15 同源引擎，同等级适配：弹幕、自机、自机子弹、普通道具、季节道具与激光高刷子步进；子帧输入；敌机与全部 12 个主/副季节子机插值；子帧录像；淡化（`dim_special` 控制季节道具）以及完整画质链路（含内部分辨率精灵对齐与拼缝防溢）。季节解放、炸弹、特效与关卡背景保持 60 Hz。已在 Windows 144 Hz 下实机验证（含 `internal_scale=2` 及 `th16c.exe` 简体中文版）。尚未覆盖：未校验的英文/Steam 主程序与脚本级淡化规则。

### 东方虹龙洞（TH18）

与 TH15 同源演进引擎，同等级适配：弹幕、自机、自机子弹、道具与激光高刷子步进；子帧输入；敌机与主/卡牌子机插值；子帧录像；淡化与完整画质链路（含内部分辨率精灵对齐与拼缝防溢）。能力卡牌、炸弹、特效与关卡背景保持 60 Hz。已在 Windows 144 Hz 下实机验证（含 `internal_scale=2` 及 `th18c.exe` 简体中文版）并在 Wine 60/120/144 Hz 逐帧校验。尚未覆盖：英文主程序（未校验）、thprac 与脚本级淡化规则。

### 东方锦上京（TH20）

采用新一代可重定位（ASLR）引擎，已完整适配地址重定位：弹幕、自机、自机子弹与灵石、道具、激光高刷子步进；子帧输入；敌机插值；子帧录像；淡化与画质链路。炸弹、特效与背景保持 60 Hz。Steam build `19424574` 简体中文配置步骤见[场景 2.4](#4-steam-th20东方锦上京独立简体中文-zip)。英文补丁、thprac、缩放截图及内部分辨率精灵对齐仍在完善中。

### 东方红魔乡 New Classic

64 位 Direct3D 11 重制版，使用独立后端：

- 主体模拟保持 60 Hz，所有精灵（含菜单）插值至显示器刷新率；支持淡化与简体中文 F11 菜单；不支持缩放滤镜、内部分辨率与窗口管理（请使用游戏自带显示设置）。
- `[fixed60] subtick=1`（默认关）：按显示刷新率采样移动；`substep=1`（默认关）：敌弹与激光子步进，其余保持 60 Hz（[原因](docs/games/TH06NC_DEVNOTES.md#16-systems-left-at-60-hz)）。
- **两项均不兼容录像且不会自动关闭**，录播或看录像前请务必保持关闭。与 TH10–13 功能对比见 [TH06NC_VS_TH10_13.md](docs/games/TH06NC_VS_TH10_13.md)。

---

## 十、启动前自检与常见排错（FAQ）

### 1. 使用命令行诊断启动链路

在游戏目录中打开 PowerShell / 终端，先做两项只读检查（不会真正启动游戏）：

```powershell
# 检查原版 EXE 是否被 HFR 识别（$LASTEXITCODE 为 0 表示支持）
.\touhou_hfr.exe --check ".\th12.exe"; echo "exit=$LASTEXITCODE"

# 检查中文启动器最终解析出的启动路线（格式：类型 <TAB> 程序路径 <TAB> 启动参数）
.\touhou_hfr_cn.exe --resolve; echo "exit=$LASTEXITCODE"
```

`--resolve` 正常输出的路由类型说明：

- `chinese-launcher`：`thXXc.exe` 独立汉化内核（TH15 / TH16 / TH18）。
- `standalone-chinese-launcher`：用户通过 `cn_exe` 指定的社区独立汉化启动器/外壳 EXE。
- `thcrap-zh-hans`：`thcrap_loader.exe` + 简体/繁体中文 `.js` 配置 + 已校验原版 EXE。
- `steam-zh-hans`：Steam TH20 `-applaunch ... --hfr-zh-hans`。
- `native-x86` / `native-x64`：直接注入已校验的本地可执行文件（含 `.dat` 独立汉化、官方直启或 TH06 New Classic x64）。

### 2. 常见报错与解决办法

- **提示缺少 `dinput8.dll`**：确保 `dinput8.dll` 与 `touhou_hfr.dll` 均放在 `thXX.exe` 同级目录（TH06 New Classic 改用 `dxgi.dll` + `touhou_hfr64.dll`）。
- **提示找不到 `thcrap` 或中文配置文件**：确认 `[launcher] thcrap_dir` 指向 `thcrap` 目录（其下含 `bin\thcrap_loader.exe` 或根目录 `thcrap_loader.exe`，以及 `config\*.js`）；若配置名未被自动识别，显式填写 `[launcher] thcrap_profile=<配置名>`（可省略 `.js`）。
- **提示原版 EXE 不受支持 / 被修改 / Steam 加密**：请核对[支持版本表](#一支持游戏与三大汉化场景总览)，确保保留未修改的原版主程序；Steam 加密版放入 `dinput8.dll` + `touhou_hfr.dll` + `touhou_hfr.ini`（设 `language=zh-cn`）后**直接从 Steam 启动**。
- **与 `vpatch` / `OpenInputLagPatch` / `thprac` 冲突**：删除游戏目录中的 `vpatch.exe` 和 `vpatch_th*.dll`（若 thcrap 绑定过 `vpatch.exe`，将 `thcrap\config\games.js` 改回指向原版 `thXX.exe`）；使用 `thprac` 时在其启动器取消勾选 *Use VsyncPatch* 与 *Use OpenInputLagPatch*。
- **游戏未启动或未生效**：在仅保留本补丁的干净状态下测试，并查看游戏目录自动生成的 `touhou_hfr.log`，日志会明确写明识别结果、冲突警告、包装器提示及语言/字体加载情况。

---

## 十一、开发者文档入口

- [ARCHITECTURE.md](ARCHITECTURE.md)：源码结构地图与录像扩展格式。
- [ADDING_A_GAME.md](ADDING_A_GAME.md)：移植新作品的标准流程。
- [docs/README.md](docs/README.md)：开发文档总索引，含[编译指南](docs/BUILDING.md)、[测试说明](docs/TESTING.md)、[各作差异对比](docs/GAME_DIFFERENCES.md)、[渲染管线说明](docs/RESOLUTION.md)与各作品逆向笔记。

---

## 十二、致谢与开源许可

本项目基于上游 **[vittorioromeo/th12_hfr](https://github.com/vittorioromeo/th12_hfr)** 持续扩展开发。上游原项目由 Vittorio Romeo 在 AI 协助下开发（OpenAI ChatGPT 参与最初的 TH12 补丁与共享运行时，Anthropic Claude 参与自缩放器起的开发；提交记录中均署有共同作者）。

| 组件 | 作者 | 许可证 | 用途 |
| --- | --- | --- | --- |
| [Dear ImGui](https://github.com/ocornut/imgui) 1.91.8 | Omar Cornut | MIT | 游戏内 F11 配置菜单（`third_party/imgui`） |
| [MinHook](https://github.com/TsudaKageyu/minhook) | Tsuda Kageyu | BSD-2-Clause | x64 运行时函数 Hook（`third_party/minhook`） |
| [d3d8to9](https://github.com/crosire/d3d8to9) | Patrick Mours | BSD-2-Clause | TH07 与 TH08 的 Direct3D 8 转 9 桥接（`third_party/d3d8to9`） |
| MMPX | Morgan McGuire & Mara Gagiu；hunterk 移植 | MIT | `shaders/mmpx.hlsl` |
| xBR-lv2、Super-xBR | Hyllian | MIT | `shaders/xbr-lv2.hlsl`、`shaders/super-xbr.hlsl` |
| ScaleFX | Sp00kyFox | MIT | `shaders/scalefx.hlsl` |
| FidelityFX CAS | Advanced Micro Devices | MIT | `shaders/cas.hlsl` |

更多工具、参考资料与着色器来源见 [docs/CREDITS.md](docs/CREDITS.md)。

《东方 Project》版权归上海爱丽丝幻乐团（Team Shanghai Alice / ZUN）所有。本补丁不包含任何游戏原文件，仅在运行时于内存中进行修补。
