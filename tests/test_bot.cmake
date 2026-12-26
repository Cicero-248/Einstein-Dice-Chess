# 运行真实的 Bot 可执行程序，比较解析后的 JSON，字段顺序不影响结果。
function(check_bot name input expected)
    set(path "${CMAKE_CURRENT_BINARY_DIR}/bot-${name}.json")
    file(WRITE "${path}" "${input}\n")
    execute_process(COMMAND "${BOT}" INPUT_FILE "${path}"
        OUTPUT_VARIABLE output RESULT_VARIABLE status TIMEOUT 5)
    string(STRIP "${output}" output)
    if(expected STREQUAL "reject")
        if(NOT status STREQUAL "1" OR NOT output STREQUAL "")
            message(FATAL_ERROR "${name} should fail without output, got ${status} ${output}")
        endif()
    else()
        if(NOT status STREQUAL "0" OR output MATCHES "[\r\n]")
            message(FATAL_ERROR "${name} returned ${status} with output ${output}")
        endif()
        string(JSON same EQUAL "${output}" "${expected}")
        if(NOT same)
            message(FATAL_ERROR "${name} expected ${expected}, got ${output}")
        endif()
    endif()
    message(STATUS "Passed ${name}")
endfunction()

check_bot(red_layout
    [=[{"requests":[{"phase":"layout","color":0,"region":[[0,0],[0,1],[0,2],[1,0],[1,1],[2,0]]}],"responses":[]}]=]
    [=[{"response":{"layout":[1,2,3,4,5,6]}}]=])
check_bot(blue_layout
    [=[{"requests":[{"phase":"layout","color":1,"region":[[4,4],[4,3],[4,2],[3,4],[3,3],[2,4]]}],"responses":[]}]=]
    [=[{"response":{"layout":[1,2,3,4,5,6]}}]=])

# 第一个请求是历史布阵。当前红方掷出 4 点，选择 6 号走到右下角获胜。
check_bot(red_goal
    [=[{"requests":[{"phase":"layout","color":0},{"phase":"move","color":0,"dice":4,"board":[[0,0,0,0,0],[0,3,0,0,0],[-3,0,0,0,0],[0,0,0,0,6],[0,0,0,0,0]]}],"responses":[{"code":0}]}]=]
    [=[{"response":{"x0":3,"y0":4,"x1":4,"y1":4}}]=])

# 蓝 2 在第 1 行第 3 列（从 0 开始），向左吃掉最后一枚红棋。
check_bot(blue_capture
    [=[{"requests":[{"phase":"move","color":1,"dice":2,"board":[[0,0,0,0,0],[0,0,5,-2,0],[0,0,0,0,0],[0,0,0,0,0],[0,0,0,0,-6]]}],"responses":[]}]=]
    [=[{"response":{"x0":1,"y0":3,"x1":1,"y1":2}}]=])

# 红 2 主动吃掉己方 1 号，下一回合任意点数都可到角。
check_bot(red_self_capture
    [=[{"requests":[{"phase":"move","color":0,"dice":2,"board":[[0,0,-3,0,0],[0,0,0,0,0],[0,0,2,0,0],[0,0,0,1,0],[0,0,0,0,0]]}],"responses":[]}]=]
    [=[{"response":{"x0":2,"y0":2,"x1":3,"y1":3}}]=])

# 2 点可选红 1 或红 3。推进红 3 后下一手有五个到角点数。
check_bot(red_race
    [=[{"requests":[{"phase":"move","color":0,"dice":2,"board":[[0,0,-4,0,0],[0,0,0,0,0],[0,0,0,0,3],[0,0,0,0,0],[0,0,1,0,0]]}],"responses":[]}]=]
    [=[{"response":{"x0":2,"y0":4,"x1":3,"y1":4}}]=])

# 四手曾走向 (3,2)。加深后应选中唯一必胜着，红 1 斜走到棋盘中心。
check_bot(red_intercept
    [=[{"requests":[{"phase":"move","color":0,"dice":1,"board":[[2,0,0,0,0],[0,1,0,0,-4],[0,0,0,0,0],[0,0,0,0,0],[0,0,0,0,0]]}],"responses":[]}]=]
    [=[{"response":{"x0":1,"y0":1,"x1":2,"y1":2}}]=])

check_bot(bad_json "{" reject)
check_bot(missing_request [=[{"requests":[],"responses":[]}]=] reject)
check_bot(bad_size [=[{"requests":[{"phase":"move","color":1,"dice":1,"board":[[1]]}],"responses":[]}]=] reject)
check_bot(bad_roll
    [=[{"requests":[{"phase":"move","color":0,"dice":7,"board":[[1,0,0,0,0],[0,0,0,0,0],[0,0,0,0,0],[0,0,0,0,0],[0,0,0,0,-1]]}],"responses":[]}]=] reject)
check_bot(duplicate_number
    [=[{"requests":[{"phase":"move","color":0,"dice":1,"board":[[1,1,0,0,0],[0,0,0,0,0],[0,0,0,0,0],[0,0,0,0,0],[0,0,0,0,-1]]}],"responses":[]}]=] reject)
