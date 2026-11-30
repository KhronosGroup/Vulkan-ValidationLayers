/* Copyright (c) 2018-2026 The Khronos Group Inc.
 * Copyright (c) 2018-2026 Valve Corporation
 * Copyright (c) 2018-2026 LunarG, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include "external/vma/vma.h"

#include "utils/cast_utils.h"
#include "gpuav/shaders/gpuav_shader_struct_definition.h"

#include <cassert>
#include <cstring>
#include <type_traits>

namespace gpuav {
class Validator;

namespace vko {

class Buffer {
  public:
    explicit Buffer(Validator& gpuav) : gpuav(gpuav) {}

    // Warps VMA calls to simplify error reporting.
    // No error propagation, but if hitting a VMA error, GPU-AV is likely not going to recover anyway.

    template <typename T>
    [[nodiscard]] T* Ptr() {
        return (T*)mapped_ptr;
    }
    void FlushAllocation(VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE) const;
    void InvalidateAllocation(VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE) const;

    [[nodiscard]] VkResult Create(const VkBufferCreateInfo* buffer_create_info,
                                  const VmaAllocationCreateInfo* allocation_create_info);
    void Destroy();

    bool IsDestroyed() const { return buffer == VK_NULL_HANDLE; }
    const VkBuffer& VkHandle() const { return buffer; }
    const VmaAllocation& Allocation() const { return allocation; }
    VkDeviceAddress Address() const { return device_address; }
    VkDeviceSize Size() const { return size; }
    void Clear() const;

  private:
    const Validator& gpuav;
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    // If buffer was not created with VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT then this will not be zero
    VkDeviceAddress device_address = 0;
    VkDeviceSize size = 0;
    void* mapped_ptr = nullptr;
};

// Use BufferRange<Array<T>> for a range holding an array of T:
template <typename T>
struct Array {};

// Use BufferRange<ShaderRuntimeArray<T>> for a shader struct T ending with a runtime array (OpTypeRuntimeArray)
template <typename T>
struct ShaderRuntimeArray {};

namespace internal {
// IsShaderRuntimeArray<T> is true if and only if T is a type of form ShaderRuntimeArray<U>
template <typename T, typename = void>
struct IsShaderRuntimeArray : std::false_type {};
template <typename T>
struct IsShaderRuntimeArray<T, std::void_t<decltype(T::RuntimeArrayTypeByteSize())>> : std::true_type {};

template <typename T>
struct BufferRangeByteSize {
    static_assert(!IsShaderRuntimeArray<T>::value, "T ends with a shader runtime array, use vko::ShaderRuntimeArray<T>");
    static VkDeviceSize Get(VkDeviceSize) { return sizeof(T); }
};
template <typename T>
struct BufferRangeByteSize<Array<T>> {
    static_assert(!IsShaderRuntimeArray<T>::value, "T ends with a shader runtime array, it cannot be an array element");
    static VkDeviceSize Get(VkDeviceSize count) { return count * sizeof(T); }
};
template <typename T>
struct BufferRangeByteSize<ShaderRuntimeArray<T>> {
    static VkDeviceSize Get(VkDeviceSize count) { return T::GetStructSize() + count * T::RuntimeArrayTypeByteSize(); }
};

template <typename T>
struct BufferRangePtrType {
    using Type = T;
};
template <typename T>
struct BufferRangePtrType<Array<T>> {
    using Type = T;
};
template <typename T>
struct BufferRangePtrType<ShaderRuntimeArray<T>> {
    using Type = T;
};
}  // namespace internal

// vko::BufferRange examples
// =========================
//
// A single struct:
// ---------------
//   struct Foo { int x; };     // Shared C++ and GLSL/Slang struct
//   vko::BufferRange<Foo> foo = gpu_resources_manager.GetHostCoherentBufferRange<Foo>();
//   foo.mapped_ptr->x = 42;    // mapped_ptr is a Foo*
//
// Note: (`array_count` is the argument given to the GpuResourcesManager::Get*BufferRange functions):
//
// An array of structs, BufferRange bytesize is: (array_count * sizeof(Foo))
// --------------------
//   vko::BufferRange<vko::Array<Foo>> foos =
//       gpu_resources_manager.GetHostCoherentBufferRange<vko::Array<Foo>>(foo_count);
//   foos.mapped_ptr[i].x = 42;    // mapped_ptr is a Foo*, pointing to the first element
//
// A shader struct ending with a runtime array, declared with the SHADER_STRUCT_* macros:
// --------------------------------------------
//
//   SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(Bar) // Shared C++ and GLSL/Slang struct
//       int count;
//       int pad_;
//       SHADER_STRUCT_RUNTIME_ARRAY(int, array)
//   SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()
//
// BufferRange byte size is: (offsetof `array` member) + array_count * sizeof(int)
//   vko::BufferRange<vko::ShaderRuntimeArray<Bar>> bar =
//       gpu_resources_manager.GetHostCoherentBufferRange<vko::ShaderRuntimeArray<Bar>>(bar_count);
//   bar.mapped_ptr->count = bar_count;    // mapped_ptr is a Bar*
//   bar.mapped_ptr->array()[i] = 42;      // To access runtime array elements
// vko::BufferRange<Bar> and vko::BufferRange<vko::Array<Bar>> do not compile, the runtime array would be ignored in byte_size.
template <typename T>
struct BufferRange {
    // To be able to get the type of objects stored in a vko::Array or vko::ShaderRuntimeArray
    using PtrType = typename internal::BufferRangePtrType<T>::Type;

    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceSize byte_offset = 0;
    VkDeviceSize byte_size = 0;
    PtrType* mapped_ptr = nullptr;
    VkDeviceAddress device_address = 0;
    VmaAllocation vma_alloc = VK_NULL_HANDLE;  // Todo: get rid of this once host cached allocation are removed

    bool Valid() const { return buffer != VK_NULL_HANDLE; }
    VkDescriptorBufferInfo GetDescriptorBufferInfo() const { return {buffer, byte_offset, byte_size}; }
    void Clear() const {
        // Caller is in charge of calling Flush/Invalidate as needed
        assert(mapped_ptr);
        memset(mapped_ptr, 0, static_cast<size_t>(byte_size));
    }

    GpuPointer<PtrType> DeviceAddress() const { return GpuPointer<PtrType>{device_address}; }
};

namespace internal {
void CmdSynchronizedCopyBufferRange(VkCommandBuffer cb, const vko::BufferRange<vko::Array<uint8_t>>& dst,
                                    const vko::BufferRange<vko::Array<uint8_t>>& src);
}

template <typename T>
void CmdSynchronizedCopyBufferRange(VkCommandBuffer cb, const vko::BufferRange<T>& dst, const vko::BufferRange<T>& src) {
    const vko::BufferRange<vko::Array<uint8_t>> byte_dst = vvl_bit_cast<vko::BufferRange<vko::Array<uint8_t>>>(dst);
    const vko::BufferRange<vko::Array<uint8_t>> byte_src = vvl_bit_cast<vko::BufferRange<vko::Array<uint8_t>>>(src);
    internal::CmdSynchronizedCopyBufferRange(cb, byte_dst, byte_src);
}

class GpuResourcesManager;

namespace internal {
bool StagingBufferCanDeviceEverStage(Validator& gpuav);
void StagingBufferCreate(GpuResourcesManager& gpu_resources_manager, VkCommandBuffer cb, VkDeviceSize size,
                         BufferRange<Array<uint8_t>>& host_buffer_range, BufferRange<Array<uint8_t>>& device_buffer_range,
                         VkMemoryPropertyFlags& device_buffer_mem_prop_flags);
void StagingBufferCmdCopyDeviceToHost(VkCommandBuffer cb, const BufferRange<Array<uint8_t>>& host_buffer_range,
                                      const BufferRange<Array<uint8_t>>& device_buffer_range,
                                      VkMemoryPropertyFlags device_buffer_mem_prop_flags);
void StagingBufferInvalidateHostRange(GpuResourcesManager& gpu_resources_manager,
                                      const BufferRange<Array<uint8_t>>& host_buffer_range);
}  // namespace internal

template <typename RangeType>
class StagingBuffer {
  public:
    static bool CanDeviceEverStage(Validator& gpuav) { return internal::StagingBufferCanDeviceEverStage(gpuav); }
    StagingBuffer(GpuResourcesManager& gpu_resources_manager, VkCommandBuffer cb, const RangeType& range, size_t array_count)
        : gpu_resources_manager(gpu_resources_manager) {
        Create(gpu_resources_manager, cb, internal::BufferRangeByteSize<RangeType>::Get(array_count));
    }
    void CmdCopyDeviceToHost(VkCommandBuffer cb) const {
        internal::StagingBufferCmdCopyDeviceToHost(cb, HostByteRange(), DeviceByteRange(), device_buffer_mem_prop_flags);
    }
    void CmdCopyHostToDevice(VkCommandBuffer cb) const;
    const BufferRange<RangeType>& GetBufferRange() const { return device_buffer_range; }
    typename BufferRange<RangeType>::PtrType* GetHostBufferPtr() {
        internal::StagingBufferInvalidateHostRange(gpu_resources_manager, HostByteRange());
        return host_buffer_range.mapped_ptr;
    }

  private:
    void Create(GpuResourcesManager& gpu_resources_manager, VkCommandBuffer cb, VkDeviceSize size) {
        BufferRange<Array<uint8_t>> host_byte_range = {};
        BufferRange<Array<uint8_t>> device_byte_range = {};
        internal::StagingBufferCreate(gpu_resources_manager, cb, size, host_byte_range, device_byte_range,
                                      device_buffer_mem_prop_flags);
        host_buffer_range = vvl_bit_cast<BufferRange<RangeType>>(host_byte_range);
        device_buffer_range = vvl_bit_cast<BufferRange<RangeType>>(device_byte_range);
    }
    BufferRange<Array<uint8_t>> HostByteRange() const { return vvl_bit_cast<BufferRange<Array<uint8_t>>>(host_buffer_range); }
    BufferRange<Array<uint8_t>> DeviceByteRange() const { return vvl_bit_cast<BufferRange<Array<uint8_t>>>(device_buffer_range); }

    BufferRange<RangeType> host_buffer_range = {};
    BufferRange<RangeType> device_buffer_range = {};
    GpuResourcesManager& gpu_resources_manager;
    VkMemoryPropertyFlags device_buffer_mem_prop_flags = {};
};

}  // namespace vko

}  // namespace gpuav
