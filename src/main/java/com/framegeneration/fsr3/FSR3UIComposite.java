package com.framegeneration.fsr3;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3UIComposite component for framegeneration
 * @details Provides functionality for the FSR3UIComposite module.
 */
public class FSR3UIComposite {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR3UIComposite");

    private static volatile FSR3UIComposite instance;
    private static final Object LOCK = new Object();

    public static FSR3UIComposite getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3UIComposite();
                }
            }
        }
        return instance;
    }

    private int uiTexture = 0;
    private int uiFbo = 0;
    private int uiWidth = 0;
    private int uiHeight = 0;

    private volatile boolean initialized = false;
    private boolean uiRendered = false;

    private FSR3UIComposite() {
    }

    public boolean initialize(int width, int height) {
        if (initialized && uiWidth == width && uiHeight == height) {
            LOGGER.debug("UI texture already initialized");
            return true;
        }

        LOGGER.info("Creating UI texture: {}x{}", width, height);

        cleanup();

        try {
            uiWidth = width;
            uiHeight = height;

            uiTexture = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, uiTexture);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, uiWidth, uiHeight,
                0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (java.nio.ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            int err = GL11.glGetError();
            if (err != GL11.GL_NO_ERROR) {
                LOGGER.error("UI texture creation failed: 0x{}", Integer.toHexString(err));
                cleanup();
                return false;
            }

            uiFbo = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, uiFbo);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, uiTexture, 0);

            int fboStatus = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
            if (fboStatus != GL30.GL_FRAMEBUFFER_COMPLETE) {
                LOGGER.error("UI FBO incomplete: {}", fboStatus);
                cleanup();
                return false;
            }

            GL30.glDrawBuffers(new int[]{GL30.GL_COLOR_ATTACHMENT0});
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);

            err = GL11.glGetError();
            if (err != GL11.GL_NO_ERROR) {
                LOGGER.error("UI FBO creation failed: 0x{}", Integer.toHexString(err));
                cleanup();
                return false;
            }

            initialized = true;
            uiRendered = false;

            LOGGER.info("✅ UI ");
            LOGGER.info("  UI ：{}", uiTexture);
            LOGGER.info("  UI FBO: {}", uiFbo);
            LOGGER.info("  ：{}x{}", uiWidth, uiHeight);

            return true;

        } catch (Exception e) {
            LOGGER.error(" UI ：{}", e.getMessage(), e);
            cleanup();
            return false;
        }
    }

    private int savedFbo = 0;
    private int[] savedViewport = new int[4];

    public void beginUIRender() {
        if (!initialized) {
            LOGGER.warn("UI ");
            return;
        }

        savedFbo = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, savedViewport);

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, uiFbo);
        GL11.glViewport(0, 0, uiWidth, uiHeight);

        GL11.glClear(GL11.GL_COLOR_BUFFER_BIT | GL11.GL_DEPTH_BUFFER_BIT);
        GL11.glEnable(GL11.GL_BLEND);
        GL11.glBlendFunc(GL11.GL_SRC_ALPHA, GL11.GL_ONE_MINUS_SRC_ALPHA);

        uiRendered = false;
    }

    public void endUIRender() {
        if (!initialized) {
            return;
        }

        GL11.glDisable(GL11.GL_BLEND);
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFbo);
        GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

        uiRendered = true;
    }

    private int blendProgram = 0;
    private int blendVAO = 0;
    private int blendVBO = 0;

    public void compositeToOutput(int outputTexture, int outputWidth, int outputHeight) {
        if (!initialized) {
            LOGGER.warn("UI ，");
            return;
        }

        if (!uiRendered) {
            LOGGER.debug("UI ，");
            return;
        }

        if (outputTexture <= 0) {
            LOGGER.error("compositeToOutput: invalid output texture handle ({})", outputTexture);
            return;
        }

        try {
            int savedReadFbo = GL30.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
            int savedDrawFbo = GL30.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);
            int[] savedViewport = new int[4];
            GL11.glGetIntegerv(GL11.GL_VIEWPORT, savedViewport);

            int tempFbo = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, tempFbo);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, outputTexture, 0);

            int fboStatus = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
            if (fboStatus != GL30.GL_FRAMEBUFFER_COMPLETE) {
                LOGGER.error(" FBO ：{}", fboStatus);
                GL30.glDeleteFramebuffers(tempFbo);
                return;
            }

            GL11.glViewport(0, 0, outputWidth, outputHeight);

            GL11.glEnable(GL11.GL_BLEND);
            GL11.glBlendFunc(GL11.GL_SRC_ALPHA, GL11.GL_ONE_MINUS_SRC_ALPHA);
            GL11.glDisable(GL11.GL_DEPTH_TEST);

            GL13.glActiveTexture(GL13.GL_TEXTURE0);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, uiTexture);

            renderFullscreenQuad();

            GL11.glDisable(GL11.GL_BLEND);
            GL11.glEnable(GL11.GL_DEPTH_TEST);

            GL30.glDeleteFramebuffers(tempFbo);

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFbo);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFbo);
            GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

            LOGGER.debug("UI ：{}x{} -> {}x{}", uiWidth, uiHeight, outputWidth, outputHeight);

        } catch (Exception e) {
            LOGGER.error(" UI ：{}", e.getMessage(), e);
        }
    }

    private void renderFullscreenQuad() {
        if (blendVAO == 0) {
            blendVAO = GL30.glGenVertexArrays();
            blendVBO = GL15.glGenBuffers();

            float[] vertices = {
                -1.0f, -1.0f, 0.0f, 0.0f,
                 1.0f, -1.0f, 1.0f, 0.0f,
                -1.0f,  1.0f, 0.0f, 1.0f,
                 1.0f,  1.0f, 1.0f, 1.0f
            };

            java.nio.FloatBuffer vertexBuffer = org.lwjgl.BufferUtils.createFloatBuffer(vertices.length);
            vertexBuffer.put(vertices).flip();

            GL30.glBindVertexArray(blendVAO);
            GL15.glBindBuffer(GL15.GL_ARRAY_BUFFER, blendVBO);
            GL15.glBufferData(GL15.GL_ARRAY_BUFFER, vertexBuffer, GL15.GL_STATIC_DRAW);

            GL20.glEnableVertexAttribArray(0);
            GL20.glVertexAttribPointer(0, 2, GL11.GL_FLOAT, false, 16, 0);
            GL20.glEnableVertexAttribArray(1);
            GL20.glVertexAttribPointer(1, 2, GL11.GL_FLOAT, false, 16, 8);

            GL30.glBindVertexArray(0);
        }

        if (blendProgram == 0) {
            blendProgram = createBlendShader();
        }

        if (blendProgram != 0) {
            GL20.glUseProgram(blendProgram);
            GL32.glUniform1i(GL20.glGetUniformLocation(blendProgram, "u_uiTexture"), 0);
        }

        GL30.glBindVertexArray(blendVAO);
        GL11.glDrawArrays(GL11.GL_TRIANGLE_STRIP, 0, 4);
        GL30.glBindVertexArray(0);

        if (blendProgram != 0) {
            GL20.glUseProgram(0);
        }
    }

    private int createBlendShader() {
        String vertexShader =
            "#version 330 core\n" +
            "layout(location = 0) in vec2 a_position;\n" +
            "layout(location = 1) in vec2 a_texCoord;\n" +
            "out vec2 v_texCoord;\n" +
            "void main() {\n" +
            "    gl_Position = vec4(a_position, 0.0, 1.0);\n" +
            "    v_texCoord = a_texCoord;\n" +
            "}\n";

        String fragmentShader =
            "#version 330 core\n" +
            "in vec2 v_texCoord;\n" +
            "out vec4 fragColor;\n" +
            "uniform sampler2D u_uiTexture;\n" +
            "void main() {\n" +
            "    fragColor = texture(u_uiTexture, v_texCoord);\n" +
            "}\n";

        int vs = GL20.glCreateShader(GL20.GL_VERTEX_SHADER);
        GL20.glShaderSource(vs, vertexShader);
        GL20.glCompileShader(vs);

        if (GL20.glGetShaderi(vs, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            LOGGER.error("UI ：{}", GL20.glGetShaderInfoLog(vs, 512));
            GL20.glDeleteShader(vs);
            return 0;
        }

        int fs = GL20.glCreateShader(GL20.GL_FRAGMENT_SHADER);
        GL20.glShaderSource(fs, fragmentShader);
        GL20.glCompileShader(fs);

        if (GL20.glGetShaderi(fs, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            LOGGER.error("UI ：{}", GL20.glGetShaderInfoLog(fs, 512));
            GL20.glDeleteShader(vs);
            GL20.glDeleteShader(fs);
            return 0;
        }

        int program = GL20.glCreateProgram();
        GL20.glAttachShader(program, vs);
        GL20.glAttachShader(program, fs);
        GL20.glLinkProgram(program);

        if (GL20.glGetProgrami(program, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            LOGGER.error("UI ：{}", GL20.glGetProgramInfoLog(program, 512));
            GL20.glDeleteProgram(program);
            GL20.glDeleteShader(vs);
            GL20.glDeleteShader(fs);
            return 0;
        }

        GL20.glDetachShader(program, vs);
        GL20.glDetachShader(program, fs);
        GL20.glDeleteShader(vs);
        GL20.glDeleteShader(fs);

        LOGGER.debug("UI ：{}", program);
        return program;
    }

    public void reset() {
        uiRendered = false;
    }

    public void cleanup() {
        if (uiFbo > 0) {
            GL30.glDeleteFramebuffers(uiFbo);
            uiFbo = 0;
        }

        if (uiTexture > 0) {
            GL11.glDeleteTextures(uiTexture);
            uiTexture = 0;
        }

        if (blendVAO > 0) {
            GL30.glDeleteVertexArrays(blendVAO);
            blendVAO = 0;
        }

        if (blendVBO > 0) {
            GL15.glDeleteBuffers(blendVBO);
            blendVBO = 0;
        }

        if (blendProgram > 0) {
            GL20.glDeleteProgram(blendProgram);
            blendProgram = 0;
        }

        uiWidth = 0;
        uiHeight = 0;
        initialized = false;
        uiRendered = false;

        LOGGER.info("UI ");
    }

    public int getUITexture() {
        return uiTexture;
    }

    public int getUIFbo() {
        return uiFbo;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean isUIRendered() {
        return uiRendered;
    }

    public int getUIWidth() {
        return uiWidth;
    }

    public int getUIHeight() {
        return uiHeight;
    }
}
