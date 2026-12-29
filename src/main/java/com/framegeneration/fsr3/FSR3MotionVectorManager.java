package com.framegeneration.fsr3;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import org.joml.Matrix4f;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32C;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.resource.ShaderResourceLoader;
import com.mojang.blaze3d.pipeline.RenderTarget;
import net.minecraft.client.Minecraft;

/**
 * @brief FSR3MotionVectorManager - manager for framegeneration
 * @details Provides functionality for the FSR3MotionVectorManager module.
 */
public class FSR3MotionVectorManager {

    private static volatile FSR3MotionVectorManager instance;
    private static final Object LOCK = new Object();

    private volatile int motionVectorTextureId = -1;
    private volatile int motionVectorFramebufferId = -1;
    private volatile int motionVectorWidth = 0;
    private volatile int motionVectorHeight = 0;

    private Matrix4f currentViewMatrix = new Matrix4f();
    private Matrix4f currentProjectionMatrix = new Matrix4f();
    private Matrix4f previousViewMatrix = new Matrix4f();
    private Matrix4f previousProjectionMatrix = new Matrix4f();

    private volatile boolean matricesInitialized = false;
    private volatile boolean motionVectorTextureCreated = false;
    private volatile boolean externalTextureOwned = false;

    private volatile int frameCounter = 0;
    private volatile boolean debugVisualization = false;

    private float[] currentJitter = new float[2];
    private float[] previousJitter = new float[2];

    private volatile int computeShaderProgram = -1;
    private volatile boolean computeShaderSupported = false;
    private volatile int depthTextureId = 0;

    private volatile boolean depthInverted = true;
    private volatile boolean depthInfinite = false;
    // Near/far planes for motion vector generation use tighter range than rendering
    // to improve precision in the depth range where motion matters most
    private volatile float nearPlane = FSR3Constants.MOTION_VECTOR_NEAR_PLANE;
    private volatile float farPlane = FSR3Constants.MOTION_VECTOR_FAR_PLANE;

