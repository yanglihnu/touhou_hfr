# Touhou HFR — 简体中文使用与汉化配置指南

[English README](README.md) · [更新日志 (CHANGELOG)](CHANGELOG.md) · [开发文档索引](docs/README.md)

**Touhou HFR** 可让东方 Project 正作以显示器原生刷新率（144 / 240 / 360 Hz 等）流畅渲染，并对自机、弹幕、激光、道具与敌机进行高帧率补帧或插值，同时保持 60 Hz 游戏逻辑节奏。

同时内置：可自由缩放窗口、无边框全屏、像素画放大滤镜（Sharp Bilinear / MMPX / xBR-lv2 / Super-xBR / ScaleFX / CAS 锐化）、背景/道具/特效/自机子弹淡化、练习变速（慢放/加速），以及按 **F11** 呼出的**简体中文实时配置菜单**。

> **免绝对路径依赖设计**：`install_cn.ps1` 与 `touhou_hfr_cn.exe` 默认优先使用**相对路径**（自动探测 `.\thcrap`、`..\thcrap`、`..\..\thcrap` 或同盘相对路径），并自动识别游戏目录中的 `.lnk` 快捷方式及 `thcrap\config\` 下任意中文 `.js` 配置文件。整套目录复制到其他盘符或其他电脑后依然可以直接运行。

> **目录**
> - [一、支持游戏与三大汉化场景总览](#一支持游戏与三大汉化场景总览)
> - [二、核心前提（必读）](#二核心前提必读)
> - [三、快速配置（推荐：使用汉化配置脚本）](#三快速配置推荐使用汉化配置脚本)
> - [四、三大汉化场景配置详解](#四三大汉化场景配置详解)
> - [五、游戏内 F11 简体中文配置菜单与快捷键](#五游戏内-f11-简体中文配置菜单与快捷键)
> - [六、启动前自检与常见排错（FAQ）](#六启动前自检与常见排错faq)

---

## 一、支持游戏与三大汉化场景总览

Touhou HFR 完整适配国内玩家常见的**三类中文环境**：

1. **场景 1：`thcrap` 汉化用户**（支持任意目录布局与任意中文配置名 `.js`，涵盖 TH07–TH18）。
2. **场景 2：独立汉化用户**（涵盖 `th15c`/`th16c`/`th18c.exe` 独立汉化内核、社区自定义汉化启动器/外壳 EXE、仅替换 `.dat` 或代码签名与原版一致的静态汉化版，以及 Steam TH20 独立汉化 ZIP）。
3. **场景 3：官方汉化 / 官方多语言版用户**（涵盖 TH06 New Classic x64 官方内置中文、Steam 官方加密版，以及非加密直启版）。

| 作品 | 支持版本 | 原版主程序 | 常见汉化场景 | 推荐中文启动入口 |
| --- | --- | --- | --- | --- |
| 东方妖妖梦（TH07） | v1.00b | `th07.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) | `touhou_hfr_cn.exe` |
| 东方永夜抄（TH08） | v1.00d | `th08.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) | `touhou_hfr_cn.exe` |
| 东方风神录（TH10） | v1.00a | `th10.exe` / `th10e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 加密版从 Steam 启动） |
| 东方地灵殿（TH11） | v1.00a | `th11.exe` / `th11e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 加密版从 Steam 启动） |
| 东方星莲船（TH12） | v1.00b | `th12.exe` / `th12e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 加密版从 Steam 启动） |
| 东方神灵庙（TH13） | v1.00c | `th13.exe` / `th13e.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) / [场景 3：Steam 官方版](#场景-3官方汉化--官方多语言版用户) | `touhou_hfr_cn.exe`（Steam 加密版从 Steam 启动） |
| 东方辉针城（TH14） | v1.00b | `th14.exe` | [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) / [场景 2：独立汉化](#场景-2独立汉化用户) | `touhou_hfr_cn.exe` |
| 东方绀珠传（TH15） | v1.00b | `th15.exe` | [场景 2：独立汉化 `th15c.exe`](#场景-2独立汉化用户) / [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) | `touhou_hfr_cn.exe` |
| 东方天空璋（TH16） | v1.00a | `th16.exe` | [场景 2：独立汉化 `th16c.exe`](#场景-2独立汉化用户) / [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) | `touhou_hfr_cn.exe` |
| 东方虹龙洞（TH18） | v1.00a | `th18.exe` | [场景 2：独立汉化 `th18c.exe`](#场景-2独立汉化用户) / [场景 1：thcrap](#场景-1thcrap-汉化用户th07th18) | `touhou_hfr_cn.exe` |
| 东方锦上京（TH20） | v1.00c（Steam `19424574`） | `th20.exe` | [场景 2：TH20 独立简体中文 ZIP](#4-steam-th20东方锦上京独立简体中文-zip) | `touhou_hfr_cn.exe` |
| 东方红魔乡 New Classic | 发售版 / 0914 / Steam `27438036` | `th06nc.exe` | [场景 3：x64 官方内置中文](#场景-3官方汉化--官方多语言版用户) | Steam 启动 或 `touhou_hfr_cn.exe` |

- 需要 **Windows** 系统以及刷新率高于 **60 Hz** 的显示器（60 Hz 显示器下补丁不会启用补帧）。
- Steam 版 TH10–TH13 的主程序在启动前处于加密状态，无法由外部启动器直接校验启动；放入 HFR 文件后**直接从 Steam 启动**即可通过 `dinput8.dll` 自动挂载补帧。

---

## 二、核心前提（必读）

### 1. 必须保留未修改的原版代码签名

Touhou HFR 不会修改任何游戏本体文件，所有补帧补丁都在游戏启动后**动态写入内存**。为防止版本不匹配导致崩溃，补丁会对目标 EXE 的大量代码位置做**冻结字节签名校验**：

- 代码段已被静态改写覆盖的旧式魔改/硬汉化 EXE（以及非上述版本号的 EXE 或 `th06c.exe`）会被拒绝安装。
- 仅替换资源 `.dat`（不改 EXE 代码段）或通过运行时注入的汉化方案（`thcrap`、`th15c`/`th16c`/`th18c.exe` 独立汉化内核、社区外壳启动器、TH20 独立补丁栈）均可与 HFR 正常共存。

### 2. 代理 DLL 加载原理与必备文件

- **32 位正作（TH07 / TH08 / TH10–TH16 / TH18 / TH20）**：
  - 将以下核心文件放到游戏主程序所在目录（`shaders/` 仅在添加自定义 `.hlsl` 滤镜时才需要，内置滤镜已全部编入 DLL）：
    ```text
    dinput8.dll
    touhou_hfr.dll
    touhou_hfr.exe
    touhou_hfr_cn.exe
    touhou_hfr.ini
    ```
  - 简体中文启动器 `touhou_hfr_cn.exe` 会自动设置环境变量 `TOUHOU_HFR_LANG=zh-CN`，并根据你的环境拉起对应的中文启动链路；当游戏进程启动时，同目录的 **`dinput8.dll` 代理**会自动加载 `touhou_hfr.dll` 并开启简体中文 F11 菜单。
  - 原版启动器 `touhou_hfr.exe` 会设置 `TOUHOU_HFR_LANG=en`，用于以原版语言启动游戏。
- **64 位作品（TH06 New Classic）**：
  - 在 `th06nc.exe` 所在目录放入以下文件（如需使用中文启动器可一并放入 `touhou_hfr_cn.exe` 与 `touhou_hfr64.exe`，但通常直接从 Steam 启动即可）：
    ```text
    dxgi.dll
    touhou_hfr64.dll
    touhou_hfr.ini
    ```
  - **切勿**在 TH06 New Classic 目录中放入 32 位的 `dinput8.dll` 或 `touhou_hfr.dll`。
  - 注意：ReShade 同样使用 `dxgi.dll`，二者不能同时存在。
- **卸载方式**：删除放入游戏目录的上述文件即可，不留残留。从旧版 `th11_hfr` / `th12_hfr` 升级请参阅 [docs/UPGRADING.md](docs/UPGRADING.md)。

---

## 三、快速配置（推荐：使用汉化配置脚本）

发布包与代码仓库根目录均附带面向中文玩家的自动配置工具：`setup_cn.bat`、`install_cn.ps1` 与完整中文注释配置模板 `touhou_hfr_cn.ini`。脚本不依赖任何固定盘符或个人路径，会自动识别当前目录结构、同盘自动写入**相对路径**、自动解析 `.lnk` 快捷方式和任意中文 `thcrap` 配置，并在完成后运行 `touhou_hfr_cn.exe --resolve` 校验最终启动链路。

### 方式 1：双击或拖拽 `setup_cn.bat`（无需记命令）

1. **直接拖拽（最快捷）**：将**单个游戏文件夹**（如 `C:\Games\Touhou\[th12] 东方星莲船`）或**整个东方游戏合集根目录**（如 `C:\Games\Touhou`）拖到 `setup_cn.bat` 图标上，脚本会自动识别单作/合集并完成安装与配置。
2. **直接双击运行**：打开简体中文交互菜单：
   - `[1] 配置单个游戏目录`
   - `[2] 批量配置整个东方游戏合集目录`
   - `[3] 仅检测预览 (DryRun)`（只扫描与诊断，不写入任何文件）
   - `[4] 退出`
   - 若目录内未自动检测到 `thcrap` 或 `thXXc.exe`，交互模式也会提示选择 `thcrap` / 独立汉化 / 官方汉化路线，不会卡死。

### 方式 2：PowerShell 命令行使用 `install_cn.ps1`

在解压目录或仓库根目录打开 PowerShell，将示例路径替换为你自己的游戏目录：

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

`install_cn.ps1` 全部核心参数一览：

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

> **安全保护**：写入前自动检测游戏是否正在运行，并将原有文件原子备份到游戏目录的 `hfr-backups\<时间戳>-cn\manifest.json`，任何步骤失败自动回滚；文件写入后自动做 SHA-256 校验。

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
     - 如果你习惯直接双击自己创建的 `thcrap` 中文快捷方式（不经过 `touhou_hfr_cn.exe`），只要目录内放有 `dinput8.dll` + `touhou_hfr.dll` + `touhou_hfr.ini`，HFR 同样会加载，且在 `language=auto` 下检测到中文 `thcrap` 参数后也会自动启用简体中文 F11 菜单（若自定义参数不含 `zh`/`cn`/`chs`/`cht`，将 `[video] language=zh-cn` 即可）。

---

### 场景 2：独立汉化用户

完整覆盖国内常见的 **4 种独立汉化形态**：

#### 1. 独立汉化内核（TH15 `th15c.exe` / TH16 `th16c.exe` / TH18 `th18c.exe`）

- 确认目录中**同时保留**未修改的原版 `thXX.exe` 与汉化内核 `thXXc.exe`（文件属性 `InternalName` 为 `Touhou localization kernel`）。
- 复制 `dinput8.dll`、`touhou_hfr.dll`、`touhou_hfr.exe`、`touhou_hfr_cn.exe`、`touhou_hfr.ini` 到游戏目录（或直接运行 `.\install_cn.ps1 -GameDirectory "<你的游戏目录>"`）。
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
  - 若文件名为 `thXXc.exe` / `thXX_chs.exe` / `thXX_cn.exe` / `thXXcn.exe` / `thXXchs.exe` / `thXX_zh.exe` 等常见中文命名且通过签名校验，`touhou_hfr_cn.exe` 可直接自动识别并注入启动（`native-x86`）。
  - 若直接是替换 `.dat` 的原名 `thXX.exe`，使用：
    ```powershell
    .\install_cn.ps1 -GameDirectory "<你的游戏目录>" -LaunchMode standalone
    ```
    或在 `touhou_hfr.ini` 中显式填写 `cn_exe=thXX.exe` 与 `language=zh-cn`，即可由 `touhou_hfr_cn.exe` 直接启动并自动进入简体中文 F11 菜单。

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
  （在发布压缩包中脚本位于 `source\tools\prepare_th20_zh_hans.py`。）
- 确认生成了 `th20_hfr_zh-hans\config\zh-hans.js` 与 `th20_hfr_zh-hans\bin\thcrap.dll`，运行 `.\touhou_hfr_cn.exe --resolve` 应输出 `steam-zh-hans`，随后双击 `touhou_hfr_cn.exe` 即可通过 Steam 携带 `--hfr-zh-hans` 启动简体中文高刷版（直接从 Steam 点“开始”则以原版语言启动 HFR）。

---

### 场景 3：官方汉化 / 官方多语言版用户

适用于自带官方中文界面或无需外挂汉化补丁的官方正版（Steam / 实体 / 数字直启）：

#### 1. TH06 New Classic（x64 / Steam 官方内置中文）

- 使用脚本一键配置：
  ```powershell
  .\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\th06nc" -LaunchMode official
  ```
- 或手动将 `dxgi.dll`、`touhou_hfr64.dll`、`touhou_hfr.ini` 复制到 `th06nc.exe` 目录（**切勿放入 32 位 `dinput8.dll` / `touhou_hfr.dll`**），并在 `touhou_hfr.ini` 设置 `[video] language=zh-cn`。
- 直接从 **Steam** 启动即可；若同时放入了 `touhou_hfr_cn.exe` 与 `touhou_hfr64.exe`，也可通过 `touhou_hfr_cn.exe` 启动（`--resolve` 输出 `native-x64`）。
- **录像提醒**：TH06 New Classic 中 `[fixed60]` 的 `subtick` / `substep` 默认关闭且**不兼容录像**，录制或回放录像前请保持关闭。

#### 2. Steam 官方加密版 / 内置多语言版（例如 Steam TH10–TH13）

- Steam 加密主程序无法由外部启动器直接解密启动，只需安装代理 DLL 并启用中文界面：
  ```powershell
  .\install_cn.ps1 -GameDirectory "<Steam库目录>\steamapps\common\<游戏目录>" -LaunchMode official
  ```
- 或手动放入 `dinput8.dll`、`touhou_hfr.dll`、`touhou_hfr.ini`（设置 `[video] language=zh-cn`），然后**直接从 Steam 客户端点击“开始游戏”**即可自动挂载 HFR 并显示简体中文 F11 菜单。

#### 3. 非加密官方多语言直启版

- 对于无 Steam 加密、直接运行 `thXX.exe` 即可游玩的官方多语言或自带中文版本：
  - 执行 `.\install_cn.ps1 -GameDirectory "<你的游戏目录>" -LaunchMode official`（或手动在 `touhou_hfr.ini` 填写 `[launcher] cn_exe=thXX.exe` 与 `[video] language=zh-cn`），之后双击 `touhou_hfr_cn.exe` 启动即可。

---

## 五、游戏内 F11 简体中文配置菜单与快捷键

### 1. 何时自动显示简体中文菜单

在 `[video] language=auto`（默认值）下，HFR 按以下优先级自动决定 F11 菜单语言：

1. **启动器环境变量 `TOUHOU_HFR_LANG`**（最高优先级）：
   - 由 `touhou_hfr_cn.exe` 启动 → 自动设置 `TOUHOU_HFR_LANG=zh-CN` → **简体中文**；
   - 由 `touhou_hfr.exe` 启动 → 自动设置 `TOUHOU_HFR_LANG=en` → **English**。
2. **直接启动时的自动识别回退**（未通过 `touhou_hfr*.exe` 启动时）：
   - 命令行含 `--hfr-zh-hans`、`zh-hans`、`zh_hans`、`zh-cn`、`zh-hant`、`zh_hant`、`zh-tw`、`lang_zh`；
   - 加载了 `thcrap.dll` 且命令行包含 `zh` / `cn` / `chs` / `cht`；
   - 启动程序为 `thXXc.exe`、`thXXcn.exe`、`thXX_cn.exe`、`thXXchs.exe`、`thXX_chs.exe`、`thXXcht.exe`、`thXX_cht.exe`、`thXX_zh.exe` 或文件名含 `_chs` / `_cn` / `-cn` / `zh-hans` / `zh-hant` / `中文` / `汉化`（不会误触发于原版 `thXX.exe`、`thXXe.exe`、`th06nc.exe`）。
3. **手动强制与游戏内热切换**：
   - 在 `touhou_hfr.ini` 的 `[video]` 下显式设置 `language=zh-cn`（始终简体中文）、`language=en`（始终英文）或 `language=auto`（自动）。对于直接从 Steam 启动的版本，推荐设 `language=zh-cn`。
   - 游戏内随时按 **F11**，在 **画面 → 界面语言（Language）** 下拉框中即时切换 **自动 / English / 简体中文**，无需重启；点击 **保存设置** 即可写入 `touhou_hfr.ini`。

> **中文字体自动加载**：启用简体中文界面时，HFR 会自动加载 Windows 系统字体（优先 `微软雅黑 msyh.ttc / msyh.ttf`，依次回退至 `黑体 simhei.ttf`、`宋体 simsun.ttc`），仅打包界面所需字符集，加载迅速且不会出现 `????` 方框乱码。

### 2. 默认快捷键一览

| 快捷键 | 对应 INI 键位 | 功能说明 |
| --- | --- | --- |
| **F11** | `menu_key=122` | 打开 / 关闭 HFR 实时配置菜单（修改立即生效，点“保存设置”写入 INI；当前不可用项会置灰并给出原因） |
| **F10** | `size_cycle_key=121` | 循环切换窗口尺寸：640×480 → 960×720 → 1280×960 → 无边框全屏 |
| **Page Down / Page Up / End** | `speed_slower_key=34` / `speed_faster_key=33` / `speed_reset_key=35` | 游戏慢放 / 加速 / 恢复 100% 正常速度（可在菜单关闭“变速快捷键” `speed_keys=0` 防误触；变速不保存） |

> 将任意键位虚拟键码设为 `0` 即可禁用该快捷键。在菜单中输入数值时，键盘输入不会穿透到游戏里。

### 3. 常用核心选项速览

完整中文注释配置模板见 `touhou_hfr_cn.ini`：

| 分段 | 选项 | 默认值 | 说明 |
| --- | --- | --- | --- |
| `[launcher]` | `exe` | 空 | `touhou_hfr.exe` 启动的目标原版 EXE（留空自动识别） |
| `[launcher]` | `cn_exe` | 空 | `touhou_hfr_cn.exe` 启动的汉化/官方 EXE、独立启动器或快捷方式（留空自动识别） |
| `[launcher]` | `thcrap_dir` | 空（自动探测） | thcrap 根目录（推荐相对路径如 `..\thcrap`；留空自动探测 `.\thcrap` / `..\thcrap` / `..\..\thcrap`） |
| `[launcher]` | `thcrap_profile` | 空 | 可选，thcrap 配置名（位于 `<thcrap_dir>\config\`，可省 `.js`；留空自动扫描中文 `.js` 配置） |
| `[hfr]` | `fps` | `0` | 目标帧率：`0` 自动跟随当前显示器刷新率；也可手动填 `60`–`1000` |
| `[hfr]` | `vsync` | `1` | `1` 垂直同步（推荐）；`0` 使用软件帧率限制器 |
| `[hfr]` | `substep` | `1` | `1` 开启子步进（流畅高刷移动）；`0` 保持 60 Hz 原版逻辑仅高刷呈现（录制原版兼容录像时请设 `0`） |
| `[hfr]` | `subtick_input` | `1` | 子帧输入：在 60 Hz 帧间以高刷频率采样移动与低速键 |
| `[hfr]` | `enemy_interp` | `1` | 敌机与子机精灵插值，消除 60 Hz 逻辑导致的卡顿感 |
| `[hfr]` | `d3d9ex` / `max_frame_latency` | `1` / `1` | 启用 D3D9Ex 与最小排队帧数（降低输入延迟；需保留 thcrap D3D 注释时设 `d3d9ex=0`） |
| `[video]` | `language` | `auto` | F11 菜单语言：`auto`（自动）/ `zh-cn`（简体中文）/ `en`（英文），支持菜单内实时切换 |
| `[video]` | `scaling` | `1` | `0` 拉伸铺满、`1` 保持 4:3 等比黑边、`2` 像素完美（仅整数倍缩放） |
| `[video]` | `filter` | `sharp-bilinear` | 画面放大滤镜：`nearest`、`bilinear`、`sharp-bilinear`、`mmpx`、`xbr-lv2`、`super-xbr`、`scalefx` 或 `shaders/` 中的 `.hlsl` |
| `[video]` | `sharpen` / `sharpen_strength` | `none` / `50` | 后处理锐化：`none`、`cas`、`unsharp-mask`（强度 `0`–`100`） |
| `[video]` | `fullscreen_mode` | `1` | `1` 将游戏全屏转为无边框窗口全屏；`0` 保持游戏原有模式 |
| `[video]` | `internal_scale` / `texture_scale` | `1` / `0` | 内部分辨率倍率（`1`–`4`）与贴图预放大倍率（`0` 或 `2`–`4`，需重启生效） |
| `[video]` | `dim_background` / `dim_items` / `dim_effects` / `dim_special` / `dim_player_shots` | `0` | 视认性淡化（`0`–`100%`）：淡化背景、道具、特效、特色物件（TH13 灵界神灵 / TH16 季节道具）、自机子弹，绝不淡化敌机/敌弹/激光/自机/UI |
| `[game]` | `th15_graze_bullets` / `th15_graze_glow` / `th20_graze_bullets` | `1` | TH15 / TH20 专属擦弹视觉抖动与光环开关（仅影响画面，不改判定与录像） |
| `[fixed60]` | `interpolate` / `predict` | `1` / `1` | TH07 / TH08（及 TH06NC）60 Hz 引擎插值与实时输入预测开关 |

---

## 六、启动前自检与常见排错（FAQ）

### 1. 使用命令行诊断启动链路

在游戏目录中打开 PowerShell / 终端，先做两项只读检查（不会真正启动游戏）：

```powershell
# 检查原版 EXE 是否被 HFR 识别（$LASTEXITCODE 为 0 表示支持）
.\touhou_hfr.exe --check ".\th12.exe"; echo "exit=$LASTEXITCODE"

