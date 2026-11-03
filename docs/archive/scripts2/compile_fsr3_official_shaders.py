#!/usr/bin/env python3
"""
FSR3 Official SDK Shader Compiler - HLSL to SPIR-V
 FSR3 SDK 

:
    python compile_fsr3_official_shaders.py --backend dx12 --output build/shaders
"""

import argparse
import os
import subprocess
import sys
import shutil
from pathlib import Path

#  Windows 
if sys.platform == 'win32':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.stderr.reconfigure(encoding='utf-8')
    
#  emoji  ( GBK )
USE_EMOJI = False


def print_header():
    print("╔══════════════════════════════════════════════════════╗")
    print("║     FSR3 Official SDK Shader Compilation             ║")
    print("║     (HLSL → SPIR-V with AMD FidelityFX SDK)         ║")
    print("╚══════════════════════════════════════════════════════╝")
    print()


def check_compiler(compiler_name, command):
    """"""
    try:
        result = subprocess.run(
            command,
            capture_output=True,
            text=True,
            timeout=5
        )
        return True, result.stdout
    except (subprocess.TimeoutExpired, FileNotFoundError, Exception):
        return False, None


def find_fidelityfx_sc():
    """ FidelityFX Shader Compiler (FFX_SC.exe)"""
    paths = [
        Path("amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/sdk/tools/binary_store/FidelityFX_SC.exe"),
        Path("external/FidelityFX-SDK-2.1.1/Kits/FidelityFX/tools/ffx_sc/bin/FidelityFX_SC.exe"),
        Path("external/FidelityFX-SDK-2.1.1/Kits/FidelityFX/signedbin/FidelityFX_SC.exe"),
        Path(os.environ.get("FFX_DIR", "")).joinpath("tools/ffx_sc/bin/FidelityFX_SC.exe"),
        Path(os.environ.get("FFXSDK_DIR", "")).joinpath("tools/ffx_sc/bin/FidelityFX_SC.exe"),
    ]
    
    for path in paths:
        if isinstance(path, Path) and path.exists():
            return str(path)
        if shutil.which(str(path)):
            return str(path)
    
    return None


def install_glslang():
    """ glslang"""
    print("📦  glslang...")
    try:
        subprocess.check_call([sys.executable, "-m", "pip", "install", "glslang", "-q"])
        print("✅ glslang ")
        return shutil.which("glslangValidator")
    except subprocess.CalledProcessError:
        print("❌ glslang ")
        return None


def compile_hlsl_to_spirv(input_file, output_file, compiler="glslang"):
    """
     HLSL  SPIR-V
    
    :
        input_file: HLSL 
        output_file: SPIR-V 
        compiler:  ('glslang'  'dxc')
    """
    base_name = Path(input_file).stem
    
    if compiler == "glslang":
        # glslangValidator -V input.hlsl -o output.spv
        cmd = [
            "glslangValidator",
            "-V",
            input_file,
            "-o",
            output_file
        ]
    elif compiler == "dxc":
        # dxc -T cs_6_3 -E main -spirv -Fooutput.spv input.hlsl
        cmd = [
            "dxc",
            "-T", "cs_6_3",
            "-E", "main",
            "-spirv",
            "-Fo" + output_file,
            input_file
        ]
    else:
        raise ValueError(f"Unsupported compiler: {compiler}")
    
    try:
        result = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=60
        )
        
        if result.returncode == 0:
            return True, None
        else:
            return False, result.stderr or result.stdout
    except subprocess.TimeoutExpired:
        return False, ""
    except Exception as e:
        return False, str(e)


def compile_fsr3_official(input_file, output_file, compiler="glslang"):
    """
     FSR3 SDK 
    
    :
        input_file: HLSL 
        output_file: SPIR-V 
        compiler:  ('glslang'  'dxc')
    """
    base_name = Path(input_file).stem
    
    # FSR3 
    base_args = [
        "-reflection",
        "-deps=gcc",
        "-DFFX_GPU=1",
        "-DFFX_HLSL=1",
        "-DFFX_FSR3UPSCALER_EMBED_ROOTSIG=0",
        "-DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF=0",
        "-DFFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF=0",
        "-DFFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF=1",
        "-DFFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0",
        "-DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE=2"
    ]
    
    # 
    include_args = [
        "-I", "amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/sdk/include/FidelityFX/gpu",
        "-I", "amdsdk/amdsdk/FidelityFX-SDK-release-FSR3-3.0.4/sdk/include/FidelityFX/gpu/fsr3upscaler",
        "-I", "external/FidelityFX-SDK-2.1.1/Kits/FidelityFX/api/internal/gpu",
        "-I", "external/FidelityFX-SDK-2.1.1/Kits/FidelityFX/upscalers/fsr3/include/gpu"
    ]
    
    # 
    if compiler == "glslang":
        # glslangValidator 
        cmd = [
            "glslangValidator",
            "-V",
            *base_args,
            *include_args,
            "-o",
            output_file,
            input_file
        ]
    elif compiler == "dxc":
        # dxc 
        cmd = [
            "dxc",
            "-T", "cs_6_6",
            "-E", "main",
            "-spirv",
            "-Fo" + output_file,
            *base_args,
            *include_args,
            input_file
        ]
    else:
        raise ValueError(f"Unsupported compiler: {compiler}")
    
    try:
        result = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=60
        )
        
        if result.returncode == 0:
            return True, None
        else:
            return False, result.stderr or result.stdout
    except subprocess.TimeoutExpired:
        return False, ""
    except Exception as e:
        return False, str(e)


