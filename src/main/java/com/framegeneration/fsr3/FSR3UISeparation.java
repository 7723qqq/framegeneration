package com.framegeneration.fsr3;

import java.nio.ByteBuffer;
import java.util.concurrent.atomic.AtomicInteger;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3UISeparation component for framegeneration
 * @details Provides functionality for the FSR3UISeparation module.
 */
public class FSR3UISeparation {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/UISeparation");

    private static volatile FSR3UISeparation instance;
    private static final Object LOCK = new Object();

    private int uiTexture = 0;
    private int uiFBO = 0;

    private int compositeProgram = 0;

    private int vao = 0;
    private int vbo = 0;

    private int width = 0;
    private int height = 0;

    private volatile boolean initialized = false;

    private boolean capturingUI = false;
    private boolean hasUI = false;

    private final AtomicInteger frameId = new AtomicInteger(0);

    private float lastCaptureTime = 0.0f;
    private float lastCompositeTime = 0.0f;

    public static FSR3UISeparation getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3UISeparation();
                }
            }
        }
        return instance;
    }

    private FSR3UISeparation() {
    }

    public void initialize(int displayWidth, int displayHeight) {
        if (initialized && width == displayWidth && height == displayHeight) {
            return;
        }

        this.width = displayWidth;
        this.height = displayHeight;

        LOGGER.info("[INIT] Initializing UI separation: {}x{}", width, height);

        createUITexture();
        createCompositeShader();
        createQuadVAO();

        initialized = true;
        LOGGER.info("[OK] UI separation initialized");
    }

    private void createUITexture() {
        if (uiTexture != 0) {
            GL11.glDeleteTextures(uiTexture);
        }
        if (uiFBO != 0) {
            GL30.glDeleteFramebuffers(uiFBO);
        }

        uiTexture = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, uiTexture);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8,
            width, height, 0,
            GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null
        );

        uiFBO = GL30.glGenFramebuffers();
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, uiFBO);
        GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
            GL11.GL_TEXTURE_2D, uiTexture, 0);

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            LOGGER.error("[ERROR] UI FBO incomplete: {}", status);
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        LOGGER.info("[OK] UI texture created: {}x{}", width, height);
    }

    private void createCompositeShader() {
        String vertexSource =
            "#version 330 core\n" +
            "layout(location = 0) in vec2 a_position;\n" +
            "layout(location = 1) in vec2 a_texCoord;\n" +
            "out vec2 v_texCoord;\n" +
            "void main() {\n" +
            "    gl_Position = vec4(a_position, 0.0, 1.0);\n" +
            "    v_texCoord = a_texCoord;\n" +
            "}\n";

        String fragmentSource =
            "#version 330 core\n" +
            "in vec2 v_texCoord;\n" +
            "uniform sampler2D u_sceneTexture;\n" +
            "uniform sampler2D u_uiTexture;\n" +
            "out vec4 fragColor;\n" +
            "void main() {\n" +
            "    vec4 sceneColor = texture(u_sceneTexture, v_texCoord);\n" +
            "    vec4 uiColor = texture(u_uiTexture, v_texCoord);\n" +
            "    fragColor = mix(sceneColor, uiColor, uiColor.a);\n" +
            "}\n";

        int vertexShader = GL20.glCreateShader(GL20.GL_VERTEX_SHADER);
        GL20.glShaderSource(vertexShader, vertexSource);
        GL20.glCompileShader(vertexShader);

        if (GL20.glGetShaderi(vertexShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(vertexShader, 1024);
            LOGGER.error("❌ UI：{}", log);
            GL20.glDeleteShader(vertexShader);
            return;
        }

        int fragmentShader = GL20.glCreateShader(GL20.GL_FRAGMENT_SHADER);
        GL20.glShaderSource(fragmentShader, fragmentSource);
        GL20.glCompileShader(fragmentShader);

        if (GL20.glGetShaderi(fragmentShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(fragmentShader, 1024);
            LOGGER.error("❌ UI：{}", log);
            GL20.glDeleteShader(vertexShader);
            GL20.glDeleteShader(fragmentShader);
            return;
        }

        compositeProgram = GL20.glCreateProgram();
        GL20.glAttachShader(compositeProgram, vertexShader);
        GL20.glAttachShader(compositeProgram, fragmentShader);
        GL20.glLinkProgram(compositeProgram);

        if (GL20.glGetProgrami(compositeProgram, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(compositeProgram, 1024);
            LOGGER.error("❌ UI：{}", log);
            GL20.glDeleteProgram(compositeProgram);
            GL20.glDeleteShader(vertexShader);
            GL20.glDeleteShader(fragmentShader);
            compositeProgram = 0;
            return;
        }

        GL20.glDetachShader(compositeProgram, vertexShader);
        GL20.glDetachShader(compositeProgram, fragmentShader);
        GL20.glDeleteShader(vertexShader);
        GL20.glDeleteShader(fragmentShader);

        LOGGER.info("✅ UI：program={}", compositeProgram);
    }

    private void createQuadVAO() {
        vao = GL30.glGenVertexArrays();
        vbo = GL15.glGenBuffers();

        float[] vertices = {
            -1.0f, -1.0f, 0.0f, 0.0f,
             1.0f, -1.0f, 1.0f, 0.0f,
             1.0f,  1.0f, 1.0f, 1.0f,
            -1.0f, -1.0f, 0.0f, 0.0f,
             1.0f,  1.0f, 1.0f, 1.0f,
            -1.0f,  1.0f, 0.0f, 1.0f
        };

        java.nio.FloatBuffer buffer = BufferUtils.createFloatBuffer(vertices.length);
        buffer.put(vertices);
        buffer.flip();

        GL30.glBindVertexArray(vao);
        GL15.glBindBuffer(GL15.GL_ARRAY_BUFFER, vbo);
        GL15.glBufferData(GL15.GL_ARRAY_BUFFER, buffer, GL15.GL_STATIC_DRAW);

        GL20.glEnableVertexAttribArray(0);
        GL20.glVertexAttribPointer(0, 2, GL11.GL_FLOAT, false, 16, 0);
        GL20.glEnableVertexAttribArray(1);
        GL20.glVertexAttribPointer(1, 2, GL11.GL_FLOAT, false, 16, 8);

        GL30.glBindVertexArray(0);
        GL15.glBindBuffer(GL15.GL_ARRAY_BUFFER, 0);
    }

    private int[] savedViewport = new int[4];
    private int savedFBO = 0;

    public void beginUICapture() {
        if (!initialized) {
            return;
        }

        long startTime = System.nanoTime();

        savedFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, savedViewport);

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, uiFBO);

        GL11.glViewport(0, 0, width, height);

        GL11.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        GL11.glClear(GL11.GL_COLOR_BUFFER_BIT);

        capturingUI = true;
        lastCaptureTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }

    public void endUICapture() {
        if (!initialized || !capturingUI) {
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFBO);
        GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

        capturingUI = false;
        hasUI = true;
        frameId.incrementAndGet();
    }

    /**
     * Composites the captured UI layer onto whatever framebuffer is currently bound.
     *
     * <p>The scene texture argument is retained for call-site compatibility but is
     * unused: this draw is a full-screen blend that writes into the bound target
     * and only samples the UI layer, so the caller must bind the destination.</p>
     */
    public void compositeUI(int sceneTexture, int uiTex) {
        if (!initialized || compositeProgram == 0) {
            return;
        }

        long startTime = System.nanoTime();

        int[] targetViewport = new int[4];
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, targetViewport);

        GL11.glViewport(0, 0, width, height);

        GL20.glUseProgram(compositeProgram);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, sceneTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(compositeProgram, "u_sceneTexture"), 0);

        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, uiTex);
        GL32.glUniform1i(GL20.glGetUniformLocation(compositeProgram, "u_uiTexture"), 1);

        GL30.glBindVertexArray(vao);
        GL11.glDrawArrays(GL11.GL_TRIANGLES, 0, 6);
        GL30.glBindVertexArray(0);

        GL20.glUseProgram(0);
        GL11.glViewport(targetViewport[0], targetViewport[1], targetViewport[2], targetViewport[3]);

        lastCompositeTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }

    public void captureUI() {
        if (!initialized) {
            return;
        }

        long startTime = System.nanoTime();

        int[] currentFBO = new int[1];
        GL11.glGetIntegerv(GL30.GL_FRAMEBUFFER_BINDING, currentFBO);

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, currentFBO[0]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, uiFBO);

        GL30.glBlitFramebuffer(
            0, 0, width, height,
            0, 0, width, height,
            GL11.GL_COLOR_BUFFER_BIT, GL11.GL_LINEAR
        );

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, currentFBO[0]);

        hasUI = true;
        frameId.incrementAndGet();
        lastCaptureTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }

    public int getUITexture() {
        return uiTexture;
    }

    public boolean hasUI() {
        return hasUI;
    }

    public void clearUI() {
        hasUI = false;
    }

    public float getLastCaptureTime() {
        return lastCaptureTime;
    }

    public float getLastCompositeTime() {
        return lastCompositeTime;
    }

    public int getFrameId() {
        return frameId.get();
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean isCapturingUI() {
        return capturingUI;
    }

    public boolean shouldRenderUISeparately() {
        return initialized && FSR3Config.isEnabled();
    }

    public void beginUIRendering() {
        beginUICapture();
    }

    public void endUIRendering() {
        endUICapture();
    }

    public void compositeUIToOutput(int mainTexture) {
        if (!initialized || !hasUI || uiTexture == 0) {
            return;
        }
        compositeUI(mainTexture, uiTexture);
    }

    public void cleanup() {
        if (uiTexture != 0) {
            GL11.glDeleteTextures(uiTexture);
            uiTexture = 0;
        }
        if (uiFBO != 0) {
            GL30.glDeleteFramebuffers(uiFBO);
            uiFBO = 0;
        }
        if (compositeProgram != 0) {
            GL20.glDeleteProgram(compositeProgram);
            compositeProgram = 0;
        }
        if (vao != 0) {
            GL30.glDeleteVertexArrays(vao);
            vao = 0;
        }
        if (vbo != 0) {
            GL15.glDeleteBuffers(vbo);
            vbo = 0;
        }

        initialized = false;
        hasUI = false;
        capturingUI = false;
        frameId.set(0);
    }

    public void printDebugInfo() {
        LOGGER.info("UI：={}, FBO={}, ：{}x{}, ：{}, UI：{}",
                   uiTexture, uiFBO, width, height, initialized, hasUI);
    }

    public void beginUISeparation() {
        beginUICapture();
    }

    public void endUISeparation() {
        endUICapture();
    }
}
