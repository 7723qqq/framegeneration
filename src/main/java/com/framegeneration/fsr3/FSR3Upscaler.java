package com.framegeneration.fsr3;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL20;
import org.slf4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.mojang.blaze3d.systems.RenderSystem;
import com.mojang.logging.LogUtils;

/**
 * @brief FSR3Upscaler component for framegeneration
 * @details Provides functionality for the FSR3Upscaler module.
 */
public class FSR3Upscaler {
    private static final Logger LOGGER = LogUtils.getLogger();
    private static volatile FSR3Upscaler instance;
    private static final Object LOCK = new Object();

    private int upscalingShaderProgram = 0;
    private volatile boolean initialized = false;

    private static final String VERTEX_SHADER = """
        #version 130

        in vec3 position;
        in vec2 texCoord;
        out vec2 vTexCoord;

        void main() {
            gl_Position = vec4(position, 1.0);
            vTexCoord = texCoord;
        }
        """;

    private static final String FRAGMENT_SHADER = """
        #version 130

        uniform sampler2D uTexture;
        uniform vec2 uTextureSize;
        uniform vec2 uOutputSize;
        uniform float uSharpness;
        uniform float uScale;

        in vec2 vTexCoord;
        out vec4 fragColor;

        float lanczos(float x, float a) {
            if (abs(x) < 0.0001) return 1.0;
            if (abs(x) > a) return 0.0;
            float pix = x * 3.14159265;
            return a * sin(pix) * sin(pix / a) / (pix * pix);
        }

        vec4 bicubic(sampler2D tex, vec2 uv, vec2 texSize) {
            vec2 texelSize = 1.0 / texSize;
            vec2 coord = uv * texSize - 0.5;

            vec4 result = vec4(0.0);
            float totalWeight = 0.0;

            for (int x = -2; x <= 2; x++) {
                for (int y = -2; y <= 2; y++) {
                    vec2 sampleCoord = (coord + vec2(x, y)) * texelSize;
                    vec2 weight = vec2(abs(coord.x - float(x)), abs(coord.y - float(y)));

                    float wx = lanczos(weight.x, 2.0);
                    float wy = lanczos(weight.y, 2.0);
                    float w = wx * wy;

                    result += texture(tex, sampleCoord) * w;
                    totalWeight += w;
                }
            }

            return result / totalWeight;
        }

        vec4 sharpen(vec4 color, vec2 uv, vec2 texSize) {
            vec2 texelSize = 1.0 / texSize;

            vec4 center = color;
            vec4 left = texture(uTexture, uv - vec2(texelSize.x, 0.0));
            vec4 right = texture(uTexture, uv + vec2(texelSize.x, 0.0));
            vec4 top = texture(uTexture, uv - vec2(0.0, texelSize.y));
            vec4 bottom = texture(uTexture, uv + vec2(0.0, texelSize.y));

            vec4 sharpened = center * (1.0 + 4.0 * uSharpness)
                           - (left + right + top + bottom) * uSharpness;

            return clamp(sharpened, 0.0, 1.0);
        }

        void main() {
            vec2 uv = vTexCoord;

            vec4 upscaled = bicubic(uTexture, uv, uTextureSize);

            vec4 sharpened = sharpen(upscaled, uv, uTextureSize);

            vec3 gammaCorrected = pow(sharpened.rgb, vec3(1.0 / 2.2));

            fragColor = vec4(gammaCorrected, sharpened.a);
        }
        """;

