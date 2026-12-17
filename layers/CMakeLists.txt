# ~~~
# Copyright (c) 2014-2026 Valve Corporation
# Copyright (c) 2014-2026 LunarG, Inc.
# Copyright (c) 2023-2026 RasterGrid Kft.
# Copyright (C) 2026 Arm Limited.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
# ~~~

# This variable enables downstream users to customize the CMake targets
# based on the target API variant (e.g. Vulkan SC)
set(LAYER_NAME "VkLayer_khronos_validation")

# vvl_core: everything but the exported entry points, so unit tests can call layer internals directly instead of through a
# driver. Code that must exist once per process (exported entry points, DllMain, operator new/delete replacements) belongs in
# vvl instead.
add_library(vvl_core STATIC)

target_link_libraries(vvl_core PUBLIC
    Vulkan::Headers
    Vulkan::LayerSettings
    Vulkan::SafeStruct
    Vulkan::UtilityHeaders
    SPIRV-Headers::SPIRV-Headers
    SPIRV-Tools-opt
    ${CMAKE_DL_LIBS}
)
target_include_directories(vvl_core SYSTEM PRIVATE external)
target_include_directories(vvl_core PRIVATE . ${API_TYPE})
# Other targets (e.g. tests calling layer internals) see these as system headers: the layer headers are checked with
# vvl_core's own warning settings when vvl_core builds, so other targets' stricter warnings don't apply to them
target_include_directories(vvl_core SYSTEM INTERFACE . ${API_TYPE})

option(USE_CUSTOM_HASH_MAP "Use a custom hashing library that is faster than std::unordered_map and std::unordered_set (default: ON)" ON)

if(DEFINED USE_ROBIN_HOOD_HASHING)
    message(DEPRECATION "USE_ROBIN_HOOD_HASHING has been deprecated. Please use USE_CUSTOM_HASH_MAP option instead.")
    set(USE_CUSTOM_HASH_MAP ${USE_ROBIN_HOOD_HASHING})
endif()

if (USE_CUSTOM_HASH_MAP)
    message(STATUS "Using parallel_hashmap as custom hash maps")
    target_compile_definitions(vvl_core PUBLIC USE_CUSTOM_HASH_MAP)
    # Prefer using a locally installed parallel-hashmap package before using the in-tree sources.
    # This approach supports installation with package managers such as conan
    find_package(phmap CONFIG)
    if (TARGET phmap)
        target_link_libraries(vvl_core PRIVATE phmap)
    else()
        add_subdirectory(external/parallel_hashmap)
    endif()
else()
    message(STATUS "Using STL maps instead of custom hash maps")
endif()

