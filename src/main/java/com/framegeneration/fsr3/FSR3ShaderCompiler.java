package com.framegeneration.fsr3;

import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FSR3ShaderCompiler component for framegeneration
 * @details Provides functionality for the FSR3ShaderCompiler module.
 */
public class FSR3ShaderCompiler {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/ShaderCompiler");

    private static FSR3ShaderCompiler instance;
    private static final Object lock = new Object();

    private final Map<String, ShaderProgram> compiledShaders = new ConcurrentHashMap<>();
    private final Map<String, byte[]> spirvCache = new ConcurrentHashMap<>();

    private volatile boolean initialized = false;
    private String shaderDirectory = "shaders/spirv";

    public enum ShaderStage {
        VERTEX(0),
        FRAGMENT(1),
        COMPUTE(2),
        GEOMETRY(3),
        TESSELLATION_CONTROL(4),
        TESSELLATION_EVALUATION(5);

        private final int value;

        ShaderStage(int value) {
            this.value = value;
        }

        public int getValue() {
            return value;
        }

        public static ShaderStage fromExtension(String extension) {
            switch (extension.toLowerCase()) {
                case "vert":
                case "vs":
                    return VERTEX;
                case "frag":
                case "fs":
                    return FRAGMENT;
                case "comp":
                case "cs":
                    return COMPUTE;
                case "geom":
                case "gs":
                    return GEOMETRY;
                case "tesc":
                case "tcs":
                    return TESSELLATION_CONTROL;
                case "tese":
                case "tes":
                    return TESSELLATION_EVALUATION;
                default:
                    return COMPUTE;
            }
        }
    }

    public static class ShaderProgram {
        private final String name;
        private final ShaderStage stage;
        private final ByteBuffer spirvCode;
        private final long nativeHandle;
        private boolean valid;

        public ShaderProgram(String name, ShaderStage stage, ByteBuffer spirvCode, long nativeHandle) {
            this.name = name;
            this.stage = stage;
            this.spirvCode = spirvCode;
            this.nativeHandle = nativeHandle;
            this.valid = nativeHandle != 0;
        }

        public String getName() { return name; }
        public ShaderStage getStage() { return stage; }
        public ByteBuffer getSpirvCode() { return spirvCode; }
        public long getNativeHandle() { return nativeHandle; }
        public boolean isValid() { return valid; }

        public void destroy() {
            if (nativeHandle != 0) {
                FSR3Native.destroyShaderModule(nativeHandle);
            }
            valid = false;
        }
    }

    private FSR3ShaderCompiler() {
        LOGGER.info("FSR3ShaderCompiler initialized");
    }

    public static FSR3ShaderCompiler getInstance() {
        if (instance == null) {
            synchronized (lock) {
                if (instance == null) {
                    instance = new FSR3ShaderCompiler();
                }
            }
        }
        return instance;
    }

    public boolean initialize(String shaderDir) {
        if (initialized) {
            return true;
        }

        this.shaderDirectory = shaderDir;

        LOGGER.info("Initializing FSR3ShaderCompiler with directory: {}", shaderDir);

        try {
            loadPrecompiledShaders();
            initialized = true;
            LOGGER.info("FSR3ShaderCompiler initialized successfully, loaded {} shaders", compiledShaders.size());
            return true;
        } catch (Exception e) {
            LOGGER.error("Failed to initialize FSR3ShaderCompiler", e);
            return false;
        }
    }

    private void loadPrecompiledShaders() throws IOException {
        Path shaderPath = Paths.get(shaderDirectory);

        if (!Files.exists(shaderPath)) {
            shaderPath = Paths.get("src/main/resources/shaders/spirv");
        }

        if (!Files.exists(shaderPath)) {
            LOGGER.warn("Shader directory not found: {}", shaderPath);
            return;
        }

        Files.walk(shaderPath)
            .filter(p -> p.toString().endsWith(".spv"))
            .forEach(this::loadShaderFile);
    }

    private void loadShaderFile(Path path) {
        try {
            String fileName = path.getFileName().toString();
            String shaderName = fileName.replace(".spv", "");

            byte[] spirvBytes = Files.readAllBytes(path);
            ByteBuffer spirvBuffer = ByteBuffer.allocateDirect(spirvBytes.length);
            spirvBuffer.order(ByteOrder.nativeOrder());
            spirvBuffer.put(spirvBytes);
            spirvBuffer.flip();

            spirvCache.put(shaderName, spirvBytes);

            ShaderStage stage = determineShaderStage(fileName);

            long nativeHandle = FSR3Native.createShaderModule(
                spirvBuffer,
                spirvBytes.length,
                stage.getValue()
            );

            if (nativeHandle != 0) {
                ShaderProgram program = new ShaderProgram(shaderName, stage, spirvBuffer, nativeHandle);
                compiledShaders.put(shaderName, program);
                LOGGER.debug("Loaded shader: {} ({} bytes, handle: {})", shaderName, spirvBytes.length, nativeHandle);
            } else {
                LOGGER.warn("Failed to create shader module for: {}", shaderName);
            }

        } catch (IOException e) {
            LOGGER.error("Failed to load shader file: {}", path, e);
        }
    }

    private ShaderStage determineShaderStage(String fileName) {
        String lowerName = fileName.toLowerCase();

        if (lowerName.contains("vert") || lowerName.endsWith(".vs.spv")) {
            return ShaderStage.VERTEX;
        } else if (lowerName.contains("frag") || lowerName.endsWith(".fs.spv")) {
            return ShaderStage.FRAGMENT;
        } else if (lowerName.contains("comp") || lowerName.endsWith(".cs.spv")) {
            return ShaderStage.COMPUTE;
        } else if (lowerName.contains("geom") || lowerName.endsWith(".gs.spv")) {
            return ShaderStage.GEOMETRY;
        } else {
            return ShaderStage.COMPUTE;
        }
    }

