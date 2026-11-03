package com.framegeneration.util;

import com.framegeneration.fsr3.FSR3Native;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;
import java.util.stream.Stream;

/**
 * @brief Extracts SPIR-V shader files from the mod JAR to a temp directory
 *        and tells the native layer where to find them.
 *
 * @details The native C++ code loads .spv files via LoadSPIRVFile(), which uses
 *          std::ifstream with hardcoded relative paths like
 *          "src/main/resources/shaders/spirv/fsr1_easu_complete.spv".
 *          These paths don't exist at runtime when the mod is packaged as a JAR,
 *          so this class extracts the shaders to a temp directory and passes
 *          that directory to the native layer via setShaderResourcePath().
 */
public final class ShaderResourceExtractor {
    private static final Logger LOGGER = LogManager.getLogger("FSR3/ShaderExtractor");

    private static final String SHADER_RESOURCE_DIR = "/shaders/spirv/";
    private static final String SHADER_RESOURCE_DIR_ALT = "/assets/framegeneration/shaders/spirv/";
    private static final String TEMP_DIR_PREFIX = "fsr3_shaders_";

    private ShaderResourceExtractor() {
        // Utility class, no instances.
    }

    /**
     * @brief Extract all .spv shaders from the JAR to a temp directory,
     *        then call FSR3Native.setShaderResourcePath() with that directory.
     *
     * @return the temp directory path, or null on failure
     */
    public static String extractAndSetShaderPath() {
        Path tempDir = null;
        try {
            tempDir = Files.createTempDirectory(TEMP_DIR_PREFIX);
            tempDir.toFile().deleteOnExit();
            LOGGER.info("Extracting SPIR-V shaders to: {}", tempDir);

            int count = extractShadersFromResourceDir(SHADER_RESOURCE_DIR, tempDir);
            if (count == 0) {
                // Try alternative resource path used in some packaging layouts.
                count = extractShadersFromResourceDir(SHADER_RESOURCE_DIR_ALT, tempDir);
            }

            if (count == 0) {
                LOGGER.warn("No SPIR-V shaders found in JAR resources. "
                    + "Native shader loading may fail (fallback paths will be tried).");
                return null;
            }

            LOGGER.info("Extracted {} SPIR-V shader file(s) to {}", count, tempDir);

            // Tell the native layer where to find the shaders.
            String pathStr = tempDir.toAbsolutePath().toString();
            try {
                FSR3Native.setShaderResourcePath(pathStr);
                LOGGER.info("Native shader resource path set to: {}", pathStr);
            } catch (UnsatisfiedLinkError | Exception e) {
                LOGGER.warn("Failed to set native shader resource path: {}", e.getMessage());
            }

            return pathStr;
        } catch (IOException e) {
            LOGGER.error("Failed to extract shaders: {}", e.getMessage(), e);
            return null;
        } catch (Exception e) {
            LOGGER.error("Unexpected error during shader extraction: {}", e.getMessage(), e);
            return null;
        }
    }

    /**
     * @brief Extract all .spv files from a specific resource directory.
     * @param resourceDir the resource directory path (starting with /)
     * @param targetDir   the filesystem directory to extract to
     * @return the number of files extracted
     */
    private static int extractShadersFromResourceDir(String resourceDir, Path targetDir) {
        // We can't easily list JAR resources at runtime without the filesystem API,
        // so we attempt to extract a known list of shader files.
        String[] knownShaders = getKnownShaderList();
        int count = 0;

        for (String shaderName : knownShaders) {
            String resourcePath = resourceDir + shaderName;
            try (InputStream is = ShaderResourceExtractor.class.getResourceAsStream(resourcePath)) {
                if (is == null) {
                    continue;
                }
                Path targetFile = targetDir.resolve(shaderName);
                Files.copy(is, targetFile, StandardCopyOption.REPLACE_EXISTING);
                targetFile.toFile().deleteOnExit();
                count++;
            } catch (IOException e) {
                LOGGER.debug("Could not extract shader {}: {}", shaderName, e.getMessage());
            }
        }

        return count;
    }

    /**
     * @brief Get the list of all SPIR-V shader files that the native code may load.
     *        This must stay in sync with the LoadSPIRVFile calls in the C++ code.
     */
    private static String[] getKnownShaderList() {
        return new String[] {
            // FSR1
            "fsr1_easu.spv",
            "fsr1_easu_complete.spv",
            "fsr1_rcas.spv",
            "fsr1_rcas_complete.spv",
            // FSR2
            "fsr2_accumulate.spv",
            "fsr2_temporal_accumulate.spv",
            // FSR3
            "fsr3_easu.spv",
            "fsr3_rcas.spv",
            "fsr3_spd.spv",
            "fsr3_upscale.comp.spv",
            "fsr3_temporal_accumulate.spv",
            "fsr3_reactive_mask.spv",
            "fsr3_motion_vector.spv",
            "fsr3_motion_vector_visualization.spv",
            "fsr3_optical_flow_compute.spv",
            "fsr3_optical_flow_advanced.spv",
            "fsr3_frame_generation.spv",
            "fsr3_frame_interpolation.spv",
            "fsr3_ui_composite.spv",
            "fsr3_fullscreen.spv",
            "fsr3_fullscreen.vert.spv",
            "fsr3_vertex_motion.spv",
            "fsr3_fcpg.spv",
            "fsr3_debug_visualization.spv",
            // FSR4
            "fsr4_ai_upscale.spv",
            // Motion vectors
            "motion_vector.spv",
            "motion_vector_compute.spv",
            "motion_vector_compute_complete.spv",
            "motion_vertex.spv",
            "motion_vector_vertex.spv",
            "motion_fragment.spv",
            "motion_vector_fragment.spv",
            "motion_vector_generate.spv",
            // Reactive mask
            "reactive_mask_detect.spv",
            // Depth
            "depth_linearize.spv",
            // Late latch
            "late_latch_motion_vector.spv",
            "late_latch.vert.spv",
            "late_latch.frag.spv",
        };
    }
}