def main():
    print_header()
    
    # 
    parser = argparse.ArgumentParser(description=" FSR3 SDK ")
    parser.add_argument("--backend", choices=["dx12", "vk"], default="dx12",
                       help=" (：dx12)")
    parser.add_argument("--output", "-o", default="build/shaders",
                       help=" (：build/shaders)")
    parser.add_argument("--force-install", "-f", action="store_true",
                       help=" glslang")
    args = parser.parse_args()
    
    # 
    print("🔍 :")
    
    # 1.  FidelityFX_SC.exe（）
    ffx_sc_path = find_fidelityfx_sc()
    has_ffx_sc = ffx_sc_path is not None
    
    if has_ffx_sc:
        print(f"  ✅ FidelityFX_SC.exe ({ffx_sc_path})")
    else:
        print("  ❌ FidelityFX_SC.exe ")
        print("  ℹ️ ： glslangValidator ")
    
    # 2.  glslangValidator
    has_glslang, _ = check_compiler("glslangValidator", ["glslangValidator", "--version"])
    glslang_path = shutil.which("glslangValidator")
    
    if has_glslang:
        print(f"  ✅ glslangValidator ({glslang_path})")
    else:
        print("  ❌ glslangValidator ")
        if args.force_install:
            glslang_path = install_glslang()
            has_glslang = glslang_path is not None
            if has_glslang:
                print(f"  ✅ glslangValidator  ({glslang_path})")
    
    print()
    
    # 
    compiler = "ffx_sc" if has_ffx_sc else "glslang"
    print(f"🔧 ：{compiler}")
    print()
    
    # 
    script_dir = Path(__file__).parent
    project_dir = script_dir.parent
    shader_dir = project_dir / "src" / "main" / "cpp" / "fidelityfx-official" / "src" / "backends" / args.backend / "shaders"
    output_dir = project_dir / args.output
    
    if not shader_dir.exists():
        print(f"❌ ：：{shader_dir}")
        return 1
    
    print(f"📂 ：{shader_dir}")
    print(f"📁 ：{output_dir}")
    print()
    
    # 
    output_dir.mkdir(parents=True, exist_ok=True)
    
    #  FSR3 
    fsr3_shader_files = [
        "ffx_fsr3upscaler_accumulate_pass.hlsl",
        "ffx_fsr3upscaler_autogen_reactive_pass.hlsl",
        "ffx_fsr3upscaler_compute_luminance_pyramid_pass.hlsl",
        "ffx_fsr3upscaler_depth_clip_pass.hlsl",
        "ffx_fsr3upscaler_lock_pass.hlsl",
        "ffx_fsr3upscaler_rcas_pass.hlsl",
        "ffx_fsr3upscaler_reconstruct_previous_depth_pass.hlsl"
    ]
    
    compiled_count = 0
    failed_count = 0
    
    print("🔧  FSR3 SDK ...")
    print()
    
    for shader_file in fsr3_shader_files:
        input_file = shader_dir / shader_file
        
        if not input_file.exists():
            print(f"  ⚠️ ：{shader_file} ()")
            continue
        
        # （）
        base_output = output_dir / f"{input_file.stem}.spv"
        wave32_output = output_dir / f"{input_file.stem}_wave32.spv"
        wave64_output = output_dir / f"{input_file.stem}_wave64.spv"
        wave32_16bit_output = output_dir / f"{input_file.stem}_wave32_16bit.spv"
        wave64_16bit_output = output_dir / f"{input_file.stem}_wave64_16bit.spv"
        
        # 
        variants = [
            (base_output, None),
            (wave32_output, None),
            (wave64_output, None),
            (wave32_16bit_output, None),
            (wave64_16bit_output, None)
        ]
        
        for variant_output, variant_args in variants:
            success, error = compile_fsr3_official(str(input_file), str(variant_output), compiler)
            
            if success:
                print(f"  ✅ {shader_file:60s} ({variant_output.name})")
                compiled_count += 1
            else:
                print(f"  ❌ {shader_file:60s} ({variant_output.name}) ({error})")
                failed_count += 1
        
        print()
    
    # 
    print("╔══════════════════════════════════════════════════════╗")
    print("║                                              ║")
    print("╚══════════════════════════════════════════════════════╝")
    print()
    print("📊 :")
    print(f"  ✅ ：{compiled_count} ")
    print(f"  ❌ ：{failed_count} ")
    print()
    print(f"📁 SPIR-V ：{output_dir}")
    print()
    print("🫐 ： FSR3 ！")
    print()
    print("💡 ： JNI ")
    
    return 0 if failed_count == 0 else 1


if __name__ == "__main__":
    sys.exit(main())