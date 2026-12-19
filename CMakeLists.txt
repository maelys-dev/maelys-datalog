cmake_minimum_required(VERSION 3.16)
project(maelys_datalog VERSION 0.1.0 LANGUAGES C)

include(GNUInstallDirs)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION"
     MAELYS_DATALOG_RELEASE_VERSION
     LIMIT_COUNT 1)
message(STATUS "Maelys Datalog release: ${MAELYS_DATALOG_RELEASE_VERSION}")

set(CMAKE_C_STANDARD 11)

# Release artifacts retain DWARF, but never embed temporary checkout/build paths.
# Opt-in so local development keeps its normal debugger source locations.
option(MAELYS_DATALOG_REPRODUCIBLE_PATHS "Map source/build paths in native artifacts" OFF)
if(MAELYS_DATALOG_REPRODUCIBLE_PATHS)
    include(CheckCCompilerFlag)
    check_c_compiler_flag("-ffile-prefix-map=/maelys-probe=." MAELYS_HAS_FILE_PREFIX_MAP)
    if(NOT MAELYS_HAS_FILE_PREFIX_MAP)
        message(FATAL_ERROR "Reproducible native builds require -ffile-prefix-map")
    endif()
    # Clang may canonicalize /var to /private/var on macOS. Map both spellings.
    # The build mapping follows the source mapping for builds inside the source.
    foreach(kind SOURCE BINARY)
        get_filename_component(real_path "${CMAKE_CURRENT_${kind}_DIR}" REALPATH)
        if(kind STREQUAL "SOURCE")
            set(mapped_path "/maelys-datalog")
        else()
            set(mapped_path "/maelys-datalog-build")
        endif()
        add_compile_options("-ffile-prefix-map=${CMAKE_CURRENT_${kind}_DIR}=${mapped_path}"
                            "-ffile-prefix-map=${real_path}=${mapped_path}")
    endforeach()
endif()

