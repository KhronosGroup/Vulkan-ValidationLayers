#!/usr/bin/env python3
#
# Copyright (c) 2016-2026 Valve Corporation
# Copyright (c) 2016-2026 LunarG, Inc.
# Copyright (c) 2016-2026 Google Inc.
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
#
# Compile GLSL to SPIR-V (glslang) and Slang to SPIR-V (slangc).
# slangc is downloaded by update_deps but may be absent; when missing, Slang shaders are
# skipped and gpuav_offline_spirv_slang.cpp is left untouched.

import os
import sys
import glob
import shutil
import subprocess
import struct
import re
import argparse
import common_ci
from concurrent.futures import ThreadPoolExecutor
from collections import namedtuple

SPIRV_MAGIC = 0x07230203
COLUMNS = 10
INDENT = 4

# Structure to hold processed shader data
ShaderData = namedtuple("ShaderData", ["name", "words", "function_offsets", "filename"])

def find_executable(path):
    if shutil.which(path):
        return path
    if sys.platform == 'win32' and not path.endswith('.exe'):
        exe_path = path + '.exe'
        if shutil.which(exe_path):
            return exe_path
    return None

def find_tool(name, user_path, relative_path, external_dirs):
    if user_path:
        paths = [user_path]
    else:
        paths = []
        for external_dir in external_dirs:
            paths.append(os.path.join(external_dir, relative_path))

    for path in paths:
        tool = find_executable(path)
        if tool:
            return tool
        if os.path.isfile(path):
            # when we change how update_deps.py works things can break, so warn users if they are updating and messing this up
            print(f"Warning: {name} at {path} is not executable (re-run update_deps.py or chmod +x it)", file=sys.stderr)
    return None

def identifierize(s):
    # translate invalid chars
    s = re.sub("[^0-9a-zA-Z_]", "_", s)
    # translate leading digits
    return re.sub("^[^a-zA-Z_]+", "_", s)

def shader_name(shader_filename):
    # Derived from the path only, so it is stable even when the shader is not compiled (Slang without slangc)
    head_tail = os.path.split(shader_filename)
    return identifierize(os.path.basename(head_tail[0]) + "_" + head_tail[1])

