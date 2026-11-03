package com.framegeneration.fsr3;

import java.io.InputStream;
import java.util.Properties;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3Version component for framegeneration
 * @details Provides functionality for the FSR3Version module.
 */
public class FSR3Version {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Version");
    private static volatile FSR3Version instance;
    private static final Object LOCK = new Object();

    private String modVersion = "1.2.1";
    private String minecraftVersion = "1.20.1";
    private String forgeVersion = "47.4.16";
    private String fsr3SdkVersion = "2.2.0";
    private String vulkanVersion = "1.4.341";

    private String buildDate = "unknown";
    private String buildTime = "unknown";
    private String gitCommit = "unknown";
    private String buildMachine = "unknown";

    private boolean compatible = true;
    private String incompatibilityReason = null;

    public static FSR3Version getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Version();
                }
            }
        }
        return instance;
    }

    private FSR3Version() {
        loadVersionInfo();
        checkCompatibility();
    }

    private void loadVersionInfo() {
        try {
            Properties props = new Properties();
            InputStream is = getClass().getClassLoader().getResourceAsStream("fsr3_version.properties");

            if (is != null) {
                try (is) {
                    props.load(is);
                    modVersion = props.getProperty("mod.version", modVersion);
                    minecraftVersion = props.getProperty("minecraft.version", minecraftVersion);
                    forgeVersion = props.getProperty("forge.version", forgeVersion);
                    fsr3SdkVersion = props.getProperty("fsr3.sdk.version", fsr3SdkVersion);
                    vulkanVersion = props.getProperty("vulkan.version", vulkanVersion);
                    buildDate = props.getProperty("build.date", buildDate);
                    buildTime = props.getProperty("build.time", buildTime);
                    gitCommit = props.getProperty("build.git", gitCommit);
                    buildMachine = props.getProperty("build.machine", buildMachine);
                }
                LOGGER.info("[OK] Version info loaded");
            } else {
                LOGGER.info("[WARN] Version file not found");
            }

        } catch (Exception e) {
            LOGGER.warn("Load error: {}", e.getMessage());
        }
    }

    private void checkCompatibility() {
        compatible = true;
        incompatibilityReason = null;

        String mcVersion = System.getProperty("minecraft.version");
        if (mcVersion != null && !mcVersion.equals(minecraftVersion)) {
            compatible = false;
            incompatibilityReason = "Minecraft version mismatch: expected " + minecraftVersion + ", got " + mcVersion;
        }

        String javaVersion = System.getProperty("java.version");
        if (javaVersion != null) {
            if (!javaVersion.startsWith("17") && !javaVersion.startsWith("1.")) {
                LOGGER.warn("Java version warning: {}", javaVersion);
            }
        }

        String arch = System.getProperty("os.arch");
        if (!arch.contains("64")) {
            compatible = false;
            incompatibilityReason = "Requires 64-bit, got: " + arch;
        }

        if (compatible) {
            LOGGER.info("[OK] Compatible");
        } else {
            LOGGER.error("[ERROR] Incompatible: {}", incompatibilityReason);
        }
    }

    public void printVersionInfo() {
        LOGGER.info("+========================================+");
        LOGGER.info("|        FSR3 Mod Information           |");
        LOGGER.info("+========================================+");
        LOGGER.info("| Version: {}", padRight(modVersion, 20) + "|");
        LOGGER.info("| Minecraft:  {}", padRight(minecraftVersion, 20) + "|");
        LOGGER.info("| Forge:      {}", padRight(forgeVersion, 20) + "|");
        LOGGER.info("| FSR3 SDK:   {}", padRight(fsr3SdkVersion, 20) + "|");
        LOGGER.info("| Vulkan:     {}", padRight(vulkanVersion, 20) + "|");
        LOGGER.info("+========================================+");
        LOGGER.info("| Build:     {}", padRight(buildDate, 20) + "|");
        LOGGER.info("| Time:      {}", padRight(buildTime, 20) + "|");
        LOGGER.info("| Git Commit: {}", padRight(gitCommit, 20) + "|");
        LOGGER.info("+========================================+");
    }

    private String padRight(String s, int n) {
        if (s == null) s = "null";
        return String.format("%1$-" + n + "s", s);
    }

    public String getVersionString() {
        return String.format("FSR3 Mod %s for Minecraft %s (Forge %s)",
                            modVersion, minecraftVersion, forgeVersion);
    }

    public String getShortVersionString() {
        return String.format("FSR3 %s", modVersion);
    }

    public boolean isCompatible() {
        return compatible;
    }

    public String getIncompatibilityReason() {
        return incompatibilityReason;
    }

    public String getModVersion() { return modVersion; }
    public String getMinecraftVersion() { return minecraftVersion; }
    public String getForgeVersion() { return forgeVersion; }
    public String getFsr3SdkVersion() { return fsr3SdkVersion; }
    public String getVulkanVersion() { return vulkanVersion; }
    public String getBuildDate() { return buildDate; }
    public String getBuildTime() { return buildTime; }
    public String getGitCommit() { return gitCommit; }
    public String getBuildMachine() { return buildMachine; }
}
