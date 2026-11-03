package com.framegeneration.config;

import java.io.File;
import java.nio.file.Path;
import java.nio.file.Paths;

/**
 * @brief PathConstants - constants for framegeneration
 * @details Provides functionality for the PathConstants module.
 */
public class PathConstants {
    private PathConstants() {}

    public static final String WINDOWS_SYSTEM32 = "System32";
    public static final String WINDOWS_SYSWOW64 = "SysWOW64";

    public static final String NVIDIA_DLSS_DLL = "nvngx_dlss.dll";

    public static final String AMD_FSR_SDK_FOLDER = "AMD";
    public static final String AMD_FSR_SDK_SUBFOLDER = "FidelityFX-SDK";
    public static final String AMD_FSR_SDK_MODELS = "models";
    public static final String AMD_FSR_SDK_FSR4_WEIGHTS = "fsr4_weights.bin";

    public static final String FSR_SDK_PATHS = getProgramFilesSearchPaths();

    private static String getProgramFilesSearchPaths() {
        StringBuilder paths = new StringBuilder();
        String programFiles = System.getenv("ProgramFiles");
        if (programFiles != null) {
            paths.append(programFiles).append(File.separator);
        }
        String programFilesX86 = System.getenv("ProgramFiles(x86)");
        if (programFilesX86 != null) {
            if (paths.length() > 0) paths.append(";");
            paths.append(programFilesX86);
        }
        return paths.toString();
    }

    public static String getSystemDirectory() {
        String windir = System.getenv("windir");
        if (windir == null || windir.isEmpty()) {
            String os = System.getProperty("os.name");
            if (os != null && os.toLowerCase().contains("win")) {
                windir = System.getenv("SystemRoot");
                if (windir == null || windir.isEmpty()) {
                    windir = System.getenv("SystemDrive");
                    if (windir == null || windir.isEmpty()) {
                        windir = System.getProperty("user.home");
                        if (windir != null && windir.length() > 2) {
                            windir = windir.substring(0, 2) + "\\Windows";
                        }
                    } else {
                        windir = windir + "\\Windows";
                    }
                }
            } else {
                windir = System.getProperty("user.home");
                if (windir == null || windir.isEmpty()) {
                    windir = System.getenv("HOME");
                }
            }
        }
        return windir != null ? windir : "";
    }

    public static String getSystem32Path() {
        return getSystemDirectory() + File.separator + WINDOWS_SYSTEM32;
    }

    public static String getNvidiaDLSSPath() {
        return getSystem32Path() + File.separator + NVIDIA_DLSS_DLL;
    }

    public static String getAMDSDKLocalAppData() {
        String localAppData = System.getenv("LOCALAPPDATA");
        if (localAppData == null) {
            return null;
        }
        return localAppData + File.separator + AMD_FSR_SDK_FOLDER + File.separator +
               AMD_FSR_SDK_SUBFOLDER + File.separator + AMD_FSR_SDK_MODELS + File.separator +
               AMD_FSR_SDK_FSR4_WEIGHTS;
    }

    public static String getAMDSDKProgramData() {
        String programData = System.getenv("PROGRAMDATA");
        if (programData == null) {
            return null;
        }
        return programData + File.separator + AMD_FSR_SDK_FOLDER + File.separator +
               AMD_FSR_SDK_SUBFOLDER + File.separator + AMD_FSR_SDK_MODELS + File.separator +
               AMD_FSR_SDK_FSR4_WEIGHTS;
    }

    public static String getAMDSDKProgramFiles() {
        String programFiles = System.getenv("ProgramFiles");
        if (programFiles == null) {
            return null;
        }
        return programFiles + File.separator + AMD_FSR_SDK_FOLDER + File.separator +
               AMD_FSR_SDK_SUBFOLDER + File.separator + AMD_FSR_SDK_MODELS + File.separator +
               AMD_FSR_SDK_FSR4_WEIGHTS;
    }

    public static String getAMDSDKProgramFilesX86() {
        String programFilesX86 = System.getenv("ProgramFiles(x86)");
        if (programFilesX86 == null) {
            return null;
        }
        return programFilesX86 + File.separator + AMD_FSR_SDK_FOLDER + File.separator +
               AMD_FSR_SDK_SUBFOLDER + File.separator + AMD_FSR_SDK_MODELS + File.separator +
               AMD_FSR_SDK_FSR4_WEIGHTS;
    }

    public static String getVulkanSDKPath() {
        String vulkanHome = System.getenv("VULKAN_SDK");
        if (vulkanHome != null && !vulkanHome.isEmpty()) {
            return vulkanHome;
        }
        String programFiles = System.getenv("ProgramFiles");
        if (programFiles != null && !programFiles.isEmpty()) {
            return programFiles + File.separator + "VulkanSDK";
        }
        String programFilesX86 = System.getenv("ProgramFiles(x86)");
        if (programFilesX86 != null && !programFilesX86.isEmpty()) {
            return programFilesX86 + File.separator + "VulkanSDK";
        }
        String systemDrive = System.getenv("SystemDrive");
        if (systemDrive == null || systemDrive.isEmpty()) {
            String userHome = System.getProperty("user.home");
            if (userHome != null && userHome.length() > 2) {
                systemDrive = userHome.substring(0, 2);
            }
        }
        if (systemDrive == null || systemDrive.isEmpty()) {
            return "VulkanSDK";
        }
        return systemDrive + File.separator + "VulkanSDK";
    }

    public static String[] getAMDSDKWeightsSearchPaths() {
        return new String[] {
            getAMDSDKLocalAppData(),
            getAMDSDKProgramData(),
            getAMDSDKProgramFiles(),
            getAMDSDKProgramFilesX86(),
            "sdk" + File.separator + "fidelityfx" + File.separator + "models" + File.separator + AMD_FSR_SDK_FSR4_WEIGHTS,
            "external" + File.separator + "FidelityFX-SDK" + File.separator + "models" + File.separator + AMD_FSR_SDK_FSR4_WEIGHTS
        };
    }

    public static String getCurrentWorkingDirectory() {
        return System.getProperty("user.dir");
    }

    public static Path getModConfigDirectory() {
        return Paths.get(getCurrentWorkingDirectory(), "config");
    }
}
