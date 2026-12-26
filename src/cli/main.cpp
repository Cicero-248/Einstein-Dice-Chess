#include "Cli.h"

#include <charconv>
#include <iostream>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <conio.h>
#include <windows.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

namespace {

bool interactiveInput() {
#ifdef _WIN32
    DWORD mode;
    return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

// 只有双机观战时查询键盘，不能阻塞 AI，也不能提前读掉脚本里的菜单选项。
bool pauseKeyPressed() {
#ifdef _WIN32
    if (!_kbhit()) {
        return false;
    }
    const int key = _getch();
    if (key == 0 || key == 224) {
        _getch();  // 跳过方向键等扩展键的第二个字节。
        return false;
    }
    return key == 'p' || key == 'P' || key == 'm' || key == 'M';
#else
    // 终端保留默认的按行输入模式，回车后才会有一行可读。
    pollfd input{STDIN_FILENO, POLLIN, 0};
    if (poll(&input, 1, 0) <= 0) {
        return false;
    }
    std::string line;
    if (!std::getline(std::cin, line)) {
        return true;
    }
    return line == "p" || line == "P" || line == "m" || line == "M";
#endif
}

int runCli(int argc, char* argv[]) {
    // 正常启动使用随机种子。答辩时可指定种子，重现同一局棋。
    std::optional<unsigned> seed;
    if (argc == 3 && std::string_view(argv[1]) == "--seed") {
        const std::string_view text = argv[2];
        unsigned value = 0;
        const char* end = text.data() + text.size();
        const auto result = std::from_chars(text.data(), end, value);
        if (result.ec == std::errc{} && result.ptr == end) {
            seed = value;
        }
    }
    if (argc != 1 && !seed) {
        std::cout << "用法  einstein_cli [--seed 非负整数]\n";
        return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 1;
    }

    einstein::Game game = seed ? einstein::Game(*seed) : einstein::Game();
    einstein::Cli cli(game, std::cin, std::cout, ".",
                      interactiveInput() ? pauseKeyPressed : nullptr);
    cli.run();
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // 仅在直接连接 Windows 终端时切换输出编码，退出前恢复。
    DWORD mode;
    const bool console = GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
    const UINT previous = GetConsoleOutputCP();
    if (console) {
        SetConsoleOutputCP(CP_UTF8);
    }
#endif
    const int result = runCli(argc, argv);
#ifdef _WIN32
    if (console) {
        std::cout.flush();
        SetConsoleOutputCP(previous);
    }
#endif
    return result;
}