# 检查中文启动器最终解析出的启动路线（格式：类型 <TAB> 程序路径 <TAB> 启动参数）
.\touhou_hfr_cn.exe --resolve; echo "exit=$LASTEXITCODE"
```

`--resolve` 正常输出的常见路由类型：

- `chinese-launcher`：`thXXc.exe` 独立汉化内核（TH15 / TH16 / TH18）。
- `standalone-chinese-launcher`：用户通过 `cn_exe` 指定的社区独立汉化启动器/外壳 EXE。
- `thcrap-zh-hans`：`thcrap_loader.exe` + 简体/繁体中文 `.js` 配置 + 已校验原版 EXE。
- `steam-zh-hans`：Steam TH20 `-applaunch ... --hfr-zh-hans`。
- `native-x86` / `native-x64`：直接注入已校验的本地可执行文件（含 `.dat` 独立汉化、官方直启或 TH06 New Classic x64）。
- 若返回码为 `2`，stderr 会输出具体中文原因，请按下方条目对应处理。

### 2. 常见报错与解决办法

- **提示缺少 `dinput8.dll`**：
  - 汉化启动链路依赖游戏目录里的 `dinput8.dll` 代理加载 `touhou_hfr.dll`。请确认 `dinput8.dll` 与 `touhou_hfr.dll` 均放在 `thXX.exe` 同级目录（TH06 New Classic 请改用 `dxgi.dll` + `touhou_hfr64.dll`）。
- **提示找不到 `thcrap` 或中文配置文件**：
  - 确认 `[launcher] thcrap_dir` 指向 `thcrap` 目录（其下应有 `bin\thcrap_loader.exe` 或根目录 `thcrap_loader.exe`，以及 `config\*.js`）。
  - 如果配置文件名未被自动扫描识别，请在 `[launcher] thcrap_profile=` 中显式填写配置名（可不带 `.js`），或重新运行 `install_cn.ps1 -LaunchMode thcrap -ThcrapDirectory "<你的thcrap目录>"`。
- **提示原版 EXE 不受支持 / 被修改 / Steam 加密提示**：
  - 请核对[支持版本表](#一支持游戏与三大汉化场景总览)，确保保留了未修改的原版主程序；不要用直接修改二进制代码的旧式硬汉化 EXE 覆盖原版。
  - 若为 Steam 加密版（TH10–TH13 等），放入 `dinput8.dll`、`touhou_hfr.dll`、`touhou_hfr.ini`（设 `language=zh-cn`）后**直接从 Steam 启动**即可，无需运行 `touhou_hfr_cn.exe`。
- **与 `vpatch`、`thprac`、`THRotator`、`thcrap` 共存**：
  - **`vpatch` / `OpenInputLagPatch`**：必须彻底移除（删除游戏目录中的 `vpatch.exe` 和 `vpatch_th*.dll`），否则 HFR 会检测到帧循环冲突并拒绝安装。若 thcrap 曾绑定过 `vpatch.exe`，请打开 `thcrap\config\games.js` 将对应条目改回指向原版 `thXX.exe`。
  - **`thprac`**：可在 TH10–TH13 共存，但必须在 thprac 启动器中**取消勾选 *Use VsyncPatch* 和 *Use OpenInputLagPatch***，并保持 `internal_scale=1`。
  - **`THRotator`**：直接共存即可，HFR 会自动将画面渲染交由 THRotator，同时保留高刷补帧与 F11 菜单。
  - **`thcrap` D3D 翻译注释（TH10–TH13）**：默认 `d3d9ex=1` 会跳过 thcrap 的 D3D 注释钩子（游戏文字、字体与图片汉化不受影响）；如需注释气泡，将 `[hfr] d3d9ex=0`。
  - 更多 Mod 兼容细节请参阅 [docs/OTHER_MODS.md](docs/OTHER_MODS.md)。
- **画面未变高刷或想确认补丁是否生效**：
  - 进游戏按 **F11 → 时序与补帧（Timing）** 查看当前呈递帧率（应等于显示器刷新率）和逻辑模拟帧率（应为 60）。
  - 查看游戏目录自动生成的 **`touhou_hfr.log`**，其中记录了识别的游戏版本、刷新率、补丁状态、冲突告警与语言/字体加载状态；反馈问题请务必附上此文件。
- **关于录像（Replay）与分数排行**：
  - 开启 `substep=1` 录制的录像会在文件尾部附加补帧扩展数据（详见 [docs/REPLAYS.md](docs/REPLAYS.md)），可在 HFR 下准确回放，但不保证在未打补丁的原版中同步；若需录制原版可播放的录像，请先将 `substep=0`。
  - 请勿将开启补帧或变速游玩取得的成绩提交至原版排行榜。