    public ShaderProgram getShader(String name) {
        return compiledShaders.get(name);
    }

    public ByteBuffer getSpirvCode(String name) {
        byte[] bytes = spirvCache.get(name);
        if (bytes == null) {
            return null;
        }

        ByteBuffer buffer = ByteBuffer.allocateDirect(bytes.length);
        buffer.order(ByteOrder.nativeOrder());
        buffer.put(bytes);
        buffer.flip();
        return buffer;
    }

    public byte[] getSpirvBytes(String name) {
        return spirvCache.get(name);
    }

    public boolean hasShader(String name) {
        return compiledShaders.containsKey(name);
    }

    public int getShaderCount() {
        return compiledShaders.size();
    }

    public ShaderProgram compileFromSource(String name, String source, ShaderStage stage) {
        if (compiledShaders.containsKey(name)) {
            return compiledShaders.get(name);
        }

        byte[] spirvBytes = FSR3Native.compileGlslToSpirv(source, stage.getValue());

        if (spirvBytes == null || spirvBytes.length == 0) {
            LOGGER.error("Failed to compile shader: {}", name);
            return null;
        }

        ByteBuffer spirvBuffer = ByteBuffer.allocateDirect(spirvBytes.length);
        spirvBuffer.order(ByteOrder.nativeOrder());
        spirvBuffer.put(spirvBytes);
        spirvBuffer.flip();

        spirvCache.put(name, spirvBytes);

        long nativeHandle = FSR3Native.createShaderModule(
            spirvBuffer,
            spirvBytes.length,
            stage.getValue()
        );

        if (nativeHandle == 0) {
            LOGGER.error("Failed to create shader module for: {}", name);
            return null;
        }

        ShaderProgram program = new ShaderProgram(name, stage, spirvBuffer, nativeHandle);
        compiledShaders.put(name, program);

        LOGGER.info("Compiled shader: {} ({} bytes)", name, spirvBytes.length);
        return program;
    }

    public ShaderProgram loadFromResource(String resourceName, ShaderStage stage) {
        String shaderName = resourceName.replace(".spv", "").replace("/", "_");

        if (compiledShaders.containsKey(shaderName)) {
            return compiledShaders.get(shaderName);
        }

        try (InputStream is = getClass().getClassLoader().getResourceAsStream(resourceName)) {
            if (is == null) {
                LOGGER.error("Shader resource not found: {}", resourceName);
                return null;
            }

            byte[] spirvBytes = is.readAllBytes();
            ByteBuffer spirvBuffer = ByteBuffer.allocateDirect(spirvBytes.length);
            spirvBuffer.order(ByteOrder.nativeOrder());
            spirvBuffer.put(spirvBytes);
            spirvBuffer.flip();

            spirvCache.put(shaderName, spirvBytes);

            long nativeHandle = FSR3Native.createShaderModule(
                spirvBuffer,
                spirvBytes.length,
                stage.getValue()
            );

            if (nativeHandle == 0) {
                LOGGER.error("Failed to create shader module for resource: {}", resourceName);
                return null;
            }

            ShaderProgram program = new ShaderProgram(shaderName, stage, spirvBuffer, nativeHandle);
            compiledShaders.put(shaderName, program);

            LOGGER.info("Loaded shader from resource: {} ({} bytes)", resourceName, spirvBytes.length);
            return program;

        } catch (IOException e) {
            LOGGER.error("Failed to load shader resource: {}", resourceName, e);
            return null;
        }
    }

    public void reloadShaders() {
        LOGGER.info("Reloading all shaders...");

        for (ShaderProgram program : compiledShaders.values()) {
            program.destroy();
        }
        compiledShaders.clear();
        spirvCache.clear();

        try {
            loadPrecompiledShaders();
            LOGGER.info("Reloaded {} shaders", compiledShaders.size());
        } catch (Exception e) {
            LOGGER.error("Failed to reload shaders", e);
        }
    }

    public void destroy() {
        LOGGER.info("Destroying FSR3ShaderCompiler...");

        for (ShaderProgram program : compiledShaders.values()) {
            program.destroy();
        }

        compiledShaders.clear();
        spirvCache.clear();
        initialized = false;

        LOGGER.info("FSR3ShaderCompiler destroyed");
    }

    public boolean isInitialized() {
        return initialized;
    }

    public String getShaderDirectory() {
        return shaderDirectory;
    }

    public void setShaderDirectory(String directory) {
        this.shaderDirectory = directory;
    }

    public Map<String, ShaderProgram> getAllShaders() {
        return new HashMap<>(compiledShaders);
    }

    public static String getShaderStageName(ShaderStage stage) {
        switch (stage) {
            case VERTEX: return "vertex";
            case FRAGMENT: return "fragment";
            case COMPUTE: return "compute";
            case GEOMETRY: return "geometry";
            case TESSELLATION_CONTROL: return "tessellation_control";
            case TESSELLATION_EVALUATION: return "tessellation_evaluation";
            default: return "unknown";
        }
    }

    public String loadShaderSource(String shaderPath) {
        try {
            java.nio.file.Path path = java.nio.file.Paths.get(shaderDirectory, shaderPath);
            return new String(java.nio.file.Files.readAllBytes(path));
        } catch (Exception e) {
            LOGGER.error("Failed to load shader source: {}", shaderPath, e);
            return null;
        }
    }

    public ShaderProgram compileComputeShader(String source, String name) {
        return compileFromSource(name, source, ShaderStage.COMPUTE);
    }
}
