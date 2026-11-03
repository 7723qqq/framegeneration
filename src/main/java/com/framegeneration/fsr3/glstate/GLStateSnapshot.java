package com.framegeneration.fsr3.glstate;

import java.nio.FloatBuffer;
import java.nio.IntBuffer;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL14;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL31;
import org.lwjgl.system.MemoryStack;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief GLStateSnapshot component for framegeneration
 * @details Provides functionality for the GLStateSnapshot module.
 */
public class GLStateSnapshot {

    private static final String TAG = "GLStateSnapshot";

    private int framebuffer;
    private final int[] viewport = new int[4];
    private int currentProgram;
    private int vertexArrayBinding;

    private boolean depthTestEnabled;
    private int depthFunc;
    private boolean depthMask;

    private boolean blendEnabled;
    private int blendSrcRgb;
    private int blendDstRgb;
    private int blendSrcAlpha;
    private int blendDstAlpha;

    private boolean cullFaceEnabled;
    private int cullFaceMode;
    private int frontFace;

    private int activeTexture;
    private final int[] textureBindings = new int[32];
    private int maxTextureUnits;

    private int arrayBufferBinding;
    private int elementArrayBufferBinding;
    private int uniformBufferBinding;

    private boolean scissorTestEnabled;
    private final int[] scissorBox = new int[4];

    private final float[] clearColor = new float[4];
    private float clearDepth;
    private int clearStencil;

    private int polygonMode;
    private float lineWidth;

    private final boolean[] enabledCaps = new boolean[16];
    private static final int[] CAPS_TO_SAVE = {
        GL11.GL_DEPTH_TEST,
        GL11.GL_BLEND,
        GL11.GL_CULL_FACE,
        GL11.GL_SCISSOR_TEST,
        GL11.GL_STENCIL_TEST,
        GL11.GL_DITHER,
        GL30.GL_FRAMEBUFFER_SRGB,
        GL11.GL_LINE_SMOOTH,
        GL11.GL_POLYGON_SMOOTH,
        GL13.GL_MULTISAMPLE
    };

    private final boolean[] validationResults = new boolean[16];

    public GLStateSnapshot() {
    }

