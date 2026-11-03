package com.framegeneration.fsr3;

import java.io.InputStream;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL43;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3ShaderManager - manager for framegeneration
 * @details Provides functionality for the FSR3ShaderManager module.
 */
public class FSR3ShaderManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/ShaderManager");

    private static volatile FSR3ShaderManager instance;
    private static final Object LOCK = new Object();

    private static final int SHADER_LOG_BUFFER_SIZE = 4096;

    private final Map<String, Integer> shaderPrograms = new ConcurrentHashMap<>();

    private final Map<String, String> shaderSources = new ConcurrentHashMap<>();

    public enum ShaderType {
        COMPUTE,
        VERTEX,
        FRAGMENT
    }

    public static final String MOTION_VECTOR_COMPUTE = "motion_vector_compute";
    public static final String REACTIVE_MASK_COMPUTE = "reactive_mask_compute";
    public static final String DEPTH_LINEARIZE_COMPUTE = "depth_linearize_compute";
    public static final String UI_COMPOSITE_VERTEX = "ui_composite_vertex";
    public static final String UI_COMPOSITE_FRAGMENT = "ui_composite_fragment";

    private volatile boolean initialized = false;
    private volatile String currentProgramName = null;

    public static FSR3ShaderManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ShaderManager();
                }
            }
        }
        return instance;
    }

    private FSR3ShaderManager() {
    }

    public void initialize() {
        if (initialized) {
            return;
        }

        LOGGER.info("🚀 FSR3...");

        loadAllShaders();

        initialized = true;
        LOGGER.info("✅ FSR3， {} ", shaderPrograms.size());
    }

    private void loadAllShaders() {
        loadComputeShader(MOTION_VECTOR_COMPUTE, "/shaders/motion_vector_compute.comp");
        loadComputeShader(REACTIVE_MASK_COMPUTE, "/shaders/reactive_mask_compute.comp");
        loadComputeShader(DEPTH_LINEARIZE_COMPUTE, "/shaders/depth_linearize.comp");

        loadVertexShader(UI_COMPOSITE_VERTEX, "/shaders/ui_composite.vert");
        loadFragmentShader(UI_COMPOSITE_FRAGMENT, "/shaders/ui_composite.frag");
    }

    public int loadComputeShader(String name, String path) {
        String source = loadShaderSource(path);
        if (source == null) {
            LOGGER.error("❌ : {}", name);
            return 0;
        }

        int program = compileComputeShader(name, source);
        if (program != 0) {
            shaderPrograms.put(name, program);
            shaderSources.put(name, source);
            LOGGER.info("✅ : {} -> {}", name, program);
        } else {
            source = null;
        }

        return program;
    }

    public int loadVertexShader(String name, String path) {
        String source = loadShaderSource(path);
        if (source == null) {
            LOGGER.warn("⚠️ : {}，", name);
            source = getDefaultVertexShader();
        }

        int shader = GL20.glCreateShader(GL20.GL_VERTEX_SHADER);
        if (shader == 0) {
            LOGGER.error("[loadVertexShader] glCreateShader failed for {}", name);
            shaderSources.put(name, source);
            return 0;
        }
        GL20.glShaderSource(shader, source);
        GL20.glCompileShader(shader);

        if (GL20.glGetShaderi(shader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(shader, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌  [{}]: {}", name, log);
            GL20.glDeleteShader(shader);
            shaderSources.put(name, source);
            return 0;
        }

        int program = GL20.glCreateProgram();
        if (program == 0) {
            LOGGER.error("[loadVertexShader] glCreateProgram failed for {}", name);
            GL20.glDeleteShader(shader);
            shaderSources.put(name, source);
            return 0;
        }
        GL20.glAttachShader(program, shader);
        GL20.glLinkProgram(program);

        if (GL20.glGetProgrami(program, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(program, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌  [{}]: {}", name, log);
            GL20.glDeleteProgram(program);
            GL20.glDeleteShader(shader);
            shaderSources.put(name, source);
            return 0;
        }

        GL20.glDetachShader(program, shader);
        GL20.glDeleteShader(shader);

        shaderPrograms.put(name, program);
        shaderSources.put(name, source);
        LOGGER.info("✅ : {} -> {}", name, program);

        return program;
    }

    public int loadFragmentShader(String name, String path) {
        String source = loadShaderSource(path);
        if (source == null) {
            LOGGER.warn("⚠️ : {}，", name);
            source = getDefaultFragmentShader();
        }

        int shader = GL20.glCreateShader(GL20.GL_FRAGMENT_SHADER);
        if (shader == 0) {
            LOGGER.error("[loadFragmentShader] glCreateShader failed for {}", name);
            shaderSources.put(name, source);
            return 0;
        }
        GL20.glShaderSource(shader, source);
        GL20.glCompileShader(shader);

        if (GL20.glGetShaderi(shader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(shader, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌  [{}]: {}", name, log);
            GL20.glDeleteShader(shader);
            shaderSources.put(name, source);
            return 0;
        }

        int program = GL20.glCreateProgram();
        if (program == 0) {
            LOGGER.error("[loadFragmentShader] glCreateProgram failed for {}", name);
            GL20.glDeleteShader(shader);
            shaderSources.put(name, source);
            return 0;
        }
        GL20.glAttachShader(program, shader);
        GL20.glLinkProgram(program);

        if (GL20.glGetProgrami(program, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(program, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌  [{}]: {}", name, log);
            GL20.glDeleteProgram(program);
            GL20.glDeleteShader(shader);
            shaderSources.put(name, source);
            return 0;
        }

        GL20.glDetachShader(program, shader);
        GL20.glDeleteShader(shader);

        shaderPrograms.put(name, program);
        shaderSources.put(name, source);
        LOGGER.info("✅ : {} -> {}", name, program);

        return program;
    }

    private String loadShaderSource(String path) {
        try {
            InputStream is = getClass().getResourceAsStream(path);
            if (is == null) {
                LOGGER.warn("Shader source not found: {}, using fallback", path);
                return getFallbackShaderSource(path);
            }

            try (is;
                 java.util.Scanner scanner = new java.util.Scanner(is, "UTF-8")) {
                scanner.useDelimiter("\\A");
                return scanner.hasNext() ? scanner.next() : "";
            }

        } catch (Exception e) {
            LOGGER.error(": {}", path, e);
            return getFallbackShaderSource(path);
        }
    }

    private String getFallbackShaderSource(String path) {
        if (path.contains("motion_vector")) {
            return getMotionVectorComputeShader();
        } else if (path.contains("reactive_mask")) {
            return getReactiveMaskComputeShader();
        } else if (path.contains("depth_linearize")) {
            return getDepthLinearizeComputeShader();
        } else if (path.contains("ui_composite")) {
            if (path.endsWith(".vert")) {
                return getUICompositeVertexShader();
            } else {
                return getUICompositeFragmentShader();
            }
        }
        return getDefaultPassthroughShader();
    }

    private String getMotionVectorComputeShader() {
        return "#version 430 core\n" +
               "layout(local_size_x = 8, local_size_y = 8) in;\n" +
               "layout(rg16f, binding = 0) writeonly uniform image2D u_motionVectors;\n" +
               "uniform sampler2D u_depthTexture;\n" +
               "uniform vec2 u_resolution;\n" +
               "uniform mat4 u_currentViewProj;\n" +
               "uniform mat4 u_prevViewProj;\n" +
               "uniform vec2 u_jitterOffset;\n" +
               "uniform vec2 u_prevJitterOffset;\n" +
               "uniform float u_nearPlane;\n" +
               "uniform float u_farPlane;\n" +
               "uniform int u_frameId;\n" +
               "uniform bool u_depthInverted;\n" +
               "uniform bool u_depthInfinite;\n" +
               "\n" +
               "float linearizeDepth(float depth) {\n" +
               "    if (u_depthInverted) {\n" +
               "        if (u_depthInfinite) {\n" +
               "            return u_nearPlane / (depth + 0.0001);\n" +
               "        } else {\n" +
               "            return (u_nearPlane * u_farPlane) / (u_farPlane - depth * (u_farPlane - u_nearPlane));\n" +
               "        }\n" +
               "    } else {\n" +
               "        if (u_depthInfinite) {\n" +
               "            return u_nearPlane / (1.0 - depth + 0.0001);\n" +
               "        } else {\n" +
               "            return (u_nearPlane * u_farPlane) / (u_farPlane - depth * (u_farPlane - u_nearPlane));\n" +
               "        }\n" +
               "    }\n" +
               "}\n" +
               "\n" +
               "void main() {\n" +
               "    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);\n" +
               "    if (pixelCoord.x >= int(u_resolution.x) || pixelCoord.y >= int(u_resolution.y)) return;\n" +
               "    \n" +
               "    vec2 uv = (vec2(pixelCoord) + 0.5) / u_resolution;\n" +
               "    float depth = texture(u_depthTexture, uv).r;\n" +
               "    \n" +
               "    vec2 motion = vec2(0.0);\n" +
               "    \n" +
               "    if (depth > 0.0001 && depth < 0.9999) {\n" +
               "        float linearDepth = linearizeDepth(depth);\n" +
               "        vec4 currentPos = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);\n" +
               "        vec4 worldPos = inverse(u_currentViewProj) * currentPos;\n" +
               "        worldPos /= worldPos.w;\n" +
               "        vec4 prevPos = u_prevViewProj * worldPos;\n" +
               "        prevPos /= prevPos.w;\n" +
               "        motion = (currentPos.xy - prevPos.xy) * u_resolution * 0.5;\n" +
               "    }\n" +
               "    \n" +
               "    imageStore(u_motionVectors, pixelCoord, vec4(motion, 0.0, 1.0));\n" +
               "}\n";
    }

    private String getReactiveMaskComputeShader() {
        return "#version 430 core\n" +
               "layout(local_size_x = 8, local_size_y = 8) in;\n" +
               "layout(r8, binding = 0) writeonly uniform image2D u_reactiveMask;\n" +
               "uniform sampler2D u_colorTexture;\n" +
               "uniform sampler2D u_depthTexture;\n" +
               "uniform sampler2D u_previousDepthTexture;\n" +
               "uniform sampler2D u_motionVectorTexture;\n" +
               "uniform vec2 u_resolution;\n" +
               "uniform float u_transparencySensitivity;\n" +
               "uniform float u_motionSensitivity;\n" +
               "uniform float u_depthSensitivity;\n" +
               "uniform float u_particleThreshold;\n" +
               "uniform int u_frameId;\n" +
               "uniform bool u_depthInverted;\n" +
               "\n" +
               "void main() {\n" +
               "    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);\n" +
               "    if (pixelCoord.x >= int(u_resolution.x) || pixelCoord.y >= int(u_resolution.y)) return;\n" +
               "    \n" +
               "    vec2 uv = (vec2(pixelCoord) + 0.5) / u_resolution;\n" +
               "    \n" +
               "    vec4 color = texture(u_colorTexture, uv);\n" +
               "    float depth = texture(u_depthTexture, uv).r;\n" +
               "    float prevDepth = texture(u_previousDepthTexture, uv).r;\n" +
               "    vec2 motion = texture(u_motionVectorTexture, uv).xy;\n" +
               "    \n" +
               "    float mask = 0.0;\n" +
               "    \n" +
               "    float alpha = color.a;\n" +
               "    if (alpha > 0.01 && alpha < 0.99) {\n" +
               "        mask = (1.0 - abs(alpha - 0.5) * 2.0) * u_transparencySensitivity;\n" +
               "    }\n" +
               "    \n" +
               "    float depthDiff = abs(depth - prevDepth);\n" +
               "    if (depthDiff > 0.001) {\n" +
               "        mask = max(mask, depthDiff * u_depthSensitivity);\n" +
               "    }\n" +
               "    \n" +
               "    float motionMag = length(motion);\n" +
               "    if (motionMag > 1.0) {\n" +
               "        mask = max(mask, min(motionMag / 100.0, 1.0) * u_motionSensitivity);\n" +
               "    }\n" +
               "    \n" +
               "    float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));\n" +
               "    if (alpha > 0.1 && alpha < 0.9 && luminance > u_particleThreshold) {\n" +
               "        mask = max(mask, (1.0 - abs(alpha - 0.5) * 2.0) * luminance);\n" +
               "    }\n" +
               "    \n" +
               "    mask = clamp(mask, 0.0, 1.0);\n" +
               "    imageStore(u_reactiveMask, pixelCoord, vec4(mask, 0.0, 0.0, 1.0));\n" +
               "}\n";
    }

    private String getDepthLinearizeComputeShader() {
        return "#version 430 core\n" +
               "layout(local_size_x = 8, local_size_y = 8) in;\n" +
               "layout(r32f, binding = 0) writeonly uniform image2D u_linearDepth;\n" +
               "uniform sampler2D u_depthTexture;\n" +
               "uniform vec2 u_resolution;\n" +
               "uniform float u_nearPlane;\n" +
               "uniform float u_farPlane;\n" +
               "uniform bool u_depthInverted;\n" +
               "uniform bool u_depthInfinite;\n" +
               "\n" +
               "float linearizeDepth(float depth) {\n" +
               "    if (depth < 0.0001 || depth > 0.9999) {\n" +
               "        return u_depthInfinite ? 1e10 : u_farPlane;\n" +
               "    }\n" +
               "    \n" +
               "    if (u_depthInverted) {\n" +
               "        if (u_depthInfinite) {\n" +
               "            return u_nearPlane / (depth + 0.0001);\n" +
               "        } else {\n" +
               "            return (u_nearPlane * u_farPlane) / (u_farPlane - depth * (u_farPlane - u_nearPlane));\n" +
               "        }\n" +
               "    } else {\n" +
               "        if (u_depthInfinite) {\n" +
               "            return u_nearPlane / (1.0 - depth + 0.0001);\n" +
               "        } else {\n" +
               "            return (u_nearPlane * u_farPlane) / (u_farPlane - depth * (u_farPlane - u_nearPlane));\n" +
               "        }\n" +
               "    }\n" +
               "}\n" +
               "\n" +
               "void main() {\n" +
               "    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);\n" +
               "    if (pixelCoord.x >= int(u_resolution.x) || pixelCoord.y >= int(u_resolution.y)) return;\n" +
               "    \n" +
               "    vec2 uv = (vec2(pixelCoord) + 0.5) / u_resolution;\n" +
               "    float depth = texture(u_depthTexture, uv).r;\n" +
               "    float linear = linearizeDepth(depth);\n" +
               "    \n" +
               "    imageStore(u_linearDepth, pixelCoord, vec4(linear, 0.0, 0.0, 1.0));\n" +
               "}\n";
    }

    private String getUICompositeVertexShader() {
        return "#version 330 core\n" +
               "layout(location = 0) in vec2 a_position;\n" +
               "layout(location = 1) in vec2 a_texCoord;\n" +
               "out vec2 v_texCoord;\n" +
               "void main() {\n" +
               "    gl_Position = vec4(a_position, 0.0, 1.0);\n" +
               "    v_texCoord = a_texCoord;\n" +
               "}\n";
    }

    private String getUICompositeFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_sceneTexture;\n" +
               "uniform sampler2D u_uiTexture;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    vec4 scene = texture(u_sceneTexture, v_texCoord);\n" +
               "    vec4 ui = texture(u_uiTexture, v_texCoord);\n" +
               "    fragColor = mix(scene, ui, ui.a);\n" +
               "}\n";
    }

    private String getDefaultPassthroughShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_texture;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    fragColor = texture(u_texture, v_texCoord);\n" +
               "}\n";
    }

    private int compileComputeShader(String name, String source) {
        int shader = GL20.glCreateShader(GL43.GL_COMPUTE_SHADER);
        if (shader == 0) {
            LOGGER.error("[compileComputeShader] glCreateShader failed for {}", name);
            return 0;
        }
        GL20.glShaderSource(shader, source);
        GL20.glCompileShader(shader);

        if (GL20.glGetShaderi(shader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(shader, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌  [{}]: {}", name, log);
            GL20.glDeleteShader(shader);
            return 0;
        }

        int program = GL20.glCreateProgram();
        if (program == 0) {
            LOGGER.error("[compileComputeShader] glCreateProgram failed for {}", name);
            GL20.glDeleteShader(shader);
            return 0;
        }
        GL20.glAttachShader(program, shader);
        GL20.glLinkProgram(program);

        if (GL20.glGetProgrami(program, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(program, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌  [{}]: {}", name, log);
            GL20.glDeleteProgram(program);
            GL20.glDeleteShader(shader);
            return 0;
        }

        GL20.glDetachShader(program, shader);
        GL20.glDeleteShader(shader);

        return program;
    }

    public int compileProgram(String vertexSource, String fragmentSource) {
        int vertexShader = GL20.glCreateShader(GL20.GL_VERTEX_SHADER);
        if (vertexShader == 0) {
            LOGGER.error("[compileProgram] glCreateShader(GL_VERTEX_SHADER) failed");
            return 0;
        }
        GL20.glShaderSource(vertexShader, vertexSource);
        GL20.glCompileShader(vertexShader);

        if (GL20.glGetShaderi(vertexShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(vertexShader, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌ : {}", log);
            GL20.glDeleteShader(vertexShader);
            return 0;
        }

        int fragmentShader = GL20.glCreateShader(GL20.GL_FRAGMENT_SHADER);
        if (fragmentShader == 0) {
            LOGGER.error("[compileProgram] glCreateShader(GL_FRAGMENT_SHADER) failed");
            GL20.glDeleteShader(vertexShader);
            return 0;
        }
        GL20.glShaderSource(fragmentShader, fragmentSource);
        GL20.glCompileShader(fragmentShader);

        if (GL20.glGetShaderi(fragmentShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(fragmentShader, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌ : {}", log);
            GL20.glDeleteShader(vertexShader);
            GL20.glDeleteShader(fragmentShader);
            return 0;
        }

        int program = GL20.glCreateProgram();
        if (program == 0) {
            LOGGER.error("[compileProgram] glCreateProgram failed");
            GL20.glDeleteShader(vertexShader);
            GL20.glDeleteShader(fragmentShader);
            return 0;
        }
        GL20.glAttachShader(program, vertexShader);
        GL20.glAttachShader(program, fragmentShader);
        GL20.glLinkProgram(program);

        if (GL20.glGetProgrami(program, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(program, SHADER_LOG_BUFFER_SIZE);
            LOGGER.error("❌ : {}", log);
            GL20.glDeleteProgram(program);
            GL20.glDeleteShader(vertexShader);
            GL20.glDeleteShader(fragmentShader);
            return 0;
        }

        GL20.glDetachShader(program, vertexShader);
        GL20.glDetachShader(program, fragmentShader);
        GL20.glDeleteShader(vertexShader);
        GL20.glDeleteShader(fragmentShader);

        return program;
    }

    public void cleanup() {
        for (int program : shaderPrograms.values()) {
            if (program != 0 && GL20.glIsProgram(program)) {
                int[] shaders = getAttachedShaders(program);
                if (shaders != null) {
                    for (int shader : shaders) {
                        GL20.glDetachShader(program, shader);
                        GL20.glDeleteShader(shader);
                    }
                }
                GL20.glDeleteProgram(program);
            }
        }
        shaderPrograms.clear();
        shaderSources.clear();
        initialized = false;
    }

    private int[] getAttachedShaders(int program) {
        try {
            int count = GL20.glGetProgrami(program, GL20.GL_ATTACHED_SHADERS);
            if (count <= 0) {
                return null;
            }
            java.nio.IntBuffer shadersBuffer = org.lwjgl.BufferUtils.createIntBuffer(count);
            java.nio.IntBuffer countBuffer = org.lwjgl.BufferUtils.createIntBuffer(1);
            countBuffer.put(0, count);
            GL20.glGetAttachedShaders(program, countBuffer, shadersBuffer);
            int[] shaders = new int[count];
            for (int i = 0; i < count; i++) {
                shaders[i] = shadersBuffer.get(i);
            }
            return shaders;
        } catch (Exception e) {
            LOGGER.error("[getAttachedShaders] Failed to get attached shaders: {}", e.getMessage());
            return null;
        }
    }

    public int getProgram(String name) {
        return shaderPrograms.getOrDefault(name, 0);
    }

    public String getShaderSource(String name) {
        return shaderSources.get(name);
    }

    public void useProgram(String name) {
        int program = getProgram(name);
        if (program != 0) {
            GL20.glUseProgram(program);
        }
    }

    public void stopProgram() {
        GL20.glUseProgram(0);
        currentProgramName = null;
    }

    public void useShader(String name) {
        useProgram(name);
        currentProgramName = name;
    }

    public void stopShader() {
        stopProgram();
    }

    public void setUniform(String uniformName, int value) {
        if (currentProgramName == null) return;
        setUniformInt(currentProgramName, uniformName, value);
    }

    public void setUniform(String uniformName, float value) {
        if (currentProgramName == null) return;
        setUniformFloat(currentProgramName, uniformName, value);
    }

    public void setUniform(String uniformName, float x, float y) {
        if (currentProgramName == null) return;
        setUniformVec2(currentProgramName, uniformName, x, y);
    }

    public void setUniformInt(String programName, String uniformName, int value) {
        int program = getProgram(programName);
        if (program == 0) {
            LOGGER.warn("[setUniformInt] Shader program '{}' not found or invalid", programName);
            return;
        }

        int location = GL20.glGetUniformLocation(program, uniformName);
        if (location == -1) {
            LOGGER.debug("[setUniformInt] Uniform '{}' not found in program '{}'", uniformName, programName);
            return;
        }
        GL20.glUniform1i(location, value);
    }

    public void setUniformFloat(String programName, String uniformName, float value) {
        int program = getProgram(programName);
        if (program == 0) {
            LOGGER.warn("[setUniformFloat] Shader program '{}' not found or invalid", programName);
            return;
        }

        int location = GL20.glGetUniformLocation(program, uniformName);
        if (location == -1) {
            LOGGER.debug("[setUniformFloat] Uniform '{}' not found in program '{}'", uniformName, programName);
            return;
        }
        GL20.glUniform1f(location, value);
    }

    public void setUniformVec2(String programName, String uniformName, float x, float y) {
        int program = getProgram(programName);
        if (program == 0) {
            LOGGER.warn("[setUniformVec2] Shader program '{}' not found or invalid", programName);
            return;
        }

        int location = GL20.glGetUniformLocation(program, uniformName);
        if (location == -1) {
            LOGGER.debug("[setUniformVec2] Uniform '{}' not found in program '{}'", uniformName, programName);
            return;
        }
        GL20.glUniform2f(location, x, y);
    }

    private String getDefaultVertexShader() {
        return "#version 330 core\n" +
               "layout(location = 0) in vec2 a_position;\n" +
               "layout(location = 1) in vec2 a_texCoord;\n" +
               "out vec2 v_texCoord;\n" +
               "void main() {\n" +
               "    gl_Position = vec4(a_position, 0.0, 1.0);\n" +
               "    v_texCoord = a_texCoord;\n" +
               "}\n";
    }

    private String getDefaultFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_texture;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    fragColor = texture(u_texture, v_texCoord);\n" +
               "}\n";
    }

    public boolean hasShader(String name) {
        return shaderPrograms.containsKey(name);
    }

    public int getShaderCount() {
        return shaderPrograms.size();
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void reload() {
        LOGGER.info("...");
        cleanup();
        initialize();
    }
}