# Using mimalloc on non-Windows OSes currently results in unit test instability with some
# OS version / driver combinations. On 32-bit systems, using mimalloc cause an increase in
# the amount of virtual address space needed, which can also cause stability problems.
if (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
   find_package(mimalloc CONFIG)
   option(USE_MIMALLOC "Use mimalloc, a fast malloc/free replacement library" ${mimalloc_FOUND})
   if (USE_MIMALLOC)
      target_compile_definitions(vvl_core PUBLIC USE_MIMALLOC)
      target_link_libraries(vvl_core PUBLIC mimalloc-static)
   endif()
endif()

target_compile_options(vvl_core PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/wd4100,-Wno-unused-parameter>")

if(${CMAKE_CXX_COMPILER_ID} MATCHES "Clang")
    target_compile_options(vvl_core PRIVATE
        -Wno-sign-conversion
        -Wno-implicit-int-conversion
    )
elseif(MSVC)
    target_compile_options(vvl_core PRIVATE
        /wd4458 # hiding class member
    )
endif()

if(APPLE)
    # Github runners recently updated from Apple Clang 17 to 21
    # This caused issues with the current custom hash solution
    target_compile_options(vvl_core PUBLIC
        -Wno-deprecated-declarations
    )
endif()

option(DEBUG_CAPTURE_KEYBOARD "Every QueueSubmit if F1 is pressed, a DebugCapture function will be called and a custom action can be done (default: OFF)" OFF)
if (DEBUG_CAPTURE_KEYBOARD)
    target_compile_definitions(vvl_core PUBLIC DEBUG_CAPTURE_KEYBOARD)
    if(WIN32)
    else()
        # needed for XQueryKeymap
        find_package(X11 REQUIRED)
        target_link_libraries(vvl_core PRIVATE ${X11_LIBRARIES})
        target_include_directories(vvl_core PRIVATE ${X11_INCLUDE_DIR})

        # needed for xcb_key_symbols_alloc
        find_library(XCB_LIB xcb REQUIRED)
        find_path(XCB_INCLUDE_DIR xcb/xcb.h REQUIRED)
        find_library(XCB_KEYSYMS_LIB xcb-keysyms REQUIRED)
        find_path(XCB_KEYSYMS_INCLUDE_DIR xcb/xcb_keysyms.h REQUIRED)
        target_link_libraries(vvl_core PRIVATE ${XCB_LIB} ${XCB_KEYSYMS_LIB})
        target_include_directories(vvl_core PRIVATE ${XCB_INCLUDE_DIR} ${XCB_KEYSYMS_INCLUDE_DIR})
    endif()
endif()

add_subdirectory(gpuav/spirv)

target_sources(vvl_core PRIVATE
    # Slowest files to compile come first,
    # having them near the end could introduce needless waits
    ${API_TYPE}/generated/dispatch_vector.cpp
    ${API_TYPE}/generated/dispatch_object_init.cpp
    ${API_TYPE}/generated/thread_safety.cpp
    state_tracker/state_tracker.cpp
    thread_tracker/thread_safety_validation.cpp
    sync/sync_access_context.cpp
    sync/sync_access_context.h
    sync/sync_access_flags.h
    sync/sync_access_map.cpp
    sync/sync_access_map.h
    sync/sync_access_state.cpp
    sync/sync_access_state.h
    sync/sync_barrier.cpp
    sync/sync_barrier.h
    sync/sync_command.cpp
    sync/sync_command.h
    sync/sync_command_buffer.cpp
    sync/sync_command_buffer.h
    sync/sync_common.cpp
    sync/sync_common.h
    sync/sync_dynamic_rendering.cpp
    sync/sync_dynamic_rendering.h
    sync/sync_error_messages.cpp
    sync/sync_error_messages.h
    sync/sync_event.cpp
    sync/sync_event.h
    sync/sync_hazard_detection.cpp
    sync/sync_image.cpp
    sync/sync_image.h
    sync/sync_image_encoding.cpp
    sync/sync_image_encoding.h
    sync/sync_queue_command.cpp
    sync/sync_queue_command.h
    sync/sync_render_pass.cpp
    sync/sync_render_pass.h
    sync/sync_reporting.cpp
    sync/sync_reporting.h
    sync/sync_settings.h
    sync/sync_stats.cpp
    sync/sync_stats.h
    sync/sync_submit.cpp
    sync/sync_submit.h
    sync/sync_validation.cpp
    sync/sync_validation.h
    # Heavy files section end
    # Alphabetic sorting from here
    best_practices/bp_buffer.cpp
    best_practices/bp_cmd_buffer.cpp
    best_practices/bp_cmd_buffer_nv.cpp
    best_practices/bp_constants.h
    best_practices/bp_copy_blit_resolve.cpp
    best_practices/bp_descriptor.cpp
    best_practices/bp_device_memory.cpp
    best_practices/bp_drawdispatch.cpp
    best_practices/bp_framebuffer.cpp
    best_practices/bp_image.cpp
    best_practices/bp_instance_device.cpp
    best_practices/bp_pipeline.cpp
    best_practices/bp_ray_tracing.cpp
    best_practices/bp_render_pass.cpp
    best_practices/bp_state_tracker.cpp
    best_practices/bp_state.h
    best_practices/bp_state.cpp
    best_practices/bp_synchronization.cpp
    best_practices/bp_utils.cpp
    best_practices/bp_utils.h
    best_practices/bp_video.cpp
    best_practices/bp_wsi.cpp
    best_practices/best_practices_validation.h
    chassis/chassis_modification_state.h
    chassis/chassis_manual.cpp
    chassis/dispatch_object_manual.cpp
    chassis/dispatch_object.h
    chassis/validation_object.h
    containers/range.h
    containers/range_map.h
    core_checks/cc_android.cpp
    core_checks/cc_buffer.cpp
    core_checks/cc_buffer_address.h
    core_checks/cc_cmd_buffer_dynamic.cpp
    core_checks/cc_cmd_buffer.cpp
    core_checks/cc_copy_blit_resolve.cpp
    core_checks/core_validation.h
    core_checks/cc_data_graph.cpp
    core_checks/cc_descriptor.cpp
    core_checks/cc_device.cpp
    core_checks/cc_device_memory.cpp
    core_checks/cc_device_generated_commands.cpp
    core_checks/cc_drawdispatch.cpp
    core_checks/cc_external_object.cpp
    core_checks/cc_image.cpp
    core_checks/cc_image_layout.cpp
    core_checks/cc_pipeline_compute.cpp
    core_checks/cc_pipeline_graphics.cpp
    core_checks/cc_pipeline_ray_tracing.cpp
    core_checks/cc_pipeline.cpp
    core_checks/cc_query.cpp
    core_checks/cc_queue.cpp
    core_checks/cc_ray_tracing.cpp
    core_checks/cc_ray_tracing_micromap.cpp
    core_checks/cc_ray_tracing_nv.cpp
    core_checks/cc_render_pass.cpp
    core_checks/cc_spirv.cpp
    core_checks/cc_spirv_cooperative.cpp
    core_checks/cc_shader_interface.cpp
    core_checks/cc_shader_object.cpp
    core_checks/cc_state_tracker.h
    core_checks/cc_state_tracker.cpp
    core_checks/cc_sync_vuid_maps.h
    core_checks/cc_sync_vuid_maps.cpp
    core_checks/cc_synchronization.h
    core_checks/cc_synchronization.cpp
    core_checks/cc_tensor.cpp
    core_checks/cc_video.cpp
    core_checks/cc_vuid_maps.cpp
    core_checks/cc_vuid_maps.h
    core_checks/cc_wsi.cpp
    core_checks/cc_ycbcr.cpp
    drawdispatch/descriptor_validator.cpp
    drawdispatch/descriptor_validator.h
    drawdispatch/drawdispatch_vuids.cpp
    drawdispatch/drawdispatch_vuids.h
    error_message/error_strings.h
    error_message/error_strings.cpp
    error_message/spirv_logging.h
    error_message/spirv_logging.cpp
    error_message/unimplementable_validation.h
    external/vma/vma.h
    external/vma/vma.cpp
    external/shader_abort/shader_abort_message.h
    external/shader_abort/shader_abort_message.cpp
    ${API_TYPE}/generated/best_practices.cpp
    ${API_TYPE}/generated/best_practices_device_methods.h
    ${API_TYPE}/generated/best_practices_instance_methods.h
    ${API_TYPE}/generated/chassis.cpp
    ${API_TYPE}/generated/valid_enum_values.cpp
    ${API_TYPE}/generated/valid_enum_values.h
    ${API_TYPE}/generated/valid_flag_values.cpp
    ${API_TYPE}/generated/command_validation.cpp
    ${API_TYPE}/generated/command_validation.h
    ${API_TYPE}/generated/legacy.cpp
    ${API_TYPE}/generated/legacy.h
    ${API_TYPE}/generated/device_features.cpp
    ${API_TYPE}/generated/device_features.h
    ${API_TYPE}/generated/dynamic_state_helper.cpp
    ${API_TYPE}/generated/dynamic_state_helper.h
    ${API_TYPE}/generated/enum_flag_bits.h
    ${API_TYPE}/generated/feature_not_present.cpp
    ${API_TYPE}/generated/dispatch_object.cpp
    ${API_TYPE}/generated/validation_object_device_methods.h
    ${API_TYPE}/generated/validation_object_instance_methods.h
    ${API_TYPE}/generated/validation_object.cpp
    ${API_TYPE}/generated/object_tracker.cpp
    ${API_TYPE}/generated/object_tracker_device_methods.h
    ${API_TYPE}/generated/object_tracker_instance_methods.h
    ${API_TYPE}/generated/spirv_validation_helper.cpp
    ${API_TYPE}/generated/spirv_validation_helper.h
    ${API_TYPE}/generated/stateless_device_methods.h
    ${API_TYPE}/generated/stateless_instance_methods.h
    ${API_TYPE}/generated/stateless_validation_helper.cpp
    ${API_TYPE}/generated/sync_validation_types.cpp
    ${API_TYPE}/generated/thread_safety_device_defs.h
    ${API_TYPE}/generated/thread_safety_instance_defs.h
    ${API_TYPE}/generated/gpuav_offline_spirv.h
    ${API_TYPE}/generated/extended_flags_helper_generator.h
    ${API_TYPE}/generated/extended_flags_helper_generator.cpp
    gpuav/core/gpuav.h
    gpuav/core/gpuav_features.cpp
    gpuav/core/gpuav_record.cpp
    gpuav/core/gpuav_setup.cpp
    gpuav/core/gpuav_settings.h
    gpuav/core/gpuav_settings.cpp
    gpuav/core/gpuav_validation_pipeline.h
    gpuav/core/gpuav_validation_pipeline.cpp
    gpuav/validation_cmd/gpuav_validation_cmd_common.h
    gpuav/validation_cmd/gpuav_validation_cmd_common.cpp
    gpuav/validation_cmd/gpuav_draw.h
    gpuav/validation_cmd/gpuav_draw.cpp
    gpuav/validation_cmd/gpuav_dispatch.h
    gpuav/validation_cmd/gpuav_dispatch.cpp
    gpuav/validation_cmd/gpuav_ray_tracing.h
    gpuav/validation_cmd/gpuav_ray_tracing.cpp
    gpuav/validation_cmd/gpuav_copy_buffer_to_image.h
    gpuav/validation_cmd/gpuav_copy_buffer_to_image.cpp
    gpuav/validation_cmd/gpuav_copy_memory_indirect.h
    gpuav/validation_cmd/gpuav_copy_memory_indirect.cpp
    gpuav/descriptor_validation/gpuav_descriptor_validation.h
    gpuav/descriptor_validation/gpuav_descriptor_validation.cpp
    gpuav/descriptor_validation/gpuav_descriptor_set.cpp
    gpuav/descriptor_validation/gpuav_descriptor_set.h
    gpuav/debug_printf/debug_printf.cpp
    gpuav/debug_printf/debug_printf.h
    gpuav/syncval/gpuav_syncval.h
    gpuav/syncval/gpuav_syncval.cpp
    gpuav/instrumentation/gpuav_shader_instrumentor.cpp
    gpuav/instrumentation/gpuav_shader_instrumentor.h
    gpuav/instrumentation/gpuav_instrumentation.h
    gpuav/instrumentation/gpuav_instrumentation.cpp
    gpuav/instrumentation/buffer_device_address.cpp
    gpuav/instrumentation/descriptor_checks_buffer.h
    gpuav/instrumentation/descriptor_checks_buffer.cpp
    gpuav/instrumentation/descriptor_checks_classic.h
    gpuav/instrumentation/descriptor_checks_classic.cpp
    gpuav/instrumentation/descriptor_checks_heap.h
    gpuav/instrumentation/descriptor_checks_heap.cpp
    gpuav/instrumentation/expect_assume.cpp
    gpuav/instrumentation/mesh_shading.cpp
    gpuav/instrumentation/post_process_descriptor_indexing.cpp
    gpuav/instrumentation/register_validation.h
    gpuav/instrumentation/sanitizer.cpp
    gpuav/instrumentation/shared_memory_data_race.cpp
    gpuav/instrumentation/trace_ray.cpp
    gpuav/instrumentation/vertex_attribute_fetch_oob.cpp
    gpuav/resources/gpuav_queue_state.h
    gpuav/resources/gpuav_state_trackers.cpp
    gpuav/resources/gpuav_state_trackers.h
    gpuav/resources/gpuav_shader_resources.h
    gpuav/resources/gpuav_vulkan_buffer.h
    gpuav/resources/gpuav_vulkan_buffer.cpp
    gpuav/resources/gpuav_vulkan_objects.h
    gpuav/resources/gpuav_vulkan_objects.cpp
    gpuav/shaders/gpuav_error_buffer.h
    gpuav/shaders/gpuav_error_codes.h
    gpuav/shaders/gpuav_error_header.h
    gpuav/shaders/gpuav_shader_struct_definition.h
    gpuav/shaders/gpuav_shaders_constants.h
    gpuav/shaders/instrumentation/bound_descriptor_sets.h
    gpuav/shaders/instrumentation/buffer_device_address.h
    gpuav/shaders/instrumentation/descriptor_buffer.h
    gpuav/shaders/instrumentation/descriptor_encoding.h
    gpuav/shaders/instrumentation/descriptor_hash_table.h
    gpuav/shaders/instrumentation/descriptor_heap.h
    gpuav/shaders/instrumentation/post_process_descriptor_index.h
    gpuav/shaders/instrumentation/vertex_attribute_fetch_oob.h
    gpuav/shaders/setup/descriptor_encoding_update.h
    gpuav/shaders/validation_cmd/copy_buffer_to_image.h
    gpuav/shaders/validation_cmd/copy_memory_indirect.h
    gpuav/shaders/validation_cmd/push_data.h
    gpuav/shaders/validation_cmd/setup.h
    gpu_dump/gpu_dump.h
    gpu_dump/gpu_dump.cpp
    gpu_dump/gpu_dump_copy_memory_indirect.cpp
    gpu_dump/gpu_dump_descriptor.cpp
    gpu_dump/gpu_dump_descriptor_buffer.cpp
    gpu_dump/gpu_dump_descriptor_heap.cpp
    gpu_dump/gpu_dump_device_generated_commands.cpp
    gpu_dump/gpu_dump_settings.h
    gpu_dump/gpu_dump_state.h
    gpu_dump/gpu_dump_state.cpp
    legacy/legacy_manual.cpp
    legacy/legacy_settings.h
    object_tracker/object_lifetime_validation.cpp
    object_tracker/object_lifetime_validation.h
    state_tracker/bind_point.h
    state_tracker/buffer_state.cpp
    state_tracker/buffer_state.h
    state_tracker/cmd_buffer_state.cpp
    state_tracker/cmd_buffer_state.h
    state_tracker/data_graph_pipeline_session_state.cpp
    state_tracker/data_graph_pipeline_session_state.h
    state_tracker/descriptor_hashing.cpp
    state_tracker/descriptor_hashing.h
    state_tracker/descriptor_mode.h
    state_tracker/descriptor_set_layouts.cpp
    state_tracker/descriptor_set_layouts.h
    state_tracker/descriptor_sets.cpp
    state_tracker/descriptor_sets.h
    state_tracker/device_generated_commands_state.cpp
    state_tracker/device_generated_commands_state.h
    state_tracker/device_memory_state.cpp
    state_tracker/device_memory_state.h
    state_tracker/device_range_state.h
    state_tracker/device_state.cpp
    state_tracker/device_state.h
    state_tracker/event_state.cpp
    state_tracker/event_state.h
    state_tracker/fence_state.cpp
    state_tracker/fence_state.h
    state_tracker/image_layout_map.cpp
    state_tracker/image_layout_map.h
    state_tracker/image_state.cpp
    state_tracker/image_state.h
    state_tracker/last_bound_state.cpp
    state_tracker/last_bound_state.h
    state_tracker/pipeline_layout_state.cpp
    state_tracker/pipeline_layout_state.h
    state_tracker/pipeline_state.cpp
    state_tracker/pipeline_state.h
    state_tracker/pipeline_library_state.cpp
    state_tracker/pipeline_library_state.h
    state_tracker/push_constant_data.h
    state_tracker/semaphore_state.cpp
    state_tracker/semaphore_state.h
    state_tracker/special_supported.h
    state_tracker/state_object.cpp
    state_tracker/state_object.h
    state_tracker/query_state.cpp
    state_tracker/query_state.h
    state_tracker/tensor_state.cpp
    state_tracker/tensor_state.h
    state_tracker/queue_state.cpp
    state_tracker/queue_state.h
    state_tracker/ray_tracing_state.cpp
    state_tracker/ray_tracing_state.h
    state_tracker/render_pass_state.cpp
    state_tracker/render_pass_state.h
    state_tracker/sampler_state.cpp
    state_tracker/sampler_state.h
    state_tracker/shader_instruction.cpp
    state_tracker/shader_instruction.h
    state_tracker/shader_module.cpp
    state_tracker/shader_module.h
    state_tracker/shader_object_state.cpp
    state_tracker/shader_object_state.h
    state_tracker/shader_stage_state.cpp
    state_tracker/shader_stage_state.h
    state_tracker/state_tracker.h
    state_tracker/submission_reference.h
    state_tracker/submit_time_tracker.cpp
    state_tracker/submit_time_tracker.h
    state_tracker/subresource_encoding.cpp
    state_tracker/subresource_encoding.h
    state_tracker/surface_type.h
    state_tracker/vertex_index_buffer_state.cpp
    state_tracker/vertex_index_buffer_state.h
    state_tracker/video_session_state.cpp
    state_tracker/video_session_state.h
    state_tracker/wsi_state.cpp
    state_tracker/wsi_state.h
    stateless/sl_buffer.cpp
    stateless/sl_cmd_buffer_dynamic.cpp
    stateless/sl_cmd_buffer.cpp
    stateless/sl_data_graph.cpp
    stateless/sl_descriptor.cpp
    stateless/sl_device_generated_commands.cpp
    stateless/sl_device_memory.cpp
    stateless/sl_drawdispatch.cpp
    stateless/sl_external_object.cpp
    stateless/sl_framebuffer.cpp
    stateless/sl_image.cpp
    stateless/sl_instance_device.cpp
    stateless/sl_pipeline.cpp
    stateless/sl_query.cpp
    stateless/sl_queue.cpp
    stateless/sl_ray_tracing.cpp
    stateless/sl_ray_tracing_micromap.cpp
    stateless/sl_ray_tracing_nv.cpp
    stateless/sl_render_pass.cpp
    stateless/sl_shader_object.cpp
    stateless/sl_spirv.cpp
    stateless/sl_spirv.h
    stateless/sl_synchronization.cpp
    stateless/sl_tensor.cpp
    stateless/sl_utils.cpp
    stateless/sl_vuid_maps.cpp
    stateless/sl_vuid_maps.h
    stateless/sl_wsi.cpp
    stateless/stateless_validation.h
    thread_tracker/thread_safety_validation.h
    utils/descriptor_utils.cpp
    utils/descriptor_utils.h
    utils/shader_utils.cpp
    utils/shader_utils.h
    utils/spirv_tools_utils.cpp
    utils/spirv_tools_utils.h
    layer_options.cpp
    layer_options.h
    layer_options_validation.h
    profiling/profiling.h
    containers/container_utils.h
    containers/custom_containers.h
    containers/limits.h
    containers/small_container.h
    containers/array_range_map.h
    containers/small_range_map.h
    containers/small_vector.h
    containers/span.h
    error_message/logging.h
    error_message/logging.cpp
    error_message/error_location.cpp
    error_message/error_location.h
    error_message/record_object.h
    error_message/log_message_type.h
    external/xxhash.h
    external/inplace_function.h
    ${API_TYPE}/generated/error_location_helper.cpp
    ${API_TYPE}/generated/error_location_helper.h
    ${API_TYPE}/generated/feature_requirements_helper.cpp
    ${API_TYPE}/generated/feature_requirements_helper.h
    ${API_TYPE}/generated/test_icd_helper.h
    ${API_TYPE}/generated/pnext_chain_extraction.cpp
    ${API_TYPE}/generated/pnext_chain_extraction.h
    ${API_TYPE}/generated/vk_function_pointers.cpp
    ${API_TYPE}/generated/vk_function_pointers.h
    ${API_TYPE}/generated/vk_validation_error_messages.cpp
    ${API_TYPE}/generated/vk_validation_error_messages.h
    ${API_TYPE}/generated/vk_layer_dispatch_table.h
    ${API_TYPE}/generated/vk_dispatch_table_helper.h
    ${API_TYPE}/generated/vk_dispatch_table_helper.cpp
    ${API_TYPE}/generated/vk_object_types.h
    ${API_TYPE}/generated/vk_object_types.cpp
    ${API_TYPE}/generated/vk_api_version.h
    ${API_TYPE}/generated/vk_extension_helper.h
    ${API_TYPE}/generated/vk_extension_helper.cpp
    utils/action_command_utils.h
    utils/assert_utils.h
    utils/cast_utils.h
    utils/device_generated_commands_utils.h
    utils/convert_utils.cpp
    utils/convert_utils.h
    utils/dispatch_utils.cpp
    utils/dispatch_utils.h
    utils/file_system_utils.cpp
    utils/file_system_utils.h
    utils/hash_util.h
    utils/hash_util.cpp
    utils/hash_vk_types.h
    utils/image_utils.h
    utils/image_utils.cpp
    utils/image_layout_utils.h
    utils/image_layout_utils.cpp
    utils/lock_utils.h
    utils/math_utils.h
    utils/vk_layer_extension_utils.cpp
    utils/vk_layer_extension_utils.h
    utils/keyboard.cpp
    utils/keyboard.h
    utils/ray_tracing_utils.cpp
    utils/ray_tracing_utils.h
    utils/sync_utils.cpp
    utils/sync_utils.h
    utils/text_utils.cpp
    utils/text_utils.h
    utils/vk_struct_compare.cpp
    utils/vk_struct_compare.h
    utils/vk_api_utils.h
    vk_layer_config.h
    vk_layer_config.cpp
)

get_target_property(LAYER_SOURCES vvl_core SOURCES)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${LAYER_SOURCES})

# Vulkan Layers are typically built as MODULEs, except on iOS where they are SHARED libraries
# From the CMake docs: "A Module Library: a plugin that may not be linked by other targets, but may be dynamically loaded at runtime using dlopen-like functionality."
# This exactly describes a Vulkan layer. In particular, it is a plugin that is dynamically loaded by the Vulkan loader at runtime and is not linked by other targets.
# On WIN32 when installing the layers specifying libraries as MODULE avoids installing the import library (.lib) that would be generated for SHARED libraries.
set(VK_LAYER_TYPE "MODULE")
if (IOS)
    # "Apple's App store rules require dynamic libraries be packaged as Frameworks for iOS.
    # This requirement is not applied for macOS, so all iOS libraries should be packaged as Frameworks moving forward to comply with Apple's policy."
    set(VK_LAYER_TYPE "SHARED")
endif()
add_library(vvl ${VK_LAYER_TYPE})

# The layer library itself: only the entry points the loader looks up by name
target_sources(vvl PRIVATE vvl.cpp)

if(MSVC)
    target_sources(vvl PRIVATE
        types.natvis
        external/parallel_hashmap/natvis/phmap.natvis
        ${LAYER_NAME}.json.in
    )

    set(GPUAV_SHADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/gpuav/shaders")
    file(GLOB_RECURSE GPUAV_SHADERS
        "${GPUAV_SHADERS_DIR}/*.slang"
        "${GPUAV_SHADERS_DIR}/*.vert"
        "${GPUAV_SHADERS_DIR}/*.comp"
        "${GPUAV_SHADERS_DIR}/*.h"
    )
    add_custom_target(Shaders SOURCES ${GPUAV_SHADERS})
    source_group(TREE ${GPUAV_SHADERS_DIR} PREFIX "GPU-AV Shaders" FILES ${GPUAV_SHADERS})
endif()

option(BUILD_SELF_VVL "Setup a VVL build that will be used for self validation" FALSE)
if (BUILD_SELF_VVL)
    target_compile_definitions(vvl_core PUBLIC BUILD_SELF_VVL)
    target_compile_definitions(vvl PUBLIC BUILD_SELF_VVL)
endif()

option(VVL_WORKAROUND_QUALCOMM "Work around Qualcomm driver bugs (default: OFF)" OFF)
if (VVL_WORKAROUND_QUALCOMM)
    target_compile_definitions(vvl_core PRIVATE VVL_WORKAROUND_QUALCOMM)
endif()

set_target_properties(vvl PROPERTIES OUTPUT_NAME ${LAYER_NAME})

if(MSVC)
    target_link_options(vvl PRIVATE /DEF:${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}.def)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        # Nothing links against the layer (the loader finds the exports by name), so skip the import library
        target_link_options(vvl PRIVATE /NOIMPLIB)
    endif()
    target_compile_options(vvl_core PRIVATE /bigobj)
elseif(MINGW)
    target_sources(vvl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}.def)
    target_compile_options(vvl_core PRIVATE -Wa,-mbig-obj)
    set_target_properties(vvl PROPERTIES PREFIX "") # remove the prefix "lib" so the manifest json "library_path" matches
elseif(WIN32)
    # A GNU-frontend clang targeting *-windows-msvc (i.e. clang/clang++, not
    # clang-cl) is detected as neither MSVC nor MINGW, so without this branch it
    # falls through to the ELF --version-script case below, which the Windows
    # linker (lld-link) rejects. Forward the MSVC-style .def through the driver.
    target_link_options(vvl PRIVATE LINKER:/DEF:${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}.def)
elseif(APPLE)

# IOS and APPLE can both be true (FYI)
if(IOS)
    set_target_properties(vvl PROPERTIES
        FRAMEWORK TRUE
        MACOSX_FRAMEWORK_BUNDLE_VERSION "${VulkanHeaders_VERSION}"
        MACOSX_FRAMEWORK_SHORT_VERSION_STRING "${VulkanHeaders_VERSION}"
        MACOSX_FRAMEWORK_IDENTIFIER com.khronos.validation
    )
else()
    set_target_properties(vvl PROPERTIES SUFFIX ".dylib")
endif()
    # Both Apple and IOS
    target_link_options(vvl PRIVATE -exported_symbols_list ${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}.exp)
elseif(ANDROID)
    # Need 16k pages in Android 15
    # When we bump our NDK requirement to r28 we can remove
    # https://developer.android.com/guide/practices/page-sizes#compile-r28
    # https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/9703
    # https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/9170
    target_link_options(vvl PRIVATE "-Wl,-z,max-page-size=16384")

    target_link_options(vvl PRIVATE LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}-android.map)
