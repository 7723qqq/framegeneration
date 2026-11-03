package com.framegeneration.util;

import java.io.File;
import java.nio.file.Path;
import java.nio.file.Paths;

/**
 * @brief ModPathFinder component for framegeneration
 * @details Provides functionality for the ModPathFinder module.
 */
public class ModPathFinder {

    public static String getMinecraftDirectory() {
        String minecraftDir = System.getProperty("user.home");
        if (minecraftDir != null) {
            Path mcPath = Paths.get(minecraftDir, ".minecraft");
            if (mcPath.toFile().exists()) {
                return mcPath.toString();
            }
        }

        String appData = System.getenv("APPDATA");
        if (appData != null) {
            Path mcPath = Paths.get(appData, ".minecraft");
            if (mcPath.toFile().exists()) {
                return mcPath.toString();
            }
        }

        String userHome = System.getProperty("user.home");
        if (userHome != null) {
            Path mcPath = Paths.get(userHome, "AppData", "Roaming", ".minecraft");
            if (mcPath.toFile().exists()) {
                return mcPath.toString();
            }
        }

        return findMinecraftFromCommonLocations();
    }

    private static String findMinecraftFromCommonLocations() {
        String[] windowsPaths = {
            System.getenv("APPDATA") + File.separator + ".minecraft",
            System.getProperty("user.home") + File.separator + "AppData" + File.separator + "Roaming" + File.separator + ".minecraft",
            System.getProperty("user.home") + File.separator + ".minecraft"
        };

        for (String path : windowsPaths) {
            if (path != null && new File(path).exists()) {
                return path;
            }
        }

        String macPath = System.getProperty("user.home") + File.separator + "Library" + File.separator + "Application Support" + File.separator + "minecraft";
        if (new File(macPath).exists()) {
            return macPath;
        }

        return getDefaultMinecraftDirectory();
    }

    private static String getDefaultMinecraftDirectory() {
        String userHome = System.getProperty("user.home");
        if (userHome != null) {
            String defaultPath = userHome + File.separator + ".minecraft";
            File defaultDir = new File(defaultPath);
            if (!defaultDir.exists()) {
                defaultDir.mkdirs();
            }
            return defaultPath;
        }
        return System.getProperty("java.io.tmpdir", ".");
    }

    public static String getModsDirectory() {
        String mcDir = getMinecraftDirectory();
        if (mcDir == null) {
            mcDir = getDefaultMinecraftDirectory();
        }

        Path modsPath = Paths.get(mcDir, "mods");
        File modsDir = modsPath.toFile();

        if (!modsDir.exists()) {
            modsDir.mkdirs();
        }

        return modsPath.toString();
    }

    public static boolean isValidMinecraftDirectory(String path) {
        if (path == null) return false;

        File dir = new File(path);
        if (!dir.exists()) return false;

        File[] children = dir.listFiles();
        if (children == null) return false;

        for (File child : children) {
            String name = child.getName().toLowerCase();
            if (name.equals("versions") || name.equals("saves") ||
                name.equals("resourcepacks") || name.equals("options.txt")) {
                return true;
            }
        }

        return false;
    }
}
