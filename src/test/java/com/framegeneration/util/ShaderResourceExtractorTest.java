package com.framegeneration.util;

import com.framegeneration.generated.ShaderResourceManifest;
import org.junit.jupiter.api.Test;

import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

import static org.junit.jupiter.api.Assertions.*;

class ShaderResourceExtractorTest {

    @Test
    void requiredManifestIsCompleteAndContainsValidSpirv() throws IOException {
        assertTrue(ShaderResourceManifest.REQUIRED_SHADERS.length > 0);
        for (String shader : ShaderResourceManifest.REQUIRED_SHADERS) {
            assertTrue(shader.endsWith(".spv"));
            assertFalse(shader.contains(".comp.spv"), "canonical resources do not use stage-qualified names: " + shader);
            String path = ShaderResourceManifest.RESOURCE_ROOT + shader;
            try (InputStream stream = ShaderResourceExtractor.class.getResourceAsStream(path)) {
                assertNotNull(stream, "missing required shader: " + path);
                int magic = ByteBuffer.wrap(stream.readNBytes(4)).order(ByteOrder.LITTLE_ENDIAN).getInt();
                assertEquals(0x07230203, magic, "invalid SPIR-V magic: " + path);
            }
        }
    }

    @Test
    void extractorRejectsAPartialResourceSet() {
        String[] shaders = {"present.spv", "missing.spv"};
        assertThrows(IOException.class, () -> ShaderResourceExtractor.extractRequiredShaders(
            shaders,
            name -> name.equals("present.spv") ? InputStream.nullInputStream() : null,
            java.nio.file.Files.createTempDirectory("fsr3_shader_test_")));
    }
}