else()
    target_link_options(vvl PRIVATE LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}.map)
endif()

target_compile_options(vvl PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/wd4100,-Wno-unused-parameter>")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(vvl PRIVATE
        -Wno-sign-conversion
        -Wno-implicit-int-conversion
    )
elseif(MSVC)
    target_compile_options(vvl PRIVATE
        /wd4458 # hiding class member
    )
endif()

target_link_libraries(vvl PRIVATE vvl_core)

if (VVL_ENABLE_TRACY)
    # Rely on FetchContent to get Tracy, it is simple
    # update_deps.py is too chaotic. Quite ok since Tracy is intended as a dev tool
    include(FetchContent)
    FetchContent_Declare(
        tracy
        GIT_REPOSITORY https://github.com/wolfpld/tracy.git
        GIT_TAG master
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE)

    FetchContent_MakeAvailable(tracy)

    target_sources(vvl_core PRIVATE
        profiling/profiling.h
        profiling/profiling.cpp
    )
    target_link_libraries(vvl_core PUBLIC TracyClient)

    target_sources(vvl PRIVATE profiling/profiling_layer.cpp)
endif()

target_include_directories(vvl SYSTEM PRIVATE external)

# Enables the spv::*ToString() helpers in spirv.hpp
target_compile_definitions(vvl_core PRIVATE SPV_ENABLE_UTILITY_CODE)

