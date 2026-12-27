# Leonida Menu 0.7.3

Leonida 菜单 0.7.1 的后续版本，用于 GTA VI（PPSA01547，01.003.001 版，故事模式）。

- **原作者：AlexZero。** Leonida 菜单和它的 loader，到 0.7.1 为止，都是 AlexZero 的作品。
- **0.7.1 之后的新增内容：Hikaru**（i@rua.moe）。支持 14.42 系统，内置多国语言。

原来的仓库已经不在了，所以在这里从最后一个版本继续。这不是官方版本，出了问题与 AlexZero 无关。见[致谢](#致谢)。

[English](README.md)

## 新内容

**0.7.3** 修复 14.42 上的游戏崩溃。**在 14.42 上使用 0.7.2 的，请换成这一版。**

- 坐在车里生成新车、生成保镖、开启僵尸模式会让游戏崩溃，已修复。
- 开车时打开电台轮盘会卡死或崩溃，已修复。为此，14.42 上关掉了菜单加在轮盘里的进度条，跟着它的轮盘选歌也没有了。
  游戏自己的电台轮盘能正常使用，菜单里的电台选项不依赖这个进度条。

0.7.1 之后的其他内容：

- **支持 14.42 系统**，从商店安装的游戏也能用。
- **14.42 上只需加载一次。** `LeonidaAuto_FW14.42.elf` 在后台等着，之后每次启动 GTA VI 都会自动挂载菜单。
- **菜单会说你的语言。** 内置英文、德文、日文、韩文、简体中文和繁体中文，跟随游戏的语言。
- **每个主题都能正常显示文字。** 菜单的多数主题用的字体只有拉丁字母。显示中文、日文、韩文时，会自动换成游戏自带的对应字体。
- **德文做了校正和补全**（改正约 345 条，补上 295 条）。

13.60 及以下的系统，除了语言、提示里的新名字和版本文字，行为和 0.7.1 一样。其他 14.xx 系统仍然不支持。

主菜单的标题会显示「0.7.3 by Hikaru」。菜单自己的「v0.7.1」和「Made By AlexZero」保持不变：AlexZero 对它们做了防改动保护，
这里尊重这一点。菜单有一个显示版本号的开关「版本文字」，loader 每次启动时会把它关掉，你可以再打开。
刚加载完时，游戏里的那条短消息会显示「Leonida Menu v0.7.1 + 0.7.3 by Hikaru 已加载」。

## 安装

1. 加载 [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG/releases)。14.42 需要 1.3.4 或更新的版本。
2. **只有 14.42 需要：** 先关掉游戏，加载 `LeonidaBasePin_FW14.42.elf`，看到 `ARMED` 后三分钟内启动游戏。
   （如果你的发送工具不显示输出，等五秒即可。）
3. 启动 GTA VI，加载 `LeonidaLoader_v0.7.3.elf`。
4. 进入故事模式后，按 **R3 + 方向键右** 打开菜单。

在 14.42 上，每次启动游戏之前都要做第 2 步。如果菜单一直不出现，并且 `/data/leonida/logs/loader.log`
里一直是 `game is starting`，说明这次启动没有赶上第 2 步：关掉游戏，从第 2 步重来。

### 14.42：加载一次，随时启动游戏

`LeonidaAuto_FW14.42.elf` 会自动完成第 2 步和第 3 步。在 ps5debug-NG 之后加载一次即可，例如从 payload 管理器里加载。
它会一直留在后台，直到主机关机。之后每次启动 GTA VI，菜单都会自动挂载，游戏可以随意关掉再开。
它需要 9021 端口上的 elfldr，也就是平时加载 payload 的方式。

- 在 GTA VI 启动之前，这段时间里启动的其他程序也会加载到固定地址，而不是随机地址。GTA VI 运行期间不会这样。
- 弹窗提示 "GTA VI started before auto-load was ready"：关掉游戏，再启动一次。
- 想关掉它：在 payload 管理器里结束进程 `LeonidaAuto.elf`，或者重启主机。
- 运行记录在 `/data/leonida/logs/auto.log`。它会把 loader 存到 `/data/leonida/auto/`，约 36 MB。

0.7.1 的设置和你自己的翻译文件都可以留在原处。

## 语言

不需要往主机上复制任何文件。loader 按下面的顺序，用最先找到的一个：

1. `/data/leonida/lang/lang.txt` 里写的语言：`en`、`de`、`ja`、`ko`、`zh-Hans`、`zh-Hant`；写 `auto` 则看后面几条
2. 你自己的 `/data/leonida/lang/language.json`（0.7.1 自带的德文文件会被忽略，因为德文已经内置）
3. 游戏的语言（如果是日文、韩文或中文）
4. 主机设为德文时用德文，否则用英文

菜单的文字是用游戏的字体画出来的，而游戏只加载自己那种语言的字体。所以日文、韩文和中文只有在**游戏**设为同一种语言时才能用，
与主机的系统语言无关；简体和繁体算两种语言。如果 `lang.txt` 指定了游戏显示不了的语言，菜单会用英文，原因写在
`/data/leonida/logs/loader.log` 里。

换回英文后，菜单会保留换过的字体；用「重置主题」可以恢复原来的字体。

想修改内置翻译：把 `languages/` 里的文件复制到 `/data/leonida/lang/`，文件名不变（例如 `zh-Hans.json`），
改好后它会代替内置的那份。想添加新语言：填写 `languages/template.json`，存成 `/data/leonida/lang/language.json`。

改完之后，在菜单里把「设置 > 语言文件」关掉再打开。

## 编译

需要 Python 3.9+、clang，以及 LLVM 15 或更新版本的 `ld.lld` 和 `llvm-readelf`，还需要 0.7.1 安装包里的 loader
（SHA-256 `c851bd05202df662716bf8c20f30a33bddf11391a12db0976df77b125b3a735f`），本仓库不包含它。

    python3 build.py 路径/LeonidaLoader_v0.7.1.patched.elf
    python3 tools/package.py 路径/LeonidaMenu_v0.7.1_文件夹

第一条命令把三个 ELF 写到 `dist/`；第二条会重新编译，并做出给用户的 zip。

各文件的用途见 [README.md](README.md#building)，原理见 [docs/TECHNICAL.md](docs/TECHNICAL.md)（英文）。

## 测试

测试会让真正的 loader 在模拟的调试器、游戏和内核上运行，不会向主机发送任何东西。只能在 macOS 上运行
（Apple 芯片需要 Rosetta 2）。

    python3 tests/test_languages.py 路径/LeonidaLoader_v0.7.1.patched.elf
    python3 tests/test_loader.py 路径/LeonidaLoader_v0.7.1.patched.elf
    python3 tests/test_basepin.py 路径/LeonidaLoader_v0.7.1.patched.elf
    python3 tests/test_auto.py 路径/LeonidaLoader_v0.7.1.patched.elf

## 测试情况

在 14.42 真机上验证过：

- 钉基址、loader、脚本挂钩都有效，菜单能打开，选项有作用。
- 坐在车里生成新车、保镖（10 个）、僵尸模式（两分多钟）、开车时打开电台轮盘，在同一局里依次试过，都正常。
  用 0.7.2 时，这四样都会让游戏崩溃或卡死。上机测试的那个文件还自称 0.7.2，之后只改了版本文字。
- 游戏为简体中文、主机为繁体中文时，菜单使用简体中文，文字显示正常；字体会自动更换，在菜单里换成别的主题后也一样。
- 主菜单标题里的版本号显示正常；菜单自带的「版本文字」已自动关掉。
- 自动挂载：加载一次后，连续启动三次游戏，最后一次离关闭只隔了 8 秒。三次它都自己发现 GTA VI，在游戏启动约 21 秒后发送一次 loader，
  进入故事模式后菜单就能用。等待一个半小时后再启动游戏，也正常。
- 游戏设为简体中文时，它的字体包含我们简体中文和德文译文的全部字符；缺 552 个繁体字、401 个日文字和 769 个韩文字，
  所以菜单要跟随游戏的语言。

还没有在真机上验证：

- 自动挂载等待更长时间之后、待机唤醒之后的情况，以及从 payload 管理器的自动加载列表启动后的完整过程（能从列表启动，已确认）
- ps5debug 没能把内存改为可执行时的重试。之前的一个版本在这一步停过一次（exit 14，游戏不受影响）
- 游戏设为繁体中文、日文或韩文的情况。日文和韩文字体文件的名字是推测的；如果猜错，菜单会显示英文，
  `loader.log` 里会有一行以 `fonts:` 开头的记录
- 其他系统版本，只在模拟环境里测过

## 致谢

- **AlexZero**：Leonida 菜单和 loader 的作者。这里的一切都以 0.7.1 的文件为基础。那些文件没有附带许可证，本仓库也不包含它们，
  编译时需要你自己准备一份。各语言文件是菜单文字的译文。
- **Hikaru**（i@rua.moe）：0.7.2 和 0.7.3，也就是本仓库里的全部内容。
- **Pharaoh2k**：[ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG)，loader 靠它访问游戏内存。

如果你是 AlexZero，希望这里有任何改动，请写信到上面的地址。
