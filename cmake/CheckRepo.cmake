cmake_minimum_required(VERSION 3.25)

# repo_rules. Each failure line names the rule and the fix.
# string(JSON) sets ERROR_VARIABLE to NOTFOUND on success.

function(cimplenote_json_failed err out_failed)
    if(err STREQUAL "" OR err STREQUAL "NOTFOUND")
        set("${out_failed}" 0 PARENT_SCOPE)
    else()
        set("${out_failed}" 1 PARENT_SCOPE)
    endif()
endfunction()

function(cimplenote_word_count path out_count)
    if(NOT EXISTS "${path}")
        set("${out_count}" "-1" PARENT_SCOPE)
        return()
    endif()
    file(READ "${path}" text)
    string(ASCII 12 formfeed)
    string(ASCII 11 vtab)
    string(REPLACE ";" "<SEMI>" text "${text}")
    string(REPLACE "${formfeed}" " " text "${text}")
    string(REPLACE "${vtab}" " " text "${text}")
    string(REGEX MATCHALL "[^ \t\r\n]+" words "${text}")
    list(LENGTH words count)
    set("${out_count}" "${count}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_word_count root out_fails)
    set(fails "")
    set(agents "${root}/AGENTS.md")
    if(NOT EXISTS "${agents}")
        set(fails "FAIL rule=agents_word_count path=AGENTS.md words=missing limit=350 fix=Add AGENTS.md at the repo root with 350 words or fewer.")
        set("${out_fails}" "${fails}" PARENT_SCOPE)
        return()
    endif()
    cimplenote_word_count("${agents}" count)
    if(count GREATER 350)
        set(fails "FAIL rule=agents_word_count path=AGENTS.md words=${count} limit=350 fix=Shorten AGENTS.md to 350 words or fewer.")
    endif()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_agents_lines path section out_lines)
    file(STRINGS "${path}" lines)
    set(current "")
    set(picked "")
    foreach(line IN LISTS lines)
        if(line MATCHES "^# Map$")
            set(current "map")
        elseif(line MATCHES "^# Commands$")
            set(current "commands")
        elseif(line MATCHES "^# ")
            set(current "other")
        elseif(current STREQUAL section AND NOT line STREQUAL "")
            list(APPEND picked "${line}")
        endif()
    endforeach()
    set("${out_lines}" "${picked}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_map root out_fails)
    set(fails "")
    set(agents "${root}/AGENTS.md")
    if(NOT EXISTS "${agents}")
        set("${out_fails}" "FAIL rule=map_path path=AGENTS.md fix=Add AGENTS.md with a Map section of existing paths." PARENT_SCOPE)
        return()
    endif()
    cimplenote_agents_lines("${agents}" "map" map_lines)
    foreach(line IN LISTS map_lines)
        string(REGEX MATCH "[^ \t]+$" token "${line}")
        if(token STREQUAL "")
            continue()
        endif()
        if(NOT EXISTS "${root}/${token}")
            list(APPEND fails "FAIL rule=map_path path=${token} fix=Remove ${token} from the AGENTS.md Map section or create that path.")
        endif()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_load_presets root out_json out_err)
    set(path "${root}/CMakePresets.json")
    if(NOT EXISTS "${path}")
        set("${out_json}" "" PARENT_SCOPE)
        set("${out_err}" "missing" PARENT_SCOPE)
        return()
    endif()
    file(READ "${path}" json)
    string(JSON version ERROR_VARIABLE err GET "${json}" version)
    cimplenote_json_failed("${err}" failed)
    if(failed)
        set("${out_json}" "" PARENT_SCOPE)
        set("${out_err}" "${err}" PARENT_SCOPE)
        return()
    endif()
    set("${out_json}" "${json}" PARENT_SCOPE)
    set("${out_err}" "" PARENT_SCOPE)
endfunction()