# Found to significantly cut VVL build time
#
# Note: If using ccache, see the CCACHE_SLOPPINESS note in tests/CMakeLists.txt
target_precompile_headers(vvl_core PRIVATE
    # List stable headers
    <algorithm>
    <array>
    <atomic>
    <cassert>
    <cstdint>
    <cstdio>
    <cstring>
    <deque>
    <functional>
    <future>
    <list>
    <map>
    <memory>
    <mutex>
    <optional>
    <set>
    <shared_mutex>
    <sstream>
    <string>
    <string_view>
    <unordered_map>
    <utility>
    <variant>
    <vector>
    <vulkan/vulkan.h>
    <vulkan/vk_layer.h>
    <vulkan/vk_enum_string_helper.h>
    <vulkan/utility/vk_struct_helper.hpp>
    <vulkan/utility/vk_safe_struct.hpp>
    <spirv/unified1/spirv.hpp>
    containers/custom_containers.h
    # Included by almost all files and costly to parse
    state_tracker/state_tracker.h
    state_tracker/cmd_buffer_state.h
)

if (ANDROID)
    # Required for __android_log_print. Marking as PUBLIC since the tests use __android_log_print as well.
    target_link_libraries(vvl_core PUBLIC log)

    # Required for AHardwareBuffer_describe. Marking as PUBLIC since the tests use AHardwareBuffer_describe as well.
    # Use libnativewindow rather than libandroid, since libandroid pulls in many Android framework libraries
    # which can fail to load in some processes.
    target_link_libraries(vvl_core PUBLIC nativewindow)

    install(TARGETS vvl DESTINATION ${CMAKE_INSTALL_LIBDIR})

    return()
