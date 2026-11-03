#!/usr/bin/env python3
"""
FSR3 Shader Compiler - HLSL to SPIR-V
 HLSL  SPIR-V 

:
    python compile_shaders.py --backend dx12 --output build/shaders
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
    print("║     FSR3 Shader Compilation (HLSL → SPIR-V)         ║")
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
        if result.returncode == 0:
            return True, result.stdout
        else:
            return False, None
    except subprocess.TimeoutExpired:
        return False, f" {compiler_name} "
    except FileNotFoundError:
        return False, f" {compiler_name} "
    except PermissionError:
        return False, f" {compiler_name}"
    except OSError as e:
        return False, f" {compiler_name} : {e}"


def find_dxc():
    """ DirectX Shader Compiler"""
    common_paths = [
        "dxc",
        "dxcompiler",
        Path(os.environ.get("DXSDK_DIR", "")).joinpath("bin/x64/dxc.exe"),
        Path(os.environ.get("DXCDIR", "")).joinpath("bin/x64/dxc.exe"),
    ]
    
    for path in common_paths:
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
    except subprocess.CalledProcessError as e:
        print(f"❌ glslang : pip  {e.returncode}")
        return None
    except subprocess.TimeoutExpired:
        print("❌ glslang ，")
        return None
    except PermissionError:
        print("❌ glslang : ，")
        return None
    except OSError as e:
        print(f"❌ glslang :  - {e}")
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
        return False, " (60)"
    except FileNotFoundError:
        return False, f" {compiler} "
    except PermissionError:
        return False, f" {compiler}"
    except OSError as e:
        return False, f": {e}"


def main():
    print_header()
    
    # 
    parser = argparse.ArgumentParser(description=" FSR3 ")
    parser.add_argument("--backend", choices=["dx12", "vk"], default="dx12",
                       help=" (：dx12)")
    parser.add_argument("--output", "-o", default="build/shaders",
                       help=" (：build/shaders)")
    parser.add_argument("--force-install", "-f", action="store_true",
                       help=" glslang")
    args = parser.parse_args()
    
    # 
    print("🔍 :")
    
    # 1.  glslangValidator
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
    
    # 2.  dxc
    dxc_path = find_dxc()
    has_dxc = dxc_path is not None
    
    if has_dxc:
        print(f"  ✅ dxc ({dxc_path})")
    else:
        print("  ❌ dxc ")
    
    print()
    
    # ，
    if not has_glslang and not has_dxc:
        print("⚠️ ：！")
        print()
        print("📚 :")
        print("   1:  pip  glslang")
        print("    python -m pip install glslang")
        print("    ( git ：pip install git+https://github.com/KhronosGroup/glslang)")
        print()
        print("   2:  GPUOpen  SPIR-V")
        print("    https://github.com/GPUOpen-Effects/FidelityFX-FSR3")
        print()
        print("🫐 ：， SPIR-V")
        print()
        print("💡 ：")
        print(f"    {sys.executable} {sys.argv[0]} --force-install")
        return 1
    
    # 
    compiler = "glslang" if has_glslang else "dxc"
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
    try:
        output_dir.mkdir(parents=True, exist_ok=True)
    except PermissionError:
        print(f"❌ ：：{output_dir}")
        return 1
    except OSError as e:
        print(f"❌ ：：{e}")
        return 1
    
    # 
    shader_categories = [
        ("fsr3", "fsr3"),
        ("fsr3upscaler", "fsr3upscaler"),
        ("opticalflow", "opticalflow"),
        ("frameinterpolation", "frameinterpolation"),
        ("fsr2", "fsr2"),
        ("fsr1", "fsr1"),
    ]
    
    compiled_count = 0
    failed_count = 0
    
    for category_name, category_path in shader_categories:
        category_shader_dir = shader_dir / category_path
        
        if not category_shader_dir.exists():
            print(f"  ⚠️ ：{category_path} ()")
            continue
        
        print(f"🔧  [{category_name}]...")
        
        category_output_dir = output_dir / category_name
        try:
            category_output_dir.mkdir(parents=True, exist_ok=True)
        except PermissionError:
            print(f"  ❌ ：{category_path} ()")
            continue
        except OSError as e:
            print(f"  ❌ ：{category_path} (: {e})")
            continue
        
        shaders = list(category_shader_dir.glob("*.hlsl"))
        
        for shader in shaders:
            output_file = category_output_dir / f"{shader.stem}.spv"
            
            success, error = compile_hlsl_to_spirv(str(shader), str(output_file), compiler)
            
            if success:
                print(f"  ✅ {shader.name:60s}")
                compiled_count += 1
            else:
                print(f"  ❌ {shader.name:60s} ({error})")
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
    print("🫐 ：！～")
    
    return 0 if failed_count == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
