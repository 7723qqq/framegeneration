package com.framegeneration.fsr3;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.nio.IntBuffer;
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
import org.lwjgl.opengl.GL31;
import org.lwjgl.opengl.GL32;
import org.lwjgl.opengl.GL42;
import org.lwjgl.opengl.GL43;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.resource.ShaderResourceLoader;

/**
 * @brief FSR3MotionVectors component for framegeneration
 * @details Provides functionality for the FSR3MotionVectors module.
 */
public class FSR3MotionVectors {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/MotionVectors");

    private static volatile FSR3MotionVectors instance;
    private static final Object LOCK = new Object();

    private int motionVectorTexture = 0;

    private int width = 0;
    private int height = 0;

    private int computeProgram = 0;

    private int matrixUBO = 0;

    private volatile boolean initialized = false;
    private volatile boolean shadersLoaded = false;

    private float[] previousViewMatrix = new float[16];
    private float[] previousProjectionMatrix = new float[16];
    private float[] previousViewProjectionMatrix = new float[16];
    private float[] previousJitterOffset = new float[2];

    private float[] currentViewMatrix = new float[16];
    private float[] currentProjectionMatrix = new float[16];
    private float[] currentViewProjectionMatrix = new float[16];
    private float[] currentJitterOffset = new float[2];

    private float[] inverseViewMatrix = new float[16];
    private float[] inverseProjectionMatrix = new float[16];
    private float[] inverseViewProjectionMatrix = new float[16];

    private boolean depthInverted = true;
    private boolean depthInfinite = false;
    private float nearPlane = 0.05f;
    private float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;

    private final AtomicInteger frameId = new AtomicInteger(0);
    private volatile boolean hasPreviousFrame = false;

    private float lastGenerationTime = 0.0f;