    public static FSR3MotionVectorManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    try {
                        instance = new FSR3MotionVectorManager();
                    } catch (Exception e) {
                        FSR3Logger.error("Failed to create FSR3MotionVectorManager: {}", e.getMessage());
                        throw new IllegalStateException("Failed to create FSR3MotionVectorManager", e);
                    }
                }
            }
        }
        return instance;
    }

    public static boolean isInstanceAvailable() {
        return instance != null;
    }

    public void initialize() {
        if (instance == null) {
            FSR3Logger.error("initialize: instance is null");
            return;
        }

        FSR3Logger.info("Initializing motion vectors...");

        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            FSR3Logger.error("Failed to get Minecraft instance");
            return;
        }

        if (!externalTextureOwned) {
            motionVectorWidth = Minecraft.getInstance().getWindow().getWidth();
            motionVectorHeight = Minecraft.getInstance().getWindow().getHeight();
            createMotionVectorTexture();
        }
        createMotionVectorFramebuffer();
        initializeMatrices();
        checkComputeShaderSupport();

        FSR3Logger.info("[OK] Initialized");
        FSR3Logger.info("  Resolution: {}x{}", motionVectorWidth, motionVectorHeight);
        FSR3Logger.info("  Format: R16G16_SFLOAT");
        FSR3Logger.info("  ComputeShader: {}", computeShaderSupported);
    }

    private void createMotionVectorTexture() {
        if (motionVectorTextureId >= 0) {
            int[] textures = new int[]{motionVectorTextureId};
            GL32C.glDeleteTextures(textures);
            motionVectorTextureId = -1;
        }

        int[] textures = new int[1];
        GL32C.glGenTextures(textures);
        if (textures == null || textures.length == 0 || textures[0] == 0) {
            FSR3Logger.error("Motion vector texture creation failed: glGenTextures");
            GL32C.glDeleteTextures(textures);
            return;
        }
        motionVectorTextureId = textures[0];

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, motionVectorTextureId);

        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MIN_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MAG_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_S, GL32C.GL_CLAMP_TO_EDGE);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_T, GL32C.GL_CLAMP_TO_EDGE);

        GL32C.glTexImage2D(
            GL32C.GL_TEXTURE_2D,
            0,
            GL30.GL_RG16F,
            motionVectorWidth,
            motionVectorHeight,
            0,
            GL32C.GL_RG,
            GL32C.GL_HALF_FLOAT,
            (ByteBuffer) null
        );

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        motionVectorTextureCreated = true;

        FSR3Logger.info("Motion vector texture created: ID={}, Size={}x{}, Format=R16G16_SFLOAT",
            motionVectorTextureId, motionVectorWidth, motionVectorHeight);
    }

    private void createMotionVectorFramebuffer() {
        if (motionVectorFramebufferId >= 0) {
            int[] framebuffers = new int[]{motionVectorFramebufferId};
            GL32C.glDeleteFramebuffers(framebuffers);
            motionVectorFramebufferId = -1;
        }

        int[] framebuffers = new int[1];
        GL32C.glGenFramebuffers(framebuffers);
        motionVectorFramebufferId = framebuffers[0];

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, motionVectorFramebufferId);

        GL32C.glFramebufferTexture2D(
            GL32C.GL_FRAMEBUFFER,
            GL32C.GL_COLOR_ATTACHMENT0,
            GL32C.GL_TEXTURE_2D,
            motionVectorTextureId,
            0
        );

        int status = GL32C.glCheckFramebufferStatus(GL32C.GL_FRAMEBUFFER);
        if (status != GL32C.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("Framebuffer incomplete: status={}", status);
            motionVectorFramebufferId = -1;
        } else {
            FSR3Logger.info("Framebuffer created: ID={}", motionVectorFramebufferId);
        }

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);
    }

    private void initializeMatrices() {
        currentViewMatrix.identity();
        currentProjectionMatrix.identity();
        previousViewMatrix.identity();
        previousProjectionMatrix.identity();

        currentJitter[0] = 0.0f;
        currentJitter[1] = 0.0f;
        previousJitter[0] = 0.0f;
        previousJitter[1] = 0.0f;

        matricesInitialized = true;

        FSR3Logger.info("Matrices initialized");
    }

    // Compute shaders require OpenGL 4.3+ or the ARB_compute_shader extension.
    // Motion vectors are generated on GPU to avoid CPU readback latency.
    private void checkComputeShaderSupport() {
        String version = GL11.glGetString(GL11.GL_VERSION);
        if (version != null && version.contains("4.3")) {
            computeShaderSupported = true;
        }

        String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
        if (extensions != null && extensions.contains("GL_ARB_compute_shader")) {
            computeShaderSupported = true;
        }

        if (computeShaderSupported) {
            compileComputeShader();
        }

        FSR3Logger.info("Compute shader supported: {}", computeShaderSupported);
    }

    private static final String MOTION_VECTOR_SHADER_RESOURCE =
        "/assets/framegeneration/shaders/motion_vector_manager_compute.comp";

    private void compileComputeShader() {
        try {
            String computeShaderSource = ShaderResourceLoader.loadShader(MOTION_VECTOR_SHADER_RESOURCE);

            if (computeShaderSource == null) {
                FSR3Logger.error("Failed to load motion vector compute shader from resource, disabling compute shader support");
                computeShaderSupported = false;
                return;
            }

            int computeShader = org.lwjgl.opengl.GL43.glCreateShader(org.lwjgl.opengl.GL43.GL_COMPUTE_SHADER);
            org.lwjgl.opengl.GL43.glShaderSource(computeShader, computeShaderSource);
            org.lwjgl.opengl.GL43.glCompileShader(computeShader);

            int compileStatus = org.lwjgl.opengl.GL43.glGetShaderi(computeShader, org.lwjgl.opengl.GL43.GL_COMPILE_STATUS);
            if (compileStatus == 0) {
                String log = org.lwjgl.opengl.GL43.glGetShaderInfoLog(computeShader, FSR3Constants.SHADER_LOG_BUFFER_SIZE);
                FSR3Logger.error("Shader compile failed: {}", log);
                org.lwjgl.opengl.GL43.glDeleteShader(computeShader);
                computeShaderSupported = false;
                return;
            }

            computeShaderProgram = org.lwjgl.opengl.GL43.glCreateProgram();
            org.lwjgl.opengl.GL43.glAttachShader(computeShaderProgram, computeShader);
            org.lwjgl.opengl.GL43.glLinkProgram(computeShaderProgram);

            int linkStatus = org.lwjgl.opengl.GL43.glGetProgrami(computeShaderProgram, org.lwjgl.opengl.GL43.GL_LINK_STATUS);
            if (linkStatus == 0) {
                String log = org.lwjgl.opengl.GL43.glGetProgramInfoLog(computeShaderProgram, FSR3Constants.SHADER_LOG_BUFFER_SIZE);
                FSR3Logger.error("Program link failed: {}", log);
                org.lwjgl.opengl.GL43.glDeleteProgram(computeShaderProgram);
                computeShaderProgram = -1;
                computeShaderSupported = false;
                return;
            }

            org.lwjgl.opengl.GL43.glDeleteShader(computeShader);
            FSR3Logger.info("Compute shader compiled from resource: {}", MOTION_VECTOR_SHADER_RESOURCE);
        } catch (Exception e) {
            FSR3Logger.error("Compile compute shader failed: {}", e.getMessage());
            computeShaderProgram = -1;
            computeShaderSupported = false;
        }
    }

    private final Object matrixLock = new Object();

    public void updateMatrices(Matrix4f viewMatrix, Matrix4f projectionMatrix, float jitterX, float jitterY) {
        synchronized (matrixLock) {
            if (!matricesInitialized) {
                initializeMatrices();
            }

            previousViewMatrix.set(currentViewMatrix);
            previousProjectionMatrix.set(currentProjectionMatrix);
            previousJitter[0] = currentJitter[0];
            previousJitter[1] = currentJitter[1];

            currentViewMatrix.set(viewMatrix);
            currentProjectionMatrix.set(projectionMatrix);
            currentJitter[0] = jitterX;
            currentJitter[1] = jitterY;

            frameCounter++;

            if (debugVisualization && frameCounter % FSR3Constants.DEBUG_VISUALIZATION_INTERVAL_FRAMES == 0) {
                FSR3Logger.debug("Frame [{}]:", frameCounter);
                FSR3Logger.debug("  Jitter: ({}, {})", String.format("%.4f", jitterX), String.format("%.4f", jitterY));
            }
        }
    }

    public void beginFrame() {
        synchronized (matrixLock) {
            if (!motionVectorTextureCreated) {
                createMotionVectorTexture();
                createMotionVectorFramebuffer();
            }
        }

        if (motionVectorFramebufferId >= 0) {
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, motionVectorFramebufferId);
            GL32C.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            GL32C.glClear(GL32C.GL_COLOR_BUFFER_BIT);
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);
        }
    }

    public void endFrame() {
        if (debugVisualization && frameCounter % FSR3Constants.DEBUG_VISUALIZATION_INTERVAL_FRAMES == 0) {
            validateMotionVectors();
        }
    }

    public float[] calculateScreenSpaceMotionVector(float worldX, float worldY, float worldZ) {
        if (!matricesInitialized) {
            return new float[]{0.0f, 0.0f};
        }

        float[] currentScreenPos = worldToScreen(worldX, worldY, worldZ,
            currentViewMatrix, currentProjectionMatrix, currentJitter);
        float[] previousScreenPos = worldToScreen(worldX, worldY, worldZ,
            previousViewMatrix, previousProjectionMatrix, previousJitter);

        float motionX = currentScreenPos[0] - previousScreenPos[0];
        float motionY = currentScreenPos[1] - previousScreenPos[1];

        return new float[]{motionX, motionY};
    }

    private float[] worldToScreen(float worldX, float worldY, float worldZ,
                                   Matrix4f viewMatrix, Matrix4f projectionMatrix, float[] jitter) {

        org.joml.Vector4f worldPos = new org.joml.Vector4f(worldX, worldY, worldZ, 1.0f);
        org.joml.Vector4f viewPos = viewMatrix.transform(worldPos);
        org.joml.Vector4f clipPos = projectionMatrix.transform(viewPos);

        if (clipPos.w != 0.0f) {
            clipPos.x /= clipPos.w;
            clipPos.y /= clipPos.w;
            clipPos.z /= clipPos.w;
        }

        float screenX = (clipPos.x * FSR3Constants.NDC_TO_PIXEL_SCALE + FSR3Constants.NDC_TO_PIXEL_SCALE) * motionVectorWidth + jitter[0];
        float screenY = (clipPos.y * FSR3Constants.NDC_TO_PIXEL_SCALE + FSR3Constants.NDC_TO_PIXEL_SCALE) * motionVectorHeight + jitter[1];

        return new float[]{screenX, screenY};
    }

    private void validateMotionVectors() {
        if (motionVectorTextureId < 0) {
            return;
        }

        ByteBuffer pixelData = BufferUtils.createByteBuffer(4);

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, motionVectorTextureId);
        GL32C.glGetTexImage(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_RG, GL32C.GL_HALF_FLOAT, pixelData);
        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        short r = pixelData.getShort(0);
        short g = pixelData.getShort(2);

        float motionX = halfToFloat(r);
        float motionY = halfToFloat(g);

        FSR3Logger.debug("Motion vector [ {}]: ({}, {})", frameCounter, String.format("%.4f", motionX), String.format("%.4f", motionY));
    }

    private float halfToFloat(short half) {
        int mantissa = half & 0x03ff;
        int exponent = (half >> 10) & 0x1f;
        int sign = (half >> 15) & 0x1;

        if (exponent == 0) {
            if (mantissa == 0) {
                return sign == 0 ? 0.0f : -0.0f;
            } else {
                return (float) ((sign == 0 ? 1 : -1) * Math.pow(2, -14) * (mantissa / 1024.0));
            }
        } else if (exponent == 31) {
            return mantissa == 0 ? (sign == 0 ? Float.POSITIVE_INFINITY : Float.NEGATIVE_INFINITY) : Float.NaN;
        } else {
            return (float) ((sign == 0 ? 1 : -1) * Math.pow(2, exponent - 15) * (1 + mantissa / 1024.0));
        }
    }

    public ByteBuffer generateMotionVectorVisualization() {
        if (motionVectorTextureId < 0 || motionVectorWidth <= 0 || motionVectorHeight <= 0) {
            return null;
        }

        ByteBuffer motionData = readMotionVectorData();
        if (motionData == null) {
            return null;
        }

        int totalPixels = motionVectorWidth * motionVectorHeight;
        ByteBuffer visualizationData = BufferUtils.createByteBuffer(totalPixels * 4);

        for (int i = 0; i < totalPixels; i++) {
            short r = motionData.getShort(i * 4);
            short g = motionData.getShort(i * 4 + 2);

            float motionX = halfToFloat(r);
            float motionY = halfToFloat(g);

            float magnitude = (float) Math.sqrt(motionX * motionX + motionY * motionY);
            float angle = (float) Math.atan2(motionY, motionX);

            float red = (float) (0.5 + 0.5 * Math.cos(angle));
            float green = (float) (0.5 + 0.5 * Math.sin(angle));
            float blue = Math.min(1.0f, magnitude / 10.0f);

            visualizationData.put(i * 4, (byte) (red * 255));
            visualizationData.put(i * 4 + 1, (byte) (green * 255));
            visualizationData.put(i * 4 + 2, (byte) (blue * 255));
            visualizationData.put(i * 4 + 3, (byte) 255);
        }

        return visualizationData;
    }

    public ByteBuffer readMotionVectorData() {
        if (motionVectorTextureId < 0 || motionVectorWidth <= 0 || motionVectorHeight <= 0) {
            return null;
        }

        ByteBuffer buffer = BufferUtils.createByteBuffer(motionVectorWidth * motionVectorHeight * 4);

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, motionVectorTextureId);
        GL32C.glGetTexImage(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_RG, GL32C.GL_HALF_FLOAT, buffer);
        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        buffer.flip();
        return buffer;
    }

    public void resize(int width, int height) {
        if (width == motionVectorWidth && height == motionVectorHeight) {
            return;
        }

        motionVectorWidth = width;
        motionVectorHeight = height;

        createMotionVectorTexture();
        createMotionVectorFramebuffer();

        FSR3Logger.info("Motion vector resized: {}x{}", width, height);
    }

    public void setDebugVisualization(boolean enabled) {
        this.debugVisualization = enabled;
        FSR3Logger.info("Debug visualization: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isDebugVisualization() {
        return debugVisualization;
    }

    public int getMotionVectorTextureId() {
        return motionVectorTextureId;
    }

    public int getMotionVectorFramebufferId() {
        return motionVectorFramebufferId;
    }

    public int getMotionVectorWidth() {
        return motionVectorWidth;
    }

    public int getMotionVectorHeight() {
        return motionVectorHeight;
    }

    public Matrix4f getCurrentViewMatrix() {
        return currentViewMatrix;
    }

    public Matrix4f getCurrentProjectionMatrix() {
        return currentProjectionMatrix;
    }

    public Matrix4f getPreviousViewMatrix() {
        return previousViewMatrix;
    }

    public Matrix4f getPreviousProjectionMatrix() {
        return previousProjectionMatrix;
    }

    public boolean isMotionVectorTextureCreated() {
        return motionVectorTextureCreated;
    }

    public boolean isMatricesInitialized() {
        return matricesInitialized;
    }

    public void cleanup() {
        FSR3Logger.info("Cleaning up motion vector manager...");

        if (motionVectorTextureId >= 0 && !externalTextureOwned) {
            int[] textures = new int[]{motionVectorTextureId};
            GL32C.glDeleteTextures(textures);
        }
        motionVectorTextureId = -1;

        if (motionVectorFramebufferId >= 0) {
            int[] framebuffers = new int[]{motionVectorFramebufferId};
            GL32C.glDeleteFramebuffers(framebuffers);
            motionVectorFramebufferId = -1;
        }

        motionVectorWidth = 0;
        motionVectorHeight = 0;
        motionVectorTextureCreated = false;
        matricesInitialized = false;
        frameCounter = 0;
        debugVisualization = false;

        if (instance != null) {
            instance = null;
        }

        FSR3Logger.info("Motion vector manager cleaned up");
    }

    public void printStatistics() {
        FSR3Logger.info("Motion vector statistics:");
        FSR3Logger.info("  Size: {}x{}", motionVectorWidth, motionVectorHeight);
        FSR3Logger.info("  Texture ID: {}", motionVectorTextureId);
        FSR3Logger.info("  Framebuffer ID: {}", motionVectorFramebufferId);
        FSR3Logger.info("  Matrices initialized: {}", matricesInitialized);
        FSR3Logger.info("  Texture created: {}", motionVectorTextureCreated);
        FSR3Logger.info("  Compute shader: {}", computeShaderSupported);
        FSR3Logger.info("  Frame counter: {}", frameCounter);
    }

    public boolean isInitialized() {
        return motionVectorTextureCreated && matricesInitialized;
    }

    public int getMotionVectorTexture() {
        return motionVectorTextureId;
    }

    public void setExternalMotionVectorTexture(int textureId, int width, int height) {
        if (textureId <= 0) return;
        this.motionVectorTextureId = textureId;
        this.motionVectorWidth = width;
        this.motionVectorHeight = height;
        this.motionVectorTextureCreated = true;
        this.externalTextureOwned = true;
        createMotionVectorFramebuffer();
        FSR3Logger.info("Using external shared motion vector texture: ID={}, {}x{}", textureId, width, height);
    }

    public void setDepthConfiguration(boolean inverted, boolean infinite, float near, float far) {
        this.depthInverted = inverted;
        this.depthInfinite = infinite;
        this.nearPlane = near;
        this.farPlane = far;
    }

    public void setDepthTexture(int depthTexture) {
        this.depthTextureId = depthTexture;
    }

    public void generateMotionVectors() {
        if (!motionVectorTextureCreated || motionVectorFramebufferId < 0) {
            return;
        }

        if (depthTextureId <= 0) {
            FSR3Logger.debug("No depth texture available, skipping motion vector generation");
            return;
        }

        int savedFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        int[] savedViewport = new int[4];
        GL30.glGetIntegerv(GL30.GL_VIEWPORT, savedViewport);

        try {
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, motionVectorFramebufferId);
            GL30.glViewport(0, 0, motionVectorWidth, motionVectorHeight);

            GL30.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            GL30.glClear(GL30.GL_COLOR_BUFFER_BIT);

            if (computeShaderSupported && computeShaderProgram > 0) {
                dispatchComputeShader();
            } else {
                // Compute shaders unavailable, use CPU fallback for motion vectors
                FSR3Logger.warn("Motion vector generation unavailable - FSR3 temporal upscaling may produce ghosting artifacts");
                uploadCPUFallbackMotionVectors();
            }

            frameCounter++;

        } finally {
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFBO);
            GL30.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        }
    }

    private void dispatchComputeShader() {
        if (computeShaderProgram <= 0) {
            return;
        }

        try {
            org.lwjgl.opengl.GL43.glUseProgram(computeShaderProgram);

            int viewMatrixLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_CurrentViewMatrix");
            int projMatrixLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_CurrentProjectionMatrix");
            int prevViewMatrixLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_PreviousViewMatrix");
            int prevProjMatrixLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_PreviousProjectionMatrix");

            FloatBuffer matrixBuffer = BufferUtils.createFloatBuffer(16);

            currentViewMatrix.get(matrixBuffer);
            org.lwjgl.opengl.GL43.glUniformMatrix4fv(viewMatrixLoc, false, matrixBuffer);

            currentProjectionMatrix.get(matrixBuffer);
            org.lwjgl.opengl.GL43.glUniformMatrix4fv(projMatrixLoc, false, matrixBuffer);

            previousViewMatrix.get(matrixBuffer);
            org.lwjgl.opengl.GL43.glUniformMatrix4fv(prevViewMatrixLoc, false, matrixBuffer);

            previousProjectionMatrix.get(matrixBuffer);
            org.lwjgl.opengl.GL43.glUniformMatrix4fv(prevProjMatrixLoc, false, matrixBuffer);

            int jitterLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_JitterOffset");
            float jitterDx, jitterDy;
            synchronized (matrixLock) {
                jitterDx = (currentJitter[0] - previousJitter[0]) / Math.max(1, motionVectorWidth);
                jitterDy = (currentJitter[1] - previousJitter[1]) / Math.max(1, motionVectorHeight);
            }
            org.lwjgl.opengl.GL43.glUniform2f(jitterLoc, jitterDx, jitterDy);

            int resolutionLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_Resolution");
            org.lwjgl.opengl.GL43.glUniform2f(resolutionLoc, motionVectorWidth, motionVectorHeight);

            int depthInvertedLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_depthInverted");
            org.lwjgl.opengl.GL43.glUniform1i(depthInvertedLoc, depthInverted ? 1 : 0);

            int depthInfiniteLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_depthInfinite");
            org.lwjgl.opengl.GL43.glUniform1i(depthInfiniteLoc, depthInfinite ? 1 : 0);

            int nearPlaneLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_nearPlane");
            org.lwjgl.opengl.GL43.glUniform1f(nearPlaneLoc, nearPlane);

            int farPlaneLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_farPlane");
            org.lwjgl.opengl.GL43.glUniform1f(farPlaneLoc, farPlane);

            // Compute shader uses 16x16 work group size defined in shader source
            int groupsX = (motionVectorWidth + FSR3Constants.COMPUTE_SHADER_WORK_GROUP_SIZE - 1) / FSR3Constants.COMPUTE_SHADER_WORK_GROUP_SIZE;
            int groupsY = (motionVectorHeight + FSR3Constants.COMPUTE_SHADER_WORK_GROUP_SIZE - 1) / FSR3Constants.COMPUTE_SHADER_WORK_GROUP_SIZE;

            org.lwjgl.opengl.GL43.glBindImageTexture(0, motionVectorTextureId, 0, false, 0, org.lwjgl.opengl.GL43.GL_WRITE_ONLY, org.lwjgl.opengl.GL30.GL_RG16F);
            int imageBindingError = org.lwjgl.opengl.GL11.glGetError();
            if (imageBindingError != org.lwjgl.opengl.GL11.GL_NO_ERROR) {
                throw new IllegalStateException(String.format(
                    "glBindImageTexture(RG16F) failed with GL error 0x%X", imageBindingError));
            }

            if (depthTextureId > 0) {
                org.lwjgl.opengl.GL43.glActiveTexture(org.lwjgl.opengl.GL33.GL_TEXTURE0 + 1);
                org.lwjgl.opengl.GL11.glBindTexture(org.lwjgl.opengl.GL11.GL_TEXTURE_2D, depthTextureId);
                int depthTexLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(computeShaderProgram, "u_DepthTexture");
                org.lwjgl.opengl.GL43.glUniform1i(depthTexLoc, 1);
            }

            org.lwjgl.opengl.GL43.glDispatchCompute(groupsX, groupsY, 1);

            org.lwjgl.opengl.GL43.glMemoryBarrier(org.lwjgl.opengl.GL43.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT |
                                                   org.lwjgl.opengl.GL43.GL_TEXTURE_FETCH_BARRIER_BIT);

            org.lwjgl.opengl.GL43.glUseProgram(0);

        } catch (Exception e) {
            FSR3Logger.error("Compute shader dispatch failed: {}", e.getMessage());
        }
    }

    /**
     * CPU fallback: generates a global motion vector from the camera matrix delta
     * and uploads it to the motion vector texture via glTexSubImage2D.
     * This is used when compute shaders are unavailable (e.g. OpenGL < 4.3).
     */
    private void uploadCPUFallbackMotionVectors() {
        if (motionVectorTextureId < 0 || motionVectorWidth <= 0 || motionVectorHeight <= 0) {
            return;
        }

        try {
            // Compute a screen-space motion delta from the camera matrices.
            // We reproject the center of the screen (0,0,0) through the previous
            // and current view-projection matrices to get a global motion vector.
            float jitterDx, jitterDy;
            synchronized (matrixLock) {
                jitterDx = currentJitter[0] - previousJitter[0];
                jitterDy = currentJitter[1] - previousJitter[1];
            }

            // Use the inverse view-projection to estimate camera motion at screen center
            org.joml.Matrix4f invCurrentVP = new org.joml.Matrix4f(currentViewMatrix).mul(currentProjectionMatrix).invert();
            org.joml.Matrix4f invPreviousVP = new org.joml.Matrix4f(previousViewMatrix).mul(previousProjectionMatrix).invert();

            // Reproject screen center (NDC 0,0) to world space, then back through previous VP
            org.joml.Vector4f screenCenter = new org.joml.Vector4f(0.0f, 0.0f, 0.5f, 1.0f);
            org.joml.Vector4f worldPos = invCurrentVP.transform(screenCenter);
            if (worldPos.w != 0.0f) {
                worldPos.x /= worldPos.w;
                worldPos.y /= worldPos.w;
            }

            org.joml.Vector4f prevClip = invPreviousVP.transform(worldPos);
            if (prevClip.w != 0.0f) {
                prevClip.x /= prevClip.w;
                prevClip.y /= prevClip.w;
            }

            float motionX = screenCenter.x - prevClip.x + jitterDx / motionVectorWidth;
            float motionY = screenCenter.y - prevClip.y + jitterDy / motionVectorHeight;

            // Convert to half-float (IEEE 754 half-precision)
            short halfMotionX = floatToHalf(motionX);
            short halfMotionY = floatToHalf(motionY);

            // Build a texture-sized buffer filled with the global motion vector
            int totalPixels = motionVectorWidth * motionVectorHeight;
            java.nio.ByteBuffer cpuBuffer = org.lwjgl.BufferUtils.createByteBuffer(totalPixels * 4);
            for (int i = 0; i < totalPixels; i++) {
                cpuBuffer.putShort(halfMotionX);
                cpuBuffer.putShort(halfMotionY);
            }
            cpuBuffer.flip();

            // Upload to the motion vector texture
            GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, motionVectorTextureId);
            GL32C.glTexSubImage2D(
                GL32C.GL_TEXTURE_2D,
                0,
                0, 0,
                motionVectorWidth, motionVectorHeight,
                GL32C.GL_RG,
                GL32C.GL_HALF_FLOAT,
                cpuBuffer
            );
            GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

            FSR3Logger.debug("CPU fallback motion vectors uploaded: ({}, {})",
                String.format("%.6f", motionX), String.format("%.6f", motionY));

        } catch (Exception e) {
            FSR3Logger.error("CPU fallback motion vector upload failed: {}", e.getMessage());
        }
    }

    /**
     * Convert a float to IEEE 754 half-precision (16-bit) format.
     */
    private short floatToHalf(float f) {
        int bits = Float.floatToIntBits(f);
        int sign = (bits >>> 16) & 0x8000;
        int exponent = ((bits >>> 23) & 0xff) - 127 + 15;
        int mantissa = bits & 0x7fffff;

        if (exponent <= 0) {
            if (exponent < -10) {
                return (short) sign; // too small, flush to zero
            }
            mantissa = (mantissa | 0x800000) >>> (1 - exponent);
            return (short) (sign | (mantissa >>> 13));
        } else if (exponent == 0xff - 127 + 15) {
            // Infinity or NaN
            return (short) (sign | 0x7c00 | (mantissa != 0 ? 0x200 : 0));
        } else if (exponent > 30) {
            // Overflow to infinity
            return (short) (sign | 0x7c00);
        }
        return (short) (sign | (exponent << 10) | (mantissa >>> 13));
    }

    public void beginFrame(org.joml.Matrix4f viewMatrix, org.joml.Matrix4f projectionMatrix) {
        synchronized (matrixLock) {
            if (!matricesInitialized) {
            initializeMatrices();
        }

        previousViewMatrix.set(currentViewMatrix);
        previousProjectionMatrix.set(currentProjectionMatrix);
        previousJitter[0] = currentJitter[0];
        previousJitter[1] = currentJitter[1];

        currentViewMatrix.set(viewMatrix);
        currentProjectionMatrix.set(projectionMatrix);

        frameCounter++;

        if (debugVisualization && frameCounter % 60 == 0) {
            FSR3Logger.debug("Frame matrix update [{}]: ", frameCounter);
        }
        }
    }

    public void setJitterOffset(float jitterX, float jitterY) {
        synchronized (matrixLock) {
            this.currentJitter[0] = jitterX;
            this.currentJitter[1] = jitterY;
        }
    }
}