endif()

# There are 2 primary deliverables for the validation layers.
# - The actual library VkLayer_khronos_validation.(dll|so|dylib)
# - The respective json file, VkLayer_khronos_validation.json
# This code generates the appropriate json for both local testing and the installation.
# NOTE: For WIN32 the JSON and dll MUST be placed in the same location, due to Win32 using a relative path for installation.
set(INPUT_FILE "${CMAKE_CURRENT_SOURCE_DIR}/${LAYER_NAME}.json.in")
set(INTERMEDIATE_FILE "${CMAKE_CURRENT_BINARY_DIR}/json/validation.json")
if (BUILD_SELF_VVL)
    set(OUTPUT_FILE_FINAL_NAME "VkLayer_dev_self_validation.json")
    set(JSON_LAYER_NAME "VK_LAYER_DEV_self_validation")
else()
    set(OUTPUT_FILE_FINAL_NAME "${LAYER_NAME}.json")
    set(JSON_LAYER_NAME "VK_LAYER_KHRONOS_validation")
endif()
set(LAYER_INSTALL_DIR ${CMAKE_INSTALL_LIBDIR})
if (WIN32)
    set(LAYER_INSTALL_DIR ${CMAKE_INSTALL_BINDIR}) # WIN32/MINGW expect the dll in the `bin` dir, this matches our WIN32 SDK process
