package com.framegeneration.render;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3CameraJitter;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL30;

final class FSRRenderPipeline {
    private final FSRRenderer owner;

    FSRRenderPipeline(FSRRenderer owner) {
        this.owner = owner;
    }

    void captureDepthBuffer() {
        if (!owner.initialized || owner.cachedMc == null) return;

        com.mojang.blaze3d.pipeline.RenderTarget mainTarget = owner.environment.getMainRenderTarget(owner.cachedMc);
        if (mainTarget == null) {
            FSRRenderer.LOGGER.warn("FSRRenderer: Main render target is null, skipping depth capture");
            return;
        }

        int mainFrameBufferId = owner.environment.getFrameBufferId(mainTarget);
        if (mainFrameBufferId == 0) {
            FSRRenderer.LOGGER.warn("FSRRenderer: Failed to get main framebuffer ID, skipping depth capture");
            return;
        }

        int depthBufferId = owner.depthBuffer.getFrameBufferId();
        if (depthBufferId == 0) {
            FSRRenderer.LOGGER.warn("FSRRenderer: Depth buffer framebuffer ID is 0, skipping depth capture");
            return;
        }

        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, mainFrameBufferId);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, depthBufferId);
            GL30.glBlitFramebuffer(0, 0, owner.lastWidth, owner.lastHeight,
                0, 0, owner.lastWidth, owner.lastHeight,
                GL30.GL_DEPTH_BUFFER_BIT, GL30.GL_NEAREST);
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        }
    }

    void generateMotionVectors() {
        if (!owner.initialized || owner.cachedMc == null) return;

        var motionMgr = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance();
        if (motionMgr.isInitialized() && motionMgr.getMotionVectorTexture() > 0) return;

        try {
            float[] viewMatrix = owner.environment.getCurrentViewMatrix(owner.cachedMc);
            float[] projectionMatrix = owner.environment.getCurrentProjectionMatrix(owner.cachedMc);

            if (viewMatrix != null && projectionMatrix != null) {
                owner.motionVectorGenerator.updateMatrices(viewMatrix, projectionMatrix);

                int depthTextureId = owner.depthBuffer.getDepthTextureId();
                if (depthTextureId != 0) {
                    float[] motionVectors = owner.motionVectorGenerator.generateMotionVectors(depthTextureId);

                    if (FSR3Config.isDebugEnabled() && owner.frameCount % 60 == 0) {
                        FSRRenderer.LOGGER.debug("Generated motion vectors for frame {}, depth texture: {}",
                            owner.frameCount, depthTextureId);
                    }
                }
            }
        } catch (Exception e) {
            FSRRenderer.LOGGER.error("Failed to generate motion vectors: {}", e.getMessage());
        }
    }

    void performFSR2Upscale() {
        if (!owner.initialized) {
            FSRRenderer.LOGGER.warn("performFSR2Upscale: Renderer not initialized");
            return;
        }

        int displayWidth = owner.lastWidth;
        int displayHeight = owner.lastHeight;
        int lowResWidth = owner.lowResBuffer.getWidth();
        int lowResHeight = owner.lowResBuffer.getHeight();

        if (!owner.tempBuffer.isInitialized()) {
            FSRRenderer.LOGGER.warn("performFSR2Upscale: tempBuffer not initialized");
            return;
        }

        owner.tempBuffer.bindWrite(true);

        owner.shaderManager.useShader("fsr2_upscale");

        owner.shaderManager.setUniform("u_InputColor", 0);
        owner.shaderManager.setUniform("u_InputDepth", 1);
        owner.shaderManager.setUniform("u_MotionVectors", 2);
        owner.shaderManager.setUniform("u_HistoryColor", 3);
        owner.shaderManager.setUniform("u_HistoryDepth", 4);
        owner.shaderManager.setUniform("u_Exposure", 1.0f);
        owner.shaderManager.setUniform("u_InputSize", (float)lowResWidth, (float)lowResHeight);
        owner.shaderManager.setUniform("u_OutputSize", (float)displayWidth, (float)displayHeight);
        owner.shaderManager.setUniform("u_JitterX", owner.jitterX);
        owner.shaderManager.setUniform("u_JitterY", owner.jitterY);
        owner.shaderManager.setUniform("u_FrameIndex", owner.frameCount);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        if (owner.temporalHistoryBuffer.isInitialized() && owner.temporalHistoryBuffer.getColorTextureId() > 0) {
            owner.temporalHistoryBuffer.bindTexture(0);
        } else {
            owner.lowResBuffer.bindTexture(0);
        }

        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        owner.depthBuffer.bindTexture(1);

        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        int mvTexture = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance().getMotionVectorTexture();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, mvTexture > 0 ? mvTexture : owner.geometry.createDefaultTexture());

        GL13.glActiveTexture(GL13.GL_TEXTURE3);
        owner.historyBuffer.bindTexture(3);

        GL13.glActiveTexture(GL13.GL_TEXTURE4);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, owner.geometry.getDefaultTexture());

        owner.geometry.renderQuad();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE3);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE4);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);

        owner.tempBuffer.unbindWrite();

        owner.shaderManager.stopShader();
    }

    void performTemporalAccumulation() {
        if (!owner.initialized) return;
        if (!owner.shaderManager.hasShader("fsr_temporal")) return;
        if (!owner.lowResAccumBuffer.isInitialized() || !owner.lowResBuffer.isInitialized()) return;

        try {
            owner.lowResAccumBuffer.bindWrite(true);

            owner.shaderManager.useShader("fsr_temporal");
            owner.shaderManager.setUniform("u_CurrentColor", 0);
            owner.shaderManager.setUniform("u_CurrentDepth", 1);
            owner.shaderManager.setUniform("u_HistoryColor", 2);
            owner.shaderManager.setUniform("u_HistoryDepth", 3);
            owner.shaderManager.setUniform("u_MotionVectors", 4);
            owner.shaderManager.setUniform("u_TemporalAlpha", 0.1f);
            owner.shaderManager.setUniform("u_Resolution",
                (float) owner.lowResBuffer.getWidth(), (float) owner.lowResBuffer.getHeight());

            GL13.glActiveTexture(GL13.GL_TEXTURE0);
            owner.lowResBuffer.bindTexture(0);

            GL13.glActiveTexture(GL13.GL_TEXTURE1);
            owner.depthBuffer.bindTexture(1);

            GL13.glActiveTexture(GL13.GL_TEXTURE2);
            int historyTex = owner.temporalHistoryBuffer.getColorTextureId();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, historyTex > 0 ? historyTex : owner.geometry.createDefaultTexture());

            GL13.glActiveTexture(GL13.GL_TEXTURE3);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, owner.geometry.createDefaultTexture());

            GL13.glActiveTexture(GL13.GL_TEXTURE4);
            int mvTex = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance().getMotionVectorTexture();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, mvTex > 0 ? mvTex : owner.geometry.createDefaultTexture());

            owner.geometry.renderQuad();

            GL13.glActiveTexture(GL13.GL_TEXTURE4);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE3);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE2);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE1);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE0);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            owner.lowResAccumBuffer.unbindWrite();
            owner.shaderManager.stopShader();

            FSRFrameBuffer swap = owner.temporalHistoryBuffer;
            owner.temporalHistoryBuffer = owner.lowResAccumBuffer;
            owner.lowResAccumBuffer = swap;

        } catch (Exception e) {
            FSRRenderer.LOGGER.error("Temporal accumulation failed: {}", e.getMessage());
        }
    }

    void performFrameInterpolation() {
        if (!owner.initialized) return;

        if (owner.outputBuffer == null || owner.historyBuffer == null || owner.interpolatedFrameBuffer == null) {
            FSRRenderer.LOGGER.warn("Frame interpolation skipped: buffers not initialized");
            return;
        }

        if (owner.opticalFlow != null && owner.opticalFlow.isInitialized()) {
            int currentTex = owner.outputBuffer.getColorTextureId();
            int previousTex = owner.historyBuffer.getColorTextureId();
            int motionTex = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance().getMotionVectorTexture();
            owner.opticalFlow.computeOpticalFlowGPU(currentTex, previousTex, motionTex);
        }

        owner.interpolatedFrameBuffer.bindWrite(true);

        owner.shaderManager.useShader("fsr_frame_interpolation");
        owner.shaderManager.setUniform("u_CurrentFrame", 0);
        owner.shaderManager.setUniform("u_PreviousFrame", 1);
        owner.shaderManager.setUniform("u_OpticalFlow", 2);

        float interpolationFactor = 0.5f;
        float motionSensitivity = FSR3Config.getMotionSensitivity();
        owner.shaderManager.setUniform("u_InterpolationFactor", interpolationFactor);
        owner.shaderManager.setUniform("u_MotionSensitivity", motionSensitivity);
        owner.shaderManager.setUniform("u_Resolution", (float)owner.lastWidth, (float)owner.lastHeight);

        float jitterOffsetX = FSR3CameraJitter.getJitterX();
        float jitterOffsetY = FSR3CameraJitter.getJitterY();
        owner.shaderManager.setUniform("u_JitterOffset", jitterOffsetX, jitterOffsetY);

        owner.outputBuffer.bindTexture(0);
        owner.historyBuffer.bindTexture(1);

        if (owner.opticalFlow != null) {
            int opticalFlowTexture = owner.opticalFlow.getOpticalFlowTexture();
            if (opticalFlowTexture > 0) {
                GL13.glActiveTexture(GL13.GL_TEXTURE2);
                GL11.glBindTexture(GL11.GL_TEXTURE_2D, opticalFlowTexture);
            }
        }

        owner.geometry.renderQuad();

        if (owner.opticalFlow != null) {
            GL13.glActiveTexture(GL13.GL_TEXTURE2);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        }

        owner.interpolatedFrameBuffer.unbindWrite();

        owner.shaderManager.stopShader();

        FSRFrameBuffer temp = owner.outputBuffer;
        owner.outputBuffer = owner.interpolatedFrameBuffer;
        owner.interpolatedFrameBuffer = temp;

        if (owner.frameCount % 60 == 0) {
            FSRRenderer.LOGGER.debug("Frame interpolation completed: frame {}, factor={}", owner.frameCount, interpolationFactor);
        }
    }

    void applyRCASSharpening() {
        if (!owner.initialized) {
            FSRRenderer.LOGGER.warn("applyRCASSharpening: Renderer not initialized");
            return;
        }

        if (!owner.tempBuffer.isInitialized() || !owner.outputBuffer.isInitialized()) {
            FSRRenderer.LOGGER.warn("applyRCASSharpening: Buffers not initialized");
            return;
        }

        owner.tempBuffer.bindWrite(true);

        owner.shaderManager.useShader("fsr_rcas");
        owner.shaderManager.setUniform("u_InputTexture", 0);
        owner.shaderManager.setUniform("u_InputSize", (float)owner.lastWidth, (float)owner.lastHeight);
        owner.shaderManager.setUniform("u_OutputSize", (float)owner.lastWidth, (float)owner.lastHeight);
        owner.shaderManager.setUniform("u_Sharpness", owner.sharpness);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        owner.outputBuffer.bindTexture(0);

        owner.geometry.renderQuad();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        owner.tempBuffer.unbindWrite();

        FSRFrameBuffer temp = owner.outputBuffer;
        owner.outputBuffer = owner.tempBuffer;
        owner.tempBuffer = temp;

        owner.shaderManager.stopShader();
    }

    void blitToScreen() {
        if (!owner.initialized || owner.cachedMc == null) return;

        com.mojang.blaze3d.pipeline.RenderTarget mainTarget = owner.environment.getMainRenderTarget(owner.cachedMc);
        if (mainTarget == null) {
            FSRRenderer.LOGGER.warn("blitToScreen: Main render target is null");
            return;
        }

        if (owner.outputBuffer == null || !owner.outputBuffer.isInitialized()) {
            FSRRenderer.LOGGER.warn("blitToScreen: Output buffer not initialized");
            return;
        }

        try {
            int[] viewport = new int[4];
            GL30.glGetIntegerv(GL30.GL_VIEWPORT, viewport);

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, owner.outputBuffer.getFrameBufferId());

            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, owner.environment.getFrameBufferId(mainTarget));

            GL30.glViewport(0, 0, owner.environment.getRenderTargetWidth(mainTarget), owner.environment.getRenderTargetHeight(mainTarget));

            GL30.glBlitFramebuffer(
                0, 0, owner.lastWidth, owner.lastHeight,
                0, 0, owner.environment.getRenderTargetWidth(mainTarget), owner.environment.getRenderTargetHeight(mainTarget),
                GL30.GL_COLOR_BUFFER_BIT,
                GL30.GL_LINEAR
            );

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

            GL30.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

            if (FSR3Config.isDebugEnabled()) {
                owner.logFrameCounter++;
                if (owner.logFrameCounter >= FSRRenderer.LOG_INTERVAL_FRAMES) {
                    owner.logFrameCounter = 0;
                    FSRRenderer.LOGGER.info("FSR Renderer: Blit to screen - Output: {}x{}, Main: {}x{}",
                        owner.lastWidth, owner.lastHeight, owner.environment.getRenderTargetWidth(mainTarget), owner.environment.getRenderTargetHeight(mainTarget));
                }
            }
        } catch (Exception e) {
            FSRRenderer.LOGGER.error("blitToScreen failed: {}", e.getMessage(), e);
        }

        updateHistoryBuffer();
    }

    private void updateHistoryBuffer() {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, owner.outputBuffer.getFrameBufferId());
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, owner.historyBuffer.getFrameBufferId());
        GL30.glBlitFramebuffer(0, 0, owner.lastWidth, owner.lastHeight,
            0, 0, owner.lastWidth, owner.lastHeight,
            GL30.GL_COLOR_BUFFER_BIT, GL30.GL_NEAREST);
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }
}
