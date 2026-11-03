package com.framegeneration.render;

import java.io.BufferedReader;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.FloatBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Map;
import java.util.Optional;
import java.util.concurrent.ConcurrentHashMap;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL30;
import org.slf4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.mojang.blaze3d.platform.GlStateManager;
import com.mojang.blaze3d.systems.RenderSystem;
import com.mojang.logging.LogUtils;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;
import net.minecraft.resources.ResourceLocation;
import net.minecraft.server.packs.resources.Resource;
import net.minecraft.server.packs.resources.ResourceManager;

/**
 * @brief FSRShaderManager - manager for framegeneration
 * @details Provides functionality for the FSRShaderManager module.
 */
public class FSRShaderManager {

    private static com.mojang.blaze3d.vertex.BufferBuilder getBufferBuilder() {
        try {
            return new com.mojang.blaze3d.vertex.BufferBuilder(256);
        } catch (Exception e) {
            LOGGER.warn("Failed to create BufferBuilder: {} - {}", e.getClass().getName(), e.getMessage());
            return null;
        }
    }

    private static final Logger LOGGER = LogUtils.getLogger();
    private static volatile FSRShaderManager instance;
    private static final Object LOCK = new Object();

    private int fsr3ShaderProgram = 0;
    private int fsr4ShaderProgram = 0;
    private int fsrRCASShaderProgram = 0;

    private final Map<String, Integer> shaderPrograms = new ConcurrentHashMap<>();
    private int currentProgram = 0;

