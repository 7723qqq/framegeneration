package com.framegeneration.util;

import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.generated.ShaderResourceManifest;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.function.Function;

/** Extracts the build-generated SPIR-V manifest to the native shader directory. */
public final class ShaderResourceExtractor {
    private static final Logger LOGGER = LogManager.getLogger("FSR3/ShaderExtractor");
    private static final String TEMP_DIR_PREFIX = "fsr3_shaders_";

    private ShaderResourceExtractor() {
    }

    /**
     * Extracts every required shader or fails without publishing a partial directory.
     *
     * @return the complete shader directory, or null on failure
     */
    public static String extractAndSetShaderPath() {
        try {
            Path tempDir = Files.createTempDirectory(TEMP_DIR_PREFIX);
            tempDir.toFile().deleteOnExit();
            int count = extractRequiredShaders(
                ShaderResourceManifest.REQUIRED_SHADERS,
                name -> ShaderResourceExtractor.class.getResourceAsStream(
                    ShaderResourceManifest.RESOURCE_ROOT + name),
                tempDir);

            String pathStr = tempDir.toAbsolutePath().toString();
            FSR3Native.setShaderResourcePath(pathStr);
            LOGGER.info("Extracted and registered all {} required SPIR-V shaders at {}", count, pathStr);
            return pathStr;
        } catch (IOException | RuntimeException | UnsatisfiedLinkError e) {
            LOGGER.error("Required SPIR-V shader extraction failed; native shader loading is disabled: {}",
                e.getMessage(), e);
            return null;
        }
    }

    static int extractRequiredShaders(
            String[] shaderNames,
            Function<String, InputStream> resourceOpener,
            Path targetDir) throws IOException {
        Files.createDirectories(targetDir);
        int count = 0;
        for (String shaderName : shaderNames) {
            try (InputStream stream = resourceOpener.apply(shaderName)) {
                if (stream == null) {
                    throw new IOException("Missing required shader resource: "
                        + ShaderResourceManifest.RESOURCE_ROOT + shaderName);
                }
                Path targetFile = targetDir.resolve(shaderName);
                Files.copy(stream, targetFile, StandardCopyOption.REPLACE_EXISTING);
                targetFile.toFile().deleteOnExit();
                count++;
            }
        }
        if (count != shaderNames.length) {
            throw new IOException("Incomplete shader extraction: " + count + "/" + shaderNames.length);
        }
        return count;
    }
}