    public void save() {
        try (MemoryStack stack = MemoryStack.stackPush()) {
            framebuffer = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);

            IntBuffer viewportBuffer = stack.mallocInt(4);
            GL11.glGetIntegerv(GL11.GL_VIEWPORT, viewportBuffer);
            viewport[0] = viewportBuffer.get(0);
            viewport[1] = viewportBuffer.get(1);
            viewport[2] = viewportBuffer.get(2);
            viewport[3] = viewportBuffer.get(3);

            currentProgram = GL11.glGetInteger(GL30.GL_CURRENT_PROGRAM);
            vertexArrayBinding = GL11.glGetInteger(GL30.GL_VERTEX_ARRAY_BINDING);

            depthTestEnabled = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
            depthFunc = GL11.glGetInteger(GL11.GL_DEPTH_FUNC);
            depthMask = GL11.glGetInteger(GL11.GL_DEPTH_WRITEMASK) != GL11.GL_FALSE;

            blendEnabled = GL11.glIsEnabled(GL11.GL_BLEND);
            blendSrcRgb = GL11.glGetInteger(GL14.GL_BLEND_SRC_RGB);
            blendDstRgb = GL11.glGetInteger(GL14.GL_BLEND_DST_RGB);
            blendSrcAlpha = GL11.glGetInteger(GL14.GL_BLEND_SRC_ALPHA);
            blendDstAlpha = GL11.glGetInteger(GL14.GL_BLEND_DST_ALPHA);

            cullFaceEnabled = GL11.glIsEnabled(GL11.GL_CULL_FACE);
            cullFaceMode = GL11.glGetInteger(GL11.GL_CULL_FACE_MODE);
            frontFace = GL11.glGetInteger(GL11.GL_FRONT_FACE);

            activeTexture = GL11.glGetInteger(GL13.GL_ACTIVE_TEXTURE);
            maxTextureUnits = Math.min(32, GL11.glGetInteger(GL20.GL_MAX_TEXTURE_IMAGE_UNITS));
            for (int i = 0; i < maxTextureUnits; i++) {
                GL13.glActiveTexture(GL13.GL_TEXTURE0 + i);
                textureBindings[i] = GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
            }
            GL13.glActiveTexture(activeTexture);

            arrayBufferBinding = GL11.glGetInteger(GL15.GL_ARRAY_BUFFER_BINDING);
            elementArrayBufferBinding = GL11.glGetInteger(GL15.GL_ELEMENT_ARRAY_BUFFER_BINDING);
            uniformBufferBinding = GL11.glGetInteger(GL31.GL_UNIFORM_BUFFER_BINDING);

            scissorTestEnabled = GL11.glIsEnabled(GL11.GL_SCISSOR_TEST);
            IntBuffer scissorBuffer = stack.mallocInt(4);
            GL11.glGetIntegerv(GL11.GL_SCISSOR_BOX, scissorBuffer);
            scissorBox[0] = scissorBuffer.get(0);
            scissorBox[1] = scissorBuffer.get(1);
            scissorBox[2] = scissorBuffer.get(2);
            scissorBox[3] = scissorBuffer.get(3);

            FloatBuffer clearColorBuffer = stack.mallocFloat(4);
            GL11.glGetFloatv(GL11.GL_COLOR_CLEAR_VALUE, clearColorBuffer);
            clearColor[0] = clearColorBuffer.get(0);
            clearColor[1] = clearColorBuffer.get(1);
            clearColor[2] = clearColorBuffer.get(2);
            clearColor[3] = clearColorBuffer.get(3);

            clearDepth = GL11.glGetFloat(GL11.GL_DEPTH_CLEAR_VALUE);
            clearStencil = GL11.glGetInteger(GL11.GL_STENCIL_CLEAR_VALUE);

            polygonMode = GL11.glGetInteger(GL11.GL_POLYGON_MODE);
            lineWidth = GL11.glGetFloat(GL11.GL_LINE_WIDTH);

            for (int i = 0; i < CAPS_TO_SAVE.length; i++) {
                enabledCaps[i] = GL11.glIsEnabled(CAPS_TO_SAVE[i]);
            }
        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to save GL state: {}", TAG, e.getMessage());
        }
    }

    public void restore() {
        try {
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, framebuffer);
            GL11.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

            if (currentProgram > 0) GL20.glUseProgram(currentProgram);
            if (vertexArrayBinding > 0) GL30.glBindVertexArray(vertexArrayBinding);

            if (depthTestEnabled) GL11.glEnable(GL11.GL_DEPTH_TEST);
            else GL11.glDisable(GL11.GL_DEPTH_TEST);
            GL11.glDepthFunc(depthFunc);
            GL11.glDepthMask(depthMask);

            if (blendEnabled) GL11.glEnable(GL11.GL_BLEND);
            else GL11.glDisable(GL11.GL_BLEND);
            GL14.glBlendFuncSeparate(blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha);

            if (cullFaceEnabled) GL11.glEnable(GL11.GL_CULL_FACE);
            else GL11.glDisable(GL11.GL_CULL_FACE);
            GL11.glCullFace(cullFaceMode);
            GL11.glFrontFace(frontFace);

            for (int i = 0; i < maxTextureUnits; i++) {
                if (textureBindings[i] > 0) {
                    GL13.glActiveTexture(GL13.GL_TEXTURE0 + i);
                    GL11.glBindTexture(GL11.GL_TEXTURE_2D, textureBindings[i]);
                }
            }
            GL13.glActiveTexture(activeTexture);

            GL15.glBindBuffer(GL15.GL_ARRAY_BUFFER, arrayBufferBinding);
            GL15.glBindBuffer(GL15.GL_ELEMENT_ARRAY_BUFFER, elementArrayBufferBinding);
            GL30.glBindBufferBase(GL31.GL_UNIFORM_BUFFER, 0, uniformBufferBinding);

            if (scissorTestEnabled) GL11.glEnable(GL11.GL_SCISSOR_TEST);
            else GL11.glDisable(GL11.GL_SCISSOR_TEST);
            GL11.glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);

            GL11.glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
            GL11.glClearDepth(clearDepth);
            GL11.glClearStencil(clearStencil);

            GL11.glPolygonMode(GL11.GL_FRONT_AND_BACK, polygonMode);
            GL11.glLineWidth(lineWidth);

            for (int i = 0; i < CAPS_TO_SAVE.length; i++) {
                if (enabledCaps[i]) GL11.glEnable(CAPS_TO_SAVE[i]);
                else GL11.glDisable(CAPS_TO_SAVE[i]);
            }
        } catch (Exception e) {
            FSR3Logger.error("[{}] Failed to restore GL state: {}", TAG, e.getMessage());
        }
    }

    public boolean validate() {
        boolean allValid = true;
        int errorCount = 0;

        int actualFbo = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        validationResults[0] = (actualFbo == framebuffer);
        if (!validationResults[0]) {
            FSR3Logger.warn("[{}] FBO mismatch: expected={}, actual={}", TAG, framebuffer, actualFbo);
            allValid = false;
            errorCount++;
        }

        int[] actualViewport = new int[4];
        try (MemoryStack stack = MemoryStack.stackPush()) {
            IntBuffer viewportBuffer = stack.mallocInt(4);
            GL11.glGetIntegerv(GL11.GL_VIEWPORT, viewportBuffer);
            actualViewport[0] = viewportBuffer.get(0);
            actualViewport[1] = viewportBuffer.get(1);
            actualViewport[2] = viewportBuffer.get(2);
            actualViewport[3] = viewportBuffer.get(3);
        }
        validationResults[1] = (actualViewport[0] == viewport[0] &&
                               actualViewport[1] == viewport[1] &&
                               actualViewport[2] == viewport[2] &&
                               actualViewport[3] == viewport[3]);
        if (!validationResults[1]) {
            FSR3Logger.warn("[{}] Viewport mismatch: expected=({}, {}, {}, {}), actual=({}, {}, {}, {})", TAG,
                viewport[0], viewport[1], viewport[2], viewport[3],
                actualViewport[0], actualViewport[1], actualViewport[2], actualViewport[3]);
            allValid = false;
            errorCount++;
        }

        int actualProgram = GL11.glGetInteger(GL30.GL_CURRENT_PROGRAM);
        validationResults[2] = (actualProgram == currentProgram);
        if (!validationResults[2]) {
            FSR3Logger.warn("[{}] Program mismatch: expected={}, actual={}", TAG, currentProgram, actualProgram);
            allValid = false;
            errorCount++;
        }

        int actualVAO = GL11.glGetInteger(GL30.GL_VERTEX_ARRAY_BINDING);
        validationResults[3] = (actualVAO == vertexArrayBinding);
        if (!validationResults[3]) {
            FSR3Logger.warn("[{}] VAO mismatch: expected={}, actual={}", TAG, vertexArrayBinding, actualVAO);
            allValid = false;
            errorCount++;
        }

        boolean actualDepthTest = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
        validationResults[4] = (actualDepthTest == depthTestEnabled);
        if (!validationResults[4]) {
            FSR3Logger.warn("[{}] DepthTest mismatch: expected={}, actual={}", TAG, depthTestEnabled, actualDepthTest);
            allValid = false;
            errorCount++;
        }

        boolean actualBlend = GL11.glIsEnabled(GL11.GL_BLEND);
        validationResults[5] = (actualBlend == blendEnabled);
        if (!validationResults[5]) {
            FSR3Logger.warn("[{}] Blend mismatch: expected={}, actual={}", TAG, blendEnabled, actualBlend);
            allValid = false;
            errorCount++;
        }

        int actualDepthFunc = GL11.glGetInteger(GL11.GL_DEPTH_FUNC);
        validationResults[6] = (actualDepthFunc == depthFunc);
        if (!validationResults[6]) {
            FSR3Logger.warn("[{}] DepthFunc mismatch: expected={}, actual={}", TAG, depthFunc, actualDepthFunc);
            allValid = false;
            errorCount++;
        }

        int actualSrcRgb = GL11.glGetInteger(GL14.GL_BLEND_SRC_RGB);
        int actualDstRgb = GL11.glGetInteger(GL14.GL_BLEND_DST_RGB);
        validationResults[7] = (actualSrcRgb == blendSrcRgb && actualDstRgb == blendDstRgb);
        if (!validationResults[7]) {
            FSR3Logger.warn("[{}] BlendFunc mismatch: expected=({}, {}), actual=({}, {})", TAG,
                blendSrcRgb, blendDstRgb, actualSrcRgb, actualDstRgb);
            allValid = false;
            errorCount++;
        }

        boolean actualCullFace = GL11.glIsEnabled(GL11.GL_CULL_FACE);
        validationResults[8] = (actualCullFace == cullFaceEnabled);
        if (!validationResults[8]) {
            FSR3Logger.warn("[{}] CullFace mismatch: expected={}, actual={}", TAG, cullFaceEnabled, actualCullFace);
            allValid = false;
            errorCount++;
        }

        int actualCullMode = GL11.glGetInteger(GL11.GL_CULL_FACE_MODE);
        validationResults[9] = (actualCullMode == cullFaceMode);
        if (!validationResults[9]) {
            FSR3Logger.warn("[{}] CullFaceMode mismatch: expected={}, actual={}", TAG, cullFaceMode, actualCullMode);
            allValid = false;
            errorCount++;
        }

        int actualFrontFace = GL11.glGetInteger(GL11.GL_FRONT_FACE);
        validationResults[10] = (actualFrontFace == frontFace);
        if (!validationResults[10]) {
            FSR3Logger.warn("[{}] FrontFace mismatch: expected={}, actual={}", TAG, frontFace, actualFrontFace);
            allValid = false;
            errorCount++;
        }

        if (errorCount > 0) {
            FSR3Logger.warn("[{}] Validation failed with {} errors", TAG, errorCount);
        }

        return allValid;
    }

    public String getSummary() {
        StringBuilder sb = new StringBuilder();
        sb.append("GLStateSnapshot[");
        sb.append(" FBO=").append(framebuffer);
        sb.append(", Viewport=(").append(viewport[0]).append(",").append(viewport[1])
          .append(",").append(viewport[2]).append(",").append(viewport[3]).append(")");
        sb.append(", Program=").append(currentProgram);
        sb.append(", VAO=").append(vertexArrayBinding);
        sb.append(", DepthTest=").append(depthTestEnabled).append("(func=").append(depthFunc).append(")");
        sb.append(", Blend=").append(blendEnabled)
          .append("(src=").append(blendSrcRgb).append(",dst=").append(blendDstRgb).append(")");
        sb.append(", CullFace=").append(cullFaceEnabled).append("(mode=").append(cullFaceMode).append(")");
        sb.append(", Scissor=").append(scissorTestEnabled);
        sb.append(", PolygonMode=").append(polygonMode);
        sb.append("]");
        return sb.toString();
    }

    public int getFramebuffer() { return framebuffer; }
    public int[] getViewport() { return viewport.clone(); }
    public int getCurrentProgram() { return currentProgram; }
}