def compile_shader(include_dir, filename, glslang_validator, slangc, spirv_opt, target_env):
    tmpfile = os.path.basename(filename) + '.tmp'

    env = None
    if filename.endswith('.slang'):
        # -allow-glsl so the headers shared with the GLSL shaders (which spell global constants
        # `const uint` instead of `static const uint`) can be included as is.
        args = [slangc, filename, '-target', 'spirv', '-emit-spirv-directly', '-fvk-use-scalar-layout',
                '-allow-glsl', '-profile', 'glsl_450', '-I', include_dir, '-o', tmpfile]
        # LD_LIBRARY_PATH beats our slangc's RUNPATH:
        # by default when slangc is executed it will try to load its shared libraries from LD_LIBRARY_PATH first
        # => If a library is found in LD_LIBRARY_PATH, then it *itself* may try to load a shared library
        # (spirv opt here), and if not found, execution will fail
        #
        # We always want to link with the libraries we download,
        # so force looking into the downloaded lib/ folder
        env = os.environ.copy()
        slang_lib_dir = os.path.join(os.path.dirname(os.path.abspath(slangc)), '..', 'lib')
        env['LD_LIBRARY_PATH'] = os.pathsep.join(filter(None, [slang_lib_dir, env.get('LD_LIBRARY_PATH')]))
    else:
        args = [glslang_validator]
        if not target_env:
            requires_vulkan_1_2 = ['rgen', 'rint', 'rahit', 'rchit', 'rmiss', 'rcall']
            if filename.split(".")[-1] in requires_vulkan_1_2:
                target_env = "vulkan1.2"
            elif filename.find('instrumentation') != -1:
                target_env = "vulkan1.1" # Otherwise glslang might create BufferBlocks
            else:
                target_env = "vulkan1.0"
        if target_env:
            args += ["--target-env", target_env]
        # functions called by the SPIRV-Tools instrumentation require special options
        if filename.find('instrumentation') != -1:
            args += ["--no-link"]
        else:
            args += ["-V"]
        args += ["-I" + include_dir, "-o", tmpfile, filename]

    try:
        # Capture stderr as well (slangc reports its diagnostics there) so errors show up under the file name
        subprocess.check_output(args, stderr=subprocess.STDOUT, universal_newlines=True, env=env)
    except subprocess.CalledProcessError as e:
       print(f"Error compiling shader {filename}:", file=sys.stderr)
       output = e.output
       if os.name == 'nt':
           # glslang reports "ERROR: file:line: msg", which MSBuild does not parse as a location (so IDEs can't jump to it).
           # Rewrite it to the MSVC "file(line): error : msg" format.
           output = re.sub(r'^(ERROR|WARNING): (.+?):(\d+): ', lambda m: f'{m.group(2)}({m.group(3)}): {m.group(1).lower()} : ',
                           output, flags=re.MULTILINE)
       print(output, file=sys.stderr)
       if os.path.exists(tmpfile):
            os.remove(tmpfile)
       raise Exception(e.output) # Re-raise to propagate the error message

    # invoke spirv-opt
    try:
        args = [spirv_opt, tmpfile, '-o', tmpfile]

        # gpuav_shaders_constants.h adds many constants not needed and it slows down linking time
        args += ['--eliminate-dead-const']
        # Runs some basic optimizations that don't touch CFG for goal of making linking functions smaller (and faster)
        args += ['--eliminate-local-single-block']
        args += ['--eliminate-local-single-store']
        args += ['--vector-dce']
        args += ['--simplify-instructions']
        args += ['--eliminate-dead-code-aggressive']
        args += ['--scalar-block-layout']

        subprocess.check_output(args, universal_newlines=True)
    except subprocess.CalledProcessError as e:
        print(f"Error optimizing {filename} with spirv-opt:", file=sys.stderr)
        print(e.output, file=sys.stderr)
        if os.path.exists(tmpfile):
            os.remove(tmpfile)
        raise Exception(e.output) # Re-raise to propagate the error message

    # read the temp file into a list of SPIR-V words
    words = []
    try:
        with open(tmpfile, "rb") as f:
            data = f.read()
            assert(len(data) and len(data) % 4 == 0)

            # determine endianness
            fmt = ("<" if data[0] == (SPIRV_MAGIC & 0xff) else ">") + "I"
            for i in range(0, len(data), 4):
                words.append(struct.unpack(fmt, data[i:(i + 4)])[0])

            assert(words[0] == SPIRV_MAGIC)
    finally:
        if os.path.exists(tmpfile):
            os.remove(tmpfile)

    return words

def process_shader(shader_filename, include_dir, glslang, slangc, spirv_opt, targetenv):
    words = compile_shader(include_dir, shader_filename, glslang, slangc, spirv_opt, targetenv)

    name = shader_name(shader_filename)

    function_offsets = []
    if "instrumentation" in shader_filename:
        offset = 5  # First 5 words are the header
        while offset < len(words):
            instruction = words[offset]
            length = instruction >> 16
            opcode = instruction & 0xFFFF
            if opcode == 54:  # OpFunction
                function_offsets.append(offset)
            offset += length  # Move to the next instruction

    return ShaderData(name=name, words=words, function_offsets=function_offsets, filename=shader_filename)

def compile_shaders(shaders, include_dir, glslang, slangc, spirv_opt, targetenv, single_thread):
    data = []
    failed = False
    if len(shaders) <= 1 or single_thread:
        for shader in shaders:
            try:
                data.append(process_shader(shader, include_dir, glslang, slangc, spirv_opt, targetenv))
            except Exception:
                failed = True
    else:
        # glslang will take almost 1 second per shader on Windows (likely due to File I/O issues)
        # We multi-thread the list of |shaders| to help speed things up
        with ThreadPoolExecutor() as executor:
            futures = {executor.submit(process_shader, shader, include_dir, glslang, slangc, spirv_opt, targetenv): shader for shader in shaders}
            for future in futures:
                try:
                    data.append(future.result()) # This will raise exceptions if any occurred inside process_shader
                except Exception:
                    failed = True
    return data, failed


# Only write to the file if different, to prevent causing things to recompile again
# (ccache was hiding this latency, but MSVC wasn't)
# Always write LF line endings, .gitattributes checks out generated files with eol=lf
def write_if_changed(path, content):
    data = content.encode('utf-8')
    if os.path.exists(path) and os.path.getsize(path) == len(data):
        with open(path, "rb") as f:
            if f.read() == data:
                return
    with open(path, "wb") as f:
        f.write(data)