    public static FSRShaderManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSRShaderManager();
                }
            }
        }
        return instance;
    }

    private FSRShaderManager() {
    }

    public void initialize() {
        if (shaderPrograms.isEmpty()) {
            loadShaders();
        }
    }

    private void loadShaders() {
        try {
            fsr3ShaderProgram = loadShader("fsr_easu");
            fsr4ShaderProgram = loadShader("fsr2_upscale");
            fsrRCASShaderProgram = loadShader("fsr_rcas");

            shaderPrograms.put("fsr_easu", fsr3ShaderProgram);
            shaderPrograms.put("fsr2_upscale", fsr4ShaderProgram);
            shaderPrograms.put("fsr_rcas", fsrRCASShaderProgram);

            shaderPrograms.put("fsr_motion_vectors", loadShader("fsr_motion_vectors"));
            shaderPrograms.put("fsr_temporal", loadShader("fsr_temporal"));
            shaderPrograms.put("fsr_optical_flow", loadShader("fsr_optical_flow"));
            shaderPrograms.put("fsr_frame_interpolation", loadShader("fsr_frame_interpolation"));
        } catch (Exception e) {
            LOGGER.error(": {}", e.getMessage(), e);
        }
    }

    private int loadShader(String shaderName) {
        try {
            ResourceLocation fragmentShaderLoc = ResourceLocation.parse(FSR3Constants.MOD_ID + ":shaders/" + shaderName + ".fsh");

            String fragmentSource = readShaderSource(fragmentShaderLoc);
            if (fragmentSource == null) {
                LOGGER.error("FSRShaderManager: Failed to load fragment shader: {}", shaderName);
                return 0;
            }

            String vertexSource = "#version 330 core\n" +
                "layout(location = 0) in vec3 a_Position;\n" +
                "layout(location = 1) in vec2 a_TexCoord;\n" +
                "out vec2 v_TexCoord;\n" +
                "void main() {\n" +
                "    gl_Position = vec4(a_Position.xy, 0.0, 1.0);\n" +
                "    v_TexCoord = a_TexCoord;\n" +
                "}\n";

            int vs = compileStage(GL20.GL_VERTEX_SHADER, vertexSource, "default_vertex");
            int fs = compileStage(GL20.GL_FRAGMENT_SHADER, fragmentSource, fragmentShaderLoc.toString());
            if (vs == 0 || fs == 0) {
                if (vs != 0) GL20.glDeleteShader(vs);
                if (fs != 0) GL20.glDeleteShader(fs);
                return 0;
            }

            int program = GL20.glCreateProgram();
            GL20.glAttachShader(program, vs);
            GL20.glAttachShader(program, fs);
            GL20.glLinkProgram(program);

            int linkStatus = GL20.glGetProgrami(program, GL20.GL_LINK_STATUS);
            if (linkStatus == 0) {
                String log = GL20.glGetProgramInfoLog(program);
                LOGGER.error("FSRShaderManager: Failed to link program {}: {}", shaderName, log);
                GL20.glDeleteProgram(program);
                program = 0;
            }

            GL20.glDetachShader(program, vs);
            GL20.glDetachShader(program, fs);
            GL20.glDeleteShader(vs);
            GL20.glDeleteShader(fs);

            return program;
        } catch (Exception e) {
            LOGGER.error("FSRShaderManager: Failed to load shader {}", shaderName, e);
            return 0;
        }
    }

    private String readShaderSource(ResourceLocation loc) {
        try {
            Minecraft mc = Minecraft.getInstance();
            if (mc == null) {
                LOGGER.warn("FSRShaderManager: Minecraft instance is null, using fallback shader");
                return getFallbackShaderSource(loc);
            }

            ResourceManager resourceManager = mc.getResourceManager();

            if (resourceManager == null) {
                LOGGER.warn("FSRShaderManager: ResourceManager is null, using fallback shader");
                return getFallbackShaderSource(loc);
            }

            String source = tryLoadFromResourceManager(resourceManager, loc);

            if (source != null) {
                return source;
            }

            return getFallbackShaderSource(loc);
        } catch (Exception e) {
            LOGGER.error("FSRShaderManager: Failed to read shader source: {}", loc, e);
            return getFallbackShaderSource(loc);
        }
    }

    private String tryLoadFromResourceManager(ResourceManager resourceManager, ResourceLocation loc) {
        try {
            Optional<Resource> resourceOpt = resourceManager.getResource(loc);
            if (resourceOpt.isEmpty()) {
                LOGGER.debug("FSRShaderManager: Shader resource not found: {}", loc);
                return null;
            }

            Resource resource = resourceOpt.get();
            InputStream in = resource.open();
            if (in == null) return null;

            try (BufferedReader reader = new BufferedReader(new InputStreamReader(in, StandardCharsets.UTF_8))) {
                StringBuilder sb = new StringBuilder();
                String line;
                while ((line = reader.readLine()) != null) {
                    sb.append(line).append('\n');
                }
                return sb.toString();
            }
        } catch (Exception e) {
            LOGGER.debug("FSRShaderManager: Failed to get resource: {} - {}", loc, e.getMessage());
            return null;
        }
    }

    private String extractShaderName(ResourceLocation loc) {
        String path = getPathFromResourceLocation(loc);
        int lastSlash = path.lastIndexOf('/');
        if (lastSlash >= 0) {
            return path.substring(lastSlash + 1);
        }
        return path;
    }

    private String getPathFromResourceLocation(ResourceLocation loc) {
        return loc.getPath();
    }

    private String getFallbackShaderSource(ResourceLocation loc) {
        String shaderName = extractShaderName(loc);

        if (shaderName.endsWith(".vsh") || shaderName.endsWith(".vert")) {
            return getFallbackVertexShader();
        }

        switch (shaderName) {
            case "fsr_easu":
            case "fsr_easu.fsh":
                return getFSREASUFragmentShader();
            case "fsr2_upscale":
            case "fsr2_upscale.fsh":
                return getFSR2UpscaleFragmentShader();
            case "fsr_rcas":
            case "fsr_rcas.fsh":
                return getFSRRCASFragmentShader();
            case "fsr_motion_vectors":
            case "fsr_motion_vectors.fsh":
                return getMotionVectorsFragmentShader();
            case "fsr_temporal":
            case "fsr_temporal.fsh":
                return getTemporalFragmentShader();
            case "fsr_optical_flow":
            case "fsr_optical_flow.fsh":
                return getOpticalFlowFragmentShader();
            case "fsr_frame_interpolation":
            case "fsr_frame_interpolation.fsh":
                return getFrameInterpolationFragmentShader();
            default:
                LOGGER.warn("FSRShaderManager: Unknown shader {}, using default passthrough", shaderName);
                return getDefaultPassthroughShader();
        }
    }

    private String getFallbackVertexShader() {
        return "#version 330 core\n" +
               "layout(location = 0) in vec2 a_position;\n" +
               "layout(location = 1) in vec2 a_texCoord;\n" +
               "out vec2 v_texCoord;\n" +
               "void main() {\n" +
               "    gl_Position = vec4(a_position, 0.0, 1.0);\n" +
               "    v_texCoord = a_texCoord;\n" +
               "}\n";
    }

    private String getFSREASUFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_InputColor;\n" +
               "uniform vec2 u_InputSize;\n" +
               "uniform vec2 u_OutputSize;\n" +
               "out vec4 fragColor;\n" +
               "\n" +
               "vec3 fsrEasuTap(vec3 a, float b, float c) {\n" +
               "    return a * b * c;\n" +
               "}\n" +
               "\n" +
               "void main() {\n" +
               "    vec2 uv = v_texCoord;\n" +
               "    vec2 srcSize = u_InputSize;\n" +
               "    vec2 dstSize = u_OutputSize;\n" +
               "    \n" +
               "    vec2 srcUV = uv * (srcSize / dstSize);\n" +
               "    \n" +
               "    vec2 pos = srcUV * srcSize - 0.5;\n" +
               "    vec2 posFrac = fract(pos);\n" +
               "    vec2 posInt = floor(pos);\n" +
               "    \n" +
               "    vec2 w0 = 1.0 - posFrac;\n" +
               "    vec2 w1 = posFrac;\n" +
               "    \n" +
               "    vec2 wA = w0 * w0 * w0;\n" +
               "    vec2 wB = w1 * w1 * w1;\n" +
               "    vec2 wC = w0 * w0 * (3.0 - 2.0 * w0);\n" +
               "    vec2 wD = w1 * w1 * (3.0 - 2.0 * w1);\n" +
               "    \n" +
               "    float weightSum = (wC.x + wD.x) * (wC.y + wD.y);\n" +
               "    \n" +
               "    vec2 texelSize = 1.0 / srcSize;\n" +
               "    vec2 basePos = (posInt + 0.5) / srcSize;\n" +
               "    \n" +
               "    vec3 c00 = texture(u_InputColor, basePos + vec2(-texelSize.x, -texelSize.y)).rgb;\n" +
               "    vec3 c10 = texture(u_InputColor, basePos + vec2(0.0, -texelSize.y)).rgb;\n" +
               "    vec3 c20 = texture(u_InputColor, basePos + vec2(texelSize.x, -texelSize.y)).rgb;\n" +
               "    vec3 c30 = texture(u_InputColor, basePos + vec2(texelSize.x * 2.0, -texelSize.y)).rgb;\n" +
               "    \n" +
               "    vec3 c01 = texture(u_InputColor, basePos + vec2(-texelSize.x, 0.0)).rgb;\n" +
               "    vec3 c11 = texture(u_InputColor, basePos + vec2(0.0, 0.0)).rgb;\n" +
               "    vec3 c21 = texture(u_InputColor, basePos + vec2(texelSize.x, 0.0)).rgb;\n" +
               "    vec3 c31 = texture(u_InputColor, basePos + vec2(texelSize.x * 2.0, 0.0)).rgb;\n" +
               "    \n" +
               "    vec3 c02 = texture(u_InputColor, basePos + vec2(-texelSize.x, texelSize.y)).rgb;\n" +
               "    vec3 c12 = texture(u_InputColor, basePos + vec2(0.0, texelSize.y)).rgb;\n" +
               "    vec3 c22 = texture(u_InputColor, basePos + vec2(texelSize.x, texelSize.y)).rgb;\n" +
               "    vec3 c32 = texture(u_InputColor, basePos + vec2(texelSize.x * 2.0, texelSize.y)).rgb;\n" +
               "    \n" +
               "    vec3 c03 = texture(u_InputColor, basePos + vec2(-texelSize.x, texelSize.y * 2.0)).rgb;\n" +
               "    vec3 c13 = texture(u_InputColor, basePos + vec2(0.0, texelSize.y * 2.0)).rgb;\n" +
               "    vec3 c23 = texture(u_InputColor, basePos + vec2(texelSize.x, texelSize.y * 2.0)).rgb;\n" +
               "    vec3 c33 = texture(u_InputColor, basePos + vec2(texelSize.x * 2.0, texelSize.y * 2.0)).rgb;\n" +
               "    \n" +
               "    vec3 edgeN = c12 - c02;\n" +
               "    vec3 edgeS = c12 - c22;\n" +
               "    vec3 edgeW = c12 - c11;\n" +
               "    vec3 edgeE = c12 - c13;\n" +
               "    \n" +
               "    float edgeNS = dot(edgeN, vec3(0.25)) + dot(edgeS, vec3(0.25));\n" +
               "    float edgeWE = dot(edgeW, vec3(0.25)) + dot(edgeE, vec3(0.25));\n" +
               "    \n" +
               "    float edgeWeight = 1.0 / (1.0 + abs(edgeNS) + abs(edgeWE));\n" +
               "    \n" +
               "    vec3 row0 = mix(mix(c00, c10, wD.x), mix(c20, c30, wD.x), wD.y);\n" +
               "    vec3 row1 = mix(mix(c01, c11, wC.x), mix(c21, c31, wC.x), wC.y);\n" +
               "    vec3 row2 = mix(mix(c02, c12, wC.x), mix(c22, c32, wC.x), wC.y);\n" +
               "    vec3 row3 = mix(mix(c03, c13, wD.x), mix(c23, c33, wD.x), wD.y);\n" +
               "    \n" +
               "    vec3 result = mix(mix(row0, row1, wC.y), mix(row2, row3, wD.y), 0.5);\n" +
               "    \n" +
               "    vec3 center = c12;\n" +
               "    vec3 sharpened = center + (center - result) * edgeWeight * 0.5;\n" +
               "    \n" +
               "    fragColor = vec4(clamp(sharpened, 0.0, 1.0), 1.0);\n" +
               "}\n";
    }

    private String getFSR2UpscaleFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_InputColor;\n" +
               "uniform sampler2D u_InputDepth;\n" +
               "uniform sampler2D u_MotionVectors;\n" +
               "uniform sampler2D u_HistoryColor;\n" +
               "uniform sampler2D u_HistoryDepth;\n" +
               "uniform vec2 u_InputSize;\n" +
               "uniform vec2 u_OutputSize;\n" +
               "uniform float u_JitterX;\n" +
               "uniform float u_JitterY;\n" +
               "uniform int u_FrameIndex;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    vec2 uv = v_texCoord;\n" +
               "    vec2 jitter = vec2(u_JitterX, u_JitterY) / u_OutputSize;\n" +
               "    vec2 jitteredUV = uv - jitter;\n" +
               "    vec4 currentColor = texture(u_InputColor, jitteredUV);\n" +
               "    vec4 historyColor = texture(u_HistoryColor, uv);\n" +
               "    vec2 motion = texture(u_MotionVectors, uv).xy;\n" +
               "    vec2 prevUV = uv - motion / u_OutputSize;\n" +
               "    vec4 reprojectedHistory = texture(u_HistoryColor, prevUV);\n" +
               "    float blendFactor = 0.9;\n" +
               "    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0) {\n" +
               "        blendFactor = 0.0;\n" +
               "    }\n" +
               "    fragColor = mix(currentColor, reprojectedHistory, blendFactor);\n" +
               "}\n";
    }

    private String getFSRRCASFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_InputTexture;\n" +
               "uniform vec2 u_InputSize;\n" +
               "uniform vec2 u_OutputSize;\n" +
               "uniform float u_Sharpness;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    vec2 uv = v_texCoord;\n" +
               "    vec2 texelSize = 1.0 / u_InputSize;\n" +
               "    vec4 center = texture(u_InputTexture, uv);\n" +
               "    vec4 left = texture(u_InputTexture, uv - vec2(texelSize.x, 0.0));\n" +
               "    vec4 right = texture(u_InputTexture, uv + vec2(texelSize.x, 0.0));\n" +
               "    vec4 top = texture(u_InputTexture, uv + vec2(0.0, texelSize.y));\n" +
               "    vec4 bottom = texture(u_InputTexture, uv - vec2(0.0, texelSize.y));\n" +
               "    vec4 minVal = min(center, min(min(left, right), min(top, bottom)));\n" +
               "    vec4 maxVal = max(center, max(max(left, right), max(top, bottom)));\n" +
               "    vec4 range = maxVal - minVal;\n" +
               "    float sharpness = clamp(u_Sharpness, 0.0, 1.0);\n" +
               "    vec4 sharpened = center + (center - (left + right + top + bottom) * 0.25) * sharpness;\n" +
               "    fragColor = clamp(sharpened, minVal, maxVal);\n" +
               "}\n";
    }

    private String getMotionVectorsFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_DepthTexture;\n" +
               "uniform mat4 u_CurrentViewProj;\n" +
               "uniform mat4 u_PrevViewProj;\n" +
               "uniform vec2 u_Resolution;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    float depth = texture(u_DepthTexture, v_texCoord).r;\n" +
               "    vec2 motion = vec2(0.0);\n" +
               "    if (depth > 0.0001 && depth < 0.9999) {\n" +
               "        vec4 currentPos = vec4(v_texCoord * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);\n" +
               "        vec4 worldPos = inverse(u_CurrentViewProj) * currentPos;\n" +
               "        worldPos /= worldPos.w;\n" +
               "        vec4 prevPos = u_PrevViewProj * worldPos;\n" +
               "        prevPos /= prevPos.w;\n" +
               "        motion = (currentPos.xy - prevPos.xy) * u_Resolution * 0.5;\n" +
               "    }\n" +
               "    fragColor = vec4(motion, 0.0, 1.0);\n" +
               "}\n";
    }

    private String getTemporalFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_CurrentFrame;\n" +
               "uniform sampler2D u_HistoryFrame;\n" +
               "uniform sampler2D u_MotionVectors;\n" +
               "uniform float u_BlendFactor;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    vec4 current = texture(u_CurrentFrame, v_texCoord);\n" +
               "    vec2 motion = texture(u_MotionVectors, v_texCoord).xy;\n" +
               "    vec2 prevUV = v_texCoord - motion;\n" +
               "    vec4 history = texture(u_HistoryFrame, prevUV);\n" +
               "    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0) {\n" +
               "        fragColor = current;\n" +
               "    } else {\n" +
               "        fragColor = mix(current, history, u_BlendFactor);\n" +
               "    }\n" +
               "}\n";
    }

    private String getOpticalFlowFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_CurrentFrame;\n" +
               "uniform sampler2D u_PrevFrame;\n" +
               "uniform vec2 u_Resolution;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    vec3 current = texture(u_CurrentFrame, v_texCoord).rgb;\n" +
               "    vec3 prev = texture(u_PrevFrame, v_texCoord).rgb;\n" +
               "    vec3 diff = current - prev;\n" +
               "    vec2 flow = vec2(dot(diff, vec3(0.299, 0.587, 0.114)));\n" +
               "    fragColor = vec4(flow * u_Resolution * 0.01, 0.0, 1.0);\n" +
               "}\n";
    }

    private String getFrameInterpolationFragmentShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_CurrentFrame;\n" +
               "uniform sampler2D u_PreviousFrame;\n" +
               "uniform sampler2D u_OpticalFlow;\n" +
               "uniform float u_InterpolationFactor;\n" +
               "uniform vec2 u_Resolution;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    vec4 current = texture(u_CurrentFrame, v_texCoord);\n" +
               "    vec4 previous = texture(u_PreviousFrame, v_texCoord);\n" +
               "    vec2 flow = texture(u_OpticalFlow, v_texCoord).xy;\n" +
               "    vec2 warpedUV = v_texCoord + flow * u_InterpolationFactor / u_Resolution;\n" +
               "    vec4 warpedPrev = texture(u_PreviousFrame, warpedUV);\n" +
               "    fragColor = mix(warpedPrev, current, u_InterpolationFactor);\n" +
               "}\n";
    }

    private String getDefaultPassthroughShader() {
        return "#version 330 core\n" +
               "in vec2 v_texCoord;\n" +
               "uniform sampler2D u_InputColor;\n" +
               "out vec4 fragColor;\n" +
               "void main() {\n" +
               "    fragColor = texture(u_InputColor, v_texCoord);\n" +
               "}\n";
    }

    private int compileStage(int stage, String source, String debugName) {
        int shader = GL20.glCreateShader(stage);
        GL20.glShaderSource(shader, source);
        GL20.glCompileShader(shader);

        int status = GL20.glGetShaderi(shader, GL20.GL_COMPILE_STATUS);
        if (status == 0) {
            String log = GL20.glGetShaderInfoLog(shader);
            LOGGER.error("FSRShaderManager: Failed to compile {}: {}", debugName, log);
            GL20.glDeleteShader(shader);
            return 0;
        }

        return shader;
    }

    public void bindFSR3Shader() {
        if (fsr3ShaderProgram > 0) {
            useProgram(fsr3ShaderProgram);
        } else {
            setPositionTexShader();
        }
    }

    public void bindFSR4Shader() {
        if (fsr4ShaderProgram > 0) {
            useProgram(fsr4ShaderProgram);
        } else {
            setPositionTexShader();
        }
    }

    public void bindRCASShader() {
        if (fsrRCASShaderProgram > 0) {
            useProgram(fsrRCASShaderProgram);
        } else {
            setPositionTexShader();
        }
    }

    private void setPositionTexShader() {
        try {
            RenderSystem.setShader(() -> GameRenderer.getPositionTexShader());
        } catch (Exception e) {
            LOGGER.debug("Failed to set position tex shader: {}", e.getMessage());
        }
    }

    public void renderFSR3(int inputTexture) {
        if (currentProgram == 0 || inputTexture <= 0) {
            LOGGER.warn("Cannot render FSR3: program={}, texture={}", currentProgram, inputTexture);
            return;
        }

        try {
            GlStateManager._disableDepthTest();
            GlStateManager._disableBlend();

            RenderSystem.setShaderTexture(0, inputTexture);

            int inputTextureLoc = GL20.glGetUniformLocation(currentProgram, "u_InputTexture");
            int inputSizeLoc = GL20.glGetUniformLocation(currentProgram, "u_InputSize");
            int outputSizeLoc = GL20.glGetUniformLocation(currentProgram, "u_OutputSize");

            if (inputTextureLoc >= 0) {
                GL20.glUniform1i(inputTextureLoc, 0);
            }
            if (inputSizeLoc >= 0) {
                GL20.glUniform2f(inputSizeLoc, (float)lastInputWidth, (float)lastInputHeight);
            }
            if (outputSizeLoc >= 0) {
                GL20.glUniform2f(outputSizeLoc, (float)lastOutputWidth, (float)lastOutputHeight);
            }

            renderFullscreenQuadWithShader();

            LOGGER.debug("FSR3 render completed for texture {}", inputTexture);

        } catch (Exception e) {
            LOGGER.error("Error during FSR3 rendering", e);
        } finally {
            GlStateManager._enableDepthTest();
        }
    }

    public void renderFSR4(int inputTexture) {
        if (currentProgram == 0 || inputTexture <= 0) {
            LOGGER.warn("Cannot render FSR4: program={}, texture={}", currentProgram, inputTexture);
            return;
        }

        try {
            GlStateManager._disableDepthTest();
            GlStateManager._disableBlend();

            RenderSystem.setShaderTexture(0, inputTexture);

            int inputSizeLoc = GL20.glGetUniformLocation(currentProgram, "u_InputSize");
            int outputSizeLoc = GL20.glGetUniformLocation(currentProgram, "u_OutputSize");
            int sharpnessLoc = GL20.glGetUniformLocation(currentProgram, "u_Sharpness");

            if (inputSizeLoc >= 0) {
                GL20.glUniform2f(inputSizeLoc, (float)lastInputWidth, (float)lastInputHeight);
            }
            if (outputSizeLoc >= 0) {
                GL20.glUniform2f(outputSizeLoc, (float)lastOutputWidth, (float)lastOutputHeight);
            }
            if (sharpnessLoc >= 0) {
                GL20.glUniform1f(sharpnessLoc, lastSharpness);
            }

            renderFullscreenQuadWithShader();

            LOGGER.debug("FSR4 render completed for texture {}", inputTexture);

        } catch (Exception e) {
            LOGGER.error("Error during FSR4 rendering", e);
        } finally {
            GlStateManager._enableDepthTest();
        }
    }

    public void renderRCAS(int inputTexture) {
        if (currentProgram == 0 || inputTexture <= 0) {
            LOGGER.warn("Cannot render RCAS: program={}, texture={}", currentProgram, inputTexture);
            return;
        }

        try {
            GlStateManager._disableDepthTest();
            GlStateManager._disableBlend();

            RenderSystem.setShaderTexture(0, inputTexture);

            int inputSizeLoc = GL20.glGetUniformLocation(currentProgram, "u_InputSize");
            int outputSizeLoc = GL20.glGetUniformLocation(currentProgram, "u_OutputSize");
            int sharpnessLoc = GL20.glGetUniformLocation(currentProgram, "u_Sharpness");

            if (inputSizeLoc >= 0) {
                GL20.glUniform2f(inputSizeLoc, (float)lastInputWidth, (float)lastInputHeight);
            }
            if (outputSizeLoc >= 0) {
                GL20.glUniform2f(outputSizeLoc, (float)lastOutputWidth, (float)lastOutputHeight);
            }
            if (sharpnessLoc >= 0) {
                float rcasSharpness = Math.max(0.0f, Math.min(1.0f, lastSharpness * 2.0f));
                GL20.glUniform1f(sharpnessLoc, rcasSharpness);
            }

            renderFullscreenQuadWithShader();

            LOGGER.debug("RCAS render completed for texture {}", inputTexture);

        } catch (Exception e) {
            LOGGER.error("Error during RCAS rendering", e);
        } finally {
            GlStateManager._enableDepthTest();
        }
    }

    private int lastInputWidth = FSR3Constants.DEFAULT_RENDER_WIDTH;
    private int lastInputHeight = FSR3Constants.DEFAULT_RENDER_HEIGHT;
    private int lastOutputWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private int lastOutputHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
    private float lastSharpness = 0.5f;

    public void setFSR3Uniforms(int inputWidth, int inputHeight, int outputWidth, int outputHeight, float sharpness, boolean frameGeneration) {
        lastInputWidth = inputWidth;
        lastInputHeight = inputHeight;
        lastOutputWidth = outputWidth;
        lastOutputHeight = outputHeight;
        lastSharpness = sharpness;

        setUniform("u_InputSize", (float)inputWidth, (float)inputHeight);
        setUniform("u_OutputSize", (float)outputWidth, (float)outputHeight);
        setUniform("u_Sharpness", sharpness);
        setUniform("u_FrameGeneration", frameGeneration ? 1 : 0);
    }

    public void setFSR4Uniforms(int inputWidth, int inputHeight, int outputWidth, int outputHeight, float sharpness) {
        lastInputWidth = inputWidth;
        lastInputHeight = inputHeight;
        lastOutputWidth = outputWidth;
        lastOutputHeight = outputHeight;
        lastSharpness = sharpness;

        setUniform("u_InputSize", (float)inputWidth, (float)inputHeight);
        setUniform("u_OutputSize", (float)outputWidth, (float)outputHeight);
        setUniform("u_Sharpness", sharpness);
    }

    private void renderFullscreenQuadWithShader() {
        try {
            com.mojang.blaze3d.vertex.BufferBuilder bufferBuilder = getBufferBuilder();
            if (bufferBuilder == null) return;

            bufferBuilder.begin(com.mojang.blaze3d.vertex.VertexFormat.Mode.QUADS,
                com.mojang.blaze3d.vertex.DefaultVertexFormat.POSITION_TEX);

            bufferBuilder.vertex(-1.0, -1.0, 0.0).uv(0.0f, 0.0f).endVertex();
            bufferBuilder.vertex( 1.0, -1.0, 0.0).uv(1.0f, 0.0f).endVertex();
            bufferBuilder.vertex( 1.0,  1.0, 0.0).uv(1.0f, 1.0f).endVertex();
            bufferBuilder.vertex(-1.0,  1.0, 0.0).uv(0.0f, 1.0f).endVertex();

            com.mojang.blaze3d.vertex.BufferUploader.draw(bufferBuilder.end());

        } catch (Exception e) {
            LOGGER.error("Error rendering fullscreen quad", e);
        }
    }

    public boolean hasShader(String shaderName) {
        Integer program = shaderPrograms.get(shaderName);
        return program != null && program != 0;
    }

    public void useShader(String shaderName) {
        Integer program = shaderPrograms.get(shaderName);
        if (program == null) {
            program = loadShader(shaderName);
            if (program == 0) {
                LOGGER.error("Failed to load shader: {}", shaderName);
                return;
            }
            shaderPrograms.put(shaderName, program);
        }
        useProgram(program);

        int currentProgram = GL20.glGetInteger(GL20.GL_CURRENT_PROGRAM);
        if (currentProgram != program) {
            LOGGER.warn("Shader program {} may not be properly bound. Expected: {}, Actual: {}",
                shaderName, program, currentProgram);
        }
    }

    public void stopShader() {
        currentProgram = 0;
        setPositionTexShader();
        GL20.glUseProgram(0);
    }

    public void setUniformTexture(String uniformName, int textureUnit) {
        setUniform(uniformName, textureUnit);
    }

    public void setUniform(String uniformName, float value) {
        int location = getUniformLocation(uniformName);
        if (location >= 0) {
            GL20.glUniform1f(location, value);
        }
    }

    public void setUniform(String uniformName, float x, float y) {
        int location = getUniformLocation(uniformName);
        if (location >= 0) {
            GL20.glUniform2f(location, x, y);
        }
    }

    public void setUniform(String uniformName, int value) {
        int location = getUniformLocation(uniformName);
        if (location >= 0) {
            GL20.glUniform1i(location, value);
        }
    }

    public void setUniform(String uniformName, boolean value) {
        int location = getUniformLocation(uniformName);
        if (location >= 0) {
            GL20.glUniform1i(location, value ? 1 : 0);
        }
    }

    public void setUniform(String uniformName, float[] matrix4x4) {
        if (matrix4x4 == null || matrix4x4.length < 16) return;
        int location = getUniformLocation(uniformName);
        if (location >= 0) {
            FloatBuffer buf = java.nio.ByteBuffer.allocateDirect(16 * 4)
                .order(java.nio.ByteOrder.nativeOrder())
                .asFloatBuffer();
            buf.put(matrix4x4, 0, 16).flip();
            GL20.glUniformMatrix4fv(location, false, buf);
        }
    }

    private int getUniformLocation(String uniformName) {
        if (currentProgram == 0) return -1;
        return GL20.glGetUniformLocation(currentProgram, uniformName);
    }

    private void useProgram(int program) {
        if (program <= 0) {
            currentProgram = 0;
            setPositionTexShader();
            return;
        }
        currentProgram = program;
        GL20.glUseProgram(program);
    }

    private void renderQuad(int inputTexture) {
        try {
            GlStateManager._disableDepthTest();
            GlStateManager._disableBlend();

            RenderSystem.setShaderTexture(0, inputTexture);

            com.mojang.blaze3d.vertex.BufferBuilder bufferBuilder = getBufferBuilder();
            if (bufferBuilder == null) return;

            bufferBuilder.begin(com.mojang.blaze3d.vertex.VertexFormat.Mode.QUADS,
                com.mojang.blaze3d.vertex.DefaultVertexFormat.POSITION_TEX);

            bufferBuilder.vertex(-1.0, -1.0, 0.0).uv(0.0f, 0.0f).endVertex();
            bufferBuilder.vertex( 1.0, -1.0, 0.0).uv(1.0f, 0.0f).endVertex();
            bufferBuilder.vertex( 1.0,  1.0, 0.0).uv(1.0f, 1.0f).endVertex();
            bufferBuilder.vertex(-1.0,  1.0, 0.0).uv(0.0f, 1.0f).endVertex();

            com.mojang.blaze3d.vertex.BufferUploader.draw(bufferBuilder.end());

        } catch (Exception e) {
            LOGGER.error(": {}", e.getMessage(), e);
        } finally {
            GlStateManager._enableDepthTest();
        }
    }

    public void cleanup() {
        shaderPrograms.clear();
        currentProgram = 0;
        if (fsr3ShaderProgram > 0) {
            GL30.glDeleteProgram(fsr3ShaderProgram);
            fsr3ShaderProgram = 0;
        }
        if (fsr4ShaderProgram > 0) {
            GL30.glDeleteProgram(fsr4ShaderProgram);
            fsr4ShaderProgram = 0;
        }
        if (fsrRCASShaderProgram > 0) {
            GL30.glDeleteProgram(fsrRCASShaderProgram);
            fsrRCASShaderProgram = 0;
        }
    }
}