# Shared with every Make build; private modules are linked by their consumer.
file(STRINGS build-support/core-sources.txt ENGINE_SRCS)
file(STRINGS build-support/native-sources.txt NATIVE_SRCS)
file(STRINGS build-support/standard-sources.txt STANDARD_SRCS)
add_library(maelys_datalog_standard_filters OBJECT ${STANDARD_SRCS})
target_include_directories(maelys_datalog_standard_filters PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(maelys_datalog_standard_filters PROPERTIES POSITION_INDEPENDENT_CODE ON)
set(COMMON_SRCS ${NATIVE_SRCS} $<TARGET_OBJECTS:maelys_datalog_standard_filters>)

add_library(maelys_datalog STATIC ${ENGINE_SRCS} ${COMMON_SRCS})
target_include_directories(maelys_datalog PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_options(maelys_datalog PRIVATE -Wall -Wextra)

option(MAELYS_DATALOG_PROFILE_LARGE "Build with the LARGE Datalog size profile" OFF)

if(MAELYS_DATALOG_PROFILE_LARGE)
    target_compile_definitions(maelys_datalog PUBLIC MAELYS_DATALOG_PROFILE_LARGE)
endif()

add_library(maelys_datalog_shared SHARED ${ENGINE_SRCS} ${COMMON_SRCS})
target_include_directories(maelys_datalog_shared PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_options(maelys_datalog_shared PRIVATE -Wall -Wextra)

if(MAELYS_DATALOG_PROFILE_LARGE)
    target_compile_definitions(maelys_datalog_shared PUBLIC MAELYS_DATALOG_PROFILE_LARGE)
endif()

if(APPLE)
    set(_maelys_rpath "@loader_path")
else()
    set(_maelys_rpath "$ORIGIN")
endif()

set_target_properties(maelys_datalog_shared PROPERTIES
    BUILD_RPATH "${_maelys_rpath}"
    INSTALL_RPATH "${_maelys_rpath}"
    BUILD_WITH_INSTALL_RPATH TRUE
    MACOSX_RPATH TRUE
    INSTALL_NAME_DIR "@rpath")

# The release archive uses these same install rules, selecting SDK + static.
# Keep shared libraries available to ordinary CMake installs, not native tarballs.
if(APPLE)
    # CMake re-runs ranlib after installing a static archive. Apple ranlib's
    # default index timestamp makes two installs differ at the byte level.
    # Scope deterministic archive metadata to this install rule, not its caller.
    install(CODE [[
        set(_maelys_had_zero_ar_date FALSE)
        if(DEFINED ENV{ZERO_AR_DATE})
            set(_maelys_had_zero_ar_date TRUE)
            set(_maelys_zero_ar_date "$ENV{ZERO_AR_DATE}")
        endif()
        set(ENV{ZERO_AR_DATE} 1)
    ]] COMPONENT sdk-static)
endif()
install(TARGETS maelys_datalog
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT sdk-static)
if(APPLE)
    install(CODE [[
        if(_maelys_had_zero_ar_date)
            set(ENV{ZERO_AR_DATE} "${_maelys_zero_ar_date}")
        else()
            unset(ENV{ZERO_AR_DATE})
        endif()
        unset(_maelys_had_zero_ar_date)
        unset(_maelys_zero_ar_date)
    ]] COMPONENT sdk-static)
endif()
install(TARGETS maelys_datalog_shared
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT sdk-shared
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT sdk-shared)
install(FILES include/maelys/datalog.h include/maelys/datalog_builders.h
    include/maelys/datalog_window.h include/maelys/datalog_inputs.h
    include/maelys/datalog_resources.h include/maelys/datalog_program.h
    include/maelys/datalog_explanations.h include/maelys/datalog_extension.h
    include/maelys/datalog_module.h include/maelys/datalog_frontend.h
    include/maelys/datalog_backend.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/maelys COMPONENT sdk)
# Public installation metadata; the library's existing archive name is preserved.
configure_file(packaging/pkgconfig/maelys-datalog.pc.in
    ${CMAKE_CURRENT_BINARY_DIR}/maelys-datalog.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/maelys-datalog.pc
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig COMPONENT sdk)

install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/maelys-datalog COMPONENT sdk)
install(FILES sdk/conformance/maelys_conformance.h sdk/conformance/README.md
    sdk/conformance/allocation_provider.h sdk/conformance/allocation_provider.c
    DESTINATION ${CMAKE_INSTALL_DATADIR}/maelys-datalog/conformance COMPONENT sdk)
install(FILES vendor/yyjson/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/maelys-datalog/yyjson COMPONENT sdk)
install(FILES sdk/templates/README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/maelys-datalog/templates COMPONENT sdk)
foreach(role frontend backend planner filter)
    set(starter sdk/templates/${role})
    set(destination ${CMAKE_INSTALL_DATADIR}/maelys-datalog/templates/${role})
    install(FILES ${starter}/LICENSE ${starter}/README.md ${starter}/CMakeLists.txt
        DESTINATION ${destination} COMPONENT sdk)
    install(FILES ${starter}/include/extension.h DESTINATION ${destination}/include COMPONENT sdk)
    install(FILES ${starter}/src/extension.c DESTINATION ${destination}/src COMPONENT sdk)
    install(FILES ${starter}/tests/smoke.c DESTINATION ${destination}/tests COMPONENT sdk)
endforeach()

# Archive metadata preserves the existing tarball locations. It is not part
# of a normal prefix installation and contains no second list of headers.
install(FILES LICENSE CHANGELOG.md DESTINATION . COMPONENT release-metadata EXCLUDE_FROM_ALL)
install(FILES vendor/yyjson/LICENSE DESTINATION licenses/yyjson
    COMPONENT release-metadata EXCLUDE_FROM_ALL)

include(CTest)
if(BUILD_TESTING)
    add_executable(example_temporal_quota examples/temporal_quota.c)
    target_compile_options(example_temporal_quota PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(example_temporal_quota PRIVATE maelys_datalog)
    add_test(NAME temporal_quota_consumer_contract COMMAND example_temporal_quota)
    add_executable(test_diagnostic_wording tests/test_maelys_datalog_diagnostic_wording.c)
    target_compile_options(test_diagnostic_wording PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_diagnostic_wording PRIVATE maelys_datalog)
    add_test(NAME diagnostic_wording COMMAND test_diagnostic_wording)

    add_executable(test_stratum_arithmetic_diagnostics tests/test_maelys_datalog_stratum_arithmetic_diagnostics.c)
    target_compile_options(test_stratum_arithmetic_diagnostics PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_stratum_arithmetic_diagnostics PRIVATE maelys_datalog)
    add_test(NAME stratum_arithmetic_diagnostics COMMAND test_stratum_arithmetic_diagnostics)
    add_executable(test_variable_names tests/test_maelys_datalog_variable_names.c)
    target_compile_options(test_variable_names PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_variable_names PRIVATE maelys_datalog)
    add_test(NAME variable_names COMMAND test_variable_names)

    add_executable(test_capacity_diagnostics tests/test_maelys_datalog_capacity_diagnostics.c)
    target_include_directories(test_capacity_diagnostics PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_capacity_diagnostics PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_capacity_diagnostics PRIVATE maelys_datalog)
    add_test(NAME capacity_diagnostics_name_their_budget COMMAND test_capacity_diagnostics)
    find_package(Threads REQUIRED)
    add_executable(test_consumer_introspection tests/test_maelys_datalog_consumer_introspection.c)
    target_compile_options(test_consumer_introspection PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_consumer_introspection PRIVATE maelys_datalog)
    add_test(NAME consumer_introspection COMMAND test_consumer_introspection)
    add_executable(test_input_transactions tests/test_maelys_datalog_input_transactions.c)
    target_compile_options(test_input_transactions PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_input_transactions PRIVATE maelys_datalog)
    add_test(NAME retained_input_transactions COMMAND test_input_transactions)
    add_executable(test_backend_inputs tests/test_maelys_datalog_backend_inputs.c sdk/conformance/input_provider.c)
    target_include_directories(test_backend_inputs PRIVATE sdk/conformance)
    target_compile_options(test_backend_inputs PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_backend_inputs PRIVATE maelys_allocation_guard)
    add_test(NAME backend_input_delivery COMMAND test_backend_inputs)
    add_executable(test_maelys_datalog_public_api
        tests/test_maelys_datalog_public_api.c
        tests/helpers/test_framework.c
        tests/helpers/test_log.c)
    target_include_directories(test_maelys_datalog_public_api PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)
    target_link_libraries(test_maelys_datalog_public_api PRIVATE maelys_datalog)
    add_test(NAME maelys_datalog_public_api COMMAND test_maelys_datalog_public_api)
    add_executable(test_input_edb_alloc tests/test_maelys_datalog_input_edb_alloc.c)
    target_include_directories(test_input_edb_alloc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_input_edb_alloc PRIVATE -UNDEBUG)
    target_link_libraries(test_input_edb_alloc PRIVATE maelys_datalog)
    add_test(NAME input_edb_allocation_contract COMMAND test_input_edb_alloc)
    add_executable(test_input_validation tests/test_maelys_datalog_input_validation.c)
    target_compile_options(test_input_validation PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_input_validation PRIVATE maelys_datalog)
    add_test(NAME input_validation COMMAND test_input_validation)
    # Instrument all engine translation units, not only the public wrapper.
    add_library(maelys_allocation_guard STATIC ${ENGINE_SRCS} ${NATIVE_SRCS} ${STANDARD_SRCS})
    target_include_directories(maelys_allocation_guard PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(maelys_allocation_guard PRIVATE -Wall -Wextra -Werror
        -include ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/allocation_guard.h)
    if(MAELYS_DATALOG_PROFILE_LARGE)
        target_compile_definitions(maelys_allocation_guard PUBLIC MAELYS_DATALOG_PROFILE_LARGE)
    endif()
    if(NOT MAELYS_DATALOG_PROFILE_LARGE)
        add_executable(test_predicate_ceilings bench/predicate-ceilings/contract.c)
        target_include_directories(test_predicate_ceilings PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        target_compile_options(test_predicate_ceilings PRIVATE -Wall -Wextra -Werror)
        target_link_libraries(test_predicate_ceilings PRIVATE maelys_allocation_guard)
        add_test(NAME predicate_ceilings COMMAND test_predicate_ceilings)
    endif()
    add_executable(test_policy_reads tests/test_maelys_datalog_policy_reads.c)
    target_include_directories(test_policy_reads PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_policy_reads PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_policy_reads PRIVATE maelys_allocation_guard)
    add_test(NAME policy_reads_predicate COMMAND test_policy_reads)
    add_executable(test_reads_corpus tests/test_maelys_datalog_corpus.c tests/helpers/test_framework.c tests/helpers/test_log.c)
    target_include_directories(test_reads_corpus PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_reads_corpus PRIVATE maelys_datalog)
    add_test(NAME policy_reads_corpus COMMAND test_reads_corpus)
    set_tests_properties(policy_reads_corpus PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    add_executable(test_rule_name_identity tests/test_maelys_datalog_rule_name_identity.c)
    target_include_directories(test_rule_name_identity PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_rule_name_identity PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_rule_name_identity PRIVATE maelys_datalog)
    add_test(NAME rule_name_identity COMMAND test_rule_name_identity)
    add_executable(test_manifest_reserved_flags tests/test_maelys_datalog_manifest_reserved_flags.c)
    target_include_directories(test_manifest_reserved_flags PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_manifest_reserved_flags PRIVATE maelys_datalog)
    add_test(NAME manifest_reserved_flags COMMAND test_manifest_reserved_flags)
    add_executable(test_course_diagnostics tests/test_maelys_datalog_course_diagnostics.c)
    target_include_directories(test_course_diagnostics PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_course_diagnostics PRIVATE maelys_datalog)
    add_test(NAME course_diagnostics COMMAND test_course_diagnostics)
    add_executable(test_rule_variable_names tests/test_maelys_datalog_rule_variable_names.c)
    target_compile_options(test_rule_variable_names PRIVATE -Wall -Wextra -Werror)
    target_compile_definitions(test_rule_variable_names PRIVATE RULE_NAMES_ALLOCATION_TEST)
    target_link_libraries(test_rule_variable_names PRIVATE maelys_allocation_guard)
    add_test(NAME rule_variable_names COMMAND test_rule_variable_names)
    add_executable(test_program_queries tests/test_maelys_datalog_program_queries.c)
    target_compile_options(test_program_queries PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(test_program_queries PRIVATE maelys_allocation_guard)
    add_test(NAME program_query_introspection COMMAND test_program_queries)
    add_executable(test_backend_allocation tests/test_maelys_datalog_backend_allocation.c sdk/conformance/allocation_provider.c)
    target_include_directories(test_backend_allocation PRIVATE sdk/conformance)
    target_compile_options(test_backend_allocation PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_backend_allocation PRIVATE maelys_allocation_guard)
    add_test(NAME backend_allocation_contract COMMAND test_backend_allocation)
    add_executable(test_allocation_windows tests/test_maelys_datalog_allocation_windows.c sdk/conformance/allocation_provider.c)
    target_include_directories(test_allocation_windows PRIVATE sdk/conformance)
    target_compile_options(test_allocation_windows PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_allocation_windows PRIVATE maelys_allocation_guard)
    add_test(NAME backend_allocation_windows COMMAND test_allocation_windows)
    add_executable(test_count tests/test_maelys_datalog_count.c
        tests/helpers/test_log.c tests/helpers/test_framework.c)
    target_include_directories(test_count PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(test_count PRIVATE maelys_datalog)
    add_test(NAME stratified_count COMMAND test_count)
    add_executable(test_group_window tests/test_maelys_datalog_group_window.c)
    target_compile_options(test_group_window PRIVATE -UNDEBUG)
    target_link_libraries(test_group_window PRIVATE maelys_datalog)
    add_test(NAME multi_fact_window COMMAND test_group_window)
    add_executable(test_group_window_alloc tests/test_maelys_datalog_group_window_alloc.c)
    target_include_directories(test_group_window_alloc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_group_window_alloc PRIVATE -UNDEBUG)
    target_link_libraries(test_group_window_alloc PRIVATE maelys_allocation_guard)
    add_test(NAME multi_fact_window_allocation_contract COMMAND test_group_window_alloc)
    add_executable(test_window_updates tests/test_maelys_datalog_window_updates.c)
    target_compile_options(test_window_updates PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_window_updates PRIVATE maelys_datalog)
    add_test(NAME transactional_window_updates COMMAND test_window_updates)
    add_executable(test_window tests/test_maelys_datalog_window.c)
    target_compile_options(test_window PRIVATE -UNDEBUG)
    target_link_libraries(test_window PRIVATE maelys_datalog)
    add_test(NAME last_n_window COMMAND test_window)
    add_executable(test_window_alloc tests/test_maelys_datalog_window_alloc.c)
    target_include_directories(test_window_alloc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_window_alloc PRIVATE -UNDEBUG)
    target_link_libraries(test_window_alloc PRIVATE maelys_allocation_guard)
    add_test(NAME last_n_window_allocation_contract COMMAND test_window_alloc)
    add_executable(test_hot_path_alloc tests/test_maelys_datalog_hot_path_alloc.c)
    target_include_directories(test_hot_path_alloc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_hot_path_alloc PRIVATE -UNDEBUG)
    target_link_libraries(test_hot_path_alloc PRIVATE maelys_allocation_guard)
    add_test(NAME reference_hot_path_allocation_contract COMMAND test_hot_path_alloc)
    add_test(NAME empty_policy_set_contract COMMAND test_hot_path_alloc --empty-policy-set-contract)
    add_test(NAME caller_owned_policy_liveness COMMAND test_hot_path_alloc --caller-owned-policy-liveness)
    add_executable(test_prepared_explanations tests/test_maelys_datalog_prepared_explanations.c)
    target_include_directories(test_prepared_explanations PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_prepared_explanations PRIVATE -UNDEBUG)
    target_link_libraries(test_prepared_explanations PRIVATE maelys_allocation_guard)
    add_test(NAME prepared_explanation_allocation_contract COMMAND test_prepared_explanations)
    # This white-box test includes the runtime; the archive supplies other units.
    add_executable(test_session_explanations tests/test_maelys_datalog_session_explanations.c)
    target_include_directories(test_session_explanations PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_session_explanations PRIVATE -UNDEBUG)
    target_link_libraries(test_session_explanations PRIVATE maelys_allocation_guard)
    add_test(NAME session_explanation_cache_contract COMMAND test_session_explanations)
    add_executable(test_input_transactions_alloc tests/test_maelys_datalog_input_transactions_alloc.c)
    target_include_directories(test_input_transactions_alloc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_input_transactions_alloc PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_input_transactions_alloc PRIVATE maelys_allocation_guard)
    add_test(NAME retained_input_allocation_contract COMMAND test_input_transactions_alloc)
    add_executable(test_session_resources_alloc tests/test_maelys_datalog_session_resources.c)
    target_include_directories(test_session_resources_alloc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(test_session_resources_alloc PRIVATE RESOURCE_ALLOCATION_TEST)
    target_compile_options(test_session_resources_alloc PRIVATE -UNDEBUG -Wall -Wextra -Werror)
    target_link_libraries(test_session_resources_alloc PRIVATE maelys_allocation_guard)
    add_test(NAME session_resources_allocation_contract COMMAND test_session_resources_alloc)
    add_executable(test_session_recycle tests/test_maelys_datalog_session_recycle.c)
    target_include_directories(test_session_recycle PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_session_recycle PRIVATE -UNDEBUG)
    target_link_libraries(test_session_recycle PRIVATE maelys_allocation_guard Threads::Threads)
    add_test(NAME session_storage_recycling COMMAND test_session_recycle)
    add_executable(test_compact_facts tests/test_maelys_datalog_compact_facts.c)
    target_include_directories(test_compact_facts PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_compact_facts PRIVATE -UNDEBUG)
    target_link_libraries(test_compact_facts PRIVATE maelys_datalog)
    add_test(NAME compact_fact_contract COMMAND test_compact_facts)
    add_executable(test_bounded_sort tests/test_maelys_datalog_sort.c)
    target_include_directories(test_bounded_sort PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(test_bounded_sort PRIVATE -UNDEBUG)
    target_link_libraries(test_bounded_sort PRIVATE maelys_datalog)
    add_test(NAME bounded_sort_contract COMMAND test_bounded_sort)
    add_executable(test_predicate_builders tests/test_maelys_datalog_predicate_builders.c)
    target_compile_options(test_predicate_builders PRIVATE -UNDEBUG)
    target_link_libraries(test_predicate_builders PRIVATE maelys_datalog)
    add_test(NAME predicate_builders COMMAND test_predicate_builders)
    add_executable(test_query_builders tests/test_maelys_datalog_query_builders.c)
    target_compile_options(test_query_builders PRIVATE -UNDEBUG)
    target_link_libraries(test_query_builders PRIVATE maelys_datalog)
    add_test(NAME query_builders COMMAND test_query_builders)
    # Keep the C-only CMake toolchain contract. make check and the installed
    # SDK gate additionally exercise the C++17 header surface.
    add_test(NAME c11_fact_builder_compilation
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_c11_fact_builders.sh
            ${CMAKE_C_COMPILER} --c-only)
    add_library(example_filter_module STATIC sdk/examples/filter/src/extension.c)
    target_include_directories(example_filter_module PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    add_library(example_compiler_modules STATIC sdk/examples/frontend/src/extension.c sdk/examples/backend/src/extension.c)
    target_include_directories(example_compiler_modules PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(example_compiler_modules PRIVATE -Wall -Wextra -Werror)
    foreach(linkage IN ITEMS static shared)
        add_executable(test_session_resources_${linkage} tests/test_maelys_datalog_session_resources.c)
        target_compile_options(test_session_resources_${linkage} PRIVATE -UNDEBUG -Wall -Wextra -Werror)
        if(linkage STREQUAL "static")
            target_link_libraries(test_session_resources_${linkage} PRIVATE maelys_datalog)
        else()
            target_link_libraries(test_session_resources_${linkage} PRIVATE maelys_datalog_shared)
        endif()
        add_test(NAME session_resources_${linkage} COMMAND test_session_resources_${linkage})
        add_executable(test_backend_transaction_${linkage} tests/test_maelys_datalog_backend_transaction.c)
        target_compile_options(test_backend_transaction_${linkage} PRIVATE -Wall -Wextra -Werror)
        if(linkage STREQUAL "static")
            target_link_libraries(test_backend_transaction_${linkage} PRIVATE maelys_datalog)
        else()
            target_link_libraries(test_backend_transaction_${linkage} PRIVATE maelys_datalog_shared)
        endif()
        add_test(NAME backend_transaction_${linkage} COMMAND test_backend_transaction_${linkage})
        add_executable(test_modules_${linkage} tests/test_maelys_datalog_modules.c)
        target_link_libraries(test_modules_${linkage} PRIVATE Threads::Threads)
        if(linkage STREQUAL "static")
            target_link_libraries(test_modules_${linkage} PRIVATE example_filter_module maelys_datalog)
        else()
            target_link_libraries(test_modules_${linkage} PRIVATE example_filter_module maelys_datalog_shared)
        endif()
        add_test(NAME modules_${linkage} COMMAND test_modules_${linkage})
        add_executable(test_compiler_${linkage} tests/test_maelys_datalog_compiler.c)
        if(linkage STREQUAL "static")
            target_link_libraries(test_compiler_${linkage} PRIVATE example_compiler_modules maelys_datalog)
        else()
            target_link_libraries(test_compiler_${linkage} PRIVATE example_compiler_modules maelys_datalog_shared)
        endif()
        add_test(NAME compiler_${linkage} COMMAND test_compiler_${linkage})
        add_executable(test_context_${linkage} tests/test_maelys_datalog_context.c)
        target_link_libraries(test_context_${linkage} PRIVATE example_compiler_modules Threads::Threads)
        if(linkage STREQUAL "static")
            target_link_libraries(test_context_${linkage} PRIVATE maelys_datalog)
        else()
            target_link_libraries(test_context_${linkage} PRIVATE maelys_datalog_shared)
        endif()
        add_test(NAME context_${linkage} COMMAND test_context_${linkage})
        add_test(NAME unknown_backend_capability_${linkage}
            COMMAND test_context_${linkage} --unknown-backend-capability)
        add_executable(test_pipeline_${linkage} tests/test_maelys_datalog_pipeline.c)
        target_include_directories(test_pipeline_${linkage} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
        if(linkage STREQUAL "static")
            target_link_libraries(test_pipeline_${linkage} PRIVATE example_compiler_modules maelys_datalog)
        else()
            target_link_libraries(test_pipeline_${linkage} PRIVATE example_compiler_modules maelys_datalog_shared)
        endif()
        add_test(NAME pipeline_${linkage} COMMAND test_pipeline_${linkage})
    endforeach()
endif()

option(MAELYS_DATALOG_BUILD_EXAMPLES "Build example domains" OFF)

if(MAELYS_DATALOG_BUILD_EXAMPLES)
    add_library(maelys_datalog_examples STATIC
        tests/fixtures/domains/maelys_datalog_example_domains.c)
    target_include_directories(maelys_datalog_examples PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)
    target_link_libraries(maelys_datalog_examples maelys_datalog)
endif()
