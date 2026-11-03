package com.framegeneration.render;

import java.util.Deque;
import java.util.concurrent.ConcurrentLinkedDeque;
import java.util.concurrent.locks.ReentrantLock;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL14;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GLCapabilities;
import com.framegeneration.config.FSR3Constants;

/**
 * Manages OpenGL render state push/pop operations.
 * Note: This class is distinct from {@code com.framegeneration.fsr3.glstate.GLStateValidator}
 * which handles GL state snapshot validation for FSR3 pipeline integrity.
 */
public class GLStateManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/RenderGLStateManager");
    private static volatile GLStateManager instance;
    private static final Object LOCK = new Object();

    public static GLStateManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new GLStateManager();
                }
            }
        }
        return instance;
    }

    private final Deque<GLStateSnapshot> stateStack = new ConcurrentLinkedDeque<>();
    private final ReentrantLock stackLock = new ReentrantLock();
    private volatile boolean debugMode = false;

    private GLStateManager() {
    }

    public void setDebugMode(boolean enabled) {
        this.debugMode = enabled;
    }

    public void pushState() {
        GLStateSnapshot snapshot = captureState();
        stackLock.lock();
        try {
            stateStack.push(snapshot);
            if (debugMode) {
                LOGGER.debug("Pushed GL state, stack depth: {}", stateStack.size());
            }
        } finally {
            stackLock.unlock();
        }
    }

    public void popState() {
        stackLock.lock();
        try {
            if (stateStack.isEmpty()) {
                LOGGER.warn("GL state stack underflow - attempting to pop without push");
                return;
            }
            GLStateSnapshot snapshot = stateStack.pop();
            restoreState(snapshot);
            if (debugMode) {
                LOGGER.debug("Popped GL state, stack depth: {}", stateStack.size());
            }
        } finally {
            stackLock.unlock();
        }
    }

    public GLStateSnapshot captureState() {
        return new GLStateSnapshot();
    }

    public void restoreState(GLStateSnapshot snapshot) {
        if (snapshot == null) {
            LOGGER.warn("Attempted to restore null state snapshot");
            return;
        }
        snapshot.restore();
    }

    public void clearStateStack() {
        stackLock.lock();
        try {
            stateStack.clear();
            if (debugMode) {
                LOGGER.debug("Cleared GL state stack");
            }
        } finally {
            stackLock.unlock();
        }
    }

    public int getStackDepth() {
        stackLock.lock();
        try {
            return stateStack.size();
        } finally {
            stackLock.unlock();
        }
    }

    public static class GLStateSnapshot {
        private static final int MAX_TEXTURE_UNITS = 32;

        int[] viewport = new int[4];
        int[] scissorBox = new int[4];
        int boundFramebufferRead;
        private int boundFramebufferDraw;
        private int boundRenderbuffer;
        private int boundTexture2D;
        private int activeTexture;
        private int[] boundTextureUnits;

        boolean depthTest;
        boolean depthWritemask;
        int depthFunc;

        boolean stencilTest;
        private int stencilFunc;
        private int stencilRef;
        private int stencilValueMask;
        private int stencilFail;
        private int stencilWritemask;

        boolean blend;
        int blendSrcRgb;
        int blendDstRgb;

        boolean cullFace;
        int cullFaceMode;
        int frontFace;

        boolean scissorTest;
        boolean dither;

        boolean colorLogicOp;
        private int logicOp;

        boolean colorMaskRed;
        boolean colorMaskGreen;
        boolean colorMaskBlue;
        boolean colorMaskAlpha;

        boolean multisample;

        private int program;

        private int arrayBufferBinding;
        private int elementArrayBufferBinding;
        private int vertexArrayBinding;

        GLStateSnapshot() {
            boundTextureUnits = new int[MAX_TEXTURE_UNITS];
            capture();
        }

        private void capture() {
            GLCapabilities caps = org.lwjgl.opengl.GL.getCapabilities();

            GL30.glGetIntegerv(GL30.GL_VIEWPORT, viewport);
            int error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetIntegerv GL_VIEWPORT failed: 0x{}", Integer.toHexString(error));
            }

            GL30.glGetIntegerv(GL30.GL_SCISSOR_BOX, scissorBox);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetIntegerv GL_SCISSOR_BOX failed: 0x{}", Integer.toHexString(error));
            }

            boundFramebufferRead = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetInteger GL_READ_FRAMEBUFFER_BINDING failed: 0x{}", Integer.toHexString(error));
            }

            boundFramebufferDraw = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetInteger GL_DRAW_FRAMEBUFFER_BINDING failed: 0x{}", Integer.toHexString(error));
            }

            boundRenderbuffer = GL11.glGetInteger(GL30.GL_RENDERBUFFER_BINDING);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetInteger GL_RENDERBUFFER_BINDING failed: 0x{}", Integer.toHexString(error));
            }

            boundTexture2D = GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetInteger GL_TEXTURE_BINDING_2D failed: 0x{}", Integer.toHexString(error));
            }

            activeTexture = GL11.glGetInteger(GL13.GL_ACTIVE_TEXTURE);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glGetInteger GL_ACTIVE_TEXTURE failed: 0x{}", Integer.toHexString(error));
            }

            for (int i = 0; i < MAX_TEXTURE_UNITS; i++) {
                GL13.glActiveTexture(GL13.GL_TEXTURE0 + i);
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[capture] glActiveTexture unit {} failed: 0x{}", i, Integer.toHexString(error));
                    continue;
                }
                boundTextureUnits[i] = GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[capture] glGetInteger GL_TEXTURE_BINDING_2D for unit {} failed: 0x{}", i, Integer.toHexString(error));
                }
            }
            GL13.glActiveTexture(activeTexture);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] glActiveTexture restore failed: 0x{}", Integer.toHexString(error));
            }

            depthTest = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
            depthWritemask = GL11.glGetBoolean(GL11.GL_DEPTH_WRITEMASK);
            depthFunc = GL11.glGetInteger(GL11.GL_DEPTH_FUNC);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] depth state query failed: 0x{}", Integer.toHexString(error));
            }

            stencilTest = GL11.glIsEnabled(GL11.GL_STENCIL_TEST);
            if (stencilTest) {
                stencilFunc = GL11.glGetInteger(GL11.GL_STENCIL_FUNC);
                stencilRef = GL11.glGetInteger(GL11.GL_STENCIL_REF);
                stencilValueMask = GL11.glGetInteger(GL11.GL_STENCIL_VALUE_MASK);
                stencilFail = GL11.glGetInteger(GL11.GL_STENCIL_FAIL);
                stencilWritemask = GL11.glGetInteger(GL11.GL_STENCIL_WRITEMASK);
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[capture] stencil state query failed: 0x{}", Integer.toHexString(error));
                }
            }

            blend = GL11.glIsEnabled(GL11.GL_BLEND);
            blendSrcRgb = GL11.glGetInteger(GL11.GL_BLEND_SRC);
            blendDstRgb = GL11.glGetInteger(GL11.GL_BLEND_DST);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] blend state query failed: 0x{}", Integer.toHexString(error));
            }

            cullFace = GL11.glIsEnabled(GL11.GL_CULL_FACE);
            cullFaceMode = GL11.glGetInteger(GL11.GL_CULL_FACE_MODE);
            frontFace = GL11.glGetInteger(GL11.GL_FRONT_FACE);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] cull face state query failed: 0x{}", Integer.toHexString(error));
            }

            scissorTest = GL11.glIsEnabled(GL11.GL_SCISSOR_TEST);
            dither = GL11.glIsEnabled(GL11.GL_DITHER);

            colorLogicOp = GL11.glIsEnabled(GL11.GL_COLOR_LOGIC_OP);
            logicOp = GL11.glGetInteger(GL11.GL_LOGIC_OP_MODE);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] logic op state query failed: 0x{}", Integer.toHexString(error));
            }

            colorMaskRed = true;
            colorMaskGreen = true;
            colorMaskBlue = true;
            colorMaskAlpha = true;

            multisample = true;

            program = GL11.glGetInteger(GL20.GL_CURRENT_PROGRAM);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] program query failed: 0x{}", Integer.toHexString(error));
            }

            arrayBufferBinding = GL11.glGetInteger(GL15.GL_ARRAY_BUFFER_BINDING);
            elementArrayBufferBinding = GL11.glGetInteger(GL15.GL_ELEMENT_ARRAY_BUFFER_BINDING);
            error = GL11.glGetError();
            if (error != GL11.GL_NO_ERROR) {
                LOGGER.error("[capture] buffer binding query failed: 0x{}", Integer.toHexString(error));
            }

            if (caps != null && caps.OpenGL30) {
                vertexArrayBinding = GL11.glGetInteger(GL30.GL_VERTEX_ARRAY_BINDING);
                error = GL11.glGetError();
                if (error != GL11.GL_NO_ERROR) {
                    LOGGER.error("[capture] vertex array binding query failed: 0x{}", Integer.toHexString(error));
                }
            }
        }

        void restore() {
            GLCapabilities caps = org.lwjgl.opengl.GL.getCapabilities();

            GL30.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            GL11.glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);

            if (boundFramebufferRead != 0 || boundFramebufferDraw != 0) {
                GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
            }
            if (boundFramebufferRead != 0) {
                GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, boundFramebufferRead);
            }
            if (boundFramebufferDraw != 0) {
                GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, boundFramebufferDraw);
            }

            if (boundRenderbuffer != 0) {
                GL30.glBindRenderbuffer(GL30.GL_RENDERBUFFER, boundRenderbuffer);
            }

            for (int i = 0; i < MAX_TEXTURE_UNITS; i++) {
                if (boundTextureUnits[i] != 0) {
                    GL13.glActiveTexture(GL13.GL_TEXTURE0 + i);
                    GL11.glBindTexture(GL11.GL_TEXTURE_2D, boundTextureUnits[i]);
                }
            }
            GL13.glActiveTexture(activeTexture);

            if (boundTexture2D != 0) {
                GL11.glBindTexture(GL11.GL_TEXTURE_2D, boundTexture2D);
            }

            if (depthTest) {
                GL11.glEnable(GL11.GL_DEPTH_TEST);
            } else {
                GL11.glDisable(GL11.GL_DEPTH_TEST);
            }
            GL11.glDepthMask(depthWritemask);
            GL11.glDepthFunc(depthFunc);

            if (stencilTest) {
                GL11.glEnable(GL11.GL_STENCIL_TEST);
            } else {
                GL11.glDisable(GL11.GL_STENCIL_TEST);
            }
            GL11.glStencilFunc(stencilFunc, stencilRef, stencilValueMask);
            GL11.glStencilOp(stencilFail, GL11.GL_KEEP, GL11.GL_KEEP);
            GL11.glStencilMask(stencilWritemask);

            if (blend) {
                GL11.glEnable(GL11.GL_BLEND);
            } else {
                GL11.glDisable(GL11.GL_BLEND);
            }
            GL11.glBlendFunc(blendSrcRgb, blendDstRgb);

            if (cullFace) {
                GL11.glEnable(GL11.GL_CULL_FACE);
            } else {
                GL11.glDisable(GL11.GL_CULL_FACE);
            }
            GL11.glCullFace(cullFaceMode);
            GL11.glFrontFace(frontFace);

            if (scissorTest) {
                GL11.glEnable(GL11.GL_SCISSOR_TEST);
            } else {
                GL11.glDisable(GL11.GL_SCISSOR_TEST);
            }

            if (dither) {
                GL11.glEnable(GL11.GL_DITHER);
            } else {
                GL11.glDisable(GL11.GL_DITHER);
            }

            if (colorLogicOp) {
                GL11.glEnable(GL11.GL_COLOR_LOGIC_OP);
            } else {
                GL11.glDisable(GL11.GL_COLOR_LOGIC_OP);
            }
            GL11.glLogicOp(logicOp);

            GL11.glColorMask(colorMaskRed, colorMaskGreen, colorMaskBlue, colorMaskAlpha);

            if (caps != null && caps.OpenGL30 && caps.GL_ARB_multisample) {
                if (multisample) {
                    GL11.glEnable(GL13.GL_MULTISAMPLE);
                } else {
                    GL11.glDisable(GL13.GL_MULTISAMPLE);
                }
            }

            if (program != 0) {
                GL20.glUseProgram(program);
            }

            GL15.glBindBuffer(GL15.GL_ARRAY_BUFFER, arrayBufferBinding);
            GL15.glBindBuffer(GL15.GL_ELEMENT_ARRAY_BUFFER, elementArrayBufferBinding);

            if (caps != null && caps.OpenGL30 && vertexArrayBinding != 0) {
                GL30.glBindVertexArray(vertexArrayBinding);
            }
        }
    }

    public static class QuickState {
        public static void push() {
            getInstance().pushState();
        }

        public static void pop() {
            getInstance().popState();
        }

        public static void pushAndDisableDepth() {
            push();
            GL11.glDisable(GL11.GL_DEPTH_TEST);
            GL11.glDisable(GL11.GL_STENCIL_TEST);
        }

        public static void pushAndDisableBlend() {
            push();
            GL11.glDisable(GL11.GL_BLEND);
        }

        public static void pushAndDisableAll() {
            push();
            GL11.glDisable(GL11.GL_DEPTH_TEST);
            GL11.glDisable(GL11.GL_STENCIL_TEST);
            GL11.glDisable(GL11.GL_BLEND);
            GL11.glDisable(GL11.GL_CULL_FACE);
        }

        public static void pushForUI() {
            push();
            GL11.glDisable(GL11.GL_DEPTH_TEST);
            GL11.glDisable(GL11.GL_STENCIL_TEST);
            GL11.glEnable(GL11.GL_BLEND);
            GL11.glBlendFunc(GL11.GL_SRC_ALPHA, GL11.GL_ONE_MINUS_SRC_ALPHA);
            GL11.glColorMask(true, true, true, true);
        }

        public static void pushForBlit() {
            push();
            GL11.glDisable(GL11.GL_DEPTH_TEST);
            GL11.glDisable(GL11.GL_STENCIL_TEST);
            GL11.glDisable(GL11.GL_BLEND);
            GL11.glDisable(GL11.GL_CULL_FACE);
            GL11.glDisable(GL11.GL_SCISSOR_TEST);
        }
    }
}
