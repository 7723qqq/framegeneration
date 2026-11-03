package com.framegeneration.render;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL30;
import org.slf4j.Logger;
import com.mojang.logging.LogUtils;

/**
 * @brief GPU-accelerated optical flow for frame interpolation.
 * @details Computes per-pixel motion vectors using the fsr_optical_flow.fsh shader.
 *          Falls back to CPU Lucas-Kanade if GPU path is unavailable.
 */
public class FSROpticalFlow {
    private static final Logger LOGGER = LogUtils.getLogger();

    private int width;
    private int height;
    private volatile boolean initialized = false;

    private int[] previousFrame;
    private int opticalFlowTextureId = 0;
    private int opticalFlowFBO = 0;
    private float[][] lastFlowData;

    public void initialize(int width, int height) {
        if (width <= 0 || height <= 0) {
            LOGGER.error("Invalid dimensions for optical flow: {}x{}", width, height);
            return;
        }

        this.width = width;
        this.height = height;
        this.previousFrame = new int[width * height];
        this.lastFlowData = new float[width * height][2];
        createOpticalFlowTexture();
        createOpticalFlowFBO();
        this.initialized = true;
        LOGGER.info("Optical flow initialized: {}x{}, texture={}", width, height, opticalFlowTextureId);
    }

    private void createOpticalFlowTexture() {
        if (opticalFlowTextureId != 0) {
            GL11.glDeleteTextures(opticalFlowTextureId);
        }

        opticalFlowTextureId = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, opticalFlowTextureId);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL30.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL30.GL_CLAMP_TO_EDGE);

        GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL30.GL_RG16F, width, height, 0,
            GL30.GL_RG, GL11.GL_FLOAT, (ByteBuffer) null);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        LOGGER.debug("Created optical flow texture: {}", opticalFlowTextureId);
    }

    private void createOpticalFlowFBO() {
        if (opticalFlowFBO != 0) {
            GL30.glDeleteFramebuffers(opticalFlowFBO);
        }
        opticalFlowFBO = GL30.glGenFramebuffers();
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, opticalFlowFBO);
        GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
            GL11.GL_TEXTURE_2D, opticalFlowTextureId, 0);
        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            LOGGER.error("Optical flow FBO incomplete: 0x{}", Integer.toHexString(status));
        }
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
    }

    /**
     * Compute optical flow on the GPU using the fsr_optical_flow shader.
     * Renders directly to the optical flow texture — no CPU readback needed.
     *
     * @param currentFrameTex  GL texture of the current frame (RGBA8)
     * @param previousFrameTex GL texture of the previous frame (RGBA8)
     * @param motionVectorTex  GL texture of engine motion vectors (RG16F), or 0
     */
    public void computeOpticalFlowGPU(int currentFrameTex, int previousFrameTex, int motionVectorTex) {
        if (!initialized || opticalFlowFBO == 0) return;

        FSRShaderManager shaderManager = FSRShaderManager.getInstance();
        if (!shaderManager.hasShader("fsr_optical_flow")) {
            return;
        }

        int prevFBO = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        int[] prevViewport = new int[4];
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, prevViewport);

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, opticalFlowFBO);
        GL11.glViewport(0, 0, width, height);

        shaderManager.useShader("fsr_optical_flow");
        shaderManager.setUniform("u_CurrentFrame", 0);
        shaderManager.setUniform("u_PreviousFrame", 1);
        shaderManager.setUniform("u_MotionVectors", 2);
        shaderManager.setUniform("u_Resolution", (float) width, (float) height);
        shaderManager.setUniform("u_FlowScale", 1.0f);
        shaderManager.setUniform("u_FlowThreshold", 0.01f);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, currentFrameTex);
        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, previousFrameTex);
        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, motionVectorTex > 0 ? motionVectorTex : opticalFlowTextureId);

        GL11.glBegin(GL11.GL_QUADS);
        GL11.glTexCoord2f(0, 0); GL11.glVertex2f(-1, -1);
        GL11.glTexCoord2f(1, 0); GL11.glVertex2f(1, -1);
        GL11.glTexCoord2f(1, 1); GL11.glVertex2f(1, 1);
        GL11.glTexCoord2f(0, 1); GL11.glVertex2f(-1, 1);
        GL11.glEnd();

        shaderManager.stopShader();

        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, prevFBO);
        GL11.glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    }

    private void updateOpticalFlowTexture(float[][] flow) {
        if (opticalFlowTextureId == 0 || flow == null) {
            return;
        }

        FloatBuffer buffer = ByteBuffer.allocateDirect(width * height * 2 * 4)
            .order(java.nio.ByteOrder.nativeOrder())
            .asFloatBuffer();

        for (int i = 0; i < width * height; i++) {
            buffer.put(flow[i][0]);
            buffer.put(flow[i][1]);
        }
        buffer.rewind();

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, opticalFlowTextureId);
        GL11.glTexSubImage2D(GL11.GL_TEXTURE_2D, 0, 0, 0, width, height,
            GL30.GL_RG, GL11.GL_FLOAT, buffer);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
    }

    public float[][] computeOpticalFlow(int[] currentFrame) {
        if (!initialized) {
            LOGGER.warn("Optical flow not initialized");
            return new float[width * height][2];
        }

        if (currentFrame == null || currentFrame.length != width * height) {
            LOGGER.warn("Invalid current frame data");
            return new float[width * height][2];
        }

        float[][] flow = new float[width * height][2];

        if (previousFrame == null) {
            previousFrame = new int[width * height];
            System.arraycopy(currentFrame, 0, previousFrame, 0, width * height);
            LOGGER.debug("First frame, no optical flow computed");
            return flow;
        }

        float[] currentGray = new float[width * height];
        float[] prevGray = new float[width * height];

        for (int i = 0; i < width * height; i++) {
            int currentArgb = currentFrame[i];
            int prevArgb = previousFrame[i];

            float cr = ((currentArgb >> 16) & 0xFF) / 255.0f;
            float cg = ((currentArgb >> 8) & 0xFF) / 255.0f;
            float cb = (currentArgb & 0xFF) / 255.0f;
            currentGray[i] = 0.299f * cr + 0.587f * cg + 0.114f * cb;

            float pr = ((prevArgb >> 16) & 0xFF) / 255.0f;
            float pg = ((prevArgb >> 8) & 0xFF) / 255.0f;
            float pb = (prevArgb & 0xFF) / 255.0f;
            prevGray[i] = 0.299f * pr + 0.587f * pg + 0.114f * pb;
        }

        int windowSize = 15;
        int halfWindow = windowSize / 2;

        for (int y = halfWindow; y < height - halfWindow; y++) {
            for (int x = halfWindow; x < width - halfWindow; x++) {
                int idx = y * width + x;

                float sumIx2 = 0, sumIy2 = 0, sumIxIy = 0, sumIxIt = 0, sumIyIt = 0;

                for (int wy = -halfWindow; wy <= halfWindow; wy++) {
                    for (int wx = -halfWindow; wx <= halfWindow; wx++) {
                        int winIdx = (y + wy) * width + (x + wx);

                        float ix = 0, iy = 0;
                        if (x + wx + 1 < width && x + wx - 1 >= 0) {
                            ix = (currentGray[winIdx + 1] - currentGray[winIdx - 1] +
                                  prevGray[winIdx + 1] - prevGray[winIdx - 1]) * 0.5f;
                        }
                        if (y + wy + 1 < height && y + wy - 1 >= 0) {
                            iy = (currentGray[winIdx + width] - currentGray[winIdx - width] +
                                  prevGray[winIdx + width] - prevGray[winIdx - width]) * 0.5f;
                        }
                        float it = currentGray[winIdx] - prevGray[winIdx];

                        sumIx2 += ix * ix;
                        sumIy2 += iy * iy;
                        sumIxIy += ix * iy;
                        sumIxIt += ix * it;
                        sumIyIt += iy * it;
                    }
                }

                float det = sumIx2 * sumIy2 - sumIxIy * sumIxIy;

                if (Math.abs(det) > 1e-6f) {
                    flow[idx][0] = (sumIy2 * (-sumIxIt) - sumIxIy * (-sumIyIt)) / det;
                    flow[idx][1] = (sumIx2 * (-sumIyIt) - sumIxIy * (-sumIxIt)) / det;

                    float maxFlow = 64.0f;
                    flow[idx][0] = Math.max(-maxFlow, Math.min(maxFlow, flow[idx][0]));
                    flow[idx][1] = Math.max(-maxFlow, Math.min(maxFlow, flow[idx][1]));
                }
            }
        }

        lastFlowData = flow;
        updateOpticalFlowTexture(flow);

        System.arraycopy(currentFrame, 0, previousFrame, 0, width * height);

        LOGGER.debug("Optical flow computed for {}x{} resolution", width, height);
        return flow;
    }

    public void reset() {
        if (previousFrame != null) {
            for (int i = 0; i < previousFrame.length; i++) {
                previousFrame[i] = 0;
            }
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getOpticalFlowTexture() {
        return opticalFlowTextureId;
    }

    public float[][] getLastFlowData() {
        return lastFlowData;
    }

    public void cleanup() {
        if (opticalFlowFBO != 0) {
            GL30.glDeleteFramebuffers(opticalFlowFBO);
            opticalFlowFBO = 0;
        }
        if (opticalFlowTextureId != 0) {
            GL11.glDeleteTextures(opticalFlowTextureId);
            opticalFlowTextureId = 0;
        }
        previousFrame = null;
        lastFlowData = null;
        initialized = false;
        LOGGER.info("Optical flow cleaned up");
    }
}