def write_source(shader_data_list, output_basename, out_file_dir, file_header):
    source_content = []
    source_content.append(file_header)
    source_content.append('#include "gpuav_offline_spirv.h"\n')
    source_content.append("// To view SPIR-V, copy contents of an array and paste in https://www.khronos.org/spir/visualizer/\n")

    for data in shader_data_list:
        literals = []
        for i in range(0, len(data.words), COLUMNS):
            columns = ["0x%08x" % word for word in data.words[i:(i + COLUMNS)]]
            literals.append(" " * INDENT + ", ".join(columns) + ",")
        literals_str = "\n".join(literals).removesuffix(',')

        source_content.append(f"[[maybe_unused]] const uint32_t {data.name}_size = {len(data.words)};")
        source_content.append(f"[[maybe_unused]] const uint32_t {data.name}[{len(data.words)}] = {{\n{literals_str}}};")

        if data.function_offsets:
            for index, offset in enumerate(data.function_offsets):
                source_content.append(f'[[maybe_unused]] const uint32_t {data.name}_function_{index}_offset = {offset};')
        source_content.append("")

    write_if_changed(os.path.join(out_file_dir, output_basename + '.cpp'), "\n".join(source_content))

# glsl_data goes to the _glsl.cpp, slang_data to the _slang.cpp; the header declares both.
# When slang was not compiled, slang_data carries names only (words=None) and the _slang.cpp is left untouched.
def write_aggregate_files(glsl_data, slang_data, slang_found, apiname, outdir):
    header_content = []

    file_header = f'''// *** THIS FILE IS GENERATED - DO NOT EDIT ***
// See {os.path.basename(__file__)} for modifications

/***************************************************************************
 *
 * Copyright (c) 2021-2026 The Khronos Group Inc.
 * Copyright (c) 2021-2026 Valve Corporation
 * Copyright (c) 2021-2026 LunarG, Inc.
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
 *
 ****************************************************************************/
'''

    header_content.append(file_header)
    header_content.append("#pragma once\n")
    header_content.append("#include <cstdint>\n")
    header_content.append("// We have found having spirv code defined the header can lead to MSVC not recognizing changes\n")

    # Sort for consistent output order
    all_data = sorted(glsl_data + slang_data, key=lambda x: x.name)

    for data in all_data:
        header_content.append(f"extern const uint32_t {data.name}_size;")
        header_content.append(f"extern const uint32_t {data.name}[];")
        if data.function_offsets:
            header_content.append("// These offset match the function in the order they are declared in the GLSL source")
            for index, offset in enumerate(data.function_offsets):
                header_content.append(f'extern const uint32_t {data.name}_function_{index}_offset;')
        header_content.append("") # Add a newline for readability

    if outdir:
      out_file_dir = os.path.join(outdir, f'layers/{apiname}/generated')
    else:
      out_file_dir = common_ci.RepoRelative(f'layers/{apiname}/generated')

    os.makedirs(out_file_dir, exist_ok=True)

    # For the header file, unless you add a new function/file the header is the same
    write_if_changed(os.path.join(out_file_dir, 'gpuav_offline_spirv.h'), "\n".join(header_content))

    write_source(sorted(glsl_data, key=lambda x: x.name), 'gpuav_offline_spirv_glsl', out_file_dir, file_header)
    if slang_found:
        write_source(sorted(slang_data, key=lambda x: x.name), 'gpuav_offline_spirv_slang', out_file_dir, file_header)