    public static FSR3MotionVectors getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3MotionVectors();
                }
            }
        }
        return instance;
    }

    private FSR3MotionVectors() {
        initializeIdentityMatrix(previousViewMatrix);
        initializeIdentityMatrix(previousProjectionMatrix);
        initializeIdentityMatrix(previousViewProjectionMatrix);
        initializeIdentityMatrix(currentViewMatrix);
        initializeIdentityMatrix(currentProjectionMatrix);
        initializeIdentityMatrix(currentViewProjectionMatrix);
        initializeIdentityMatrix(inverseViewMatrix);
        initializeIdentityMatrix(inverseProjectionMatrix);
        initializeIdentityMatrix(inverseViewProjectionMatrix);
    }

    public void initialize(int renderWidth, int renderHeight) {
        if (initialized && width == renderWidth && height == renderHeight) {
            return;
        }

        this.width = renderWidth;
        this.height = renderHeight;

        LOGGER.info("[INIT] Initializing motion vectors: {}x{}", width, height);

        createMotionVectorTexture();

        loadComputeShader();

        createMatrixUBO();

        initialized = true;
        LOGGER.info("[OK] Initialized");
    }

    private void createMotionVectorTexture() {
        if (motionVectorTexture != 0) {
            GL11.glDeleteTextures(motionVectorTexture);
        }

        motionVectorTexture = GL11.glGenTextures();
        if (motionVectorTexture == 0) {
            LOGGER.error("[createMotionVectorTexture] glGenTextures failed");
            return;
        }
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, motionVectorTexture);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        try {
            GL11.glTexImage2D(
                GL11.GL_TEXTURE_2D, 0, GL30.GL_RG16F,
                width, height, 0,
                GL30.GL_RG, GL11.GL_FLOAT, (ByteBuffer) null
            );
            LOGGER.info("[OK] Motion vector texture: GL_RG16F {}x{}", width, height);
        } catch (Exception e) {
            LOGGER.warn("[WARN] GL_RG16F not available, using GL_RG32F");
            GL11.glTexImage2D(
                GL11.GL_TEXTURE_2D, 0, GL30.GL_RG32F,
                width, height, 0,
                GL30.GL_RG, GL11.GL_FLOAT, (ByteBuffer) null
            );
        }

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
    }

    private static final String MOTION_VECTOR_SHADER_RESOURCE =
        "/shaders/motion_vector_compute.comp";

    private void loadComputeShader() {
        String computeSource = ShaderResourceLoader.loadShader(MOTION_VECTOR_SHADER_RESOURCE);

        if (computeSource == null) {
            LOGGER.warn("Motion vector compute shader not available, using CPU fallback");
            shadersLoaded = false;
            return;
        }

        int computeShader = GL20.glCreateShader(GL43.GL_COMPUTE_SHADER);
        if (computeShader == 0) {
            LOGGER.error("[loadComputeShader] glCreateShader failed");
            shadersLoaded = false;
            return;
        }
        GL20.glShaderSource(computeShader, computeSource);
        GL20.glCompileShader(computeShader);

        if (GL20.glGetShaderi(computeShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(computeShader, 1024);
            LOGGER.error("Motion vector shader compile failed: {}, using CPU fallback", log);
            GL20.glDeleteShader(computeShader);
            shadersLoaded = false;
            return;
        }

        computeProgram = GL20.glCreateProgram();
        if (computeProgram == 0) {
            LOGGER.error("[loadComputeShader] glCreateProgram failed");
            GL20.glDeleteShader(computeShader);
            shadersLoaded = false;
            return;
        }
        GL20.glAttachShader(computeProgram, computeShader);
        GL20.glLinkProgram(computeProgram);

        if (GL20.glGetProgrami(computeProgram, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(computeProgram, 1024);
            LOGGER.error("Motion vector program link failed: {}, using CPU fallback", log);
            GL20.glDeleteProgram(computeProgram);
            GL20.glDeleteShader(computeShader);
            computeProgram = 0;
            shadersLoaded = false;
            return;
        }

        GL20.glDetachShader(computeProgram, computeShader);
        GL20.glDeleteShader(computeShader);

        shadersLoaded = true;
        LOGGER.info("Motion vector compute shader compiled from resource: program={} (GPU mode)", computeProgram);
    }

    private void createMatrixUBO() {
        matrixUBO = GL15.glGenBuffers();
        if (matrixUBO == 0) {
            LOGGER.error("[createMatrixUBO] glGenBuffers failed");
            return;
        }
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, matrixUBO);

        int uboSize = (16 * 5 + 16) * 4;
        GL15.glBufferData(GL31.GL_UNIFORM_BUFFER, uboSize, GL15.GL_DYNAMIC_DRAW);

        GL30.glBindBufferBase(GL31.GL_UNIFORM_BUFFER, 0, matrixUBO);
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);

        LOGGER.info("✅  UBO ：{}", matrixUBO);
    }

    public void updateCameraMatrices(float[] viewMatrix, float[] projectionMatrix, float jitterX, float jitterY) {
        if (viewMatrix == null || viewMatrix.length != 16 || projectionMatrix == null || projectionMatrix.length != 16) {
            LOGGER.warn("[FSR3MotionVectors] Invalid matrix passed to updateCameraMatrices");
            return;
        }
        System.arraycopy(currentViewMatrix, 0, previousViewMatrix, 0, 16);
        System.arraycopy(currentProjectionMatrix, 0, previousProjectionMatrix, 0, 16);
        System.arraycopy(currentViewProjectionMatrix, 0, previousViewProjectionMatrix, 0, 16);
        System.arraycopy(currentJitterOffset, 0, previousJitterOffset, 0, 2);

        System.arraycopy(viewMatrix, 0, currentViewMatrix, 0, 16);
        System.arraycopy(projectionMatrix, 0, currentProjectionMatrix, 0, 16);
        currentJitterOffset[0] = jitterX;
        currentJitterOffset[1] = jitterY;

        multiplyMatrices(currentProjectionMatrix, currentViewMatrix, currentViewProjectionMatrix);

        invertMatrix(currentViewMatrix, inverseViewMatrix);
        invertMatrix(currentProjectionMatrix, inverseProjectionMatrix);
        invertMatrix(currentViewProjectionMatrix, inverseViewProjectionMatrix);

        hasPreviousFrame = true;
    }

    public void generateMotionVectors(int depthTexture) {
        if (!initialized || depthTexture == 0) {
            return;
        }

        long startTime = System.nanoTime();

        if (shadersLoaded && computeProgram != 0) {
            generateMotionVectorsGPU(depthTexture);
        } else {
            generateMotionVectorsCPU(depthTexture);
        }

        frameId.incrementAndGet();
        lastGenerationTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }

    private void generateMotionVectorsGPU(int depthTexture) {
        GL20.glUseProgram(computeProgram);

        updateMatrixUBO();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(computeProgram, "u_depthTexture"), 0);

        GL42.glBindImageTexture(0, motionVectorTexture, 0, false, 0, GL15.GL_WRITE_ONLY, GL30.GL_RG16F);

        int workGroupsX = (width + 7) / 8;
        int workGroupsY = (height + 7) / 8;

        GL43.glDispatchCompute(workGroupsX, workGroupsY, 1);

        GL42.glMemoryBarrier(GL42.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        GL20.glUseProgram(0);

        if (frameId.get() % 60 == 0) {
            LOGGER.debug("GPU：{}，{}ms", frameId.get(), String.format("%.2f", lastGenerationTime));
        }
    }

    private void updateMatrixUBO() {
        FloatBuffer buffer = null;
        try {
            buffer = BufferUtils.createFloatBuffer(16 * 5 + 16);

            buffer.put(currentViewProjectionMatrix);
            buffer.put(previousViewProjectionMatrix);
            buffer.put(inverseViewProjectionMatrix);
            buffer.put(inverseProjectionMatrix);
            buffer.put(inverseViewMatrix);

            buffer.put(currentJitterOffset);
            buffer.put(previousJitterOffset);
            buffer.put(nearPlane);
            buffer.put(farPlane);
            buffer.put((float) width);
            buffer.put((float) height);
            buffer.put((float) frameId.get());
            buffer.put(depthInverted ? 1.0f : 0.0f);
            buffer.put(depthInfinite ? 1.0f : 0.0f);

            buffer.flip();

            GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, matrixUBO);
            GL15.glBufferSubData(GL31.GL_UNIFORM_BUFFER, 0, buffer);
            GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
        } finally {
            if (buffer != null) {
                buffer.clear();
            }
        }
    }

    private void generateMotionVectorsCPU(int depthTexture) {
        if (!hasPreviousFrame) {
            return;
        }

        FloatBuffer depthData = null;
        FloatBuffer motionData = null;

        try {
            depthData = BufferUtils.createFloatBuffer(width * height);
            motionData = BufferUtils.createFloatBuffer(width * height * 2);

            GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
            GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, depthData);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            depthData.rewind();

            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    int idx = y * width + x;
                    float depth = depthData.get(idx);

                    float[] motion = calculatePixelMotion(x, y, depth);
                    motionData.put(motion[0]);
                    motionData.put(motion[1]);
                }
            }

            motionData.flip();

            GL11.glBindTexture(GL11.GL_TEXTURE_2D, motionVectorTexture);
            GL11.glTexSubImage2D(GL11.GL_TEXTURE_2D, 0, 0, 0, width, height,
                GL30.GL_RG, GL11.GL_FLOAT, motionData);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        } finally {
            if (depthData != null) depthData.clear();
            if (motionData != null) motionData.clear();
        }
    }

    private float[] calculatePixelMotion(int x, int y, float depth) {
        float[] result = new float[2];

        if (depth <= 0.0001f || depth >= 0.9999f) {
            return result;
        }

        float ndcX = (x + 0.5f) / width * 2.0f - 1.0f;
        float ndcY = (y + 0.5f) / height * 2.0f - 1.0f;

        float linearDepth = depthInverted ? (1.0f - depth) : depth;

        float[] viewPos = new float[4];
        transformPoint(inverseProjectionMatrix, new float[]{ndcX, ndcY, linearDepth * 2.0f - 1.0f, 1.0f}, viewPos);

        float[] worldPos = new float[4];
        transformPoint(inverseViewMatrix, viewPos, worldPos);

        float[] currentClip = new float[4];
        transformPoint(currentViewProjectionMatrix, worldPos, currentClip);

        float[] previousClip = new float[4];
        transformPoint(previousViewProjectionMatrix, worldPos, previousClip);

        if (Math.abs(currentClip[3]) < 0.0001f || Math.abs(previousClip[3]) < 0.0001f) {
            return result;
        }

        float currentNDCX = currentClip[0] / currentClip[3];
        float currentNDCY = currentClip[1] / currentClip[3];

        float previousNDCX = previousClip[0] / previousClip[3];
        float previousNDCY = previousClip[1] / previousClip[3];

        result[0] = (currentNDCX - previousNDCX) * width * 0.5f;
        result[1] = (currentNDCY - previousNDCY) * height * 0.5f;

        return result;
    }

    private void transformPoint(float[] matrix, float[] point, float[] result) {
        for (int i = 0; i < 4; i++) {
            result[i] = 0;
            for (int j = 0; j < 4; j++) {
                result[i] += matrix[i * 4 + j] * point[j];
            }
        }
    }

    public int getMotionVectorTexture() {
        return motionVectorTexture;
    }

    public void setDepthConfiguration(boolean inverted, boolean infinite, float near, float far) {
        this.depthInverted = inverted;
        this.depthInfinite = infinite;
        this.nearPlane = near;
        this.farPlane = far;
    }

    public boolean validateMotionVectors() {
        if (!initialized) {
            return false;
        }
        return GL11.glIsTexture(motionVectorTexture);
    }

    public float getLastGenerationTime() {
        return lastGenerationTime;
    }

    public int getFrameId() {
        return frameId.get();
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean hasValidData() {
        return hasPreviousFrame && frameId.get() > 0;
    }

    public void cleanup() {
        if (motionVectorTexture != 0) {
            GL11.glDeleteTextures(motionVectorTexture);
            motionVectorTexture = 0;
        }
        if (computeProgram != 0) {
            GL20.glDeleteProgram(computeProgram);
            computeProgram = 0;
        }
        if (matrixUBO != 0) {
            GL15.glDeleteBuffers(matrixUBO);
            matrixUBO = 0;
        }
        initialized = false;
        shadersLoaded = false;
        hasPreviousFrame = false;
        frameId.set(0);
    }

    private void initializeIdentityMatrix(float[] matrix) {
        for (int i = 0; i < 16; i++) matrix[i] = 0.0f;
        matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1.0f;
    }

    private void multiplyMatrices(float[] a, float[] b, float[] result) {
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 4; col++) {
                float sum = 0.0f;
                for (int k = 0; k < 4; k++) {
                    sum += a[row * 4 + k] * b[k * 4 + col];
                }
                result[row * 4 + col] = sum;
            }
        }
    }

    private void invertMatrix(float[] m, float[] inv) {
        float[] t = new float[16];

        t[0] = m[5]  * m[10] * m[15] -
               m[5]  * m[11] * m[14] -
               m[9]  * m[6]  * m[15] +
               m[9]  * m[7]  * m[14] +
               m[13] * m[6]  * m[11] -
               m[13] * m[7]  * m[10];

        t[4] = -m[4]  * m[10] * m[15] +
                m[4]  * m[11] * m[14] +
                m[8]  * m[6]  * m[15] -
                m[8]  * m[7]  * m[14] -
                m[12] * m[6]  * m[11] +
                m[12] * m[7]  * m[10];

        t[8] = m[4]  * m[9]  * m[15] -
               m[4]  * m[11] * m[13] -
               m[8]  * m[5]  * m[15] +
               m[8]  * m[7]  * m[13] +
               m[12] * m[5]  * m[11] -
               m[12] * m[7]  * m[9];

        t[12] = -m[4]  * m[9]  * m[14] +
                 m[4]  * m[10] * m[13] +
                 m[8]  * m[5]  * m[14] -
                 m[8]  * m[6]  * m[13] -
                 m[12] * m[5]  * m[10] +
                 m[12] * m[6]  * m[9];

        t[1] = -m[1]  * m[10] * m[15] +
                m[1]  * m[11] * m[14] +
                m[9]  * m[2]  * m[15] -
                m[9]  * m[3]  * m[14] -
                m[13] * m[2]  * m[11] +
                m[13] * m[3]  * m[10];

        t[5] = m[0]  * m[10] * m[15] -
               m[0]  * m[11] * m[14] -
               m[8]  * m[2]  * m[15] +
               m[8]  * m[3]  * m[14] +
               m[12] * m[2]  * m[11] -
               m[12] * m[3]  * m[10];

        t[9] = -m[0]  * m[9]  * m[15] +
                m[0]  * m[11] * m[13] +
                m[8]  * m[1]  * m[15] -
                m[8]  * m[3]  * m[13] -
                m[12] * m[1]  * m[11] +
                m[12] * m[3]  * m[9];

        t[13] = m[0]  * m[9]  * m[14] -
                m[0]  * m[10] * m[13] -
                m[8]  * m[1]  * m[14] +
                m[8]  * m[2]  * m[13] +
                m[12] * m[1]  * m[10] -
                m[12] * m[2]  * m[9];

        t[2] = m[1]  * m[6]  * m[15] -
               m[1]  * m[7]  * m[14] -
               m[5]  * m[2]  * m[15] +
               m[5]  * m[3]  * m[14] +
               m[13] * m[2]  * m[7]  -
               m[13] * m[3]  * m[6];

        t[6] = -m[0]  * m[6]  * m[15] +
                m[0]  * m[7]  * m[14] +
                m[4]  * m[2]  * m[15] -
                m[4]  * m[3]  * m[14] -
                m[12] * m[2]  * m[7]  +
                m[12] * m[3]  * m[6];

        t[10] = m[0]  * m[5]  * m[15] -
                m[0]  * m[7]  * m[13] -
                m[4]  * m[1]  * m[15] +
                m[4]  * m[3]  * m[13] +
                m[12] * m[1]  * m[7]  -
                m[12] * m[3]  * m[5];

        t[14] = -m[0]  * m[5]  * m[14] +
                 m[0]  * m[6]  * m[13] +
                 m[4]  * m[1]  * m[14] -
                 m[4]  * m[2]  * m[13] -
                 m[12] * m[1]  * m[6]  +
                 m[12] * m[2]  * m[5];

        t[3] = -m[1] * m[6] * m[11] +
                m[1] * m[7] * m[10] +
                m[5] * m[2] * m[11] -
                m[5] * m[3] * m[10] -
                m[9] * m[2] * m[7]  +
                m[9] * m[3] * m[6];

        t[7] = m[0] * m[6] * m[11] -
               m[0] * m[7] * m[10] -
               m[4] * m[2] * m[11] +
               m[4] * m[3] * m[10] +
               m[8] * m[2] * m[7]  -
               m[8] * m[3] * m[6];

        t[11] = -m[0] * m[5] * m[11] +
                 m[0] * m[7] * m[9]  +
                 m[4] * m[1] * m[11] -
                 m[4] * m[3] * m[9]  -
                 m[8] * m[1] * m[7]  +
                 m[8] * m[3] * m[5];

        t[15] = m[0] * m[5] * m[10] -
                m[0] * m[6] * m[9]  -
                m[4] * m[1] * m[10] +
                m[4] * m[2] * m[9]  +
                m[8] * m[1] * m[6]  -
                m[8] * m[2] * m[5];

        float det = m[0] * t[0] + m[1] * t[4] + m[2] * t[8] + m[3] * t[12];

        if (Math.abs(det) < 1e-12f) {
            initializeIdentityMatrix(inv);
            return;
        }

        float invDet = 1.0f / det;

        for (int i = 0; i < 16; i++) {
            inv[i] = t[i] * invDet;
        }
    }

    public void printDebugInfo() {
        LOGGER.info("：={}, ：{}x{}, ：{}, ID：{}",
                   motionVectorTexture, width, height, initialized, frameId.get());
    }
}
