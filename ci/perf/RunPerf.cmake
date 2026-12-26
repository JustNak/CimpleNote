# Runs tst_perf_startup and tst_perf_editor, parses PERF lines, and
# fail-closes if any required metric is missing or unmeasurable.
#
#   cmake -D CIMPLENOTE_BINARY_DIR=<build> \
#         [-D CIMPLENOTE_ENFORCE_PERF_GATES=ON] \
#         [-D CIMPLENOTE_PERF_WRITE_BASELINE=<path>] \
#         -P ci/perf/RunPerf.cmake
#
# Linux Release builds enforce PLAN.md timing gates. Other hosts and
# Debug/sanitizer builds still require every metric and print the numbers.

cmake_minimum_required(VERSION 3.25)

if(NOT DEFINED CIMPLENOTE_BINARY_DIR OR CIMPLENOTE_BINARY_DIR STREQUAL "")
    if(DEFINED BINARY_DIR AND NOT BINARY_DIR STREQUAL "")
        set(CIMPLENOTE_BINARY_DIR "${BINARY_DIR}")
    endif()
endif()
if(NOT DEFINED CIMPLENOTE_BINARY_DIR OR CIMPLENOTE_BINARY_DIR STREQUAL "")
    message(FATAL_ERROR "CIMPLENOTE_BINARY_DIR is required")
endif()
get_filename_component(CIMPLENOTE_BINARY_DIR "${CIMPLENOTE_BINARY_DIR}" ABSOLUTE)
if(NOT IS_DIRECTORY "${CIMPLENOTE_BINARY_DIR}")
    message(FATAL_ERROR "CIMPLENOTE_BINARY_DIR is not a directory: ${CIMPLENOTE_BINARY_DIR}")
endif()

set(CIMPLENOTE_REQUIRED_METRICS
    "tst_perf_startup|cold_startup|ms"
    "tst_perf_startup|peak_rss|kb"
    "tst_perf_editor|keystroke_p99|ms"
    "tst_perf_editor|open_1mb|ms"
    "tst_perf_editor|open_10mb|ms"
    "tst_perf_editor|open_50mb|ms"
    "tst_perf_editor|scroll_step|ms"
    "tst_perf_editor|peak_rss|kb")

