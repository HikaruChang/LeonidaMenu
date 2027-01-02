# Leonida Menu 0.8+lang1

PS5 版 GTA VI 的 Leonida 菜单 0.8，内置六种语言。

- **原作者：AlexZero。** 菜单和它的 loader，也就是 0.8 的全部内容，都是 AlexZero 的作品。
- **多语言：Hikaru**（i@rua.moe）。内置德文、日文、韩文、简体中文和繁体中文。

这不是官方版本，出了问题与 AlexZero 无关。见[致谢](#致谢)。

[English](README.md) · [下载](https://github.com/HikaruChang/LeonidaMenu/releases/latest)

## 这是什么

**0.8+lang1** 的意思是「AlexZero 的 0.8，加上本仓库的第 1 版多语言」。新增的只有语言：每个选项的作用都和 0.8 一样，
没有修复或增加别的东西。只用英文的话，直接用官方 0.8 就好：
**[goodfeelings.cc/leonida](https://goodfeelings.cc/leonida)**（下载在它的 Discord 服务器里）。

- **六种语言。** 英文、德文、日文、韩文、简体中文和繁体中文，跟随游戏的语言。
- **每个主题都能正常显示文字。** 菜单的多数主题用的字体只有拉丁字母。显示中文、日文、韩文时，会自动换成游戏自带的对应字体。
- 地名、车名、品牌保留英文；菜单本身不允许翻译的内容也保持原样。

0.8 能用的地方它就能用：13.60 及以下和 14.xx 系统（以 ps5debug-NG 支持的为准），游戏版本 01.002.001 或 01.003.001。
官方测试 0.8 用的是 11.40 + PPSA38500 和 14.42 + PPSA01547。

主菜单的标题和加载后的提示会显示「0.8+lang1 by Hikaru」。菜单自己的「v0.8」和「Made By AlexZero」保持不变：
AlexZero 对它们做了防改动保护，这里尊重这一点。

## 安装

请先备份故事模式的存档。

1. 加载 [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG/releases)。14.xx 需要 1.3.4 或更新的版本。
2. 关掉游戏，加载 `LeonidaLoader_v0.8_lang1.elf`（9021 端口的 ELF loader）。
3. 启动 GTA VI，进入故事模式。
4. 按 **R3 + 方向键右** 打开菜单。

loader 会自己等游戏启动。游戏关掉后它也会退出，**下次启动游戏之前要再加载一次。**

**之前用 0.7.1+fix4、0.7.4 或更早版本的：** 先把 `LeonidaAuto_FW14.42.elf` 从 payload 管理器的自动加载列表里去掉，再重启主机，
否则它会先把旧菜单加载进游戏。`LeonidaBasePin_FW14.42.elf` 也不再需要了。原来的设置可以留着。

**之前用官方 0.8 的：** 用这个 loader 代替 `LeonidaLoader_v0.8.elf`，两个不要同时用。官方包里的其他东西照常可用：
VI-Emotes 的图片和动作（`PS5` 文件夹）以及 `LeonidaWebServer` 只在官方包里，这里没有附带。

### 游戏一启动就崩溃

先看 VI-Patches 菜单里的 **120 Hz**。在 14.42 系统、商店版游戏上，只要它开着，游戏启动约一秒后就会崩溃，官方 0.8 也一样。
旧版菜单可能已经把它存成「开」，只是当时没有起作用，所以在 0.8 里没动过它也可能遇到。连续崩溃两次后，0.8 自己把它关掉了，
第三次启动就正常。

01.003.001 版和商店版的游戏代码是锁定的，所以这些选项不能用：跳过开场标志、超宽屏、无审查、替换 Lucia、车辆的火炮和火箭。
官方 0.8 也有同样的限制。

## 语言

不需要往主机上复制任何文件。loader 按下面的顺序，用最先找到的一个：

1. `/data/leonida/lang/lang.txt` 里写的语言：`en`、`de`、`ja`、`ko`、`zh-Hans`、`zh-Hant`；写 `auto` 则看后面几条
2. 你自己的 `/data/leonida/lang/language.json`（0.8 自带的空白模板和 0.7.1 自带的德文文件不算）
3. 游戏的语言（如果是日文、韩文或中文）
4. 主机设为德文时用德文，否则用英文

菜单的文字是用游戏的字体画出来的，而游戏只加载自己那种语言的字体。所以日文、韩文和中文只有在**游戏**设为同一种语言时才能用，
与主机的系统语言无关；简体和繁体算两种语言。如果 `lang.txt` 指定了游戏显示不了的语言，菜单会用英文，原因写在
`/data/leonida/logs/loader.log` 里。

如果菜单没有跟随游戏的语言，多半是主机上还留着你自己的 `language.json`。把它改个名字，或者在 `lang.txt` 里写明要用的语言。

想修改内置翻译：把 `0.8/languages/` 里的文件复制到 `/data/leonida/lang/`，文件名不变（例如 `zh-Hans.json`），
改好后它会代替内置的那份。想添加新语言：填写 `template.json`，存成 `/data/leonida/lang/language.json`。

改完之后，在菜单里把「设置 > 语言文件」关掉再打开。发现翻译有错，欢迎提 issue 或 pull request。

## 测试情况

在 14.42 真机上验证过（PPSA01547 01.003.001 商店版，游戏为简体中文，主机为繁体中文）：

- loader 能找到游戏并加载菜单，没有警告。菜单是简体中文，显示正常，标题里有版本号。
- 联机模式 VI2GETHER 的服务器有回应。**但还没有试过用这个 loader 登录**，所以不知道联机能不能用。

还没有在真机上验证：

- 繁体中文、日文、韩文和德文的实际显示。日文和韩文字体文件的名字是推测的；如果猜错，菜单会显示英文，
  `loader.log` 里会有一行以 `fonts:` 开头的记录
- 游戏 01.002.001 版、PPSA38500 和其他系统版本，只在模拟环境里测过

loader 里有两套程序，对应两个游戏版本，都通过了下面的离线测试。

## 旧版 0.7.1+fix4

原来的仓库不在了的时候，本仓库从 0.7.1 接着做，让它能在 14.42 上运行。现在 AlexZero 的 0.8 自己就支持 14.42，所以 0.7.1 不会再出新版本。
[旧版说明](docs/README-0.7.1.zh-CN.md)和[旧版下载](https://github.com/HikaruChang/LeonidaMenu/releases/tag/v0.7.1%2Bfix4)都会保留，例如 0.8 在你那里用不了时可以用。
旧版只能玩故事模式，联机服务器已经不接受 0.7.1。两个版本不要同时用。

## 编译

需要 Python 3.9+、clang，以及 LLVM 15 或更新版本的 `ld.lld` 和 `llvm-readelf`，还需要官方 0.8 安装包，本仓库不包含它
（其中 loader 的 SHA-256：`82c8c1a32d545c7845594c3561317cbd27a6d206c98a32e7a3ea5b2d03a003f5`）。

    python3 0.8/build.py 路径/LeonidaLoader_v0.8.elf
    python3 0.8/package.py 路径/LeonidaMenu_v0.8_文件夹

第一条命令把 loader 写到 `0.8/dist/`；第二条会重新编译，并做出给用户的 zip。测试会让真正的 loader 在模拟的调试器和游戏上运行，
不会向主机发送任何东西，只能在 macOS 上运行（Apple 芯片需要 Rosetta 2）。

    python3 0.8/tests/test_languages.py 路径/LeonidaLoader_v0.8.elf
    python3 0.8/tests/test_loader.py 路径/LeonidaLoader_v0.8.elf

各文件的用途见 [README.md](README.md#building)，原理见 [0.8/TECHNICAL.md](0.8/TECHNICAL.md)（英文）。`0.8/` 以外的都是 0.7.1+fix4 的文件。

## 致谢

- **AlexZero**：Leonida 菜单和 loader 的作者。这个版本以官方 0.8 为基础。除了空白的语言模板，本仓库不包含官方文件，编译时需要你自己准备一份。
  各语言文件是菜单文字的译文。
- **Hikaru**（i@rua.moe）：各语言的译文，以及显示它们的代码。
- **0.8 里包含的其他作品**：GoodLoader（基于 flashierpeak 的 VIModLoader，GPL-3.0）、VI-Emotes、CineCam、Lua 等。
  它们的许可证和说明都在 zip 里，与官方包相同。
- **Pharaoh2k**：[ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG)，loader 靠它访问游戏内存。

如果你是 AlexZero，希望这里有任何改动，请写信到上面的地址。