endif()

if (WIN32)
    set(JSON_LIBRARY_PATH ".\\\\${LAYER_NAME}.dll")
elseif(APPLE)
    set(JSON_LIBRARY_PATH "./lib${LAYER_NAME}.dylib")
else()
    set(JSON_LIBRARY_PATH "./lib${LAYER_NAME}.so")
endif()

configure_file(${INPUT_FILE} ${INTERMEDIATE_FILE} @ONLY)

# Validate the manifest against layers_settings_schema.json, writing it with "schema_validated" set to true so Vulkan
# Configurator can skip validating it. Both files come from the Vulkan-Utility-Libraries install, at <prefix>/include/..
get_target_property(VUL_INCLUDE_DIR Vulkan::UtilityHeaders INTERFACE_INCLUDE_DIRECTORIES)
cmake_path(GET VUL_INCLUDE_DIR PARENT_PATH VUL_INSTALL_PREFIX)
set(MANIFEST_VALIDATE_SCRIPT "${VUL_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/vulkan/validate_json_schema.py")
set(MANIFEST_SCHEMA "${VUL_INSTALL_PREFIX}/${CMAKE_INSTALL_DATADIR}/vulkan/layers_settings_schema.json")
# The script only writes the output when it changes: touch it so it is not validated again on the next build
set(VALIDATED_FILE "${CMAKE_CURRENT_BINARY_DIR}/json/validated/validation.json")
add_custom_command(OUTPUT ${VALIDATED_FILE}
    COMMAND Python3::Interpreter "${MANIFEST_VALIDATE_SCRIPT}" "${INTERMEDIATE_FILE}" "${MANIFEST_SCHEMA}"
            --output "${VALIDATED_FILE}"
    COMMAND ${CMAKE_COMMAND} -E touch "${VALIDATED_FILE}"
    DEPENDS ${INTERMEDIATE_FILE} ${MANIFEST_VALIDATE_SCRIPT} ${MANIFEST_SCHEMA}
    COMMENT "Validating ${OUTPUT_FILE_FINAL_NAME} against layers_settings_schema.json"
    VERBATIM
)
add_custom_target(vvl_validated_manifest DEPENDS ${VALIDATED_FILE})