function(cimplenote_walk_presets json out_names out_fails)
    set(names "")
    set(fails "")
    foreach(array IN ITEMS configurePresets buildPresets testPresets workflowPresets)
        string(JSON count ERROR_VARIABLE count_err LENGTH "${json}" "${array}")
        cimplenote_json_failed("${count_err}" count_failed)
        if(count_failed)
            continue()
        endif()
        if(count LESS 1)
            continue()
        endif()
        math(EXPR last "${count} - 1")
        foreach(i RANGE 0 ${last})
            string(JSON name ERROR_VARIABLE name_err GET "${json}" "${array}" ${i} name)
            cimplenote_json_failed("${name_err}" name_failed)
            if(name_failed)
                list(APPEND fails "FAIL rule=preset_name path=CMakePresets.json index=${i} fix=Give every preset in ${array} a name.")
                continue()
            endif()
            list(APPEND names "${name}")
            set(gen "")
            string(JSON gen ERROR_VARIABLE gen_err GET "${json}" "${array}" ${i} generator)
            cimplenote_json_failed("${gen_err}" gen_failed)
            if(NOT gen_failed)
                string(TOLOWER "${gen}" gen_lower)
                string(FIND "${gen_lower}" "ninja" ninja_at)
                if(NOT ninja_at EQUAL -1)
                    list(APPEND fails "FAIL rule=no_ninja preset=${name} generator=${gen} fix=Set preset ${name} generator to Unix Makefiles or Visual Studio 17 2022.")
                endif()
            endif()
            set(cache_gen "")
            string(JSON cache_gen ERROR_VARIABLE cache_err GET "${json}" "${array}" ${i} cacheVariables CMAKE_GENERATOR)
            cimplenote_json_failed("${cache_err}" cache_failed)
            if(NOT cache_failed)
                string(TOLOWER "${cache_gen}" cache_lower)
                string(FIND "${cache_lower}" "ninja" cache_at)
                if(NOT cache_at EQUAL -1)
                    list(APPEND fails "FAIL rule=no_ninja preset=${name} generator=${cache_gen} fix=Set preset ${name} generator to Unix Makefiles or Visual Studio 17 2022.")
                endif()
            endif()
        endforeach()
    endforeach()
    set("${out_names}" "${names}" PARENT_SCOPE)
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_presets root out_fails)
    set(fails "")
    cimplenote_load_presets("${root}" json err)
    if(NOT err STREQUAL "")
        set("${out_fails}" "FAIL rule=preset_name path=CMakePresets.json fix=Make CMakePresets.json a valid presets file." PARENT_SCOPE)
        return()
    endif()
    cimplenote_walk_presets("${json}" names walk_fails)
    set(agents "${root}/AGENTS.md")
    if(NOT EXISTS "${agents}")
        set("${out_fails}" "FAIL rule=preset_name path=AGENTS.md fix=Name presets in the AGENTS.md Commands section." PARENT_SCOPE)
        return()
    endif()
    cimplenote_agents_lines("${agents}" "commands" cmd_lines)
    set(named "")
    foreach(line IN LISTS cmd_lines)
        if(line MATCHES "^os:[ \t]+(.+)$")
            string(REGEX MATCHALL "[^ \t]+" bits "${CMAKE_MATCH_1}")
            list(APPEND named ${bits})
        endif()
        if(line MATCHES "--preset[ \t]+([^ \t]+)")
            if(NOT CMAKE_MATCH_1 STREQUAL "<os>")
                list(APPEND named "${CMAKE_MATCH_1}")
            endif()
        endif()
    endforeach()
    foreach(preset IN LISTS named)
        if(NOT preset IN_LIST names)
            list(APPEND fails "FAIL rule=preset_name preset=${preset} fix=Add ${preset} to CMakePresets.json or remove it from the AGENTS.md Commands section.")
        endif()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_ninja root out_fails)
    cimplenote_load_presets("${root}" json err)
    if(NOT err STREQUAL "")
        set("${out_fails}" "FAIL rule=no_ninja path=CMakePresets.json fix=Make CMakePresets.json a valid presets file." PARENT_SCOPE)
        return()
    endif()
    cimplenote_walk_presets("${json}" names walk_fails)
    set(fails "")
    foreach(line IN LISTS walk_fails)
        if(line MATCHES "rule=no_ninja")
            list(APPEND fails "${line}")
        endif()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_git_paths root out_paths out_err)
    execute_process(
        COMMAND git -C "${root}" -c core.quotepath=false ls-files --cached --others --exclude-standard
        OUTPUT_VARIABLE listed
        ERROR_VARIABLE git_err
        RESULT_VARIABLE git_rc
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT git_rc EQUAL 0)
        set("${out_paths}" "" PARENT_SCOPE)
        set("${out_err}" "${git_err}" PARENT_SCOPE)
        return()
    endif()
    if(listed STREQUAL "")
        set("${out_paths}" "" PARENT_SCOPE)
    else()
        string(REPLACE "\n" ";" listed "${listed}")
        set("${out_paths}" "${listed}" PARENT_SCOPE)
    endif()
    set("${out_err}" "" PARENT_SCOPE)
