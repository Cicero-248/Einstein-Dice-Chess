# 爱恩斯坦棋

本地版支持人机、双人和双 AI 对局。默认红方由玩家控制，蓝方由困难 AI 控制，红方先手。

## Windows 安装

从 [Releases](https://github.com/Cicero-248/Einstein-Dice-Chess/releases/latest) 下载 Windows x64 安装程序。安装包内含运行库，无需另装 Qt 或编译器。安装程序未进行代码签名，可用 PowerShell 的 Get-FileHash 命令对照同一版本的 SHA256SUMS.txt。

点击“下一步”进入安装位置页面，选择“浏览”或直接输入路径。默认安装到 %LOCALAPPDATA%\Programs\EinsteinDiceChess。首次安装请选择当前用户可写的新文件夹或空文件夹。升级时会自动沿用原路径，如需更换位置，请先卸载旧版。桌面快捷方式启动图形版，开始菜单提供图形版和终端版。快捷方式的工作目录是“文档”下的 Einstein Dice Chess 文件夹。可在 Windows 设置的“已安装的应用”中卸载，已有存档会保留。升级或卸载前请关闭游戏。

## 从源码编译与运行

在 Windows 的 MSYS2 UCRT64 环境验证过，使用 GCC 16.2、CMake 4.5、Ninja 和 Qt 6.12。终端版只需要 C++17 编译器、CMake 3.20 或更高版本和构建工具。以下命令在解压后含 CMakeLists.txt 的目录执行，确保相应工具及运行库所在的 bin 目录已加入 PATH。

~~~powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/einstein_cli.exe
~~~

安装 Qt 6 Widgets 后重新配置、编译，运行 ./build/einstein_gui.exe。若缺少 Qt，CMake 自动跳过图形版。仅需终端版时，可在第一条命令末尾加 -DEINSTEIN_BUILD_GUI=OFF -DEINSTEIN_BUILD_BOT=OFF。

## 完成一盘人机对局

- 终端版依次输入 1、1、2，每次回车确认，即可随机布阵、玩家执红。主菜单 7 可自由布阵，按提示的格子顺序输入 1 至 6 的排列。AI 自动布阵。
- 左上角为 (1,1)，先列后行。R、B 分别代表红蓝，点号为空格。输入 ? 查看合法走法，再按“起点列 起点行 终点列 终点行”输入四个整数，如 2 2 3 3，实际以当前局面为准。
- 图形版选择“新游戏”，设置双方、布阵和难度。点击可选棋子，再点击目标格，右键取消。自由布阵时将编号拖至本方起始格，摆满后确认。
- 每回合自动掷骰。同号棋子在场时必须走它，否则可选比点数小和大的最近在场编号。红向右、下或右下走一格，蓝方向相反。落点原有棋子均被吃掉，包括己方。到达对角或吃光对方即胜。
- 终端主菜单 8 或图形版新局、暂停菜单可改难度。简单随机，普通看一步，困难多步搜索。双 AI 共用难度，回车单步，终端输入 a 或图形版按空格自动对战，按 P 暂停。

## 保存、读取和只读复盘

终端玩家回合输入 s 保存，m 暂停回菜单。菜单 2 继续、3 保存、4 按编号读取、5 查看说明、6 退出。存档在启动程序的工作目录，依次命名为 game-1.einstein、game-2.einstein 等。图形版按 S 另存，按 Esc 暂停，从菜单选择文件读取。两版可互读 .einstein 文件。退出前手动保存。读档保留当前骰点，难度沿用本次运行的设置。

1.1.0 版使用 EINSTEIN 3 格式，保存从开局到当前回合的完整历史。存读档均检查初始布阵、红方先手、控制方、骰点和每一步走法。加载失败时原对局保持不变。旧版存档缺少走棋历史，无法直接读取。升级前请先用旧版本完成尚未结束的对局。

在图形版暂停菜单或结算页选择“棋局复盘”，用左右方向键逐手浏览，Home 跳到开局，End 跳到最新一手，Esc 返回。终端版在主菜单选 9。复盘只供查看，不能从历史位置重新落子。终局仅在当前会话中保留，开始新局、成功读档或退出前请先完成复盘。

## 测试与目录

运行 ctest --test-dir build --output-on-failure。基础 6 组测试覆盖类型、棋规、AI、对局、存档和终端。安装 Qt 6 Widgets 与 Test 后增加图形交互测试，安装 JsonCpp 后增加 Bot 协议测试。

src/core 为棋规和搜索，src/app 为对局和存档，src/cli 与 src/gui 为界面，src/bot 为 Botzone 入口。tests 为测试源码，cmake 为构建脚本。可用 cmake --build build --target bot_submission 生成 build/EinsteinBot.cpp，本地编译 Bot 需要 JsonCpp。

## 生成 Windows 安装包

构建 Release 后，在项目根目录使用 PowerShell 7 运行 ./cmake/BuildInstaller.ps1。需在 PATH 中提供 MSYS2 UCRT64 的 qmake6、objdump 与 NSIS 3 的 makensis。构建结果和 SHA-256 校验文件位于 build 目录。

## 第三方组件

Windows 版动态链接 Qt 6 Core、Gui、Widgets 和 Windows 平台插件。Qt 采用 LGPL v3，允许替换兼容的动态库。安装目录的 licenses 文件夹包含 Qt、GCC 运行库及相关组件的许可文本。Qt 源码见 [Qt 版本归档](https://download.qt.io/archive/qt/)，运行库的构建配方和源文件地址见 [MSYS2 MINGW-packages](https://github.com/msys2/MINGW-packages)。