    public static FSR3Upscaler getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3Upscaler();
                }
            }
        }
        return instance;
    }

    private FSR3Upscaler() {
        initialize();
    }

    public void initialize() {
        if (initialized) {
            return;
        }

        try {
            LOGGER.info("[FSR3] Initializing high-quality upscaler...");

            int vertexShader = compileShader(VERTEX_SHADER, GL20.GL_VERTEX_SHADER);
            int fragmentShader = compileShader(FRAGMENT_SHADER, GL20.GL_FRAGMENT_SHADER);

            if (vertexShader == 0 || fragmentShader == 0) {
                LOGGER.error("[FSR3] Failed to compile shaders");
                return;
            }

            upscalingShaderProgram = GL20.glCreateProgram();
            GL20.glAttachShader(upscalingShaderProgram, vertexShader);
            GL20.glAttachShader(upscalingShaderProgram, fragmentShader);
            GL20.glLinkProgram(upscalingShaderProgram);

            int linkStatus = GL20.glGetProgrami(upscalingShaderProgram, GL20.GL_LINK_STATUS);
            if (linkStatus == GL11.GL_FALSE) {
                String log = GL20.glGetProgramInfoLog(upscalingShaderProgram);
                LOGGER.error("[FSR3] Shader program linking failed: {}", log);
                return;
            }

            GL20.glDeleteShader(vertexShader);
            GL20.glDeleteShader(fragmentShader);

            initialized = true;
            LOGGER.info("[FSR3] High-quality upscaler initialized successfully");

        } catch (Exception e) {
            LOGGER.error("[FSR3] Failed to initialize upscaler", e);
            initialized = false;
        }
    }

    private int compileShader(String source, int type) {
        int shader = GL20.glCreateShader(type);
        GL20.glShaderSource(shader, source);
        GL20.glCompileShader(shader);

        int compileStatus = GL20.glGetShaderi(shader, GL20.GL_COMPILE_STATUS);
        if (compileStatus == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(shader);
            LOGGER.error("[FSR3] Shader compilation failed ({}): {}",
                        type == GL20.GL_VERTEX_SHADER ? "vertex" : "fragment", log);
            GL20.glDeleteShader(shader);
            return 0;
        }

        return shader;
    }

    public void performUpscaling(int sourceTexture, int sourceWidth, int sourceHeight,
                                int targetWidth, int targetHeight, float sharpness) {
        if (!initialized) {
            LOGGER.warn("[FSR3] Upscaler not initialized, falling back to nearest neighbor scaling");
            performSimpleUpscaling(sourceTexture, sourceWidth, sourceHeight, targetWidth, targetHeight);
            return;
        }

        try {
            RenderSystem.enableBlend();
            RenderSystem.defaultBlendFunc();

            GL20.glUseProgram(upscalingShaderProgram);

            int textureLoc = GL20.glGetUniformLocation(upscalingShaderProgram, "uTexture");
            int textureSizeLoc = GL20.glGetUniformLocation(upscalingShaderProgram, "uTextureSize");
            int outputSizeLoc = GL20.glGetUniformLocation(upscalingShaderProgram, "uOutputSize");
            int sharpnessLoc = GL20.glGetUniformLocation(upscalingShaderProgram, "uSharpness");
            int scaleLoc = GL20.glGetUniformLocation(upscalingShaderProgram, "uScale");

            GL20.glUniform1i(textureLoc, 0);
            GL20.glUniform2f(textureSizeLoc, sourceWidth, sourceHeight);
            GL20.glUniform2f(outputSizeLoc, targetWidth, targetHeight);
            GL20.glUniform1f(sharpnessLoc, sharpness);
            GL20.glUniform1f(scaleLoc, (float)targetWidth / sourceWidth);

            RenderSystem.activeTexture(GL13.GL_TEXTURE0);
            RenderSystem.bindTexture(sourceTexture);

            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL13.GL_CLAMP_TO_EDGE);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL13.GL_CLAMP_TO_EDGE);

            renderFullscreenQuad();

            GL20.glUseProgram(0);

            LOGGER.debug("[FSR3] High-quality upscaling completed: {}x{} -> {}x{} (sharpness: {})",
                        sourceWidth, sourceHeight, targetWidth, targetHeight, sharpness);

        } catch (Exception e) {
            LOGGER.error("[FSR3] Error during high-quality upscaling", e);
            performSimpleUpscaling(sourceTexture, sourceWidth, sourceHeight, targetWidth, targetHeight);
        }
    }

    private void performSimpleUpscaling(int sourceTexture, int sourceWidth, int sourceHeight,
                                      int targetWidth, int targetHeight) {
        RenderSystem.enableBlend();
        RenderSystem.defaultBlendFunc();

        RenderSystem.activeTexture(GL13.GL_TEXTURE0);
        RenderSystem.bindTexture(sourceTexture);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);

        renderFullscreenQuad();

        LOGGER.debug("[FSR3] Simple upscaling completed: {}x{} -> {}x{}",
                    sourceWidth, sourceHeight, targetWidth, targetHeight);
    }

    private void renderFullscreenQuad() {
        GL11.glBegin(GL11.GL_QUADS);
        GL11.glTexCoord2f(0.0f, 0.0f);
        GL11.glVertex2f(-1.0f, -1.0f);
        GL11.glTexCoord2f(1.0f, 0.0f);
        GL11.glVertex2f(1.0f, -1.0f);
        GL11.glTexCoord2f(1.0f, 1.0f);
        GL11.glVertex2f(1.0f, 1.0f);
        GL11.glTexCoord2f(0.0f, 1.0f);
        GL11.glVertex2f(-1.0f, 1.0f);
        GL11.glEnd();
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void cleanupInstance() {
        if (upscalingShaderProgram != 0) {
            GL20.glDeleteProgram(upscalingShaderProgram);
            upscalingShaderProgram = 0;
        }
        initialized = false;
        LOGGER.info("[FSR3] Upscaler cleaned up");
    }

    public static boolean initializeUpscalerNative() {
        try {
            return FSR3Native.isNativeLibraryLoaded();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] initializeUpscalerNative : {}", e.getMessage());
            return false;
        }
    }

    public static float[] performUpscalingNative(float[] sourceData, int sourceWidth, int sourceHeight,
                                                       int targetWidth, int targetHeight, float sharpness) {
        try {
            if (sourceData == null || sourceData.length == 0) return new float[0];
            float[] result = new float[targetWidth * targetHeight * 4];
            float scaleX = (float) targetWidth / sourceWidth;
            float scaleY = (float) targetHeight / sourceHeight;
            for (int y = 0; y < targetHeight; y++) {
                for (int x = 0; x < targetWidth; x++) {
                    int srcX = Math.min((int) (x / scaleX), sourceWidth - 1);
                    int srcY = Math.min((int) (y / scaleY), sourceHeight - 1);
                    int dstIdx = (y * targetWidth + x) * 4;
                    int srcIdx = (srcY * sourceWidth + srcX) * 4;
                    System.arraycopy(sourceData, srcIdx, result, dstIdx, 4);
                }
            }
            return result;
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] performUpscalingNative : {}", e.getMessage());
            return new float[0];
        }
    }

    public static void setUpscalingAlgorithmNative(int algorithm) {
        try {
            // Maps algorithm index to FSR3 render scale: ultra-quality(0.77), quality(0.67), performance(0.5)
            FSR3Native.setRenderScale(algorithm == 0 ? FSR3Constants.SCALE_ULTRA_QUALITY
                : algorithm == 1 ? FSR3Constants.SCALE_QUALITY : FSR3Constants.SCALE_PERFORMANCE);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] setUpscalingAlgorithmNative : {}", e.getMessage());
        }
    }

    public static void setSharpnessNative(float sharpness) {
        try {
            FSR3Native.setSharpnessForContext(0L, sharpness);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] setSharpnessNative : {}", e.getMessage());
        }
    }

    public static void setLanczosRadiusNative(float radius) {
        try {
            FSR3Native.setRenderScale(1.0f / Math.max(1.0f, radius));
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] setLanczosRadiusNative : {}", e.getMessage());
        }
    }

    public static float[] getUpscalingStatsNative() {
        try {
            return FSR3Native.getStatsSafe();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] getUpscalingStatsNative : {}", e.getMessage());
            return new float[0];
        }
    }

    public static float[] getUpscalingStats() {
        try {
            return getUpscalingStatsNative();
        } catch (UnsatisfiedLinkError e) {
            return new float[0];
        }
    }

    public static void cleanupUpscalerNative() {
        try {
            FSR3Native.shutdown();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[FSR3] cleanupUpscalerNative : {}", e.getMessage());
        }
    }

    public static void cleanup() {
        if (instance != null) {
            instance.cleanupInstance();
            synchronized (LOCK) {
                instance = null;
            }
        }
        try {
            cleanupUpscalerNative();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.debug("cleanupUpscalerNative: native method not available: {}", e.getMessage());
        }
    }
}