endfunction()

function(cimplenote_check_root_files root out_fails)
    set(allow
        ".gitignore"
        "AGENTS.md"
        "CMakeLists.txt"
        "CMakePresets.json"
        "LICENSE"
        "README.md"
        "THIRD-PARTY-NOTICES.md")
    cimplenote_git_paths("${root}" paths err)
    if(NOT err STREQUAL "")
        set("${out_fails}" "FAIL rule=root_file path=${root} fix=Fix git ls-files and rerun repo_rules." PARENT_SCOPE)
        return()
    endif()
    set(fails "")
    foreach(path IN LISTS paths)
        if(path MATCHES "/")
            continue()
        endif()
        if(NOT path IN_LIST allow)
            list(APPEND fails "FAIL rule=root_file path=${path} fix=Remove ${path} from the repo root. Allowed root files are AGENTS.md, README.md, LICENSE, THIRD-PARTY-NOTICES.md, CMakeLists.txt, CMakePresets.json, and .gitignore.")
        endif()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_qml root out_fails)
    cimplenote_git_paths("${root}" paths err)
    if(NOT err STREQUAL "")
        set("${out_fails}" "FAIL rule=no_qml path=${root} fix=Fix git ls-files and rerun repo_rules." PARENT_SCOPE)
        return()
    endif()
    set(fails "")
    foreach(path IN LISTS paths)
        if(path MATCHES "\\.qml$")
            list(APPEND fails "FAIL rule=no_qml path=${path} fix=Delete ${path}. Do not add a .qml file.")
        endif()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_widgets root out_fails)
    cimplenote_git_paths("${root}" paths err)
    if(NOT err STREQUAL "")
        set("${out_fails}" "FAIL rule=no_widgets_include path=${root} fix=Fix git ls-files and rerun repo_rules." PARENT_SCOPE)
        return()
    endif()
    set(fails "")
    foreach(path IN LISTS paths)
        if(NOT path MATCHES "^src/(storage|search)/")
            continue()
        endif()
        file(STRINGS "${root}/${path}" lines)
        set(number 0)
        foreach(line IN LISTS lines)
            math(EXPR number "${number} + 1")
            if(line MATCHES "^[ \t]*#[ \t]*include[ \t]*[<\"].*" AND (line MATCHES "QtWidgets" OR line MATCHES "<QWidget"))
                list(APPEND fails "FAIL rule=no_widgets_include path=${path} line=${number} fix=Remove the QtWidgets or QWidget include from ${path}.")
            endif()
        endforeach()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_check_tests root out_fails)
    cimplenote_git_paths("${root}" paths err)
    if(NOT err STREQUAL "")
        set("${out_fails}" "FAIL rule=test_name path=${root} fix=Fix git ls-files and rerun repo_rules." PARENT_SCOPE)
        return()
    endif()
    set(fails "")
    foreach(path IN LISTS paths)
        if(NOT path MATCHES "^tests/.*\\.cpp$")
            continue()
        endif()
        if(NOT path MATCHES "^tests/tst_[A-Za-z0-9][A-Za-z0-9_-]*\\.cpp$")
            list(APPEND fails "FAIL rule=test_name path=${path} fix=Rename ${path} to tests/tst_<area>.cpp.")
        endif()
    endforeach()
    set("${out_fails}" "${fails}" PARENT_SCOPE)
endfunction()

function(cimplenote_run_checks root out_fails)
    cimplenote_check_word_count("${root}" word_fails)
    cimplenote_check_map("${root}" map_fails)
    cimplenote_check_presets("${root}" preset_fails)
    cimplenote_check_root_files("${root}" root_fails)
    cimplenote_check_qml("${root}" qml_fails)
    cimplenote_check_widgets("${root}" widget_fails)
    cimplenote_check_ninja("${root}" ninja_fails)
    cimplenote_check_tests("${root}" test_fails)
    set(all "")
    list(APPEND all ${word_fails} ${map_fails} ${preset_fails} ${root_fails} ${qml_fails} ${widget_fails} ${ninja_fails} ${test_fails})
    set("${out_fails}" "${all}" PARENT_SCOPE)
