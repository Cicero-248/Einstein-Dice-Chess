# 静态库与 Botzone 单文件共用。头文件按依赖顺序列在实现之前。
set(EINSTEIN_CORE_SOURCES
    src/core/Types.h
    src/core/Rules.h
    src/core/MoveTables.h
    src/core/SearchBoard.h
    src/core/Evaluation.h
    src/core/Endgame.h
    src/core/AI.h
    src/core/Rules.cpp
    src/core/Evaluation.cpp
    src/core/Endgame.cpp
    src/core/AI.cpp
)