# To support both multi/single configuration generators just copy the json to the correct directory.
# This runs on every build of vvl rather than POST_BUILD, which only runs when vvl relinks and so missed a change to
# the manifest alone. The output can't be a custom command OUTPUT: it depends on the target directory, and OUTPUT
# doesn't accept $<TARGET_FILE_DIR>. copy_if_different keeps this cheap when the manifest didn't change.
add_custom_target(vvl_manifest
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:vvl>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${VALIDATED_FILE} $<TARGET_FILE_DIR:vvl>/${OUTPUT_FILE_FINAL_NAME}
    VERBATIM
)
add_dependencies(vvl_manifest vvl_validated_manifest)
add_dependencies(vvl vvl_manifest)

# Auto generate vk_layer_settings.txt upon setting changes
# Runs every build, the script exits early unless git reports changes. Declaring the checked-in files as
# OUTPUT makes Make regenerate/touch them (git doesn't keep timestamps), failing on read-only source trees.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(vvl_generated_setting_files
    COMMAND Python3::Interpreter "scripts/generate_settings.py"
    WORKING_DIRECTORY ${VVL_SOURCE_DIR}
)
add_dependencies(vvl_core vvl_generated_setting_files)
add_dependencies(vvl_generated_setting_files vvl_validated_manifest)