endfunction()

function(cimplenote_expect_exact fails expected rule)
    if(NOT fails STREQUAL expected)
        message(FATAL_ERROR "selftest FAIL rule=${rule} expected [${expected}] got [${fails}]")
    endif()
    message("selftest PASS rule=${rule} proved=${fails}")
endfunction()

function(cimplenote_expect_clean fails rule)
    if(NOT fails STREQUAL "")
        message(FATAL_ERROR "selftest FAIL rule=${rule} expected pass got [${fails}]")
    endif()
    message("selftest PASS rule=${rule} clean=1")
endfunction()

function(cimplenote_make_fixture batch name out_dir)
    set(dir "${batch}/${name}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(
        COMMAND git init -q -b main
        WORKING_DIRECTORY "${dir}"
        RESULT_VARIABLE rc
        ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "selftest FAIL rule=fixture name=${name} fix=git init failed: ${err}")
    endif()
    set("${out_dir}" "${dir}" PARENT_SCOPE)
endfunction()

function(cimplenote_repeat_words count out_text)
    set(text "")
    foreach(i RANGE 1 ${count})
        string(APPEND text "w ")
    endforeach()
    set("${out_text}" "${text}" PARENT_SCOPE)
endfunction()

function(cimplenote_run_selftest)
    set(base "/tmp")
    if(DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "")
        set(base "$ENV{TMPDIR}")
    elseif(DEFINED ENV{TEMP} AND NOT "$ENV{TEMP}" STREQUAL "")
        set(base "$ENV{TEMP}")
    endif()
    string(RANDOM LENGTH 8 ALPHABET "0123456789abcdef" suffix)
    set(batch "${base}/cimplenote-repo-rules-${suffix}")
    file(REMOVE_RECURSE "${batch}")
    file(MAKE_DIRECTORY "${batch}")
    message("repo_rules selftest begin")

    cimplenote_make_fixture("${batch}" "words-over" dir)
    cimplenote_repeat_words(351 over)
    cimplenote_repeat_words(400 decoy_words)
    file(WRITE "${dir}/AGENTS.md" "${over}")
    file(WRITE "${dir}/README.md" "${decoy_words}")
    cimplenote_check_word_count("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=agents_word_count path=AGENTS.md words=351 limit=350 fix=Shorten AGENTS.md to 350 words or fewer."
        "agents_word_count")

    cimplenote_make_fixture("${batch}" "words-limit" dir)
    cimplenote_repeat_words(350 limit_words)
    file(WRITE "${dir}/AGENTS.md" "${limit_words}")
    file(WRITE "${dir}/README.md" "${decoy_words}")
    cimplenote_check_word_count("${dir}" fails)
    cimplenote_expect_clean("${fails}" "agents_word_count")

    cimplenote_make_fixture("${batch}" "map" dir)
    file(WRITE "${dir}/AGENTS.md" "# Map\n\nUI missing/map-path\n\n# Commands\n\ntool missing/decoy-commands\n\n# Rules\n\nNote missing/decoy-rules\n")
    cimplenote_check_map("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=map_path path=missing/map-path fix=Remove missing/map-path from the AGENTS.md Map section or create that path."
        "map_path")

    cimplenote_make_fixture("${batch}" "preset" dir)
    file(WRITE "${dir}/AGENTS.md" "# Map\n\nUI src/app\n\n# Commands\n\nos: not-a-real-preset\nbuild: cmake --workflow --preset <os>\n\n# Rules\n\nos: decoy-preset-name\n")
    file(WRITE "${dir}/CMakePresets.json" [[{
  "version": 6,
  "configurePresets": [
    {
      "name": "linux-debug",
      "description": "not-a-real-preset",
      "generator": "Unix Makefiles"
    }
  ]
}]])
    cimplenote_check_presets("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=preset_name preset=not-a-real-preset fix=Add not-a-real-preset to CMakePresets.json or remove it from the AGENTS.md Commands section."
        "preset_name")

    cimplenote_make_fixture("${batch}" "root" dir)
    file(WRITE "${dir}/.gitignore" "")
    file(WRITE "${dir}/STRAY.txt" "stray\n")
    file(MAKE_DIRECTORY "${dir}/nested")
    file(WRITE "${dir}/nested/STRAY.txt" "nested\n")
    cimplenote_check_root_files("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=root_file path=STRAY.txt fix=Remove STRAY.txt from the repo root. Allowed root files are AGENTS.md, README.md, LICENSE, THIRD-PARTY-NOTICES.md, CMakeLists.txt, CMakePresets.json, and .gitignore."
        "root_file")

    cimplenote_make_fixture("${batch}" "qml" dir)
    file(MAKE_DIRECTORY "${dir}/ui")
    file(MAKE_DIRECTORY "${dir}/docs")
    file(WRITE "${dir}/ui/Bad.qml" "import QtQuick\n")
    file(WRITE "${dir}/ui/Bad.qml.txt" "not a qml file\n")
    file(WRITE "${dir}/docs/note.md" "mentions ui/Bad.qml and .qml\n")
    cimplenote_check_qml("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=no_qml path=ui/Bad.qml fix=Delete ui/Bad.qml. Do not add a .qml file."
        "no_qml")

    cimplenote_make_fixture("${batch}" "widgets" dir)
    file(MAKE_DIRECTORY "${dir}/src/storage")
    file(MAKE_DIRECTORY "${dir}/src/search")
    file(MAKE_DIRECTORY "${dir}/src/app")
    file(WRITE "${dir}/src/storage/Store.cpp" "#include <QWidget>\n")
    file(WRITE "${dir}/src/search/note.cpp" "// QtWidgets\n// #include <QWidget>\n")
    file(WRITE "${dir}/src/app/Widgety.cpp" "#include <QtWidgets/QWidget>\n")
    cimplenote_check_widgets("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=no_widgets_include path=src/storage/Store.cpp line=1 fix=Remove the QtWidgets or QWidget include from src/storage/Store.cpp."
        "no_widgets_include")

    cimplenote_make_fixture("${batch}" "ninja-bad" dir)
    file(WRITE "${dir}/CMakePresets.json" [[{
  "version": 6,
  "configurePresets": [
    {
      "name": "bad",
      "description": "Unix Makefiles",
      "generator": "Ninja"
    }
  ]
}]])
    cimplenote_check_ninja("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=no_ninja preset=bad generator=Ninja fix=Set preset bad generator to Unix Makefiles or Visual Studio 17 2022."
        "no_ninja")

    cimplenote_make_fixture("${batch}" "ninja-clean" dir)
    file(WRITE "${dir}/CMakePresets.json" [[{
  "version": 6,
  "configurePresets": [
    {
      "name": "ok",
      "description": "Do not use Ninja",
      "generator": "Unix Makefiles"
    }
  ]
}]])
    cimplenote_check_ninja("${dir}" fails)
    cimplenote_expect_clean("${fails}" "no_ninja")

    cimplenote_make_fixture("${batch}" "tests" dir)
    file(MAKE_DIRECTORY "${dir}/tests")
    file(MAKE_DIRECTORY "${dir}/src")
    file(WRITE "${dir}/tests/not_tst.cpp" "int main() { return 0; }\n")
    file(WRITE "${dir}/tests/tst_ok.cpp" "int main() { return 0; }\n")
    file(WRITE "${dir}/src/not_tst.cpp" "int main() { return 0; }\n")
    cimplenote_check_tests("${dir}" fails)
    cimplenote_expect_exact(
        "${fails}"
        "FAIL rule=test_name path=tests/not_tst.cpp fix=Rename tests/not_tst.cpp to tests/tst_<area>.cpp."
        "test_name")

    file(REMOVE_RECURSE "${batch}")
    message("repo_rules selftest end")
endfunction()

if(NOT DEFINED CIMPLENOTE_REPO_ROOT OR CIMPLENOTE_REPO_ROOT STREQUAL "")
    get_filename_component(CIMPLENOTE_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
endif()

cimplenote_run_selftest()
cimplenote_word_count("${CIMPLENOTE_REPO_ROOT}/AGENTS.md" live_words)
message("repo_rules AGENTS.md words=${live_words}")
cimplenote_run_checks("${CIMPLENOTE_REPO_ROOT}" repo_fails)
if(NOT repo_fails STREQUAL "")
    foreach(line IN LISTS repo_fails)
        message("${line}")
    endforeach()
    message(FATAL_ERROR "repo_rules failed")
endif()
message("repo_rules PASS")