def main():
    parser = argparse.ArgumentParser(description='Generate single aggregated spirv header/source for GPU-AV shaders.')
    parser.add_argument('--api',
                        default='vulkan',
                        choices=['vulkan'],
                        help='Specify API name (used for output directory structure)')
    parser.add_argument('--glslang', action='store', type=str, help='Path to glslangValidator to use')
    parser.add_argument('--slang', action='store', type=str, help='Path to slangc to use')
    parser.add_argument('--spirv-opt', action='store', dest='spirv_opt', type=str, help='Path to spirv-opt to use')
    parser.add_argument('--outdir', action='store', type=str, help='Optional path to output directory root')
    parser.add_argument('--targetenv', action='store', type=str, help='Optional --target-env argument passed down to glslangValidator')
    parser.add_argument('--single-thread', action='store_true', help='Run compilation on a single thread (for debugging)')
    args = parser.parse_args()

    glsl_shaders = []
    slang_shaders = []
    shader_type = ['vert', 'tesc', 'tese', 'geom', 'frag', 'comp', 'mesh', 'task', 'rgen', 'rint', 'rahit', 'rchit', 'rmiss', 'rcall']
    try:
        # Shader includes are rooted at layers/, like the C++ ones, e.g. #include "gpuav/shaders/validation_cmd/common.h"
        include_dir = common_ci.RepoRelative('layers')
        validation_cmd_shaders_dir = common_ci.RepoRelative('layers/gpuav/shaders/validation_cmd')
        instrumentation_shaders_dir = common_ci.RepoRelative('layers/gpuav/shaders/instrumentation')
        setup_shaders_dir = common_ci.RepoRelative('layers/gpuav/shaders/setup')

        for dir_path in [validation_cmd_shaders_dir, instrumentation_shaders_dir, setup_shaders_dir]:
             if not os.path.isdir(dir_path):
                 print(f"Warning: Shader directory not found: {dir_path}", file=sys.stderr)
                 continue
             for filename in os.listdir(dir_path):
                extension = filename.split(".")[-1].lower() # Use lower() for case-insensitivity
                if extension in shader_type:
                    glsl_shaders.append(os.path.join(dir_path, filename))
                elif extension == 'slang':
                    slang_shaders.append(os.path.join(dir_path, filename))

    except Exception as e:
         sys.exit(f"Error finding shader directories: {e}")

    if not glsl_shaders and not slang_shaders:
        sys.exit("No shader files found to compile.")

    # update_deps writes a helper.cmake into each deps dir, search them from the most recently updated one
    helpers = []
    for pattern in ['external/**/helper.cmake', 'build/external/**/helper.cmake', 'build-ci/external/**/helper.cmake']:
        helpers += glob.glob(common_ci.RepoRelative(pattern), recursive=True)
    if not helpers:
        print("Warning: Could not automatically determine external tools directory.", file=sys.stderr)
        return
    helpers.sort(key=os.path.getmtime, reverse=True)
    external_dirs = []
    for helper in helpers:
        external_dirs.append(os.path.dirname(helper))

    glslang = find_tool('glslang', args.glslang, 'glslang/build/install/bin/glslang', external_dirs)
    if not glslang:
        print("Cannot find glslang")
        return

    spirv_opt = find_tool('spirv-opt', args.spirv_opt, 'SPIRV-Tools/build/install/bin/spirv-opt', external_dirs)
    if not spirv_opt:
        print("Cannot find spirv-opt")
        return

    # slangc is downloaded (not built) by update_deps and is optional currently (due to not having full cross platform support)
    # It is not tied to a build config, so it can be in a different external folder than glslang
    slangc = find_tool('slangc', args.slang, 'slang/install/bin/slangc', external_dirs)

    print(f"Using glslang: {glslang}")
    print(f"Using spirv-opt: {spirv_opt}")
    if slangc:
        print(f"Using slangc: {slangc}")

    # compile GLSL shaders
    glsl_data, failed = compile_shaders(glsl_shaders, include_dir, glslang, None, spirv_opt, args.targetenv, args.single_thread)
    if failed:
         sys.exit("One or more shaders failed to compile. Aggregated files will not be generated.")

    # compile Slang shaders, or leave gpuav_offline_spirv_slang.cpp untouched if slangc is not available
    slang_found = slangc is not None
    if slang_found:
        slang_data, failed = compile_shaders(slang_shaders, include_dir, glslang, slangc, spirv_opt, args.targetenv, args.single_thread)
        if failed:
             sys.exit("One or more shaders failed to compile. Aggregated files will not be generated.")
    else:
        if slang_shaders:
            print("Cannot find slangc, skipping Slang shaders (gpuav_offline_spirv_slang.cpp left untouched)")
        # Names still needed so the header keeps declaring the committed Slang shaders
        slang_data = [ShaderData(name=shader_name(s), words=None, function_offsets=[], filename=s) for s in slang_shaders]

    write_aggregate_files(glsl_data, slang_data, slang_found, args.api, args.outdir)


if __name__ == '__main__':
  main()