# For UNIX-based systems, `library_path` should not contain a relative path (indicated by "./") before installing to system directories
# This json isn't used for regular local development, it's used for installation
if (UNIX)
    set(UNIX_VALIDATED_FILE "${CMAKE_CURRENT_BINARY_DIR}/json/validated/unix_install_validation.json")

    if(APPLE)
        set(JSON_LIBRARY_PATH "lib${LAYER_NAME}.dylib")
    else()
        set(JSON_LIBRARY_PATH "lib${LAYER_NAME}.so")
    endif()

    # Only library_path differs from the validated manifest, and the schema allows any string for it, so this manifest
    # is written from the validated one rather than validated again
    add_custom_command(OUTPUT ${UNIX_VALIDATED_FILE}
        COMMAND Python3::Interpreter -c
                "import json, sys; m = json.load(open(sys.argv[1], encoding='utf-8')); m['layer']['library_path'] = sys.argv[3]; open(sys.argv[2], 'w', encoding='utf-8', newline='\\n').write(json.dumps(m, indent=4, ensure_ascii=False) + '\\n')"
                "${VALIDATED_FILE}" "${UNIX_VALIDATED_FILE}" "${JSON_LIBRARY_PATH}"
        DEPENDS ${VALIDATED_FILE}
        VERBATIM
    )
    target_sources(vvl_validated_manifest PRIVATE ${UNIX_VALIDATED_FILE})

    install(FILES ${UNIX_VALIDATED_FILE} DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/vulkan/explicit_layer.d RENAME ${OUTPUT_FILE_FINAL_NAME})
endif()

if (WIN32)
    install(FILES ${VALIDATED_FILE} DESTINATION ${LAYER_INSTALL_DIR} RENAME ${OUTPUT_FILE_FINAL_NAME})
endif()
if (MSVC)
    install(FILES $<TARGET_PDB_FILE:vvl> DESTINATION ${LAYER_INSTALL_DIR} OPTIONAL)
endif()

install(TARGETS vvl DESTINATION ${LAYER_INSTALL_DIR})