function(cimplenote_find_perf_exe root name out_var)
    set(candidates
        "${root}/tests/${name}"
        "${root}/tests/${name}.exe"
        "${root}/tests/Release/${name}"
        "${root}/tests/Release/${name}.exe"
        "${root}/tests/Debug/${name}"
        "${root}/tests/Debug/${name}.exe"
        "${root}/tests/RelWithDebInfo/${name}.exe")
    foreach(candidate IN LISTS candidates)
        if(EXISTS "${candidate}")
            set("${out_var}" "${candidate}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
    file(GLOB_RECURSE found "${root}/${name}" "${root}/${name}.exe")
    foreach(candidate IN LISTS found)
        if(candidate MATCHES "/CMakeFiles/")
            continue()
        endif()
        if(EXISTS "${candidate}")
            set("${out_var}" "${candidate}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
    set("${out_var}" "" PARENT_SCOPE)
endfunction()

function(cimplenote_cache_entry cache key out_var)
    set("${out_var}" "" PARENT_SCOPE)
    if(NOT EXISTS "${cache}")
        return()
    endif()
    file(STRINGS "${cache}" lines REGEX "^${key}:")
    list(LENGTH lines n)
    if(n LESS 1)
        return()
    endif()
    list(GET lines 0 line)
    string(REGEX REPLACE "^[^:]+:[^:]+=(.*)$" "\\1" value "${line}")
    set("${out_var}" "${value}" PARENT_SCOPE)
endfunction()

function(cimplenote_times_1000 number out_var)
    set("${out_var}" "" PARENT_SCOPE)
    string(STRIP "${number}" number)
    if(NOT number MATCHES "^[0-9]+([.][0-9]+)?$")
        return()
    endif()
    string(REPLACE "." ";" parts "${number}")
    list(GET parts 0 whole)
    list(LENGTH parts nparts)
    set(frac "000")
    if(nparts GREATER 1)
        list(GET parts 1 frac)
    endif()
    string(SUBSTRING "${frac}000" 0 3 frac3)
    math(EXPR scaled "${whole} * 1000 + ${frac3}")
    set("${out_var}" "${scaled}" PARENT_SCOPE)
endfunction()

function(cimplenote_json_escape text out_var)
    string(REPLACE "\\" "\\\\" text "${text}")
    string(REPLACE "\"" "\\\"" text "${text}")
    string(REPLACE "\n" "\\n" text "${text}")
    set("${out_var}" "${text}" PARENT_SCOPE)
endfunction()

cimplenote_find_perf_exe("${CIMPLENOTE_BINARY_DIR}" "tst_perf_startup" CIMPLENOTE_STARTUP_EXE)
cimplenote_find_perf_exe("${CIMPLENOTE_BINARY_DIR}" "tst_perf_editor" CIMPLENOTE_EDITOR_EXE)
if(CIMPLENOTE_STARTUP_EXE STREQUAL "")
    message(FATAL_ERROR "tst_perf_startup was not found under ${CIMPLENOTE_BINARY_DIR}")
endif()
if(CIMPLENOTE_EDITOR_EXE STREQUAL "")
    message(FATAL_ERROR "tst_perf_editor was not found under ${CIMPLENOTE_BINARY_DIR}")
endif()

set(CIMPLENOTE_CACHE "${CIMPLENOTE_BINARY_DIR}/CMakeCache.txt")
cimplenote_cache_entry("${CIMPLENOTE_CACHE}" "CMAKE_BUILD_TYPE" CIMPLENOTE_BUILD_TYPE)
cimplenote_cache_entry("${CIMPLENOTE_CACHE}" "CIMPLENOTE_SANITIZERS" CIMPLENOTE_SANITIZERS_VALUE)

set(CIMPLENOTE_ENFORCE OFF)
if(CIMPLENOTE_ENFORCE_PERF_GATES)
    set(CIMPLENOTE_ENFORCE ON)
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"
        AND CIMPLENOTE_BUILD_TYPE STREQUAL "Release"
        AND NOT CIMPLENOTE_SANITIZERS_VALUE STREQUAL "ON"
        AND NOT CIMPLENOTE_SANITIZERS_VALUE STREQUAL "TRUE"
        AND NOT CIMPLENOTE_SANITIZERS_VALUE STREQUAL "1")
    set(CIMPLENOTE_ENFORCE ON)
endif()

if("$ENV{QT_QPA_PLATFORM}" STREQUAL "")
    set(ENV{QT_QPA_PLATFORM} "offscreen")
endif()

set(CIMPLENOTE_COMBINED "")
foreach(exe IN ITEMS "${CIMPLENOTE_STARTUP_EXE}" "${CIMPLENOTE_EDITOR_EXE}")
    message("RunPerf command ${exe}")
    execute_process(
        COMMAND "${exe}"
        WORKING_DIRECTORY "${CIMPLENOTE_BINARY_DIR}"
        RESULT_VARIABLE exe_rc
        OUTPUT_VARIABLE exe_out
        ERROR_VARIABLE exe_err
        ECHO_OUTPUT_VARIABLE
        ECHO_ERROR_VARIABLE)
    if(NOT exe_rc EQUAL 0)
        message(FATAL_ERROR "${exe} exited ${exe_rc}")
    endif()
    string(APPEND CIMPLENOTE_COMBINED "${exe_out}\n${exe_err}\n")
endforeach()

string(REPLACE "\r\n" "\n" CIMPLENOTE_COMBINED "${CIMPLENOTE_COMBINED}")
string(REPLACE "\n" ";" CIMPLENOTE_LINES "${CIMPLENOTE_COMBINED}")

set(CIMPLENOTE_SEEN_KEYS "")
set(CIMPLENOTE_FAILS "")
foreach(line IN LISTS CIMPLENOTE_LINES)
    if(NOT line MATCHES "^PERF name=([^ ]+) metric=([^ ]+) value=([^ ]+) unit=([^ ]+) sha=([^ \t\r]+)$")
        continue()
    endif()
    set(perf_name "${CMAKE_MATCH_1}")
    set(perf_metric "${CMAKE_MATCH_2}")
    set(perf_value "${CMAKE_MATCH_3}")
    set(perf_unit "${CMAKE_MATCH_4}")
    set(perf_sha "${CMAKE_MATCH_5}")
    set(key "${perf_name}|${perf_metric}")
    string(REPLACE "|" "__" var_key "${key}")
    if(key IN_LIST CIMPLENOTE_SEEN_KEYS)
        list(APPEND CIMPLENOTE_FAILS "FAIL duplicate PERF line ${key}")
        continue()
    endif()
    list(APPEND CIMPLENOTE_SEEN_KEYS "${key}")
    if(perf_sha STREQUAL "" OR perf_sha STREQUAL "unknown")
        list(APPEND CIMPLENOTE_FAILS "FAIL ${key} sha is empty")
    endif()
    cimplenote_times_1000("${perf_value}" scaled)
    if(scaled STREQUAL "" OR scaled LESS_EQUAL 0)
        list(APPEND CIMPLENOTE_FAILS "FAIL ${key} value=${perf_value} is not finite and positive")
    endif()
    set("CIMPLENOTE_VALUE_${var_key}" "${perf_value}")
    set("CIMPLENOTE_UNIT_${var_key}" "${perf_unit}")
    set("CIMPLENOTE_SHA_${var_key}" "${perf_sha}")
    message("RunPerf parsed ${line}")
endforeach()

foreach(spec IN LISTS CIMPLENOTE_REQUIRED_METRICS)
    string(REPLACE "|" ";" spec_parts "${spec}")
    list(GET spec_parts 0 req_name)
    list(GET spec_parts 1 req_metric)
    list(GET spec_parts 2 req_unit)
    set(key "${req_name}|${req_metric}")
    string(REPLACE "|" "__" var_key "${key}")
    if(NOT key IN_LIST CIMPLENOTE_SEEN_KEYS)
        list(APPEND CIMPLENOTE_FAILS "FAIL missing PERF name=${req_name} metric=${req_metric}")
        continue()
    endif()
    set(got_unit "${CIMPLENOTE_UNIT_${var_key}}")
    if(NOT got_unit STREQUAL req_unit)
        list(APPEND CIMPLENOTE_FAILS "FAIL ${key} unit=${got_unit} expected ${req_unit}")
    endif()
endforeach()

set(CIMPLENOTE_GATES
    "tst_perf_startup|cold_startup|150"
    "tst_perf_editor|keystroke_p99|8"
    "tst_perf_editor|open_10mb|300"
    "tst_perf_editor|open_50mb|2000")
if(CIMPLENOTE_ENFORCE)
    message("RunPerf enforcing Linux Release gates")
    foreach(gate IN LISTS CIMPLENOTE_GATES)
        string(REPLACE "|" ";" gate_parts "${gate}")
        list(GET gate_parts 0 gate_name)
        list(GET gate_parts 1 gate_metric)
        list(GET gate_parts 2 gate_limit)
        set(key "${gate_name}|${gate_metric}")
        string(REPLACE "|" "__" var_key "${key}")
        if(NOT key IN_LIST CIMPLENOTE_SEEN_KEYS)
            continue()
        endif()
        set(value "${CIMPLENOTE_VALUE_${var_key}}")
        cimplenote_times_1000("${value}" scaled)
        cimplenote_times_1000("${gate_limit}" limit_scaled)
        if(scaled STREQUAL "" OR scaled LESS_EQUAL 0 OR limit_scaled STREQUAL "")
            list(APPEND CIMPLENOTE_FAILS "FAIL ${key} value=${value} is not finite and positive")
            continue()
        endif()
        if(NOT scaled LESS limit_scaled)
            list(APPEND CIMPLENOTE_FAILS "FAIL ${key} value=${value} ms does not meet gate < ${gate_limit} ms")
        else()
            message("RunPerf gate PASS ${key} value=${value} < ${gate_limit}")
        endif()
    endforeach()
else()
    message("RunPerf timing gates not enforced on this host/build (metrics are still required)")
endif()

if(NOT CIMPLENOTE_FAILS STREQUAL "")
    foreach(fail IN LISTS CIMPLENOTE_FAILS)
        message("${fail}")
    endforeach()
    message(FATAL_ERROR "RunPerf failed")
endif()

if(DEFINED CIMPLENOTE_PERF_WRITE_BASELINE AND NOT CIMPLENOTE_PERF_WRITE_BASELINE STREQUAL "")
    set(baseline_sha "")
    foreach(spec IN LISTS CIMPLENOTE_REQUIRED_METRICS)
        string(REPLACE "|" ";" spec_parts "${spec}")
        list(GET spec_parts 0 req_name)
        list(GET spec_parts 1 req_metric)
        set(key "${req_name}|${req_metric}")
        string(REPLACE "|" "__" var_key "${key}")
        set(baseline_sha "${CIMPLENOTE_SHA_${var_key}}")
        break()
    endforeach()
    cimplenote_json_escape("${baseline_sha}" sha_json)
    cimplenote_json_escape("${CIMPLENOTE_BUILD_TYPE}" type_json)
    set(json "{")
    string(APPEND json "\n  \"format\": \"cimplenote-perf-baseline-v1\",")
    string(APPEND json "\n  \"host\": \"${CMAKE_HOST_SYSTEM_NAME}\",")
    string(APPEND json "\n  \"build_type\": \"${type_json}\",")
    string(APPEND json "\n  \"sanitizers\": false,")
    string(APPEND json "\n  \"sha\": \"${sha_json}\",")
    string(APPEND json "\n  \"gates\": {")
    string(APPEND json "\n    \"cold_startup_ms\": 150,")
    string(APPEND json "\n    \"keystroke_p99_ms\": 8,")
    string(APPEND json "\n    \"open_10mb_ms\": 300,")
    string(APPEND json "\n    \"open_50mb_ms\": 2000")
    string(APPEND json "\n  },")
    string(APPEND json "\n  \"metrics\": [")
    set(first 1)
    foreach(spec IN LISTS CIMPLENOTE_REQUIRED_METRICS)
        string(REPLACE "|" ";" spec_parts "${spec}")
        list(GET spec_parts 0 req_name)
        list(GET spec_parts 1 req_metric)
        list(GET spec_parts 2 req_unit)
        set(key "${req_name}|${req_metric}")
        string(REPLACE "|" "__" var_key "${key}")
        set(value "${CIMPLENOTE_VALUE_${var_key}}")
        if(first)
            set(first 0)
        else()
            string(APPEND json ",")
        endif()
        string(APPEND json "\n    {\"name\": \"${req_name}\", \"metric\": \"${req_metric}\", \"value\": ${value}, \"unit\": \"${req_unit}\"}")
    endforeach()
    string(APPEND json "\n  ]\n}\n")
    file(WRITE "${CIMPLENOTE_PERF_WRITE_BASELINE}" "${json}")
    message("RunPerf wrote baseline ${CIMPLENOTE_PERF_WRITE_BASELINE}")
endif()

message("RunPerf PASS")
